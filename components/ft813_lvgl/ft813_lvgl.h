/*
 * ft813_lvgl.h
 *
 *  Created on: 1 июн. 2026 г.
 *      Author: dimer
 */

#ifndef COMPONENTS_FT813_LVGL_FT813_LVGL_H_
#define COMPONENTS_FT813_LVGL_FT813_LVGL_H_

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Инициализация дисплея NHD-7.0 (FT813) и регистрация в LVGL
 * @return lv_disp_t* Указатель на зарегистрированный дисплей в LVGL
 */
//lv_disp_t *ft813_lvgl_init(void);
void guiTask(void *pvParameter);

#ifdef __cplusplus
}
#endif


#endif /* COMPONENTS_FT813_LVGL_FT813_LVGL_H_ */
