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
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>

#include "esp_heap_caps.h"
#include <memory>

#include "WalterModem.h"
#include "cJSON.h"
#include "esp_mac.h"
// #include "esp_wifi.h"
#include "freertos/idf_additions.h"
#include "freertos/projdefs.h"
#include "hal/uart_types.h"

#include "my_lte.h"
// #include "my_nvs.h"
#include "wifi_types.h"
#define URL_BUF_LEN 256
// enum OTA_Server_return_t lte_check_server_for_update(void);
bool lte_send_pump_telemetry(void);
// bool lte_get_all_server_data(void);

extern "C" void utc_update(uint32_t UnixTime);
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

#define GET_STR_WALTER "/api?mac="

/*extern uint8_t mac[6];
extern char token[64];
extern char mac_value[18];
extern int16_t MaxPressure, MaxSpeed, MaxV, To, Tm, Tb, TorqueNm;
extern uint32_t TimeStamp;
extern uint32_t DALLASKEY;
extern uint32_t ElongTime;*/

bool lte_get_all_server_data(server_data_t *server_data) {

	if (!server_data) {
		ESP_LOGE(TAG, "server_data is NULL");
		return false;
	}

	if (server_data->valid) {
		ESP_LOGE(TAG, "server_data has already been fetched");
		return true;
	}

	// Получаем MAC
	if (esp_read_mac(mac, ESP_MAC_WIFI_STA) != ESP_OK) {
		ESP_LOGE(TAG, "Failed to get MAC");
		return false;
	}

	snprintf(mac_value, sizeof(mac_value), "%02X:%02X:%02X:%02X:%02X:%02X",
			 mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

	char url[128];
	snprintf(url, sizeof(url), "%s%s", GET_STR_WALTER, mac_value);
	ESP_LOGI(TAG, "Request URL: %s", url);

	WalterModemRsp rsp{};		  // оставляем на стеке (маленькая)
	char ctbuf[CTBUF_SIZE] = {0}; // небольшой буфер — на стеке

	// Большой ответный буфер в SPIRAM (fallback -> internal)
	uint8_t *respBuf = (uint8_t *)heap_caps_malloc(
		RESPBUF_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
	if (!respBuf) {
		respBuf = (uint8_t *)heap_caps_malloc(
			RESPBUF_SIZE, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
		if (!respBuf) {
			ESP_LOGE(TAG, "No memory for respBuf");
			return false;
		}
	}
	memset(respBuf, 0, RESPBUF_SIZE);

	if (!modem.httpQuery(PYTHON_SERVER_PROFILE, url,
						 WALTER_MODEM_HTTP_QUERY_CMD_GET, ctbuf, CTBUF_SIZE)) {
		ESP_LOGE(TAG, "GET %s failed (query)", url);
		heap_caps_free(respBuf);
		return false;
	}

	ESP_LOGI(TAG, "GET %s sent, waiting response...", url);

	short attempts = 150;
	bool ok = false;

	while (attempts--) {
		if (!modem.httpDidRing(PYTHON_SERVER_PROFILE, respBuf, RESPBUF_SIZE,
							   &rsp)) {
			vTaskDelay(pdMS_TO_TICKS(50));
			continue;
		}

		ESP_LOGI(TAG, "status code: %d", rsp.data.httpResponse.httpStatus);
		ESP_LOGI(TAG, "content type: %s", ctbuf);

		// гарантируем null-termination
		respBuf[RESPBUF_SIZE - 1] = '\0';
		ESP_LOGI(TAG, "response: %s", (char *)respBuf);

		vTaskDelay(pdMS_TO_TICKS(50));

		vTaskDelay(pdMS_TO_TICKS(50));

		cJSON *root = cJSON_Parse((char *)respBuf);
		if (!root) {
			ESP_LOGE(TAG, "JSON parse failed");
			heap_caps_free(respBuf);
			return false;
		}

		// Лямбда для безопасного копирования одного поля из root в буфер
		auto COPY_STR_FIELD = [&](const char *json_name, char *dest,
								  size_t dest_size) {
			cJSON *item = cJSON_GetObjectItem(root, json_name);
			if (item && cJSON_IsString(item)) {
				strncpy(dest, item->valuestring, dest_size - 1);
				dest[dest_size - 1] = '\0';
			} else {
				dest[0] = '\0';
			}
		};

		// Копируем поля в server_data (через указатель)
		COPY_STR_FIELD("mac", server_data->mac_val,
					   sizeof(server_data->mac_val));
		COPY_STR_FIELD("location", server_data->location,
					   sizeof(server_data->location));
		COPY_STR_FIELD("pumpname", server_data->pumpname,
					   sizeof(server_data->pumpname));
		COPY_STR_FIELD("sernum", server_data->sernum,
					   sizeof(server_data->sernum));
		COPY_STR_FIELD("token", server_data->token, sizeof(server_data->token));

		// Обновляем глобальный token (если нужно)
		strncpy(token, server_data->token, sizeof(token) - 1);
		token[sizeof(token) - 1] = '\0';

		// UTC
		cJSON *utc_item = cJSON_GetObjectItem(root, "utc");
		if (utc_item && cJSON_IsNumber(utc_item)) {
			server_data->utc = (uint32_t)utc_item->valuedouble;
			utc_update(server_data->utc);
		}
		vTaskDelay(pdMS_TO_TICKS(150));

		// Массив WiFi credentials
		server_data->cred_count = 0;
		cJSON *wifi_array = cJSON_GetObjectItem(root, "wifi_credentials");
		if (wifi_array && cJSON_IsArray(wifi_array)) {
			int count = cJSON_GetArraySize(wifi_array);
			if (count > MAX_WIFI)
				count = MAX_WIFI;

			for (int i = 0; i < count; i++) {
				cJSON *wifi_item = cJSON_GetArrayItem(wifi_array, i);
				wifi_cred_t *cred = &server_data->wifi_credentials[i];

				// SSID
				cJSON *ssid = cJSON_GetObjectItem(wifi_item, "ssid");
				if (ssid && cJSON_IsString(ssid)) {
					strncpy(cred->ssid, ssid->valuestring,
							sizeof(cred->ssid) - 1);
					cred->ssid[sizeof(cred->ssid) - 1] = '\0';
				} else {
					cred->ssid[0] = '\0';
				}

				// Password (decrypt) — дешифрование может быть тяжёлым, даём
				// планировщику уступить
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
					// уступаем планировщику после тяжёлой операции
					taskYIELD(); // или vTaskDelay(pdMS_TO_TICKS(1));
				} else {
					cred->password[0] = '\0';
				}

				server_data->cred_count++;

				// периодически уступаем CPU, чтобы не блокировать coex / BT
				if ((i & 0x7) == 0) {
					taskYIELD(); // легкий yield; при необходимости заменить на
								 // vTaskDelay(1)
				}
			}
		}

		cJSON_Delete(root);

		server_data->valid = true;

		ok = true;
		break;
	}

	if (!ok) {

		ESP_LOGE(TAG, "No response timeout");
	}

	heap_caps_free(respBuf); // обязательно освободить
	return ok;
}

/*bool lte_get_all_server_data(void) {
	// server_data на куче (RAII)
	auto server_data = std::make_unique<server_data_t>();
	if (!server_data) {
		ESP_LOGE(TAG, "No memory for server_data");
		return false;
	}
	memset(server_data.get(), 0, sizeof(server_data_t));

	// Получаем MAC
	if (esp_read_mac(mac, ESP_MAC_WIFI_STA) != ESP_OK) {
		ESP_LOGE(TAG, "Failed to get MAC");
		return false;
	}

	snprintf(mac_value, sizeof(mac_value), "%02X:%02X:%02X:%02X:%02X:%02X",
			 mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

	char url[128];
	snprintf(url, sizeof(url), "%s%s", GET_STR_WALTER, mac_value);
	ESP_LOGI(TAG, "Request URL: %s", url);

	WalterModemRsp rsp{};		  // оставляем на стеке (маленькая)
	char ctbuf[CTBUF_SIZE] = {0}; // небольшой буфер — на стеке

	// Большой ответный буфер в SPIRAM (fallback -> internal)
	uint8_t *respBuf = (uint8_t *)heap_caps_malloc(
		RESPBUF_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
	if (!respBuf) {
		respBuf = (uint8_t *)heap_caps_malloc(
			RESPBUF_SIZE, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
		if (!respBuf) {
			ESP_LOGE(TAG, "No memory for respBuf");
			return false;
		}
	}
	memset(respBuf, 0, RESPBUF_SIZE);

	if (!modem.httpQuery(PYTHON_SERVER_PROFILE, url,
						 WALTER_MODEM_HTTP_QUERY_CMD_GET, ctbuf, CTBUF_SIZE)) {
		ESP_LOGE(TAG, "GET %s failed (query)", url);
		heap_caps_free(respBuf);
		return false;
	}

	ESP_LOGI(TAG, "GET %s sent, waiting response...", url);

	short attempts = 50;
	bool ok = false;

	while (attempts--) {
		if (!modem.httpDidRing(PYTHON_SERVER_PROFILE, respBuf, RESPBUF_SIZE,
							   &rsp)) {
			vTaskDelay(pdMS_TO_TICKS(50));
			continue;
		}

		ESP_LOGI(TAG, "status code: %d", rsp.data.httpResponse.httpStatus);
		ESP_LOGI(TAG, "content type: %s", ctbuf);

		// гарантируем null-termination
		respBuf[RESPBUF_SIZE - 1] = '\0';
		ESP_LOGI(TAG, "response1: %s", (char *)respBuf);

		vTaskDelay(pdMS_TO_TICKS(50));

		vTaskDelay(pdMS_TO_TICKS(50));

		cJSON *root = cJSON_Parse((char *)respBuf);
		if (!root) {
			ESP_LOGE(TAG, "JSON parse failed 1");
			heap_caps_free(respBuf);
			return false;
		}

		// Лямбда для безопасного копирования одного поля из root в буфер
		auto COPY_STR_FIELD = [&](const char *json_name, char *dest,
								  size_t dest_size) {
			cJSON *item = cJSON_GetObjectItem(root, json_name);
			if (item && cJSON_IsString(item)) {
				strncpy(dest, item->valuestring, dest_size - 1);
				dest[dest_size - 1] = '\0';
			} else {
				dest[0] = '\0';
			}
		};

		// Копируем поля в server_data (через указатель)
		COPY_STR_FIELD("mac", server_data->mac_val,
					   sizeof(server_data->mac_val));
		COPY_STR_FIELD("location", server_data->location,
					   sizeof(server_data->location));
		COPY_STR_FIELD("pumpname", server_data->pumpname,
					   sizeof(server_data->pumpname));
		COPY_STR_FIELD("sernum", server_data->sernum,
					   sizeof(server_data->sernum));
		COPY_STR_FIELD("token", server_data->token, sizeof(server_data->token));

		// Обновляем глобальный token (если нужно)
		strncpy(token, server_data->token, sizeof(token) - 1);
		token[sizeof(token) - 1] = '\0';

		// UTC
		cJSON *utc_item = cJSON_GetObjectItem(root, "utc");
		if (utc_item && cJSON_IsNumber(utc_item)) {
			server_data->utc = (uint32_t)utc_item->valuedouble;
			utc_update(server_data->utc);
		}
			vTaskDelay(pdMS_TO_TICKS(150));

		// Массив WiFi credentials
		server_data->cred_count = 0;
		cJSON *wifi_array = cJSON_GetObjectItem(root, "wifi_credentials");
		if (wifi_array && cJSON_IsArray(wifi_array)) {
			int count = cJSON_GetArraySize(wifi_array);
			if (count > MAX_WIFI)
				count = MAX_WIFI;

			for (int i = 0; i < count; i++) {
				cJSON *wifi_item = cJSON_GetArrayItem(wifi_array, i);
				wifi_cred_t *cred = &server_data->wifi_credentials[i];

				// SSID
				cJSON *ssid = cJSON_GetObjectItem(wifi_item, "ssid");
				if (ssid && cJSON_IsString(ssid)) {
					strncpy(cred->ssid, ssid->valuestring,
							sizeof(cred->ssid) - 1);
					cred->ssid[sizeof(cred->ssid) - 1] = '\0';
				} else {
					cred->ssid[0] = '\0';
				}

				// Password (decrypt) — дешифрование может быть тяжёлым, даём
				// планировщику уступить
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
					// уступаем планировщику после тяжёлой операции
					taskYIELD(); // или vTaskDelay(pdMS_TO_TICKS(1));
				} else {
					cred->password[0] = '\0';
				}

				server_data->cred_count++;

				// периодически уступаем CPU, чтобы не блокировать coex / BT
				if ((i & 0x7) == 0) {
					taskYIELD(); // легкий yield; при необходимости заменить на
								 // vTaskDelay(1)
				}
			}
		}

		cJSON_Delete(root);

		// сохраняем данные глобально, чтобы они не были утрачены при выходе
		g_server_data = std::move(server_data); // теперь глобально доступно

		ok = true;
		break;
	}

	heap_caps_free(respBuf); // обязательно освободить
	return ok;
}*/
constexpr uint32_t HTTP_WAIT_MS = 10000;
constexpr uint32_t HTTP_POLL_MS = 200;

bool lte_send_pump_telemetry(void)
{
    bool ret = false;

    WalterModemRsp rsp{};
    char ctbuf[32] = {0};
    uint8_t respBuf[MAX_HTTP_OUTPUT_BUFFER + 1] = {0};

    char *body = (char *)heap_caps_malloc(
        URL_BUF_LEN, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);

    if (!body) {
        ESP_LOGE(TAG, "No PSRAM for payload");
        return false;
    }

    /* Формируем тело запроса */
    get_http_pump_data(body, URL_BUF_LEN);
    ESP_LOGI(TAG, "HTTP body: %s", body);

    /* Отправляем POST */
    if (!modem.httpSend(
            THINGSBOARD_PROFILE,
            token,
            (uint8_t *)body,
            strlen(body),
            WALTER_MODEM_HTTP_SEND_CMD_POST,
            WALTER_MODEM_HTTP_POST_PARAM_JSON,
            ctbuf,
            sizeof(ctbuf),
            &rsp,
            nullptr,
            nullptr)) {

        ESP_LOGE(TAG, "POST %s failed (httpSend)", token);
        goto cleanup;
    }

    ESP_LOGI(TAG, "POST sent, waiting response...");

    /* Ждём HTTP RING — строго */
    if (!wait_http_response(
            THINGSBOARD_PROFILE,
            respBuf,
            MAX_HTTP_OUTPUT_BUFFER,
            &rsp,
            60000)) {   // POST может быть долгим

        ESP_LOGE(TAG, "POST %s timeout waiting response", token);
        goto cleanup;
    }

    /* Обработка ответа */
    ESP_LOGI(TAG, "HTTP status: %d",
             rsp.data.httpResponse.httpStatus);
    ESP_LOGI(TAG, "content type: %s", ctbuf);
    ESP_LOGI(TAG, "response: %s", respBuf);

    /* По желанию — проверка статуса */
    if (rsp.data.httpResponse.httpStatus != 200) {
        ESP_LOGE(TAG, "POST %s failed, HTTP %d",
                 token,
                 rsp.data.httpResponse.httpStatus);
        goto cleanup;
    }

    ret = true;

cleanup:
    heap_caps_free(body);
    return ret;
}


bool lte_send_pump_telemetry__(void) {
	WalterModemRsp *rsp = new WalterModemRsp(); // нули автоматически
	char *ctbuf = new char[32]();				// нули
	uint8_t *respBuf = new uint8_t[MAX_HTTP_OUTPUT_BUFFER + 1](); // нули

	// Формируем тело запроса
	
		char body[144];
	
	/*char *body =
		(char *)heap_caps_malloc(URL_BUF_LEN, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);

	if (!body) {
		ESP_LOGE("HTTP", "No PSRAM for payload");
		return false;
	}*/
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
		heap_caps_free(body);
		delete rsp;
		delete[] ctbuf;
		delete[] respBuf;
		return false;
	}
	
	ESP_LOGI(TAG, "CT = '%s'", ctbuf);

	ESP_LOGI(TAG, "POST %s sent, waiting response...", token);

	uint8_t attempts = 20;
	while (attempts--) {
		if (modem.httpDidRing(THINGSBOARD_PROFILE, respBuf,
							  MAX_HTTP_OUTPUT_BUFFER + 1, rsp)) {
			ESP_LOGI(TAG, "status code: %d", rsp->data.httpResponse.httpStatus);
			ESP_LOGI(TAG, "content type: %s", ctbuf);
			ESP_LOGI(TAG, "response2: %s", respBuf);
			heap_caps_free(body);
			delete rsp;
			delete[] ctbuf;
			delete[] respBuf;
			 
			return true;
		}
		vTaskDelay(pdMS_TO_TICKS(500));
	}

	ESP_LOGW(TAG, "POST %s no response, attempts %d", token, attempts);
	delete rsp;
	delete[] ctbuf;
	delete[] respBuf;
	
	return false;
}
static bool wait_http_response(
    uint8_t profile,
    uint8_t *respBuf,
    size_t respBufSize,
    WalterModemRsp *rsp,
    uint32_t max_wait_ms)
{
    uint32_t waited = 0;
    const uint32_t step_ms = 200;

    while (waited < max_wait_ms) {

        if (modem.httpDidRing(profile, respBuf, respBufSize, rsp)) {
            return true;
        }

        vTaskDelay(pdMS_TO_TICKS(step_ms));
        waited += step_ms;
    }

    return false;
}

#define UPDATES_FLAG_RESPONSE_BUF_SIZE 20

bool lte_check_server_updates(bool *ota_state)
{
    WalterModemRsp rsp{};
    uint8_t respBuf[UPDATES_FLAG_RESPONSE_BUF_SIZE];
    char ct_dummy = 0;

    if (!modem.httpQuery(
            PYTHON_SERVER_PROFILE,
            CHECK_OTA_UPDATES,
            WALTER_MODEM_HTTP_QUERY_CMD_GET,
            &ct_dummy,
            1,
            nullptr,
            &rsp)) {

        ESP_LOGE(TAG, "httpQuery failed %d", rsp.result);
        return false;
    }

    if (!wait_http_response(
            PYTHON_SERVER_PROFILE,
            respBuf,
            sizeof(respBuf),
            &rsp,
            30000)) {   // 30 секунд

        ESP_LOGE(TAG, "GET updates timeout");
        return false;
    }

    ESP_LOGI(TAG, "HTTP status: %d",
             rsp.data.httpResponse.httpStatus);

    /* разбор JSON — без изменений */
    ...
    return true;
}

bool lte_check_server_updates___(bool *ota_state) {
	bool ret = false;
	WalterModemRsp rsp;
	char ct_dummy = 0; // content type буфер на 1 байт

	/*if (!modem.httpQuery(PYTHON_SERVER_PROFILE, CHECK_OTA_UPDATES,
						 WALTER_MODEM_HTTP_QUERY_CMD_GET, &ct_dummy, 1, nullptr,
						 &rsp)) {
		ESP_LOGE(TAG, "CHECK_OTA_UPDATES HTTP-query failed %d", rsp.result);
		// QUERY_ERROR; WALTER_MODEM_STATE_BUSY,

	} else {*/

	int retries = 50; // ждем до 5 секунд
	while (retries-- > 0) {
		if (modem.httpQuery(PYTHON_SERVER_PROFILE, CHECK_OTA_UPDATES,
							WALTER_MODEM_HTTP_QUERY_CMD_GET, &ct_dummy, 1,
							nullptr, &rsp)) {
			// команда принята
			break;
		} else if (rsp.result == WALTER_MODEM_STATE_BUSY) {
			// модем занят — ждем
			vTaskDelay(pdMS_TO_TICKS(100));
		} else {
			ESP_LOGE(TAG, "CHECK_OTA_UPDATES HTTP-query failed %d", rsp.result);
			return false;
		}
	}

	uint8_t respBuf[UPDATES_FLAG_RESPONSE_BUF_SIZE];
	int attempts = 50;

	while (attempts--) {
		if (modem.httpDidRing(PYTHON_SERVER_PROFILE, respBuf,
							  UPDATES_FLAG_RESPONSE_BUF_SIZE, &rsp)) {

			ESP_LOGI(TAG, "HTTP status: %d", rsp.data.httpResponse.httpStatus);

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
				break;
			}

			cJSON *need_update = cJSON_GetObjectItem(root, "updates");
			if (!need_update || !cJSON_IsBool(need_update)) {
				ESP_LOGE(TAG, "No 'updates' field in JSON");
				cJSON_Delete(root);
				break;
			}

			*ota_state = cJSON_IsTrue(need_update) ? true : false;
			ret = true;
			cJSON_Delete(root);
			break;
		}

		vTaskDelay(pdMS_TO_TICKS(100));
	}
	return ret;
}

