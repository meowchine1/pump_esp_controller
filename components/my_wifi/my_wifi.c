

#include <inttypes.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_wifi.h"
#include "esp_wifi_types_generic.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"

#include "my_ota.h"
#include "my_wifi.h"
#include "pump_data.h"
#include "wifi_types.h"

#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAIL_BIT BIT1
#define MAX_HTTP_OUTPUT_BUFFER 2048
#define MAX_WIFI_APs 20

// ~ ~ ~ READ RULES FIRST ~ ~ ~
//
// - YOU MUST SET THE BASE CREDENTIALS TO CONNECT WITH REMOTE SERVER
// -
// -
// etc

char base_ssid[32] = "GTI - Guest"; //"WiFi-DOM.ru-8698";// "Verizon-RC400L-EA"; //"GTI - Guest";
char base_pswd[64] = "Staffordguest"; //"cjbavXX72K";//"44424f4f";		  //"Staffordguest";

static const char *TAG = "ESP WIFI";

bool wifi_connected = false;

EventGroupHandle_t s_wifi_event_group;

// ******** TASKS *********
TaskHandle_t wifi_listener_task_handle = NULL;
TaskHandle_t wifi_sender_task_handle = NULL;
TaskHandle_t ota_check_task_handle = NULL;

extern void utc_update(uint32_t unix_time);

void wifi_sender_task(void *arg);
void wifi_listener_task(void *arg);

bool start_wifi_sender_task(void);
bool start_wifi_listener_task(void);

// *********      *********

// bool http_get_all_server_data(void);
void esp_wifi_send_pump_telemetry(void);

enum OTA_Server_return_t esp_wifi_check_ota_updates(void){
	
	return NO_UPDATES;
}

void wifi_scan(wifi_ap_record_t *wifi_list, uint16_t *ap_count);
wifi_cred_t *find_matching_wifi(wifi_ap_record_t *wifi_list, uint16_t ap_count);

static void event_handler(void *arg, esp_event_base_t event_base,
						  int32_t event_id, void *event_data) {
	ESP_LOGD(TAG, "event_handler called");
	ESP_LOGD(TAG, "event_base: %s, event_id: %ld", event_base, event_id);

	if (event_base == WIFI_EVENT) {
		switch (event_id) {

		case WIFI_EVENT_STA_START:
			ESP_LOGI(TAG, "Wi-Fi started, connecting to AP...");
			esp_wifi_connect();
			break;

		case WIFI_EVENT_STA_CONNECTED:
			ESP_LOGI(TAG, "Wi-Fi connected to AP");
			break;

		case WIFI_EVENT_STA_DISCONNECTED:
			ESP_LOGI(TAG, "Wi-Fi disconnected");
			wifi_connected = false;

			xEventGroupClearBits(s_wifi_event_group, WIFI_CONNECTED_BIT);

			if (wifi_listener_task_handle != NULL) {
				vTaskDelete(wifi_listener_task_handle);
				wifi_listener_task_handle = NULL;
			}

			if (wifi_sender_task_handle != NULL) {
				vTaskDelete(wifi_sender_task_handle);
				wifi_sender_task_handle = NULL;
			}

			if (ota_check_task_handle != NULL) {
				vTaskDelete(ota_check_task_handle);
				ota_check_task_handle = NULL;
			}

			break;

		case WIFI_EVENT_HOME_CHANNEL_CHANGE:
			ESP_LOGW(TAG, "Wi-Fi home channel changed");
			break;

		default:
			ESP_LOGE(TAG, "Unhandled WIFI_EVENT id: %d", (int)event_id);
			break;
		}

	} else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {

		ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
		ESP_LOGI(TAG, "Got IP Address: " IPSTR, IP2STR(&event->ip_info.ip));

		xEventGroupClearBits(s_wifi_event_group, WIFI_FAIL_BIT);
		xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);

		wifi_connected = true;

	/*	if (wifi_listener_task_handle == NULL) {
			start_wifi_listener_task();
		}*/

		/*if (wifi_sender_task_handle == NULL) {
			start_wifi_sender_task();
		}*/ // We should send telemetry without task

		 
	}
}

void wifi_sender_task(void *arg) {

	while (1) {

		esp_wifi_send_pump_telemetry();
		vTaskDelay(1000); // ЧАСТОТА ДИСКРЕТИЗАЦИИ
	}

	vTaskDelete(NULL);
}

void wifi_listener_task(void *arg) {

	while (1) {
		// TODO get data from the server
		// TODO switch case logic

		/*
		bool update_wifi_credentials(char *ssid, char *pswd);
		bool update_wifi_credentials(char *ssid, char *pswd) { // TODO
	return true;
}
		*/
		vTaskDelay(1000);
	}

	vTaskDelete(NULL);
}

// TASKS END

bool start_wifi_sender_task(void) {
	BaseType_t xReturned = xTaskCreate(wifi_sender_task, "wifi_sender_task",
									   4192, NULL, 5, &wifi_sender_task_handle);
	if (xReturned != pdPASS) {
		ESP_LOGE(TAG, "Failed to create HTTP http_sender_task %d", xReturned);
		return false;
	}

	return true;
}

