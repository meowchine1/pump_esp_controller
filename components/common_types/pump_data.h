/*
 * pump_data.h
 *
 *  Created on: 17 сент. 2025 г.
 *      Author: katev
 */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef COMPONENTS_COMMON_TYPES_PUMP_DATA_H_
#define COMPONENTS_COMMON_TYPES_PUMP_DATA_H_

#pragma once
#include <stddef.h>
#include <stdint.h>

typedef struct {
    float torque;
    int speed_rpm;
    int pressure_psi;
    int pressure_threshold;
    int oil_temp_c;
    int oil_temp_f;
    int motor_temp_c;
    int motor_temp_f;
    int board_temp;
    float power;
    //float linear_cm;
    //float linear_in;
    float flow_cm;
    float flow_in;
    uint32_t unix_time;
    uint32_t fault_flags;
    uint16_t elong_time_millis;
    uint16_t battery_mv;
    uint16_t max_pressure; // reading from PARAM1
    uint16_t button_state;
} UiData_t;

extern int16_t MaxPressure, MaxSpeed, MaxV, To, Tm, Tb;
extern uint32_t TimeStamp, TorqueNm;
extern uint32_t ElongTime;
extern float MaxLflow;
extern uint8_t mac[6];
extern char mac_value[18];
extern char token[64];

void get_http_pump_data(char *payload, size_t payload_size);

int decrypt_aes_ctr_base64(const char *b64_input, uint8_t *output,
						   size_t *olen);

#define AES_KEY_LEN 16
extern const uint8_t AES_KEY[AES_KEY_LEN]; // только объявление

#ifdef __cplusplus
}
#endif

#endif /* COMPONENTS_COMMON_TYPES_PUMP_DATA_H_ */