/*
#define UPDATES_FLAG_RESPONSE_BUF_SIZE 20
enum OTA_Server_return_t lte_check_ota_updates(void) {

	enum OTA_Server_return_t ret = UNDEFINED;
	ESP_LOGI(TAG, "Checking server for firmware update...");

	WalterModemRsp rsp;
	char ct_dummy = 0; // content type буфер на 1 байт

	if (!modem.httpQuery(PYTHON_SERVER_PROFILE, CHECK_OTA_UPDATES,
						 WALTER_MODEM_HTTP_QUERY_CMD_GET, &ct_dummy, 1, nullptr,
						 &rsp)) {
		ESP_LOGE(TAG, "CHECK_OTA_UPDATES HTTP-query failed %d", rsp.result);
		ret = QUERY_ERROR;
		// delete rsp;
		return ret;
	}

	uint8_t respBuf[UPDATES_FLAG_RESPONSE_BUF_SIZE];
	int attempts = 50;

	bool got_response = false;

	while (attempts--) {
		if (modem.httpDidRing(PYTHON_SERVER_PROFILE, respBuf,
							  UPDATES_FLAG_RESPONSE_BUF_SIZE, &rsp)) {

			got_response = true;

			ESP_LOGI(TAG, "HTTP status: %d", rsp.data.httpResponse.httpStatus);

			size_t len =
				strnlen((char *)respBuf, UPDATES_FLAG_RESPONSE_BUF_SIZE);
			if (len < UPDATES_FLAG_RESPONSE_BUF_SIZE) {
				respBuf[len] = '\0';
			} else {
				respBuf[UPDATES_FLAG_RESPONSE_BUF_SIZE - 1] = '\0';
			}

			ESP_LOGI(TAG, "Response3: %s", (char *)respBuf);

			cJSON *root = cJSON_Parse((char *)respBuf);
			if (!root) {
				ESP_LOGE(TAG, "JSON parse failed 2");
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

	// delete rsp;
	return ret;
}*/

extern "C" bool lte_init() {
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

	if (!modem.httpConfigProfile(THINGSBOARD_PROFILE,
								 LTE_THINGSBOARD_SERVER_NAME,
								 LTE_THINGSBOARD_SERVER_PORT)) {
		ESP_LOGE(TAG, "Could not configure the THINGSBOARD_PROFILE");
		return false;
	}

	ESP_LOGI(TAG, "LTE modem initialized and HTTP profile configured");

	// start_lte_sender_task();

	/*vTaskDelay(pdMS_TO_TICKS(2000));

	lte_get_all_server_data();
*/
	return true;
}
