/*
 * lte_http.h
 *
 *  Created on: 16 сент. 2025 г.
 *      Author: dimer
 */

#ifndef COMPONENTS_LTE_HTTP_LTE_HTTP_H_
#define COMPONENTS_LTE_HTTP_LTE_HTTP_H_


#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include "wifi_types.h"
#ifdef __cplusplus
extern "C" {
#endif
extern void utc_update(uint32_t unix_time);
#ifdef __cplusplus
}
#endif
// сюда можно добавить C-интерфейс, если нужен
bool lte_main();
bool lte_http_rest_with_url(void);
bool lte_http_get_all_server_data(server_data_t *server_data);
int run_lte_http_task(void);

#ifdef __cplusplus
}
#endif



#endif /* COMPONENTS_LTE_HTTP_LTE_HTTP_H_ */
