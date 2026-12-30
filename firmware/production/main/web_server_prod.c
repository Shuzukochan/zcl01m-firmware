#include "web_server_prod.h"

#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app_config.h"
#include "app_types.h"
#include "cooking_engine.h"
#include "esp_random.h"
#include "esp_http_server.h"
#include "esp_timer.h"
#include "mqtt_prod.h"
#include "network_prod.h"
#include "ota_prod.h"
#include "powerboard_control.h"
#include "settings.h"
#include "sound.h"
#include "telemetry.h"
#include "ui_inputs.h"
#include "ui_outputs.h"

#define BODY_MAX 768
/* Worst-case component JSON is ~2.6 KiB (cooker) and ~4.2 KiB (power board)
 * once fault/incident strings and counters are populated; smaller 1408 /
 * 4096 buffers overflowed after a Start timeout on the ZCL01M. */
#define COOKER_STATUS_JSON_MAX 3072
#define POWERBOARD_STATUS_JSON_MAX 5120
#define PROFILES_STATUS_JSON_MAX 1100
#define STATUS_RESPONSE_JSON_MAX 10240

typedef struct {
    char cooker[COOKER_STATUS_JSON_MAX];
    char powerboard[POWERBOARD_STATUS_JSON_MAX];
    char profiles[PROFILES_STATUS_JSON_MAX];
    char response[STATUS_RESPONSE_JSON_MAX];
} status_buffers_t;

static httpd_handle_t s_server;
static char s_csrf[33];