bool start_wifi_listener_task(void) {

	BaseType_t xReturned =
		xTaskCreate(wifi_listener_task, "wifi_listener_task", 4192, NULL, 5,
					&wifi_listener_task_handle);
	if (xReturned != pdPASS) {
		ESP_LOGE(TAG, "Failed to create HTTP http_sender_task %d", xReturned);
		return false;
	}

	return true;
}

bool esp_wifi_get_wifi_state(void) { return wifi_connected; }

void wifi_scan(wifi_ap_record_t *wifi_list, uint16_t *ap_count) {
	wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
	ESP_ERROR_CHECK(esp_wifi_init(&cfg));
	ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
	ESP_ERROR_CHECK(esp_wifi_start());

	ESP_LOGI("wifi_scan", "Сканирование Wi-Fi сетей...");
	ESP_ERROR_CHECK(esp_wifi_scan_start(NULL, true));

	uint16_t found = 0;
	ESP_ERROR_CHECK(esp_wifi_scan_get_ap_num(&found));
	if (found > MAX_WIFI_APs)
		found = MAX_WIFI_APs;

	ESP_ERROR_CHECK(esp_wifi_scan_get_ap_records(&found, wifi_list));
	*ap_count = found;

	ESP_ERROR_CHECK(esp_wifi_stop());
}

esp_err_t connect_to_wifi(const char *ssid, const char *password) {
	wifi_config_t wifi_config = {0};

	strncpy((char *)wifi_config.sta.ssid, ssid,
			sizeof(wifi_config.sta.ssid) - 1);
	strncpy((char *)wifi_config.sta.password, password,
			sizeof(wifi_config.sta.password) - 1);
	wifi_config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;

	ESP_LOGI(TAG, "Установка конфигурации Wi-Fi: SSID='%s'", ssid);
	esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &wifi_config);
	if (err != ESP_OK) {
		ESP_LOGE(TAG, "esp_wifi_set_config failed: %s", esp_err_to_name(err));
		return err;
	}

	ESP_LOGI(TAG, "Запуск подключения к Wi-Fi...");
	err = esp_wifi_connect();
	if (err != ESP_OK) {
		ESP_LOGE(TAG, "esp_wifi_connect failed: %s", esp_err_to_name(err));
		return err;
	}

	// Ждём подключения (максимум 10 сек)
	EventBits_t bits =
		xEventGroupWaitBits(s_wifi_event_group, WIFI_CONNECTED_BIT, pdFALSE,
							pdTRUE, pdMS_TO_TICKS(10000));
	if (!(bits & WIFI_CONNECTED_BIT)) {
		ESP_LOGE(TAG, "Таймаут подключения к Wi-Fi %s", ssid);
		return ESP_FAIL;
	}

	ESP_LOGI(TAG, "Успешно подключено к Wi-Fi %s", ssid);

	return ESP_OK;
}

/*wifi_cred_t *find_matching_wifi(wifi_ap_record_t *wifi_list,
								uint16_t ap_count) {
	for (int i = 0; i < ap_count; i++) {
		for (int j = 0; j < cred_count; j++) {
			if (strcmp((char *)wifi_list[i].ssid, wifi_credentials[j].ssid)
== 0) { ESP_LOGI("wifi_match", "Найдена совпадающая сеть: %s",
						 wifi_credentials[j].ssid);
				return &wifi_credentials[j]; // возвращаем первую подходящую
			}
		}
	}
	return NULL; // совпадений нет
}*/

// отдельная функция для повторного подключения
void my_esp_wifi_connect(void) {
	wifi_config_t wifi_config = {0};

	// безопасное копирование строк в фиксированные массивы
	strncpy((char *)wifi_config.sta.ssid, base_ssid,
			sizeof(wifi_config.sta.ssid) - 1);
	wifi_config.sta.ssid[sizeof(wifi_config.sta.ssid) - 1] = '\0';

	strncpy((char *)wifi_config.sta.password, base_pswd,
			sizeof(wifi_config.sta.password) - 1);
	wifi_config.sta.password[sizeof(wifi_config.sta.password) - 1] = '\0';

	wifi_config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;

	// не пересоздаём event_group и обработчики
	ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
	ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));

	// подключаемся без полной остановки Wi-Fi
	ESP_ERROR_CHECK(esp_wifi_connect());

	ESP_LOGI(TAG, "wifi_connect finished. SSID: %s", base_ssid);
}

