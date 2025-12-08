/*
 * my_http.h
 *
 *  Created on: 27 мая 2025 г.
 *      Author: dimer
 */

#ifndef COMPONENTS_MY_WIFI_MY_WIFI_H_
#define COMPONENTS_MY_WIFI_MY_WIFI_H_

#pragma once

#include "wifi_types.h"
#include <stdbool.h>

void esp_wifi_send_pump_telemetry(void);
void my_esp_wifi_connect(void);
void esp_wifi_init_sta(void);
bool esp_wifi_get_wifi_state(void); 
bool wifi_get_all_server_data(void);

enum OTA_Server_return_t esp_wifi_check_ota_updates(void);

#endif /* COMPONENTS_MY_WIFI_MY_WIFI_H_  */
