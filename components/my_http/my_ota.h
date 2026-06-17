

#ifndef COMPONENTS_MY_HTTP_MY_OTA_H_
#define COMPONENTS_MY_HTTP_MY_OTA_H_

#ifdef __cplusplus
extern "C" {
#endif
#include "esp_err.h"
#include "esp_https_ota.h"
#include "esp_timer.h"
#include "wifi_types.h"

esp_err_t ota_update_with_progress(esp_https_ota_config_t *ota_cfg);

esp_err_t  download_file_to_partition( esp_http_client_config_t http_config,firmware_type_t type );
#ifdef __cplusplus
}
#endif
#endif /* COMPONENTS_MY_HTTP_MY_OTA_H_ */
