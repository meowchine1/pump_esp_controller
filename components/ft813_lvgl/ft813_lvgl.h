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

lv_disp_t *ft813_lvgl_init(void);
void ft813_init_hardware(void);

#ifdef __cplusplus
}
#endif

#endif /* COMPONENTS_FT813_LVGL_FT813_LVGL_H_ */

#ifndef FT813_REGISTERS_H
#define FT813_REGISTERS_H

// Адреса из EVE.h (FT81X_ENABLE) — Rudolph Riedel / lvgl_esp32_drivers
// Источник: EVE.h v4.1 LvGL edition, секция FT81x/BT81x
#define FT81X_REGS_BASE  0x302000UL

// Идентификация
#define REG_ID           0x302000UL  // должен возвращать 0x7C
#define REG_CPURESET     0x302020UL
#define REG_TM_WREPRESET 0x302148UL

#define EVE_CLKEXT 0x44
#define EVE_ACTIVE 0x00

// Тайминги дисплея
#define REG_HCYCLE       0x30202CUL
#define REG_HOFFSET      0x302030UL
#define REG_HSIZE        0x302034UL
#define REG_HSYNC0       0x302038UL
#define REG_HSYNC1       0x30203CUL
#define REG_VCYCLE       0x302040UL
#define REG_VOFFSET      0x302044UL
#define REG_VSIZE        0x302048UL
#define REG_VSYNC0       0x30204CUL
#define REG_VSYNC1       0x302050UL
#define REG_DLSWAP       0x302054UL
#define REG_SWIZZLE      0x302064UL
#define REG_CSPREAD      0x302068UL
#define REG_PCLK_POL     0x30206CUL
#define REG_PCLK         0x302070UL

//orientation
#define REG_ROTATE   	 0x302058UL

// GPIO
#define REG_GPIO_DIR     0x302090UL
#define REG_GPIO         0x302094UL

// Аудио
#define REG_VOL_PB       0x302080UL
#define REG_VOL_SOUND    0x302084UL
#define REG_SOUND        0x302088UL

// Подсветка
#define REG_PWM_HZ       0x3020D0UL
#define REG_PWM_DUTY     0x3020D4UL

// Coprocessor FIFO (FT81x)
#define REG_CMD_READ     0x3020F8UL
#define REG_CMD_WRITE    0x3020FCUL

// Touch
#define REG_TOUCH_MODE       0x302104UL
#define REG_TOUCH_RZTHRESH   0x302118UL
#define REG_CTOUCH_TOUCH0_XY  0x302114UL
#define REG_TOUCH_SCREEN_XY  0x302124UL
#define REG_TOUCH_CONFIG     0x302168UL

#define REG_CTOUCH_MODE      0x302104UL  // Тот же адрес, что REG_TOUCH_MODE, но в контексте CTP
#define REG_CTOUCH_EXTENDED  0x302108UL  // Расширенный режим для CTP (0 - CS-режим, 1 - расширенный)


// Coprocessor bulk write (BT81x — не используется для FT813)
#define REG_CMDB_SPACE   0x302574UL
#define REG_CMDB_WRITE   0x302578UL

#endif // FT813_REGISTERS_H