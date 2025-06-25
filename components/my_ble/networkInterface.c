// networkInterface.c

#include "networkInterface.h"
#include "my_mqtt.h"
#include "my_http.h"
#include "freertos/task.h"


/*define the only one internet protocol here*/
#define HTTP
// #define MQTT
 

int run_internet_task()
{
#ifdef HTTP 
    return run_http_task();

#elif defined(MQTT)
    return run_mqtt_task();

#else
    // Ни HTTP, ни MQTT не определены — ошибка конфигурации
    return -1;
#endif  
}

int run_http_task() {
    return http_init();
}

int run_mqtt_task() {
    return mqtt_init();
}

 
void delTask() {
    if (internet_task_handle != NULL) {
        vTaskDelete(internet_task_handle);
        internet_task_handle = NULL;
    }
}
