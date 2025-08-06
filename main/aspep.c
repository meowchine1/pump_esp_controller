
#include "aspep.h"
//#include "byteswap.h"
// #include <iostream>
/*#include <string.h>
#include "cmd.h"
#include "esp_freertos_hooks.h"
#include "esp_log.h"
#include "esp_system.h"

#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "hal/uart_types.h"
#include "misc/lv_anim.h"
#include "widgets/lv_slider.h"
#include <stdint.h>
#include <stdio.h>
// #include
"freertos/semphr.h"
// #include "freertos/task.h"
#define portTICK_RATE_MS 30*/

#include "data_proc.h"

#define INVERT_BYTE(a)                                                         \
  ((a & 1) << 7) | ((a & 2) << 5) | ((a & 4) << 3) | ((a & 8) << 1) |          \
      ((a & 16) >> 1) | ((a & 32) >> 3) | ((a & 64) >> 5) | ((a & 128) >> 7)
#include "aspep.h"
#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "esp_task_wdt.h"

#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "soc/gpio_num.h"
#include "string.h"
#include "ui.h"

#include "esp_heap_caps.h"

#define LOG_TASK_RESOURCE_USAGE() do { \
    TaskHandle_t handle = xTaskGetCurrentTaskHandle(); \
    const char *task_name = pcTaskGetName(handle); \
    size_t free_heap = heap_caps_get_free_size(MALLOC_CAP_INTERNAL); \
    size_t min_heap = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL); \
    size_t largest_block = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL); \
    UBaseType_t stack_hw = uxTaskGetStackHighWaterMark(handle); \
    ESP_LOGI("RES_MON", "[%s] Heap: %d free / %d min / %d largest block, Stack left: %d words (%d bytes)", \
        task_name, free_heap, min_heap, largest_block, stack_hw, stack_hw * sizeof(StackType_t)); \
} while(0)

#define UART_NUM UART_NUM_1

// static const int RX_BUF_SIZE = 1024;
#define RX_BUF_SIZE (256)

#define TXD_PIN (GPIO_NUM_17)
#define RXD_PIN (GPIO_NUM_18)
bool command_pending = false;
uint16_t pending_command = 0;
uint16_t pending_command_reg = 0;
extern uint16_t mc_reg_value;

 static inline uint16_t __bswap_16(uint16_t x) {
    return (x >> 8) | (x << 8);
}

static inline uint32_t __bswap_32(uint32_t x) {
    return  ((x >> 24) & 0xff) |
           ((x >> 8) & 0xff00) |
           ((x << 8) & 0xff0000) |
           ((x << 24) & 0xff000000);
}

static QueueHandle_t uart_evt_queue;
//SemaphoreHandle_t response_sem;

request_status_t Requested = {
    .type = REGISTERS, .status = RECIVED, .command = 0};
    
int32_t CtoF(uint32_t *C);
/*
void mcp_init(void) {
    const uart_config_t uart_config = {
        .baud_rate = 9600,
        .data_bits = UART_DATA_8_BITS,
        .parity    = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    uart_param_config(UART_NUM, &uart_config); // ✅ Сначала конфигурация
    uart_set_pin(UART_NUM, TXD_PIN, RXD_PIN, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    uart_driver_install(UART_NUM, RX_BUF_SIZE * 2, 0, 0, NULL, 0); // ✅ Потом установка драйвера

}*/

void mcp_uart_init(void) {
    const uart_config_t uart_config = {
        .baud_rate = 9600,
        .data_bits = UART_DATA_8_BITS,
        .parity    = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    ESP_ERROR_CHECK(uart_param_config(UART_NUM, &uart_config));
    ESP_ERROR_CHECK(uart_set_pin(UART_NUM, TXD_PIN, RXD_PIN, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));

    // RX: 2x буфер, TX: 256 байт, очередь событий: 20 элементов
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM, RX_BUF_SIZE * 2, 256, 20, &uart_evt_queue, 0));

    // Подтяжка только на RX
    gpio_set_pull_mode(RXD_PIN, GPIO_PULLUP_ENABLE);
    //gpio_set_pull_mode(TXD_PIN, GPIO_PULLUP_DISABLE);

    ESP_LOGI("UART", "UART initialized");
}


