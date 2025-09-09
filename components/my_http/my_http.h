/*
 * my_http.h
 *
 *  Created on: 27 мая 2025 г.
 *      Author: dimer
 */

#ifndef COMPONENTS_MY_HTTP_MY_HTTP_H_
#define COMPONENTS_MY_HTTP_MY_HTTP_H_

// components/my_http/my_http.h
#pragma once

#include "stdint.h"
#include "wifi_types.h"


int http_create_task (void) ;
void http_task(void *pvParameters);

void http_get_all_api_data(char *mac_val, char *location,
                          char *pumpname, char *sernum, char *token, uint32_t *utc,
                          wifi_cred_t *wifi_credentials, int *wifi_count);
 

#endif /* COMPONENTS_MY_HTTP_MY_HTTP_H_ */
