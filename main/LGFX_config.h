#ifndef MAIN_LGFX_CONFIG_H_
#define MAIN_LGFX_CONFIG_H_

#pragma once

// 1. ПРИНУДИТЕЛЬНО ВКЛЮЧАЕМ ДРАЙВЕР КОНТРОЛЛЕРОВ EVE В LOVYANGFX
#define LGFX_ENABLE_EVE

// 2. Глушим легаси-структуры LovyanGFX до инклуда самой библиотеки.
#define LGFX_LV_AREA_H
#define LGFX_LV_FONT_H
#define M5GFX_LVGL_AREA_H
#define M5GFX_LVGL_FONT_H
#define M5GFX_LVGL_TYPES_H
#define M5GFX_LVGL_FONT_COMPAT_H

#define LGFX_USE_V1
#define LGFX_USE_LVGL 0
#define M5GFX_USE_LVGL 0

#include <LovyanGFX.hpp>

class LGFX_ESP32S3_EVE : public lgfx::LGFX_Device {
    lgfx::Bus_SPI        _bus_instance;
    lgfx::Panel_EVE3     _panel_instance; // Возвращаем EVE3, теперь класс будет виден!

public:
    LGFX_ESP32S3_EVE(void) {
        {
            auto cfg = _bus_instance.config();
            cfg.spi_host = SPI3_HOST;     // Ваша шина SPI3_HOST
            cfg.spi_mode = 0;             
            cfg.freq_write = 30000000;    // 30 МГц для FT813
            cfg.freq_read  = 16000000;
            cfg.pin_sclk = 13;            
            cfg.pin_mosi = 11;
            cfg.pin_miso = 12;            
            cfg.pin_dc   = -1;            // У EVE нет вывода D/C
            _bus_instance.config(cfg);
            _panel_instance.setBus(&_bus_instance);
        }
        {
            auto cfg = _panel_instance.config();
            cfg.pin_cs           = 10;    
            cfg.pin_rst          = 8;     // Вывод PD_N (Power Down)
            cfg.pin_bl           = -1;    
            
            // Физические параметры матрицы Newhaven 7"
            cfg.panel_width      = 800;   
            cfg.panel_height     = 480;
            cfg.memory_width     = 800;
            cfg.memory_height    = 480;
            cfg.offset_x         = 0;
            cfg.offset_y         = 0;
            
            // Тайминги контроллера для NHD-7.0-800480FT
            cfg.freq_transfer    = 30000000; 
            cfg.hsync_front_porch = 40;
            cfg.hsync_pulse_width = 48;
            cfg.hsync_back_porch  = 88;
            cfg.vsync_front_porch = 13;
            cfg.vsync_pulse_width = 3;
            cfg.vsync_back_porch  = 32;
            cfg.hsync_polarity    = 0;
            cfg.vsync_polarity    = 0;
            
            _panel_instance.config(cfg);
        }
        setPanel(&_panel_instance);
    }
};

#endif /* MAIN_LGFX_CONFIG_H_ */