static const char PAGE[] =
"<!doctype html><html lang=vi><meta charset=utf-8>"
"<meta name=viewport content='width=device-width,initial-scale=1'>"
"<title>ZCL01M</title><style>"
":root{color-scheme:dark;--card:#1a1f24;--line:#2c343c;--mut:#93a1ad}"
"body{font:15px/1.45 system-ui,sans-serif;margin:0 auto;max-width:860px;padding:14px;background:#0f1214;color:#e9eef2}"
"header{display:flex;justify-content:space-between;align-items:baseline;flex-wrap:wrap;gap:6px}h1{font-size:22px;margin:4px 0}h2{font-size:16px;margin:0 0 10px}"
"section{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:14px;margin:12px 0}"
".tiles{display:grid;grid-template-columns:repeat(3,1fr);gap:8px}@media(min-width:720px){.tiles{grid-template-columns:repeat(6,1fr)}}.tile{background:#232a31;border-radius:10px;padding:9px 11px}"
".tile span{color:var(--mut);font-size:13px}.tile b{display:block;font-size:21px;font-weight:600}"
".muted{color:var(--mut);font-size:13px}.grid2{display:grid;grid-template-columns:repeat(auto-fit,minmax(260px,1fr));gap:0 12px}"
"button,input,select{font:inherit;padding:7px 10px;border-radius:8px;border:1px solid #46515c;background:#242b32;color:#fff}"
"button{cursor:pointer;background:#2d6cdf;border-color:#2d6cdf;margin-top:8px}button.sec{background:#242b32;border-color:#46515c;margin:3px}"
"input[type=checkbox]{width:20px;height:20px;padding:0}"
"#settings label{display:block;padding:8px 0;border-bottom:1px solid var(--line);overflow:hidden;line-height:34px}"
"#settings label>input,#settings label>select,#dbg label>input{float:right}#dbg label{display:block;padding:5px 0;overflow:hidden}"
".full{width:100%;box-sizing:border-box;margin:4px 0}"
"details summary{cursor:pointer;color:var(--mut);margin:4px 0}pre{white-space:pre-wrap;font-size:12px;max-height:420px;overflow:auto}"
"#toast{position:fixed;bottom:18px;left:50%;transform:translateX(-50%);padding:9px 16px;border-radius:9px;display:none;background:#2b8a3e}"
"</style>"
"<header><h1>Bếp từ ZCL01M</h1><span id=net class=muted>Đang kết nối…</span></header>"
"<main id=app>"
"<section><div class=tiles>"
"<div class=tile><span>Trạng thái</span><b id=tstate>–</b></div><div class=tile><span id=tgearl>Mức lửa</span><b id=tgear>–</b></div>"
"<div class=tile><span>Đáy nồi</span><b id=tbottom>–</b></div><div class=tile><span>IGBT</span><b id=tigbt>–</b></div>"
"<div class=tile><span>Điện áp</span><b id=tvolt>–</b></div><div class=tile><span>Hẹn giờ tắt</span><b id=ttimer>–</b></div>"
"</div><p class=muted>Bật, tắt và chỉnh lửa bằng nút trên bếp. Trang này chỉ để xem và cài đặt.</p></section>"
"<section id=settings><h2>Cài đặt</h2>"
"<label>Ngôn ngữ <select id=lang><option value=0>English</option><option value=1>Русский</option><option value=2>简体中文</option><option value=3>Tiếng Việt</option></select></label>"
"<label>Âm thanh <input id=sound type=checkbox></label>"
"<label>Hiện nhiệt độ đáy nồi khi nấu <input id=context type=checkbox></label>"
"<label>Luôn hiện màn hẹn giờ khi nấu <input id=tscreen type=checkbox></label>"
"<label>Giữ màn hình sáng khi nấu <input id=cookscreen type=checkbox></label>"
"<label>Hiện đồng hồ khi ngủ <input id=sclock type=checkbox></label>"
"<label>Ngủ sau khi không dùng <select id=sleep></select></label>"
"<label>Tắt màn hình sau <select id=oled><option value=60>1 phút</option><option value=120>2 phút</option><option value=180>3 phút</option><option value=300>5 phút</option><option value=600>10 phút</option><option value=1200>20 phút</option><option value=1800>30 phút</option><option value=3600>1 giờ</option><option value=7200>2 giờ</option><option value=10800>3 giờ</option><option value=14400>4 giờ</option><option value=18000>5 giờ</option></select></label>"
"<label>Múi giờ <select id=timezone></select></label>"
"<button onclick=saveSettings()>Lưu cài đặt</button></section>"
"<div class=grid2>"
"<section><h2>Wi-Fi</h2><p id=wstat class=muted></p><details><summary>Đổi mạng Wi-Fi</summary>"
"<input id=ssid class=full placeholder='Tên Wi-Fi (2.4 GHz)'><input id=wpass class=full type=password placeholder='Mật khẩu Wi-Fi'>"
"<button onclick=wifi()>Lưu và kết nối</button></details></section>"
"<section><h2>Home Assistant</h2><p id=mstat class=muted></p><details><summary>Cấu hình MQTT</summary>"
"<input id=muri class=full placeholder='mqtt://192.168.31.10:1883'><input id=muser class=full placeholder='Tên đăng nhập MQTT'><input id=mpass class=full type=password placeholder='Mật khẩu (trống = giữ nguyên)'>"
"<button onclick=saveMqtt()>Lưu MQTT</button></details><p class=muted>Từ xa chỉ có nút Dừng, không bật được bếp.</p></section>"
"</div>"
"<section><h2>Cập nhật firmware</h2><p id=otainfo class=muted></p><input id=otafile type=file accept='.bin'>"
"<button onclick=ota()>Cập nhật</button><p id=otamsg class=muted>Chỉ cập nhật khi bếp đang nghỉ. Không rút điện khi đang cập nhật.</p></section>"
"<section><details id=dbgd><summary>Gỡ lỗi</summary><div id=dbg>"
"<label>Hiện nhiệt độ IGBT khi nấu <input id=igbt type=checkbox></label><label>DEBUG SHOW R21 <input id=r21 type=checkbox></label><label>SHOW DEBUG BAD I2C CNT <input id=badi2c type=checkbox></label>"
"<button onclick=saveSettings()>Lưu</button>"
"<p class=muted>Thử loa</p><button class=sec onclick=beep(2700)>2700 Hz</button><button class=sec onclick=beep(3500)>3500 Hz</button><button class=sec onclick=beep(4000)>4000 Hz</button><button class=sec onclick=beep(4500)>4500 Hz</button>"
"<p class=muted>Phím cảm ứng: <span id=touchinfo></span></p><pre id=status></pre></div></details></section>"
"</main><div id=toast></div>"
"<script>let csrf='';const enc=o=>new URLSearchParams(o).toString(),el=id=>document.getElementById(id);"
"function toast(m,bad){toast_.textContent=m;toast_.style.background=bad?'#b42318':'#2b8a3e';toast_.style.display='block';clearTimeout(toast.t);toast.t=setTimeout(()=>toast_.style.display='none',2500)}"
"const toast_=el('toast');"
"async function req(u,o={}){o.credentials='same-origin';o.headers=o.headers||{};if(o.method==='POST'){o.headers['Content-Type']='application/x-www-form-urlencoded';o.headers['X-CSRF-Token']=csrf}let r=await fetch(u,o);let t=await r.text();if(!r.ok)throw Error(t);return JSON.parse(t)}"
"function opts(s,list){s.innerHTML=list.map(([v,t])=>`<option value=${v}>${t}</option>`).join('')}"
"function setv(s,v){if(![...s.options].some(o=>o.value==v)){let o=document.createElement('option');o.value=v;o.textContent=v;s.add(o)}s.value=v}"
"opts(sleep,[1,2,3,5,10,15,20,30,45,60].map(m=>[m,m+' phút']));"
"opts(timezone,Array.from({length:27},(_,i)=>{let h=i-12;return[h*60,'UTC'+(h<0?'−':'+')+Math.abs(h)+(h==7?' · Việt Nam':'')]}));"
"async function start(){try{let j=await req('/api/session');csrf=j.csrf;poll()}catch(e){net.textContent='Lỗi kết nối: '+e.message;setTimeout(start,2000)}}"
"async function wifi(){try{await req('/api/wifi',{method:'POST',body:enc({ssid:ssid.value,password:wpass.value})});wpass.value='';toast('Đã lưu Wi-Fi')}catch(e){toast(e.message,1)}}"
"async function saveSettings(){try{await req('/api/settings',{method:'POST',body:enc({language:lang.value,sound:+sound.checked,context:+context.checked,igbt:+igbt.checked,r21:+r21.checked,bad_i2c:+badi2c.checked,timer_screen:+tscreen.checked,cook_screen:+cookscreen.checked,sleep_clock:+sclock.checked,sleep:sleep.value,oled:oled.value,timezone:timezone.value})});toast('Đã lưu cài đặt')}catch(e){toast(e.message,1)}}"
"async function beep(hz){try{await req('/api/beep',{method:'POST',body:enc({hz:hz,ms:500})})}catch(e){toast(e.message,1)}}"
"async function saveMqtt(){try{await req('/api/mqtt',{method:'POST',body:enc({uri:muri.value,user:muser.value,password:mpass.value})});mpass.value='';toast('Đã lưu MQTT')}catch(e){toast(e.message,1)}}"
"let last=null;async function ota(){let f=otafile.files[0];if(!f){toast('Chọn file zcl01m_firmware.bin',1);return}"
"if(last&&last.ota.target_is_stock&&!confirm('Lần cập nhật này sẽ GHI ĐÈ firmware gốc Xiaomi trong bếp (vùng '+last.ota.target+'). Muốn quay lại bản gốc phải nạp bản sao lưu qua dây. Tiếp tục?'))return;"
"otamsg.textContent='Đang tải lên… đừng tắt bếp';try{let r=await fetch('/api/ota',{method:'POST',credentials:'same-origin',headers:{'X-CSRF-Token':csrf,'Content-Type':'application/octet-stream'},body:f});let t=await r.text();if(!r.ok)throw Error(t);"
"otamsg.textContent='Xong, bếp đang khởi động lại…';setTimeout(()=>location.reload(),10000)}catch(e){otamsg.textContent='Lỗi: '+e.message}}"
"let loaded=false;"
"const ST={SLEEP:'Đang ngủ',IDLE:'Nghỉ',READY:'Sẵn sàng',STARTING:'Đang bật',COOKING:'Đang nấu',PAUSED:'Tạm dừng',NO_PAN:'Không có nồi',STOPPING:'Đang tắt',COMPLETE:'Xong',FAULT:'Lỗi',DELAYED:'Chờ bật'};"
"const mmss=s=>Math.floor(s/60)+':'+String(s%60).padStart(2,'0');"
"async function poll(){try{let j=await req('/api/status');last=j;let c=j.cooker,v=c.readings_valid;"
"tstate.textContent=(ST[c.state]||c.state)+(c.fault&&c.fault!='NONE'&&c.state=='FAULT'?' '+c.fault:'');"
"if(c.mode==1&&['STARTING','COOKING','PAUSED','NO_PAN'].includes(c.state)){tgearl.textContent='Nhiệt độ đặt';tgear.textContent=c.target_c+'°C'}else{tgearl.textContent='Mức lửa';tgear.textContent=c.selected_gear}"
"tbottom.textContent=v?c.bottom_c+'°C':'–';tigbt.textContent=v?c.igbt_c+'°C':'–';tvolt.textContent=v?c.voltage_v+' V':'–';ttimer.textContent=c.timer_enabled?mmss(c.timer_s):'Tắt';"
"if(dbgd.open)el('status').textContent=JSON.stringify(j,null,2);"
"mstat.textContent=!j.mqtt.configured?'Chưa cài đặt':(j.mqtt.connected?'Đã kết nối '+j.mqtt.uri:'Chưa kết nối được '+j.mqtt.uri);"
"wstat.textContent=!j.network.enabled?'Wi-Fi đang tắt':(j.network.sta_connected?'Đã kết nối · IP '+j.network.ip+(j.network.ap_ready?' · AP đang mở':''):(j.network.ap_ready?'Chưa vào mạng nhà · điểm phát '+j.network.ap_ssid:'Đang kết nối Wi-Fi nhà…'));"
"otainfo.textContent='Đang chạy '+j.firmware+' ('+j.ota.running+'). Bản mới sẽ ghi vào '+j.ota.target+(j.ota.target_is_stock?' – đang chứa firmware gốc Xiaomi':(j.ota.target_app?' – đang chứa '+j.ota.target_app+' '+j.ota.target_version:''));"
"touchinfo.textContent=j.touch.transport+' · mã '+j.touch.last_raw+' · đã thấy ['+j.touch.seen.map(v=>'0x'+v.toString(16)).join(', ')+'] · lỗi '+j.touch.errors;"
"net.textContent=(j.network.sta_connected?j.network.ip:'')+' · firmware '+j.firmware;"
"if(!loaded){muri.value=j.mqtt.uri;muser.value=j.mqtt.user;let s=j.settings;lang.value=s.language;sound.checked=s.sound;context.checked=s.context;igbt.checked=s.igbt;r21.checked=s.r21;badi2c.checked=s.bad_i2c;tscreen.checked=s.timer_screen;cookscreen.checked=s.cook_screen;sclock.checked=s.sleep_clock;setv(sleep,s.sleep);setv(oled,s.oled);setv(timezone,s.timezone);loaded=true}"
"setTimeout(poll,1000)}catch(e){net.textContent='Lỗi trạng thái: '+e.message;setTimeout(poll,2000)}}start();</script></html>";

