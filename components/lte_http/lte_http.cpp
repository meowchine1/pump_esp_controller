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

#include "cJSON.h"
#include "esp_mac.h"
#include "pump_data.h"
#include "lte_http.h"
#include "WalterModem.h"
#include "hal/uart_types.h" 
 
extern void utc_update(uint32_t unix_time);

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
//CONFIG_UINT8(MODEM_HTTP_PROFILE, 1)

/*CONFIG_UINT8(THINGSBOARD_PROFILE, 1)
CONFIG_UINT8(PYTHON_SERVER_PROFILE, 2)*/

static constexpr const uint8_t PYTHON_SERVER_PROFILE = 2;
static constexpr const uint8_t THINGSBOARD_PROFILE = 1;

static constexpr const char* LTE_THINGSBOARD_SERVER_NAME = CONFIG_LTE_THINGSBOARD_SERVER_NAME;
static constexpr const uint16_t LTE_THINGSBOARD_SERVER_PORT = CONFIG_LTE_THINGSBOARD_SERVER_PORT;
static constexpr const char* LTE_PYTHON_SERVER_NAME = CONFIG_LTE_PYTHON_SERVER_NAME;
static constexpr const uint16_t LTE_PYTHON_SERVER_PORT = CONFIG_LTE_PYTHON_SERVER_PORT;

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
bool lteConnected()
{
    WalterModemNetworkRegState regState = modem.getNetworkRegState();
    return (
        regState == WALTER_MODEM_NETWORK_REG_REGISTERED_HOME ||
        regState == WALTER_MODEM_NETWORK_REG_REGISTERED_ROAMING);
}

/**
 * @brief This function waits for the modem to be connected to the Lte network.
 * @return true if the connected, else false on timeout.
 */
