#include "my_http.h"
#include "my_ota.h"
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
#include "esp_https_ota.h"
#include "esp_mac.h"
#include "esp_spiffs.h"
#include "logger.h"
#include "mbedtls/sha256.h"

#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAIL_BIT BIT1
// #define PATH_POST "/api/v1/vyHliCXI34N7OzhWaDl7/telemetry"
// #define HOST_POST "thingsboard.cloud"

/*#define PORT_POST 80*/
//#define HOST_POST_URL "http://thingsboard.cloud"
static const char *TAG = "HTTP";
extern void utc_update(uint32_t unix_time);

extern const char ca_pem_start[] asm("_binary_ca_pem_start");
extern const char ca_pem_end[] asm("_binary_ca_pem_end");
EXT_RAM_BSS_ATTR static char response[RESP_BUF_LEN];
 
EXT_RAM_BSS_ATTR static char url[URL_BUF_LEN];
// EXT_RAM_BSS_ATTR static char path[PATH_BUF_LEN];

// EXT_RAM_BSS_ATTR static esp_http_client_handle_t own_server_client = NULL;
// EXT_RAM_BSS_ATTR static esp_http_client_handle_t thingsboard_client = NULL;
static esp_err_t _http_event_handler(esp_http_client_event_t *evt) {
	static int offset = 0;

	switch (evt->event_id) {

	case HTTP_EVENT_ON_CONNECTED:
		offset = 0;
		break;

	case HTTP_EVENT_ON_DATA:
		if (!esp_http_client_is_chunked_response(evt->client)) {
			int copy_len = evt->data_len;

			if (offset + copy_len >= RESP_BUF_LEN)
				copy_len = RESP_BUF_LEN - offset - 1;

			memcpy(response + offset, evt->data, copy_len);
			offset += copy_len;
		}
		break;

	case HTTP_EVENT_ON_FINISH:
		response[offset] = '\0';
		break;

	default:
		break;
	}

	return ESP_OK;
}

#include "lwip/netdb.h" // ------- test

