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
#include "freertos/task.h"

static const char *TAG = "FT813_LVGL";

#define PIN_NUM_MISO 12
#define PIN_NUM_MOSI 11
#define PIN_NUM_CLK  13
#define PIN_NUM_CS   10
#define PIN_NUM_PD   8

// 20 строк * 800 * 2 байта = 32000 байт — вписывается в лимит DMA (32764 байт)
#define DISP_BUF_LINES  20
#define DISP_BUF_SIZE   (800 * DISP_BUF_LINES)

static spi_device_handle_t spi_handle;

// ============================================================
// SPI-примитивы БЕЗ acquire/release внутри —
// вызывающий код сам владеет шиной.
// ============================================================

static void _spi_write(uint32_t address, const uint8_t *data, size_t len) {
    uint8_t cmd[3];
    cmd[0] = (uint8_t)(((address >> 16) & 0x3F) | 0x80);
    cmd[1] = (uint8_t)(address >> 8);
    cmd[2] = (uint8_t)(address);

    spi_transaction_t t_cmd = {
        .length    = 24,
        .tx_buffer = cmd,
        .flags     = SPI_TRANS_CS_KEEP_ACTIVE
    };
    spi_device_polling_transmit(spi_handle, &t_cmd);

    spi_transaction_t t_data = {
        .length    = len * 8,
        .tx_buffer = data,
    };
    spi_device_polling_transmit(spi_handle, &t_data);
}

static void _spi_read(uint32_t address, uint8_t *rx, size_t rx_len) {
    size_t total = 3 + 1 + rx_len;
    uint8_t tx[total];
    uint8_t rxbuf[total];
    for (size_t i = 0; i < total; i++) { tx[i] = 0; rxbuf[i] = 0; }
    tx[0] = (uint8_t)((address >> 16) & 0x3F);
    tx[1] = (uint8_t)(address >> 8);
    tx[2] = (uint8_t)(address);

    spi_transaction_t t = {
        .length    = total * 8,
        .tx_buffer = tx,
        .rx_buffer = rxbuf,
    };
    spi_device_polling_transmit(spi_handle, &t);
    for (size_t i = 0; i < rx_len; i++) rx[i] = rxbuf[4 + i];
}

// ============================================================
// Примитивы с acquire/release — для инициализации и touch_cb
// ============================================================

static void ft813_mem_write8(uint32_t address, uint8_t value) {
    spi_device_acquire_bus(spi_handle, portMAX_DELAY);
    _spi_write(address, &value, 1);
    spi_device_release_bus(spi_handle);
}

static void ft813_mem_write16(uint32_t address, uint16_t value) {
    uint8_t d[2] = { (uint8_t)(value & 0xFF), (uint8_t)(value >> 8) };
    spi_device_acquire_bus(spi_handle, portMAX_DELAY);
    _spi_write(address, d, 2);
    spi_device_release_bus(spi_handle);
}

static void ft813_mem_write32(uint32_t address, uint32_t value) {
    uint8_t d[4] = {
        (uint8_t)( value        & 0xFF),
        (uint8_t)((value >>  8) & 0xFF),
        (uint8_t)((value >> 16) & 0xFF),
        (uint8_t)((value >> 24) & 0xFF)
    };
    spi_device_acquire_bus(spi_handle, portMAX_DELAY);
    _spi_write(address, d, 4);
    spi_device_release_bus(spi_handle);
}

static uint8_t ft813_mem_read8(uint32_t address) {
    uint8_t rx[1] = {0};
    spi_device_acquire_bus(spi_handle, portMAX_DELAY);
    _spi_read(address, rx, 1);
    spi_device_release_bus(spi_handle);
    return rx[0];
}

static uint32_t ft813_mem_read32(uint32_t address) {
    uint8_t rx[4] = {0};
    spi_device_acquire_bus(spi_handle, portMAX_DELAY);
    _spi_read(address, rx, 4);
    spi_device_release_bus(spi_handle);
    return ((uint32_t)rx[3] << 24) | ((uint32_t)rx[2] << 16) |
           ((uint32_t)rx[1] <<  8) |  (uint32_t)rx[0];
}

