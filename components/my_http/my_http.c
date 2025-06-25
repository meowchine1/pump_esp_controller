/*
 * my_http.c
 *
 *  Created on: 27 мая 2025 г.
 *      Author: dimer
 */
 
// components/my_http/my_http.c

#include "my_http.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>
#include <stdlib.h>
#include <inttypes.h>

#define MAX_HTTP_OUTPUT_BUFFER 2048
static const char *TAG = "HTTP";

// External sensor data
extern int16_t MaxPressure, MaxSpeed, MaxV, To, Tm;
extern float MaxLflow;
extern uint8_t mac[6];
extern bool http_data_ready;

esp_err_t _http_event_handler(esp_http_client_event_t *evt) {
    return ESP_OK; // Simplified for modularity
}

static void http_rest_with_url(void) {
    char response[MAX_HTTP_OUTPUT_BUFFER + 1] = {0};
//curl -v -X POST http://thingsboard.cloud/api/v1/8s3DTDirP0gGL3JoZhO0/telemetry --header Content-Type:application/json --data "{temperature:25}"
//curl -v -X POST http://thingsboard.cloud/api/v1/uODHZvjR9CaivkcyWcPq/telemetry --header Content-Type:application/json --data "{temperature:25}"
    esp_http_client_config_t config = {
        .host = "thingsboard.cloud",//139.162.181.76
        .port = 80,
        .path = "/api/v1/8s3DTDirP0gGL3JoZhO0/telemetry",
        .method = HTTP_METHOD_POST,
        .event_handler = _http_event_handler,
        .user_data = response,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);
    esp_http_client_set_header(client, "Content-Type", "application/json");

    char body[90];
    snprintf(body, sizeof(body), "{\"ID\":%02x%02x%02x%02x%02x%02x,\"L\":%F,\"P\":%d,\"To\":%d,\"Tm\":%d,\"S\":%d,\"V\":%d}", 
    			mac[0], mac[1], mac[2], mac[3], mac[4], mac[5],
             MaxLflow, MaxPressure, To, Tm, MaxSpeed, MaxV);
	//id = 42 - id;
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
    while (true) {
	//	if (http_data_ready){
		//	http_data_ready = 0;
        	http_rest_with_url();
        //}
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}




