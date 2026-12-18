#include "ota_prod.h"

#include <stdio.h>
#include <string.h>

#include "cooking_engine.h"
#include "esp_app_desc.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"

#define PROJECT_NAME "zcl01m_firmware"
#define STOCK_PROJECT_NAME "miio_app"
#define BOOT_GUARD_MAGIC 0x5A43424FU  /* "ZCBO" */
#define BOOT_GUARD_LIMIT 3U
#define HEALTHY_AFTER_US (60LL * 1000000LL)
/* esp_image_header_t (24) + first segment header (8), then esp_app_desc_t. */
#define APP_DESC_OFFSET 32U
#define APP_DESC_MIN_BYTES (APP_DESC_OFFSET + 80U)

static const char *TAG = "ota";

static RTC_NOINIT_ATTR uint32_t s_guard_magic;
static RTC_NOINIT_ATTR uint32_t s_guard_failures;

static esp_ota_handle_t s_handle;
static const esp_partition_t *s_target;
static size_t s_expected;
static size_t s_written;
static bool s_busy;
static bool s_header_checked;
static esp_timer_handle_t s_healthy_timer;

static void set_reason(char *reason, size_t size, const char *text)
{
    if (reason != NULL && size > 0) strlcpy(reason, text, size);
}

static bool crash_reset(esp_reset_reason_t reason)
{
    return reason == ESP_RST_PANIC || reason == ESP_RST_INT_WDT ||
           reason == ESP_RST_TASK_WDT || reason == ESP_RST_WDT;
}

static void healthy(void *arg)
{
    (void)arg;
    s_guard_failures = 0;
    ESP_LOGI(TAG, "boot marked healthy");
}

void ota_prod_boot_guard(void)
{
    const esp_reset_reason_t reason = esp_reset_reason();
    if (s_guard_magic != BOOT_GUARD_MAGIC) {
        s_guard_magic = BOOT_GUARD_MAGIC;
        s_guard_failures = 0;
    }
    s_guard_failures = crash_reset(reason) ? s_guard_failures + 1U : 0U;

    if (s_guard_failures >= BOOT_GUARD_LIMIT) {
        const esp_partition_t *other = esp_ota_get_next_update_partition(NULL);
        esp_app_desc_t desc;
        if (other != NULL && esp_ota_get_partition_description(other, &desc) == ESP_OK) {
            ESP_LOGE(TAG, "%u crash resets: switching to %s (%s %s)",
                     (unsigned)s_guard_failures, other->label, desc.project_name, desc.version);
            s_guard_failures = 0;
            if (esp_ota_set_boot_partition(other) == ESP_OK) esp_restart();
        }
        ESP_LOGE(TAG, "%u crash resets and no valid fallback slot", (unsigned)s_guard_failures);
    }

    const esp_timer_create_args_t args = {.callback = healthy, .name = "boot_ok"};
    if (esp_timer_create(&args, &s_healthy_timer) == ESP_OK)
        esp_timer_start_once(s_healthy_timer, HEALTHY_AFTER_US);
}

static void slot_label(const esp_partition_t *part, char *out, size_t size)
{
    if (part == NULL) {
        strlcpy(out, "-", size);
        return;
    }
    strlcpy(out, part->subtype == ESP_PARTITION_SUBTYPE_APP_OTA_0 ? "ota_0" :
                 part->subtype == ESP_PARTITION_SUBTYPE_APP_OTA_1 ? "ota_1" : part->label,
            size);
}

void ota_prod_get_info(ota_prod_info_t *info)
{
    if (info == NULL) return;
    memset(info, 0, sizeof(*info));
    slot_label(esp_ota_get_running_partition(), info->running_slot, sizeof(info->running_slot));
    const esp_partition_t *target = esp_ota_get_next_update_partition(NULL);
    slot_label(target, info->target_slot, sizeof(info->target_slot));
    esp_app_desc_t desc;
    if (target != NULL && esp_ota_get_partition_description(target, &desc) == ESP_OK) {
        strlcpy(info->target_app, desc.project_name, sizeof(info->target_app));
        strlcpy(info->target_version, desc.version, sizeof(info->target_version));
        info->target_is_stock = strcmp(desc.project_name, STOCK_PROJECT_NAME) == 0;
    }
    info->busy = s_busy;
}

