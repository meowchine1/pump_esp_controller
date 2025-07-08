/*
 * pump_data.c
 *
 *  Created on: 1 июл. 2025 г.
 *      Author: katev
 */

#include "pump_data.h"
#include <string.h>
#include <stdio.h>
#include "stdbool.h"

// Объявлены в других модулях
extern int16_t MaxPressure, MaxSpeed, MaxV, To, Tm, Tb, TorqueNm;
extern uint32_t ElongTime;
extern float MaxLflow;
extern uint8_t mac[6];
extern bool http_data_ready;

Pump_data_t pump_data;

void get_pump_data(char *payload, size_t payload_size) {
    // Копируем реальные значения в структуру
    memcpy(pump_data.mac, mac, sizeof(mac));
    pump_data.MaxLflow    = MaxLflow;
    pump_data.MaxPressure = MaxPressure;
    pump_data.To          = To;
    pump_data.Tm          = Tm;
    pump_data.Tb          = Tb;
    pump_data.TorqueNm    = TorqueNm;
    pump_data.MaxV        = MaxV;
    pump_data.ElongTime   = ElongTime;

    // Формируем JSON-строку
    snprintf(payload, payload_size,
        "{\"ID\":%02x%02x%02x%02x%02x%02x,\"F\":%.2f,\"P\":%d,\"To\":%d,\"Tm\":%d,\"Tb\":%d,\"Nm\":%.2f,\"U\":%d,\"t\":%.2f}",
        pump_data.mac[0], pump_data.mac[1], pump_data.mac[2],
        pump_data.mac[3], pump_data.mac[4], pump_data.mac[5],
        pump_data.MaxLflow,
        pump_data.MaxPressure,
        pump_data.To,
        pump_data.Tm,
        (pump_data.Tb * 9 / 5) + 32,                     // в °F
        (float)pump_data.TorqueNm / 1000.0f,             // мН·м → Н·м
        pump_data.MaxV,
        (float)pump_data.ElongTime / 1000.0f);           // мс → сек

    http_data_ready = true;
}

void get_ble_pump_data(uint8_t *payload, size_t payload_size) {
    // Копируем реальные значения в структуру
    memcpy(pump_data.mac, mac, sizeof(mac));
    pump_data.MaxLflow    = MaxLflow;
    pump_data.MaxPressure = MaxPressure;
    pump_data.To          = To;
    pump_data.Tm          = Tm;
    pump_data.Tb          = Tb;
    pump_data.TorqueNm    = TorqueNm;
    pump_data.MaxV        = MaxV;
    pump_data.ElongTime   = ElongTime;

    // Бинарная упаковка структуры
    if (payload_size >= sizeof(Pump_data_t)) {
        memcpy(payload, &pump_data, sizeof(Pump_data_t));
    }
}