static uint8_t const CRC4_Lookup8[] = {
    /*          0,    1,    2,    3,    4,    5,    6,    7,    8,    9,   A, B,
       C,    D,    E,    F */
    /* 0 */ 0x00, 0x02, 0x04, 0x06, 0x08, 0x0a, 0x0c, 0x0e,
    0x07,         0x05, 0x03, 0x01, 0x0f, 0x0d, 0x0b, 0x09,
    /* 1 */ 0x07, 0x05, 0x03, 0x01, 0x0f, 0x0d, 0x0b, 0x09,
    0x00,         0x02, 0x04, 0x06, 0x08, 0x0a, 0x0c, 0x0e,
    /* 2 */ 0x0e, 0x0c, 0x0a, 0x08, 0x06, 0x04, 0x02, 0x00,
    0x09,         0x0b, 0x0d, 0x0f, 0x01, 0x03, 0x05, 0x07,
    /* 3 */ 0x09, 0x0b, 0x0d, 0x0f, 0x01, 0x03, 0x05, 0x07,
    0x0e,         0x0c, 0x0a, 0x08, 0x06, 0x04, 0x02, 0x00,
    /* 4 */ 0x0b, 0x09, 0x0f, 0x0d, 0x03, 0x01, 0x07, 0x05,
    0x0c,         0x0e, 0x08, 0x0a, 0x04, 0x06, 0x00, 0x02,
    /* 5 */ 0x0c, 0x0e, 0x08, 0x0a, 0x04, 0x06, 0x00, 0x02,
    0x0b,         0x09, 0x0f, 0x0d, 0x03, 0x01, 0x07, 0x05,
    /* 6 */ 0x05, 0x07, 0x01, 0x03, 0x0d, 0x0f, 0x09, 0x0b,
    0x02,         0x00, 0x06, 0x04, 0x0a, 0x08, 0x0e, 0x0c,
    /* 7 */ 0x02, 0x00, 0x06, 0x04, 0x0a, 0x08, 0x0e, 0x0c,
    0x05,         0x07, 0x01, 0x03, 0x0d, 0x0f, 0x09, 0x0b,
    /* 8 */ 0x01, 0x03, 0x05, 0x07, 0x09, 0x0b, 0x0d, 0x0f,
    0x06,         0x04, 0x02, 0x00, 0x0e, 0x0c, 0x0a, 0x08,
    /* 9 */ 0x06, 0x04, 0x02, 0x00, 0x0e, 0x0c, 0x0a, 0x08,
    0x01,         0x03, 0x05, 0x07, 0x09, 0x0b, 0x0d, 0x0f,
    /* A */ 0x0f, 0x0d, 0x0b, 0x09, 0x07, 0x05, 0x03, 0x01,
    0x08,         0x0a, 0x0c, 0x0e, 0x00, 0x02, 0x04, 0x06,
    /* B */ 0x08, 0x0a, 0x0c, 0x0e, 0x00, 0x02, 0x04, 0x06,
    0x0f,         0x0d, 0x0b, 0x09, 0x07, 0x05, 0x03, 0x01,
    /* C */ 0x0a, 0x08, 0x0e, 0x0c, 0x02, 0x00, 0x06, 0x04,
    0x0d,         0x0f, 0x09, 0x0b, 0x05, 0x07, 0x01, 0x03,
    /* D */ 0x0d, 0x0f, 0x09, 0x0b, 0x05, 0x07, 0x01, 0x03,
    0x0a,         0x08, 0x0e, 0x0c, 0x02, 0x00, 0x06, 0x04,
    /* E */ 0x04, 0x06, 0x00, 0x02, 0x0c, 0x0e, 0x08, 0x0a,
    0x03,         0x01, 0x07, 0x05, 0x0b, 0x09, 0x0f, 0x0d,
    /* F */ 0x03, 0x01, 0x07, 0x05, 0x0b, 0x09, 0x0f, 0x0d,
    0x04,         0x06, 0x00, 0x02, 0x0c, 0x0e, 0x08, 0x0a};

