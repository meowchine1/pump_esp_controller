#include "my_http.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <inttypes.h>

//#define PATH "/api/v1/m0G6zzNJzZKh9bSc2jyC/telemetry"
// 241000SBP168H-2507-110
#define PATH "/api/v1/T3u5OdBzdgPNlTjB9iDW/telemetry"  
// 241000SBP268H-2507-111
//#define PATH "/api/v1/g2b4PPQEAtP5P6HwYMFg/telemetry"  
// 241000SBP368A-2507-112
//#define PATH "/api/v1/vyHliCXI34N7OzhWaDl7/telemetry"   

#define HOST "thingsboard.cloud"
#define PORT 80

#define MAX_HTTP_OUTPUT_BUFFER 2048
static const char *TAG = "HTTP";

TaskHandle_t http_task_handle = NULL;
TaskHandle_t monitor_task_handle = NULL;
static bool http_running = false;
static bool send_http = false;

extern EventGroupHandle_t s_wifi_event_group;
extern const int WIFI_CONNECTED_BIT;

// External sensor data
extern int16_t MaxPressure, MaxSpeed, MaxV, To, Tm, Tb, TorqueNm;
extern uint32_t ElongTime;
extern float MaxLflow;
extern uint8_t mac[6];
extern bool http_data_ready;

esp_err_t _http_event_handler(esp_http_client_event_t *evt) {
    return ESP_OK;
}

static void http_rest_with_url(void) {
    char response[MAX_HTTP_OUTPUT_BUFFER + 1] = {0};

    esp_http_client_config_t config = {
        .host = HOST,
        .port = PORT,
        .path = PATH, 
//curl -v -X POST http://thingsboard.cloud/api/v1/8s3DTDirP0gGL3JoZhO0/telemetry --header Content-Type:application/json --data "{temperature:25}"
//curl -v -X POST http://thingsboard.cloud/api/v1/uODHZvjR9CaivkcyWcPq/telemetry --header Content-Type:application/json --data "{temperature:25}"
// 241000SBP-2506-021  token  m0G6zzNJzZKh9bSc2jyC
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
    snprintf(body, sizeof(body), "{\"ID\":%02x%02x%02x%02x%02x%02x,\"F\":%.2f,\"P\":%d,\"To\":%d,\"Tm\":%d,\"Tb\":%d,\"Nm\":%.2f,\"U\":%d,\"t\":%.2f}", //,\"Torq\":%d
    			mac[0], mac[1], mac[2], mac[3], mac[4], mac[5],
             MaxLflow, MaxPressure, To, Tm, ((Tb * 9 / 5) + 32), ((float)TorqueNm / 1000), MaxV, ((float)ElongTime / 1000)); //,TorqueNm);
        ESP_LOGI(TAG, "HTTP body: %s", body);
    esp_http_client_set_post_field(client, body, strlen(body));

    esp_err_t err = esp_http_client_perform(client);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "HTTP Status = %d", esp_http_client_get_status_code(client));
    } else {
        ESP_LOGE(TAG, "HTTP POST failed: %s", esp_err_to_name(err));
    }

    esp_http_client_cleanup(client);
}

void http_task(void *pvParameters) {
	/*    send_http = true;
		while (send_http) {
				http_rest_with_url();
			vTaskDelay(pdMS_TO_TICKS(5000));
		}
	*/
	while (1) {
		if (http_data_ready == 1) {
			http_rest_with_url();
			http_data_ready = 0;
		ESP_LOGI(TAG, "HTTP data was sent");
		}
		ESP_LOGI(TAG, "HTTP data CHECK");
		vTaskDelay(pdMS_TO_TICKS(2000));
	}
	ESP_LOGI(TAG, "HTTP task exiting");
	http_task_handle = NULL;
	vTaskDelete(NULL);
}

void connection_monitor_task(void *arg) {
	while (1) {
		EventBits_t bits = xEventGroupGetBits(s_wifi_event_group);
		if ((bits & WIFI_CONNECTED_BIT) && !http_running &&
			http_task_handle == NULL) {
			ESP_LOGI("MONITOR", "Wi-Fi OK → старт HTTP задачи");
				xTaskCreate(&http_task, "http_task", 8192, NULL, 5,
						&http_task_handle);
				http_running = true;
		} else if (!(bits & WIFI_CONNECTED_BIT) && http_running) {
			ESP_LOGW("MONITOR", "Wi-Fi потерян → остановка HTTP задачи");
			send_http = false;
			http_running = false;
		}
		vTaskDelay(pdMS_TO_TICKS(2000));
	}
}
 
int http_init() {
/*     EventBits_t bits = xEventGroupGetBits(s_wifi_event_group);
		while (!(bits & WIFI_CONNECTED_BIT)){
			bits = xEventGroupGetBits(s_wifi_event_group);
			vTaskDelay(pdMS_TO_TICKS(2000));
		}
		http_rest_with_url();
*/
	
   if (monitor_task_handle == NULL) {
        BaseType_t xReturned = xTaskCreate(&http_task, "http_monitor", 4096, NULL, 5, &monitor_task_handle);
        if (xReturned != pdPASS) {
            ESP_LOGE(TAG, "Failed to create HTTP monitor task");
            return 1;
        }
    }
    return 0;
}
