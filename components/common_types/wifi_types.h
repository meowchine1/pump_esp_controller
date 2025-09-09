/*
 * wifi_types.h
 *
 *  Created on: 9 сент. 2025 г.
 *      Author: katev
 */

 
#pragma once

 #ifndef COMPONENTS_COMMON_TYPES_WIFI_TYPES_H_
#define COMPONENTS_COMMON_TYPES_WIFI_TYPES_H_



#define MAX_SSID_LEN 64
#define MAX_PASSWORD_LEN 256
#define MAX_WIFI 5
typedef struct {
    char ssid[MAX_SSID_LEN];
    char password[MAX_PASSWORD_LEN];
} wifi_cred_t;


#endif /* COMPONENTS_COMMON_TYPES_WIFI_TYPES_H_ */