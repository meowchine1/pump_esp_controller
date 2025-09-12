#include "my_http.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include <inttypes.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h> 
#include "esp_wifi.h"

#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAIL_BIT BIT1

// #define PATH "/api/v1/m0G6zzNJzZKh9bSc2jyC/telemetry"
//  241000SBP168H-2507-110
// #define PATH "/api/v1/T3u5OdBzdgPNlTjB9iDW/telemetry"
// 241000SBP268H-2507-111
// #define PATH "/api/v1/g2b4PPQEAtP5P6HwYMFg/telemetry"
// 241000SBP368A-2507-112
 

#define MAX_HTTP_OUTPUT_BUFFER 2048
static const char *TAG = "HTTP";
extern void utc_update(uint32_t unix_time);

/*extern EventGroupHandle_t s_wifi_event_group;
extern bool http_data_ready;*/
// External sensor data

#define GET_CREDENTIALS "http://162.214.96.65:8000/api?mac="

#include "cJSON.h"
#include "esp_mac.h"
#include "mbedtls/aes.h"
#include "mbedtls/base64.h"
#define AES_KEY_LEN 16 
const uint8_t AES_KEY[AES_KEY_LEN] = { 'h','Z','4','i','t','2','0','a','b','c','4','8','9','d','1','e' }; // 16 байт

