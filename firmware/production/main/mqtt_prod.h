#pragma once

#include <stdbool.h>

#include "esp_err.h"

/*
 * Home Assistant integration over MQTT.
 *
 * The cooker publishes its state and announces itself with MQTT discovery.
 * The only accepted command is STOP: heating can never be started, resumed or
 * changed remotely.
 */
esp_err_t mqtt_prod_init(void);

/* Re-read the broker settings and reconnect. */
void mqtt_prod_reconfigure(void);

bool mqtt_prod_connected(void);
