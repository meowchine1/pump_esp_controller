/*
 * wifi_types.h
 *
 *  Created on: 9 сент. 2025 г.
 *      Author: katev
 */

 
#pragma once
 #ifndef COMPONENTS_COMMON_TYPES_WIFI_TYPES_H_
#define COMPONENTS_COMMON_TYPES_WIFI_TYPES_H_

#include <stdint.h>

#define MAX_SSID_LEN 64
#define MAX_PASSWORD_LEN 256
#define MAX_WIFI 5
typedef struct {
    char ssid[MAX_SSID_LEN];
    char password[MAX_PASSWORD_LEN];
} wifi_cred_t;


typedef struct {
    wifi_cred_t wifi_credentials[MAX_WIFI];  
    int cred_count;  
    char location[64];  
    char mac_val[32];  
    char pumpname[64];  
    char sernum[64];  
    char token[64];  
    uint32_t utc;  
} server_data_t;

#endif /* COMPONENTS_COMMON_TYPES_WIFI_TYPES_H_ */