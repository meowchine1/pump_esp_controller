#include "esp_log.h"
#include "lvgl.h"
#include <stdlib.h>
#include "misc/lv_area.h"
#include "misc/lv_color.h"
#include "misc/lv_txt.h"
#include "ui.h"
#include "pump_data.h"
#include "disp_proc.h"

extern volatile UiData_t ui_data;
extern lv_obj_t *uic_screenPump;
extern float flow_in;
/* --- Конфигурация --- */
#define CHART_WIDTH  640
#define CHART_HEIGHT 340
#define CHART_POINTS 80 
#define UPDATE_PERIOD_MS 250 // 4 Гц = 30 секунд на весь экран
#define STEP_X (CHART_WIDTH / CHART_POINTS)

static const char *TAG = "Charts_Canvas";
static lv_obj_t *ui_Charts_screen = NULL;
static lv_obj_t *canvas = NULL;
static lv_color_t *canvas_buffer = NULL;
static lv_timer_t *canvas_timer = NULL;

static int16_t current_x = 0;
static bool is_running = false; // Флаг работы графика
static lv_point_t last_pts[4]; // Хранение последних Y для 4 линий
static lv_color_t line_colors[4];

// Вспомогательная функция масштабирования
static int16_t scale_y(int32_t val, int32_t max_val) {
    if (val > max_val) val = max_val;
    if (val < 0) val = 0;
    return (int16_t)(CHART_HEIGHT - (val * (CHART_HEIGHT - 10) / max_val) - 5);
}

// Вспомогательная функция для рисования текста на холсте
static void draw_canvas_text(lv_obj_t *canvas_obj, int16_t x, int16_t y, int16_t w, const char * txt, lv_text_align_t align) {
    lv_draw_label_dsc_t label_dsc;
    lv_draw_label_dsc_init(&label_dsc);
    label_dsc.color = lv_color_hex(0xAAAAAA); // Светло-серый цвет для цифр
    label_dsc.font = &lv_font_montserrat_12;  // Маленький шрифт для экономии места
    label_dsc.align = align;

   /*lv_area_t coords;
    coords.x1 = x;
    coords.y1 = y;
    coords.x2 = x + w;
    coords.y2 = y + 20;*/

    lv_canvas_draw_text(canvas_obj, x, y, w, &label_dsc, txt);
}

static void draw_canvas_axes(lv_obj_t *canvas_obj) {
    char buf[16];
    lv_draw_line_dsc_t tick_dsc;
    lv_draw_line_dsc_init(&tick_dsc);
    tick_dsc.color = lv_color_hex(0x606060);
    tick_dsc.width = 1;

    // 1. Левая шкала (0-11) - Давление и Поток
    for (int i = 0; i <= 11; i += 2) { // Шаг 2 для чистоты экрана
        int16_t y = scale_y(i, 11);
        
        // Рисуем маленькую засечку (тиков)
        //lv_point_t tick_pts[2] = { {45, y}, {50, y} };
        //lv_canvas_draw_line(canvas_obj, tick_pts, 2, &tick_dsc);
        
        // Рисуем цифру
        lv_snprintf(buf, sizeof(buf), "%d", i);
        draw_canvas_text(canvas_obj, 5, y - 7, 15, buf, LV_TEXT_ALIGN_RIGHT);
    }
    lv_snprintf(buf, sizeof(buf), "Press  &  Elong");
    draw_canvas_text(canvas_obj, 5, 12, 200, buf, LV_TEXT_ALIGN_AUTO);

    // 2. Правая шкала (0-3500) - Мощность и Обороты
    for (int i = 0; i <= 5000; i += 1000) {
        int16_t y = scale_y(i, 5500);
        
        // Рисуем засечку справа
        //lv_point_t tick_pts[2] = { {CHART_WIDTH - 50, y}, {CHART_WIDTH - 45, y} };
        //lv_canvas_draw_line(canvas_obj, tick_pts, 2, &tick_dsc);
        
        // Рисуем цифру
        lv_snprintf(buf, sizeof(buf), "%d", i);
        draw_canvas_text(canvas_obj, CHART_WIDTH - 40, y - 7, 40, buf, LV_TEXT_ALIGN_LEFT);
    }
    lv_snprintf(buf, sizeof(buf), "Speed  &  Power");
    draw_canvas_text(canvas_obj, CHART_WIDTH - 100, 12, 200, buf, LV_TEXT_ALIGN_AUTO);
}

