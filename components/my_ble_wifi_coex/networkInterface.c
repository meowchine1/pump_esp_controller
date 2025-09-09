// networkInterface.c

#include "networkInterface.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "my_http.h" 

/*define the only one internet protocol here*/
#define HTTP
// #define MQTT

extern void utc_update(uint32_t unix_time);

wifi_cred_t wifi_credentials[MAX_WIFI];
int cred_count = 0;
char location[64];
char mac_val[32];
char pumpname[64];
char sernum[64];
char token[64];
uint32_t utc;


TaskHandle_t internet_task_handle;

int run_http_task(void) { return http_create_task(); }

int run_internet_task(void) { return run_http_task(); }

void update_wifi_credentials(){
	 
	http_get_all_api_data(mac_val, location,
                          pumpname, sernum, token, &utc,
                          wifi_credentials, &cred_count);   
                          
    utc_update(utc);
}

void delTask() {
	if (internet_task_handle != NULL) {
		vTaskDelete(internet_task_handle);
		internet_task_handle = NULL;
	}
}
