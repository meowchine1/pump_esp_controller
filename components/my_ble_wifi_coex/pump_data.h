/*
 * pump_data.h
 *
 *  Created on: 11 авг. 2025 г.
 *      Author: katev
 */

#ifndef COMPONENTS_MY_BLE_WIFI_COEX_PUMP_DATA_H_
#define COMPONENTS_MY_BLE_WIFI_COEX_PUMP_DATA_H_

#ifdef __cplusplus
extern "C" {
#endif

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

extern volatile UiData_t ui_data;

extern char fw_name[64];
extern uint32_t dallas_key;

#ifdef __cplusplus
}
#endif
#endif /* COMPONENTS_MY_BLE_WIFI_COEX_PUMP_DATA_H_ */
