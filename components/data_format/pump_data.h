/*
 * pump_data.h
 *
 *  Created on: 27 июн. 2025 г.
 *      Author: katev
 */

#ifndef COMPONENTS_DATA_FORMAT_PUMP_DATA_H_
#define COMPONENTS_DATA_FORMAT_PUMP_DATA_H_


typedef struct {
	int16_t dPressure = 36546, 
	dSpeed = 3000, 
	V = 56, 
	L = 7, 
	To = 40, 
	Tm = 48;
	uint8_t id = 17;
	
}  pump_data;

// External sensor data
extern int16_t MaxPressure, MaxSpeed, MaxV, To, Tm;
extern float MaxLflow;
extern uint8_t mac[6];
extern bool http_data_ready;



 


#endif /* COMPONENTS_DATA_FORMAT_PUMP_DATA_H_ */