bool waitForNetwork()
{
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
bool lteConnect()
{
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
    if (modem.setNetworkSelectionMode(WALTER_MODEM_NETWORK_SEL_MODE_AUTOMATIC)) {
        ESP_LOGI(TAG, "Network selection mode to was set to automatic");
    } else {
        ESP_LOGI(TAG, "Could not set the network selection mode to automatic");
        return false;
    }

    return waitForNetwork();
}
 
bool lte_http_get_all_server_data(server_data_t *server_data) {
	 
	uint8_t mac[6];
	if (esp_read_mac(mac, ESP_MAC_WIFI_STA) != ESP_OK) {
		ESP_LOGE(TAG, "Failed to get MAC");
		return false;
	}
	/*snprintf(server_data->mac_val, sizeof(server_data->mac_val),
			 "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3],
			 mac[4], mac[5]);*/
	char path[100]; 
	snprintf(path, sizeof(path), "%s%02X:%02X:%02X:%02X:%02X:%02X","/api?mac=", mac[0], mac[1], mac[2], mac[3],
			 mac[4], mac[5]);
	ESP_LOGI(TAG, "Request path: %s", path);
	
	
	WalterModemRsp rsp = {};
	char ctbuf[32];
    uint8_t respBuf[1024];
    
    if (!modem.httpQuery(PYTHON_SERVER_PROFILE, path,
                         WALTER_MODEM_HTTP_QUERY_CMD_GET,
                         ctbuf, sizeof(ctbuf))) {
        ESP_LOGE(TAG, "GET %s failed (query)", path);
        return false;
    }

    ESP_LOGI(TAG, "GET %s sent, waiting response...", path);

    short attempts = MAX_RECEIVE_COUNT;
    while (attempts--) {
        if (modem.httpDidRing(PYTHON_SERVER_PROFILE, respBuf, sizeof(respBuf), &rsp)) {
            ESP_LOGI(TAG, "status code: %d", rsp.data.httpResponse.httpStatus);
            ESP_LOGI(TAG, "content type: %s", ctbuf);

            // гарантируем, что JSON будет null-terminated
            size_t len = strnlen((char*)respBuf, sizeof(respBuf));
            if (len < sizeof(respBuf)) {
                respBuf[len] = '\0';
            } else {
                respBuf[sizeof(respBuf) - 1] = '\0';
            }

            ESP_LOGI(TAG, "response: %s", (char*)respBuf);

            // === JSON parsing ===
            cJSON *root = cJSON_Parse((char*)respBuf);
            if (!root) {
                ESP_LOGE(TAG, "JSON parse failed");
                return false;
            }

			#define COPY_STR_FIELD(json_name, field) \
			    do { \
			        cJSON *item = cJSON_GetObjectItem(root, json_name); \
			        if (item && cJSON_IsString(item)) { \
			            size_t maxlen = sizeof(server_data->field); \
			            strncpy(server_data->field, item->valuestring, maxlen - 1); \
			            server_data->field[maxlen - 1] = '\0'; \
			        } else { \
			            server_data->field[0] = '\0'; \
			        } \
			    } while (0)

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
                        strncpy(cred->ssid, ssid->valuestring, sizeof(cred->ssid) - 1);
                        cred->ssid[sizeof(cred->ssid) - 1] = '\0';
                    } else {
                        cred->ssid[0] = '\0';
                    }

                    cJSON *pwd = cJSON_GetObjectItem(wifi_item, "password");
                    if (pwd && cJSON_IsString(pwd)) {
                        uint8_t decrypted[128];
                        size_t decrypted_len = 0;
                        if (decrypt_aes_ctr_base64(pwd->valuestring, decrypted, &decrypted_len) == 0) {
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
            return true;
        }
        vTaskDelay(pdMS_TO_TICKS(SEND_DELAY_MS));
    }

    ESP_LOGW(TAG, "GET %s no response", path);
    return false;
}
 
bool lte_http_rest_with_url(void) {
    WalterModemRsp rsp = {};
    char ctbuf[32];
    char respBuf[MAX_HTTP_OUTPUT_BUFFER + 1] = {0};

    // Формируем тело запроса
    char body[128];
    get_http_pump_data(body, sizeof(body));
    ESP_LOGI(TAG, "HTTP body: %s", body);

    // Отправляем POST
    bool ok = modem.httpSend(
        THINGSBOARD_PROFILE,                  // ID профиля
        token,                               // путь 
        (uint8_t*)body, strlen(body),        // тело запроса
        WALTER_MODEM_HTTP_SEND_CMD_POST,     // тип POST
        WALTER_MODEM_HTTP_POST_PARAM_JSON, 
        ctbuf, sizeof(ctbuf),                // буфер для content-type
        &rsp,                                // структура ответа
        nullptr, nullptr                     // без callback
    );

    if (!ok) {
        ESP_LOGE(TAG, "POST %s failed (httpSend)", token);
        return false;
    }

    ESP_LOGI(TAG, "POST %s sent, waiting response...", token);

    short attempts = MAX_RECEIVE_COUNT;
    while (attempts--) {
        if (modem.httpDidRing(THINGSBOARD_PROFILE, (uint8_t*)respBuf, sizeof(respBuf), &rsp)) {
            ESP_LOGI(TAG, "status code: %d", rsp.data.httpResponse.httpStatus);
            ESP_LOGI(TAG, "content type: %s", ctbuf);
            ESP_LOGI(TAG, "response: %s", respBuf);
            return true;
        }
        vTaskDelay(pdMS_TO_TICKS(SEND_DELAY_MS));
    }

    ESP_LOGW(TAG, "POST %s no response", token);
    return false;
}

 

extern "C" void lte_main(void *pvParameter)
{
    ESP_LOGI(TAG, "WalterModem http example v1.0.0");
    esp_read_mac(dataBuf, ESP_MAC_WIFI_STA);
    ESP_LOGI(
        TAG,
        "Walter's MAC is: %02X:%02X:%02X:%02X:%02X:%02X",
        dataBuf[0],
        dataBuf[1],
        dataBuf[2],
        dataBuf[3],
        dataBuf[4],
        dataBuf[5]);

    /* Initialize the modem */
    if (WalterModem::begin(UART_NUM_2)) {
        ESP_LOGI(TAG, "Successfully initialized modem");
    } else {
        ESP_LOGE(TAG, "Could not initialize modem");  
    }

    /* Connect the modem to the lte network */
    if (!lteConnect()) {
        ESP_LOGE(TAG, "Could Not Connect to LTE");
    }
    
    ESP_LOGI(TAG, "LTE_PYTHON_SERVER_NAME=%s\tLTE_PYTHON_SERVER_PORT=%u\tLTE_THINGSBOARD_SERVER_NAME=%s\tLTE_THINGSBOARD_SERVER_PORT=%u",
         CONFIG_LTE_PYTHON_SERVER_NAME,
         CONFIG_LTE_PYTHON_SERVER_PORT,
         CONFIG_LTE_THINGSBOARD_SERVER_NAME,
         CONFIG_LTE_THINGSBOARD_SERVER_PORT);
    
    ESP_LOGE(TAG, "Could Not Connect to LTE");

/*
httpConfigProfile(
    uint8_t profileId,
    const char *serverName,
    uint16_t port,
    uint8_t tlsProfileId,
    bool useBasicAuth,
    const char *authUser,
    const char *authPass,
    uint16_t maxTimeout,
    uint16_t cnxTimeout,
    uint8_t inactivityTimeout,
    WalterModemRsp *rsp,
    walterModemCb cb,
    void *args)
*/

    if (!modem.httpConfigProfile(PYTHON_SERVER_PROFILE, LTE_PYTHON_SERVER_NAME, LTE_PYTHON_SERVER_PORT)) {
        ESP_LOGE(TAG, "Could not configure the PYTHON_SERVER_PROFILE");
    }
    
    if (!modem.httpConfigProfile(THINGSBOARD_PROFILE, LTE_THINGSBOARD_SERVER_NAME, LTE_THINGSBOARD_SERVER_PORT)) {
        ESP_LOGE(TAG, "Could not configure the THINGSBOARD_PROFILE");
    }
    
    ESP_LOGI(TAG, "LTE modem initialized and HTTP profile configured");


	lte_http_get_all_server_data(); // Get data drom python server

	run_lte_http_task();  // send telemetry data
    
    vTaskDelete(NULL);
}

/*
CONFIG(LTE_THINGSBOARD_SERVER_NAME, const char* , THINGSBOARD_HOST)
CONFIG_UINT16(LTE_THINGSBOARD_SERVER_PORT, 80)

CONFIG(LTE_PYTHON_SERVER_NAME, const char* , PYTHON_SERVER_HOST)
CONFIG_UINT16(LTE_PYTHON_SERVER_PORT, PYTHON_SERVER_PORT)
*/

void lte_http_sender_task(void *arg) {
	ESP_LOGI(TAG, "http_sender_task start");
	lte_http_rest_with_url();
	vTaskDelete(NULL);
}

int run_lte_http_task(void){
	BaseType_t xReturned =
		xTaskCreate(lte_http_sender_task, "lte_http_sender_task", 8192, NULL, 5, NULL);
	if (xReturned != pdPASS) {
		ESP_LOGE(TAG, "Failed to create HTTP http_sender_task %d", xReturned);
		return 1;
	}

	return 0;
}

