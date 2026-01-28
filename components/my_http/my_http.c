#include "my_http.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_wifi.h"

#include "freertos/event_groups.h"
#include "freertos/task.h"
/*#include <inttypes.h>*/
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "esp_mac.h"

#include "esp_spiffs.h"
#include "mbedtls/sha256.h"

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

/*#define MAX_HTTP_OUTPUT_BUFFER 2048*/
static const char *TAG = "HTTP";
extern void utc_update(uint32_t unix_time);

/*extern EventGroupHandle_t s_wifi_event_group;
extern bool http_data_ready;*/
// External sensor data

#define GET_CREDENTIALS GET_STR_ORBIC //"http://162.214.96.65:8000/api?mac="


//#define GET_URL "http://162.214.96.65:8000"

#define PATH_POST "/api/v1/vyHliCXI34N7OzhWaDl7/telemetry"
#define HOST_POST "thingsboard.cloud"
#define PORT_POST 80
#define URL_BUF_LEN 256
/*extern int16_t MaxPressure, MaxSpeed, MaxV, To, Tm, Tb, TorqueNm;
extern uint32_t TimeStamp;
extern uint32_t DALLASKEY;
extern uint32_t ElongTime;
extern float MaxLflow;
extern uint8_t mac[6];
extern char token[64];
extern char mac_value[18];*/

char *url;

