/*
 * networkInterface.h
 *
 *  Created on: 25 июн. 2025 г.
 *      Author: katev
 */

#pragma once
#ifndef COMPONENTS_MY_BLE_NETWORKINTERFACE_H_
#define COMPONENTS_MY_BLE_NETWORKINTERFACE_H_
 
#ifdef __cplusplus
extern "C" {
#endif


#include "stdint.h" 
#include "wifi_types.h"
#include <stdbool.h>

#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAIL_BIT      BIT1

 
extern wifi_cred_t wifi_credentials[MAX_WIFI];
extern int cred_count;
 
/*extern char token[64];*/
  
//int run_internet_task(void);

bool update_wifi_credentials(server_data_t *server_data);
 
#ifdef __cplusplus
}
#endif


#endif /* COMPONENTS_MY_BLE_NETWORKINTERFACE_H_ */