static void random_hex(char output[33])
{
    uint8_t bytes[16];
    esp_fill_random(bytes, sizeof(bytes));
    for (unsigned i = 0; i < sizeof(bytes); ++i) snprintf(output + i * 2, 3, "%02x", bytes[i]);
}

static esp_err_t json(httpd_req_t *req, const char *text)
{
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, text);
}

static esp_err_t error(httpd_req_t *req, const char *status, const char *message)
{
    httpd_resp_set_status(req, status);
    char body[160];
    snprintf(body, sizeof(body), "{\"ok\":false,\"error\":\"%s\"}", message);
    return json(req, body);
}

/* Keep user-entered text from breaking the hand-built status JSON. */
static void json_safe(char *text)
{
    for (; *text; ++text)
        if (*text == '"' || *text == '\\' || (unsigned char)*text < 0x20) *text = '_';
}

/*
 * No login: the owner chose an open web page on the home network. Requests
 * that change something still need the X-CSRF-Token header. The token is only
 * readable by same-origin JavaScript (GET /api/session, no CORS), so a foreign
 * web page cannot make the browser post to the cooker.
 */
static bool cookie_authorized(httpd_req_t *req)
{
    (void)req;
    return true;
}

static bool csrf_authorized(httpd_req_t *req)
{
    if (!cookie_authorized(req)) return false;
    size_t length = httpd_req_get_hdr_value_len(req, "X-CSRF-Token");
    if (length != 32) return false;
    char value[40];
    return httpd_req_get_hdr_value_str(req, "X-CSRF-Token", value, sizeof(value)) == ESP_OK &&
           strcmp(value, s_csrf) == 0;
}

