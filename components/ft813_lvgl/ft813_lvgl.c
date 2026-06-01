/*
 * ft813_lvgl.c
 *
 *  Created on: 1 июн. 2026 г.
 *      Author: dimer
 */
#include "ft813_lvgl.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "esp_heap_caps.h"
#include "esp_log.h"

static const char *TAG = "FT813_LVGL";

// Конфигурация пинов (подставьте свои значения)
#define PIN_NUM_MISO 12
#define PIN_NUM_MOSI 11
#define PIN_NUM_CLK  13
#define PIN_NUM_CS   10
#define PIN_NUM_PD   8

// Размер буфера: 800 пикселей в ширину на 20 строк в высоту (Выделяем из внутренней RAM)
#define DISP_BUF_LINES  20
#define DISP_BUF_SIZE   (800 * DISP_BUF_LINES)

static spi_device_handle_t spi_handle;

// Отправка команды записи в ОЗУ графического чипа FT813 (RAM_G начинается с 0x000000)
static void ft813_start_mem_write(uint32_t address) {
    uint8_t cmd[3];
    cmd[0] = (uint8_t)((address >> 16) & 0x3F) | 0x80; // Бит 7=1, Бит 6=0 для записи памяти
    cmd[1] = (uint8_t)(address >> 8);
    cmd[2] = (uint8_t)(address);

    spi_transaction_t t = {
        .length = 24,
        .tx_buffer = cmd,
        .flags = SPI_TRANS_CS_KEEP_ACTIVE // Оставляем CS активным для последующей передачи пикселей
    };
    spi_device_polling_transmit(spi_handle, &t);
}

// Функция отправки пикселей из LVGL в FT813
static void ft813_lvgl_flush_cb(lv_disp_drv_t *disp_drv, const lv_area_t *area, lv_color_t *color_p) {
    int32_t width = lv_area_get_width(area);
    int32_t height = lv_area_get_height(area);
    uint32_t num_pixels = width * height;

    // Вычисляем смещение в байтах в памяти RAM_G чипа FT813 
    // Предполагается цветовой режим RGB565 (2 байта на пиксель)
    uint32_t ft813_addr = ((area->y1 * 800) + area->x1) * 2;

    // Шаг 1: Говорим чипу FT813, куда мы хотим записать массив пикселей
    ft813_start_mem_write(ft813_addr);

    // Шаг 2: Передаем пиксели из буфера LVGL через SPI DMA
    spi_transaction_t t = {
        .length = num_pixels * 2 * 8, // Размер в битах
        .tx_buffer = color_p,
    };
    // Используем высокоскоростную передачу очереди DMA
    spi_device_transmit(spi_handle, &t); 

    // Сигнализируем LVGL, что буфер успешно сброшен на экран
    lv_disp_flush_ready(disp_drv);
}

lv_disp_t *ft813_lvgl_init(void) {
    ESP_LOGI(TAG, "Initializing FT813 driver...");

    // [Здесь должен быть ваш код инициализации GPIO /PD и подачи Host Commands для FT813 из шага 3 первого ответа]
    // ...
    
    // Инициализация SPI с включенным DMA (MALLOC_CAP_DMA)
    spi_bus_config_t buscfg = {
        .miso_io_num = PIN_NUM_MISO,
        .mosi_io_num = PIN_NUM_MOSI,
        .sclk_io_num = PIN_NUM_CLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = DISP_BUF_SIZE * 2
    };
    spi_device_interface_config_t devcfg = {
        .clock_speed_hz = 30 * 1000 * 1000, // Высокая скорость 30 МГц
        .mode = 0,
        .spics_io_num = PIN_NUM_CS,
        .queue_size = 2,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &buscfg, SPI_DMA_CH_AUTO));
    ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &devcfg, &spi_handle));

    // Настройка регистров геометрии FT813 (800x480)
    // ... Вызовы функций настройки геометрии (REG_HSIZE, REG_VSIZE и т.д.)

    // ВЫДЕЛЕНИЕ ПАМЯТИ: Выделяем буфер под LVGL строго во внутренней памяти под DMA
    // Его размер всего 32 Килобайта (800 * 20 * 2 байта), что экономит RAM для Wi-Fi/BLE
    lv_color_t *buf1 = heap_caps_malloc(DISP_BUF_SIZE * sizeof(lv_color_t), MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    assert(buf1 != NULL);

    // Статическая структура конфигурации драйвера дисплея для LVGL
    static lv_disp_draw_buf_t draw_buf;
    lv_disp_draw_buf_init(&draw_buf, buf1, NULL, DISP_BUF_SIZE);

    static lv_disp_drv_t disp_drv;
    lv_disp_drv_init(&disp_drv);
    disp_drv.hor_res = 800;
    disp_drv.ver_res = 480;
    disp_drv.flush_cb = ft813_lvgl_flush_cb;
    disp_drv.draw_buf = &draw_buf;

    // Регистрация этого дисплея в системе мульти-дисплеев LVGL
    return lv_disp_drv_register(&disp_drv);
}

//#include "lvgl.h"
//#include "ft813_lvgl.h"
// #include "my_other_spi_display.h" // Подключение заголовка второго дисплея

void guiTask(void *pvParameter) {
    // Инициализация ядра LVGL
    lv_init();

    // 1. Инициализация дисплея NHD-7.0 (FT813)
    lv_disp_t *nhd_display = ft813_lvgl_init();

    // 2. Инициализация второго дисплея (например, маленького служебного OLED/SPI)
    // lv_disp_t *small_display = small_display_init();

    // === КАК РАБОТАТЬ С МУЛЬТИ-ДИСПЛЕЯМИ В LVGL ===
    
    // Создаем интерфейс для 7-дюймового экрана NHD
    lv_disp_set_default(nhd_display); // Переключаем контекст на NHD
    lv_obj_t *scr1 = lv_obj_create(NULL); // Создает экран для nhd_display
    lv_obj_t *label1 = lv_label_create(scr1);
    lv_label_set_text(label1, "Hello on 7-inch NHD Screen!");
    lv_scr_load(scr1);

    // Создаем интерфейс для второго экрана (если нужно)
    // lv_disp_set_default(small_display); 
    // lv_obj_t *scr2 = lv_obj_create(NULL); // Создает экран для small_display
    // ...

    // Бесконечный цикл обработки LVGL и задач Wi-Fi/BLE
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(10));
        lv_timer_handler(); // Обрабатывает отрисовку всех дисплеев
    }
}



