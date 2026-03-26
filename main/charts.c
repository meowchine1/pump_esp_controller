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

#include "lvgl.h"
#include <stdlib.h>

/* --- Конфигурация --- */
#define CHART_POINTS 800 // 20 секунд при 40 Гц (или 200 сек при 4 Гц)
#define UPDATE_PERIOD_MS 250 // 4 раза в секунду (измените на 25 для 40 Гц)
#define CHART_WIDTH 700
#define CHART_HEIGHT 400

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
	out_values[0] = rand() % 100;
	out_values[1] = rand() % 80 + 10;
	out_values[2] = rand() % 60 + 20;
	out_values[3] = rand() % 40 + 30;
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
		lv_scr_load_anim(ui_Home_screen, LV_SCR_LOAD_ANIM_FADE_ON, 300, 0,
						 true);

		// 3. Обнуляем указатели
		main_chart = NULL;
		ui_Charts_screen = NULL;
	}
}

/**
 * ГЛАВНАЯ ФУНКЦИЯ: Создание экрана графиков
 */
void ui_Charts_init(void) {
	// 1. Создаем объект экрана
	ui_Charts_screen = lv_obj_create(NULL);

	// 2. Создаем график
	main_chart = lv_chart_create(ui_Charts_screen);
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

	// 6. Запуск таймера обновления
	chart_timer = lv_timer_create(chart_update_cb, UPDATE_PERIOD_MS, NULL);

	// 7. Анимация перехода на новый экран
	lv_scr_load_anim(ui_Charts_screen, LV_SCR_LOAD_ANIM_FADE_ON, 300, 0, false);
}
