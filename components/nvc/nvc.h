/*
 * nvc.h
 *
 *  Created on: 5 авг. 2025 г.
 *      Author: katev
 */
#pragma once

#ifndef COMPONENTS_NVC_NVC_H_
#define COMPONENTS_NVC_NVC_H_
#include "esp_err.h"
#include "wifi_types.h"
#include <stddef.h>
#include <stdint.h>
int save_wifi_credentials(const char *ssid, const char *password);
int load_wifi_credentials(char *ssid_out, size_t ssid_size, char *pass_out,
						  size_t pass_size);
void reset_all_nvs();
int get_password_by_ssid(const char *ssid, char *password_out);
void test_nvs_write_ONLY_FOR_TEST(void);

int nvc_write_new_version(const char *version_str);
int nvc_get_actual_version(char *bufout, size_t buf_size);

int nvc_init();

esp_err_t write_server_data_to_nvc(server_data_t *server_data);
#endif /* COMPONENTS_NVC_NVC_H_ */
