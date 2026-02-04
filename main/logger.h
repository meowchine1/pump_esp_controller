/*
 * logger.h
 *
 *  Created on: 5 янв. 2026 г.
 *      Author: dimer
 */

#ifndef MAIN_LOGGER_H_
#define MAIN_LOGGER_H_
 
#include "esp_err.h"
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
#include <stdint.h>

void logger_init (void);

void logger_write (void);

void logger_read (uint16_t  rec_num);

esp_err_t nvs_read_unsent_pump_data(char *body, size_t body_size);

#ifdef __cplusplus
}
#endif

#endif /* MAIN_LOGGER_H_ */
