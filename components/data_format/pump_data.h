/*
 * pump_data.h
 *
 *  Created on: 27 июн. 2025 г.
 *      Author: katev
 */

#ifndef COMPONENTS_DATA_FORMAT_PUMP_DATA_H_
#define COMPONENTS_DATA_FORMAT_PUMP_DATA_H_

#pragma once

 
#include <stdint.h>
#include <stdio.h>


typedef struct {
    uint8_t mac[6];          // MAC-адрес устройства
    float MaxLflow;          // F: максимальный поток (л/мин)
    int16_t MaxPressure;     // P: давление (например, мБар)
    int16_t To;              // Температура масла (°C)
    int16_t Tm;              // Температура мотора (°C)
    int16_t Tb;              // Температура блока (°C) — преобразуется в °F при отправке
    int16_t TorqueNm;        // Крутящий момент в мН·м (будет /1000)
    int16_t MaxV;            // Напряжение (мВ или В × 10)
    uint32_t ElongTime;      // Время удлинения в мс (будет делиться на 1000)
} Pump_data_t;


void get_pump_data(char *payload, size_t payload_size);

void get_ble_pump_data(uint8_t *payload, size_t payload_size);

 


 


#endif /* COMPONENTS_DATA_FORMAT_PUMP_DATA_H_ */
