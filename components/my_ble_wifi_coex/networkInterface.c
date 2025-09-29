// networkInterface.c

#include "networkInterface.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "my_http.h" 
#include "lte_http.h"
#include <esp_log.h>

/*define the only one internet protocol here*/
#define HTTP
// #define MQTT
 
/*wifi_cred_t wifi_credentials[MAX_WIFI];
int cred_count = 0;
char location[64];
char mac_val[32];
char pumpname[64];
char sernum[64];
char token[64];
uint32_t utc;*/

/*char token[64];*/

// There is lte used now. It is possible use same methods without lte_
static const char *TAG = "NETWORK";

bool update_wifi_credentials(server_data_t *server_data) {
	if (xPortInIsrContext()) {
    	ESP_LOGE(TAG, "Called from ISR!");
	}
	return 1;// lte_http_get_all_server_data(server_data);
}

int run_http_task(void) {
	
	return run_lte_http_task();
}

int run_mqtt_task(void) { return 0; }

int run_internet_task(void) {
	return run_http_task(); // or run_mqtt_task
}
