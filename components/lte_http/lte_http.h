#ifndef COMPONENTS_LTE_HTTP_LTE_HTTP_H_
#define COMPONENTS_LTE_HTTP_LTE_HTTP_H_

#include "pump_data.h"
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#include "wifi_types.h"
#include <stdio.h>

enum Check_server_status_t { UPDATES, NO_UPDATES, QUERY_ERROR, RING_ERROR, UNDEFINED, JSON_ERROR };
/* Функции, доступные из С */
enum Check_server_status_t check_server_for_update();

void utc_update(uint32_t unix_time);

bool lte_main(void);
bool lte_http_rest_with_url(void);
bool lte_http_get_all_server_data(server_data_t *server_data);
int run_lte_http_task(void);
bool download_firmware_to_spiffs(size_t *firmware_size);
bool install_firmware(uint8_t *zip_buf, size_t zip_size);
//bool verify_updates(void);
bool download_firmware_ota(size_t *firmware_size);

#ifdef __cplusplus
}
#endif

#endif /* COMPONENTS_LTE_HTTP_LTE_HTTP_H_ */
