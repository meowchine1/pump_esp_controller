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
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../components/my_ble/bleprph.h"
#include "../components/my_lte/my_lte.h"
#include "core/lv_obj.h"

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
#include "freertos/idf_additions.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

// #include "lvgl.h"
#include "data_proc.h"
#include "disp_proc.h"
#include "lvgl_helpers.h"

#include "my_gpio.h"
#include "my_lte.h"
#include "my_nvs.h"
#include "my_ota.h"
#include "my_wifi.h"
#include "pump_data.h"
#include "ui/ui.h"
#include "wifi_types.h"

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

// #define ORBIC
// #define WALTER

bool walter_mode = true; // Нужно динамически в коде определять наличие Walter и
						 // для него работать по LTE

// extern request_status_t Requested;
uint32_t *user_data;
extern uint16_t ZeroL;
extern uint16_t AvLinear;
extern void calib_init(void);

/*
extern "C" bool verify_updates(void);
extern "C" bool download_firmware_ota(size_t *firmware_size);
*/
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

enum OTA_status_t {
	WAIT_UPDATES,
	START_UPDATE,
	APPLY_NEW_FIRMWARE

};

// TASKS
void check_ota_updates_task(void *pvParameter) {
	(void)pvParameter;
	bool ret = false;
	enum OTA_status_t ota_state = WAIT_UPDATES;
	enum OTA_Server_return_t ota_ret = NO_UPDATES;
	int8_t timeout = 50;
	
	lte_get_all_server_data();

	for (;;) {

		switch (ota_state) {

		case WAIT_UPDATES: {
			// Ждём между проверками сервера
			vTaskDelay(pdMS_TO_TICKS(5000));

			// Обнулим результат по умолчанию — чтобы не полагаться на старое
			// значение
			ota_ret = NO_UPDATES;

			if (walter_mode) {
				ota_ret = lte_check_ota_updates();
			} else {

				ota_ret = esp_wifi_check_ota_updates();
			}

			// Если есть апдейт — сразу идём в состояние обновления
			if (ota_ret == UPDATES) {
				ESP_LOGI(TAG, "updates exist");
				ota_state = START_UPDATE;
				timeout = 50;
				break;
			}

			// Ошибка — уменьшаем таймаут, если накопилось слишком много ошибок
			// — перезагрузка
			if (ota_ret != NO_UPDATES) {
				timeout--;
				ESP_LOGW(TAG, "check_ota_updates returned ERROR, timeout=%d",
						 timeout);
				if (timeout <= 0) {
					ESP_LOGE(TAG,
							 "check_ota_updates failed after few attempts");
					esp_restart();
				}
			} else {
				ESP_LOGI(TAG, "no updates");
				// Ничего нового — сбрасываем таймаут и ждём следующего цикла
				timeout = 50;
			}
			break;
		}

		case START_UPDATE: {
			// #ifdef WALTER
			if (walter_mode) {
				// Инициализируем Wi-Fi (если требуется) и ждём его готовности
				esp_wifi_init_sta();
				timeout = 50;
				ESP_LOGI(TAG, "Wait starting esp wifi ... ");
				while (!esp_wifi_get_wifi_state() && timeout-- > 0) {
					vTaskDelay(pdMS_TO_TICKS(500));
				}
				if (timeout <= 0) {
					ESP_LOGE(TAG, "WiFi start timeout");
					ota_state = WAIT_UPDATES;
					break;
				}
			}
			// #endif
			//  Попытки скачать
			{
				bool ok = false;
				for (uint8_t attempt = 0; attempt < 5; attempt++) {
					ret = download_firmware_to_spiffs();
					if (ret) {
						ok = true;
						ota_state = WAIT_UPDATES; // APPLY_NEW_FIRMWARE;
						break;
					}
					vTaskDelay(pdMS_TO_TICKS(500));
				}

				if (!ok) {
					ESP_LOGE(TAG, "download_firmware failed");
					ota_state = WAIT_UPDATES;
				}
			}
			break;
		}

		case APPLY_NEW_FIRMWARE: {

			ESP_LOGI(TAG, "SHA OK, applying update...");

			const esp_partition_t *ota_part =
				esp_ota_get_next_update_partition(NULL);
			if (ota_part) {
				// На всякий случай — убедиться, что OTA завершён корректно.
				// Если esp_ota_end не вызывается внутри
				// download_firmware_ota, его нужно вызвать здесь, имея
				// доступ к ota_handle. Я предполагаю, что
				// download_firmware_ota корректно завершил OTA.
				if (esp_ota_set_boot_partition(ota_part) == ESP_OK) {
					ESP_LOGW(TAG, "Rebooting into new firmware");
					esp_restart();
				} else {
					ESP_LOGE(TAG, "esp_ota_set_boot_partition failed");
					ota_state = WAIT_UPDATES;
				}
			} else {
				ESP_LOGE(TAG, "No next OTA partition found");
				ota_state = WAIT_UPDATES;
			}

			break;
		}

		default:
			// На будущее — если добавятся состояния, чтобы компилятор не
			// жаловался
			ESP_LOGW(TAG, "Unhandled ota_state %d", ota_state);
			ota_state = WAIT_UPDATES;
			break;
		} // switch

		// Небольшая пауза между итерациями цикла (защита от busy-loop)
		vTaskDelay(pdMS_TO_TICKS(500));
	} // for

	vTaskDelete(NULL);
}

