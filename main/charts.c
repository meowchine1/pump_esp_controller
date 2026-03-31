/*
 * charts.c
 */

#include "core/lv_disp.h"
#include "esp_log.h"
#include "lvgl.h"
#include <stdlib.h>
#include "ui.h"
#include "ui_events.h"
#include "pump_data.h"

extern volatile UiData_t ui_data;

/* --- Конфигурация --- */
#define CHART_POINTS 80 
#define UPDATE_PERIOD_MS 250 
#define CHART_WIDTH 650
#define CHART_HEIGHT 350 

static const char *TAG = "Charts";
static lv_obj_t *ui_Charts_screen = NULL;
static lv_obj_t *main_chart = NULL;
static lv_chart_series_t *series[4];
static lv_timer_t *chart_timer = NULL;

extern lv_obj_t *uic_screenPump;

/**
 * Получение данных. 
 * LVGL масштабирует значения автоматически согласно lv_chart_set_range
 */
static void get_sensor_data(int32_t *out_values) {
    out_values[0] = ui_data.power;                 // 0-3500
    out_values[1] = ui_data.pressure_psi / 1000;   // 0-11 (предполагаем целые для kpsi)
    out_values[2] = ui_data.flow_in;               // 0-11
    out_values[3] = ui_data.speed_rpm;             // 0-3500
}

static void chart_update_cb(lv_timer_t *t) {
    if (main_chart == NULL) return;
    int32_t values[4];
    get_sensor_data(values);

    // Распределяем по осям (серии 1 и 2 на Primary (0-11), 0 и 3 на Secondary (0-3500))
    lv_chart_set_next_value(main_chart, series[0], values[0]);
    lv_chart_set_next_value(main_chart, series[1], values[1]);
    lv_chart_set_next_value(main_chart, series[2], values[2]);
    lv_chart_set_next_value(main_chart, series[3], values[3]);
}

/**
 * Безопасная очистка указателей после удаления экрана
 */
static void reset_ptrs(void * arg) {
    ui_Charts_screen = NULL;
    main_chart = NULL;
}

static void ui_go_home_handler(lv_event_t *e) {
    // Меняем CLICKED на PRESSED для мгновенного отклика
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED) {
        ESP_LOGI(TAG, "Back button pressed - switching screen");

        // 1. Немедленно удаляем таймер
        if (chart_timer != NULL) {
            lv_timer_del(chart_timer);
            chart_timer = NULL;
        }

        // 2. Переход на главный экран (uic_screenPump)
        // Используем 200мс для более быстрого визуального отклика
        lv_scr_load_anim(uic_screenPump, LV_SCR_LOAD_ANIM_NONE, 200, 0, true);
        
        // 3. Очистка указателей через async для безопасности
        lv_async_call(reset_ptrs, NULL);
    }
}