static bool cooker_idle(void)
{
    cooker_snapshot_t s;
    cooking_engine_get_snapshot(&s);
    switch (s.state) {
    case COOK_STATE_SLEEP:
    case COOK_STATE_IDLE:
    case COOK_STATE_READY:
    case COOK_STATE_COMPLETE:
    case COOK_STATE_FAULT:
        return true;
    default:
        return false;
    }
}

esp_err_t ota_prod_begin(size_t image_size, char *reason, size_t reason_size)
{
    if (s_busy) {
        set_reason(reason, reason_size, "update already running");
        return ESP_ERR_INVALID_STATE;
    }
    if (!cooker_idle()) {
        set_reason(reason, reason_size, "stop cooking before updating");
        return ESP_ERR_INVALID_STATE;
    }
    s_target = esp_ota_get_next_update_partition(NULL);
    if (s_target == NULL) {
        set_reason(reason, reason_size, "no OTA slot");
        return ESP_ERR_NOT_FOUND;
    }
    if (image_size < APP_DESC_MIN_BYTES || image_size > s_target->size) {
        set_reason(reason, reason_size, "image size does not fit the slot");
        return ESP_ERR_INVALID_SIZE;
    }
    const esp_err_t err = esp_ota_begin(s_target, OTA_WITH_SEQUENTIAL_WRITES, &s_handle);
    if (err != ESP_OK) {
        set_reason(reason, reason_size, esp_err_to_name(err));
        return err;
    }
    s_expected = image_size;
    s_written = 0;
    s_header_checked = false;
    s_busy = true;
    ESP_LOGW(TAG, "update started: %u bytes -> %s", (unsigned)image_size, s_target->label);
    return ESP_OK;
}

esp_err_t ota_prod_write(const void *data, size_t length, char *reason, size_t reason_size)
{
    if (!s_busy) return ESP_ERR_INVALID_STATE;
    if (!s_header_checked) {
        /* The first chunk of every upload is at least APP_DESC_MIN_BYTES long. */
        const uint8_t *bytes = data;
        const esp_app_desc_t *desc = (const esp_app_desc_t *)(bytes + APP_DESC_OFFSET);
        if (length < APP_DESC_MIN_BYTES || bytes[0] != 0xE9 ||
            desc->magic_word != ESP_APP_DESC_MAGIC_WORD ||
            strncmp(desc->project_name, PROJECT_NAME, sizeof(desc->project_name)) != 0) {
            set_reason(reason, reason_size, "not a ZCL01M firmware image");
            ota_prod_abort();
            return ESP_ERR_INVALID_VERSION;
        }
        s_header_checked = true;
    }
    if (s_written + length > s_expected) {
        set_reason(reason, reason_size, "image longer than announced");
        ota_prod_abort();
        return ESP_ERR_INVALID_SIZE;
    }
    const esp_err_t err = esp_ota_write(s_handle, data, length);
    if (err != ESP_OK) {
        set_reason(reason, reason_size, esp_err_to_name(err));
        ota_prod_abort();
        return err;
    }
    s_written += length;
    return ESP_OK;
}

esp_err_t ota_prod_finish(char *reason, size_t reason_size)
{
    if (!s_busy) return ESP_ERR_INVALID_STATE;
    if (s_written != s_expected) {
        set_reason(reason, reason_size, "incomplete image");
        ota_prod_abort();
        return ESP_ERR_INVALID_SIZE;
    }
    /* esp_ota_end verifies the image (checksum and SHA-256) before it can boot. */
    esp_err_t err = esp_ota_end(s_handle);
    s_busy = false;
    if (err != ESP_OK) {
        set_reason(reason, reason_size, err == ESP_ERR_OTA_VALIDATE_FAILED ?
                   "image verification failed" : esp_err_to_name(err));
        return err;
    }
    err = esp_ota_set_boot_partition(s_target);
    if (err != ESP_OK) {
        set_reason(reason, reason_size, esp_err_to_name(err));
        return err;
    }
    ESP_LOGW(TAG, "update verified, next boot from %s", s_target->label);
    return ESP_OK;
}

void ota_prod_abort(void)
{
    if (s_busy) esp_ota_abort(s_handle);
    s_busy = false;
}

static void restart_now(void *arg)
{
    (void)arg;
    esp_restart();
}

void ota_prod_restart_later(void)
{
    static esp_timer_handle_t timer;
    const esp_timer_create_args_t args = {.callback = restart_now, .name = "ota_restart"};
    if (timer == NULL && esp_timer_create(&args, &timer) != ESP_OK) esp_restart();
    esp_timer_start_once(timer, 1500000);
}
