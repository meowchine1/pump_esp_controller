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
#include "logger.h"
#include "mbedtls/sha256.h"

#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAIL_BIT BIT1
// #define PATH_POST "/api/v1/vyHliCXI34N7OzhWaDl7/telemetry"
#define HOST_POST "thingsboard.cloud"
#define HOST_POST_URL "http://thingsboard.cloud"
#define PORT_POST 80

static const char *TAG = "HTTP";
extern void utc_update(uint32_t unix_time);

extern const char ca_pem_start[] asm("_binary_ca_pem_start");
extern const char ca_pem_end[] asm("_binary_ca_pem_end");
EXT_RAM_BSS_ATTR static char response[RESP_BUF_LEN];
EXT_RAM_BSS_ATTR static char url[URL_BUF_LEN];

EXT_RAM_BSS_ATTR static esp_http_client_handle_t own_server_client = NULL;
EXT_RAM_BSS_ATTR static esp_http_client_handle_t thingsboard_client = NULL;

esp_err_t _http_event_handler(esp_http_client_event_t *evt) {
	switch (evt->event_id) {
	case HTTP_EVENT_ON_DATA:
		if (!esp_http_client_is_chunked_response(evt->client)) {
			char *buffer = (char *)evt->user_data;

			// Проверка на выход за пределы буфера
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

void wifi_init_structures(void) {
	if (own_server_client == NULL) {
		esp_http_client_config_t own_server_config = {
			.url =  "https://pump.iotex.biz/api",
			//.host = PYTHON_HOST,	  .port = PYTHON_PORT,
			//.path = "/api",			  
			.buffer_size = 1024,
			.buffer_size_tx = 1024,	  .method = HTTP_METHOD_GET,
			.cert_pem = ca_pem_start, .cert_len = ca_pem_end - ca_pem_start,
		};
		own_server_client = esp_http_client_init(&own_server_config);

		if (!own_server_client) {
			ESP_LOGE(TAG, "Failed to init own_server_client");
			return;
		}
	}

	if (thingsboard_client == NULL) {
		esp_http_client_config_t thingsboard_config = {
			.host = THINGSBOARD_HOST,
			.port = THINGSBOARD_PORT,
			.buffer_size = 1024,
			.buffer_size_tx = 1024,
			.path = token,
			.method = HTTP_METHOD_POST,
			.skip_cert_common_name_check = true,
			.event_handler = _http_event_handler,
			.cert_pem = ca_pem_start,
			.cert_len = ca_pem_end - ca_pem_start,
			.user_data = response,
		};
		thingsboard_client = esp_http_client_init(&thingsboard_config);

		if (!thingsboard_client) {
			ESP_LOGE(TAG, "Failed to init thingsboard_client");
			return;
		}
	}
}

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
#if CONFIG_SPIRAM_MODE_QUAD
	uint8_t memory_type = 0;
#else
	uint8_t memory_type = 1;
#endif
	// Преобразуем MAC в строку
	// "XX:XX:XX:XX:XX:XX" + \0
	snprintf(mac_value, sizeof(mac_value), "%02X:%02X:%02X:%02X:%02X:%02X",
			 mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

	// char url[128];
	snprintf(
		url, URL_BUF_LEN, GET_COMMON_INFO_ORBIC, mac_value,
		memory_type); // "pump.iotex.biz/api?mac=%s&type=INIT&memory_type=%d"
	ESP_LOGI(TAG, "Request URL: %s", url);
	esp_http_client_set_url(own_server_client, url);
	// esp_http_client_set_method(own_server_client, HTTP_METHOD_GET);

	/*esp_http_client_config_t config = {.url = url,
									   .buffer_size = 1024,
									   .buffer_size_tx = 1024,
									   .cert_pem = ca_pem_start,
									   .cert_len = ca_pem_end - ca_pem_start,
									   .method = HTTP_METHOD_GET};
	esp_http_client_handle_t client = esp_http_client_init(&config);*/
	if (!own_server_client) {
		ESP_LOGE(TAG, "Failed to init http client");
		return false;
	}

	if (esp_http_client_open(own_server_client, 0) != ESP_OK) {
		ESP_LOGE(TAG, "Failed to open HTTP connection");
		esp_http_client_close(own_server_client);
		// esp_http_client_cleanup(own_server_client);
		return false;
	}

	int content_length = esp_http_client_fetch_headers(own_server_client);
	if (content_length <= 0)
		content_length = 1024;

	// char *response = heap_caps_malloc(content_length + 1,
	//   MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
	/*if (!response) {
		ESP_LOGE(TAG, "PSRAM alloc failed, len=%d", content_length);
		return ESP_ERR_NO_MEM;
	}*/

	int read_len = esp_http_client_read_response(own_server_client, response,
												 content_length);
	if (read_len <= 0) {
		ESP_LOGE(TAG, "Failed to read response");
		// esp_http_client_cleanup(own_server_client);
		esp_http_client_close(own_server_client);
		return false;
	}
	response[read_len] = '\0';

	ESP_LOGI(TAG, "response: %s", (char *)response);

	cJSON *root = cJSON_Parse(response);
	if (!root) {
		ESP_LOGE(TAG, "JSON parse failed");
		// esp_http_client_cleanup(own_server_client);
		esp_http_client_close(own_server_client);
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
	COPY_STR_FIELD("location", location);
	COPY_STR_FIELD("pumpname", pumpname);
	COPY_STR_FIELD("sernum", sernum);
	COPY_STR_FIELD("token", token);

	cJSON *item = cJSON_GetObjectItem(root, "valid_battery");
	if (item && cJSON_IsNumber(item)) {
		server_data->valid_battery = (item->valueint != 0);
	} else {
		server_data->valid_battery = false;
	}

	strncpy(token, server_data->token, sizeof(token) - 1);
	token[sizeof(token) - 1] = '\0';
	char tmp_url[128];

	snprintf(tmp_url, sizeof(tmp_url), "%s/api/v1/%s", HOST_POST_URL, token);

	esp_http_client_set_url(thingsboard_client, tmp_url);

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
	// heap_caps_free(response);
	esp_http_client_close(own_server_client);
	// url = NULL;
	// esp_http_client_cleanup(own_server_client);
	return true;
}

extern EXT_RAM_BSS_ATTR char pump_data[256];
// extern esp_err_t logger_get_record(char *data, size_t len);
bool http_send_pump_telemetry(void) {
	// char response[256] = {0};
	bool ret = false;
	/*
	esp_http_client_config_t config = {.url = url,
									   .buffer_size = 1024,
									   .buffer_size_tx = 1024,
									   .cert_pem = ca_pem_start,
									   .cert_len = ca_pem_end - ca_pem_start,
									   .method = HTTP_METHOD_GET};
	*/

	/*esp_http_client_config_t config = {
		.host = HOST_POST,
		.port = PORT_POST,
		.buffer_size = 1024,
		.buffer_size_tx = 1024,
		.path = token,
		.method = HTTP_METHOD_POST,
		.skip_cert_common_name_check = true,
		.event_handler = _http_event_handler,
		.cert_pem = ca_pem_start,
		.cert_len = ca_pem_end - ca_pem_start,
		.user_data = response,
	};

	esp_http_client_handle_t client = esp_http_client_init(&config);*/
	if (thingsboard_client == NULL) {
		ESP_LOGE(TAG, "Failed to init http thingsboard_client");
		return false;
	}

	esp_http_client_set_header(thingsboard_client, "Content-Type",
							   "application/json");

	const size_t len = 256;
	// char pump_data[256];
	esp_err_t err = logger_get_record(pump_data, len);
	if (err != ESP_OK) {
		ESP_LOGI(TAG, "no new data");
		esp_http_client_close(thingsboard_client);
		// esp_http_client_cleanup(client);
		return false;
	}
	ESP_LOGI(TAG, "HTTP body: %s", pump_data);

	esp_http_client_set_post_field(thingsboard_client, pump_data,
								   strlen(pump_data));

	err = esp_http_client_perform(thingsboard_client);

	int code = esp_http_client_get_status_code(thingsboard_client);
	if ((err == ESP_OK) && (code == 200)) {
		ESP_LOGI(TAG, "HTTP Status = %d",
				 esp_http_client_get_status_code(thingsboard_client));
		ret = true;
	} else {
		ESP_LOGE(TAG, "HTTP POST failed: %s", esp_err_to_name(err));
	}
	esp_http_client_close(thingsboard_client);
	// esp_http_client_cleanup(client);
	return ret;
}

bool esp_wifi_check_server_updates(bool *ota_state) {

	snprintf(url, URL_BUF_LEN, GET_OTA_STATUS_ORBIC, mac_value);

	/*esp_http_client_config_t config = {
		.url = url,
		.method = HTTP_METHOD_GET,
		.cert_pem = ca_pem_start,
		.cert_len = ca_pem_end - ca_pem_start,
		.timeout_ms = 8000,
	};

	esp_http_client_handle_t client = esp_http_client_init(&config);
	if (!client) {
		return false;
	}*/

	esp_http_client_set_url(own_server_client, url);
	// esp_http_client_set_method(own_server_client, HTTP_METHOD_GET);

	if (esp_http_client_open(own_server_client, 0) != ESP_OK) {
		// esp_http_client_cleanup(own_server_client);
		esp_http_client_close(own_server_client);
		return false;
	}

	int content_length = esp_http_client_fetch_headers(own_server_client);
	int status = esp_http_client_get_status_code(own_server_client);

	if (status != 200 || content_length <= 0 || content_length > 32) {
		ESP_LOGE(TAG, "HTTP status=%d len=%d", status, content_length);
		esp_http_client_close(own_server_client);
		// esp_http_client_cleanup(own_server_client);
		return false;
	}

	// static char response[33]; // запас
	int read = 0;

	while (read < content_length) {
		int r = esp_http_client_read(own_server_client, response + read,
									 content_length - read);
		if (r <= 0)
			break;
		read += r;
	}

	response[read] = '\0';

	ESP_LOGI(TAG, "Response: %s", response);

	cJSON *root = cJSON_Parse(response);
	if (!root) {
		esp_http_client_close(own_server_client);
		// esp_http_client_close(client);
		// esp_http_client_cleanup(client);
		return false;
	}

	cJSON *upd = cJSON_GetObjectItem(root, "updates");
	if (!upd || !cJSON_IsBool(upd)) {
		cJSON_Delete(root);
		esp_http_client_close(own_server_client);
		// esp_http_client_close(client);
		// esp_http_client_cleanup(client);
		return false;
	}

	*ota_state = cJSON_IsTrue(upd);

	cJSON_Delete(root);
	esp_http_client_close(own_server_client);
	// esp_http_client_close(client);
	// esp_http_client_cleanup(client);
	return true;
}

#include "esp_https_ota.h"

bool download_firmware_to_spiffs(void) {

	snprintf(url, URL_BUF_LEN, DOWNLOAD_FIRMWARE_ORBIC, mac_value);

	esp_http_client_config_t http_cfg = {
		.url = url, // BASE_URL_NOT_HTTPS DOWNLOAD_FIRMWARE,
		//.timeout_ms = 8000,
		// .method = HTTP_METHOD_GET,
		.cert_pem = ca_pem_start};

	esp_https_ota_config_t ota_cfg = {
		.http_config = &http_cfg
		// ota_cfg.partial_http_download = true;
	};

	esp_err_t ret = esp_https_ota(&ota_cfg);

	if (ret == ESP_OK) {
		ESP_LOGI("OTA", "OTA update successful, restarting...");
		esp_restart();
	} else {
		ESP_LOGE("OTA", "OTA update failed: %s", esp_err_to_name(ret));
	}

	ESP_LOGI(TAG, "Firmware downloaded OK");

	return false;
}

void wifi_disconnect(void) { ESP_ERROR_CHECK(esp_wifi_stop()); }
