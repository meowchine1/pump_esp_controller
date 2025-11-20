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
#include "miniz_zip.h"
#include <memory>

#include "my_nvs.h"
#include "pump_data.h"

#include "esp_spiffs.h"
#include "esp_vfs.h"
#include <stdio.h>

#include <inttypes.h>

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

// #define THINGSBOARD_PROFILE 1
// #define PYTHON_SERVER_PROFILE 2

/**
 * @brief Time delay in ms of data sent to the http server.
 */
CONFIG_UINT16(SEND_DELAY_MS, 10000)

/**
 * @brief The Max Receive Attempt amount
 */
CONFIG_UINT16(MAX_RECEIVE_COUNT, 10)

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

	short attempts = 50;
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

	short attempts = 50;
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

const uint8_t expected_sha256[32] = {0x12, 0x34, 0x56, 0x78, /* … */ 0x90};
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

#define OTA_ZIP_MAX_SIZE (3 * 1024 * 1024)	 // 1 MB (размер получаемого zip)
#define OTA_UNZIP_MAX_SIZE (6 * 1024 * 1024) // 3 MB (распакованный объём)
#define FIRMWARE_FILENAME_SUFFIX "_firmware.bin"

bool get_server_firmware_sha256(char *out_sha, size_t sha_len) {
	if (!out_sha || sha_len < 65)
		return false;

	WalterModemRsp *rsp = new WalterModemRsp;
	bool ok = modem.httpQuery(PYTHON_SERVER_PROFILE, GET_SHA256_FIRMWARE,
							  WALTER_MODEM_HTTP_QUERY_CMD_GET, nullptr, 0,
							  nullptr, rsp);

	if (!ok) {
		ESP_LOGE("OTA", "Failed HTTP request for SHA256, modem result=%d",
				 rsp->result);
		delete rsp;
		return false;
	}

	uint8_t buf[128] = {0};
	int timeout = 60;
	bool got = false;

	while (timeout--) {
		if (modem.httpDidRing(PYTHON_SERVER_PROFILE, buf, sizeof(buf), rsp)) {
			uint16_t n = rsp->data.httpResponse.contentLength;
			if (n > 0 && n < sha_len) {
				buf[n] = 0; // safety
				// Убираем \r и \n
				for (int i = 0; i < n; i++) {
					if (buf[i] == '\r' || buf[i] == '\n') {
						buf[i] = 0;
						break;
					}
				}
				strncpy(out_sha, (char *)buf, sha_len);
				got = true;
			}
			break;
		}
		vTaskDelay(pdMS_TO_TICKS(50));
	}

	delete rsp;
	return got;
}

bool calc_file_sha256(char *out_sha_hex, size_t out_len) {
	if (!out_sha_hex || out_len < 65)
		return false;

	FILE *f = fopen(FIRMWARE_FILE_PATH_SPIFFS, "rb");
	if (!f) {
		ESP_LOGE("OTA", "Failed to open file for SHA256");
		return false;
	}

	mbedtls_sha256_context ctx;
	mbedtls_sha256_init(&ctx);
	mbedtls_sha256_starts(&ctx, 0); // 0 = SHA-256, 1 = SHA-224

	uint8_t buf[512];
	size_t r;

	while ((r = fread(buf, 1, sizeof(buf), f)) > 0) {
		mbedtls_sha256_update(&ctx, buf, r);
	}

	fclose(f);

	uint8_t hash[32];
	mbedtls_sha256_finish(&ctx, hash);

	for (int i = 0; i < 32; i++) {
		snprintf(out_sha_hex + (i * 2), 3, "%02x", hash[i]);
	}

	out_sha_hex[64] = '\0';
	return true;
}

#define LAST_BUTE_NUM 4020
// EXPECTED DONE STATUS

