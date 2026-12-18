#include "mqtt_prod.h"

#include <stdio.h>
#include <string.h>

#include "app_config.h"
#include "cooking_engine.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mqtt_client.h"
#include "network_prod.h"
#include "settings.h"

#define TOPIC_BASE "zcl01m"
#define TOPIC_AVAILABILITY TOPIC_BASE "/status"
#define TOPIC_STATE TOPIC_BASE "/state"
#define TOPIC_COMMAND TOPIC_BASE "/command"
#define DISCOVERY_PREFIX "homeassistant"
#define STATE_PERIOD_MS 5000
#define POLL_PERIOD_MS 1000

static const char *TAG = "mqtt";
static esp_mqtt_client_handle_t s_client;
static volatile bool s_connected;
static volatile bool s_reconfigure = true;
static volatile bool s_announce;

typedef struct {
    const char *component;   /* sensor, binary_sensor, button */
    const char *object;      /* unique suffix */
    const char *name;
    const char *extra;       /* extra JSON members, each starting with ',' */
} discovery_t;

static const discovery_t DISCOVERY[] = {
    {"sensor", "state", "Trạng thái", ",\"value_template\":\"{{ value_json.state }}\",\"icon\":\"mdi:stove\""},
    {"sensor", "mode", "Chế độ", ",\"value_template\":\"{{ value_json.mode }}\""},
    {"sensor", "bottom", "Nhiệt độ đáy nồi",
     ",\"value_template\":\"{{ value_json.bottom_c }}\",\"device_class\":\"temperature\","
     "\"unit_of_measurement\":\"°C\",\"state_class\":\"measurement\""},
    {"sensor", "igbt", "Nhiệt độ IGBT",
     ",\"value_template\":\"{{ value_json.igbt_c }}\",\"device_class\":\"temperature\","
     "\"unit_of_measurement\":\"°C\",\"state_class\":\"measurement\",\"entity_category\":\"diagnostic\""},
    {"sensor", "voltage", "Điện áp",
     ",\"value_template\":\"{{ value_json.voltage }}\",\"device_class\":\"voltage\","
     "\"unit_of_measurement\":\"V\",\"state_class\":\"measurement\",\"entity_category\":\"diagnostic\""},
    {"sensor", "gear", "Mức lửa đặt", ",\"value_template\":\"{{ value_json.gear }}\",\"icon\":\"mdi:fire\""},
    {"sensor", "applied", "Mức lửa thực", ",\"value_template\":\"{{ value_json.applied_gear }}\",\"icon\":\"mdi:fire\""},
    {"sensor", "target", "Nhiệt độ đặt",
     ",\"value_template\":\"{{ value_json.target_c }}\",\"device_class\":\"temperature\","
     "\"unit_of_measurement\":\"°C\""},
    {"sensor", "timer", "Hẹn giờ còn lại",
     ",\"value_template\":\"{{ value_json.timer_s }}\",\"device_class\":\"duration\","
     "\"unit_of_measurement\":\"s\""},
    {"sensor", "fault", "Lỗi", ",\"value_template\":\"{{ value_json.fault }}\",\"icon\":\"mdi:alert\""},
    {"sensor", "load", "Phản hồi tải R21",
     ",\"value_template\":\"{{ value_json.r21 }}\",\"state_class\":\"measurement\",\"entity_category\":\"diagnostic\""},
    {"binary_sensor", "heating", "Đang nấu",
     ",\"value_template\":\"{{ 'ON' if value_json.heating else 'OFF' }}\",\"device_class\":\"running\""},
    /* The power board only probes for a pan while output is requested. */
    {"binary_sensor", "pan", "Có nồi",
     ",\"value_template\":\"{{ none if value_json.pan is none else ('ON' if value_json.pan else 'OFF') }}\","
     "\"icon\":\"mdi:pot\""},
    {"button", "stop", "Dừng nấu",
     ",\"command_topic\":\"" TOPIC_COMMAND "\",\"payload_press\":\"STOP\",\"icon\":\"mdi:stop-circle\""},
};

