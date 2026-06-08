#ifndef COMPONENTS_MY_LTE_MY_LTE_H_
#define COMPONENTS_MY_LTE_MY_LTE_H_

// #include "pump_data.h"
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#include "wifi_types.h"
#include <stdbool.h>

/* Функции, доступные из С */
 
bool lte_init(void);
//enum OTA_Server_return_t lte_check_ota_updates(void);
bool lte_send_pump_telemetry(void);
bool lte_get_all_server_data(server_data_t *server_data);
bool lte_check_server_updates(bool *ota_state,
                              firmware_type_t firmware_type,
                              char *firmwarename_from_server,
                              size_t firmwarename_size);
bool lteConnected(void);
bool ensureLteMMode(void);
#ifdef __cplusplus
}
#endif

#endif /* COMPONENTS_MY_LTE_MY_LTE_H_ */
