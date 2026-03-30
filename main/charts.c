/*
 * charts.c
 *
 *  Created on: 26 мар. 2026 г.
 *      Author: dimer
 
 Ключевые моменты для работы:
Память: Благодаря флагу true в lv_scr_load_anim при возврате домой, LVGL сам
очистит всю память, выделенную под ui_Charts_screen и main_chart.

Таймер: lv_timer_del вызывается ДО смены экрана. Это предотвращает попытку
графического движка обновить график, который уже начал удаляться из памяти.

Масштабируемость: Чтобы увеличить дискретность в 10 раз, просто поменяйте
#define UPDATE_PERIOD_MS на 25. Процессор S3 легко отрисует 800 точек при такой
частоте.

Синхронизация: Если данные приходят из другой задачи (FreeRTOS Task), убедитесь,
что вы используете lv_lock() / lv_unlock() (в IDF 5.x) или mutex вокруг функций
LVGL, чтобы избежать конфликтов при отрисовке.
 */

#include "esp_log.h"
#include "lvgl.h"
#include <stdlib.h>
#include "ui.h"
#include "ui_events.h"
#include "pump_data.h"
extern volatile UiData_t ui_data;

/* --- Конфигурация --- */
#define CHART_POINTS 80 // 20 секунд при 40 Гц (или 200 сек при 4 Гц)
#define UPDATE_PERIOD_MS 250 // 4 раза в секунду (измените на 25 для 40 Гц)
#define CHART_WIDTH 800
#define CHART_HEIGHT 356

static const char *TAG = "Charts";

/* --- Приватные переменные --- */
static lv_obj_t *ui_Charts_screen = NULL;
static lv_obj_t *main_chart = NULL;
static lv_chart_series_t *series[4];
static lv_timer_t *chart_timer = NULL;

/* Внешняя переменная для возврата на главный экран (объявлена в вашем ui.c или
 * main.c) */
extern lv_obj_t *ui_Home_screen;

/**
 * Имитация получения данных.
 * Замените содержимое на чтение из ваших глобальных переменных или сенсоров.
 */
static void get_sensor_data(int32_t *out_values) {
	out_values[0] = ui_data.power / 100;
	out_values[1] = ui_data.pressure_psi / 100;
	out_values[2] = ui_data.flow_in * 10;
	out_values[3] = ui_data.speed_rpm / 100;
}

/**
 * Callback таймера: вызывается каждые UPDATE_PERIOD_MS
 */
static void chart_update_cb(lv_timer_t *t) {
	if (main_chart == NULL)
		return;

	int32_t values[4];
	get_sensor_data(values);

	for (int i = 0; i < 4; i++) {
		lv_chart_set_next_value(main_chart, series[i], values[i]);
	}
}

/**
 * Обработчик кнопки "Назад/Домой"
 */
static void ui_go_home_handler(lv_event_t *e) {
	lv_event_code_t code = lv_event_get_code(e);
	if (code == LV_EVENT_CLICKED) {
		// 1. Сначала удаляем таймер, чтобы он не обратился к удаленному графику
		if (chart_timer != NULL) {
			lv_timer_del(chart_timer);
			chart_timer = NULL;
		}

		// 2. Переходим на домашний экран.
		// Параметр 'true' в конце удалит ui_Charts_screen и все его дочерние
		// объекты (график)
		lv_scr_load_anim(uic_screenPump, LV_SCR_LOAD_ANIM_FADE_ON, 300, 0,
						 true);

		// 3. Обнуляем указатели
		main_chart = NULL;
		ui_Charts_screen = NULL;
	}
}

/**
 * Вспомогательная функция: создаёт один элемент легенды (цветной маркер + текст).
 * parent      — родительский контейнер
 * color       — цвет маркера (совпадает с цветом серии)
 * label_text  — название канала
 */
