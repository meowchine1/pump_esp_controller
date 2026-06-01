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

#define DISP_BUF_LINES  20
#define DISP_BUF_SIZE   (800 * DISP_BUF_LINES)

static spi_device_handle_t spi_handle;

// ============================================================
// SPI-примитивы БЕЗ acquire/release внутри —
// вызывающий код сам владеет шиной.
// Это исключает вложенные acquire и зависание в polling_end.
// ============================================================

// Запись данных: 3 байта адреса (бит23=1) + payload, CS держится всё время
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

// Чтение данных: 3 байта адреса (бит23:22=00) + 1 dummy + rx_len байт данных
static void _spi_read(uint32_t address, uint8_t *rx, size_t rx_len) {
    size_t total = 3 + 1 + rx_len; // addr + dummy + data
    uint8_t tx[total];
    uint8_t rxbuf[total];
    for (size_t i = 0; i < total; i++) { tx[i] = 0; rxbuf[i] = 0; }
    tx[0] = (uint8_t)((address >> 16) & 0x3F); // биты 23:22=00 — чтение
    tx[1] = (uint8_t)(address >> 8);
    tx[2] = (uint8_t)(address);
    // tx[3] = 0x00 — dummy, уже 0

    spi_transaction_t t = {
        .length    = total * 8,
        .tx_buffer = tx,
        .rx_buffer = rxbuf,
    };
    spi_device_polling_transmit(spi_handle, &t);
    // данные начинаются с rxbuf[4]
    for (size_t i = 0; i < rx_len; i++) rx[i] = rxbuf[4 + i];
}

// ============================================================
// Публичные примитивы — захватывают шину сами
// Используются только при инициализации и в touch_cb
// (вне flush — там шина держится через acquire одним блоком)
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

// Чтение 8-бит (используется для REG_ID и в touch_cb)
static uint8_t ft813_mem_read8(uint32_t address) {
    uint8_t rx[1] = {0};
    spi_device_acquire_bus(spi_handle, portMAX_DELAY);
    _spi_read(address, rx, 1);
    spi_device_release_bus(spi_handle);
    return rx[0];
}

// Чтение 32-бит (используется в touch_cb и wait_space)
static uint32_t ft813_mem_read32(uint32_t address) {
    uint8_t rx[4] = {0};
    spi_device_acquire_bus(spi_handle, portMAX_DELAY);
    _spi_read(address, rx, 4);
    spi_device_release_bus(spi_handle);
    return ((uint32_t)rx[3] << 24) | ((uint32_t)rx[2] << 16) |
           ((uint32_t)rx[1] <<  8) |  (uint32_t)rx[0];
}

// ============================================================
// Coprocessor FIFO — FT813 использует RAM_CMD (0x308000)
// и регистры REG_CMD_WRITE / REG_CMD_READ.
// REG_CMDB_WRITE (0x302578) — только для BT81x, у FT813 не работает.
//
// Механизм: кольцевой буфер 4096 байт.
// Хост пишет команды начиная с RAM_CMD + cmdOffset,
// затем обновляет REG_CMD_WRITE = cmdOffset.
// Coprocessor читает до REG_CMD_WRITE и обновляет REG_CMD_READ.
// Свободное место = 4096 - ((write - read) & 0xFFF)
// ============================================================

#define RAM_CMD         (0x308000UL)
#define REG_CMD_WRITE   (0x302574UL)  // куда хост записал (хост пишет)
#define REG_CMD_READ    (0x302578UL)  // до куда coprocessor обработал (хост читает)
#define CMD_FIFO_SIZE   (4096U)

static uint16_t cmd_offset = 0; // текущая позиция записи в кольцевом буфере

// Читаем REG_CMD_READ (без acquire — шина уже захвачена)
static uint16_t _read_cmd_read(void) {
    uint8_t rx[2] = {0};
    _spi_read(REG_CMD_READ, rx, 2);
    return (uint16_t)(((uint16_t)rx[1] << 8) | rx[0]);
}

// Обновляем REG_CMD_WRITE чтобы coprocessor начал обработку
static void _cmd_write_flush(void) {
    uint8_t d[2] = { (uint8_t)(cmd_offset & 0xFF), (uint8_t)(cmd_offset >> 8) };
    _spi_write(REG_CMD_WRITE, d, 2);
}

