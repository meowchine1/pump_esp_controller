/*
 * pump_data.h
 *
 *  Created on: 17 сент. 2025 г.
 *      Author: katev
 */

#ifndef COMPONENTS_COMMON_TYPES_PUMP_DATA_H_
#define COMPONENTS_COMMON_TYPES_PUMP_DATA_H_

#pragma once

#include <stdint.h>
#include <stdio.h>

#define MAX_HTTP_OUTPUT_BUFFER 2048

#define GET_URL "http://162.214.96.65:8000"
#define PATH_POST "/api/v1/vyHliCXI34N7OzhWaDl7/telemetry"
#define HOST_POST "thingsboard.cloud"
#define PORT_POST 80
extern int16_t MaxPressure, MaxSpeed, MaxV, To, Tm, Tb, TorqueNm;
extern uint32_t TimeStamp;
extern uint32_t ElongTime;
extern float MaxLflow;
extern uint8_t mac[6];

extern char token[64];

void get_http_pump_data(char *payload, size_t payload_size);

int decrypt_aes_ctr_base64(const char *b64_input, uint8_t *output, size_t *olen);


#define AES_KEY_LEN 16
const uint8_t AES_KEY[AES_KEY_LEN] = {'h', 'Z', '4', 'i', 't', '2',
									  '0', 'a', 'b', 'c', '4', '8',
									  '9', 'd', '1', 'e'}; // 16 байт



#endif /* COMPONENTS_COMMON_TYPES_PUMP_DATA_H_ */