static esp_err_t receive_body(httpd_req_t *req, char body[BODY_MAX])
{
    if (req->content_len <= 0 || req->content_len >= BODY_MAX) return ESP_ERR_INVALID_SIZE;
    int received = 0;
    while (received < req->content_len) {
        const int count = httpd_req_recv(req, body + received, req->content_len - received);
        if (count <= 0) return ESP_FAIL;
        received += count;
    }
    body[received] = 0;
    return ESP_OK;
}

static void url_decode(char *text)
{
    char *read = text, *write = text;
    while (*read) {
        if (*read == '+') { *write++ = ' '; ++read; }
        else if (*read == '%' && isxdigit((unsigned char)read[1]) && isxdigit((unsigned char)read[2])) {
            char hex[3] = {read[1], read[2], 0};
            *write++ = (char)strtol(hex, NULL, 16);
            read += 3;
        } else *write++ = *read++;
    }
    *write = 0;
}

static bool form_value(const char *body, const char *key, char *output, size_t output_size)
{
    const size_t key_len = strlen(key);
    const char *at = body;
    while (at && *at) {
        if ((at == body || at[-1] == '&') && strncmp(at, key, key_len) == 0 && at[key_len] == '=') {
            at += key_len + 1;
            const char *end = strchr(at, '&');
            size_t length = end ? (size_t)(end - at) : strlen(at);
            if (length >= output_size) return false;
            memcpy(output, at, length);
            output[length] = 0;
            url_decode(output);
            return true;
        }
        at = strchr(at, '&');
        if (at) ++at;
    }
    return false;
}