// basic functionality works
bool download_firmware_to_spiffs1(size_t *firmware_size) {

	if (!firmware_size)
		return false;

	char url[128];
	snprintf(url, sizeof(url), "%s%d", DOWNLOAD_FIRMWARE_JSON, LAST_BUTE_NUM);

	ESP_LOGI(TAG, "Request URL: %s", url);

	WalterModemRsp *rsp = new WalterModemRsp();
	char *ctbuf = new char[CTBUF_SIZE]();
	uint8_t *respBuf = new uint8_t[RESPBUF_SIZE]();

	if (!modem.httpQuery(PYTHON_SERVER_PROFILE, url,
						 WALTER_MODEM_HTTP_QUERY_CMD_GET, ctbuf, CTBUF_SIZE)) {
		ESP_LOGE(TAG, "GET %s failed", url);
		goto cleanup;
	}

	ESP_LOGI(TAG, "Waiting for response...");

	for (int i = 0; i < 50; i++) {
		if (modem.httpDidRing(PYTHON_SERVER_PROFILE, respBuf, RESPBUF_SIZE,
							  rsp)) {

			ESP_LOGI(TAG, "HTTP: %d", rsp->data.httpResponse.httpStatus);
			ESP_LOGI(TAG, "CT: %s", ctbuf);
			ESP_LOGI(TAG, "Payload: %s", respBuf);

			// тут JSON разбор chunk->len->status...

			cJSON *root = cJSON_Parse((char *)respBuf);
			if (!root) {
				ESP_LOGE("OTA", "JSON parse error: cJSON_Parse  root");
				goto cleanup;
			}

			// ===== Parse status =====
			cJSON *js_status = cJSON_GetObjectItem(root, "status");
			if (!js_status || !cJSON_IsString(js_status)) {
				ESP_LOGE("OTA", "JSON parse error: no status field");
				cJSON_Delete(root);
				goto cleanup;
			}

			const char *status = js_status->valuestring;
			ESP_LOGI("OTA", " status = %s ", status);

			delete rsp;
			delete[] ctbuf;
			delete[] respBuf;
			return true;
		}
		vTaskDelay(pdMS_TO_TICKS(100));
	}

cleanup:
	delete rsp;
	delete[] ctbuf;
	delete[] respBuf;
	return false;
}

#define RESBUF_SIZE_OTA 1500
uint32_t last_byte = 0;
// uint32_t ota_offset = 0;
size_t downloaded = 0;

bool download_firmware_ota(size_t *firmware_size) {
	if (!firmware_size)
		return false;
	*firmware_size = 0;

	const esp_partition_t *ota_part = esp_ota_get_next_update_partition(NULL);
	if (!ota_part) {
		ESP_LOGE(TAG, "No OTA partition");
		return false;
	}

	esp_ota_handle_t ota_handle = 0;
	if (esp_ota_begin(ota_part, OTA_SIZE_UNKNOWN, &ota_handle) != ESP_OK) {
		ESP_LOGE(TAG, "esp_ota_begin failed");
		return false;
	}

	char url[128];

	uint32_t chunk_id = 0;
	bool ok = false;
	const size_t total_size = 2 * 1024 * 1024; // пример: 2 МБ
	size_t next_log = total_size / 5;

	WalterModemRsp *rsp = new (std::nothrow) WalterModemRsp();
	if (!rsp) {
		ESP_LOGE(TAG, "no memory for rsp");
		return false;
	}

	char *ctbuf = new (std::nothrow) char[CTBUF_SIZE];
	if (!ctbuf) {
		ESP_LOGE(TAG, "no memory for ctbuf");
		delete rsp;
		return false;
	}

	uint8_t *buf = new (std::nothrow) uint8_t[RESBUF_SIZE_OTA];
	if (!buf) {
		ESP_LOGE(TAG, "no memory for buf");
		delete[] ctbuf;
		delete rsp;
		return false;
	}

	if (last_byte != 0) { // If it is not first attempt
		chunk_id = last_byte;
	} else { //
		downloaded = 0;
	}

	while (true) {
		memset(ctbuf, 0, CTBUF_SIZE);
		snprintf(url, sizeof(url), "/fw/%lu", chunk_id);
		ESP_LOGI(TAG, "Requesting chunk %lu", (unsigned long)chunk_id);

		bool qok = false;
		for (int i = 0; i < 5; i++) {
			if (modem.httpQuery(PYTHON_SERVER_PROFILE, url,
								WALTER_MODEM_HTTP_QUERY_CMD_GET, ctbuf,
								CTBUF_SIZE)) {
				qok = true;
				ESP_LOGI(TAG, "Query succeeded for chunk %lu",
						 (unsigned long)chunk_id);
				break;
			}
			ESP_LOGW(TAG, "Query attempt %d failed for chunk %lu", i + 1,
					 (unsigned long)chunk_id);
			vTaskDelay(pdMS_TO_TICKS(100));
		}
		if (!qok) {
			ESP_LOGE(TAG, "Final query failed for %s", url);
			break;
		}

		bool rok = false;
		for (int i = 0; i < 500; i++) {
			if (modem.httpDidRing(PYTHON_SERVER_PROFILE, buf, RESBUF_SIZE_OTA,
								  rsp)) {
				uint16_t resp_len = rsp->data.httpResponse.contentLength;
				if (resp_len < 5) {
					ESP_LOGE(TAG, "Invalid resp_len");
					goto cleanup;
				}

				uint8_t status = buf[0];
				uint32_t chunk_len =
					buf[1] | (buf[2] << 8) | (buf[3] << 16) | (buf[4] << 24);

				if (chunk_len > resp_len - 5) {
					ESP_LOGE(TAG, "chunk_len mismatch");
					goto cleanup;
				}

				if (status == 2) { // DONE
					ok = true;
					goto cleanup;
				}

				if (status == 3) { // ERROR
					ESP_LOGE(TAG, "Server ERROR");
					goto cleanup;
				}

				if (status != 1) {
					ESP_LOGE(TAG, "Bad status %d", status);
					goto cleanup;
				}

				(*firmware_size) += chunk_len;

				uint8_t *data_ptr = buf + 5; // после заголовка

				esp_err_t err = esp_ota_write(ota_handle, data_ptr, chunk_len);
				if (err != ESP_OK) {
					ESP_LOGE(TAG, "esp_ota_write failed: %d", err);
					goto cleanup;
				}
				downloaded += chunk_len;

				// Лог с размером текущего чанка
				ESP_LOGI(TAG, "Chunk %lu received, size %u bytes",
						 (unsigned long)chunk_id, (unsigned)chunk_len);

				// Лог каждые 1/5
				if (downloaded >= next_log) {
					ESP_LOGI(TAG, "Downloaded %u%% (%u bytes)",
							 (unsigned)(downloaded * 100 / total_size),
							 (unsigned)downloaded);
					next_log += total_size / 5;
				}

				chunk_id++;
				last_byte = chunk_id;
				rok = true;
				break;
			}
			if (i % 50 == 0)
				ESP_LOGI(TAG, "Waiting for ring, attempt %d for chunk %lu", i,
						 (unsigned long)chunk_id);
			vTaskDelay(pdMS_TO_TICKS(20));
		}

		if (!rok) {
			ESP_LOGE(TAG, "Timeout waiting for chunk %lu",
					 (unsigned long)chunk_id);
			break;
		}
	}

cleanup:
	ESP_LOGI(TAG, "OTA finished, %u bytes", (unsigned)downloaded);

	delete[] buf;
	delete[] ctbuf;
	delete rsp;

	return ok;
}

