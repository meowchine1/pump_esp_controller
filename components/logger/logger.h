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
#include "stdbool.h"
#ifdef __cplusplus
extern "C" {
#endif
#include <stdint.h>

void logger_init (void);

void logger_write (void);

void logger_read (uint16_t  rec_num);

 esp_err_t logger_get_record(char *data, size_t len);
 void print_all_pump_records();
 bool exist_unsended_records(void);
 esp_err_t logger_increase_send_record_index();
 esp_err_t logger_nvs_reset_indices(void);

#ifdef __cplusplus
}
#endif

#endif /* MAIN_LOGGER_H_ */