static int form_int(const char *body, const char *key, int fallback)
{
    char value[32];
    if (!form_value(body, key, value, sizeof(value))) return fallback;
    errno = 0;
    char *end = NULL;
    const long parsed = strtol(value, &end, 10);
    return errno == 0 && end != value && *end == 0 && parsed >= INT_MIN && parsed <= INT_MAX ?
           (int)parsed : fallback;
}

static esp_err_t root_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, PAGE, HTTPD_RESP_USE_STRLEN);
}

/* Hands the CSRF token to same-origin JavaScript; no password involved. */
static esp_err_t session_handler(httpd_req_t *req)
{
    char response[96];
    snprintf(response, sizeof(response), "{\"ok\":true,\"csrf\":\"%s\"}", s_csrf);
    return json(req, response);
}
static esp_err_t status_handler(httpd_req_t *req)
{
    if (!cookie_authorized(req)) return error(req, "401 Unauthorized", "login required");
    status_buffers_t *buffers = calloc(1, sizeof(*buffers));
    if (buffers == NULL)
        return error(req, "503 Service Unavailable", "status memory unavailable");
    const size_t cooker_length =
        cooking_engine_status_json(buffers->cooker, sizeof(buffers->cooker));
    const size_t powerboard_length =
        powerboard_control_status_json(buffers->powerboard,
                                       sizeof(buffers->powerboard));
    if (cooker_length >= sizeof(buffers->cooker) ||
        powerboard_length >= sizeof(buffers->powerboard)) {
        char message[96];
        snprintf(message, sizeof(message), "component json overflow (cooker %u/%u, powerboard %u/%u)",
                 (unsigned)cooker_length, (unsigned)sizeof(buffers->cooker),
                 (unsigned)powerboard_length, (unsigned)sizeof(buffers->powerboard));
        free(buffers);
        return error(req, "500 Internal Server Error", message);
    }
    network_status_t network;
    network_prod_get_status(&network);
    app_settings_t settings;
    settings_get(&settings);
    cooker_profile_t profiles[COOKER_PROFILE_COUNT];
    settings_profiles_get(profiles);
    strlcpy(buffers->profiles, "[", sizeof(buffers->profiles));
    size_t profiles_used = 1;
    for (unsigned i = 0; i < COOKER_PROFILE_COUNT; ++i) {
        int written = snprintf(buffers->profiles + profiles_used,
                               sizeof(buffers->profiles) - profiles_used,
                               "%s{\"name\":\"%s\",\"stages\":[",
                               i ? "," : "", profiles[i].name);
        if (written < 0 || (size_t)written >= sizeof(buffers->profiles) - profiles_used) {
            free(buffers);
            return error(req, "500 Internal Server Error", "profile json overflow");
        }
        profiles_used += (size_t)written;
        for (unsigned stage = 0; stage < COOKER_PROFILE_STAGE_COUNT; ++stage) {
            const cooker_profile_stage_t *cell = &profiles[i].stages[stage];
            written = snprintf(buffers->profiles + profiles_used,
                               sizeof(buffers->profiles) - profiles_used,
                               "%s[%u,%u,%u,%" PRIu32 "]",
                               stage ? "," : "", cell->mode, cell->gear,
                               cell->temperature_c, cell->timer_s);
            if (written < 0 || (size_t)written >= sizeof(buffers->profiles) - profiles_used) {
                free(buffers);
                return error(req, "500 Internal Server Error", "profile json overflow");
            }
            profiles_used += (size_t)written;
        }
        written = snprintf(buffers->profiles + profiles_used,
                           sizeof(buffers->profiles) - profiles_used, "]}");
        if (written < 0 || (size_t)written >= sizeof(buffers->profiles) - profiles_used) {
            free(buffers);
            return error(req, "500 Internal Server Error", "profile json overflow");
        }
        profiles_used += (size_t)written;
    }
    strlcpy(buffers->profiles + profiles_used, "]",
            sizeof(buffers->profiles) - profiles_used);
    char mqtt_uri[96], mqtt_user[64], mqtt_password[64];
    const bool mqtt_configured = settings_mqtt_get(mqtt_uri, sizeof(mqtt_uri), mqtt_user,
                                                   sizeof(mqtt_user), mqtt_password,
                                                   sizeof(mqtt_password));
    json_safe(mqtt_uri);
    json_safe(mqtt_user);
    ota_prod_info_t ota;
    ota_prod_get_info(&ota);
    ui_touch_diag_t touch;
    ui_inputs_touch_diag(&touch);
    char touch_seen[160] = "";
    size_t seen_used = 0;
    for (unsigned value = 0; value < 256 && seen_used + 6 < sizeof(touch_seen); ++value) {
        if (!(touch.seen[value >> 5] & (1UL << (value & 31U)))) continue;
        seen_used += (size_t)snprintf(touch_seen + seen_used, sizeof(touch_seen) - seen_used,
                                      "%s%u", seen_used ? "," : "", value);
    }
    char mqtt_ota[768];
    snprintf(mqtt_ota, sizeof(mqtt_ota),
             "\"mqtt\":{\"configured\":%s,\"connected\":%s,\"uri\":\"%s\",\"user\":\"%s\"},"
             "\"ota\":{\"running\":\"%s\",\"target\":\"%s\",\"target_app\":\"%s\","
             "\"target_version\":\"%s\",\"target_is_stock\":%s,\"busy\":%s},"
             "\"touch\":{\"transport\":\"%s\",\"last_raw\":%u,\"reads\":%" PRIu32
             ",\"errors\":%" PRIu32 ",\"seen\":[%s]},",
             mqtt_configured ? "true" : "false", mqtt_prod_connected() ? "true" : "false",
             mqtt_uri, mqtt_user, ota.running_slot, ota.target_slot, ota.target_app,
             ota.target_version, ota.target_is_stock ? "true" : "false",
             ota.busy ? "true" : "false", touch.transport, touch.last_raw, touch.reads,
             touch.errors, touch_seen);
    const int response_length = snprintf(buffers->response, sizeof(buffers->response),
             "{\"firmware\":\"%s\",\"cooker\":%s,\"powerboard\":%s,"
             "\"network\":{\"enabled\":%s,\"sta_connected\":%s,\"ap_ready\":%s,\"ip\":\"%s\","
             "\"ap_ssid\":\"%s\",\"clock\":%s},"
             "\"settings\":{\"language\":%u,\"sound\":%s,\"context\":%s,"
             "\"igbt\":%s,\"r21\":%s,\"bad_i2c\":%s,\"timer_screen\":%s,\"cook_screen\":%s,\"sleep_clock\":%s,"
             "\"i2c_debug\":%s,"
             "\"wifi_enabled\":%s,\"sleep\":%u,\"oled\":%u,"
             "\"timezone\":%d},\"profiles\":%s,%s\"persistence\":%s,"
             "\"telemetry_dropped\":%" PRIu32 "}",
             MCL02M_FIRMWARE_VERSION, buffers->cooker, buffers->powerboard,
             network.enabled ? "true" : "false",
             network.sta_connected ? "true" : "false",
             network.ap_ready ? "true" : "false", network.sta_ip,
             network.ap_ssid, network.clock_synchronized ? "true" : "false",
             settings.language, settings.sound_enabled ? "true" : "false",
             settings.show_context_value ? "true" : "false",
             settings.show_igbt ? "true" : "false",
             settings.show_r21 ? "true" : "false",
             settings.show_bad_i2c_count ? "true" : "false",
             settings.timer_screen_mode == TIMER_SCREEN_ALWAYS ? "true" : "false",
             settings.keep_oled_on_while_cooking ? "true" : "false",
             settings.show_sleep_clock ? "true" : "false",
             settings.show_i2c_debug ? "true" : "false",
             settings.wifi_enabled ? "true" : "false",
             settings.sleep_minutes, settings.oled_timeout_s, settings.timezone_minutes,
             buffers->profiles, mqtt_ota,
             settings_persistence_available() ? "true" : "false",
             telemetry_dropped_count());
    if (response_length < 0 || (size_t)response_length >= sizeof(buffers->response)) {
        free(buffers);
        return error(req, "500 Internal Server Error", "status json overflow");
    }
    const esp_err_t result = json(req, buffers->response);
    free(buffers);
    return result;
}

