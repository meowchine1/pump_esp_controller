/*
 * my_nvs.h
 *
 *  Created on: 5 авг. 2025 г.
 *      Author: katev
 */

#pragma once
#ifndef COMPONENTS_MY_NVS_MY_NVS_H_
#define COMPONENTS_MY_NVS_MY_NVS_H_

#include "esp_err.h"
#include "wifi_types.h"
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t nvs_init(void);
int save_wifi_credentials(const char *ssid, const char *password);
int load_wifi_credentials(char *ssid_out, size_t ssid_size,
                          char *pass_out, size_t pass_size);
void reset_all_nvs(void);
int get_password_by_ssid(const char *ssid, char *password_out);
void test_nvs_write_ONLY_FOR_TEST(void);

int nvs_write_new_version(const char *version_str);
int nvs_get_firmware_version(void);

#ifdef __cplusplus
}
#endif

#endif /* COMPONENTS_MY_NVS_MY_NVS_H_ */
