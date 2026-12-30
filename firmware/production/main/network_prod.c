#include "network_prod.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

#include "display_prod.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_sntp.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "settings.h"
#include "telemetry.h"

/* Wait before opening the fallback Setup AP when saved STA credentials fail. */
#define NETWORK_AP_FALLBACK_DELAY_US (30LL * 1000000LL)
/* Keep an explicitly requested Setup AP (MENU -> WI-FI -> SETUP) open 10 min. */
#define NETWORK_AP_MANUAL_TIMEOUT_US (10LL * 60LL * 1000000LL)

static const char *TAG = "network";
static SemaphoreHandle_t s_lock;
static TaskHandle_t s_net_task;
static network_status_t s_status;
static wifi_config_t s_ap_config;
static bool s_sta_configured;
static bool s_sntp_started;
static bool s_wifi_started;
static bool s_ap_active;
static int64_t s_ap_fallback_at_us;
static int64_t s_ap_manual_until_us;

static void notify_network_task(void)
{
    if (s_net_task != NULL) xTaskNotifyGive(s_net_task);
}

static void time_sync_notification(struct timeval *tv)
{
    (void)tv;
    if (s_lock == NULL) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_status.clock_synchronized = true;
    xSemaphoreGive(s_lock);
}

void network_prod_apply_timezone(void)
{
    app_settings_t settings;
    settings_get(&settings);
    char timezone[24];
    const int minutes = settings.timezone_minutes;
    const char sign = minutes >= 0 ? '-' : '+'; /* POSIX sign is reversed. */
    const int absolute = minutes >= 0 ? minutes : -minutes;
    snprintf(timezone, sizeof(timezone), "UTC%c%d:%02d", sign,
             absolute / 60, absolute % 60);
    setenv("TZ", timezone, 1);
    tzset();
}

static void start_sntp_once(void)
{
    network_prod_apply_timezone();
    if (s_sntp_started) return;
    esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);
    esp_sntp_setservername(0, "pool.ntp.org");
    esp_sntp_setservername(1, "time.google.com");
    esp_sntp_set_time_sync_notification_cb(time_sync_notification);
    esp_sntp_init();
    s_sntp_started = true;
}

static esp_err_t apply_wifi_mode(bool enable_ap)
{
    esp_err_t err = esp_wifi_set_mode(enable_ap ? WIFI_MODE_APSTA : WIFI_MODE_STA);
    if (err == ESP_OK && enable_ap) {
        err = esp_wifi_set_config(WIFI_IF_AP, &s_ap_config);
    }
    if (err == ESP_OK) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        s_ap_active = enable_ap;
        if (!enable_ap) s_status.ap_ready = false;
        xSemaphoreGive(s_lock);
        ESP_LOGI(TAG, "Setup AP %s (%s)", enable_ap ? "ON" : "OFF",
                 s_status.ap_ssid);
    }
    return err;
}

static void network_task(void *arg)
{
    (void)arg;
    for (;;) {
        const int64_t now = esp_timer_get_time();
        xSemaphoreTake(s_lock, portMAX_DELAY);
        const bool running = s_status.enabled && s_wifi_started;
        const bool sta_configured = s_sta_configured;
        const bool sta_connected = s_status.sta_connected;
        const bool ap_active = s_ap_active;
        const int64_t fallback_at = s_ap_fallback_at_us;
        const int64_t manual_until = s_ap_manual_until_us;
        if (manual_until != 0 && now >= manual_until) s_ap_manual_until_us = 0;
        xSemaphoreGive(s_lock);

        TickType_t wait_ticks = portMAX_DELAY;
        if (running) {
            const bool manual_open = manual_until != 0 && now < manual_until;
            const bool fallback_due = !sta_connected && sta_configured &&
                                      fallback_at != 0 && now >= fallback_at;
            const bool want_ap = !sta_configured || manual_open || fallback_due;
            if (want_ap != ap_active) {
                const esp_err_t err = apply_wifi_mode(want_ap);
                if (err != ESP_OK) {
                    ESP_LOGW(TAG, "Setup AP switch failed: %s", esp_err_to_name(err));
                    wait_ticks = pdMS_TO_TICKS(5000);
                }
            }
            if (wait_ticks == portMAX_DELAY) {
                int64_t next_us = 0;
                if (manual_open) next_us = manual_until - now;
                if (!sta_connected && sta_configured && !want_ap &&
                    fallback_at > now) {
                    const int64_t delta = fallback_at - now;
                    if (next_us == 0 || delta < next_us) next_us = delta;
                }
                if (next_us > 0) {
                    const uint32_t wait_ms = (uint32_t)((next_us + 999LL) / 1000LL);
                    wait_ticks = pdMS_TO_TICKS(wait_ms < 50U ? 50U : wait_ms);
                }
            }
        }
        ulTaskNotifyTake(pdTRUE, wait_ticks);
    }
}

