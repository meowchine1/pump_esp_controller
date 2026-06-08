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

#include "my_lte.h"
#include "WalterModem.h"
#include "cJSON.h"
#include "esp_heap_caps.h"
#include "esp_mac.h"
#include "freertos/idf_additions.h"
#include "freertos/projdefs.h"
#include "hal/uart_types.h"
#include "logger.h"
#include "wifi_types.h"
#include <cstring>
#include <driver/uart.h>
#include <esp_log.h>
#include <esp_mac.h>
#include <inttypes.h>
#include <memory>
#include <stdio.h>

EXT_RAM_BSS_ATTR static char respBuf[RESP_BUF_LEN];
EXT_RAM_BSS_ATTR static char url[URL_BUF_LEN];
 
extern EXT_RAM_BSS_ATTR char pump_data[256];

bool lte_send_pump_telemetry(void);
extern "C" void utc_update(uint32_t UnixTime);

// Константа типа события RING для Walter Modem
#define WALTER_HTTP_EVENT_RING 75

/**
 * @brief Cellular APN for SIM card. Leave empty to autodetect APN.
 */
// CONFIG(CELLULAR_APN, const char *, "m2m.public.com") // APN для OneSimCard
// !!!!!!!!!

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

/*static constexpr const char *LTE_THINGSBOARD_SERVER_NAME =
	CONFIG_LTE_THINGSBOARD_SERVER_NAME;
static constexpr const uint16_t LTE_THINGSBOARD_SERVER_PORT =
	CONFIG_LTE_THINGSBOARD_SERVER_PORT;
static constexpr const char *LTE_PYTHON_SERVER_NAME =
	CONFIG_LTE_PYTHON_SERVER_NAME;
static constexpr const uint16_t LTE_PYTHON_SERVER_PORT =
	CONFIG_LTE_PYTHON_SERVER_PORT;*/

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
uint8_t lte_state = 0;
bool lteConnected(void) {
	WalterModemNetworkRegState regState = modem.getNetworkRegState();
	lte_state = (uint8_t)regState;
	return (regState == WALTER_MODEM_NETWORK_REG_REGISTERED_HOME ||
			regState == WALTER_MODEM_NETWORK_REG_REGISTERED_ROAMING);
}

/**
 * @brief This function waits for the modem to be connected to the Lte network.
 * @return true if the connected, else false on timeout.
 */