static esp_err_t wifi_handler(httpd_req_t *req)
{
    if (!csrf_authorized(req)) return error(req, "403 Forbidden", "auth/csrf");
    char body[BODY_MAX], ssid[33], password[64];
    if (receive_body(req, body) != ESP_OK || !form_value(body, "ssid", ssid, sizeof(ssid)) ||
        !form_value(body, "password", password, sizeof(password)))
        return error(req, "400 Bad Request", "ssid/password required");
    const esp_err_t err = network_prod_configure(ssid, password);
    return err == ESP_OK ? json(req, "{\"ok\":true}") :
           error(req, "400 Bad Request", esp_err_to_name(err));
}

static esp_err_t settings_handler(httpd_req_t *req)
{
    if (!csrf_authorized(req)) return error(req, "403 Forbidden", "auth/csrf");
    char body[BODY_MAX];
    if (receive_body(req, body) != ESP_OK) return error(req, "400 Bad Request", "body");
    app_settings_t settings;
    settings_get(&settings);
    settings.language = form_int(body, "language", settings.language);
    settings.sound_enabled = form_int(body, "sound", settings.sound_enabled) != 0;
    settings.show_context_value = form_int(body, "context", settings.show_context_value) != 0;
    settings.show_igbt = form_int(body, "igbt", settings.show_igbt) != 0;
    settings.show_r21 = form_int(body, "r21", settings.show_r21) != 0;
    settings.show_bad_i2c_count = form_int(body, "bad_i2c", settings.show_bad_i2c_count) != 0;
    settings.timer_screen_mode = form_int(body, "timer_screen", 0) ? TIMER_SCREEN_ALWAYS : TIMER_SCREEN_AUTO;
    settings.keep_oled_on_while_cooking = form_int(body, "cook_screen", settings.keep_oled_on_while_cooking) != 0;
    settings.show_sleep_clock = form_int(body, "sleep_clock", settings.show_sleep_clock) != 0;
    settings.sleep_minutes = form_int(body, "sleep", settings.sleep_minutes);
    settings.oled_timeout_s = form_int(body, "oled", settings.oled_timeout_s);
    settings.timezone_minutes = form_int(body, "timezone", settings.timezone_minutes);
    const esp_err_t err = settings_update(&settings);
    if (err == ESP_OK) {
        sound_set_enabled(settings.sound_enabled);
        network_prod_apply_timezone();
    }
    return err == ESP_OK ? json(req, "{\"ok\":true}") :
           error(req, "400 Bad Request", esp_err_to_name(err));
}

