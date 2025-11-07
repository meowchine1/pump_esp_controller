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

#include "core/lv_obj.h"
#include "my_nvs.h"
#include "pump_data.h"
// #include "driver/gpio.h"
// #include "driver/uart.h"
// #include "esp_freertos_hooks.h"
#include "esp_heap_caps.h"
#include "esp_log_level.h"
// #include "esp_system.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "aspep.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "my_gpio.h"
#include "ui/ui.h"
// #include "lvgl.h"
#include "bleprph.h"
#include "data_proc.h"
#include "disp_proc.h"
#include "lte_http.h"
#include "lvgl_helpers.h"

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
#define TAG "MAIN:"
#define LV_TICK_PERIOD_MS 1
#define portTICK_RATE_MS 30
// #define fwef CONFIG_LV_HOR_RES_MAX
#define TAG_LVGL "LVGL:"

TaskHandle_t ble_TaskHandle = NULL;

// extern request_status_t Requested;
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
// extern char version_from_nvs[15];
// char server_version[15];

void stop_ble() {
	set_stop_ble_flag();

	// Ждём, пока задача реально завершится
	while (ble_TaskHandle != NULL) {
		ESP_LOGI( TAG,  " ble task handle ");
		vTaskDelay(10);
	}
	 ESP_LOGI( TAG,  "Delete ble task handle2" );

	// Теперь безопасно остановить BLE
	ble_stop();
}

void check_ota_updates_task(void *pvParameter) {
	uint8_t *respBuf = NULL;
	size_t firmware_size = 0;
	bool ret = false;
	uint8_t attempts = 3;
	while (true) {

		switch (ota_state) {

		case OTA_NO_UPDATES: // correct
			ret = check_server_for_update();

			if (ret) {
				ota_state = OTA_UPDATES;

			} else {
				vTaskDelay(
					pdMS_TO_TICKS(10000)); // if no updates, 10 second pause
			}

			break;

		case OTA_UPDATES:
			ESP_LOGI( TAG,  "stop_ble" );
			stop_ble();

			// free dram more, stop other tasks

			while (attempts--) {
				ret = download_firmware(&respBuf, &firmware_size);
				if (ret) {
					ota_state = OTA_DOWNLOAD;
					attempts = 3;
					break;
				}
			}
			if (attempts == 0) {
				attempts = 3;
				ota_state = FAILED_RECOVERY;
			}

			break;

		case OTA_DOWNLOAD:
			ESP_LOGI(TAG, "OTA_DOWNLOAD");

			/*while (attempts--) {
				ret = install_firmware(respBuf, firmware_size);
				if (ret) {
					ESP_LOGI(TAG,
							 "OTA update completed successfully. Rebooting...");
					free(respBuf);
					respBuf = NULL;
					// free respBuf ?
					attempts = 3;
					ota_state = OTA_SETUP_DONE;
					break;
				}
			}
			if (attempts == 0) {
				attempts = 3;
				ota_state = FAILED_RECOVERY;
			}
*/
			break;

		case OTA_SETUP_DONE:
			esp_restart();
			break;

		case FAILED_RECOVERY:

			//
			esp_restart();

			break;

		} // end switch
		vTaskDelay(pdMS_TO_TICKS(1000));
	}
	vTaskDelete(NULL);
}