bool waitForNetwork(void) {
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

bool ensureLteMMode(void) {
	WalterModemRsp rsp = {};

	// Проверяем текущий режим
	if (modem.getRAT(&rsp)) {
		if (rsp.data.rat == WALTER_MODEM_RAT_LTEM) {
			ESP_LOGI(TAG, "LTE-M mode already set, no change needed");
			return true;
		}
	}

	// Устанавливаем LTE-M режим
	ESP_LOGW(TAG, "Setting LTE-M only mode (requires modem reset)...");
	if (!modem.setRAT(WALTER_MODEM_RAT_LTEM)) {
		ESP_LOGE(TAG, "Failed to set LTE-M mode");
		return false;
	}

	// Мягкий сброс — ждём +SYSSTART
	if (!modem.softReset()) {
		ESP_LOGE(TAG, "Modem did not restart after RAT change");
		return false;
	}

	ESP_LOGI(TAG, "LTE-M mode set successfully");
	return true;
}

/**
 * @brief This function tries to connect the modem to the cellular network.
 * @return true if the connection attempt is successful, else false.
 */
bool lteConnect(void) {
	if (modem.setOpState(WALTER_MODEM_OPSTATE_NO_RF)) {
		ESP_LOGI(TAG, "Successfully set operational state to NO RF");
	} else {
		ESP_LOGI(TAG, "Could not set operational state to NO RF");
		return false;
	}

	/* Create PDP context */
	if (modem.definePDPContext()) { // 1, CELLULAR_APN убрано по аналогии с
									// примером HTTP, без него соединяется
									// OneSimCard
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

#if CONFIG_SPIRAM_MODE_QUAD
	uint8_t memory_type = 0;
#else
	uint8_t memory_type = 1;
#endif

	snprintf(mac_value, sizeof(mac_value), "%02X:%02X:%02X:%02X:%02X:%02X",
			 mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
	snprintf(url, URL_BUF_LEN, GET_COMMON_INFO_WALTER, mac_value, memory_type, (unsigned long)dallas_key);
	ESP_LOGI(TAG, "Request URL: %s", url);
	
	char ct_dummy = 0;
	WalterModemRsp rsp{};
	if (!modem.httpQuery(PYTHON_SERVER_PROFILE, url,
						 WALTER_MODEM_HTTP_QUERY_CMD_GET, &ct_dummy, 1)) {
		ESP_LOGE(TAG, "GET %s failed (query)", url);
		return false;
	}
	ESP_LOGI(TAG, "GET %s sent, waiting response...", url);

	short attempts = 150;
	bool ok = false;
	//memset(respBuf, 0, sizeof(respBuf));

	while (attempts--) {
		if (!modem.httpDidRing(PYTHON_SERVER_PROFILE, (uint8_t *)respBuf,
							   RESP_BUF_LEN, &rsp)) {
			vTaskDelay(pdMS_TO_TICKS(50));
			continue;
		}

		ESP_LOGI(TAG, "status code: %d", rsp.data.httpResponse.httpStatus);
		//ESP_LOGI(TAG, "content type: %s", ctbuf);
		
		size_t len =
				strnlen((char *)respBuf, RESP_BUF_LEN);
			if (len < RESP_BUF_LEN) {
				respBuf[len] = '\0';
			} else {
				respBuf[RESP_BUF_LEN - 1] = '\0';
			}

		// гарантируем null-termination
		//respBuf[RESP_BUF_LEN - 1] = '\0';
		ESP_LOGI(TAG, "response: %s", respBuf);

		vTaskDelay(pdMS_TO_TICKS(50));

		vTaskDelay(pdMS_TO_TICKS(50));

		cJSON *root = cJSON_Parse(respBuf);
		if (!root) {
			ESP_LOGE(TAG, "JSON parse failed");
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


		/*  valid_battery field rules
		valid battery      approved battery
		0                             1         =  запрещена работа без далласа и даллас лицензирован
		1                             0         =  разешена работа без далласа и даллас не лицензирован
		1                             1         =  разрешена работа без далласа и даллас лицензирован
		0                             0         =  запрещена работа без далласа и даллас не лицензирован
		*/
		cJSON *item = cJSON_GetObjectItem(root, "valid_battery");
		if (item && cJSON_IsNumber(item)) {
			server_data->valid_battery = (item->valueint != 0);
		} else {
			server_data->valid_battery = -1;
		}
		
		 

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

	return ok;
}

 
bool lte_send_pump_telemetry(void) {

	WalterModemRsp *rsp = new WalterModemRsp();

	// dont use telemetry record
	const size_t len = 256;

	esp_err_t err = logger_get_record(pump_data, len);

	if (err != ESP_OK) {
		ESP_LOGI(TAG, "no new data");
		delete rsp;
		return false;
	}
	ESP_LOGI(TAG, "HTTP body: %s", pump_data);
	//memset(respBuf, 0, sizeof(respBuf));
	char ct_dummy = 0;
	// Отправляем POST
	bool ok = modem.httpSend(THINGSBOARD_PROFILE, // ID профиля
							 token,				  // путь
							 (uint8_t *)pump_data,
							 strlen(pump_data),				  // тело запроса
							 WALTER_MODEM_HTTP_SEND_CMD_POST, // тип POST
							 WALTER_MODEM_HTTP_POST_PARAM_JSON, &ct_dummy,
							 1,					// буфер для content-type
							 rsp,				// структура ответа
							 nullptr, nullptr); // без callback

	if (!ok) {
		ESP_LOGE(TAG, "POST %s failed (httpSend)", token);
		delete rsp;
		return false;
	}

	//ESP_LOGI(TAG, "CT = '%s'", ctbuf);
	ESP_LOGI(TAG, "POST %s sent, waiting response...", token);

	short attempts = 50;
	while (attempts--) {
		if (modem.httpDidRing(THINGSBOARD_PROFILE, (uint8_t *)respBuf, 256,
							  rsp)) {
			ESP_LOGI(TAG, "status code: %d", rsp->data.httpResponse.httpStatus);
			//ESP_LOGI(TAG, "content type: %s", ctbuf);
			ESP_LOGI(TAG, "response2: %s", respBuf);
			delete rsp;
			return true;
		}
		vTaskDelay(pdMS_TO_TICKS(100));
	}

	delete rsp;
	return true;
}  

bool lte_check_server_updates(bool *ota_state,
                              firmware_type_t firmware_type,
                              char *firmwarename_from_server,
                              size_t firmwarename_size)
{
    bool ret = false;
    WalterModemRsp rsp;
    char ct_dummy = 0;

	const char *ch_firmw_type = firmware_type_to_char(firmware_type);

    snprintf(url, URL_BUF_LEN,
             GET_OTA_STATUS_WALTER,
             mac_value,
             ch_firmw_type);

    int retries = 50;

    while (retries-- > 0)
    {
        if (modem.httpQuery(PYTHON_SERVER_PROFILE,
                            url,
                            WALTER_MODEM_HTTP_QUERY_CMD_GET,
                            &ct_dummy,
                            1,
                            nullptr,
                            &rsp))
        {
            break;
        }
        else if (rsp.result == WALTER_MODEM_STATE_BUSY)
        {
            vTaskDelay(pdMS_TO_TICKS(100));
        }
        else
        {
            ESP_LOGE(TAG,
                     "CHECK_OTA_UPDATES HTTP-query failed %d",
                     rsp.result);
            return false;
        }
    }

    int attempts = 50;

    while (attempts--)
    {
        if (modem.httpDidRing(PYTHON_SERVER_PROFILE,
                              (uint8_t *)respBuf,
                              RESP_BUF_LEN,
                              &rsp))
        {
            ESP_LOGI(TAG,
                     "HTTP status: %d",
                     rsp.data.httpResponse.httpStatus);

            size_t len = strnlen((char *)respBuf, RESP_BUF_LEN);

            if (len >= RESP_BUF_LEN)
            {
                respBuf[RESP_BUF_LEN - 1] = '\0';
            }
            else
            {
                respBuf[len] = '\0';
            }

            ESP_LOGI(TAG, "Response: %s", respBuf);

            cJSON *root = cJSON_Parse(respBuf);
            if (!root)
            {
                ESP_LOGE(TAG, "JSON parse failed");
                break;
            }

            cJSON *updates = cJSON_GetObjectItem(root, "updates");
            if (!updates || !cJSON_IsBool(updates))
            {
                ESP_LOGE(TAG, "No 'updates' field in JSON");
                cJSON_Delete(root);
                break;
            }

            *ota_state = cJSON_IsTrue(updates);

            cJSON *firmwarename =
                cJSON_GetObjectItem(root, "firmwarename");

            if (firmwarename &&
                cJSON_IsString(firmwarename) &&
                firmwarename->valuestring)
            {
                snprintf(firmwarename_from_server,
                         firmwarename_size,
                         "%s",
                         firmwarename->valuestring);
            }
            else
            {
                if (firmwarename_from_server && firmwarename_size > 0)
                {
                    firmwarename_from_server[0] = '\0';
                }
            }

            ret = true;
            cJSON_Delete(root);
            break;
        }

        vTaskDelay(pdMS_TO_TICKS(100));
    }

    return ret;
}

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

	// Проверяем и устанавливаем LTE-M режим
	if (!ensureLteMMode()) {
		ESP_LOGE(TAG, "Failed to ensure LTE-M mode");
		return false;
	}

	/* Connect the modem to the lte network */
	if (!lteConnect()) {
		ESP_LOGE(TAG, "Could Not Connect to LTE");
		return false;
	}

	ESP_LOGI(TAG,
			 "PYTHON_HOST=%s\tPYTHON_PORT=%u\t"
			 "THINGSBOARD_HOST=%s\tTHINGSBOARD_PORT=%u",
			 PYTHON_HOST, PYTHON_PORT, THINGSBOARD_HOST, THINGSBOARD_PORT);

	if (!modem.httpConfigProfile(PYTHON_SERVER_PROFILE, PYTHON_HOST,
								 PYTHON_PORT)) {
		ESP_LOGE(TAG, "Could not configure the PYTHON_SERVER_PROFILE");
		return false;
	}

	if (!modem.httpConfigProfile(THINGSBOARD_PROFILE, THINGSBOARD_HOST,
								 THINGSBOARD_PORT)) {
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
// =============================================================================
// Add this block at the END of components/my_lte/my_lte.cpp
// (after existing functions, before the final closing braces if any).
//
// It exposes lte_http_perform() to C-side code (net_http.c uses it).
// =============================================================================

#include "net_http.h"   // for NET_HTTP_ERR_* constants and NET_GET/NET_POST

// Pick the modem HTTP profile based on the host portion of the URL.
// Falls back to PYTHON_SERVER_PROFILE for unknown hosts.
static uint8_t pick_profile_for_url(const char *url) {
    if (!url) return PYTHON_SERVER_PROFILE;
    if (strstr(url, "thingsboard.cloud")) return THINGSBOARD_PROFILE;
    return PYTHON_SERVER_PROFILE;
}

// Extract the path portion of a URL: everything from the first '/' after
// "://host" to the end. Returns "/" if no path is present.
// `out` is filled with a NUL-terminated copy.
static void extract_path(const char *url, char *out, size_t out_size) {
    if (out_size == 0) return;
    out[0] = '/';
    out[1] = '\0';
    if (!url) return;

    const char *p = strstr(url, "://");
    p = p ? p + 3 : url;
    const char *slash = strchr(p, '/');
    if (!slash) return;

    size_t n = strlen(slash);
    if (n >= out_size) n = out_size - 1;
    memcpy(out, slash, n);
    out[n] = '\0';
}

extern "C" int lte_http_perform(int method,
                                const char *url,
                                const char *body, size_t body_len,
                                char *resp, size_t resp_size,
                                int timeout_ms) {
    if (!url || !*url) return NET_HTTP_ERR_INTERNAL;

    uint8_t profile = pick_profile_for_url(url);
    char ct_dummy = 0;
    
    // ВСЕГДА извлекаем только путь, так как хост уже в профиле
    char path[URL_BUF_LEN];
    extract_path(url, path, sizeof(path));

    WalterModemRsp *rsp = new WalterModemRsp();
    if (!rsp) return NET_HTTP_ERR_INTERNAL;
	modem.httpClose(profile); 
	vTaskDelay(pdMS_TO_TICKS(50));
    bool ok;
	if (method == NET_POST) {
	    size_t actual_len = (body_len == 0 && body != nullptr) ? strlen(body) : body_len;
	    ESP_LOGI(TAG, "LTE POST path: %s, len: %d", path, (int)actual_len);
		ESP_LOGI(TAG, "LTE POST body: %s", body);

	    ok = modem.httpSend(profile,
	                        path,
	                        (uint8_t *)body, 
	                        actual_len, // Передаем реальную длину
	                        WALTER_MODEM_HTTP_SEND_CMD_POST,
	                        WALTER_MODEM_HTTP_POST_PARAM_JSON,
	                        &ct_dummy, 1,
	                        rsp,
	                        nullptr, nullptr);
	} else {
        ok = modem.httpQuery(profile,
                             path, // ИЗМЕНЕНО: Используем path вместо полного url
                             WALTER_MODEM_HTTP_QUERY_CMD_GET,
                             &ct_dummy, 1);
    }
    // ... остальной код опроса (polling) без изменений
    if (!ok) {
        ESP_LOGE(TAG, "lte: %s failed at submit",
                 method == NET_POST ? "POST" : "GET");
        delete rsp;
        return NET_HTTP_ERR_TRANSPORT;
    }

    // Poll for the response. Each tick is ~50 ms; convert timeout_ms to ticks.
    int attempts = (timeout_ms > 0 ? timeout_ms : 20000) / 50;
    if (attempts < 1) attempts = 1;

    // We pass the user's resp buffer if any, else the project's static respBuf.
    uint8_t *rb = (resp && resp_size > 0) ? (uint8_t *)resp : (uint8_t *)respBuf;
    size_t   rs = (resp && resp_size > 0) ? resp_size : (size_t)RESP_BUF_LEN;

// 1. ПЕРЕД ЦИКЛОМ обнуляем статус обязательно!
memset(&rsp->data, 0, sizeof(rsp->data));

while (attempts--) {
    // 1. Даем библиотеке обработать входящий UART
    bool ring_completed = modem.httpDidRing(profile, rb, rs, rsp);
    
    // 2. Смотрим, что библиотека записала в поле статуса/события
    int current_status = rsp->data.httpResponse.httpStatus;

    // Лог для отладки (вы уже видели здесь 75)
    if (current_status != 0) {
        ESP_LOGD(TAG, "LTE: current_status=%d, method=%d", current_status, method);
    }

    // 3. ХАК ДЛЯ POST: Если мы поймали событие RING (75)
    if (method == NET_POST && current_status == WALTER_HTTP_EVENT_RING) {
        ESP_LOGI(TAG, "LTE: POST Success detected via RING event (75). Fast exit.");
        
        // ОБЯЗАТЕЛЬНО закрываем сессию, чтобы остановить фоновые AT+SQNHTTPRCV
        modem.httpClose(profile); 
        
        delete rsp;
        return 200; // Возвращаем честный HTTP 200
    }

    // 4. СТАНДАРТНАЯ ЛОГИКА (для GET и других случаев)
    if (current_status >= 200 && current_status < 300) {
        
        if (method == NET_GET) {
            // Для GET нам мало просто увидеть RING, нам нужно, чтобы DidRing 
            // подтвердил вычитку данных (true) или подтвердил пустое тело.
            if (ring_completed || rsp->data.httpResponse.contentLength == 0) {
                ESP_LOGI(TAG, "LTE: GET Success, status %d", current_status);
                if (ring_completed) {
                    size_t clen = rsp->data.httpResponse.contentLength;
                    if (clen < rs) rb[clen] = '\0'; else rb[rs-1] = '\0';
                } else if (rs > 0) {
                    rb[0] = '\0';
                }
                delete rsp;
                return current_status;
            }
        } else {
            // Для других методов (если статус вдруг сразу стал 200)
            delete rsp;
            return current_status;
        }
    }

    // 5. Обработка явных ошибок (4xx, 5xx)
    if (current_status >= 400) {
        ESP_LOGE(TAG, "LTE: HTTP Error %d", current_status);
        delete rsp;
        return current_status;
    }

    vTaskDelay(pdMS_TO_TICKS(100));
}

    ESP_LOGW(TAG, "lte: response timeout");
    delete rsp;
    return NET_HTTP_ERR_TIMEOUT;
}
