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

#define CONFIG_PROJECT_USE_NHD_FT813 1

// Конфигурация пинов (подставьте свои значения)
#define PIN_NUM_MISO 12
#define PIN_NUM_MOSI 11
#define PIN_NUM_CLK  13
#define PIN_NUM_CS   10
#define PIN_NUM_PD   8

// Размер буфера: 800 пикселей в ширину на 20 строк в высоту (Выделяем из внутренней RAM)
#define DISP_BUF_LINES  20
#define DISP_BUF_SIZE   (800 * DISP_BUF_LINES)

// Адреса регистров FT813 для работы с тачскрином
#define REG_TOUCH_SCREEN_XY  0x302114 
#define REG_TOUCH_CONFIG     0x302108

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

// Функция чтения 32-битного регистра из FT813 по SPI
static uint32_t ft813_mem_read32(uint32_t address) {
    uint8_t cmd[4];
    // Для чтения: первые два бита адреса должны быть 00
    cmd[0] = (uint8_t)((address >> 16) & 0x3F);
    cmd[1] = (uint8_t)(address >> 8);
    cmd[2] = (uint8_t)(address);
    cmd[3] = 0x00; // Ивент-байт (dummy byte для чтения)

    uint8_t rx_buf[4] = {0};
    
    // Транзакция чтения
    spi_transaction_t t = {
        .length = 32,
        .tx_buffer = cmd,
        .rx_buffer = rx_buf,
        .flags = 0
    };
    
    // Перед чтением нужно кратковременно поднять и опустить CS, 
    // поэтому используем стандартную транзакцию (не сохраняя CS активным)
    spi_device_polling_transmit(spi_handle, &t);

    // Данные возвращаются в формате Little Endian
    return (rx_buf[3] << 24) | (rx_buf[2] << 16) | (rx_buf[1] << 8) | rx_buf[0];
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

// Коллбэк LVGL для опроса тачскрина
static void ft813_touch_read_cb(lv_indev_drv_t *indev_drv, lv_indev_data_t *data) {
    // Читаем упакованный регистр координат XY
    uint32_t touch_xy = ft813_mem_read32(REG_TOUCH_SCREEN_XY);

    // Проверяем, есть ли касание (если касания нет, старшие биты координат равны 1, результат 0x80008000)
    if (touch_xy & 0x80000000) {
        data->state = LV_INDEV_STATE_REL; // Точка отпущена
    } else {
        data->state = LV_INDEV_STATE_PR;  // Нажато
        
        // Извлекаем координаты (16 бит на координату)
        int16_t x = (int16_t)((touch_xy >> 16) & 0xFFFF);
        int16_t y = (int16_t)(touch_xy & 0xFFFF);

        // Передаем координаты в LVGL
        data->point.x = x;
        data->point.y = y;
    }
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
    
        // 4. Регистрация Тачскрина в LVGL
    static lv_indev_drv_t indev_drv;
    lv_indev_drv_init(&indev_drv);
    indev_drv.type = LV_INDEV_TYPE_POINTER;       // Тип устройства — указатель (тачскрин/мышь)
    indev_drv.read_cb = ft813_touch_read_cb;       // Привязываем наш коллбэк чтения
    lv_indev_drv_register(&indev_drv);
}