// ============================================================
// Flush callback
//
// Пиксели пишем напрямую в RAM_G.
// Display List пишем напрямую в RAM_DL и переключаем REG_DLSWAP.
// BITMAP_LAYOUT_H и BITMAP_SIZE_H обязательны:
//   stride=1600 > 1023 (10-битное поле), w=800 > 511 (9-битное поле).
// ============================================================
static void ft813_lvgl_flush_cb(lv_disp_drv_t *disp_drv, const lv_area_t *area, lv_color_t *color_p) {
    int32_t  width      = lv_area_get_width(area);
    int32_t  height     = lv_area_get_height(area);
    
    spi_device_acquire_bus(spi_handle, portMAX_DELAY);

    // ШАГ 1: Копируем пиксели в RAM_G ПОСТРОЧНО
    // Это гарантирует, что шаг (stride) между строками в памяти RAM_G всегда равен 800 пикселям (1600 байт)
    uint32_t bytes_per_line = width * 2;
    for (int32_t y = 0; y < height; y++) {
        // Вычисляем адрес начала конкретной строки на экране
        uint32_t line_ram_g_addr = (((area->y1 + y) * 800) + area->x1) * 2;
        // Указатель на начало этой строки в буфере LVGL
        const uint8_t *line_src = (const uint8_t *)(color_p + (y * width));
        
        _spi_write(line_ram_g_addr, line_src, bytes_per_line);
    }

    // Шаг 2: Ваш оригинальный неизмененный Display List напрямую в RAM_DL
    if (lv_disp_flush_is_last(disp_drv)) {
        static const uint8_t dl_buf[] = {
            0x00,0x00,0x00,0x02,  // CLEAR_COLOR_RGB(0,0,0)
            0x07,0x00,0x00,0x26,  // CLEAR(1,1,1)
            0x00,0x00,0x00,0x05,  // BITMAP_HANDLE(0)
            0x00,0x00,0x00,0x01,  // BITMAP_SOURCE(0)
            0xE0,0x81,0x3C,0x07,  // BITMAP_LAYOUT(RGB565, stride=1600, h=480)
            0x04,0x00,0x00,0x28,  // BITMAP_LAYOUT_H(stride_hi=1, h_hi=0)
            0xE0,0x41,0x02,0x08,  // BITMAP_SIZE(NEAREST,BORDER,BORDER, w=800, h=480)
            0x04,0x00,0x00,0x29,  // BITMAP_SIZE_H(w_hi=1, h_hi=0)
            0x01,0x00,0x00,0x1F,  // BEGIN(BITMAPS)
            0x00,0x00,0x00,0x80,  // VERTEX2II(0,0,0,0)
            0x00,0x00,0x00,0x21,  // END
            0x00,0x00,0x00,0x00,  // DISPLAY
        };
        _spi_write(0x300000UL, dl_buf, sizeof(dl_buf));
        uint8_t swap[4] = {0x02,0x00,0x00,0x00};
        _spi_write(REG_DLSWAP, swap, 4);
    }

    spi_device_release_bus(spi_handle);
    lv_disp_flush_ready(disp_drv);
}


// ============================================================
// Touch callback
// ============================================================
// Замените адрес на емкостный регистр тача FT813
#define REG_CTOUCH_TOUCH0_XY  0x302114UL

static void ft813_touch_read_cb(lv_indev_drv_t *indev_drv, lv_indev_data_t *data) {
    static int16_t last_x = 0;
    static int16_t last_y = 0;

    // Читаем 32-битное значение из регистра емкостного тачскрина
    uint32_t touch_xy = ft813_mem_read32(REG_CTOUCH_TOUCH0_XY);

    // Если касания нет, регистр возвращает ровно 0x80008000
    if (touch_xy == 0x80008000UL) {
        data->state   = LV_INDEV_STATE_REL;
        data->point.x = last_x;
        data->point.y = last_y;
    } else {
        // В емкостном регистре FT813: 
        // Младшие 16 бит [15:0]  = X
        // Старшие 16 бит [31:16] = Y
        int16_t x = (int16_t)(touch_xy & 0xFFFF);
        int16_t y = (int16_t)((touch_xy >> 16) & 0xFFFF);

        // Защита от случайных вылетов за границы экрана 800х480
        if (x >= 0 && x < 800 && y >= 0 && y < 480) {
            last_x = x;
            last_y = y;
        }

        data->state   = LV_INDEV_STATE_PR;
        data->point.x = last_x;
        data->point.y = last_y;
    }
}