/*
bool download_firmware_to_spiffs(size_t *firmware_size) {

	bool ret = false;

	if (!firmware_size)
		return false;

	*firmware_size = 0;
	size_t downloaded = 0;
	uint16_t byte_num = 0;

	// === SPIFFS mount ===
	esp_vfs_spiffs_conf_t conf = {.base_path = "/spiffs",
								  .partition_label = NULL,
								  .max_files = 3,
								  .format_if_mount_failed = true};
	if (esp_vfs_spiffs_register(&conf) != ESP_OK) {
		ESP_LOGE("OTA", "SPIFFS mount failed");
		return false;
	}

	FILE *fw = fopen(FIRMWARE_FILE_PATH_SPIFFS, "wb");
	if (!fw) {
		ESP_LOGE("OTA", "SPIFFS file open fail");
		esp_vfs_spiffs_unregister(NULL);
		return false;
	}

	WalterModemRsp *rsp = new WalterModemRsp();
	char *ctbuf = new char[CTBUF_SIZE]();
	uint8_t *respBuf = new uint8_t[RESPBUF_SIZE]();

	while (true) {
		short attempts = 5;
		bool frame_ok = false;
		char url[128];
		snprintf(url, sizeof(url), "%s%d", DOWNLOAD_FIRMWARE_JSON, byte_num);
		while (attempts--) {
			if (modem.httpQuery(PYTHON_SERVER_PROFILE, url,
								WALTER_MODEM_HTTP_QUERY_CMD_GET, ctbuf,
								CTBUF_SIZE)) {
				frame_ok = true;
				break;
			}
			vTaskDelay(pdMS_TO_TICKS(50));
		}

		if (!frame_ok) {
			ESP_LOGE(TAG, "GET %s failed (query)", url);
			delete rsp;
			delete[] ctbuf;
			delete[] respBuf;
			return false;
		}

		ESP_LOGI(TAG, "GET %s sent, waiting response...", url);

		attempts = 50;
		frame_ok = false;

		while (attempts--) {
			if (modem.httpDidRing(PYTHON_SERVER_PROFILE, respBuf, RESPBUF_SIZE,
								  rsp)) {
				respBuf[RESPBUF_SIZE - 1] = '\0'; // safety
				frame_ok = true;
				break;
			}
			vTaskDelay(pdMS_TO_TICKS(50));
		}

		if (!frame_ok) {
			ESP_LOGE(TAG, "httpDidRing failed");
			delete rsp;
			delete[] ctbuf;
			delete[] respBuf;
			return false;
		}

		ESP_LOGI(TAG, "status code: %d  contentLength=%zu",
				 rsp->data.httpResponse.httpStatus,
				 rsp->data.httpResponse.contentLength);
		ESP_LOGI(TAG, "content type: %s", ctbuf);
		ret = true;
		break; // test

		// === Parse JSON ===
		cJSON *root = cJSON_Parse((char *)respBuf);
		if (!root)
			break;

		cJSON *js_status = cJSON_GetObjectItem(root, "status");
		if (!js_status || !cJSON_IsString(js_status)) {
			cJSON_Delete(root);
			break;
		}

		const char *status = js_status->valuestring;
		// === DONE ===
		if (strcmp(status, "done") == 0) {
			// Файл закончился
			ret = true;
			cJSON_Delete(root);
			break;
		}

		// === ERROR ===
		if (strcmp(status, "error") == 0) {
			cJSON *js_msg = cJSON_GetObjectItem(root, "message");
			ESP_LOGE("OTA", "Server error: %s",
					 js_msg && cJSON_IsString(js_msg) ? js_msg->valuestring
													  : "unknown");
			cJSON_Delete(root);
		}

		// === OK ===
		if (strcmp(status, "ok") != 0) {
			// Неизвестный статус
			ESP_LOGE("OTA", "Unknown status: %s", status);
			cJSON_Delete(root);
		}

		// status == "ok" → читаем chunk и len
		cJSON *js_chunk = cJSON_GetObjectItem(root, "chunk");
		cJSON *js_len = cJSON_GetObjectItem(root, "len");

		if (!js_chunk || !js_len || !cJSON_IsNumber(js_len)) {
			cJSON_Delete(root);
			fclose(fw);
			esp_vfs_spiffs_unregister(NULL);
			return false;
		}

		uint chunk_len = js_len->valueint;
		char *chunk_b64 = js_chunk->valuestring;

		if (chunk_len < FIRMWARE_CHUNK_SIZE) {
			cJSON_Delete(root);
			ret = true;
			break;
		}

		// === WRITE ===
		size_t wr = fwrite(decoded, 1, decoded_len, fw);
		if (wr != (size_t)decoded_len) {
			cJSON_Delete(root);
			break;
		}

		downloaded += chunk_len;
		byte_num++;

		cJSON_Delete(root);
	}

	// fclose(fw);
	// esp_vfs_spiffs_unregister(NULL);
	delete rsp;
	delete[] ctbuf;
	delete[] respBuf;
	return ret;
}*/

