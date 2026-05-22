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
#include "lvgl_helpers.h"
#include "my_gpio.h"
#include "ui/ui.h"

#include "my_lte.h"

#ifndef CONFIG_LV_TFT_DISPLAY_MONOCHROME
#if defined CONFIG_LV_USE_DEMO_WIDGETS
#include "widgets/lv_demo_widgets.h"
#elif defined CONFIG_LV_USE_DEMO_KEYPAD_AND_ENCODER
#include "keypad_encoder/lv_demo_keypad_encoder.h"
#elif defined CONFIG_LV_USE_DEMO_BENCHMARK
#include "benchmark/lv_demo_benchmark.h"
#elif defined CONFIG_LV_USE_DEMO_STRESS
#include "stress/lv_demo_stress.h"
#else
// #error "No demo application selected."
#include "ui.h"
#endif
#endif

/*********************
 *      DEFINES
 *********************/
#define TAG "MAIN"
#define LV_TICK_PERIOD_MS 1
#define portTICK_RATE_MS 30
// #define fwef CONFIG_LV_HOR_RES_MAX
#define TAG_LVGL "LVGL"
#define show_usage_memory 0
extern void setup_cjson_psram(void);
// extern request_status_t Requested;
 
#if CONFIG_SPIRAM_MODE_QUAD // плата WALTER с QSPI PSRAM

bool walter_mode = true;

#else // плата ORBIC с OPI PSRAM

bool walter_mode = false;

#endif


uint32_t scrnum = 0;
uint32_t *user_data;
extern uint16_t ZeroL;
extern uint16_t AvLinear;
extern void calib_init(void);
/**********************
 *  STATIC PROTOTYPES
 **********************/
static void lv_tick_task(void *arg);
static void guiTask(void *pvParameter);
static void create_demo_application(void);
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