// Свободное место в FIFO (без acquire)
static uint16_t _cmd_space(void) {
    uint16_t rd = _read_cmd_read();
    if (rd == 0xFFF) return 0; // coprocessor fault
    return (uint16_t)(CMD_FIFO_SIZE - 4 - ((cmd_offset - rd) & (CMD_FIFO_SIZE - 1)));
}

// Ожидание свободного места с таймаутом
#define CMD_TIMEOUT_MS 500
static bool _wait_cmd_space(uint16_t need) {
    uint32_t deadline = xTaskGetTickCount() + pdMS_TO_TICKS(CMD_TIMEOUT_MS);
    while (1) {
        uint16_t rd = _read_cmd_read();
        if (rd == 0xFFF) {
            ESP_LOGE(TAG, "Coprocessor FAULT (REG_CMD_READ=0xFFF) — resetting");
            return false;
        }
        uint16_t space = (uint16_t)(CMD_FIFO_SIZE - 4 - ((cmd_offset - rd) & (CMD_FIFO_SIZE - 1)));
        if (space >= need) return true;
        if (xTaskGetTickCount() > deadline) {
            ESP_LOGE(TAG, "CMD FIFO timeout: need=%d space=%d rd=0x%03X wr=0x%03X",
                     need, space, rd, cmd_offset);
            return false;
        }
        taskYIELD();
    }
}

// Запись 32-бит в RAM_CMD и продвижение указателя (без acquire)
static void _cmd_write32(uint32_t word) {
    uint8_t d[4] = {
        (uint8_t)( word        & 0xFF),
        (uint8_t)((word >>  8) & 0xFF),
        (uint8_t)((word >> 16) & 0xFF),
        (uint8_t)((word >> 24) & 0xFF)
    };
    _spi_write(RAM_CMD + cmd_offset, d, 4);
    cmd_offset = (cmd_offset + 4) & (CMD_FIFO_SIZE - 1);
}

// ============================================================
// Display List макросы
// ============================================================
#define CMD_MEMWRITE  0xFFFFFF1AUL
#define CMD_DLSTART   0xFFFFFF00UL
#define CMD_SWAP      0xFFFFFF01UL

#define DL_CLEAR_COLOR_RGB(r,g,b) (0x02000000UL|((uint32_t)(r)<<16)|((uint32_t)(g)<<8)|(b))
#define DL_CLEAR(c,s,t)           (0x26000000UL|((c)<<2)|((s)<<1)|(t))
#define DL_BEGIN(prim)            (0x1F000000UL|(prim))
#define DL_END()                  (0x21000000UL)
#define DL_DISPLAY()              (0x00000000UL)
#define DL_BITMAP_SOURCE(addr)    (0x01000000UL|((addr)&0x00FFFFFFUL))
#define DL_BITMAP_LAYOUT(fmt,stride,h) \
    (0x07000000UL|((uint32_t)(fmt)<<19)|((uint32_t)((stride)&0x3FF)<<9)|((h)&0x1FF))
#define DL_BITMAP_SIZE(filt,wx,wy,w,h) \
    (0x08000000UL|((uint32_t)(filt)<<20)|((uint32_t)(wx)<<19)|((uint32_t)(wy)<<18)|\
     ((uint32_t)((w)&0x1FF)<<9)|((h)&0x1FF))
#define DL_VERTEX2II(x,y,h,c) \
    (0x80000000UL|((uint32_t)((x)&0x1FF)<<21)|((uint32_t)((y)&0x1FF)<<12)|\
     ((uint32_t)(h)<<7)|((c)&0x7F))
#define BITMAPS  1U
#define RGB565   7U
#define NEAREST  0U
#define BORDER   0U

