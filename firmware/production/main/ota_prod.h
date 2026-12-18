#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"

/*
 * Firmware update over Wi-Fi.
 *
 * The image is written to the other stock OTA slot (the first update therefore
 * replaces the stock firmware in ota_0; a full flash backup restores it). An
 * update is accepted only while the cooker is not heating, only for an image
 * whose project name is "zcl01m_firmware", and the boot slot switches only after
 * the whole image has been verified.
 *
 * Boot guard: three consecutive crash resets (panic/watchdog) switch back to the
 * other slot if it holds a valid application.
 */
void ota_prod_boot_guard(void);

/* Snapshot for the web page. */
typedef struct {
    char running_slot[17];
    char target_slot[17];
    char target_app[32];      /* project name in the target slot, "" if empty */
    char target_version[32];
    bool target_is_stock;     /* target slot holds the stock Xiaomi firmware */
    bool busy;
} ota_prod_info_t;

void ota_prod_get_info(ota_prod_info_t *info);

/* Upload session. reason receives a short message on refusal. */
esp_err_t ota_prod_begin(size_t image_size, char *reason, size_t reason_size);
esp_err_t ota_prod_write(const void *data, size_t length, char *reason, size_t reason_size);
esp_err_t ota_prod_finish(char *reason, size_t reason_size);
void ota_prod_abort(void);

/* Restart shortly after the HTTP response has been sent. */
void ota_prod_restart_later(void);