static uint8_t const CRC4_Lookup4[] = {
    /*   0,    1,    2,    3,    4,    5,    6,    7,    8,    9,   A,     B, C,
       D,    E,    F */
    0x00, 0x07, 0x0e, 0x09, 0x0b, 0x0c, 0x05, 0x02,
    0x01, 0x06, 0x0f, 0x08, 0x0a, 0x0d, 0x04, 0x03};

aspep_t aspep_packet;

static const char *LOG_TAG = "aspep";
sensors_t sensors[SENSOR_LAST];

uint32_t compute_header_crc(uint32_t headerPtr) {
  uint8_t crc = 0;
  uint32_t header = headerPtr;
  header &= 0x0fffffffU;

  crc = CRC4_Lookup8[crc ^ (uint8_t)(header & 0xffU)];
  crc = CRC4_Lookup8[crc ^ (uint8_t)((header >> 8U) & 0xffU)];
  crc = CRC4_Lookup8[crc ^ (uint8_t)((header >> 16U) & 0xffU)];
  crc = CRC4_Lookup4[crc ^ (uint8_t)((header >> 24U) & 0x0fU)];
  headerPtr |= (uint32_t)crc << 28;
  return headerPtr;
}

/*static bool check_header_crc(uint32_t header) {
  uint8_t crc = 0;
  crc = CRC4_Lookup8[crc ^ (uint8_t)(header         & 0xffU)];
  crc = CRC4_Lookup8[crc ^ (uint8_t)((header >> 8U) & 0xffU)];
  crc = CRC4_Lookup8[crc ^ (uint8_t)((header >> 16U) & 0xffU)];
  crc = CRC4_Lookup8[crc ^ (uint8_t)((header >> 24U) & 0xffU)];
  return (crc == 0U);
}
*/

void create_beacon(void) {
  //     0x05,
  //     0xc3,
  //     0x00,
  //     0x60};
  //   uint32_t packet = 0;
  //   aspep_capabilities_t capabilities;
  // capabilities.version =  (uint8_t)((packetHeader &0x70U) >> 4U); /*Bits 4 to
  // 6*/ capabilities.data_crc = 0 >> 7U;      /*Bit 7 */
  // capabilities.rx_max_size =  0 &0x3FU; /*Bits 8 to  13*/
  // capabilities.txs_max_size = (uint8_t)((packetHeader&0x01FC000U)  >> 14);
  // /*Bits 14 to 20 */ capabilities.txa_max_size =
  // (uint8_t)((packetHeader&0xFE00000U) >> 21); /*Bits 21 to 27  */ packet =
  // (BEACON
  //            | (((uint32_t)capabilities.version) << 4U)
  //            | (((uint32_t)capabilities.data_crc) << 7U)
  //            | (((uint32_t)capabilities.rx_max_size) << 8U)
  //            | (((uint32_t)capabilities.txs_max_size) << 14U)
  //            | (((uint32_t)capabilities.txa_max_size) << 21U));
  aspep_packet.tx_data_type = BEACON;
  aspep_packet.tx_data_length = 4;
  /*union {
      uint32_t u;
      uint8_t r[4];
  } data;
  data.u = __bswap_32(0x05c30060);
  //memcpy(aspep_packet.tx_data, data.r, aspep_packet.tx_data_length);*/
  *(uint32_t *)aspep_packet.tx_data = __bswap_32(0x05c30060); // По уму это значение надо получить от МС издесь использовать - при смене версии протокола перестанет работать
  //*(uint32_t *)aspep_packet.tx_data = (0x05c30060);
}

void create_ping(void) {
  Requested.type = REGISTERS; // Если COMMAND не отработана и сброщено
                              // соединение - начинаем с чтения регистров
  aspep_packet.tx_data_type = PING;
  aspep_packet.tx_data_length = 4;
  /*union {
      uint32_t u;
      uint8_t r[4];
  } data;
  data.u = __bswap_32(0x06000060);
  memcpy(aspep_packet.tx_data, data.r, aspep_packet.tx_data_length);
  */
  *(uint32_t *)aspep_packet.tx_data = __bswap_32(0x06000060);
}