void check_ota_updates_step(void) {
	static enum OTA_status_t ota_state = WAIT_UPDATES;
	static int8_t timeout = 50;

	bool ret = false;
	enum OTA_Server_return_t ota_ret = NO_UPDATES;

	switch (ota_state) {

	case WAIT_UPDATES: {

		vTaskDelay(pdMS_TO_TICKS(5000));

		ota_ret = NO_UPDATES;

		// #ifdef ORBIC
		if (walter_mode) {

		} else {
			ota_ret = esp_wifi_check_ota_updates();
		}

		// #endif

		// #ifdef WALTER

		ota_ret = lte_check_ota_updates();
		// #endif
		if (walter_mode) {
			if (ota_ret == UPDATES) {
				ESP_LOGI(TAG, "Start downloading updates");
				ota_state = START_UPDATE;
				timeout = 50;
				break;
			}
		}

		if (ota_ret != NO_UPDATES) {
			timeout--;
			ESP_LOGW(TAG, "check_ota_updates returned ERROR, timeout=%d",
					 timeout);
			if (timeout <= 0) {
				ESP_LOGE(TAG, "check_ota_updates failed after few attempts");
				esp_restart();
			}
		} else {
			ESP_LOGI(TAG, "No updates");
			timeout = 50;
		}
		break;
	}

	case START_UPDATE: {

		// #ifdef WALTER
		if (walter_mode) {
			esp_wifi_init_sta();
			timeout = 50;

			ESP_LOGI(TAG, "Wait starting esp wifi ... ");
			while (!esp_wifi_get_wifi_state() && timeout-- > 0) {
				vTaskDelay(pdMS_TO_TICKS(500));
			}

			if (timeout <= 0) {
				ESP_LOGE(TAG, "WiFi start timeout");
				ota_state = WAIT_UPDATES;
				break;
			}
		}
		// #endif

		bool ok = false;
		for (uint8_t attempt = 0; attempt < 5; attempt++) {
			ret = download_firmware_to_spiffs();
			if (ret) {
				ok = true;
				ota_state = APPLY_NEW_FIRMWARE;
				break;
			}
			vTaskDelay(pdMS_TO_TICKS(500));
		}

		if (!ok) {
			ESP_LOGE(TAG, "download_firmware failed");
			ota_state = WAIT_UPDATES;
		}
		break;
	}

	case APPLY_NEW_FIRMWARE: {

		ESP_LOGI(TAG, "SHA OK, applying update...");

		const esp_partition_t *ota_part =
			esp_ota_get_next_update_partition(NULL);

		if (ota_part) {
			if (esp_ota_set_boot_partition(ota_part) == ESP_OK) {
				ESP_LOGW(TAG, "Rebooting into new firmware");
				esp_restart();
			} else {
				ESP_LOGE(TAG, "esp_ota_set_boot_partition failed");
				ota_state = WAIT_UPDATES;
			}
		} else {
			ESP_LOGE(TAG, "No next OTA partition found");
			ota_state = WAIT_UPDATES;
		}
		break;
	}

	default:
		ESP_LOGW(TAG, "Unhandled ota_state=%d", ota_state);
		ota_state = WAIT_UPDATES;
		break;
	}
}
static lv_color_t *buf1;
static lv_color_t *buf2;

