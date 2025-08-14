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
#include "cJSON.h"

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

extern EventGroupHandle_t s_wifi_event_group;
extern bool http_data_ready;
// External sensor data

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
extern uint32_t ElongTime;
extern float MaxLflow;
extern uint8_t mac[6];
static void http_rest_with_url(void) {
    char get_response[MAX_HTTP_OUTPUT_BUFFER + 1] = {0};
    char post_response[MAX_HTTP_OUTPUT_BUFFER + 1] = {0};

    // 1. GET-запрос для получения JSON с сервером
    esp_http_client_config_t get_config = {
        .url = GET_URL,
        .method = HTTP_METHOD_GET,
        .event_handler = _http_event_handler,
        .user_data = get_response,
        .disable_auto_redirect = true,
    };

    esp_http_client_handle_t get_client = esp_http_client_init(&get_config);
    if (get_client == NULL) {
        ESP_LOGE(TAG, "Failed to init GET client");
        return;
    }

    esp_err_t err = esp_http_client_perform(get_client);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "HTTP GET failed: %s", esp_err_to_name(err));
        esp_http_client_cleanup(get_client);
        return;
    }
    esp_http_client_cleanup(get_client);

    // 2. Парсим ответ GET, выбираем нужные поля
    cJSON *server_json = cJSON_Parse(get_response);
    if (!server_json) {
        ESP_LOGW(TAG, "Failed to parse GET JSON, создаём пустой объект");
        server_json = cJSON_CreateObject();
    }

    cJSON *post_json = cJSON_CreateObject();
    if (!post_json) {
        ESP_LOGE(TAG, "Failed to create POST JSON object");
        cJSON_Delete(server_json);
        return;
    }

    // Добавляем unix_time_utc
    cJSON *unix_time = cJSON_GetObjectItem(server_json, "unix_time_utc");
    if (cJSON_IsNumber(unix_time)) {
        cJSON_AddNumberToObject(post_json, "unix_time_utc", unix_time->valuedouble);
    }

    // Добавляем client_ip
    cJSON *client_ip = cJSON_GetObjectItem(server_json, "client_ip");
    if (cJSON_IsString(client_ip)) {
        cJSON_AddStringToObject(post_json, "client_ip", client_ip->valuestring);
    }

    // Добавляем location как вложенный объект
    cJSON *location = cJSON_GetObjectItem(server_json, "location");
    if (cJSON_IsObject(location)) {
        cJSON *location_copy = cJSON_Duplicate(location, 1);
        if (location_copy) {
            cJSON_AddItemToObject(post_json, "location", location_copy);
        }
    }

    // --- Добавляем локальные данные из переменных ---
    cJSON_AddStringToObject(post_json, "ID", 
        (char[13]){
            sprintf((char[13]){0}, "%02x%02x%02x%02x%02x%02x",
                mac[0], mac[1], mac[2], mac[3], mac[4], mac[5])
        });

    cJSON_AddNumberToObject(post_json, "F", MaxLflow);
    cJSON_AddNumberToObject(post_json, "P", MaxPressure);
    cJSON_AddNumberToObject(post_json, "To", To);
    cJSON_AddNumberToObject(post_json, "Tm", Tm);
    cJSON_AddNumberToObject(post_json, "Tb", Tb);
    cJSON_AddNumberToObject(post_json, "Nm", (float)TorqueNm);
    cJSON_AddNumberToObject(post_json, "U", MaxV);
    cJSON_AddNumberToObject(post_json, "t", (float)ElongTime);

    cJSON_Delete(server_json);

    // Формируем финальную JSON строку для POST
    char *post_body = cJSON_PrintUnformatted(post_json);
    cJSON_Delete(post_json);

    if (!post_body) {
        ESP_LOGE(TAG, "Failed to create JSON string for POST");
        return;
    }

    ESP_LOGI(TAG, "POST body: %s", post_body);

    // 3. POST-запрос с объединёнными данными
    esp_http_client_config_t post_config = {
        .host = HOST_POST,
        .port = PORT_POST,
        .path = PATH_POST,
        .method = HTTP_METHOD_POST,
        .event_handler = _http_event_handler,
        .user_data = post_response,
    };

    esp_http_client_handle_t post_client = esp_http_client_init(&post_config);
    if (post_client == NULL) {
        ESP_LOGE(TAG, "Failed to init POST client");
        free(post_body);
        return;
    }

    esp_http_client_set_header(post_client, "Content-Type", "application/json");
    esp_http_client_set_post_field(post_client, post_body, strlen(post_body));

    err = esp_http_client_perform(post_client);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "HTTP POST Status = %d",
                 esp_http_client_get_status_code(post_client));
    } else {
        ESP_LOGE(TAG, "HTTP POST failed: %s", esp_err_to_name(err));
    }

    esp_http_client_cleanup(post_client);
    free(post_body);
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