uint16_t get_command(uint16_t command, uint16_t motor_id) {
  command |= motor_id;
  return command;
}

__attribute__((weak)) void check_command(void) { //ToDataProc
  // empty
}
__attribute__((weak)) void create_data(void) { //ToDataProc
  // empty request
}

uint8_t send_mcp_packet(void) {
  uint8_t sent = 0;
  if (aspep_packet.tx_data_length == 0) {
    return sent;
  }
  char hexstring[255] = "";
  if (DATA_PACKET == aspep_packet.tx_data_type) {
    for (int i = 0; i < sizeof(aspep_packet.tx_header); i++) {
      sprintf(&hexstring[i * 2], "%02x", aspep_packet.tx_header[i]);
    }
    ESP_LOGD(LOG_TAG, "TX_HEADER %s", hexstring);
  }
  for (int i = 0; i < (aspep_packet.tx_data_length); i++) {
    sprintf(&hexstring[i * 2], "%02x", aspep_packet.tx_data[i]);
  }
  hexstring[aspep_packet.tx_data_length * 2] = 0;
  ESP_LOGD(LOG_TAG, "TX_PACKET %s", hexstring);
  if (DATA_PACKET == aspep_packet.tx_data_type) {
    uart_write_bytes(UART_NUM, aspep_packet.tx_header,
                     sizeof(aspep_packet.tx_header));
    vTaskDelay(1);
  }
  sent = uart_write_bytes(UART_NUM, aspep_packet.tx_data,
                          aspep_packet.tx_data_length);
  aspep_packet.tx_data_length = 0;
  // vTaskDelay(1);
  return sent;
}

