#include <lvgl.h>
#include "hal/spi_types.h"
#include "esp_heap_caps.h"

#include "LGFX_config.h"

static LGFX_ESP32S3_EVE lcd; // Глобальный объект дисплея
SemaphoreHandle_t xGuiSemaphore;

static void lvgl_tick_task(void *arg) {
    lv_tick_inc(5);
}

void my_disp_flush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_p) {
    uint32_t w = (area->x2 - area->x1 + 1);
    uint32_t h = (area->y2 - area->y1 + 1);

    lcd.startWrite();
    lcd.setAddrWindow(area->x1, area->y1, w, h);
    lcd.writePixels((uint16_t *)color_p, w * h);
    lcd.endWrite();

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

extern "C" void guiTask(void *pvParameter) {
    (void)pvParameter;
    xGuiSemaphore = xSemaphoreCreateMutex();
    
    lv_init();
    lcd.init(); 
    
    // ПРАВИЛЬНЫЙ ВЫЗОВ: Берем указатель на панель, приводим его к Panel_EVE3 и зажигаем подсветку
    auto* panel = (lgfx::Panel_EVE3*)lcd.getPanel();
    if (panel) {
        panel->writeRegister8(0x3020D4, 128); // 128 — максимальная яркость
    }

    #define DISP_BUF_SIZE (800 * 48)
    lv_color_t *buf1 = (lv_color_t *)heap_caps_malloc(DISP_BUF_SIZE * sizeof(lv_color_t), MALLOC_CAP_SPIRAM);
    assert(buf1);

    static lv_disp_draw_buf_t disp_buf;
    lv_disp_draw_buf_init(&disp_buf, buf1, NULL, DISP_BUF_SIZE);

    static lv_disp_drv_t disp_drv;
    lv_disp_drv_init(&disp_drv);
    disp_drv.hor_res = 800;
    disp_drv.ver_res = 480;
    disp_drv.flush_cb = my_disp_flush;
    disp_drv.draw_buf = &disp_buf;
    lv_disp_drv_register(&disp_drv);

    static lv_indev_drv_t indev_drv;
    lv_indev_drv_init(&indev_drv);
    indev_drv.type = LV_INDEV_TYPE_POINTER;
    indev_drv.read_cb = my_touch_read;
    lv_indev_drv_register(&indev_drv);

    // Забиваем структуру нулями и инициализируем для подавления warnings в IDF 5.5
    esp_timer_create_args_t periodic_timer_args = {};
    periodic_timer_args.callback = &lvgl_tick_task;
    periodic_timer_args.name = "lvgl_tick";
    
    esp_timer_handle_t periodic_timer;
    ESP_ERROR_CHECK(esp_timer_create(&periodic_timer_args, &periodic_timer));
    ESP_ERROR_CHECK(esp_timer_start_periodic(periodic_timer, 5 * 1000));

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(10));
        if (xSemaphoreTake(xGuiSemaphore, pdMS_TO_TICKS(500)) == pdTRUE) {
            lv_timer_handler();
            xSemaphoreGive(xGuiSemaphore);
        }
    }
}