static void event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        bool reconnect = false;
        xSemaphoreTake(s_lock, portMAX_DELAY);
        s_status.sta_connected = false;
        s_status.sta_ip[0] = 0;
        reconnect = s_sta_configured && s_status.enabled;
        if (reconnect && s_ap_fallback_at_us == 0)
            s_ap_fallback_at_us = esp_timer_get_time() + NETWORK_AP_FALLBACK_DELAY_US;
        xSemaphoreGive(s_lock);
        if (reconnect) {
            esp_wifi_connect();
            notify_network_task();
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *event = data;
        xSemaphoreTake(s_lock, portMAX_DELAY);
        s_status.sta_connected = true;
        s_ap_fallback_at_us = 0;
        s_ap_manual_until_us = 0;
        esp_ip4addr_ntoa(&event->ip_info.ip, s_status.sta_ip, sizeof(s_status.sta_ip));
        xSemaphoreGive(s_lock);
        notify_network_task();
        start_sntp_once();
        display_prod_show_wifi_present();
        telemetry_emitf("{\"type\":\"wifi\",\"state\":\"connected\",\"ip\":\"%s\"}",
                        s_status.sta_ip);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_AP_START) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        s_status.ap_ready = true;
        xSemaphoreGive(s_lock);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_AP_STOP) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        s_status.ap_ready = false;
        xSemaphoreGive(s_lock);
    }
}

static esp_err_t connect_ram(const char *ssid, const char *password)
{
    wifi_config_t config = {0};
    strlcpy((char *)config.sta.ssid, ssid, sizeof(config.sta.ssid));
    strlcpy((char *)config.sta.password, password, sizeof(config.sta.password));
    config.sta.threshold.authmode = password[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    config.sta.pmf_cfg.capable = true;
    esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &config);
    if (err != ESP_OK) return err;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_sta_configured = true;
    s_ap_fallback_at_us = esp_timer_get_time() + NETWORK_AP_FALLBACK_DELAY_US;
    xSemaphoreGive(s_lock);
    notify_network_task();
    return esp_wifi_connect();
}

esp_err_t network_prod_configure(const char *ssid, const char *password)
{
    if (ssid == NULL || password == NULL) return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const bool enabled = s_status.enabled;
    xSemaphoreGive(s_lock);
    if (!enabled || !s_wifi_started) return ESP_ERR_INVALID_STATE;
    esp_err_t err = settings_wifi_set(ssid, password);
    if (err != ESP_OK) return err;
    esp_wifi_disconnect();
    return connect_ram(ssid, password);
}

esp_err_t network_prod_enable_setup_ap(void)
{
    if (s_lock == NULL) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const bool running = s_status.enabled && s_wifi_started;
    if (running) {
        s_ap_manual_until_us = esp_timer_get_time() + NETWORK_AP_MANUAL_TIMEOUT_US;
    }
    xSemaphoreGive(s_lock);
    if (!running) return ESP_ERR_INVALID_STATE;
    notify_network_task();
    return ESP_OK;
}

