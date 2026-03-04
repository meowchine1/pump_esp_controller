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

void ble_wifi_coex_init(void);
void send_ble_UIdata(void);
// void send_telemetry(void);
bool get_valid_battery_flag (void);
#ifdef __cplusplus
}
#endif

#endif /* MAIN_BLEPRPH_H_ */