uint8_t decode_reg_values(void) { 
  //uint8_t el = 0;
  uint8_t ind = 4;
  //uint8_t len_str;
  for (int i = 0; i < aspep_packet.regs_nums; i++) {
    if ((aspep_packet.regs[i].id & TYPE_POS_MASK) == TYPE_DATA_8BIT) { //.type
      aspep_packet.regs[i].value = aspep_packet.rx_data[ind++];
      ESP_LOGD(LOG_TAG, "REGID %d 8BIT %02X %d",
               (int)aspep_packet.regs[i].id | MOTOR_ID,
               (unsigned int)aspep_packet.regs[i].value,
               (int)aspep_packet.regs[i].value);
    } else if ((aspep_packet.regs[i].id & TYPE_POS_MASK) == TYPE_DATA_16BIT) {
      aspep_packet.regs[i].value =
          aspep_packet.rx_data[ind] | (aspep_packet.rx_data[ind + 1] << 8U);
      ind = ind + 2;
      ESP_LOGD(LOG_TAG, "REGID %d 16BIT %04X %d",
               (int)aspep_packet.regs[i].id | MOTOR_ID,
               (unsigned int)aspep_packet.regs[i].value,
               (int)aspep_packet.regs[i].value);
    } else if ((aspep_packet.regs[i].id & TYPE_POS_MASK) == TYPE_DATA_32BIT) {
      aspep_packet.regs[i].value = aspep_packet.rx_data[ind] |
                                   (aspep_packet.rx_data[ind + 1] << 8U) |
                                   (aspep_packet.rx_data[ind + 2] << 16U) |
                                   (aspep_packet.rx_data[ind + 3] << 24U);
      ind = ind + 4;
      ESP_LOGD(LOG_TAG, "REGID %d 32BIT %08X %d",
               (int)aspep_packet.regs[i].id | MOTOR_ID,
               (unsigned int)aspep_packet.regs[i].value,
               (int)aspep_packet.regs[i].value);
    } else if ((aspep_packet.regs[i].id & TYPE_POS_MASK) == TYPE_DATA_STRING) {
    uint8_t el = aspep_packet.rx_data[ind++];
    size_t str_len = 0;
    size_t max_len = sizeof(aspep_packet.regs[i].str) - 1; // резервируем место под \0

    while ((el != 0x00) && (str_len < max_len)) {
        aspep_packet.regs[i].str[str_len++] = (char)el;
        el = aspep_packet.rx_data[ind++];
    }
    aspep_packet.regs[i].str[str_len] = '\0'; // завершение строки

    ESP_LOGD(LOG_TAG, "REGID %d STRING %s", aspep_packet.regs[i].id | MOTOR_ID,
             aspep_packet.regs[i].str);
	} else {
      ESP_LOGD(LOG_TAG, "REGID %d ERROR TYPE %d",
               aspep_packet.regs[i].id, // here receive
               (aspep_packet.regs[i].id & TYPE_POS_MASK));
      return 0;
    }
  }
  dataProc();
  return 1;
}
/*
void mcp_rx_task(void *arg) {
    uart_event_t event;
    uint8_t rx_buffer[128];
    int counter = 0;

    while (1) {
        if (xQueueReceive(uart_evt_queue, &event, portMAX_DELAY)) {
            if (event.type == UART_DATA) {
                int len = uart_read_bytes(UART_NUM, rx_buffer, RX_BUF_SIZE, 20 / portTICK_PERIOD_MS);
                if (len > 0) {
                    aspep_packet.rx_data_length = len;
                    memcpy(aspep_packet.rx_data, rx_buffer, len);
                    aspep_packet.rx_data_type = (uint32_t)(rx_buffer[0] & 0x0F);

                    xSemaphoreGive(response_sem);
                }
            }

            if (++counter >= 100) {
                counter = 0;
                LOG_TASK_RESOURCE_USAGE();  // <-- лог каждые 100 событий
            }
        }
    }
}


void mcp_request_task(void *arg) {
    ESP_LOGI("REQ", "mcp_request_task started");
	esp_task_wdt_add(NULL);
    while (1) {
		esp_task_wdt_reset();  // 🔄 Сброс watchdog в начале цикла
        mcp_stm_loop();  // Отправка запроса

        // Ждём ответа или таймаута
        if (xSemaphoreTake(response_sem, pdMS_TO_TICKS(500)) == pdTRUE) {
            ESP_LOGI("REQ", "Response received");
        } else {
            ESP_LOGW("REQ", "No response within 500ms, retrying...");
        }

        vTaskDelay(pdMS_TO_TICKS(30)); // Интервал между запросами
    }
	esp_task_wdt_delete(NULL);
    vTaskDelete(NULL);
}
*/
void mcp_transaction_task(void *arg) {
    uart_event_t event;
    uint8_t rx_buffer[128];
    TickType_t last_tx_time = 0;

    ESP_LOGI("MCP", "Transaction task started");
    while (1) {
        TickType_t now = xTaskGetTickCount();
        if (now - last_tx_time >= pdMS_TO_TICKS(550)) {
            mcp_stm_loop();  // Отправка запроса
            last_tx_time = now;
        }

        if (xQueueReceive(uart_evt_queue, &event, pdMS_TO_TICKS(50))) {
            if (event.type == UART_DATA) {
                int len = uart_read_bytes(UART_NUM, rx_buffer, sizeof(rx_buffer), 20 / portTICK_PERIOD_MS);
                if (len > 0) {
                    // Обработка полученных данных
                    aspep_packet.rx_data_length = len;
                    memcpy(aspep_packet.rx_data, rx_buffer, len);
                    aspep_packet.rx_data_type = (uint32_t)(rx_buffer[0] & 0x0F);
                    ESP_LOGI("MCP", "Response received");

                    // После получения ответа сбрасываем таймер повторной отправки
                    last_tx_time = xTaskGetTickCount();  // Ожидание следующего запроса 550 мс
                }
            }
        }

        vTaskDelay(pdMS_TO_TICKS(10));  // Минимальный интервал между итерациями
    }
}

