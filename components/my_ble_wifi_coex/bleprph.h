/*
 * bleprph.h
 *
 *  Created on: 23 июн. 2025 г.
 *      Author: katev
 */

#ifndef MAIN_BLEPRPH_H_
#define MAIN_BLEPRPH_H_
#ifdef __cplusplus
extern "C" {
#endif
#include "stdint.h"
#include "stdbool.h"
void ble_wifi_coex_init(void);
void send_ble_UIdata(void);
// void send_telemetry(void);
int8_t get_valid_battery_flag (void);

extern volatile bool wifi_connected_flag;
extern volatile bool lte_connected_flag;
#define wifi_connection() (wifi_connected_flag)
#define lte_connection() (lte_connected_flag)

#ifdef __cplusplus
}
#endif

#endif /* MAIN_BLEPRPH_H_ */