static void create_legend_item(lv_obj_t *parent, lv_color_t color, const char *label_text) {
    lv_obj_t *item_cont = lv_obj_create(parent);
    lv_obj_set_size(item_cont, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(item_cont, 0, 0);
    lv_obj_set_style_border_width(item_cont, 0, 0);
    lv_obj_set_style_pad_all(item_cont, 0, 0);
    
    // Flex для выравнивания внутри элемента
    lv_obj_set_layout(item_cont, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(item_cont, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(item_cont, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(item_cont, 8, 0); // ОТСТУП МЕЖДУ КРУЖКОМ И ТЕКСТОМ

    lv_obj_t *marker = lv_obj_create(item_cont);
    lv_obj_set_size(marker, 14, 14);
    lv_obj_set_style_bg_color(marker, color, 0);
    lv_obj_set_style_bg_opa(marker, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(marker, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(marker, 0, 0);

    lv_obj_t *lbl = lv_label_create(item_cont);
    lv_label_set_text(lbl, label_text);
    lv_obj_set_style_text_color(lbl, lv_color_white(), 0);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_14, 0);
}

void create_charts_screen_async(void *arg) {
    ui_Charts_screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(ui_Charts_screen, lv_palette_main(LV_PALETTE_GREY), 0); 

    main_chart = lv_chart_create(ui_Charts_screen);
    // 1. Устанавливаем количество линий (12 горизонтальных, чтобы совпало с 0-11, и 10 вертикальных)
lv_chart_set_div_line_count(main_chart, 12, 10);

// 2. Настраиваем цвет линий сетки (сделаем их темно-серыми, чтобы не мешали)
lv_obj_set_style_line_color(main_chart, lv_color_hex(0x404040), LV_PART_MAIN);
lv_obj_set_style_line_width(main_chart, 1, LV_PART_MAIN);

// 3. Если вы хотите, чтобы линии были пунктирными (Dash):
lv_obj_set_style_line_dash_width(main_chart, 2, LV_PART_MAIN);
lv_obj_set_style_line_dash_gap(main_chart, 4, LV_PART_MAIN);
    lv_obj_set_size(main_chart, CHART_WIDTH, CHART_HEIGHT);
    lv_obj_center(main_chart);

    lv_obj_set_style_pad_left(main_chart, 55, LV_PART_MAIN);   
    lv_obj_set_style_pad_right(main_chart, 65, LV_PART_MAIN);  
    lv_obj_set_style_pad_bottom(main_chart, 35, LV_PART_MAIN);

    lv_chart_set_type(main_chart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(main_chart, CHART_POINTS);
    
    // Настройка диапазонов
    lv_chart_set_range(main_chart, LV_CHART_AXIS_PRIMARY_Y, 0, 11);
    lv_chart_set_range(main_chart, LV_CHART_AXIS_SECONDARY_Y, 0, 3500);

    // Левая шкала 0-11 (Primary)
    lv_chart_set_axis_tick(main_chart, LV_CHART_AXIS_PRIMARY_Y, 10, 5, 12, 2, true, 55);
    // Правая шкала 0-3500 (Secondary)
    lv_chart_set_axis_tick(main_chart, LV_CHART_AXIS_SECONDARY_Y, 10, 5, 8, 5, true, 65);

    lv_chart_set_div_line_count(main_chart, 12, 10);
    lv_obj_set_style_size(main_chart, 0, LV_PART_INDICATOR);
    lv_obj_set_style_line_width(main_chart, 2, LV_PART_ITEMS);

    // Серии (Привязываем к нужным осям)
    series[0] = lv_chart_add_series(main_chart, lv_palette_main(LV_PALETTE_RED),    LV_CHART_AXIS_SECONDARY_Y); // Power
    series[1] = lv_chart_add_series(main_chart, lv_palette_main(LV_PALETTE_BLUE),   LV_CHART_AXIS_PRIMARY_Y);   // Press
    series[2] = lv_chart_add_series(main_chart, lv_palette_main(LV_PALETTE_YELLOW), LV_CHART_AXIS_PRIMARY_Y);   // Flow
    series[3] = lv_chart_add_series(main_chart, lv_palette_main(LV_PALETTE_GREEN),  LV_CHART_AXIS_SECONDARY_Y); // Speed

    // Легенда
    lv_obj_t *legend = lv_obj_create(ui_Charts_screen);
    lv_obj_set_size(legend, LV_SIZE_CONTENT, 45);
    lv_obj_align(legend, LV_ALIGN_TOP_MID, 40, 10);
    lv_obj_set_style_bg_opa(legend, 180, 0);
    lv_obj_set_style_border_width(legend, 0, 0);
    lv_obj_set_layout(legend, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(legend, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(legend, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(legend, 25, 0);
    lv_obj_set_style_pad_all(legend, 5, 0);

    create_legend_item(legend, lv_palette_main(LV_PALETTE_RED), "Power");
    create_legend_item(legend, lv_palette_main(LV_PALETTE_BLUE), "Press");
    create_legend_item(legend, lv_palette_main(LV_PALETTE_YELLOW), "Flow");
    create_legend_item(legend, lv_palette_main(LV_PALETTE_GREEN), "Speed");

	// Кнопка BACK
    lv_obj_t *btn_back = lv_btn_create(ui_Charts_screen);
    lv_obj_set_size(btn_back, 110, 50); // Увеличили площадь нажатия
    lv_obj_align(btn_back, LV_ALIGN_TOP_LEFT, 15, 10);
    
    // Сделаем кнопку более "отзывчивой" для тачскрина
    lv_obj_add_flag(btn_back, LV_OBJ_FLAG_CLICK_FOCUSABLE); 
    
    lv_obj_set_style_bg_color(btn_back, lv_palette_main(LV_PALETTE_INDIGO), 0);
    lv_obj_set_style_bg_opa(btn_back, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(btn_back, 2, 0);
    lv_obj_set_style_border_color(btn_back, lv_color_white(), 0);

    lv_obj_t *lbl_btn = lv_label_create(btn_back);
    lv_label_set_text(lbl_btn, LV_SYMBOL_LEFT " BACK");
    lv_obj_set_style_text_font(lbl_btn, &lv_font_montserrat_22, 0);
    lv_obj_center(lbl_btn);

    // Регистрируем PRESSED вместо CLICKED
    lv_obj_add_event_cb(btn_back, ui_go_home_handler, LV_EVENT_PRESSED, NULL);
    chart_timer = lv_timer_create(chart_update_cb, UPDATE_PERIOD_MS, NULL);
    lv_scr_load(ui_Charts_screen);
}

void ui_Charts_screen_init(lv_event_t *e) {
    if (ui_Charts_screen == NULL) {
        lv_async_call(create_charts_screen_async, NULL);
    } else {
        lv_scr_load_anim(ui_Charts_screen, LV_SCR_LOAD_ANIM_FADE_ON, 300, 0, false);
    }
}