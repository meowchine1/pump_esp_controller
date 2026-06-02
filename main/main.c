/* LVGL Example project
 *
 * Basic project to test LVGL on ESP32 based projects.
 *
 * This example code is in the Public Domain (or CC0 licensed, at your option.)
 *
 * Unless required by applicable law or agreed to in writing, this
 * software is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR
 * CONDITIONS OF ANY KIND, either express or implied.
 */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// #include "core/lv_event.h"
#include "core/lv_obj.h"
// #include "driver/gpio.h"
// #include "driver/uart.h"
// #include "esp_freertos_hooks.h"
#include "esp_heap_caps.h"
#include "esp_log_level.h"
// #include "esp_system.h"
#include "aspep.h"
#include "bleprph.h"
#include "data_proc.h"
//#include "disp_proc.h"
#include "net_http.h"
#include "esp_log.h"
#include "esp_psram.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "logger.h"
#include "lvgl.h"
#include "my_gpio.h"
#include "ui/ui.h"
#include "ui.h"
#include "my_lte.h"

#include "ft813_lvgl.h"

/*********************
 *      DEFINES
 *********************/
#define TAG "MAIN"
#define LV_TICK_PERIOD_MS 1
#define portTICK_RATE_MS 30
#define TAG_LVGL "LVGL"
#define show_usage_memory 0
extern void setup_cjson_psram(void);
// extern request_status_t Requested;
#define CONFIG_PROJECT_USE_NHD_FT813 1
 
#if CONFIG_SPIRAM_MODE_QUAD // плата WALTER с QSPI PSRAM

bool walter_mode = true;

#else // плата ORBIC с OPI PSRAM

bool walter_mode = false;

#endif

static void guiTask(void *pvParameter);
static void lv_tick_task(void *arg);

uint32_t scrnum = 0;
uint32_t *user_data;
extern uint16_t ZeroL;
extern uint16_t AvLinear;
extern void calib_init(void);
/**********************
 *  STATIC PROTOTYPES
 **********************/
//static void lv_tick_task(void *arg);
//static void guiTask(void *pvParameter);
//static void create_demo_application(void);
/**********************
 *   UART PREPARE
 **********************/

// extern SemaphoreHandle_t response_sem;

/*#define UART_NUM UART_NUM_1
#define BUF_SIZE (1024)

void uart_init() {
	uart_config_t uart_config = {
		.baud_rate = 1843200,
		.data_bits = UART_DATA_8_BITS,
		.parity = UART_PARITY_DISABLE,
		.stop_bits = UART_STOP_BITS_1,
		.flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
	};
	// Install UART driver
	uart_driver_install(UART_NUM, BUF_SIZE * 2, 0, 0, NULL, 0);
	// Configure UART parameters
	uart_param_config(UART_NUM, &uart_config);
	// Set UART pins (TX, RX)
	uart_set_pin(UART_NUM, GPIO_NUM_17, GPIO_NUM_16, UART_PIN_NO_CHANGE,
				 UART_PIN_NO_CHANGE);
}
void uart_write(const char *data) {
	uart_write_bytes(UART_NUM, data, strlen(data));
}

*/

/**********************
 *   APPLICATION MAIN
 **********************/
 