static void guiTask(void *pvParameter) {

	(void)pvParameter;
	xGuiSemaphore = xSemaphoreCreateMutex();

	lv_init();

	/* Initialize SPI or I2C bus used by the drivers */
	lvgl_driver_init();
	
	
	ESP_LOGI(TAG, "before lvgl heap_caps_malloc Free HEAP: %u", esp_get_free_heap_size());
	ESP_LOGI(TAG, "Largest free block: %u",
			 heap_caps_get_largest_free_block(MALLOC_CAP_DEFAULT));
	ESP_LOGI(TAG, "Largest DMA block: %u",
			 heap_caps_get_largest_free_block(MALLOC_CAP_DMA));
	ESP_LOGI(TAG, "PSRAM total: %d free: %d\n",
			 heap_caps_get_total_size(MALLOC_CAP_SPIRAM),
			 heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
			 
	// Инициируем один непрерывный сегмент под два буфера
	lv_color_t *buf = heap_caps_malloc(DISP_BUF_SIZE * sizeof(lv_color_t),
									  MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
	assert(buf);

	lv_color_t *buf1 = buf;
	lv_color_t *buf2 = NULL;

	/*	lv_color_t *buf1 =
			heap_caps_malloc(DISP_BUF_SIZE * sizeof(lv_color_t),
	   MALLOC_CAP_DMA);

		assert(buf1 != NULL);
	*/
	/* Use double buffered when not working with monochrome displays */
	/*#ifndef CONFIG_LV_TFT_DISPLAY_MONOCHROME
		lv_color_t *buf2 =
			heap_caps_malloc(DISP_BUF_SIZE * sizeof(lv_color_t),
	MALLOC_CAP_DMA); assert(buf2 != NULL); #else static lv_color_t *buf2 = NULL;
	#endif
	*/
	static lv_disp_draw_buf_t disp_buf;

	uint32_t size_in_px = DISP_BUF_SIZE;

#if defined CONFIG_LV_TFT_DISPLAY_CONTROLLER_IL3820 ||                         \
	defined CONFIG_LV_TFT_DISPLAY_CONTROLLER_JD79653A ||                       \
	defined CONFIG_LV_TFT_DISPLAY_CONTROLLER_UC8151D ||                        \
	defined CONFIG_LV_TFT_DISPLAY_CONTROLLER_SSD1306

	/* Actual size in pixels, not bytes. */
	size_in_px *= 8;
#endif

	/* Initialize the working buffer depending on the selected display.
	 * NOTE: buf2 == NULL when using monochrome displays. */
	lv_disp_draw_buf_init(&disp_buf, buf1, buf2, size_in_px);

	lv_disp_drv_t disp_drv;
	lv_disp_drv_init(&disp_drv);
	disp_drv.flush_cb = disp_driver_flush;

#if defined CONFIG_DISPLAY_ORIENTATION_PORTRAIT ||                             \
	defined CONFIG_DISPLAY_ORIENTATION_PORTRAIT_INVERTED
	// disp_drv.rotated = 1;
#endif
	// #mycode
	disp_drv.hor_res = 800; // Set horizontal resolution (example)
	disp_drv.ver_res = 480; // Set vertical resolution (example)

	/* When using a monochrome display we need to register the callbacks:
	 * - rounder_cb
	 * - set_px_cb */
#ifdef CONFIG_LV_TFT_DISPLAY_MONOCHROME
	disp_drv.rounder_cb = disp_driver_rounder;
	disp_drv.set_px_cb = disp_driver_set_px;
#endif

	disp_drv.draw_buf = &disp_buf;
	lv_disp_drv_register(&disp_drv);

	/* Register an input device when enabled on the menuconfig */
#if CONFIG_LV_TOUCH_CONTROLLER != TOUCH_CONTROLLER_NONE
	lv_indev_drv_t indev_drv;
	lv_indev_drv_init(&indev_drv);
	indev_drv.read_cb = touch_driver_read;
	indev_drv.type = LV_INDEV_TYPE_POINTER;
	lv_indev_drv_register(&indev_drv);
#endif

	/* Create and start a periodic timer interrupt to call lv_tick_inc */
	const esp_timer_create_args_t periodic_timer_args = {
		.callback = &lv_tick_task, .name = "periodic_gui"};
	esp_timer_handle_t periodic_timer;
	ESP_ERROR_CHECK(esp_timer_create(&periodic_timer_args, &periodic_timer));
	ESP_ERROR_CHECK(
		esp_timer_start_periodic(periodic_timer, LV_TICK_PERIOD_MS * 1000));

	/* Create the demo application */
	create_demo_application();

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(20));
        scrnum++;
        if (pdTRUE == xSemaphoreTake(xGuiSemaphore, pdMS_TO_TICKS(500))) {
	        if(ui_data_ready){
	        ui_update_callback();
	        }  
	        lv_timer_handler();
	        xSemaphoreGive(xGuiSemaphore);
        }
        /*if (pdTRUE == xSemaphoreTake(xGuiSemaphore, pdMS_TO_TICKS(500))) {
	    if (ui_data_ready) {
	        ESP_LOGI(TAG, ">>> ui_update_callback");
	        ui_update_callback();
	        ESP_LOGI(TAG, "<<< ui_update_callback OK");
	    }
	    ESP_LOGI(TAG, ">>> lv_timer_handler");
	    lv_timer_handler();
	    ESP_LOGI(TAG, "<<< lv_timer_handler OK");
	    xSemaphoreGive(xGuiSemaphore);
		}*/
    }

	/* A task should NEVER return */
	free(buf1);
#ifndef CONFIG_LV_TFT_DISPLAY_MONOCHROME
	free(buf2);
#endif
	vTaskDelete(NULL);
}

static void create_demo_application(void) {
	/* When using a monochrome display we only show "Hello World" centered on
	 * the screen */
#if defined CONFIG_LV_TFT_DISPLAY_MONOCHROME ||                                \
	defined CONFIG_LV_TFT_DISPLAY_CONTROLLER_ST7735S

	/* use a pretty small demo for monochrome displays */
	/* Get the current screen  */
	lv_obj_t *scr = lv_disp_get_scr_act(NULL);

	/*Create a Label on the currently active screen*/
	lv_obj_t *label1 = lv_label_create(scr, NULL);

	/*Modify the Label's text*/
	lv_label_set_text(label1, "Hello\nworld");

	/* Align the Label to the center
	 * NULL means align on parent (which is the screen now)
	 * 0, 0 at the end means an x, y offset after alignment*/
	lv_obj_align(label1, NULL, LV_ALIGN_CENTER, 0, 0);
#else
	/* Otherwise we show the selected demo */

#if defined CONFIG_LV_USE_DEMO_WIDGETS
	lv_demo_widgets();
#elif defined CONFIG_LV_USE_DEMO_KEYPAD_AND_ENCODER
	lv_demo_keypad_encoder();
#elif defined CONFIG_LV_USE_DEMO_BENCHMARK
	lv_demo_benchmark();
#elif defined CONFIG_LV_USE_DEMO_STRESS
	lv_demo_stress();
#else
	// #error "No demo application selected."
	ui_init();
#endif
#endif
}

static void lv_tick_task(void *arg) {
	(void)arg;

	lv_tick_inc(LV_TICK_PERIOD_MS);
}
