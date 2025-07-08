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
    int16_t dPressure;
    int16_t dSpeed;
    int16_t V;
    int16_t L;
    int16_t To;
    int16_t Tm;
    uint8_t id;
} Pump_data_t;


void get_pump_data(char *payload, size_t payload_size);

void get_ble_pump_data(uint8_t *payload, size_t payload_size);

 


 


#endif /* COMPONENTS_DATA_FORMAT_PUMP_DATA_H_ */