void app_main() {
	ESP_LOGI(TAG, "START MAIN");

	/*meowchine1 allowed log*/
	esp_log_level_set("*", ESP_LOG_ERROR); // По умолчанию только ошибки
	 
	esp_log_level_set("MAIN:", ESP_LOG_INFO);
	esp_log_level_set("wifi_prph_coex", ESP_LOG_DEBUG);
	esp_log_level_set("wifi_prph_coex", ESP_LOG_INFO);
	// esp_log_level_set("GATT", ESP_LOG_INFO);
	esp_log_level_set("HTTP", ESP_LOG_DEBUG);
	esp_log_level_set("DISP", ESP_LOG_DEBUG);
	esp_log_level_set("GATT", ESP_LOG_DEBUG);
	// esp_log_level_set("WALTER", ESP_LOG_DEBUG);
	esp_log_level_set("WalterModem", ESP_LOG_DEBUG);
	/*dimerm logs*/
	// esp_log_level_set("ble_cent", ESP_LOG_DEBUG);

	//	esp_log_level_set("aspep", ESP_LOG_DEBUG);
	esp_log_level_set("DATA", ESP_LOG_DEBUG);
	esp_log_level_set("LTE", ESP_LOG_DEBUG);
	esp_log_level_set("NETWORK", ESP_LOG_DEBUG);
	//	esp_log_level_set("MY_GPIO", ESP_LOG_DEBUG);
	//	esp_log_level_set("COMMAND", ESP_LOG_DEBUG);
	//	esp_log_level_set("MEM", ESP_LOG_INFO);
	//	esp_log_level_set("UnixTime", ESP_LOG_INFO);
	esp_log_level_set("TIME", ESP_LOG_INFO);
	esp_log_level_set("NVS", ESP_LOG_INFO);
	//	esp_log_level_set("CALIB", ESP_LOG_INFO);
	// esp_log_level_set("MAXDATA", ESP_LOG_DEBUG);
	// esp_log_level_set("esp_netif_handlers", ESP_LOG_WARN);
	// esp_log_level_set("WIFI", ESP_LOG_WARN);
	// esp_log_level_set("wifi", ESP_LOG_WARN);
	// esp_log_level_set("esp_netif_lwip", ESP_LOG_WARN);
	// esp_log_level_set("event", ESP_LOG_WARN);

	// Memory usage debug
	// ESP_LOGI("MEM", "Heap before CALIB init: %d",
	// esp_get_free_heap_size()); ESP_LOGI("MEM", "DMA heap: %d",
	// heap_caps_get_free_size(MALLOC_CAP_DMA)); ESP_LOGI("MEM", "Largest
	// DMA block: %d", heap_caps_get_largest_free_block(MALLOC_CAP_DMA));

	init_timezone_texas_central();
	my_gpio_init();
	calib_init();
	xTaskCreatePinnedToCore(guiTask, "gui", 8092, NULL, 0, NULL, 1);
	mcp_uart_init();
	xTaskCreate(mcp_transaction_task, "mcp_transaction_task", 3072, NULL, 3,
				NULL);

	if (!lte_main()) {
		ESP_LOGE(TAG, "LTE init failed ");
		esp_restart();
	}

	if (!ble_wifi_coex_init()) {
		ESP_LOGE(TAG, "BLE/WiFi coexist init failed ");
		esp_restart();
	}

	if (nvs_init() != ESP_OK) {
		ESP_LOGE(TAG, "NVS init failed ");
		esp_restart();
	}

	nvs_get_firmware_version();
	call_update_wifi_credentials();
	BaseType_t xReturned = xTaskCreate(
		check_ota_updates_task, "check_ota_updates_task", 8192, NULL, 5, NULL);

	if (xReturned != pdPASS) {
		ESP_LOGE(TAG, "Failed to create check_ota_updates_task");
	}

	xReturned = xTaskCreate(send_ble_task, "ble_sender_task", 6200, NULL, 5,
							&ble_TaskHandle);
	if (xReturned != pdPASS) {
		ESP_LOGE(TAG, "Failed to create send_ble_task");
	}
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

	lv_color_t *buf1 =
		heap_caps_malloc(DISP_BUF_SIZE * sizeof(lv_color_t), MALLOC_CAP_DMA);

	assert(buf1 != NULL);

	/* Use double buffered when not working with monochrome displays */
#ifndef CONFIG_LV_TFT_DISPLAY_MONOCHROME
	lv_color_t *buf2 =
		heap_caps_malloc(DISP_BUF_SIZE * sizeof(lv_color_t), MALLOC_CAP_DMA);
	assert(buf2 != NULL);
#else
	static lv_color_t *buf2 = NULL;
#endif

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
		/* Delay 1 tick (assumes FreeRTOS tick is 10ms */
		vTaskDelay(pdMS_TO_TICKS(10));

		/* Try to take the semaphore, call lvgl related function on success
		 */
		if (pdTRUE == xSemaphoreTake(xGuiSemaphore, portMAX_DELAY)) {
			lv_timer_handler();
			xSemaphoreGive(xGuiSemaphore);
		}
	}

	/* A task should NEVER return */
	free(buf1);
#ifndef CONFIG_LV_TFT_DISPLAY_MONOCHROME
	free(buf2);
#endif
	vTaskDelete(NULL);
}

static void create_demo_application(void) {
	/* When using a monochrome display we only show "Hello World" centered
	 * on the screen */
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
