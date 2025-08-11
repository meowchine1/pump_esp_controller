// networkInterface.c

#include "networkInterface.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "my_http.h" 

/*define the only one internet protocol here*/
#define HTTP
// #define MQTT

TaskHandle_t internet_task_handle;

int run_http_task(void) { return http_create_task(); }

int run_internet_task(void) { return run_http_task(); }

void delTask() {
	if (internet_task_handle != NULL) {
		vTaskDelete(internet_task_handle);
		internet_task_handle = NULL;
	}
}