bool install_firmware(uint8_t *zip_buf, size_t zip_size) {

	mz_zip_archive zip;
	memset(&zip, 0, sizeof(zip));
	if (!mz_zip_reader_init_mem(&zip, zip_buf, zip_size, 0)) {
		ESP_LOGE(TAG, "Failed to init ZIP reader");
		return false;
	}

	void *bin_data = NULL;
	size_t bin_size = 0;
	char filename[64];

	int num_files = (int)mz_zip_reader_get_num_files(&zip);
	ESP_LOGI(TAG, "ZIP contains %d files", num_files);

	for (int i = 0; i < num_files; i++) {
		mz_zip_reader_get_filename(&zip, i, filename, sizeof(filename));

		size_t fn_len = strlen(filename);
		size_t suffix_len = strlen(FIRMWARE_FILENAME_SUFFIX);

		if (fn_len > suffix_len && strcmp(filename + fn_len - suffix_len,
										  FIRMWARE_FILENAME_SUFFIX) == 0) {

			bin_data = mz_zip_reader_extract_to_heap(&zip, i, &bin_size, 0);
			ESP_LOGI(TAG, "Extracted firmware file: %s (%u bytes)", filename,
					 (unsigned)bin_size);
			break;
		}
	}

	mz_zip_reader_end(&zip);

	if (!bin_data || bin_size == 0) {
		ESP_LOGE(TAG, "Firmware file not found or empty in ZIP");
		return false;
	}

	const esp_partition_t *ota_partition =
		esp_ota_get_next_update_partition(NULL);
	if (!ota_partition) {
		ESP_LOGE(TAG, "No OTA partition found");
		free(bin_data);
		return false;
	}

	if (bin_size > ota_partition->size) {
		ESP_LOGE(TAG, "Firmware too large: %u > %u", (unsigned)bin_size,
				 (unsigned)ota_partition->size);
		free(bin_data);
		return false;
	}

	esp_ota_handle_t ota_handle;
	if (esp_ota_begin(ota_partition, bin_size, &ota_handle) != ESP_OK) {
		ESP_LOGE(TAG, "esp_ota_begin failed");
		free(bin_data);
		return false;
	}

	if (esp_ota_write(ota_handle, bin_data, bin_size) != ESP_OK) {
		ESP_LOGE(TAG, "esp_ota_write failed");
		esp_ota_end(ota_handle);
		free(bin_data);
		return false;
	}

	free(bin_data);

	if (esp_ota_end(ota_handle) != ESP_OK) {
		ESP_LOGE(TAG, "esp_ota_end failed");
		return false;
	}

	if (esp_ota_set_boot_partition(ota_partition) != ESP_OK) {
		ESP_LOGE(TAG, "esp_ota_set_boot_partition failed");
		return false;
	}

	return true;
}

