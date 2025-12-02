#include "my_http.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include <inttypes.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAIL_BIT BIT1

// #define PATH "/api/v1/m0G6zzNJzZKh9bSc2jyC/telemetry"
//  241000SBP168H-2507-110
// #define PATH "/api/v1/T3u5OdBzdgPNlTjB9iDW/telemetry"
// 241000SBP268H-2507-111
// #define PATH "/api/v1/g2b4PPQEAtP5P6HwYMFg/telemetry"
// 241000SBP368A-2507-112

/*
http://162.214.96.65:8000/db
http://162.214.96.65:8000/api
http://162.214.96.65:8000/api?mac=AA:BB:CC:DD:EE:FF

*/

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


#define GET_URL "http://162.214.96.65:8000"

#define PATH_POST "/api/v1/vyHliCXI34N7OzhWaDl7/telemetry"
#define HOST_POST "thingsboard.cloud"
#define PORT_POST 80
extern int16_t MaxPressure, MaxSpeed, MaxV, To, Tm, Tb, TorqueNm;
extern uint32_t TimeStamp;
extern uint32_t DALLASKEY;
extern uint32_t ElongTime;
extern float MaxLflow;
extern uint8_t mac[6]; 
extern char token[64]; 
extern char mac_value[18];

const uint8_t AES_KEY[AES_KEY_LEN] = {'h', 'Z', '4', 'i', 't', '2',
									  '0', 'a', 'b', 'c', '4', '8',
									  '9', 'd', '1', 'e'}; // 16 байт

int decrypt_aes_ctr_base64(const char *b64_input, uint8_t *output,
						   size_t *olen) {
	size_t b64_len = strlen(b64_input);
	uint8_t buf[256]; // буфер для base64 decode
	size_t decoded_len = 0;

	if (mbedtls_base64_decode(buf, sizeof(buf), &decoded_len,
							  (const uint8_t *)b64_input, b64_len) != 0)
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
	if (mbedtls_aes_crypt_ctr(&aes, decoded_len - 8, &nc_off, nonce_counter,
							  stream_block, buf + 8, output) != 0) {
		mbedtls_aes_free(&aes);
		return -1;
	}

	*olen = decoded_len - 8;
	mbedtls_aes_free(&aes);
	return 0;
}
  
bool http_get_all_server_data(server_data_t *server_data) {
	if (esp_read_mac(mac, ESP_MAC_WIFI_STA) != ESP_OK) {
		ESP_LOGE(TAG, "Failed to get MAC");
		return false;
	}

	// Преобразуем MAC в строку
      // "XX:XX:XX:XX:XX:XX" + \0
    snprintf(mac_value, sizeof(mac_value),
             "%02X:%02X:%02X:%02X:%02X:%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

    char url[256];
    snprintf(url, sizeof(url), "%s%s", GET_CREDENTIALS, mac_value);
    ESP_LOGI(TAG, "Request URL: %s", url);

	esp_http_client_config_t config = {.url = url, .method = HTTP_METHOD_GET};
	esp_http_client_handle_t client = esp_http_client_init(&config);
	if (!client) {
		ESP_LOGE(TAG, "Failed to init http client");
		return false;
	}

	if (esp_http_client_open(client, 0) != ESP_OK) {
		ESP_LOGE(TAG, "Failed to open HTTP connection");
		esp_http_client_cleanup(client);
		return false;
	}

	int content_length = esp_http_client_fetch_headers(client);
	if (content_length <= 0)
		content_length = 1024;

	char *response = malloc(content_length + 1);
	if (!response) {
		ESP_LOGE(TAG, "Malloc failed");
		esp_http_client_cleanup(client);
		return false;
	}

	int read_len =
		esp_http_client_read_response(client, response, content_length);
	if (read_len <= 0) {
		ESP_LOGE(TAG, "Failed to read response");
		free(response);
		esp_http_client_cleanup(client);
		return false;
	}
	response[read_len] = '\0';

	cJSON *root = cJSON_Parse(response);
	if (!root) {
		ESP_LOGE(TAG, "JSON parse failed");
		free(response);
		esp_http_client_cleanup(client);
		return false;
	}

#define COPY_STR_FIELD(json_name, field)                                       \
	do {                                                                       \
		cJSON *item = cJSON_GetObjectItem(root, json_name);                    \
		if (item && cJSON_IsString(item)) {                                    \
			size_t maxlen = sizeof(server_data->field);                        \
			strncpy(server_data->field, item->valuestring, maxlen - 1);        \
			server_data->field[maxlen - 1] = '\0';                             \
		}                                                                      \
	} while (0)
	//COPY_STR_FIELD("mac", mac_val);
	COPY_STR_FIELD("location", location);
	COPY_STR_FIELD("pumpname", pumpname);
	COPY_STR_FIELD("sernum", sernum);
	COPY_STR_FIELD("token", token);

	strncpy(token, server_data->token, sizeof(token) - 1);
	token[sizeof(token) - 1] = '\0';

	cJSON *utc_item = cJSON_GetObjectItem(root, "utc");
	if (utc_item && cJSON_IsNumber(utc_item))
		server_data->utc = (uint32_t)utc_item->valuedouble;

	utc_update(server_data->utc);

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
			} else
				cred->ssid[0] = '\0';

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
				} else
					cred->password[0] = '\0';
			} else
				cred->password[0] = '\0';

			server_data->cred_count++;
		}
	}

	cJSON_Delete(root);
	free(response);
	esp_http_client_cleanup(client);
	return true;
}

// esp_err_t _http_event_handler(esp_http_client_event_t *evt) { return ESP_OK;
// }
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
			buffer[copy_len] = 0; // null-terminate
		}
		break;
	default:
		break;
	}
	return ESP_OK;
}
 

void get_http_pump_data(char *payload, size_t payload_size) {
    // Формируем JSON-строку
    snprintf(payload, payload_size,
             "{\"ID\":\"%s\",\"F\":%.2f,\"P\":%d,\"To\":%d,"
             "\"Tm\":%d,\"Tb\":%.2f,\"Nm\":%.2f,\"U\":%d,\"t\":%.2f,\"UTC\":%lu,\"DS\":%08lX}",
             mac_value,
             MaxLflow,
             MaxPressure,
             To,
             Tm,
             ((float)Tb * 9.0f / 5.0f) + 32.0f,   // °C → °F
             (float)TorqueNm,                      // мН·м → Н·м
             MaxV,
             (float)ElongTime / 1000.0f,          // мс → сек
             (unsigned long)TimeStamp,
             (unsigned long)DALLASKEY);
}

static void http_rest_with_url(void) {
	char response[MAX_HTTP_OUTPUT_BUFFER + 1] = {0};

	esp_http_client_config_t config = {
		.host = HOST_POST,
		.port = PORT_POST,
		.path = token,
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

	char body[150];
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