/*
void mcp_read_task(void *arg) {
    ESP_LOGI(LOG_TAG, "mcp_read_task started");

    while (1) {
        // 1. Поддержка соединения и служебный обмен
        mcp_stm_loop();

        // 2. Чтение данных с UART
        int len = uart_read_bytes(UART_NUM, aspep_packet.rx_data, RX_BUF_SIZE - 1, pdMS_TO_TICKS(300));

        if (len > 0) {
            aspep_packet.rx_data_length = len;
            aspep_packet.rx_data_type = (uint32_t)(aspep_packet.rx_data[0] & 0x0F);

            // 3. Логирование полученных байтов (ограничено по длине)
            #if LOG_LOCAL_LEVEL >= ESP_LOG_DEBUG
            char hex_log[RX_BUF_SIZE * 3] = {0};
            char *p = hex_log;
            int limit = (len < RX_BUF_SIZE) ? len : RX_BUF_SIZE - 1;

            for (int i = 0; i < limit && (p - hex_log) < sizeof(hex_log) - 4; i++) {
                p += snprintf(p, 4, "%02X ", aspep_packet.rx_data[i]);
            }
            ESP_LOGD(LOG_TAG, "RX [%d]: %s", len, hex_log);
            #endif

            ESP_LOGI(LOG_TAG, "Received %d bytes, type: 0x%02X", len, aspep_packet.rx_data_type);
        }
        else if (len == 0) {
            ESP_LOGW(LOG_TAG, "UART read timeout.");
        }
        else {
            ESP_LOGE(LOG_TAG, "UART read failed (len = %d)", len);
        }

        // 4. Задержка между итерациями
        vTaskDelay(pdMS_TO_TICKS(30));
    }

    // Не будет достигнуто, но оставлено для полноты
    vTaskDelete(NULL);
}
*/

