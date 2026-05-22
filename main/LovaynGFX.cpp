#include "hal/spi_types.h"
#define LGFX_USE_V1
#include <LovyanGFX.hpp>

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
};

LGFX_ESP32S3_EVE lcd; // Глобальный объект дисплея


static void guiTask(void *pvParameter) {
// Выделяем буфер в PSRAM (теперь это будет работать!)
// Для 800x480 рекомендую хотя бы 1/10 экрана (38400 пикселей)
#define DISP_BUF_SIZE (800 * 48) 

lv_color_t *buf1 = (lv_color_t *)heap_caps_malloc(DISP_BUF_SIZE * sizeof(lv_color_t), MALLOC_CAP_SPIRAM);
assert(buf1);

// Инициализация железа через LovyanGFX
lcd.init(); 

// Настройка LVGL
static lv_disp_draw_buf_t disp_buf;
lv_disp_draw_buf_init(&disp_buf, buf1, NULL, DISP_BUF_SIZE);

static lv_disp_drv_t disp_drv;
lv_disp_drv_init(&disp_drv);
disp_drv.hor_res = 800;
disp_drv.ver_res = 480;
disp_drv.flush_cb = my_disp_flush; // См. ниже
disp_drv.draw_buf = &disp_buf;
lv_disp_drv_register(&disp_drv);

// Настройка Тачскрина (LovyanGFX сам знает, что он на том же SPI)
static lv_indev_drv_t indev_drv;
lv_indev_drv_init(&indev_drv);
indev_drv.type = LV_INDEV_TYPE_POINTER;
indev_drv.read_cb = my_touch_read; // См. ниже
lv_indev_drv_register(&indev_drv);
}

void my_disp_flush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_p) {
    uint32_t w = (area->x2 - area->x1 + 1);
    uint32_t h = (area->y2 - area->y1 + 1);

    lcd.pushImageDMA(area->x1, area->y1, w, h, (uint16_t *)color_p);
    lv_disp_flush_ready(drv);
}

void my_touch_read(lv_indev_drv_t *indev_driver, lv_indev_data_t *data) {
    uint16_t touchX, touchY;
    bool touched = lcd.getTouch(&touchX, &touchY);

    if (!touched) {
        data->state = LV_INDEV_STATE_REL;
    } else {
        data->state = LV_INDEV_STATE_PR;
        data->point.x = touchX;
        data->point.y = touchY;
    }
}