static esp_err_t profile_handler(httpd_req_t *req)
{
    if (!csrf_authorized(req)) return error(req, "403 Forbidden", "auth/csrf");
    char body[BODY_MAX], name[12] = {0};
    if (receive_body(req, body) != ESP_OK || !form_value(body, "name", name, sizeof(name)))
        return error(req, "400 Bad Request", "profile body");
    const int index = form_int(body, "index", -1);
    if (index < 0 || index >= COOKER_PROFILE_COUNT)
        return error(req, "400 Bad Request", "profile index");
    cooker_profile_t profile = {0};
    strlcpy(profile.name, name, sizeof(profile.name));
    uint32_t total_s = 0;
    for (unsigned stage = 0; stage < COOKER_PROFILE_STAGE_COUNT; ++stage) {
        char key[12];
        snprintf(key, sizeof(key), "mode%u", stage + 1U);
        const int mode = form_int(body, key, 0);
        snprintf(key, sizeof(key), "gear%u", stage + 1U);
        const int gear = form_int(body, key, 30);
        snprintf(key, sizeof(key), "temp%u", stage + 1U);
        const int temperature = form_int(body, key, 100);
        snprintf(key, sizeof(key), "time%u", stage + 1U);
        const int minutes = form_int(body, key, 0);
        if (mode < 0 || mode > COOK_MODE_TEMPERATURE || gear < 0 || gear > 99 ||
            temperature < COOKER_TEMP_MIN_C || temperature > COOKER_TEMP_MAX_C ||
            minutes < 0 || minutes > 300)
            return error(req, "400 Bad Request", "profile stage range");
        const uint32_t seconds = (uint32_t)minutes * 60U;
        if (total_s + seconds > COOKER_MAX_TIMER_S)
            return error(req, "400 Bad Request", "profile total exceeds 5 h");
        total_s += seconds;
        profile.stages[stage].mode = (uint8_t)mode;
        profile.stages[stage].gear = (uint8_t)gear;
        profile.stages[stage].temperature_c = (uint16_t)temperature;
        profile.stages[stage].timer_s = seconds;
    }
    const esp_err_t err = settings_profile_set((unsigned)index, &profile);
    return err == ESP_OK ? json(req, "{\"ok\":true}") :
           error(req, "400 Bad Request", esp_err_to_name(err));
}