// ============================================================
// Инициализация
// ============================================================
#define EVE_CLKEXT 0x44
#define EVE_ACTIVE 0x00

static void ft813_host_command(uint8_t command, uint8_t param) {
    uint8_t pkt[3] = { command, param, 0x00 };
    spi_transaction_t t = { .length = 24, .tx_buffer = pkt };
    spi_device_acquire_bus(spi_handle, portMAX_DELAY);
    spi_device_polling_transmit(spi_handle, &t);
    spi_device_release_bus(spi_handle);
}

void ft813_init_hardware(void) {
    gpio_config_t io_conf = {
        .intr_type    = GPIO_INTR_DISABLE,
        .mode         = GPIO_MODE_OUTPUT,
        .pin_bit_mask = (1ULL << PIN_NUM_PD),
    };
    gpio_config(&io_conf);

    spi_bus_config_t buscfg = {
        .miso_io_num     = PIN_NUM_MISO,
        .mosi_io_num     = PIN_NUM_MOSI,
        .sclk_io_num     = PIN_NUM_CLK,
        .quadwp_io_num   = -1,
        .quadhd_io_num   = -1,
        .max_transfer_sz = DISP_BUF_SIZE * 2 + 8  // полоса 32КБ + SPI заголовок
    };
    spi_device_interface_config_t devcfg = {
        .clock_speed_hz = 30 * 1000 * 1000,
        .mode           = 0,
        .spics_io_num   = PIN_NUM_CS,
        .queue_size     = 1,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI3_HOST, &buscfg, SPI_DMA_CH_AUTO));
    ESP_ERROR_CHECK(spi_bus_add_device(SPI3_HOST, &devcfg, &spi_handle));

    ESP_LOGI(TAG, "Hardware reset FT813...");
    gpio_set_level(PIN_NUM_PD, 0);
    vTaskDelay(pdMS_TO_TICKS(20));
    gpio_set_level(PIN_NUM_PD, 1);
    vTaskDelay(pdMS_TO_TICKS(20));

    ft813_host_command(EVE_CLKEXT, 0);
    ft813_host_command(EVE_ACTIVE, 0);
    vTaskDelay(pdMS_TO_TICKS(300));

    // Ожидание REG_ID == 0x7C
    {
        uint8_t reg_id = 0;
        uint16_t timeout = 0;
        while (reg_id != 0x7C) {
            vTaskDelay(pdMS_TO_TICKS(1));
            reg_id = ft813_mem_read8(REG_ID);
            if (++timeout > 400) {
                ESP_LOGE(TAG, "FT813 FAIL: REG_ID=0x%02X", reg_id);
                return;
            }
        }
        ESP_LOGI(TAG, "FT813 OK: REG_ID=0x7C (after %d ms)", timeout);
    }

    // Ожидание REG_CPURESET == 0, для capacitive touch — принудительный сброс
    {
        uint16_t timeout = 0;
        while ((ft813_mem_read8(REG_CPURESET) & 0x03) != 0x00) {
            vTaskDelay(pdMS_TO_TICKS(1));
            if (++timeout > 50) {
                ft813_mem_write8(REG_CPURESET, 0x00);
                vTaskDelay(pdMS_TO_TICKS(56));
                break;
            }
        }
        ESP_LOGI(TAG, "REG_CPURESET=0x%02X", ft813_mem_read8(REG_CPURESET));
    }
}