static void draw_canvas_grid(lv_obj_t *canvas_obj) {
    lv_draw_line_dsc_t grid_dsc;
    lv_draw_line_dsc_init(&grid_dsc);
    
    // Используем более яркий цвет (например, светло-серый или серый)
    grid_dsc.color = lv_color_hex(0x505050); 
    grid_dsc.width = 1;
    grid_dsc.opa = LV_OPA_COVER; // Полная видимость

    // 1. Горизонтальные линии (0-11)
    for (int i = 0; i <= 11; i++) {
        int16_t y = scale_y(i, 11);
        lv_point_t pts[2] = { {0, y}, {CHART_WIDTH - 1, y} };
        lv_canvas_draw_line(canvas_obj, pts, 2, &grid_dsc);
    }

    // 2. Вертикальные линии (сетка каждые 5 секунд при общем времени 20 сек)
    // Рисуем 5 линий (0, 5, 10, 15, 20 сек)
    for (int i = 0; i <= 4; i++) {
        // Расчет X: делим ширину на 4 равных интервала
        int16_t x = (i * (CHART_WIDTH - 1)) / 4; 
        
        // Для вертикальных линий можно сделать цвет чуть темнее, 
        // чтобы они не отвлекали от горизонтальных шкал
        grid_dsc.color = lv_color_hex(0x404040); 
        
        lv_point_t pts[2] = { {x, 0}, {x, CHART_HEIGHT - 1} };
        lv_canvas_draw_line(canvas_obj, pts, 2, &grid_dsc);
    }
}
static void draw_next_step(lv_timer_t *t) {
	if (!canvas || !is_running) return;
    /*// Очистка при перезапуске цикла
    if(current_x == 800){ // Extra value
        lv_canvas_fill_bg(canvas, lv_color_hex(0x1A1A1A), LV_OPA_COVER);
        draw_canvas_grid(canvas);
        draw_canvas_axes(canvas);
        current_x = 50;
	} */

    // 1. Проверка завершения (граница графика)
    if (current_x + STEP_X >= CHART_WIDTH - 50) {
        is_running = false; 
        lv_timer_pause(canvas_timer); // останов
        return;
    }

    int16_t next_x = current_x + STEP_X;
    static int speed = 0;
    // Remove speed flash in finish - we dont know reason but MC get high value
    if  (ui_data.speed_rpm < 5000){
		speed = ui_data.speed_rpm;
	}
    int32_t raw_vals[4] = {
        abs((int)ui_data.power), 
        abs((int)ui_data.pressure_psi / 10), 
        (int)(flow_in * 100.0F), 
        speed
    };
    if (raw_vals[2] < 0) raw_vals[2] = 0;
    if (raw_vals[3] < 0) raw_vals[3] = 0; 
    int32_t max_vals[4] = {5500, 1100, 1100, 5500};

    lv_draw_line_dsc_t line_dsc;
    lv_draw_line_dsc_init(&line_dsc);
    line_dsc.width = 2;

    for (int i = 0; i < 4; i++) {
        int16_t next_y = scale_y(raw_vals[i], max_vals[i]);
        
        if (current_x > 50) { // Не рисуем линию от 0 к первой точке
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

/*static void ui_elong_chart_handler_(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_PRESSED) {
		current_x = 800;
		btn_event_handler(Touch_Elong);	
	}
}*/

static void ui_elong_chart_handler(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_PRESSED) {
        // 1. Сброс состояния
        current_x = 50; // Начинаем с отступа для осей
        is_running = true;

        // 2. Очистка холста перед новым циклом
        lv_canvas_fill_bg(canvas, lv_color_hex(0x1A1A1A), LV_OPA_COVER);
        draw_canvas_grid(canvas);
        draw_canvas_axes(canvas);

        // 3. Запуск/Возобновление таймера
        if(canvas_timer) {
            lv_timer_resume(canvas_timer);
        }

        // Ваш существующий вызов
        btn_event_handler(Touch_Elong); 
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

void ui_Charts_screen_init(lv_event_t *e) {
    //current_x = 800; // Extra value!!!
    line_colors[0] = lv_palette_main(LV_PALETTE_RED);
    line_colors[1] = lv_palette_main(LV_PALETTE_BLUE);
    line_colors[2] = lv_palette_main(LV_PALETTE_YELLOW);
    line_colors[3] = lv_palette_main(LV_PALETTE_GREEN);

    ui_Charts_screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(ui_Charts_screen, lv_color_black(), 0);

    /*// Выделение буфера в RAM (или PSRAM если доступно)
    canvas_buffer = (lv_color_t *)malloc(CHART_WIDTH * CHART_HEIGHT * sizeof(lv_color_t));
    
    if (canvas_buffer == NULL) {
        ESP_LOGE(TAG, "Malloc failed!");
        return;
    }*/
    
    // Выделение памяти в PSRAM
    if (canvas_buffer == NULL) {
        canvas_buffer = (lv_color_t *)heap_caps_malloc(CHART_WIDTH * CHART_HEIGHT * sizeof(lv_color_t), MALLOC_CAP_SPIRAM);
    }
    
    if (canvas_buffer == NULL) {
        ESP_LOGE(TAG, "PSRAM Malloc failed! Not enough memory.");
        return;
    }

    canvas = lv_canvas_create(ui_Charts_screen);
    lv_canvas_set_buffer(canvas, canvas_buffer, CHART_WIDTH, CHART_HEIGHT, LV_IMG_CF_TRUE_COLOR);
    lv_obj_center(canvas);
    lv_canvas_fill_bg(canvas, lv_color_hex(0x1A1A1A), LV_OPA_COVER);
    draw_canvas_axes(canvas);
    
        // Легенда
    lv_obj_t *legend = lv_obj_create(ui_Charts_screen);
    lv_obj_set_size(legend, LV_SIZE_CONTENT, 45);
    lv_obj_align(legend, LV_ALIGN_TOP_MID, 0, 10);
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

    // Кнопка BACK (упрощенная)
    lv_obj_t *btn = lv_btn_create(ui_Charts_screen);
    lv_obj_set_size(btn, 100, 40);
    lv_obj_align(btn, LV_ALIGN_TOP_LEFT, 10, 10);
    lv_obj_add_event_cb(btn, ui_go_home_handler, LV_EVENT_PRESSED, NULL);
    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text(lbl, "BACK");
    lv_obj_center(lbl);

    // Кнопка Elong (упрощенная)
    lv_obj_t *btn_elong = lv_btn_create(ui_Charts_screen);
    lv_obj_set_size(btn_elong, 100, 40);
    lv_obj_align(btn_elong, LV_ALIGN_TOP_RIGHT, -10, 10);
    lv_obj_add_event_cb(btn_elong, ui_elong_chart_handler, LV_EVENT_PRESSED, NULL);
    lv_obj_t *lbl_elong = lv_label_create(btn_elong);
    lv_label_set_text(lbl_elong, "ELONG");
    lv_obj_center(lbl_elong);
    
    canvas_timer = lv_timer_create(draw_next_step, UPDATE_PERIOD_MS, NULL);
    lv_scr_load_anim(ui_Charts_screen, LV_SCR_LOAD_ANIM_NONE, 0, 0, false);
}