int decrypt_aes_ctr_base64(const char *b64_input, uint8_t *output, size_t *olen) {
    size_t b64_len = strlen(b64_input);
    uint8_t buf[256]; // буфер для base64 decode
    size_t decoded_len = 0;

    if (mbedtls_base64_decode(buf, sizeof(buf), &decoded_len,
                              (const uint8_t*)b64_input, b64_len) != 0)
        return -1;

    if (decoded_len < 8) // минимум nonce
        return -1;

    // первые 8 байт — nonce
    uint8_t nonce_counter[16] = {0};
    memcpy(nonce_counter, buf, 8); // nonce
    // вторые 8 байт = счётчик = 0 (начальное значение Counter.new)

    mbedtls_aes_context aes;
    mbedtls_aes_init(&aes);
    mbedtls_aes_setkey_enc(&aes, AES_KEY, 128);

    uint8_t stream_block[16] = {0};
    size_t nc_off = 0;

    // всё после nonce = ciphertext
    if (mbedtls_aes_crypt_ctr(&aes, decoded_len - 8, &nc_off,
                              nonce_counter, stream_block,
                              buf + 8, output) != 0) {
        mbedtls_aes_free(&aes);
        return -1;
    }

    *olen = decoded_len - 8;
    mbedtls_aes_free(&aes);
    return 0;
}
 
                        
bool http_get_all_server_data(server_data_t *server_data) {
    // 1. Получаем MAC
    uint8_t mac[6];
    esp_err_t ret = esp_read_mac(mac, ESP_MAC_WIFI_STA);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get MAC (%s)", esp_err_to_name(ret));
        return false;
    }

    // 2. MAC -> строка
    snprintf(server_data->mac_val, 32, "%02X:%02X:%02X:%02X:%02X:%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

    // 3. Формируем URL
    char url[256];
    snprintf(url, sizeof(url), "%s%s", GET_CREDENTIALS, server_data->mac_val);
    ESP_LOGI(TAG, "Request URL: %s", url);

    // 4. HTTP GET
    esp_http_client_config_t config = { .url = url, .method = HTTP_METHOD_GET };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (!client) {
        ESP_LOGE(TAG, "Failed to init http client");
        return false;
    }

    ret = esp_http_client_open(client, 0);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to open HTTP connection: %s", esp_err_to_name(ret));
        esp_http_client_cleanup(client);
        return false;
    }

    int content_length = esp_http_client_fetch_headers(client);
    if (content_length <= 0) {
        ESP_LOGW(TAG, "No content_length, using fallback buffer");
        content_length = 1024; // запас на случай chunked-ответа
    }

    char *response = malloc(content_length + 1);
    if (!response) {
        ESP_LOGE(TAG, "Malloc failed");
        esp_http_client_cleanup(client);
        return false;
    }

    int read_len = esp_http_client_read_response(client, response, content_length);
    if (read_len <= 0) {
        ESP_LOGE(TAG, "Failed to read response");
        free(response);
        esp_http_client_cleanup(client);
        return false;
    }
    response[read_len] = '\0';
    ESP_LOGI(TAG, "Response: %s", response);

    // ---- Разбор JSON ----
    cJSON *root = cJSON_Parse(response);
    if (!root) {
        ESP_LOGE(TAG, "JSON parse failed");
        free(response);
        esp_http_client_cleanup(client);
        return false;
    }

    // Поля
    const cJSON *item;
    item = cJSON_GetObjectItem(root, "location");
    if (item && cJSON_IsString(item)) { strncpy(server_data->location, item->valuestring, 63); server_data->location[63] = '\0'; }
    item = cJSON_GetObjectItem(root, "pumpname");
    if (item && cJSON_IsString(item)) { strncpy(server_data->pumpname, item->valuestring, 63); server_data->pumpname[63] = '\0'; }
    item = cJSON_GetObjectItem(root, "sernum");
    if (item && cJSON_IsString(item)) { strncpy(server_data->sernum, item->valuestring, 63); server_data->sernum[63] = '\0'; }
    item = cJSON_GetObjectItem(root, "token");
    if (item && cJSON_IsString(item)) { strncpy(server_data->token, item->valuestring, 63); server_data->token[63] = '\0'; }
    item = cJSON_GetObjectItem(root, "utc");
    if (item && cJSON_IsNumber(item)) server_data->utc = (uint32_t)item->valuedouble;
    
    utc_update(server_data->utc);

    ESP_LOGI(TAG, "Location: %s", server_data->location);
    ESP_LOGI(TAG, "MAC: %s", server_data->mac_val);
    ESP_LOGI(TAG, "Pump: %s", server_data->pumpname);
    ESP_LOGI(TAG, "Serial: %s", server_data->sernum);
    ESP_LOGI(TAG, "Token: %s", server_data->token);
    ESP_LOGI(TAG, "UTC: %u", server_data->utc);

    // ---- Разбор wifi_credentials ----
    cJSON *wifi_array = cJSON_GetObjectItem(root, "wifi_credentials");
    server_data->cred_count = 0;
    if (wifi_array && cJSON_IsArray(wifi_array)) {
        int count = cJSON_GetArraySize(wifi_array);
        if (count > MAX_WIFI) count = MAX_WIFI;
        for (int i = 0; i < count; i++) {
            cJSON *wifi_item = cJSON_GetArrayItem(wifi_array, i);

            // SSID
            item = cJSON_GetObjectItem(wifi_item, "ssid");
            if (item && cJSON_IsString(item)) {
                size_t len = strlen(item->valuestring);
                if (len >= MAX_SSID_LEN) {
                    ESP_LOGE(TAG, "SSID too long, ignoring");
                    server_data->wifi_credentials[i].ssid[0] = '\0';
                } else {
                    strncpy(server_data->wifi_credentials[i].ssid, item->valuestring, sizeof(server_data->wifi_credentials[i].ssid)-1);
					server_data->wifi_credentials[i].ssid[sizeof(server_data->wifi_credentials[i].ssid)-1] = '\0';
                }
            } else {
                server_data->wifi_credentials[i].ssid[0] = '\0';
            }

            // Password
            item = cJSON_GetObjectItem(wifi_item, "password");
            if (item && cJSON_IsString(item)) {
                uint8_t decrypted[128];
                size_t decrypted_len = 0;
                if (decrypt_aes_ctr_base64(item->valuestring, decrypted, &decrypted_len) == 0) {
                    if (decrypted_len >= MAX_PASSWORD_LEN) {
                        ESP_LOGE(TAG, "Password too long, ignoring");
                        server_data->wifi_credentials[i].password[0] = '\0';
                    } else {
                        memcpy(server_data->wifi_credentials[i].password, decrypted, decrypted_len);
                        server_data->wifi_credentials[i].password[decrypted_len] = '\0';
                    }
                } else {
                    ESP_LOGE(TAG, "Failed to decrypt WiFi password");
                    server_data->wifi_credentials[i].password[0] = '\0';
                }
            } else {
                server_data->wifi_credentials[i].password[0] = '\0';
            }

            ESP_LOGI(TAG, "WiFi[%d] SSID: %s", i, server_data->wifi_credentials[i].ssid);
            ESP_LOGI(TAG, "WiFi[%d] Password: %s", i, server_data->wifi_credentials[i].password);
            (server_data->cred_count)++;
        }
    } else {
        ESP_LOGI(TAG, "No wifi_array in JSON");
    }

    cJSON_Delete(root);
    free(response);
    esp_http_client_cleanup(client);
    return true;
}