esp_err_t network_prod_set_enabled(bool enabled)
{
    if (s_lock == NULL) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const bool current = s_status.enabled;
    xSemaphoreGive(s_lock);
    if (enabled == current) return ESP_OK;

    if (!enabled) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        s_sta_configured = false;
        s_ap_fallback_at_us = 0;
        s_ap_manual_until_us = 0;
        xSemaphoreGive(s_lock);
        const esp_err_t err = s_wifi_started ? esp_wifi_stop() : ESP_OK;
        if (err != ESP_OK) return err;
        xSemaphoreTake(s_lock, portMAX_DELAY);
        s_wifi_started = false;
        s_ap_active = false;
        s_status.enabled = false;
        s_status.sta_connected = false;
        s_status.ap_ready = false;
        s_status.sta_ip[0] = 0;
        xSemaphoreGive(s_lock);
        notify_network_task();
        telemetry_emitf("{\"type\":\"wifi\",\"state\":\"off\"}");
        return ESP_OK;
    }

    char ssid[33] = {0}, password[64] = {0};
    const bool has_sta = settings_wifi_get(ssid, sizeof(ssid), password, sizeof(password));
    esp_err_t err = apply_wifi_mode(!has_sta);
    if (err != ESP_OK) return err;
    err = esp_wifi_start();
    if (err != ESP_OK) return err;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_wifi_started = true;
    s_status.enabled = true;
    s_sta_configured = has_sta;
    s_ap_manual_until_us = 0;
    s_ap_fallback_at_us = has_sta ? esp_timer_get_time() + NETWORK_AP_FALLBACK_DELAY_US : 0;
    xSemaphoreGive(s_lock);

    if (has_sta) {
        err = connect_ram(ssid, password);
        if (err != ESP_OK) ESP_LOGW(TAG, "STA setup failed: %s", esp_err_to_name(err));
    } else {
        ESP_LOGI(TAG, "Setup AP %s, web http://192.168.4.1/", s_status.ap_ssid);
    }
    notify_network_task();
    return ESP_OK;
}

const char *network_prod_setup_password(void)
{
    return CONFIG_MCL02M_SETUP_AP_PASSWORD;
}

esp_err_t network_prod_init(void)
{
    network_prod_apply_timezone();
    s_lock = xSemaphoreCreateMutex();
    if (s_lock == NULL) return ESP_ERR_NO_MEM;

    /* The module's BLK0 CRC is invalid. This is RAM-only; no eFuse write. */
    static const uint8_t local_mac[6] = {0x02, 0x4d, 0x43, 0x4c, 0x02, 0x4d};
    esp_err_t err = esp_base_mac_addr_set(local_mac);
    if (err != ESP_OK) return err;
    if ((err = esp_netif_init()) != ESP_OK) return err;
    if ((err = esp_event_loop_create_default()) != ESP_OK) return err;
    if (esp_netif_create_default_wifi_ap() == NULL) return ESP_ERR_NO_MEM;
    esp_netif_t *sta = esp_netif_create_default_wifi_sta();
    if (sta == NULL) return ESP_ERR_NO_MEM;
    esp_netif_set_hostname(sta, CONFIG_MCL02M_HOSTNAME);

    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    if ((err = esp_wifi_init(&init)) != ESP_OK) return err;
    if ((err = esp_wifi_set_storage(WIFI_STORAGE_RAM)) != ESP_OK) return err;
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, event_handler, NULL));

    uint8_t ap_mac[6];
    esp_read_mac(ap_mac, ESP_MAC_WIFI_SOFTAP);
    snprintf(s_status.ap_ssid, sizeof(s_status.ap_ssid), "ZCL01M-SETUP-%02X%02X",
             ap_mac[4], ap_mac[5]);
    memset(&s_ap_config, 0, sizeof(s_ap_config));
    strlcpy((char *)s_ap_config.ap.ssid, s_status.ap_ssid, sizeof(s_ap_config.ap.ssid));
    s_ap_config.ap.ssid_len = strlen(s_status.ap_ssid);
    strlcpy((char *)s_ap_config.ap.password, CONFIG_MCL02M_SETUP_AP_PASSWORD,
            sizeof(s_ap_config.ap.password));
    s_ap_config.ap.channel = 1;
    s_ap_config.ap.max_connection = 2;
    s_ap_config.ap.authmode = strlen(CONFIG_MCL02M_SETUP_AP_PASSWORD) >= 8 ?
                              WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    if ((err = esp_wifi_set_mode(WIFI_MODE_STA)) != ESP_OK) return err;
    if (xTaskCreate(network_task, "net_ap", 3584, NULL, 2, &s_net_task) != pdPASS)
        return ESP_ERR_NO_MEM;
    app_settings_t settings;
    settings_get(&settings);
    if (settings.wifi_enabled) return network_prod_set_enabled(true);
    ESP_LOGI(TAG, "Wi-Fi is OFF; enable it from the physical Setup menu");
    return ESP_OK;
}

void network_prod_get_status(network_status_t *status)
{
    if (status == NULL || s_lock == NULL) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    *status = s_status;
    xSemaphoreGive(s_lock);
}
