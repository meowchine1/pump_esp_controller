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
