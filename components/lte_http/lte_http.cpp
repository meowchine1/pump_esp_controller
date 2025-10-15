/**
 * @file http_example.cpp
 * @author Daan Pape <daan@dptechnics.com>
 * @date 24 Apr 2025
 * @copyright DPTechnics bv
 * @brief Walter Modem library examples
 *
 * @section LICENSE
 *
 * Copyright (C) 2025, DPTechnics bv
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 *   1. Redistributions of source code must retain the above copyright notice,
 *      this list of conditions and the following disclaimer.
 *
 *   2. Redistributions in binary form must reproduce the above copyright
 *      notice, this list of conditions and the following disclaimer in the
 *      documentation and/or other materials provided with the distribution.
 *
 *   3. Neither the name of DPTechnics bv nor the names of its contributors may
 *      be used to endorse or promote products derived from this software
 *      without specific prior written permission.
 *
 *   4. This software, with or without modification, must only be used with a
 *      Walter board from DPTechnics bv.
 *
 *   5. Any software provided in binary form under this license must not be
 *      reverse engineered, decompiled, modified and/or disassembled.
 *
 * THIS SOFTWARE IS PROVIDED BY DPTECHNICS BV “AS IS” AND ANY EXPRESS OR IMPLIED
 * WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
 * MERCHANTABILITY, NONINFRINGEMENT, AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL DPTECHNICS BV OR CONTRIBUTORS BE LIABLE FOR ANY
 * DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
 * LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
 * ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
 * SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 *
 * @section DESCRIPTION
 *
 * This program uses the modem in Walter to make a connection to example.com
 * and querry the example page.
 */

#include <cstring>
#include <driver/uart.h>
#include <esp_log.h>
#include <esp_mac.h>

#include "WalterModem.h"
#include "cJSON.h"
#include "esp_mac.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "hal/uart_types.h"
#include "lte_http.h"
#include "mbedtls/sha256.h"
#include <memory>
#include "miniz_zip.h"

#include "my_nvs.h"
#include "pump_data.h"

/**
 * @brief Cellular APN for SIM card. Leave empty to autodetect APN.
 */
CONFIG(CELLULAR_APN, const char *, "")

/**
 * @brief http address
 */

/*CONFIG(LTE_THINGSBOARD_SERVER_NAME, const char* , THINGSBOARD_HOST)
CONFIG_UINT16(LTE_THINGSBOARD_SERVER_PORT, PYTHON_SERVER_PORT)

CONFIG(LTE_PYTHON_SERVER_NAME, const char* , PYTHON_SERVER_HOST)
CONFIG_UINT16(LTE_PYTHON_SERVER_PORT, PYTHON_SERVER_PORT)*/
/*CONFIG(SERVER_NAME, const char* , "example.com")

CONFIG_UINT16(SERVER_PORT, 80)*/
/**
 * @brief HTTP profile
 */
// CONFIG_UINT8(MODEM_HTTP_PROFILE, 1)

/*CONFIG_UINT8(THINGSBOARD_PROFILE, 1)
CONFIG_UINT8(PYTHON_SERVER_PROFILE, 2)*/

static constexpr const uint8_t PYTHON_SERVER_PROFILE = 2;
static constexpr const uint8_t THINGSBOARD_PROFILE = 1;

static constexpr const char *LTE_THINGSBOARD_SERVER_NAME =
	CONFIG_LTE_THINGSBOARD_SERVER_NAME;
static constexpr const uint16_t LTE_THINGSBOARD_SERVER_PORT =
	CONFIG_LTE_THINGSBOARD_SERVER_PORT;
static constexpr const char *LTE_PYTHON_SERVER_NAME =
	CONFIG_LTE_PYTHON_SERVER_NAME;
static constexpr const uint16_t LTE_PYTHON_SERVER_PORT =
	CONFIG_LTE_PYTHON_SERVER_PORT;

/*#define THINGSBOARD_PROFILE 1
#define PYTHON_SERVER_PROFILE 2*/

/**
 * @brief Time delay in ms of data sent to the http server.
 */
CONFIG_UINT16(SEND_DELAY_MS, 10000)

/**
 * @brief The Max Receive Attempt amount
 */
