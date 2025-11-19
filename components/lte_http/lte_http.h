#ifndef COMPONENTS_LTE_HTTP_LTE_HTTP_H_
#define COMPONENTS_LTE_HTTP_LTE_HTTP_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <stdio.h>
#include "wifi_types.h"

/* Функции, доступные из С */
void utc_update(uint32_t unix_time);

bool lte_main(void);
bool lte_http_rest_with_url(void);
bool lte_http_get_all_server_data(server_data_t *server_data);
int  run_lte_http_task(void);
bool download_firmware_to_spiffs( size_t *firmware_size);
bool install_firmware(uint8_t *zip_buf, size_t zip_size);
bool check_server_for_update( );
bool download_firmware_ota(size_t *firmware_size);

#ifdef __cplusplus
}
#endif

#endif /* COMPONENTS_LTE_HTTP_LTE_HTTP_H_ */