bool wifi_get_all_server_data() {
	server_data_t server_data = {0}; // на стеке, нули автоматически
	uint8_t mac[6];
	char mac_value[18];

	if (esp_read_mac(mac, ESP_MAC_WIFI_STA) != ESP_OK) {
		ESP_LOGE(TAG, "Failed to get MAC");
		return false;
	}

	snprintf(mac_value, sizeof(mac_value), "%02X:%02X:%02X:%02X:%02X:%02X",
			 mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
	char url[256];
	snprintf(url, sizeof(url), "%s%s", GET_STR_ORBIC, mac_value);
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

	char response[content_length + 1]; // на стеке
	int read_len =
		esp_http_client_read_response(client, response, content_length);
	if (read_len <= 0) {
		ESP_LOGE(TAG, "Failed to read response");
		esp_http_client_cleanup(client);
		return false;
	}
	response[read_len] = '\0';

	cJSON *root = cJSON_Parse(response);
	if (!root) {
		ESP_LOGE(TAG, "JSON parse failed 3");
		esp_http_client_cleanup(client);
		return false;
	}

#define COPY_STR_FIELD(json_name, field)                                       \
	do {                                                                       \
		cJSON *item = cJSON_GetObjectItem(root, json_name);                    \
		if (item && cJSON_IsString(item)) {                                    \
			size_t maxlen = sizeof(server_data.field);                         \
			strncpy(server_data.field, item->valuestring, maxlen - 1);         \
			server_data.field[maxlen - 1] = '\0';                              \
		} else {                                                               \
			server_data.field[0] = '\0';                                       \
		}                                                                      \
	} while (0)

	COPY_STR_FIELD("mac", mac_val);
	COPY_STR_FIELD("location", location);
	COPY_STR_FIELD("pumpname", pumpname);
	COPY_STR_FIELD("sernum", sernum);
	COPY_STR_FIELD("token", token);

	strncpy(token, server_data.token, sizeof(token) - 1);
	token[sizeof(token) - 1] = '\0';

	cJSON *utc_item = cJSON_GetObjectItem(root, "utc");
	if (utc_item && cJSON_IsNumber(utc_item)) {
		server_data.utc = (uint32_t)utc_item->valuedouble;
		utc_update(server_data.utc);
	}

	// массив WiFi
	server_data.cred_count = 0;
	cJSON *wifi_array = cJSON_GetObjectItem(root, "wifi_credentials");
	if (wifi_array && cJSON_IsArray(wifi_array)) {
		int count = cJSON_GetArraySize(wifi_array);
		if (count > MAX_WIFI)
			count = MAX_WIFI;

		for (int i = 0; i < count; i++) {
			cJSON *wifi_item = cJSON_GetArrayItem(wifi_array, i);
			wifi_cred_t *cred = &server_data.wifi_credentials[i];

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

			server_data.cred_count++;
		}
	}

	cJSON_Delete(root);
	esp_http_client_cleanup(client);
	return true;
}

esp_err_t esp_wifi_send_pump_telemetry_handler(esp_http_client_event_t *evt) {
	switch (evt->event_id) {
	case HTTP_EVENT_ON_DATA:
		if (!esp_http_client_is_chunked_response(evt->client)) {
			// evt->user_data должен быть заранее выделен (что ты уже
			// сделал)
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

void esp_wifi_send_pump_telemetry(void) {
	char response[MAX_HTTP_OUTPUT_BUFFER + 1] = {0};

	esp_http_client_config_t config = {
		.host = THINGSBOARD_HOST,
		.port = THINGSBOARD_PORT,
		.path = token,
		.method = HTTP_METHOD_POST,
		.event_handler = esp_wifi_send_pump_telemetry_handler,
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

void esp_wifi_init_sta(void) {
	s_wifi_event_group = xEventGroupCreate();

	ESP_ERROR_CHECK(esp_netif_init());
	ESP_ERROR_CHECK(esp_event_loop_create_default());
	esp_netif_create_default_wifi_sta(); 
 

	wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
	
	esp_err_t err = esp_wifi_init(&cfg);
if (err != ESP_OK) {
    ESP_LOGE(TAG, "esp_wifi_init failed: %s", esp_err_to_name(err));
    
}
	
	//ESP_ERROR_CHECK(esp_wifi_init(&cfg));

	esp_event_handler_instance_t instance_any_id;
	esp_event_handler_instance_t instance_got_ip;
	ESP_ERROR_CHECK(esp_event_handler_instance_register(
		WIFI_EVENT, ESP_EVENT_ANY_ID, &event_handler, NULL, &instance_any_id));
	ESP_ERROR_CHECK(esp_event_handler_instance_register(
		IP_EVENT, IP_EVENT_STA_GOT_IP, &event_handler, NULL, &instance_got_ip));

	wifi_config_t wifi_config = {0};
	memcpy(wifi_config.sta.ssid, base_ssid, strlen(base_ssid) + 1);
	memcpy(wifi_config.sta.password, base_pswd, strlen(base_pswd) + 1);
	wifi_config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;

	ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
	ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
	ESP_ERROR_CHECK(esp_wifi_start());
	// Оптимизация параметров радио для устойчивой работы с BLE
	esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
	esp_wifi_set_max_tx_power(40);
	esp_wifi_set_bandwidth(WIFI_IF_STA, WIFI_BW_HT20);


	ESP_LOGI(TAG, "wifi_init_sta finished.");
}