static const char *mode_text(cook_mode_t mode)
{
    switch (mode) {
    case COOK_MODE_POWER: return "POWER";
    case COOK_MODE_TEMPERATURE: return "TEMPERATURE";
    case COOK_MODE_PROFILE: return "PROFILE";
    default: return "UNKNOWN";
    }
}

static bool heating_state(cook_state_t state)
{
    return state == COOK_STATE_STARTING || state == COOK_STATE_COOKING;
}

static const char *pan_text(const cooker_snapshot_t *s)
{
    if (s->state == COOK_STATE_NO_PAN) return "false";
    if (s->state == COOK_STATE_STARTING || s->state == COOK_STATE_COOKING ||
        s->state == COOK_STATE_PAUSED)
        return s->pan_present ? "true" : "false";
    return "null"; /* not probed while idle */
}

static int format_state(char *out, size_t size)
{
    cooker_snapshot_t s;
    cooking_engine_get_snapshot(&s);
    return snprintf(out, size,
        "{\"state\":\"%s\",\"mode\":\"%s\",\"fault\":\"%s\",\"heating\":%s,\"pan\":%s,"
        "\"gear\":%u,\"applied_gear\":%u,\"target_c\":%u,\"bottom_c\":%u,\"igbt_c\":%u,"
        "\"voltage\":%u,\"readings_valid\":%s,\"timer_s\":%lu,\"r21\":%u,\"firmware\":\"%s\"}",
        cooking_state_name(s.state), mode_text(s.mode), cooking_fault_name(s.fault),
        heating_state(s.state) ? "true" : "false", pan_text(&s),
        s.selected_gear, s.applied_gear, s.target_temperature_c, s.bottom_c, s.igbt_c,
        s.mains_voltage_v, s.readings_valid ? "true" : "false",
        (unsigned long)(s.timer_enabled ? s.timer_remaining_s : 0U),
        s.r21_valid ? s.r21_value : 0U, MCL02M_FIRMWARE_VERSION);
}

static void publish_discovery(void)
{
    static char topic[96];
    static char payload[768];
    for (size_t i = 0; i < sizeof(DISCOVERY) / sizeof(DISCOVERY[0]); ++i) {
        const discovery_t *d = &DISCOVERY[i];
        snprintf(topic, sizeof(topic), DISCOVERY_PREFIX "/%s/" TOPIC_BASE "/%s/config",
                 d->component, d->object);
        const bool has_state = strcmp(d->component, "button") != 0;
        const int length = snprintf(payload, sizeof(payload),
            "{\"name\":\"%s\",\"unique_id\":\"" TOPIC_BASE "_%s\",\"object_id\":\"" TOPIC_BASE "_%s\","
            "\"availability_topic\":\"" TOPIC_AVAILABILITY "\"%s%s"
            ",\"device\":{\"identifiers\":[\"" TOPIC_BASE "\"],\"name\":\"Bếp từ ZCL01M\","
            "\"model\":\"ZCL01M\",\"manufacturer\":\"Xiaomi Mijia\",\"sw_version\":\"%s\"}}",
            d->name, d->object, d->object,
            has_state ? ",\"state_topic\":\"" TOPIC_STATE "\"" : "", d->extra,
            MCL02M_FIRMWARE_VERSION);
        if (length > 0 && (size_t)length < sizeof(payload))
            esp_mqtt_client_publish(s_client, topic, payload, length, 1, 1);
        else
            ESP_LOGE(TAG, "discovery payload too long: %s", d->object);
    }
}

static void publish_state(void)
{
    static char payload[512];
    const int length = format_state(payload, sizeof(payload));
    if (length > 0 && (size_t)length < sizeof(payload))
        esp_mqtt_client_publish(s_client, TOPIC_STATE, payload, length, 0, 1);
}