static void create_legend_item(lv_obj_t *parent, lv_color_t color,
                               const char *label_text) {
    /* Маленький цветной прямоугольник-маркер */
    lv_obj_t *marker = lv_obj_create(parent);
    lv_obj_set_size(marker, 16, 16);
    lv_obj_set_style_bg_color(marker, color, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(marker, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(marker, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(marker, 3, LV_PART_MAIN);
    lv_obj_set_style_pad_all(marker, 0, LV_PART_MAIN);

    /* Текстовая подпись */
    lv_obj_t *lbl = lv_label_create(parent);
    lv_label_set_text(lbl, label_text);
}

/**
 * ГЛАВНАЯ ФУНКЦИЯ: Создание экрана графиков
 */
void create_charts_screen_async(void *arg) {
	ESP_LOGD(TAG, "Charts Screen");

	// 1. Создаем объект экрана
	ui_Charts_screen = lv_obj_create(NULL);
    ESP_LOGD(TAG, "Screen created: %p", ui_Charts_screen);
    if (ui_Charts_screen == NULL) {
        ESP_LOGE(TAG, "Failed to create screen!");
        return;
    }

	// 2. Создаем график
	main_chart = lv_chart_create(ui_Charts_screen);
	ESP_LOGD(TAG, "Chart created: %p", main_chart);
    if (main_chart == NULL) {
        ESP_LOGE(TAG, "Failed to create chart!");
        return;
    }
	lv_obj_set_size(main_chart, CHART_WIDTH, CHART_HEIGHT);
	lv_obj_center(main_chart);

	// Настройка внешнего вида
	lv_chart_set_type(main_chart, LV_CHART_TYPE_LINE);
	lv_chart_set_point_count(main_chart, CHART_POINTS);
	lv_chart_set_update_mode(main_chart, LV_CHART_UPDATE_MODE_SHIFT);

	// Оптимизация производительности: убираем точки, оставляем только линии
	lv_obj_set_style_size(main_chart, 0, LV_PART_INDICATOR);
	lv_obj_set_style_line_width(main_chart, 2, LV_PART_ITEMS);

	// 3. Добавляем 4 линии (серии)
	series[0] = lv_chart_add_series(main_chart, lv_palette_main(LV_PALETTE_RED),
									LV_CHART_AXIS_PRIMARY_Y);
	series[1] = lv_chart_add_series(
		main_chart, lv_palette_main(LV_PALETTE_BLUE), LV_CHART_AXIS_PRIMARY_Y);
	series[2] = lv_chart_add_series(
		main_chart, lv_palette_main(LV_PALETTE_GREEN), LV_CHART_AXIS_PRIMARY_Y);
	series[3] =
		lv_chart_add_series(main_chart, lv_palette_main(LV_PALETTE_ORANGE),
							LV_CHART_AXIS_PRIMARY_Y);

	// 4. Сетка и диапазоны
	lv_chart_set_range(main_chart, LV_CHART_AXIS_PRIMARY_Y, 0, 100);
	lv_chart_set_div_line_count(main_chart, 5, 10);

	// 5. Кнопка возврата
	lv_obj_t *btn_back = lv_btn_create(ui_Charts_screen);
	lv_obj_set_size(btn_back, 100, 50);
	lv_obj_align(btn_back, LV_ALIGN_TOP_LEFT, 10, 10);

	lv_obj_t *label = lv_label_create(btn_back);
	lv_label_set_text(label, "Home");
	lv_obj_center(label);

	lv_obj_add_event_cb(btn_back, ui_go_home_handler, LV_EVENT_CLICKED, NULL);

	// 6. Легенда — горизонтальный flexbox-контейнер правее кнопки «Home»
    //    Элементы: [■ Power] [■ Pressure] [■ Flow] [■ Speed]
    lv_obj_t *legend = lv_obj_create(ui_Charts_screen);

    /* Прозрачный фон, без рамки, без внутренних отступов */
    lv_obj_set_style_bg_opa(legend, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(legend, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(legend, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(legend, 8, LV_PART_MAIN);  /* зазор между колонками */

    /* Горизонтальный flex-layout: маркер и текст чередуются */
    lv_obj_set_layout(legend, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(legend, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(legend, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    /* Высота совпадает с кнопкой, ширина — по содержимому */
    lv_obj_set_height(legend, 50);
    lv_obj_set_width(legend, LV_SIZE_CONTENT);

    /* Позиционируем сразу правее кнопки "Home" (10 + 100 + 10 = 120) */
    lv_obj_align(legend, LV_ALIGN_TOP_LEFT, 120, 10);

    /* Добавляем 4 пары маркер+текст */
    create_legend_item(legend, lv_palette_main(LV_PALETTE_RED),    "Power");
    create_legend_item(legend, lv_palette_main(LV_PALETTE_BLUE),   "Pressure");
    create_legend_item(legend, lv_palette_main(LV_PALETTE_GREEN),  "Flow");
    create_legend_item(legend, lv_palette_main(LV_PALETTE_ORANGE), "Speed");

	// 7. Запуск таймера обновления
	chart_timer = lv_timer_create(chart_update_cb, UPDATE_PERIOD_MS, NULL);

	// 8. Анимация перехода на новый экран
	ESP_LOGI(TAG, "Before lv_scr_load_anim, current screen: %p", lv_scr_act());

    // Попробуй сначала без анимации:
    lv_scr_load(ui_Charts_screen);  // вместо lv_scr_load_anim

    ESP_LOGI(TAG, "After lv_scr_load, active screen: %p", lv_scr_act());
}

void ui_Charts_screen_init(lv_event_t *e) {
	    if (ui_Charts_screen != NULL) {
        ESP_LOGW(TAG, "Already open");
        lv_scr_load_anim(ui_Charts_screen, LV_SCR_LOAD_ANIM_FADE_ON, 300, 0, false);
        return;
    }
    ESP_LOGI(TAG, "init called, scheduling async");
    if (ui_Charts_screen != NULL) {
        ESP_LOGW(TAG, "already exists, skipping");
        return;
    }
    lv_async_call(create_charts_screen_async, NULL);
    ESP_LOGI(TAG, "async scheduled");
}