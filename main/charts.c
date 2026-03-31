/*
 * charts.c
 */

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
#define CHART_HEIGHT 350 // Высота совпадает с макс. значением точек

static const char *TAG = "Charts";
static lv_obj_t *ui_Charts_screen = NULL;
static lv_obj_t *main_chart = NULL;
static lv_chart_series_t *series[4];
static lv_timer_t *chart_timer = NULL;

extern lv_obj_t *uic_screenPump;

/**
 * Получение данных в диапазоне 0-350
 */
static void get_sensor_data(int32_t *out_values) {
    // Power: 0-3500 -> 0-350
    out_values[0] = ui_data.power / 10;
    // Pressure: 0-11 KPSI -> 0-350 (11 * 31.81 = 350)
    out_values[1] = (int32_t)(ui_data.pressure_psi / 1000.0f); 
    // Flow: 0-11 in -> 0-350
    out_values[2] = (int32_t)(ui_data.flow_in * 10.0f);
    // Speed: 0-3500 RPM -> 0-350
    out_values[3] = ui_data.speed_rpm / 10;
}

static void chart_update_cb(lv_timer_t *t) {
    if (main_chart == NULL) return;
    int32_t values[4];
    get_sensor_data(values);
    for (int i = 0; i < 4; i++) {
        lv_chart_set_next_value(main_chart, series[i], values[i]);
    }
}

static void ui_go_home_handler(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        if (chart_timer != NULL) {
            lv_timer_del(chart_timer);
            chart_timer = NULL;
        }
        //v_scr_load_anim(uic_screenPump, LV_SCR_LOAD_ANIM_FADE_ON, 300, 0, true);
        lv_scr_load(uic_screenPump);
        main_chart = NULL;
        ui_Charts_screen = NULL;
    }
}