static void event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    (void)base;
    esp_mqtt_event_handle_t event = data;
    switch ((esp_mqtt_event_id_t)id) {
    case MQTT_EVENT_CONNECTED:
        s_connected = true;
        esp_mqtt_client_publish(s_client, TOPIC_AVAILABILITY, "online", 0, 1, 1);
        esp_mqtt_client_subscribe_single(s_client, TOPIC_COMMAND, 1);
        s_announce = true;
        ESP_LOGI(TAG, "connected");
        break;
    case MQTT_EVENT_DISCONNECTED:
        s_connected = false;
        break;
    case MQTT_EVENT_DATA:
        if (event->topic_len == (int)strlen(TOPIC_COMMAND) &&
            strncmp(event->topic, TOPIC_COMMAND, event->topic_len) == 0 &&
            event->data_len == 4 && strncmp(event->data, "STOP", 4) == 0) {
            /* Stop is the only remote action: it never starts or raises heating. */
            ESP_LOGW(TAG, "STOP requested over MQTT");
            cooking_stop("MQTT STOP");
        }
        break;
    default:
        break;
    }
}

static void stop_client(void)
{
    if (s_client == NULL) return;
    if (s_connected)
        esp_mqtt_client_publish(s_client, TOPIC_AVAILABILITY, "offline", 0, 1, 1);
    esp_mqtt_client_stop(s_client);
    esp_mqtt_client_destroy(s_client);
    s_client = NULL;
    s_connected = false;
}

static void start_client(void)
{
    static char uri[96], user[64], password[64];
    if (!settings_mqtt_get(uri, sizeof(uri), user, sizeof(user), password, sizeof(password)))
        return;
    const esp_mqtt_client_config_t config = {
        .broker.address.uri = uri,
        .credentials.client_id = TOPIC_BASE,
        .credentials.username = user[0] ? user : NULL,
        .credentials.authentication.password = password[0] ? password : NULL,
        .session.last_will.topic = TOPIC_AVAILABILITY,
        .session.last_will.msg = "offline",
        .session.last_will.qos = 1,
        .session.last_will.retain = 1,
        .session.keepalive = 30,
        .task.stack_size = 6144,
    };
    s_client = esp_mqtt_client_init(&config);
    if (s_client == NULL) {
        ESP_LOGE(TAG, "client init failed");
        return;
    }
    esp_mqtt_client_register_event(s_client, ESP_EVENT_ANY_ID, event_handler, NULL);
    if (esp_mqtt_client_start(s_client) != ESP_OK) {
        ESP_LOGE(TAG, "client start failed");
        esp_mqtt_client_destroy(s_client);
        s_client = NULL;
    }
}

static void mqtt_task(void *arg)
{
    (void)arg;
    char last[512] = {0};
    char now[512];
    TickType_t last_publish = 0;
    for (;;) {
        network_status_t network = {0};
        network_prod_get_status(&network);
        if (s_reconfigure || (!network.sta_connected && s_client != NULL)) {
            s_reconfigure = false;
            stop_client();
        }
        if (network.sta_connected && s_client == NULL) start_client();

        if (s_connected) {
            if (s_announce) {
                s_announce = false;
                publish_discovery();
                last[0] = 0;
            }
            format_state(now, sizeof(now));
            const TickType_t tick = xTaskGetTickCount();
            if (strcmp(now, last) != 0 ||
                tick - last_publish >= pdMS_TO_TICKS(STATE_PERIOD_MS)) {
                publish_state();
                strlcpy(last, now, sizeof(last));
                last_publish = tick;
            }
        }
        vTaskDelay(pdMS_TO_TICKS(POLL_PERIOD_MS));
    }
}

esp_err_t mqtt_prod_init(void)
{
    return xTaskCreate(mqtt_task, "mqtt_prod", 6144, NULL, 3, NULL) == pdPASS ?
           ESP_OK : ESP_ERR_NO_MEM;
}

void mqtt_prod_reconfigure(void)
{
    s_reconfigure = true;
}

bool mqtt_prod_connected(void)
{
    return s_connected;
}