void app_main() {
	ESP_LOGI(TAG, "START MAIN");
	// ранний инит буфера, иначе непрерывной памяти не хватает
	buf1 = heap_caps_malloc(DISP_BUF_SIZE * sizeof(lv_color_t),
							MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);

	assert(buf1 != NULL);

	buf2 = heap_caps_malloc(DISP_BUF_SIZE * sizeof(lv_color_t),
							MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
	assert(buf2 != NULL);

	// только ДЛЯ ДЕБАГА
	vTaskDelay(pdMS_TO_TICKS(1500));

	/*meowchine1 allowed log*/
	esp_log_level_set("*", ESP_LOG_ERROR); // По умолчанию только ошибки

	esp_log_level_set("MAIN:", ESP_LOG_INFO);
	// esp_log_level_set("MAIN:", ESP_LOG_WARN);
	//  esp_log_level_set("wifi_prph_coex", ESP_LOG_DEBUG);
	//  esp_log_level_set("wifi_prph_coex", ESP_LOG_INFO);

	esp_log_level_set("OTA", ESP_LOG_INFO);
	esp_log_level_set("ESP WIFI", ESP_LOG_INFO);
	// esp_log_level_set("LTE", ESP_LOG_DEBUG);
	esp_log_level_set("LTE", ESP_LOG_INFO);
	esp_log_level_set("BLE", ESP_LOG_INFO);
	// esp_log_level_set("GATT", ESP_LOG_INFO);

	esp_log_level_set("DISP", ESP_LOG_DEBUG);
	// esp_log_level_set("GATT", ESP_LOG_DEBUG);
	//  esp_log_level_set("WALTER", ESP_LOG_DEBUG);
	// esp_log_level_set("WalterModem", ESP_LOG_DEBUG);
	/*dimerm logs*/
	// esp_log_level_set("ble_cent", ESP_LOG_DEBUG);

	//	esp_log_level_set("aspep", ESP_LOG_DEBUG);
	esp_log_level_set("DATA", ESP_LOG_DEBUG);

	//	esp_log_level_set("MY_GPIO", ESP_LOG_DEBUG);
	//	esp_log_level_set("COMMAND", ESP_LOG_DEBUG);
	//	esp_log_level_set("MEM", ESP_LOG_INFO);
	//	esp_log_level_set("UnixTime", ESP_LOG_INFO);
	esp_log_level_set("TIME", ESP_LOG_INFO);
	// esp_log_level_set("NVS", ESP_LOG_INFO);
	//	esp_log_level_set("CALIB", ESP_LOG_INFO);
	//  esp_log_level_set("MAXDATA", ESP_LOG_DEBUG);
	//  esp_log_level_set("esp_netif_handlers", ESP_LOG_WARN);
	//  esp_log_level_set("WIFI", ESP_LOG_WARN);
	//  esp_log_level_set("wifi", ESP_LOG_WARN);
	//  esp_log_level_set("esp_netif_lwip", ESP_LOG_WARN);
	//  esp_log_level_set("event", ESP_LOG_WARN);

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

	if (!ble_init()) {
		ESP_LOGE(TAG, "BLE init failed ");
		// esp_restart();
	} else {
		ESP_LOGI(TAG, "BLE init successed ");
		if (!create_ble_task()) {
			ESP_LOGE(TAG, "create_ble_task failed ");
			/*esp_restart();*/
		}
		ESP_LOGI(TAG, "Created BLE TASK");
	}

	// #ifdef WALTER
	if (walter_mode) {
		if (!lte_init()) {
			walter_mode = false; // ошибка инициализации, переход на
								 // альтернативный режим wifi esp
			ESP_LOGE(TAG, "LTE init failed ");
			// esp_restart();
		} /*else {

			lte_get_all_server_data();
		}*/
	}
	// #endif

	// #ifdef ORBIC
	if (walter_mode) {
	} else {
		esp_wifi_init_sta();
	}
	// #endif

	BaseType_t xReturned = xTaskCreate(
		check_ota_updates_task, "check_ota_updates_task", 8192, NULL, 5, NULL);

	if (xReturned != pdPASS) {
		ESP_LOGE(TAG, "Failed to create HTTP check_ota_updates_task %d",
				 xReturned);
	}

	/*if (nvs_init() != ESP_OK) {
		ESP_LOGE(TAG, "NVS init failed ");
		esp_restart();
	}*/

	// nvs_get_firmware_version();

	// update_wifi_credentials();

	while (1) {
		check_ota_updates_step();
		vTaskDelay(500);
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

	/*lv_color_t *buf1 =
		heap_caps_malloc(DISP_BUF_SIZE * sizeof(lv_color_t), MALLOC_CAP_DMA);

	assert(buf1 != NULL)*/
	;

	/* Use double buffered when not working with monochrome displays */
#ifndef CONFIG_LV_TFT_DISPLAY_MONOCHROME
	/*lv_color_t *buf2 =
		heap_caps_malloc(DISP_BUF_SIZE * sizeof(lv_color_t), MALLOC_CAP_DMA);
	assert(buf2 != NULL);*/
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
