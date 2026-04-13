#include "esp_log.h"
#include "lvgl.h"
#include <stdlib.h>
#include "ui.h"
#include "pump_data.h"

extern volatile UiData_t ui_data;
extern lv_obj_t *uic_screenPump;

/* --- Конфигурация --- */
#define CHART_WIDTH  640
#define CHART_HEIGHT 340
#define CHART_POINTS 80 
#define UPDATE_PERIOD_MS 250 // 4 Гц = 20 секунд на весь экран
#define STEP_X (CHART_WIDTH / CHART_POINTS)

static const char *TAG = "Charts_Canvas";
static lv_obj_t *ui_Charts_screen = NULL;
static lv_obj_t *canvas = NULL;
static lv_color_t *canvas_buffer = NULL;
static lv_timer_t *canvas_timer = NULL;

static int16_t current_x = 0;
static lv_point_t last_pts[4]; // Хранение последних Y для 4 линий
static lv_color_t line_colors[4];

// Вспомогательная функция масштабирования
static int16_t scale_y(int32_t val, int32_t max_val) {
    if (val > max_val) val = max_val;
    if (val < 0) val = 0;
    return (int16_t)(CHART_HEIGHT - (val * (CHART_HEIGHT - 10) / max_val) - 5);
}

static void draw_next_step(lv_timer_t *t) {
    if (!canvas) return;

    // Очистка при перезапуске цикла
    if (current_x + STEP_X >= CHART_WIDTH) {
        lv_canvas_fill_bg(canvas, lv_color_hex(0x1A1A1A), LV_OPA_COVER);
        current_x = 0;
    }

    int16_t next_x = current_x + STEP_X;
    int32_t raw_vals[4] = {
        ui_data.power, 
        ui_data.pressure_psi / 1000, 
        ui_data.flow_in, 
        ui_data.speed_rpm
    };
    
    int32_t max_vals[4] = {3500, 11, 11, 3500};

    lv_draw_line_dsc_t line_dsc;
    lv_draw_line_dsc_init(&line_dsc);
    line_dsc.width = 2;

    for (int i = 0; i < 4; i++) {
        int16_t next_y = scale_y(raw_vals[i], max_vals[i]);
        
        if (current_x != 0) { // Не рисуем линию от 0 к первой точке
            lv_point_t points[2] = { {current_x, last_pts[i].y}, {next_x, next_y} };
            line_dsc.color = line_colors[i];
            lv_canvas_draw_line(canvas, points, 2, &line_dsc);
        }
        
        last_pts[i].y = next_y;
    }
    current_x = next_x;
}

static void ui_go_home_handler(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_PRESSED) {
        if (canvas_timer) {
            lv_timer_del(canvas_timer);
            canvas_timer = NULL;
        }
        
        // Мгновенный переход
        lv_scr_load_anim(uic_screenPump, LV_SCR_LOAD_ANIM_NONE, 0, 0, true);
        
        // Освобождение памяти (важно для других задач)
        if (canvas_buffer) {
            free(canvas_buffer);
            canvas_buffer = NULL;
        }
        ui_Charts_screen = NULL;
        canvas = NULL;
    }
}

void ui_Charts_screen_init(lv_event_t *e) {
    current_x = 0;
    line_colors[0] = lv_palette_main(LV_PALETTE_RED);
    line_colors[1] = lv_palette_main(LV_PALETTE_BLUE);
    line_colors[2] = lv_palette_main(LV_PALETTE_YELLOW);
    line_colors[3] = lv_palette_main(LV_PALETTE_GREEN);

    ui_Charts_screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(ui_Charts_screen, lv_color_black(), 0);

    // Выделение буфера в RAM (или PSRAM если доступно)
    canvas_buffer = (lv_color_t *)malloc(CHART_WIDTH * CHART_HEIGHT * sizeof(lv_color_t));
    
    if (canvas_buffer == NULL) {
        ESP_LOGE(TAG, "Malloc failed!");
        return;
    }

    canvas = lv_canvas_create(ui_Charts_screen);
    lv_canvas_set_buffer(canvas, canvas_buffer, CHART_WIDTH, CHART_HEIGHT, LV_IMG_CF_TRUE_COLOR);
    lv_obj_center(canvas);
    lv_canvas_fill_bg(canvas, lv_color_hex(0x1A1A1A), LV_OPA_COVER);

    // Кнопка BACK (упрощенная)
    lv_obj_t *btn = lv_btn_create(ui_Charts_screen);
    lv_obj_set_size(btn, 100, 40);
    lv_obj_align(btn, LV_ALIGN_TOP_LEFT, 10, 10);
    lv_obj_add_event_cb(btn, ui_go_home_handler, LV_EVENT_PRESSED, NULL);
    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text(lbl, "BACK");
    lv_obj_center(lbl);

    canvas_timer = lv_timer_create(draw_next_step, UPDATE_PERIOD_MS, NULL);
    lv_scr_load_anim(ui_Charts_screen, LV_SCR_LOAD_ANIM_NONE, 0, 0, false);
}