bool http_get_all_server_data(server_data_t *server_data) {

	if (!server_data) {
		ESP_LOGE(TAG, "server_data is NULL");
		return false;
	}

	if (server_data->valid) {
		ESP_LOGE(TAG, "server_data has already been fetched");
		return true;
	}

	if (esp_read_mac(mac, ESP_MAC_WIFI_STA) != ESP_OK) {
		ESP_LOGE(TAG, "Failed to get MAC");
		return false;
	}

	// Преобразуем MAC в строку
	// "XX:XX:XX:XX:XX:XX" + \0
	snprintf(mac_value, sizeof(mac_value), "%02X:%02X:%02X:%02X:%02X:%02X&type=INIT",
			 mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

	// char url[256];
	url = (char *)heap_caps_malloc(URL_BUF_LEN,
										 MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);

	if (!url) {
		ESP_LOGE("HTTP", "No PSRAM for payload");
		return false;
	}

	snprintf(url, URL_BUF_LEN, "%s%s", GET_CREDENTIALS, mac_value);
	ESP_LOGI(TAG, "Request URL: %s", url);

	esp_http_client_config_t config = {.url = url,
									   .buffer_size = 1024,
									   .buffer_size_tx = 1024,
									   .method = HTTP_METHOD_GET};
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

	char *response = heap_caps_malloc(content_length + 1,
									  MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
	if (!response) {
		ESP_LOGE(TAG, "PSRAM alloc failed, len=%d", content_length);
		return ESP_ERR_NO_MEM;
	}

	int read_len =
		esp_http_client_read_response(client, response, content_length);
	if (read_len <= 0) {
		ESP_LOGE(TAG, "Failed to read response");
		heap_caps_free(response);
		esp_http_client_cleanup(client);
		return false;
	}
	response[read_len] = '\0';

	ESP_LOGI(TAG, "response: %s", (char *)response);

	cJSON *root = cJSON_Parse(response);
	if (!root) {
		ESP_LOGE(TAG, "JSON parse failed");
		heap_caps_free(response);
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
	// COPY_STR_FIELD("mac", mac_val);
	COPY_STR_FIELD("location", location);
	COPY_STR_FIELD("pumpname", pumpname);
	COPY_STR_FIELD("sernum", sernum);
	COPY_STR_FIELD("token", token);

	strncpy(token, server_data->token, sizeof(token) - 1);
	token[sizeof(token) - 1] = '\0';

	cJSON *utc_item = cJSON_GetObjectItem(root, "utc");
	if (utc_item && cJSON_IsNumber(utc_item)) {
		server_data->utc = (uint32_t)utc_item->valuedouble;
	}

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

	server_data->valid = true;

	cJSON_Delete(root);
	heap_caps_free(response);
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

bool http_send_pump_telemetry(void) {
	char response[MAX_HTTP_OUTPUT_BUFFER + 1] = {0};
	bool ret = false;

	esp_http_client_config_t config = {
		.host = HOST_POST,
		.port = PORT_POST,
		.buffer_size = 1024,
		.buffer_size_tx = 1024,
		.path = token,
		.method = HTTP_METHOD_POST,
		.event_handler = _http_event_handler,
		.user_data = response,
	};

	esp_http_client_handle_t client = esp_http_client_init(&config);
	if (client == NULL) {
		ESP_LOGE(TAG, "Failed to init http client");
		return false;
	}

	esp_http_client_set_header(client, "Content-Type", "application/json");
	/*
		char body[150];
	*/
	char *body = (char *)heap_caps_malloc(URL_BUF_LEN,
										  MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);

	if (!body) {
		ESP_LOGE("HTTP", "No PSRAM for payload");
		return false;
	}
	get_http_pump_data(body, URL_BUF_LEN);
	ESP_LOGI(TAG, "HTTP body: %s", body);
	esp_http_client_set_post_field(client, body, strlen(body));

	esp_err_t err = esp_http_client_perform(client);
	if (err == ESP_OK) {
		ESP_LOGI(TAG, "HTTP Status = %d",
				 esp_http_client_get_status_code(client));
		ret = true;
	} else {
		ESP_LOGE(TAG, "HTTP POST failed: %s", esp_err_to_name(err));
	}

	esp_http_client_cleanup(client);
	return ret;
}

bool esp_wifi_check_server_updates(bool *ota_state) {

	snprintf(url, URL_BUF_LEN, "%s%s", BASE_URL, CHECK_OTA_UPDATES);

	esp_http_client_config_t config = {
		.url = url,
		.method = HTTP_METHOD_GET,
		.timeout_ms = 8000,
	};

	esp_http_client_handle_t client = esp_http_client_init(&config);
	if (!client) {
		return false;
	}

	if (esp_http_client_open(client, 0) != ESP_OK) {
		esp_http_client_cleanup(client);
		return false;
	}

	int content_length = esp_http_client_fetch_headers(client);
	int status = esp_http_client_get_status_code(client);

	if (status != 200 || content_length <= 0 || content_length > 32) {
		ESP_LOGE(TAG, "HTTP status=%d len=%d", status, content_length);
		esp_http_client_close(client);
		esp_http_client_cleanup(client);
		return false;
	}

	static char response[33]; // запас
	int read = 0;

	while (read < content_length) {
		int r = esp_http_client_read(client, response + read,
									 content_length - read);
		if (r <= 0)
			break;
		read += r;
	}

	response[read] = '\0';

	ESP_LOGI(TAG, "Response: %s", response);

	cJSON *root = cJSON_Parse(response);
	if (!root) {
		esp_http_client_close(client);
		esp_http_client_cleanup(client);
		return false;
	}

	cJSON *upd = cJSON_GetObjectItem(root, "updates");
	if (!upd || !cJSON_IsBool(upd)) {
		cJSON_Delete(root);
		esp_http_client_close(client);
		esp_http_client_cleanup(client);
		return false;
	}

	*ota_state = cJSON_IsTrue(upd);

	cJSON_Delete(root);
	esp_http_client_close(client);
	esp_http_client_cleanup(client);
	return true;
}

// Храним ожидаемый SHA256 в виде строки (64 hex + '\0')
/*static char expected_sha256[65] = {0};

bool calc_file_sha256(char *out_hex, size_t out_len) {
	if (!out_hex || out_len < 65) // проверяем корректность буфера
		return false;

	FILE *f = fopen(FIRMWARE_FILE_PATH_SPIFFS, "rb");
	if (!f)
		return false;

	mbedtls_sha256_context ctx;
	mbedtls_sha256_init(&ctx);
	mbedtls_sha256_starts(&ctx, 0); // 0 = SHA-256, 1 = SHA-224

	unsigned char *buf = (unsigned char *)malloc(1024);
	if (!buf) {
		fclose(f);
		return false;
	}

	size_t r;
	while ((r = fread(buf, 1, 1024, f)) > 0) {
		mbedtls_sha256_update(&ctx, buf, r);
	}

	free(buf);
	fclose(f);

	uint8_t hash[32];
	mbedtls_sha256_finish(&ctx, hash);

	for (int i = 0; i < 32; i++) {
		sprintf(out_hex + i * 2, "%02x", hash[i]);
	}
	out_hex[64] = '\0'; // нуль-терминатор
	return true;
}
*/
extern const char ca_pem_start[] asm("_binary_ca_pem_start");
extern const char ca_pem_end[] asm("_binary_ca_pem_end");


#include "esp_https_ota.h"

bool download_firmware_to_spiffs(void) {
	/*esp_http_client_config_t cfg = {
		.url = BASE_URL_NOT_HTTPS GET_SHA256_FIRMWARE,
		.timeout_ms = 8000,
		//.cert_pem = ca_pem_start,
		.method = HTTP_METHOD_GET,
		//.transport_type = HTTP_TRANSPORT_OVER_SSL, // всё равно TLS, но без
		// проверки сертификата
		//.skip_cert_common_name_check = true,	   // не проверять CN
		//.cert_pem = NULL,						   // не передаем CA
	};

	esp_http_client_handle_t client = esp_http_client_init(&cfg);
	if (!client)
		return false;

	if (esp_http_client_open(client, 0) != ESP_OK) {
		ESP_LOGE(TAG, "SHA open failed");
		esp_http_client_cleanup(client);
		return false;
	}

	int content_length = esp_http_client_fetch_headers(client);
	int status = esp_http_client_get_status_code(client);

	if (status != 200) {
		ESP_LOGE(TAG, "SHA HTTP %d", status);
		esp_http_client_close(client);
		esp_http_client_cleanup(client);
		return false;
	}

	if (content_length != 64) {
		ESP_LOGE(TAG, "SHA length mismatch: %d", content_length);
		esp_http_client_close(client);
		esp_http_client_cleanup(client);
		return false;
	}

	char sha_buf[70] = {0};
	int read = 0;
	while (read < content_length) {
		int r =
			esp_http_client_read(client, sha_buf + read, content_length - read);
		if (r <= 0) {
			ESP_LOGE(TAG, "SHA read failed");
			esp_http_client_close(client);
			esp_http_client_cleanup(client);
			return false;
		}
		read += r;
	}

	// чистим потенциальные CRLF
	for (int i = 0; i < read; i++) {
		if (sha_buf[i] == '\r' || sha_buf[i] == '\n') {
			sha_buf[i] = 0;
			break;
		}
	}

	if (strlen(sha_buf) != 64) {
		ESP_LOGE(TAG, "SHA invalid len %d", (int)strlen(sha_buf));
		esp_http_client_close(client);
		esp_http_client_cleanup(client);
		return false;
	}

	strncpy(expected_sha256, sha_buf, 65);
	expected_sha256[64] = 0;

	esp_http_client_close(client);
	esp_http_client_cleanup(client);*/
	
	 
	// Настройка OTA
    esp_http_client_config_t http_cfg = {
        .url = BASE_URL_NOT_HTTPS DOWNLOAD_FIRMWARE, 
        //.timeout_ms = 8000,
        // .method = HTTP_METHOD_GET, 
        .cert_pem = ca_pem_start          // Сертификат сервера?почему сервера если esp - клиент
    };

    esp_https_ota_config_t ota_cfg = {
        .http_config = &http_cfg
        // ota_cfg.partial_http_download = true;
    };
	esp_err_t ret = esp_https_ota(&ota_cfg);
	
	if(ret == ESP_OK) {
        ESP_LOGI("OTA", "OTA update successful, restarting...");
        esp_restart(); // Перезагрузка для запуска новой прошивки
    } else {
        ESP_LOGE("OTA", "OTA update failed: %s", esp_err_to_name(ret));
    }

	/*// download firmware
	esp_http_client_config_t cfg2 = {
		.url = BASE_URL_NOT_HTTPS DOWNLOAD_FIRMWARE,
		.timeout_ms = 8000,
		//.cert_pem = ca_pem_start,
		.method = HTTP_METHOD_GET,
		//.transport_type = HTTP_TRANSPORT_OVER_SSL, // всё равно TLS, но без
		// проверки сертификата
		//.skip_cert_common_name_check = true, // не проверять CN
		//.cert_pem = NULL,					 // не передаем CA
	};

	client = esp_http_client_init(&cfg2);
	if (!client) {

		ESP_LOGE(TAG, "Client init failed");
		return false;
	}

	if (esp_http_client_open(client, 0) != ESP_OK) {
		ESP_LOGE(TAG, "FW open failed");
		esp_http_client_cleanup(client);
		return false;
	}

	content_length = esp_http_client_fetch_headers(client);
	status = esp_http_client_get_status_code(client);

	if (status != 200) {
		ESP_LOGE(TAG, "Firmware HTTP %d", status);
		esp_http_client_close(client);
		esp_http_client_cleanup(client);
		return false;
	}

	if (content_length == 0) {
		ESP_LOGE(TAG, "Firmware length == 0");
		esp_http_client_close(client);
		esp_http_client_cleanup(client);
		return false;
	}

	FILE *fw = fopen(FIRMWARE_FILE_PATH_SPIFFS, "wb");
	if (!fw) {
		ESP_LOGE(TAG, "Cannot open firmware file");
		esp_http_client_close(client);
		esp_http_client_cleanup(client);
		return false;
	}

	char *buf = malloc(1024);
	if (!buf) {
		fclose(fw);
		esp_http_client_close(client);
		esp_http_client_cleanup(client);
		return false;
	}

	int r;
	size_t total_bytes = 0; // счётчик общего размера
	ESP_LOGI(TAG, "downloading ..." );
	while ((r = esp_http_client_read(client, buf, 1024)) > 0) {
		fwrite(buf, 1, r, fw);
		total_bytes += r; // добавляем к общему счётчику
		// ESP_LOGI(TAG, "got %d bytes", (int)total_bytes);
		//printf(".");
		//fflush(stdout);
		//esp_log_write(ESP_LOG_INFO, TAG, ".");
	} 

	ESP_LOGI(TAG, "Downloaded %d bytes", (int)total_bytes);

	free(buf);
	fclose(fw);
	esp_http_client_close(client);
	esp_http_client_cleanup(client);*/

	//
	// ПРОВЕРКА SHA
	//

	/*char calc_sha[65];
	if (!calc_file_sha256(calc_sha, sizeof(calc_sha))) {
		ESP_LOGE(TAG, "SHA calc failed");
		return false;
	}

	if (strcasecmp(calc_sha, expected_sha256) != 0) {
		ESP_LOGE(TAG, "SHA mismatch: expected %s, got %s", expected_sha256,
				 calc_sha);
		return false;
	}
*/
	ESP_LOGI(TAG, "Firmware downloaded OK");

	return true;
}

void wifi_disconnect(void) { ESP_ERROR_CHECK(esp_wifi_stop()); }

void http_sender_task(void *arg) {
	ESP_LOGI(TAG, "http_sender_task start");
	http_send_pump_telemetry();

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
