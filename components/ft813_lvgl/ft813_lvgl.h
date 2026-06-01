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
lv_disp_t *ft813_lvgl_init(void);

#ifdef __cplusplus
}
#endif


#endif /* COMPONENTS_FT813_LVGL_FT813_LVGL_H_ */

#ifndef FT813_REGISTERS_H
#define FT813_REGISTERS_H

// Базовый адрес аппаратных регистров FT813
#define FT81X_REGS_BASE  0x302000

// Регистры настройки дисплея и таймингов
// Адреса из FT81x Series Programmer Guide v1.1 (смещения от RAM_REG = 0x302000)
#define REG_ID           (FT81X_REGS_BASE + 0x00) // Должен возвращать 0x7C
#define REG_HCYCLE       (FT81X_REGS_BASE + 0x2C)
#define REG_HOFFSET      (FT81X_REGS_BASE + 0x30)
#define REG_HSIZE        (FT81X_REGS_BASE + 0x34)
#define REG_HSYNC0       (FT81X_REGS_BASE + 0x38)
#define REG_HSYNC1       (FT81X_REGS_BASE + 0x3C)
#define REG_VCYCLE       (FT81X_REGS_BASE + 0x40)
#define REG_VOFFSET      (FT81X_REGS_BASE + 0x44)
#define REG_VSIZE        (FT81X_REGS_BASE + 0x48)
#define REG_VSYNC0       (FT81X_REGS_BASE + 0x4C)
#define REG_VSYNC1       (FT81X_REGS_BASE + 0x50)
#define REG_SWIZZLE      (FT81X_REGS_BASE + 0x64)
#define REG_CSPREAD      (FT81X_REGS_BASE + 0x68)
#define REG_PCLK_POL     (FT81X_REGS_BASE + 0x6C)
#define REG_PCLK         (FT81X_REGS_BASE + 0x70)

// Регистры управления GPIO
#define REG_GPIO_DIR     (FT81X_REGS_BASE + 0x90)
#define REG_GPIO         (FT81X_REGS_BASE + 0x94)

// Регистры подсветки (PWM)
#define REG_PWM_HZ       (FT81X_REGS_BASE + 0xD0)
#define REG_PWM_DUTY     (FT81X_REGS_BASE + 0xD4)

// Регистры тачскрина
#define REG_TOUCH_CONFIG    (FT81X_REGS_BASE + 0x108)
#define REG_TOUCH_SCREEN_XY (FT81X_REGS_BASE + 0x114)

#endif // FT813_REGISTERS_H


// Дополнительные регистры FT813
#define REG_CPURESET     (FT81X_REGS_BASE + 0x20)
#define REG_TOUCH_MODE   (FT81X_REGS_BASE + 0x104)
#define REG_TOUCH_RZTHRESH (FT81X_REGS_BASE + 0x118)
#define REG_VOL_PB       (FT81X_REGS_BASE + 0xC8)
#define REG_VOL_SOUND    (FT81X_REGS_BASE + 0xC4)
#define REG_SOUND        (FT81X_REGS_BASE + 0xC0)