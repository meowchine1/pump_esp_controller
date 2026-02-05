/*
 * nvc.h
 *
 *  Created on: 5 авг. 2025 г.
 *      Author: katev
 */
#pragma once

#ifndef COMPONENTS_MY_NVS_RENAME_MY_NVS_RENAME_H_
#define COMPONENTS_MY_NVS_RENAME_MY_NVS_RENAME_H_
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#include "wifi_types.h"
int save_wifi_credentials(const char *ssid, const char *password);
int load_wifi_credentials(char *ssid_out, size_t ssid_size,
								char *pass_out, size_t pass_size);
void reset_all_nvs();
int get_password_by_ssid(const char *ssid, char *password_out);
void test_nvs_write_ONLY_FOR_TEST(void);
esp_err_t write_server_data_to_nvc(server_data_t *server_data);
#endif /* COMPONENTS_MY_NVS_RENAME_MY_NVS_RENAME_H_ */