CONFIG_UINT16(MAX_RECEIVE_COUNT, 3)

/**
 * @brief ESP-IDF log prefix.
 */
static constexpr const char *TAG = "LTE";

/**
 * @brief The modem instance.
 */
WalterModem modem;

/**
 * @brief The buffer to transmit to the HTTP server. The first 6 bytes will be
 * the MAC address of the Walter this code is running on.
 */
uint8_t dataBuf[8] = {0};

/**
 * @brief Buffer for incoming HTTP response
 */
uint8_t incomingBuf[2500] = {0};

/**
 * @brief The counter used in the ping packets.
 */
uint16_t counter = 0;

/**
 * @brief This function checks if we are connected to the lte network
 *
 * @return True when connected, False otherwise
 */
bool lteConnected() {
	WalterModemNetworkRegState regState = modem.getNetworkRegState();
	return (regState == WALTER_MODEM_NETWORK_REG_REGISTERED_HOME ||
			regState == WALTER_MODEM_NETWORK_REG_REGISTERED_ROAMING);
}

/**
 * @brief This function waits for the modem to be connected to the Lte network.
 * @return true if the connected, else false on timeout.
 */
bool waitForNetwork() {
	/* Wait for the network to become available */
	int timeout = 0;
	while (!lteConnected()) {
		vTaskDelay(pdMS_TO_TICKS(1000));
		timeout += 1;
		if (timeout > 300)
			return false;
	}
	ESP_LOGI(TAG, "Connected to the network");
	return true;
}

/**
 * @brief This function tries to connect the modem to the cellular network.
 * @return true if the connection attempt is successful, else false.
 */
bool lteConnect() {
	if (modem.setOpState(WALTER_MODEM_OPSTATE_NO_RF)) {
		ESP_LOGI(TAG, "Successfully set operational state to NO RF");
	} else {
		ESP_LOGI(TAG, "Could not set operational state to NO RF");
		return false;
	}

	/* Create PDP context */
	if (modem.definePDPContext(1, CELLULAR_APN)) {
		ESP_LOGI(TAG, "Created PDP context");
	} else {
		ESP_LOGI(TAG, "Could not create PDP context");
		return false;
	}

	/* Set the operational state to full */
	if (modem.setOpState(WALTER_MODEM_OPSTATE_FULL)) {
		ESP_LOGI(TAG, "Successfully set operational state to FULL");
	} else {
		ESP_LOGI(TAG, "Could not set operational state to FULL");
		return false;
	}

	/* Set the network operator selection to automatic */
	if (modem.setNetworkSelectionMode(
			WALTER_MODEM_NETWORK_SEL_MODE_AUTOMATIC)) {
		ESP_LOGI(TAG, "Network selection mode to was set to automatic");
	} else {
		ESP_LOGI(TAG, "Could not set the network selection mode to automatic");
		return false;
	}

	return waitForNetwork();
}
 