bool http_get_all_server_data(server_data_t *server_data) {

	/*struct addrinfo hints = {.ai_family = AF_INET, .ai_socktype =
	SOCK_STREAM}; struct addrinfo *res; // ------- test int er =
	getaddrinfo("pump.iotex.biz", "443", &hints, &res); if (er != 0) {
		ESP_LOGE("DNS_TEST", "DNS lookup failed err=%d", er);

		esp_netif_dns_info_t dns;
		dns.ip.u_addr.ip4.addr = ipaddr_addr("8.8.8.8");
		dns.ip.type = IPADDR_TYPE_V4;

		esp_netif_set_dns_info(netif, ESP_NETIF_DNS_MAIN, &dns);

	} else {
		ESP_LOGI("DNS_TEST", "DNS lookup success!");
		freeaddrinfo(res);
	} // END ------- test
*/

	// Получаем Wi-Fi STA netif
	esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
	if (!netif) {
		ESP_LOGE("DNS_TEST", "Failed to get Wi-Fi STA netif");
		return false;
	}

	// Жёстко задаём DNS 8.8.8.8
	esp_netif_dns_info_t dns;
	dns.ip.u_addr.ip4.addr = ipaddr_addr("8.8.8.8");
	dns.ip.type = IPADDR_TYPE_V4;
	esp_err_t ret = esp_netif_set_dns_info(netif, ESP_NETIF_DNS_MAIN, &dns);
	if (ret != ESP_OK) {
		ESP_LOGE("DNS_TEST", "Failed to set DNS: %d", ret);
		return false;
	}
	ESP_LOGI("DNS_TEST", "DNS set to 8.8.8.8");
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
	// char url[URL_BUF_LEN] = {0};
	//  Преобразуем MAC в строку "XX:XX:XX:XX:XX:XX" + \0
	snprintf(mac_value, sizeof(mac_value), "%02X:%02X:%02X:%02X:%02X:%02X",
			 mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

	snprintf(url, sizeof(url), GET_COMMON_INFO_ORBIC, mac_value, memory_type, (unsigned long)dallas_key);
	// snprintf(path, 128, GET_COMMON_INFO_ORBIC, mac_value, memory_type);
	ESP_LOGI(TAG, "Request URL: %s", url);

	esp_http_client_config_t own_server_config = {
		.url = url,
		//.host = "pump.iotex.biz",
		//.path = "/api?mac=30:ED:A0:31:25:64&type=INIT&memory_type=1",
		//.host = PYTHON_HOST,
		//.port = PYTHON_PORT,
		//.path = path,
		.buffer_size = 1024,
		.buffer_size_tx = 1024,
		.method = HTTP_METHOD_GET,
		.cert_pem = ca_pem_start,
		.cert_len = ca_pem_end - ca_pem_start,
		.event_handler = _http_event_handler,
	};

	esp_http_client_handle_t own_server_client =
		esp_http_client_init(&own_server_config);

	if (!own_server_client) {
		ESP_LOGE(TAG, "Failed to init own_server_client");
		return false;
	}

	esp_err_t err = esp_http_client_perform(own_server_client);

	if (err == ESP_OK) {
		ESP_LOGI(TAG, "Response: %s", response);
	} else {
		ESP_LOGE(TAG, "HTTP request failed: %s", esp_err_to_name(err));
	}

	esp_http_client_cleanup(own_server_client);

	cJSON *root = cJSON_Parse(response);
	if (!root) {
		ESP_LOGE(TAG, "JSON parse failed");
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

	strncpy(token, server_data->token,
			sizeof(token) - 1); // нужно ли, где используется?
			
	/*  valid_battery field rules
		valid battery      approved battery
		0                             1         =  запрещена работа без далласа и даллас лицензирован
		1                             0         =  разешена работа без далласа и даллас не лицензирован
		1                             1         =  разрешена работа без далласа и даллас лицензирован
		0                             0         =  запрещена работа без далласа и даллас не лицензирован
		-1 broken value, string when parse
	*/
	cJSON *item = cJSON_GetObjectItem(root, "valid_battery");
	if (item && cJSON_IsNumber(item)) {
		server_data->valid_battery = (item->valueint != 0);
	} else {
		server_data->valid_battery = -1;
	}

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
	return true;
}

extern EXT_RAM_BSS_ATTR char pump_data[256];
bool http_send_pump_telemetry(void) {

	if (token[0] == '\0') {
		ESP_LOGI(TAG, "Empty token");
		return false;
	}

	esp_err_t err = logger_get_record(pump_data, PUMP_DATA_LEN);
	if (err != ESP_OK) {
		ESP_LOGI(TAG, "no records");
		return false;
	}
	ESP_LOGI(TAG, "get record %s", pump_data);

	bool ret = false;
	// char url[URL_BUF_LEN] = {0};
	snprintf(url, sizeof(url), POST_PUMP_THINGSBOARD, token);
	ESP_LOGI(TAG, "%s", url);
	// snprintf(path, sizeof(path), "/api/v1/%s", token);
	esp_http_client_config_t config = {
		.url = url,
		//.host = THINGSBOARD_HOST,
		//.port = THINGSBOARD_PORT,
		.buffer_size = 1024,
		.buffer_size_tx = 1024,
		//.path = path, // token,
		.method = HTTP_METHOD_POST,
		//.skip_cert_common_name_check = true,
		.event_handler = _http_event_handler,
		.cert_pem = ca_pem_start,
		.cert_len = ca_pem_end - ca_pem_start,
		.user_data = response,
	};

	esp_http_client_handle_t thingsboard_client = esp_http_client_init(&config);
	if (thingsboard_client == NULL) {
		ESP_LOGE(TAG, "Failed to init http thingsboard_client");
		return false;
	}
	esp_http_client_set_header(thingsboard_client, "Content-Type",
							   "application/json"); // Нужно ли?
	esp_http_client_set_post_field(thingsboard_client, pump_data,
								   strlen(pump_data));

	err = esp_http_client_perform(thingsboard_client);

	int code = esp_http_client_get_status_code(thingsboard_client);
	if ((err == ESP_OK) && (code == 200)) {
		ESP_LOGI(TAG, "HTTP Status = 200");
		ret = true;
	} else {
		ESP_LOGE(TAG, "HTTP POST failed: %s, http status code = %d",
				 esp_err_to_name(err), code);
	}

	esp_http_client_cleanup(thingsboard_client);

	return ret;
}

bool esp_wifi_check_server_updates(bool *ota_state,
                                  firmware_type_t firmware_type,
                                   char *firmwarename_from_server,
                                   size_t firmwarename_size)
{
	const char *ch_firmw_type = firmware_type_to_char(firmware_type);
    snprintf(url, URL_BUF_LEN,
             GET_OTA_STATUS_ORBIC,
             mac_value,
             ch_firmw_type);

    esp_http_client_config_t config = {
        .url = url,
        .method = HTTP_METHOD_GET,
        .cert_pem = ca_pem_start,
        .cert_len = ca_pem_end - ca_pem_start,
        .timeout_ms = 8000,
        .event_handler = _http_event_handler,
    };

    esp_http_client_handle_t own_server_client =
            esp_http_client_init(&config);

    if (!own_server_client) {
        ESP_LOGE(TAG, "Failed to init http own_server_client");
        return false;
    }

    esp_err_t err = esp_http_client_perform(own_server_client);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Response: %s", response);
    } else {
        ESP_LOGE(TAG, "HTTP request failed: %s",
                 esp_err_to_name(err));
        esp_http_client_cleanup(own_server_client);
        return false;
    }

    esp_http_client_cleanup(own_server_client);

    cJSON *root = cJSON_Parse(response);
    if (!root) {
        return false;
    }

    cJSON *updates = cJSON_GetObjectItem(root, "updates");
    if (!updates || !cJSON_IsBool(updates)) {
        cJSON_Delete(root);
        return false;
    }

    *ota_state = cJSON_IsTrue(updates);

    cJSON *firmwarename =
            cJSON_GetObjectItem(root, "firmwarename");

    if (firmwarename &&
        cJSON_IsString(firmwarename) &&
        firmwarename->valuestring)
    {
        strncpy(firmwarename_from_server,
                firmwarename->valuestring,
                firmwarename_size - 1);

        firmwarename_from_server[firmwarename_size - 1] = '\0'; // если строка с сервера длиннее размера буффера
    }
    else
    {
        firmwarename_from_server[0] = '\0';
    }

    cJSON_Delete(root);
    return true;
}
#include "esp_heap_caps.h"
#include "esp_log.h"



bool download_firmware(firmware_type_t firmware_type) {
	
	char ch_firmw_type = firmware_type_to_char(firmware_type);
	snprintf(url, URL_BUF_LEN, DOWNLOAD_FIRMWARE_ORBIC, mac_value, ch_firmw_type); //(char*)"esp");
	ESP_LOGI("OTA", " url = %s", url);
	ESP_LOGI("OTA", "Free heap before OTA: %d bytes",
			 heap_caps_get_free_size(MALLOC_CAP_8BIT));
	ESP_LOGI("OTA", "Minimum free heap ever: %d bytes",
			 heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT));

	 

	//esp_err_t ret = esp_https_ota(&ota_cfg);
	//progress details
	
	if (strcmp(firmware_type, "esp") == 0){
		
		esp_http_client_config_t http_cfg = {
		.url = url,
		// BASE_URL_NOT_HTTPS DOWNLOAD_FIRMWARE,
	
		//.timeout_ms = 8000,
		//.method = HTTP_METHOD_GET,
		.keep_alive_enable = true,
		.cert_pem = ca_pem_start,
		//.cert_len = ca_pem_end - ca_pem_start,
		.timeout_ms = 8000};

		esp_https_ota_config_t ota_cfg = {
			.http_config = &http_cfg, .partial_http_download = true,
			//.max_http_request_size = 4096
	
		};
		
		esp_err_t ret = ota_update_with_progress(&ota_cfg);
	
		if (ret == ESP_OK) {
			ESP_LOGI("OTA", "OTA esp update successful, restarting...");
			esp_restart();
			} else {
			ESP_LOGE("OTA", "OTA esp update failed: %s", esp_err_to_name(ret));
		}
		return true;
			
	} else {
		
		// spiffs or data partition
		esp_http_client_config_t http_cfg = {
		.url = url,
		// BASE_URL_NOT_HTTPS DOWNLOAD_FIRMWARE,
		//.timeout_ms = 8000,
		.method = HTTP_METHOD_GET,
		.keep_alive_enable = true,
		.cert_pem = ca_pem_start,
		//.cert_len = ca_pem_end - ca_pem_start,
		.timeout_ms = 8000
		}; 
		// download to partition
		esp_err_t ret = download_file_to_partition(http_cfg);
		if (ret == ESP_OK) {
			ESP_LOGI("OTA", "%s OTA  update successful downloaded to the partition...", firmware_type);
			return true;
			} else {
			ESP_LOGE("OTA", "%s OTA esp update failed: %s",  firmware_type, esp_err_to_name(ret));
		}
		return false; 
		
	}
	 
	// ESP_LOGI(TAG, "Firmware downloaded OK");

	return false;
}

void wifi_disconnect(void) { ESP_ERROR_CHECK(esp_wifi_stop()); }
