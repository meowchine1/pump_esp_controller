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
void call_update_wifi_credentials( /* void *arg */);
void send_ble_task(void *arg);
void stop_ble_procedure(void);
bool create_ble_task(void);
#endif /* MAIN_BLEPRPH_H_ */