#define CTBUF_SIZE 32
#define RESPBUF_SIZE 1024
bool lte_http_get_all_server_data(server_data_t *server_data) {

	if (esp_read_mac(mac, ESP_MAC_WIFI_STA) != ESP_OK) {
		ESP_LOGE(TAG, "Failed to get MAC");
		return false;
	}
	snprintf(mac_value, sizeof(mac_value), "%02X:%02X:%02X:%02X:%02X:%02X",
			 mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
	char url[100];
	snprintf(url, sizeof(url), "%s%s", GET_STR_WALTER, mac_value);
	ESP_LOGI(TAG, "Request URL: %s", url);

	// === Выделение буферов в куче ===
	WalterModemRsp *rsp = new WalterModemRsp();		// нули автоматически
	char *ctbuf = new char[CTBUF_SIZE]();			// нули
	uint8_t *respBuf = new uint8_t[RESPBUF_SIZE](); // нули

	if (!modem.httpQuery(PYTHON_SERVER_PROFILE, url,
						 WALTER_MODEM_HTTP_QUERY_CMD_GET, ctbuf, CTBUF_SIZE)) {
		ESP_LOGE(TAG, "GET %s failed (query)", url);
		delete rsp;
		delete[] ctbuf;
		delete[] respBuf;
		return false;
	}

	ESP_LOGI(TAG, "GET %s sent, waiting response...", url);

	short attempts = MAX_RECEIVE_COUNT;
	while (attempts--) {
		if (modem.httpDidRing(PYTHON_SERVER_PROFILE, respBuf, RESPBUF_SIZE,
							  rsp)) {
			ESP_LOGI(TAG, "status code: %d", rsp->data.httpResponse.httpStatus);
			ESP_LOGI(TAG, "content type: %s", ctbuf);

			// гарантируем, что JSON будет null-terminated
			size_t len = strnlen((char *)respBuf, RESPBUF_SIZE);
			if (len < RESPBUF_SIZE) {
				respBuf[len] = '\0';
			} else {
				respBuf[RESPBUF_SIZE - 1] = '\0';
			}

			ESP_LOGI(TAG, "response: %s", (char *)respBuf);

			// === JSON parsing ===
			cJSON *root = cJSON_Parse((char *)respBuf);
			if (!root) {
				ESP_LOGE(TAG, "JSON parse failed");
				delete rsp;
				delete[] ctbuf;
				delete[] respBuf;
				return false;
			}

#define COPY_STR_FIELD(json_name, field)                                       \
	do {                                                                       \
		cJSON *item = cJSON_GetObjectItem(root, json_name);                    \
		if (item && cJSON_IsString(item)) {                                    \
			size_t maxlen = sizeof(server_data->field);                        \
			strncpy(server_data->field, item->valuestring, maxlen - 1);        \
			server_data->field[maxlen - 1] = '\0';                             \
		} else {                                                               \
			server_data->field[0] = '\0';                                      \
		}                                                                      \
	} while (0)
			COPY_STR_FIELD("mac", mac_val);
			COPY_STR_FIELD("location", location);
			COPY_STR_FIELD("pumpname", pumpname);
			COPY_STR_FIELD("sernum", sernum);
			COPY_STR_FIELD("token", token);

			strncpy(token, server_data->token, sizeof(token) - 1);
			token[sizeof(token) - 1] = '\0';

			cJSON *utc_item = cJSON_GetObjectItem(root, "utc");
			if (utc_item && cJSON_IsNumber(utc_item)) {
				server_data->utc = (uint32_t)utc_item->valuedouble;
				utc_update(server_data->utc);
			}

			// массив WiFi
			server_data->cred_count = 0;
			cJSON *wifi_array = cJSON_GetObjectItem(root, "wifi_credentials");
			if (wifi_array && cJSON_IsArray(wifi_array)) {
				int count = cJSON_GetArraySize(wifi_array);
				if (count > MAX_WIFI)
					count = MAX_WIFI;

				for (int i = 0; i < count; i++) {
					cJSON *wifi_item = cJSON_GetArrayItem(wifi_array, i);
					wifi_cred_t *cred = &server_data->wifi_credentials[i];

					cJSON *ssid = cJSON_GetObjectItem(wifi_item, "ssid");
					if (ssid && cJSON_IsString(ssid)) {
						strncpy(cred->ssid, ssid->valuestring,
								sizeof(cred->ssid) - 1);
						cred->ssid[sizeof(cred->ssid) - 1] = '\0';
					} else {
						cred->ssid[0] = '\0';
					}

					cJSON *pwd = cJSON_GetObjectItem(wifi_item, "password");
					if (pwd && cJSON_IsString(pwd)) {
						uint8_t decrypted[128];
						size_t decrypted_len = 0;
						if (decrypt_aes_ctr_base64(pwd->valuestring, decrypted,
												   &decrypted_len) == 0) {
							if (decrypted_len >= sizeof(cred->password))
								decrypted_len = sizeof(cred->password) - 1;
							memcpy(cred->password, decrypted, decrypted_len);
							cred->password[decrypted_len] = '\0';
						} else {
							cred->password[0] = '\0';
						}
					} else {
						cred->password[0] = '\0';
					}

					server_data->cred_count++;
				}
			}

			cJSON_Delete(root);
			delete rsp;
			delete[] ctbuf;
			delete[] respBuf;
			return true;
		}
		vTaskDelay(pdMS_TO_TICKS(50));
	}

	ESP_LOGW(TAG, "GET %s no response", url);

	delete rsp;
	delete[] ctbuf;
	delete[] respBuf;
	return false;
}

bool lte_http_rest_with_url(void) {
	WalterModemRsp *rsp = new WalterModemRsp(); // нули автоматически
	char *ctbuf = new char[32]();				// нули
	uint8_t *respBuf = new uint8_t[MAX_HTTP_OUTPUT_BUFFER + 1](); // нули

	// Формируем тело запроса
	char body[128];
	get_http_pump_data(body, sizeof(body));
	ESP_LOGI(TAG, "HTTP body: %s", body);

	// Отправляем POST
	bool ok = modem.httpSend(THINGSBOARD_PROFILE,			  // ID профиля
							 token,							  // путь
							 (uint8_t *)body, strlen(body),	  // тело запроса
							 WALTER_MODEM_HTTP_SEND_CMD_POST, // тип POST
							 WALTER_MODEM_HTTP_POST_PARAM_JSON, ctbuf,
							 32,				// буфер для content-type
							 rsp,				// структура ответа
							 nullptr, nullptr); // без callback

	if (!ok) {
		ESP_LOGE(TAG, "POST %s failed (httpSend)", token);
		delete rsp;
		delete[] ctbuf;
		delete[] respBuf;
		return false;
	}

	ESP_LOGI(TAG, "POST %s sent, waiting response...", token);

	short attempts = MAX_RECEIVE_COUNT;
	while (attempts--) {
		if (modem.httpDidRing(THINGSBOARD_PROFILE, respBuf,
							  MAX_HTTP_OUTPUT_BUFFER + 1, rsp)) {
			ESP_LOGI(TAG, "status code: %d", rsp->data.httpResponse.httpStatus);
			ESP_LOGI(TAG, "content type: %s", ctbuf);
			ESP_LOGI(TAG, "response: %s", respBuf);
			delete rsp;
			delete[] ctbuf;
			delete[] respBuf;
			return true;
		}
		vTaskDelay(pdMS_TO_TICKS(SEND_DELAY_MS));
	}

	ESP_LOGW(TAG, "POST %s no response", token);
	delete rsp;
	delete[] ctbuf;
	delete[] respBuf;
	return false;
}

#define PYTHON_SERVER_PROFILE 1
#define OTA_PATH "/firmware.bin"
// SHA256 ожидаемой прошивки
const uint8_t expected_sha256[32] = {0x12, 0x34, 0x56, 0x78, /* … */ 0x90};

// Проверка SHA256 OTA раздела
bool verify_partition_sha256(const esp_partition_t *partition) {
	mbedtls_sha256_context ctx;
	mbedtls_sha256_init(&ctx);
	mbedtls_sha256_starts(&ctx, 0);

	uint8_t buf[OTA_BUFFER_SIZE];
	size_t offset = 0;
	esp_err_t err;

	while (true) {
		err = esp_partition_read(partition, offset, buf, sizeof(buf));
		if (err != ESP_OK)
			break;
		mbedtls_sha256_update(&ctx, buf, sizeof(buf));
		offset += sizeof(buf);
	}

	uint8_t calc[32];
	mbedtls_sha256_finish(&ctx, calc);
	mbedtls_sha256_free(&ctx);

	return memcmp(calc, expected_sha256, 32) == 0;
}
#define OTA_ZIP_MAX_SIZE (1024 * 1024)		 // 1 MB (размер получаемого zip)
#define OTA_UNZIP_MAX_SIZE (3 * 1024 * 1024) // 3 MB (распакованный объём)
#define FIRMWARE_FILENAME_SUFFIX "_firmware.bin"
#define BOOTLOADER_FILENAME_SUFFIX "_bootloader.bin"
#define PARTITION_FILENAME_SUFFIX "_partition_table.bin"
void update_firmware_ota() {
	ESP_LOGI(TAG, "Starting OTA via WalterModem...");

	WalterModemRsp *rsp = new WalterModemRsp;
	char *ctbuf = new char[LAST_FIRMWARE_CTBUF_SIZE]();
	uint8_t *respBuf = new uint8_t[OTA_ZIP_MAX_SIZE]();

	// === 1. Загрузка ZIP ===
	ESP_LOGI(TAG, "Downloading ZIP firmware package...");

	if (!modem.httpQuery(PYTHON_SERVER_PROFILE, GET_LAST_FIRMWARE,
						 WALTER_MODEM_HTTP_QUERY_CMD_GET, ctbuf,
						 LAST_FIRMWARE_CTBUF_SIZE, nullptr, rsp)) {
		ESP_LOGE(TAG, "HTTP GET failed");
		delete rsp;
		delete[] ctbuf;
		delete[] respBuf;
		return;
	}

	size_t total_size = rsp->data.httpResponse.contentLength;
	if (total_size == 0 || total_size > OTA_ZIP_MAX_SIZE) {
		ESP_LOGE(TAG, "Invalid content length: %u bytes", (unsigned)total_size);
		delete rsp;
		delete[] ctbuf;
		delete[] respBuf;
		return;
	}

	size_t received = 0;
	int timeout = 100;
	while (timeout-- && received < total_size) {
		int len = modem.httpDidRing(PYTHON_SERVER_PROFILE, respBuf + received,
									OTA_ZIP_MAX_SIZE - received, rsp);
		if (len > 0) {
			received += len;
			ESP_LOGI(TAG, "Received %u / %u bytes", (unsigned)received,
					 (unsigned)total_size);
		} else {
			vTaskDelay(pdMS_TO_TICKS(50));
		}
	}

	if (received < total_size) {
		ESP_LOGE(TAG,
				 "Download incomplete: received %u bytes, expected %u bytes",
				 (unsigned)received, (unsigned)total_size);
		delete rsp;
		delete[] ctbuf;
		delete[] respBuf;
		return;
	}

	ESP_LOGI(TAG, "ZIP total size: %u bytes", (unsigned)received);

	// === 2. Распаковка ZIP ===
	mz_zip_archive zip;
	memset(&zip, 0, sizeof(zip));
	if (!mz_zip_reader_init_mem(&zip, respBuf, received, 0)) {
		ESP_LOGE(TAG, "Failed to init ZIP reader");
		delete rsp;
		delete[] ctbuf;
		delete[] respBuf;
		return;
	}

	void *firmware_data = nullptr;
	size_t firmware_size = 0;
	char filename[128];

	int num_files = (int)mz_zip_reader_get_num_files(&zip);
	ESP_LOGI(TAG, "ZIP contains %d files", num_files);

	for (int i = 0; i < num_files; i++) {
		mz_zip_reader_get_filename(&zip, i, filename, sizeof(filename));
		ESP_LOGI(TAG, "Found file: %s", filename);

		if (strstr(filename, FIRMWARE_FILENAME_SUFFIX)) {
			firmware_data =
				mz_zip_reader_extract_to_heap(&zip, i, &firmware_size, 0);
			ESP_LOGI(TAG, "Extracted firmware (%u bytes)",
					 (unsigned)firmware_size);
		} else if (strstr(filename, BOOTLOADER_FILENAME_SUFFIX)) {
			ESP_LOGI(TAG, "Skipping bootloader: %s", filename);
		} else if (strstr(filename, PARTITION_FILENAME_SUFFIX)) {
			ESP_LOGI(TAG, "Skipping partition table: %s", filename);
		}
	}

	mz_zip_reader_end(&zip);

	if (!firmware_data || firmware_size == 0) {
		ESP_LOGE(TAG, "Firmware file not found or empty in ZIP");
		delete rsp;
		delete[] ctbuf;
		delete[] respBuf;
		return;
	}

	// === 3. OTA обновление ===
	const esp_partition_t *ota_partition =
		esp_ota_get_next_update_partition(NULL);
	if (!ota_partition) {
		ESP_LOGE(TAG, "No OTA partition found");
		free(firmware_data);
		delete rsp;
		delete[] ctbuf;
		delete[] respBuf;
		return;
	}

	esp_ota_handle_t ota_handle;
	if (esp_ota_begin(ota_partition, OTA_SIZE_UNKNOWN, &ota_handle) != ESP_OK) {
		ESP_LOGE(TAG, "esp_ota_begin failed");
		free(firmware_data);
		delete rsp;
		delete[] ctbuf;
		delete[] respBuf;
		return;
	}

	if (esp_ota_write(ota_handle, firmware_data, firmware_size) != ESP_OK) {
		ESP_LOGE(TAG, "esp_ota_write failed");
		esp_ota_end(ota_handle);
		free(firmware_data);
		delete rsp;
		delete[] ctbuf;
		delete[] respBuf;
		return;
	}

	free(firmware_data);

	if (esp_ota_end(ota_handle) != ESP_OK) {
		ESP_LOGE(TAG, "esp_ota_end failed");
		delete rsp;
		delete[] ctbuf;
		delete[] respBuf;
		return;
	}

	if (esp_ota_set_boot_partition(ota_partition) != ESP_OK) {
		ESP_LOGE(TAG, "esp_ota_set_boot_partition failed");
		delete rsp;
		delete[] ctbuf;
		delete[] respBuf;
		return;
	}

	ESP_LOGI(TAG, "OTA update completed successfully. Rebooting...");
	delete rsp;
	delete[] ctbuf;
	delete[] respBuf;
	esp_restart();
}

extern char version_from_nvs[15];
bool check_server_for_update() {
	ESP_LOGI(TAG, "Checking server for firmware update...");

	WalterModemRsp *rsp = new WalterModemRsp;
	char *ctbuf = new char[LAST_FIRMWARE_VERSION_CTBUF_SIZE]();
	uint8_t *respBuf = new uint8_t[LAST_FIRMWARE_VERSION_RESPBUF_SIZE]();

	if (!modem.httpQuery(PYTHON_SERVER_PROFILE, GET_LAST_FIRMWARE_VERSION,
						 WALTER_MODEM_HTTP_QUERY_CMD_GET, ctbuf,
						 LAST_FIRMWARE_VERSION_CTBUF_SIZE, nullptr, rsp)) {
		ESP_LOGE(TAG, "GET_LAST_FIRMWARE_VERSION HTTP query failed");
		delete rsp;
		delete[] ctbuf;
		delete[] respBuf;
		return false;
	}

	int attempts = 10;
	bool success = false;

	while (attempts--) {
		if (modem.httpDidRing(PYTHON_SERVER_PROFILE, respBuf,
							  LAST_FIRMWARE_VERSION_RESPBUF_SIZE, rsp)) {
			ESP_LOGI(TAG, "HTTP status: %d", rsp->data.httpResponse.httpStatus);
			ESP_LOGI(TAG, "Content-Type: %s", ctbuf);

			size_t len =
				strnlen((char *)respBuf, LAST_FIRMWARE_VERSION_RESPBUF_SIZE);
			if (len < LAST_FIRMWARE_VERSION_RESPBUF_SIZE)
				respBuf[len] = '\0';
			else
				respBuf[RESPBUF_SIZE - 1] = '\0';

			ESP_LOGI(TAG, "Response: %s", (char *)respBuf);

			// === 2. Парсим JSON ===
			cJSON *root = cJSON_Parse((char *)respBuf);
			if (!root) {
				ESP_LOGE(TAG, "JSON parse failed");
				break;
			}

			cJSON *ver = cJSON_GetObjectItem(root, "version");
			if (!ver || !cJSON_IsString(ver)) {
				ESP_LOGE(TAG, "No 'version' field in JSON");
				cJSON_Delete(root);
				break;
			}

			const char *server_version = ver->valuestring;
			ESP_LOGI(TAG, "Server firmware version: %s  version_from_nvs %s",
					 server_version, version_from_nvs);

			// === 3. Сравнение версий ===

			if (strcmp(server_version, version_from_nvs) != 0) {
				int s_major = 0, s_minor = 0, s_patch = 0;
				int n_major = 0, n_minor = 0, n_patch = 0;

				// Парсим строки версий (ожидается формат "X.Y.Z")
				if (sscanf(server_version, "%d.%d.%d", &s_major, &s_minor,
						   &s_patch) == 3 &&
					sscanf(version_from_nvs, "%d.%d.%d", &n_major, &n_minor,
						   &n_patch) == 3) {

					bool update_required = false;

					if (s_major > n_major)
						update_required = true;
					else if (s_major == n_major && s_minor > n_minor)
						update_required = true;
					else if (s_major == n_major && s_minor == n_minor &&
							 s_patch > n_patch)
						update_required = true;

					if (update_required) {
						nvs_write_new_version(server_version);
						ESP_LOGI(TAG, "Update available: %s -> %s",
								 version_from_nvs, server_version);
						success = true;
					} else {
						ESP_LOGI(TAG, "Firmware is up-to-date (%s)",
								 version_from_nvs);
					}

				} else {
					ESP_LOGW(TAG,
							 "Invalid version format: server='%s', nvs='%s'",
							 server_version, version_from_nvs);
				}

			} else {
				ESP_LOGI(TAG, "Firmware is up-to-date (%s)", version_from_nvs);
			}

			cJSON_Delete(root);
			break;
		}
		vTaskDelay(pdMS_TO_TICKS(50));
	}

	delete rsp;
	delete[] ctbuf;
	delete[] respBuf;

	return success;
}

// Задача проверки обновлений
void check_ota_updates_task(void *pvParameter) {
	while (true) {
		ESP_LOGI(TAG, "Checking for OTA updates...");
		if (check_server_for_update()) {
			ESP_LOGI(TAG, "Update available! Starting OTA...");
			update_firmware_ota();
		} else {
			ESP_LOGI(TAG, "No updates available.");
		}
		vTaskDelay(pdMS_TO_TICKS(10000)); // проверка каждые 10 секунд
	}
	vTaskDelete(NULL);
}

void lte_http_sender_task(void *arg) {
	ESP_LOGI(TAG, "http_sender_task start");
	lte_http_rest_with_url();
	vTaskDelete(NULL);
}

int run_lte_http_task(void) {
	BaseType_t xReturned = xTaskCreate(
		lte_http_sender_task, "lte_http_sender_task", 8192, NULL, 5, NULL);
	if (xReturned != pdPASS) {
		ESP_LOGE(TAG, "Failed to create HTTP http_sender_task %d", xReturned);
		return 1;
	}

	return 0;
}

extern "C" bool lte_main() {
	ESP_LOGI(TAG, "WalterModem http example v1.0.0");
	esp_read_mac(dataBuf, ESP_MAC_WIFI_STA);
	ESP_LOGI(TAG, "Walter's MAC is: %02X:%02X:%02X:%02X:%02X:%02X", dataBuf[0],
			 dataBuf[1], dataBuf[2], dataBuf[3], dataBuf[4], dataBuf[5]);

	/* Initialize the modem */
	if (WalterModem::begin(UART_NUM_2)) {
		ESP_LOGI(TAG, "Successfully initialized modem");
	} else {
		ESP_LOGE(TAG, "Could not initialize modem");
		return false;
	}

	/* Connect the modem to the lte network */
	if (!lteConnect()) {
		ESP_LOGE(TAG, "Could Not Connect to LTE");
		return false;
	}

	ESP_LOGI(TAG,
			 "LTE_PYTHON_SERVER_NAME=%s\tLTE_PYTHON_SERVER_PORT=%u\tLTE_"
			 "THINGSBOARD_SERVER_NAME=%s\tLTE_THINGSBOARD_SERVER_PORT=%u",
			 CONFIG_LTE_PYTHON_SERVER_NAME, CONFIG_LTE_PYTHON_SERVER_PORT,
			 CONFIG_LTE_THINGSBOARD_SERVER_NAME,
			 CONFIG_LTE_THINGSBOARD_SERVER_PORT);

	if (!modem.httpConfigProfile(PYTHON_SERVER_PROFILE, LTE_PYTHON_SERVER_NAME,
								 LTE_PYTHON_SERVER_PORT)) {
		ESP_LOGE(TAG, "Could not configure the PYTHON_SERVER_PROFILE");
		return false;
	}

	xTaskCreate(check_ota_updates_task, "check_ota_updates_task", 8192, NULL, 5,
				NULL);

	if (!modem.httpConfigProfile(THINGSBOARD_PROFILE,
								 LTE_THINGSBOARD_SERVER_NAME,
								 LTE_THINGSBOARD_SERVER_PORT)) {
		ESP_LOGE(TAG, "Could not configure the THINGSBOARD_PROFILE");
		return false;
	}

	ESP_LOGI(TAG, "LTE modem initialized and HTTP profile configured");

	return true;
}