lv_disp_t *ft813_lvgl_init(void) {
    ESP_LOGI(TAG, "Initializing FT813 LVGL driver...");

    ft813_init_hardware();

    // Тайминги NHD-7.0-800480FT-CSXP-CTP
    ft813_mem_write16(REG_HSIZE,   800);
    ft813_mem_write16(REG_HCYCLE,  928);
    ft813_mem_write16(REG_HOFFSET, 88);
    ft813_mem_write16(REG_HSYNC0,  0);
    ft813_mem_write16(REG_HSYNC1,  48);
    ft813_mem_write16(REG_VSIZE,   480);
    ft813_mem_write16(REG_VCYCLE,  525);
    ft813_mem_write16(REG_VOFFSET, 32);
    ft813_mem_write16(REG_VSYNC0,  0);
    ft813_mem_write16(REG_VSYNC1,  3);
    ft813_mem_write8(REG_SWIZZLE,  0);
    ft813_mem_write8(REG_PCLK_POL, 1);
    ft813_mem_write8(REG_CSPREAD,  1);

    ft813_mem_write8(REG_PWM_DUTY, 0); // подсветка выключена до готовности DL

    // Touch: непрерывный режим
    //ft813_mem_write8(REG_TOUCH_MODE, 3);
    //ft813_mem_write16(REG_TOUCH_RZTHRESH, 1200);
	    // Настройка режима тача
    ft813_mem_write8(REG_TOUCH_MODE, 3);
    ft813_mem_write16(REG_TOUCH_RZTHRESH, 1200);

    // Инициализация емкостного сопроцессора (ОБЯЗАТЕЛЬНО для NHD-7.0-...-CTP)
    ft813_mem_write8(REG_CPURESET, 2);       // Переводим touch-движок в сброс
    ft813_mem_write8(REG_TM_WREPRESET, 1);   // Сброс CTP-модуля
    vTaskDelay(pdMS_TO_TICKS(100));
    ft813_mem_write8(REG_CPURESET, 0);       // Запускаем обратно
    vTaskDelay(pdMS_TO_TICKS(100));          // Ждем стабилизации шины I2C



    // Аудио: заглушить
    ft813_mem_write8(REG_VOL_PB,    0x00);
    ft813_mem_write8(REG_VOL_SOUND, 0x00);
    ft813_mem_write16(REG_SOUND,    0x6000);

    // Минимальный Display List до включения PCLK
    ft813_mem_write32(0x300000,     0x02000000UL); // CLEAR_COLOR_RGB(0,0,0)
    ft813_mem_write32(0x300000 + 4, 0x26000007UL); // CLEAR(1,1,1)
    ft813_mem_write32(0x300000 + 8, 0x00000000UL); // DISPLAY
    ft813_mem_write32(REG_DLSWAP,     2);             // REG_DLSWAP = DLSWAP_FRAME

    // GPIO7 = DISP: включает матрицу TFT
    ft813_mem_write8(REG_GPIO, 0x80);

    // Запуск тактирования панели
    ft813_mem_write8(REG_PCLK, 2); // 60 МГц / 2 = 30 МГц

    // Подсветка
    ft813_mem_write8(REG_PWM_DUTY, 0x58);

    ESP_LOGI(TAG, "Display configured, backlight ON");

    // Буфер полосами по 20 строк (32 КБ) в PSRAM.
    // ESP32-S3 OPI PSRAM поддерживает SPI DMA напрямую — экономим внутреннюю RAM.
    lv_color_t *buf1 = heap_caps_malloc(DISP_BUF_SIZE * sizeof(lv_color_t), MALLOC_CAP_SPIRAM);
    lv_color_t *buf2 = heap_caps_malloc(DISP_BUF_SIZE * sizeof(lv_color_t), MALLOC_CAP_SPIRAM);
    assert(buf1 != NULL && buf2 != NULL);
    ESP_LOGI(TAG, "LVGL buf PSRAM: buf1=%p buf2=%p (2x%d bytes)", buf1, buf2,
             (int)(DISP_BUF_SIZE * sizeof(lv_color_t)));

    static lv_disp_draw_buf_t draw_buf;
    lv_disp_draw_buf_init(&draw_buf, buf1, buf2, DISP_BUF_SIZE);

    static lv_disp_drv_t disp_drv;
    lv_disp_drv_init(&disp_drv);
    disp_drv.hor_res  = 800;
    disp_drv.ver_res  = 480;
    disp_drv.flush_cb = ft813_lvgl_flush_cb;
    disp_drv.draw_buf = &draw_buf;

    // Дисплей регистрируется ПЕРВЫМ — indev должен быть привязан к активному дисплею
    lv_disp_t *disp = lv_disp_drv_register(&disp_drv);

    // Тачскрин регистрируется ПОСЛЕ дисплея
    static lv_indev_drv_t indev_drv;
    lv_indev_drv_init(&indev_drv);
    indev_drv.type    = LV_INDEV_TYPE_POINTER;
    indev_drv.read_cb = ft813_touch_read_cb;
    lv_indev_drv_register(&indev_drv);

    return disp;
}