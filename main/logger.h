/*
 * logger.h
 *
 *  Created on: 5 янв. 2026 г.
 *      Author: dimer
 */

#ifndef MAIN_LOGGER_H_
#define MAIN_LOGGER_H_

#ifdef __cplusplus
extern "C" {
#endif
#include <stdint.h>

void logger_init (void);

void logger_write (void);

void logger_read (uint16_t  rec_num);

#ifdef __cplusplus
}
#endif

#endif /* MAIN_LOGGER_H_ */