static esp_err_t mqtt_handler(httpd_req_t *req)
{
    if (!csrf_authorized(req)) return error(req, "403 Forbidden", "auth/csrf");
    char body[BODY_MAX], uri[96] = {0}, user[64] = {0}, password[64] = {0};
    if (receive_body(req, body) != ESP_OK || !form_value(body, "uri", uri, sizeof(uri)))
        return error(req, "400 Bad Request", "uri required");
    form_value(body, "user", user, sizeof(user));
    const bool keep_password = !form_value(body, "password", password, sizeof(password)) ||
                               password[0] == 0;
    if (keep_password) {
        char old_uri[96], old_user[64];
        settings_mqtt_get(old_uri, sizeof(old_uri), old_user, sizeof(old_user),
                          password, sizeof(password));
    }
    const esp_err_t err = settings_mqtt_set(uri, user, password);
    if (err != ESP_OK) return error(req, "400 Bad Request", "uri must start with mqtt://");
    mqtt_prod_reconfigure();
    return json(req, "{\"ok\":true}");
}

static esp_err_t ota_handler(httpd_req_t *req)
{
    if (!csrf_authorized(req)) return error(req, "403 Forbidden", "auth/csrf");
    char reason[64] = "update refused";
    if (req->content_len <= 0 ||
        ota_prod_begin((size_t)req->content_len, reason, sizeof(reason)) != ESP_OK)
        return error(req, "409 Conflict", reason);
    static uint8_t chunk[4096];
    size_t remaining = (size_t)req->content_len;
    while (remaining > 0) {
        /* Fill the buffer completely (or to the end) so the first write carries
         * the whole image header and application descriptor. */
        size_t filled = 0;
        const size_t want = remaining < sizeof(chunk) ? remaining : sizeof(chunk);
        while (filled < want) {
            const int count = httpd_req_recv(req, (char *)chunk + filled, want - filled);
            if (count == HTTPD_SOCK_ERR_TIMEOUT) continue;
            if (count <= 0) {
                ota_prod_abort();
                return error(req, "400 Bad Request", "upload interrupted");
            }
            filled += (size_t)count;
        }
        if (ota_prod_write(chunk, filled, reason, sizeof(reason)) != ESP_OK)
            return error(req, "400 Bad Request", reason);
        remaining -= filled;
    }
    if (ota_prod_finish(reason, sizeof(reason)) != ESP_OK)
        return error(req, "400 Bad Request", reason);
    json(req, "{\"ok\":true,\"restart\":true}");
    ota_prod_restart_later();
    return ESP_OK;
}

/* Speaker test: one short tone, no effect on cooking. */
static esp_err_t beep_handler(httpd_req_t *req)
{
    if (!csrf_authorized(req)) return error(req, "403 Forbidden", "auth/csrf");
    char body[BODY_MAX];
    if (receive_body(req, body) != ESP_OK) return error(req, "400 Bad Request", "body");
    const int hz = form_int(body, "hz", 0);
    const int ms = form_int(body, "ms", 400);
    if (hz < 500 || hz > 6000 || ms < 50 || ms > 1000)
        return error(req, "400 Bad Request", "hz 500..6000, ms 50..1000");
    const esp_err_t err = ui_buzzer_chirp_duty((unsigned)hz, (unsigned)ms, 500U);
    return err == ESP_OK ? json(req, "{\"ok\":true}") :
           error(req, "500 Internal Server Error", esp_err_to_name(err));
}

static const httpd_uri_t ROUTES[] = {
    {.uri = "/api/beep", .method = HTTP_POST, .handler = beep_handler},
    {.uri = "/api/mqtt", .method = HTTP_POST, .handler = mqtt_handler},
    {.uri = "/api/ota", .method = HTTP_POST, .handler = ota_handler},
    {.uri = "/", .method = HTTP_GET, .handler = root_handler},
    {.uri = "/api/session", .method = HTTP_GET, .handler = session_handler},
    {.uri = "/api/status", .method = HTTP_GET, .handler = status_handler},
    {.uri = "/api/wifi", .method = HTTP_POST, .handler = wifi_handler},
    {.uri = "/api/settings", .method = HTTP_POST, .handler = settings_handler},
    {.uri = "/api/profile", .method = HTTP_POST, .handler = profile_handler},
};

esp_err_t web_server_prod_start(void)
{
    random_hex(s_csrf);
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.stack_size = 10240;
    config.max_uri_handlers = 12;
    config.lru_purge_enable = true;
    esp_err_t err = httpd_start(&s_server, &config);
    if (err != ESP_OK) return err;
    for (unsigned i = 0; i < sizeof(ROUTES) / sizeof(ROUTES[0]); ++i) {
        err = httpd_register_uri_handler(s_server, &ROUTES[i]);
        if (err != ESP_OK) return err;
    }
    return ESP_OK;
}