// ============================================================
// Flush callback
//
// Пиксели пишем НАПРЯМУЮ в RAM_G через SPI (не через coprocessor).
// RAM_CMD буфер всего 4096 байт — пиксели (32 КБ) туда не влезают.
// Display List отправляем через RAM_CMD только на последнем flush.
//
// Оригинальный lvgl_esp32_drivers (FT81x.c) делал именно так:
// EVE_memWrite_buffer() → прямая запись в RAM_G по SPI-адресу,
// затем TFT_bitmap_display() → Display List через coprocessor.
// ============================================================
static void ft813_lvgl_flush_cb(lv_disp_drv_t *disp_drv, const lv_area_t *area, lv_color_t *color_p) {
    int32_t  width      = lv_area_get_width(area);
    int32_t  height     = lv_area_get_height(area);
    uint32_t byte_len   = (uint32_t)(width * height) * 2; // RGB565
    uint32_t ram_g_addr = ((area->y1 * 800) + area->x1) * 2;

    spi_device_acquire_bus(spi_handle, portMAX_DELAY);

    // --- Шаг 1: пиксели напрямую в RAM_G по SPI ---
    _spi_write(ram_g_addr, (const uint8_t *)color_p, byte_len);

    // --- Шаг 2: Display List через coprocessor — только на последнем flush ---
    if (lv_disp_flush_is_last(disp_drv)) {
        // Ждём готовности coprocessor
        if (_wait_cmd_space(48)) { // 12 команд * 4 байта
            _cmd_write32(CMD_DLSTART);
            _cmd_write32(DL_CLEAR_COLOR_RGB(0, 0, 0));
            _cmd_write32(DL_CLEAR(1, 1, 1));
            _cmd_write32(DL_BITMAP_SOURCE(0));
            _cmd_write32(DL_BITMAP_LAYOUT(RGB565, 800 * 2, 480));
            _cmd_write32(DL_BITMAP_SIZE(NEAREST, BORDER, BORDER, 800, 480));
            _cmd_write32(DL_BEGIN(BITMAPS));
            _cmd_write32(DL_VERTEX2II(0, 0, 0, 0));
            _cmd_write32(DL_END());
            _cmd_write32(DL_DISPLAY());
            _cmd_write32(CMD_SWAP);
            // Запускаем coprocessor
            _cmd_write_flush();
        }
    }

    spi_device_release_bus(spi_handle);
    lv_disp_flush_ready(disp_drv);
}

// ============================================================
// Touch callback
// ============================================================
static void ft813_touch_read_cb(lv_indev_drv_t *indev_drv, lv_indev_data_t *data) {
    uint32_t touch_xy = ft813_mem_read32(REG_TOUCH_SCREEN_XY);
    if (touch_xy & 0x80000000) {
        data->state = LV_INDEV_STATE_REL;
    } else {
        data->state   = LV_INDEV_STATE_PR;
        data->point.x = (int16_t)((touch_xy >> 16) & 0x7FFF);
        data->point.y = (int16_t)(touch_xy & 0x7FFF);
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
    // GPIO /PD
    gpio_config_t io_conf = {
        .intr_type    = GPIO_INTR_DISABLE,
        .mode         = GPIO_MODE_OUTPUT,
        .pin_bit_mask = (1ULL << PIN_NUM_PD),
    };
    gpio_config(&io_conf);

    // SPI (одна инициализация, max_transfer_sz под полный буфер flush)
    spi_bus_config_t buscfg = {
        .miso_io_num     = PIN_NUM_MISO,
        .mosi_io_num     = PIN_NUM_MOSI,
        .sclk_io_num     = PIN_NUM_CLK,
        .quadwp_io_num   = -1,
        .quadhd_io_num   = -1,
        .max_transfer_sz = DISP_BUF_SIZE * 2
    };
    spi_device_interface_config_t devcfg = {
        .clock_speed_hz = 10 * 1000 * 1000, // 10 МГц на инициализацию
        .mode           = 0,
        .spics_io_num   = PIN_NUM_CS,
        .queue_size     = 1,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI3_HOST, &buscfg, SPI_DMA_CH_AUTO));
    ESP_ERROR_CHECK(spi_bus_add_device(SPI3_HOST, &devcfg, &spi_handle));

    // Аппаратный сброс /PD
    ESP_LOGI(TAG, "Hardware reset FT813...");
    gpio_set_level(PIN_NUM_PD, 0);
    vTaskDelay(pdMS_TO_TICKS(20));
    gpio_set_level(PIN_NUM_PD, 1);
    vTaskDelay(pdMS_TO_TICKS(20));

    // Host Commands
    ft813_host_command(EVE_CLKEXT, 0);  // внешний кварц
    ft813_host_command(EVE_ACTIVE, 0);  // выход из sleep
    vTaskDelay(pdMS_TO_TICKS(300));     // чип поднимается ~300 мс

    // Ожидание REG_ID == 0x7C (с таймаутом как в оригинальном EVE_commands.c)
    {
        uint8_t reg_id = 0;
        uint16_t timeout = 0;
        while (reg_id != 0x7C) {
            vTaskDelay(pdMS_TO_TICKS(1));
            reg_id = ft813_mem_read8(REG_ID);
            if (++timeout > 400) {
                ESP_LOGE(TAG, "FT813 FAIL: REG_ID=0x%02X (expected 0x7C). Check SPI wiring/power.", reg_id);
                return;
            }
        }
        ESP_LOGI(TAG, "FT813 OK: REG_ID=0x7C (after %d ms)", timeout);
    }

    // Ожидание полного выхода из ресета: REG_CPURESET bits[1:0] == 0
    // (coprocessor и touch controller готовы)
    {
        uint16_t timeout = 0;
        while ((ft813_mem_read8(REG_CPURESET) & 0x03) != 0x00) {
            vTaskDelay(pdMS_TO_TICKS(1));
            if (++timeout > 50) {
                ESP_LOGE(TAG, "FT813: REG_CPURESET timeout");
                break;
            }
        }
    }
}