static void create_legend_item(lv_obj_t *parent, lv_color_t color, const char *label_text) {
    lv_obj_t *item_cont = lv_obj_create(parent);
    lv_obj_set_size(item_cont, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(item_cont, 0, 0);
    lv_obj_set_style_border_width(item_cont, 0, 0);
    lv_obj_set_style_pad_all(item_cont, 0, 0);
    lv_obj_set_layout(item_cont, LV_LAYOUT_FLEX);

    lv_obj_t *marker = lv_obj_create(item_cont);
    lv_obj_set_size(marker, 12, 12);
    lv_obj_set_style_bg_color(marker, color, 0);
    lv_obj_set_style_bg_opa(marker, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(marker, LV_RADIUS_CIRCLE, 0);

    lv_obj_t *lbl = lv_label_create(item_cont);
    lv_label_set_text(lbl, label_text);
    lv_obj_set_style_text_color(lbl, lv_color_white(), 0);
}

void create_charts_screen_async(void *arg) {
    ui_Charts_screen = lv_obj_create(NULL);
    // Возвращаем ваш цвет фона (укажите нужный hex, если этот не тот)
    lv_obj_set_style_bg_color(ui_Charts_screen, lv_palette_main(LV_PALETTE_GREY), 0); 

    main_chart = lv_chart_create(ui_Charts_screen);
    lv_obj_set_size(main_chart, CHART_WIDTH, CHART_HEIGHT);
    lv_obj_center(main_chart);

    // Отступы для двух шкал
    lv_obj_set_style_pad_left(main_chart, 50, LV_PART_MAIN);   // Для 0-11
    lv_obj_set_style_pad_right(main_chart, 60, LV_PART_MAIN);  // Для 0-3500
    lv_obj_set_style_pad_bottom(main_chart, 30, LV_PART_MAIN);

    lv_chart_set_type(main_chart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(main_chart, CHART_POINTS);
    
    // Внутренний диапазон 0-350
    lv_chart_set_range(main_chart, LV_CHART_AXIS_PRIMARY_Y, 0, 11);
    lv_chart_set_range(main_chart, LV_CHART_AXIS_SECONDARY_Y, 0, 3500);

    /* ЛЕВАЯ ШКАЛА (0 - 11) */
    // 12 делений на диапазон 0-350. LVGL сам распределит текст.(0 100 200 300 400 500 600 700 800 900 1000 1100)
    lv_chart_set_axis_tick(main_chart, LV_CHART_AXIS_PRIMARY_Y, 10, 5, 12, 2, true, 50);

    /* ПРАВАЯ ШКАЛА (0 - 3500) */
    // Чтобы отобразить 0-3500, мы используем 8 делений (0, 500, 1000 1500 2000 2500 3000 3500)
    lv_chart_set_axis_tick(main_chart, LV_CHART_AXIS_SECONDARY_Y, 10, 5, 8, 5, true, 50);

    lv_chart_set_div_line_count(main_chart, 12, 10);
    lv_obj_set_style_size(main_chart, 0, LV_PART_INDICATOR);

    // Серии
    series[0] = lv_chart_add_series(main_chart, lv_palette_main(LV_PALETTE_RED),   LV_CHART_AXIS_PRIMARY_Y);
    series[1] = lv_chart_add_series(main_chart, lv_palette_main(LV_PALETTE_BLUE),  LV_CHART_AXIS_PRIMARY_Y);
    series[2] = lv_chart_add_series(main_chart, lv_palette_main(LV_PALETTE_YELLOW),LV_CHART_AXIS_PRIMARY_Y); // Flow - Желтый
    series[3] = lv_chart_add_series(main_chart, lv_palette_main(LV_PALETTE_GREEN), LV_CHART_AXIS_PRIMARY_Y);

    // Легенда
	lv_obj_t *legend = lv_obj_create(ui_Charts_screen);
    lv_obj_set_size(legend, LV_SIZE_CONTENT, 40);
    lv_obj_align(legend, LV_ALIGN_TOP_MID, 0, 5);
    
    lv_obj_set_style_bg_opa(legend, 180, 0);
    lv_obj_set_style_border_width(legend, 0, 0);
    
    // Настройка Flex для легенды
    lv_obj_set_layout(legend, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(legend, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(legend, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    
    // КЛЮЧЕВЫЕ ИСПРАВЛЕНИЯ:
    lv_obj_set_style_pad_column(legend, 20, 0); // Большой зазор между группами (Power, Press и т.д.)
    lv_obj_set_style_pad_all(legend, 0, 0);    // Убираем внутренний зазор контейнера

    create_legend_item(legend, lv_palette_main(LV_PALETTE_RED), "Power");
    create_legend_item(legend, lv_palette_main(LV_PALETTE_BLUE), "Press");
    create_legend_item(legend, lv_palette_main(LV_PALETTE_YELLOW), "Flow");
    create_legend_item(legend, lv_palette_main(LV_PALETTE_GREEN), "Speed");
    // Кнопка Home
    lv_obj_t *btn_back = lv_btn_create(ui_Charts_screen);
    lv_obj_set_size(btn_back, 100, 40);
    lv_obj_align(btn_back, LV_ALIGN_TOP_LEFT, 10, 5);
    lv_obj_set_style_bg_color(btn_back, lv_palette_main(LV_PALETTE_INDIGO), 0);
    lv_obj_set_style_bg_opa(btn_back, LV_OPA_COVER, 0);
    lv_obj_t *lbl_btn = lv_label_create(btn_back);
    lv_label_set_text(lbl_btn, "BACK");
    lv_obj_add_event_cb(btn_back, ui_go_home_handler, LV_EVENT_CLICKED, NULL);

    chart_timer = lv_timer_create(chart_update_cb, UPDATE_PERIOD_MS, NULL);
    lv_scr_load(ui_Charts_screen);
}

void ui_Charts_screen_init(lv_event_t *e) {
    if (ui_Charts_screen == NULL) lv_async_call(create_charts_screen_async, NULL);
    else 
    lv_scr_load_anim(ui_Charts_screen, LV_SCR_LOAD_ANIM_FADE_ON, 300, 0, false);
    //lv_scr_load(ui_Charts_screen);
}