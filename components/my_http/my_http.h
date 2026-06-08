/*
 * my_http.h
 *
 *  Created on: 27 мая 2025 г.
 *      Author: dimer
 */

#ifndef COMPONENTS_MY_HTTP_MY_HTTP_H_
#define COMPONENTS_MY_HTTP_MY_HTTP_H_

// components/my_http/my_http.h
#pragma once


#ifdef __cplusplus
extern "C" {
#endif

#include "wifi_types.h"
#include <stdbool.h>
 

// int http_create_task (void) ;
// void http_task(void *pvParameters);
bool http_get_all_server_data(server_data_t *server_data);
bool http_send_pump_telemetry(void);
bool download_firmware(firmware_type_t firmware_type);
//bool esp_wifi_check_server_updates(bool *ota_state, const char* firmware_type);

bool esp_wifi_check_server_updates(bool *ota_state,
                                   firmware_type_t firmware_type,
                                   char *firmwarename_from_server,
                                   size_t firmwarename_size);
#ifdef __cplusplus
}
#endif
#endif /* COMPONENTS_MY_HTTP_MY_HTTP_H_ */