void app_main() {
	ESP_LOGI(TAG, "START MAIN");
	/*meowchine1 allowed log*/
	esp_log_level_set("*", ESP_LOG_ERROR); // По умолчанию только ошибки
	//esp_log_level_set("wifi_prph_coex", ESP_LOG_DEBUG);
	//esp_log_level_set("LTE", ESP_LOG_DEBUG);
	//esp_log_level_set("HTTP", ESP_LOG_DEBUG);
	esp_log_level_set("MAIN", ESP_LOG_DEBUG);
	esp_log_level_set("DISP", ESP_LOG_DEBUG);
	esp_log_level_set("FT813_LVGL", ESP_LOG_DEBUG);
	esp_log_level_set("LVGL", ESP_LOG_DEBUG);
	//	esp_log_level_set("GATT", ESP_LOG_DEBUG);
	/*dimerm logs*/
	//	esp_log_level_set("ble_cent", ESP_LOG_DEBUG);
	//esp_log_level_set("OTA", ESP_LOG_INFO);
	 //esp_log_level_set("aspep", ESP_LOG_DEBUG);
	 //esp_log_level_set("Charts", ESP_LOG_DEBUG);
	 //esp_log_level_set("DATA", ESP_LOG_DEBUG);
	 //esp_log_level_set("LOGGER", ESP_LOG_DEBUG);
	//	esp_log_level_set("MY_GPIO", ESP_LOG_DEBUG);
		esp_log_level_set("COMMAND", ESP_LOG_DEBUG);
	//	esp_log_level_set("MEM", ESP_LOG_INFO);
	//	esp_log_level_set("UnixTime", ESP_LOG_DEBUG);
	//	esp_log_level_set("TIME", ESP_LOG_DEBUG);
	//esp_log_level_set("CALIB", ESP_LOG_DEBUG);
	esp_log_level_set("BTN_EVNT", ESP_LOG_DEBUG);
	// esp_log_level_set("MAXDATA", ESP_LOG_DEBUG);
	// esp_log_level_set("esp_netif_handlers", ESP_LOG_WARN);
	// esp_log_level_set("WIFI", ESP_LOG_WARN);
	// esp_log_level_set("wifi", ESP_LOG_WARN);
	// esp_log_level_set("esp_netif_lwip", ESP_LOG_WARN);
	// esp_log_level_set("event", ESP_LOG_WARN);
	//esp_log_level_set("tb_glue", ESP_LOG_DEBUG);
	//esp_log_level_set("tb_screen", ESP_LOG_DEBUG);
	//esp_log_level_set("tb_metadata", ESP_LOG_DEBUG);
	//esp_log_level_set("net_http", ESP_LOG_DEBUG);
	//esp_log_level_set("WalterModem", ESP_LOG_DEBUG);
	esp_log_level_set("DAP", ESP_LOG_DEBUG);
	esp_log_level_set("STM", ESP_LOG_DEBUG);
	esp_log_level_set("CUR", ESP_LOG_DEBUG);
	esp_log_level_set("EXTFW_CHECK", ESP_LOG_DEBUG);
	esp_log_level_set("OB", ESP_LOG_DEBUG);

	// Memory usage debug
	// ESP_LOGI(TAG, "Heap before CALIB init: %d", esp_get_free_heap_size());
	// ESP_LOGI(TAG, "DMA heap: %d", heap_caps_get_free_size(MALLOC_CAP_DMA));
	// ESP_LOGI(TAG, "Largest DMA block: %d",
	// heap_caps_get_largest_free_block(MALLOC_CAP_DMA));
#if show_usage_memory
	ESP_LOGI(TAG, "PSRAM: %u", esp_psram_get_size());
	ESP_LOGI(TAG, "before GPIO Free HEAP: %u", esp_get_free_heap_size());
	ESP_LOGI(TAG, "Before GPIO Largest free block: %u",
			 heap_caps_get_largest_free_block(MALLOC_CAP_DEFAULT));
	ESP_LOGI(TAG, "Largest DMA block: %u",
			 heap_caps_get_largest_free_block(MALLOC_CAP_DMA));
	ESP_LOGI(TAG, "PSRAM total: %d free: %d\n",
			 heap_caps_get_total_size(MALLOC_CAP_SPIRAM),
			 heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
#endif
	init_timezone_texas_central();
	my_gpio_init();
	calib_init();
	setup_cjson_psram();
	net_http_init();
	// response_sem = xSemaphoreCreateBinary();
#if show_usage_memory
	ESP_LOGI(TAG, "before ble Free HEAP: %u", esp_get_free_heap_size());
	ESP_LOGI(TAG, "Largest free block: %u",
			 heap_caps_get_largest_free_block(MALLOC_CAP_DEFAULT));
	ESP_LOGI(TAG, "Largest DMA block: %u",
			 heap_caps_get_largest_free_block(MALLOC_CAP_DMA));
	ESP_LOGI(TAG, "PSRAM total: %d free: %d\n",
			 heap_caps_get_total_size(MALLOC_CAP_SPIRAM),
			 heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
#endif

	ble_wifi_coex_init();

#if show_usage_memory
	ESP_LOGI(TAG, "before GUI Free HEAP: %u", esp_get_free_heap_size());
	ESP_LOGI(TAG, "Largest free block: %u",
			 heap_caps_get_largest_free_block(MALLOC_CAP_DEFAULT));
	ESP_LOGI(TAG, "Largest DMA block: %u",
			 heap_caps_get_largest_free_block(MALLOC_CAP_DMA));
	ESP_LOGI(TAG, "PSRAM total: %d free: %d\n",
			 heap_caps_get_total_size(MALLOC_CAP_SPIRAM),
			 heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
#endif

	xTaskCreatePinnedToCore(guiTask, "gui", 8192, NULL, 0, NULL, 1);//было 8192
	
	mcp_uart_init();

#if show_usage_memory
	ESP_LOGI(TAG, "before MCP Free HEAP: %u", esp_get_free_heap_size());
	ESP_LOGI(TAG, "Largest free block: %u",
			 heap_caps_get_largest_free_block(MALLOC_CAP_DEFAULT));
	ESP_LOGI(TAG, "Largest DMA block: %u",
			 heap_caps_get_largest_free_block(MALLOC_CAP_DMA));
	ESP_LOGI(TAG, "PSRAM total: %d free: %d\n",
			 heap_caps_get_total_size(MALLOC_CAP_SPIRAM),
			 heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
#endif

	xTaskCreatePinnedToCore(mcp_transaction_task, "mcp_transaction_task", 3072,
							NULL, 3, NULL, 1);
	logger_init();

#if show_usage_memory
	ESP_LOGI(TAG, "before END Free HEAP: %u", esp_get_free_heap_size());
	ESP_LOGI(TAG, "Largest free block: %u",
			 heap_caps_get_largest_free_block(MALLOC_CAP_DEFAULT));
	ESP_LOGI(TAG, "Largest DMA block: %u",
			 heap_caps_get_largest_free_block(MALLOC_CAP_DMA));
	ESP_LOGI(TAG, "PSRAM total: %d free: %d\n",
			 heap_caps_get_total_size(MALLOC_CAP_SPIRAM),
			 heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
#endif
	/*while (1){
		//ESP_LOGD(TAG,"Screen num %d", scrnum);
        vTaskDelay(pdMS_TO_TICKS(1000));
        //ESP_LOGD(TAG,"OTA_SUCESS" );
	}*/
}
/* Creates a semaphore to handle concurrent call to lvgl stuff
 * If you wish to call *any* lvgl function from other threads/tasks
 * you should lock on the very same semaphore! */
SemaphoreHandle_t xGuiSemaphore;

// Настройка через sdkconfig или заголовочный файл проекта
#if CONFIG_PROJECT_USE_NHD_FT813
    #include "ft813_lvgl.h"
#else
    // #include "st7789_lvgl.h" // Драйвер для другого вашего проекта
#endif

static void guiTask(void *pvParameter) {
    (void)pvParameter;
    xGuiSemaphore = xSemaphoreCreateMutex();
	ESP_LOGE(TAG, "guiTask started");  // ESP_LOGE виден всегда, уровень ERROR
    // 1. Инициализация ядра графического движка
    lv_init();

    // 2. Инициализация конкретного железа в зависимости от текущего проекта
#if CONFIG_PROJECT_USE_NHD_FT813
    /* Драйвер NHD внутри себя выделит маленький буфер на 20 строк (32 КБ),
       настроит SPI шину и зарегистрирует дисплей + тачскрин в LVGL.
       Вся остальная SRAM останется под Wi-Fi/BLE Coexist. */
   //ft813_lvgl_init();
    lv_disp_t *disp = ft813_lvgl_init();
	ESP_LOGE(TAG, "disp=%p", disp);
	if (disp == NULL) {
	    ESP_LOGE(TAG, "DISPLAY REGISTRATION FAILED!");
	}
#else
    /* Инициализация альтернативного дисплея для другого проекта */
    // another_display_lvgl_init(); 
#endif

    // Логирование состояния памяти (полезно для отладки Coexist)
    ESP_LOGI(TAG_LVGL, "Free HEAP: %u", esp_get_free_heap_size());
    ESP_LOGI(TAG_LVGL, "PSRAM total: %d free: %d",
             heap_caps_get_total_size(MALLOC_CAP_SPIRAM),
             heap_caps_get_free_size(MALLOC_CAP_SPIRAM));

    // 3. Запуск системного таймера тиков LVGL
    const esp_timer_create_args_t periodic_timer_args = {
        .callback = &lv_tick_task, 
        .name = "periodic_gui"
    };
    esp_timer_handle_t periodic_timer;
    ESP_ERROR_CHECK(esp_timer_create(&periodic_timer_args, &periodic_timer));
    ESP_ERROR_CHECK(esp_timer_start_periodic(periodic_timer, LV_TICK_PERIOD_MS * 1000));
	ESP_LOGE(TAG, "init done, starting ui_init");
    // 4. ТОЧКА ВХОДА ДЛЯ ВАШЕГО ЕДИНОГО UI
    // Вызываем ui_init() напрямую. Ему не важно, какое железо инициализировалось выше.
    ui_init();
	lv_obj_invalidate(lv_scr_act()); // принудительно пометить весь экран как грязный
	ESP_LOGE(TAG, "ui_init done, entering loop");

    // 5. Бесконечный цикл обработки логики интерфейса
	while (1) {
	    vTaskDelay(pdMS_TO_TICKS(20));
	    //ESP_LOGE(TAG, "tick"); // временно
	    if (xSemaphoreTake(xGuiSemaphore, pdMS_TO_TICKS(500)) == pdTRUE) {
	        //ESP_LOGE(TAG, "in semaphore");
	        lv_timer_handler();
	        xSemaphoreGive(xGuiSemaphore);
	    } else {
	        //ESP_LOGE(TAG, "semaphore timeout!");
	    }
	}

    vTaskDelete(NULL);
}

static void lv_tick_task(void *arg) {
	(void)arg;

	lv_tick_inc(LV_TICK_PERIOD_MS);
}

