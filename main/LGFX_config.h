/*
 * LGFX_config.h
 *
 *  Created on: 25 мая 2026 г.
 *      Author: dimer
 */

#ifndef MAIN_LGFX_CONFIG_H_
#define MAIN_LGFX_CONFIG_H_


/*#pragma once
#define LGFX_USE_V1
//#define LGFX_USE_LVGL 0
#undef LGFX_USE_LVGL 
#include <LovyanGFX.hpp> // LovyanGFX подключается ТОЛЬКО тут

class LGFX_ESP32S3_EVE : public lgfx::LGFX_Device {
    lgfx::Panel_EVE _panel_instance;
    lgfx::Bus_SPI  _bus_instance;

public:
    LGFX_ESP32S3_EVE() {
        {
            auto cfg = _bus_instance.config();
            cfg.spi_host = SPI3_HOST;     // Используем SPI3
            cfg.spi_mode = 0;
            cfg.freq_write = 30000000;    // 30MHz стабильно для FT813
            cfg.freq_read  = 16000000;
            cfg.pin_sclk = 13;
            cfg.pin_mosi = 11;
            cfg.pin_miso = 12;
            cfg.pin_dc   = -1;            // EVE не использует DC
            _bus_instance.config(cfg);
            _panel_instance.setBus(&_bus_instance);
        }
        {
            auto cfg = _panel_instance.config();
            cfg.pin_cs           = 10;
            cfg.pin_rst          = 8;     // Ваш PD пин
            cfg.offset_rotation  = 0;
            cfg.panel_width      = 800;
            cfg.panel_height     = 480;
            
            // Настройки для NHD_70 (EVE2)
            cfg.memory_width     = 800;
            cfg.memory_height    = 480;
            
            _panel_instance.config(cfg);
        }
        setPanel(&_panel_instance);
    }
};*/


#pragma once
#define LGFX_USE_V1
#include <LovyanGFX.hpp>

class LGFX_ESP32S3_EVE : public lgfx::LGFX_Device {
    lgfx::Bus_SPI     _bus_instance;
    lgfx::Panel_EVE3    _panel_instance; // Используем EVE3 для FT81x серии

public:
    LGFX_ESP32S3_EVE(void) {
        {
            auto cfg = _bus_instance.config();
            cfg.spi_host = SPI2_HOST;     // На ESP32-S3 используем SPI2_HOST (FSPI)
            cfg.spi_mode = 0;             // Режим SPI для EVE всегда 0
            cfg.freq_write = 30000000;    // Стартовая скорость записи (FT81x стабилен на 30MHz)
            cfg.freq_read  = 16000000;
            cfg.pin_sclk = 13;            // Замените на ваши реальные GPIO ESP32-S3
            cfg.pin_mosi = 11;
            cfg.pin_miso = 12;            // Для EVE вывод MISO обязателен!
            cfg.pin_dc   = -1;            // У чипов EVE нет вывода D/C (Data/Command), ставим -1
            _bus_instance.config(cfg);
            _panel_instance.setBus(&_bus_instance);
        }
        {
            auto cfg = _panel_instance.config();
            cfg.pin_cs           = 10;    // Чип-селект SPI дисплея
            cfg.pin_rst          = 8;     // Вывод PD_N (Power Down) чипа FT813 — ОБЯЗАТЕЛЕН
            cfg.pin_bl           = -1;    // Подсветкой управляет сам FT813 через ШИМ, на МК не тянем
            
            // Физические параметры матрицы Newhaven 7"
            cfg.panel_width      = 800;   
            cfg.panel_height     = 480;
            cfg.memory_width     = 800;
            cfg.memory_height    = 480;
            cfg.offset_x         = 0;
            cfg.offset_y         = 0;
            
            // Тайминги контроллера для NHD-7.0-800480FT
            cfg.freq_transfer    = 30000000; // Частота тактирования панели (PCLK)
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