// Get updates
/*
JSON:
	 update: [bool]
*/
#define UPDATES_FLAG_RESPONSE_BUF_SIZE 20

enum Check_server_status_t check_server_for_update() {

    enum Check_server_status_t ret = UNDEFINED;
    ESP_LOGI(TAG, "Checking server for firmware update...");

    WalterModemRsp *rsp = new WalterModemRsp;
    char ct_dummy = 0; // content type буфер на 1 байт

    if (!modem.httpQuery(PYTHON_SERVER_PROFILE, CHECK_OTA_UPDATES,
                         WALTER_MODEM_HTTP_QUERY_CMD_GET, &ct_dummy, 1, nullptr,
                         rsp)) {
        ESP_LOGE(TAG, "CHECK_OTA_UPDATES HTTP-query failed %d", rsp->result);
        ret = QUERY_ERROR;
        delete rsp;
        return ret;
    }

    uint8_t *respBuf =
        new uint8_t[UPDATES_FLAG_RESPONSE_BUF_SIZE]();
    int attempts = 50;

    bool got_response = false;

    while (attempts--) {
        if (modem.httpDidRing(PYTHON_SERVER_PROFILE, respBuf,
                              UPDATES_FLAG_RESPONSE_BUF_SIZE, rsp)) {

            got_response = true;

            ESP_LOGI(TAG, "HTTP status: %d", rsp->data.httpResponse.httpStatus);

            size_t len =
                strnlen((char *)respBuf, UPDATES_FLAG_RESPONSE_BUF_SIZE);
            if (len < UPDATES_FLAG_RESPONSE_BUF_SIZE) {
                respBuf[len] = '\0';
            } else {
                respBuf[UPDATES_FLAG_RESPONSE_BUF_SIZE - 1] = '\0';
            }

            ESP_LOGI(TAG, "Response: %s", (char *)respBuf);

            cJSON *root = cJSON_Parse((char *)respBuf);
            if (!root) {
                ESP_LOGE(TAG, "JSON parse failed");
                ret = JSON_ERROR;
                break;
            }

            cJSON *need_update = cJSON_GetObjectItem(root, "updates");
            if (!need_update || !cJSON_IsBool(need_update)) {
                ESP_LOGE(TAG, "No 'updates' field in JSON");
                ret = JSON_ERROR;
                cJSON_Delete(root);
                break;
            }

            ret = cJSON_IsTrue(need_update) ? UPDATES : NO_UPDATES;
            cJSON_Delete(root);
            break;
        }

        vTaskDelay(pdMS_TO_TICKS(50));
    }

    if (!got_response && ret == UNDEFINED) {
        ret = RING_ERROR; // сервер не прислал данных
    }

    delete rsp;
    delete[] respBuf;

    return ret;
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

	/*xTaskCreate(check_ota_updates_task, "check_ota_updates_task", 8192,
	   NULL, 5, NULL);*/

	if (!modem.httpConfigProfile(THINGSBOARD_PROFILE,
								 LTE_THINGSBOARD_SERVER_NAME,
								 LTE_THINGSBOARD_SERVER_PORT)) {
		ESP_LOGE(TAG, "Could not configure the THINGSBOARD_PROFILE");
		return false;
	}

	ESP_LOGI(TAG, "LTE modem initialized and HTTP profile configured");

	return true;
}