lv_disp_t *ft813_lvgl_init(void) {
    ESP_LOGI(TAG, "Initializing FT813 LVGL driver...");

    ft813_init_hardware();

    // Тайминги NHD-7.0-800480FT-CSXP-CTP (из EVE_NHD_70 конфига lvgl_esp32_drivers)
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
    // REG_PCLK = 0 по умолчанию после сброса — не трогаем до готовности DL

    // Подсветка выключена на время инициализации
    ft813_mem_write8(REG_PWM_DUTY, 0);

    // Touch: непрерывный режим (как в оригинале)
    ft813_mem_write8(REG_TOUCH_MODE, 3);       // TMODE_CONTINUOUS = 3
    ft813_mem_write16(REG_TOUCH_RZTHRESH, 1200); // порог ложных касаний

    // Аудио: глушим (как в оригинале)
    ft813_mem_write8(REG_VOL_PB,    0x00);
    ft813_mem_write8(REG_VOL_SOUND, 0x00);
    ft813_mem_write16(REG_SOUND,    0x6000);

    // Минимальный Display List в RAM_DL до включения PCLK —
    // без него панель показывает мусор при старте
    ft813_mem_write32(0x300000,     0x02000000UL); // CLEAR_COLOR_RGB(0,0,0)
    ft813_mem_write32(0x300000 + 4, 0x26000007UL); // CLEAR(col|stencil|tag)
    ft813_mem_write32(0x300000 + 8, 0x00000000UL); // DISPLAY
    ft813_mem_write32(0x302054,     2);             // REG_DLSWAP = DLSWAP_FRAME

    // REG_GPIO бит7 = DISP: включает матрицу TFT-панели.
    // REG_GPIO_DIR по умолчанию уже выставлен как выход — НЕ перезаписываем его,
    // чтобы не сбросить другие биты (как в оригинале строка 991).
    ft813_mem_write8(REG_GPIO, 0x80);

    // Запускаем тактирование панели (последним перед подсветкой)
    ft813_mem_write8(REG_PCLK, 2); // 60 МГц / 2 = 30 МГц

    // Подсветка — после PCLK (как в оригинале строки 997-998)
    ft813_mem_write16(REG_PWM_HZ,   1000);
    ft813_mem_write8(REG_PWM_DUTY,  0x58); // рабочее значение из старого драйвера

    ESP_LOGI(TAG, "Display registers configured, backlight ON");

    // Тачскрин
    static lv_indev_drv_t indev_drv;
    lv_indev_drv_init(&indev_drv);
    indev_drv.type    = LV_INDEV_TYPE_POINTER;
    indev_drv.read_cb = ft813_touch_read_cb;
    lv_indev_drv_register(&indev_drv);

    // Буфер LVGL из DMA RAM
    lv_color_t *buf1 = heap_caps_malloc(DISP_BUF_SIZE * sizeof(lv_color_t),
                                        MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    assert(buf1 != NULL);

    static lv_disp_draw_buf_t draw_buf;
    lv_disp_draw_buf_init(&draw_buf, buf1, NULL, DISP_BUF_SIZE);

    static lv_disp_drv_t disp_drv;
    lv_disp_drv_init(&disp_drv);
    disp_drv.hor_res  = 800;
    disp_drv.ver_res  = 480;
    disp_drv.flush_cb = ft813_lvgl_flush_cb;
    disp_drv.draw_buf = &draw_buf;

    return lv_disp_drv_register(&disp_drv);
}