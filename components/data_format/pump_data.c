/*
 * pump_data.c
 *
 *  Created on: 1 июл. 2025 г.
 *      Author: katev
 */

#include "pump_data.h"
#include <string.h>
  
// Глобальная переменная
Pump_data_t pump_data = {
    .dPressure = 36546,
    .dSpeed = 3000,
    .V = 56,
    .L = 7,
    .To = 40,
    .Tm = 48,
    .id = 17
};

void get_pump_data(char *payload, size_t payload_size) {
    // имитация изменений в параметрах
    pump_data.dPressure += 10;
    pump_data.dSpeed += 50;
    pump_data.V += 1;
    pump_data.L += 1;
    pump_data.To += 1;
    pump_data.Tm += 1;
    pump_data.id += 1;

    snprintf(payload, payload_size,
             "{\"ID\":%d,\"L\":%d,\"P\":%d,\"To\":%d,\"Tm\":%d,\"S\":%d,\"V\":%d}",
             pump_data.id, pump_data.L, pump_data.dPressure,
             pump_data.To, pump_data.Tm, pump_data.dSpeed, pump_data.V);
}


void get_ble_pump_data(uint8_t *payload, size_t payload_size) {
    // имитация изменений в параметрах
    pump_data.dPressure += 10;
    pump_data.dSpeed += 50;
    pump_data.V += 1;
    pump_data.L += 1;
    pump_data.To += 1;
    pump_data.Tm += 1;
    pump_data.id += 1;


    //[id][L][dPressure][To][Tm][dSpeed][V]
    memcpy(payload, &pump_data, sizeof(Pump_data_t));
}

