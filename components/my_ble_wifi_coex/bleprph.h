/*
 * bleprph.h
 *
 *  Created on: 23 июн. 2025 г.
 *      Author: katev
 */

#ifndef MAIN_BLEPRPH_H_
#define MAIN_BLEPRPH_H_
#pragma once

#include "stdbool.h"

bool ble_wifi_coex_init(void); 
void ble_stop(void);
void call_update_wifi_credentials( /* void *arg */);
void send_ble_task(void *arg);
void set_stop_ble_flag(void); 
#endif /* MAIN_BLEPRPH_H_ */
