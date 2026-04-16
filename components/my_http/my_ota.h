

#ifndef COMPONENTS_MY_HTTP_MY_OTA_H_
#define COMPONENTS_MY_HTTP_MY_OTA_H_

#ifdef __cplusplus
extern "C" {
#endif
#include "esp_err.h"
#include "esp_https_ota.h"
#include "esp_timer.h"

esp_err_t ota_update_with_progress(esp_https_ota_config_t *ota_cfg);


#ifdef __cplusplus
}
#endif
#endif /* COMPONENTS_MY_HTTP_MY_OTA_H_ */