//esp_err_t _http_event_handler(esp_http_client_event_t *evt) { return ESP_OK; }
esp_err_t _http_event_handler(esp_http_client_event_t *evt) {
    switch (evt->event_id) {
    case HTTP_EVENT_ON_DATA:
        if (!esp_http_client_is_chunked_response(evt->client)) {
            // evt->user_data должен быть заранее выделен (что ты уже сделал)
            char *buffer = (char *)evt->user_data;

            // Проверка на выход за пределы буфера не реализована — добавим:
            int copy_len = evt->data_len;
            int buffer_len = MAX_HTTP_OUTPUT_BUFFER;

            if (copy_len > buffer_len - 1)
                copy_len = buffer_len - 1;

            memcpy(buffer, evt->data, copy_len);
            buffer[copy_len] = 0;  // null-terminate
        }
        break;
    default:
        break;
    }
    return ESP_OK;
}



#define GET_URL "http://162.214.96.65:8000"

#define PATH_POST "/api/v1/vyHliCXI34N7OzhWaDl7/telemetry"
#define HOST_POST "thingsboard.cloud"
#define PORT_POST 80
extern int16_t MaxPressure, MaxSpeed, MaxV, To, Tm, Tb, TorqueNm;
extern uint32_t TimeStamp;
extern uint32_t ElongTime;
extern float MaxLflow;
extern uint8_t mac[6];

 
void get_http_pump_data(char *payload, size_t payload_size) {

  // Формируем JSON-строку
  snprintf(payload, payload_size,
       "{\"ID\":%02x%02x%02x%02x%02x%02x,\"F\":%.2f,\"P\":%d,\"To\":%d,"
       "\"Tm\":%d,\"Tb\":%d,\"Nm\":%.2f,\"U\":%d,\"t\":%.2f,\"UTC\":%lu}",
       mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], MaxLflow,
       MaxPressure, To, Tm,
       (Tb * 9 / 5) + 32,      // в °F
       (float)TorqueNm , // мН·м → Н·м
       MaxV,
       ((float)(ElongTime) / 1000),
       (unsigned long)TimeStamp); // мс → сек
}

static void http_rest_with_url(void) {
	char response[MAX_HTTP_OUTPUT_BUFFER + 1] = {0};

	esp_http_client_config_t config = {
		.host = HOST_POST,
		.port = PORT_POST,
		.path = PATH_POST,
		.method = HTTP_METHOD_POST,
		.event_handler = _http_event_handler,
		.user_data = response,
	};

	esp_http_client_handle_t client = esp_http_client_init(&config);
	if (client == NULL) {
		ESP_LOGE(TAG, "Failed to init http client");
		return;
	}

	esp_http_client_set_header(client, "Content-Type", "application/json");

	char body[128];
	get_http_pump_data(body, sizeof(body));
	ESP_LOGI(TAG, "HTTP body: %s", body);
	esp_http_client_set_post_field(client, body, strlen(body));

	esp_err_t err = esp_http_client_perform(client);
	if (err == ESP_OK) {
		ESP_LOGI(TAG, "HTTP Status = %d",
				 esp_http_client_get_status_code(client));
	} else {
		ESP_LOGE(TAG, "HTTP POST failed: %s", esp_err_to_name(err));
	}

	esp_http_client_cleanup(client);
}

void wifi_disconnect(void) { ESP_ERROR_CHECK(esp_wifi_stop()); }

void http_sender_task(void *arg) {
	ESP_LOGI(TAG, "http_sender_task start");
	http_rest_with_url();

	/*	EventBits_t bits =
			xEventGroupWaitBits(s_wifi_event_group, WIFI_CONNECTED_BIT, pdFALSE,
								pdTRUE, pdMS_TO_TICKS(0));
		if (!(bits & WIFI_CONNECTED_BIT)) {
			esp_wifi_connect();
			bits = xEventGroupWaitBits(s_wifi_event_group, WIFI_CONNECTED_BIT,
									   pdFALSE, pdTRUE, pdMS_TO_TICKS(4000));

			if ((bits & WIFI_CONNECTED_BIT)) {
				ESP_LOGI(TAG, "wifi connected successfully, send");
				http_rest_with_url();

			} else {
				ESP_LOGI(TAG, "wifi does not connected successfully");
			}

		} else {
			http_rest_with_url();
		}*/

	vTaskDelete(NULL);
}

int http_create_task() {

	BaseType_t xReturned =
		xTaskCreate(http_sender_task, "http_sender_task", 8192, NULL, 5, NULL);
	if (xReturned != pdPASS) {
		ESP_LOGE(TAG, "Failed to create HTTP http_sender_task %d", xReturned);
		return 1;
	}

	return 0;
}