uint8_t mcp_stm_loop(void) {
  char hexstring[255] = "";
  //    uint8_t nn = 0;
  uint8_t cc = 0;
  aspep_packet.tx_data_length = 0;
  for (int i = 0; i < aspep_packet.rx_data_length; i++) {
    // sprintf(hexstring, "%s %02X", hexstring, aspep_packet.rx_data[i]);
    // sprintf(hexstring, "%02X", aspep_packet.rx_data[i]);
    sprintf(&hexstring[i * 2], "%02x", aspep_packet.rx_data[i]);
  }
  hexstring[aspep_packet.rx_data_length * 2] = 0;
  // ESP_LOGI(LOG_TAG, "before switch state - %d", aspep_packet.state);
  switch (aspep_packet.state) {
  case ASPEP_IDLE: {
    if (BEACON == aspep_packet.rx_data_type) {
      ESP_LOGI(LOG_TAG, "beacon created and check RX");
      if ((aspep_packet.rx_data[0] == 0x05) &&
          (aspep_packet.rx_data[1] == 0xC3) &&
          (aspep_packet.rx_data[2] == 0x00) &&
          (aspep_packet.rx_data[3] == 0x60)) {
        aspep_packet.state = ASPEP_CONFIGURED;
        ESP_LOGD(LOG_TAG, "CONFIGURED %s", hexstring);
        create_ping();
      } else {
        create_beacon();
      }
    } else if (PING == aspep_packet.rx_data_type) {
      cc = (aspep_packet.rx_data[0] >> 4) & 0x03;
      //              nn = aspep_packet.rx_data[0] >> 6;
      if (cc == 0x03) {
        aspep_packet.state = ASPEP_CONNECTED;
        ESP_LOGD(LOG_TAG, "CONNECTED %s", hexstring);
      }
    } else {
      create_beacon();
    }
    break;
  }
  case ASPEP_CONFIGURED: {
    if (PING == aspep_packet.rx_data_type) {
      cc = (aspep_packet.rx_data[0] >> 4) & 0x03;
      //                nn = aspep_packet.rx_data[0] >> 6;
      if (cc == 0x03) {
        aspep_packet.state = ASPEP_CONNECTED;
        ESP_LOGD(LOG_TAG, "CONNECTED %s", hexstring);
      }
    } else {
      create_ping();
      ESP_LOGD(LOG_TAG, "after create_ping()");
    }
    break;
  }
  case ASPEP_CONNECTED: {
    if (PING == aspep_packet.rx_data_type) {
      cc = (aspep_packet.rx_data[0] >> 4) & 0x03;
      //               nn = aspep_packet.rx_data[0] >> 6;
      if (cc == 0x03) {
        aspep_packet.state = ASPEP_CONNECTED;
        ESP_LOGD(LOG_TAG, "CONNECTED %s", hexstring);
      }
    } else if (NACK == aspep_packet.rx_data_type) {
      ESP_LOGD(LOG_TAG, "NACK %s", hexstring);
      switch (aspep_packet.rx_data[1]) {
      case 1:
        ESP_LOGE(LOG_TAG,
                 "Bad Packet Type: the type of the packet sent by the "
                 "Controller is either unknown or not allowed. %s",
                 hexstring);
        break;
      case 2:
        ESP_LOGE(LOG_TAG,
                 "Bad Packet Size: The payload of the last REQUEST packet sent "
                 "by the Controller is too large: the value of its Payload "
                 "Length field is greater than the RXS Max parameter "
                 "negotiated on the connection. %s",
                 hexstring);
        break;
      case 4:
        ESP_LOGE(
            LOG_TAG,
            "Bad Header: Verification of the CRCH field of the last " // here
                                                                      // receive
            "packet received from the Controller failed. %s",
            hexstring);
        break;
      case 5:
        ESP_LOGE(LOG_TAG,
                 "Bad Payload CRC: Verification of the CRC field of the last "
                 "packet received from the Controller failed. %s",
                 hexstring);
        break;
      default:
        ESP_LOGE(LOG_TAG, "Unknown error %s", hexstring);
        break;
      }
	 }else if (ACK == aspep_packet.rx_data_type) {
	    ESP_LOGD(LOG_TAG, "ACK %s %d %d", hexstring, Requested.type, Requested.status);
		
		decode_reg_values();
	    /*if (Requested.type == REGISTERS) {
	        decode_reg_values();
	    } else if (Requested.type == COMMAND && Requested.status == WAS_SENT) {
	        Requested.status = RECIVED;
	        Requested.type = REGISTERS;
	    }*/
	
	    create_data(); // только после обработки ACK
	} else {
      ESP_LOGD(LOG_TAG, "UNKNOWN TYPE %d  %s", (int)aspep_packet.rx_data_type,
               hexstring);
    }
    create_data(); // Новый запрос на создание пакета
                   // ------------------------------------------------------------------------
    break;
  }
  default:
    ESP_LOGD(LOG_TAG, "UNKNOWN STATE %d  %s", aspep_packet.state, hexstring);
    break;
  }
  ESP_LOGD(LOG_TAG, "State - %d, TXLEN - %d %d %d", aspep_packet.state,
           aspep_packet.tx_data_length, Requested.type, Requested.status);

  uint8_t s = send_mcp_packet(); //
  ESP_LOGD(LOG_TAG, "Tx sent %d", s);
  // vTaskDelay(20);
  return 1;
}

void send_command(uint16_t reg, uint16_t cmd_id) {
    if (Requested.type == COMMAND) {
        command_pending = true;
        pending_command = cmd_id;
        pending_command_reg = reg;
        ESP_LOGD(LOG_TAG, "Command pending: reg=0x%04X cmd=0x%04X", reg, cmd_id);
    } else if (Requested.status == RECIVED || Requested.type == REGISTERS) {
        mc_reg_value = reg;
        Requested.command = cmd_id;
        Requested.status = COMMAND_REQUESTED;
        Requested.type = COMMAND;
        ESP_LOGI(LOG_TAG, "Command scheduled: reg=0x%04X cmd=0x%04X", reg, cmd_id);
    } else {
        command_pending = true;
        pending_command = cmd_id;
        pending_command_reg = reg;
        ESP_LOGW(LOG_TAG, "Command deferred: reg=0x%04X cmd=0x%04X", reg, cmd_id);
    }
}