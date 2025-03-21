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

//#include "core/lv_event.h"
#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_freertos_hooks.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_log.h"

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "ui/ui.h"
#include "aspep.h"
#include "lvgl.h"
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
#define TAG                     "LVGL"
#define LV_TICK_PERIOD_MS       1
#define portTICK_RATE_MS        30
// #define fwef CONFIG_LV_HOR_RES_MAX
#define TAG_LVGL                     "LVGL"
extern request_status_t Requested;
uint32_t  * user_data;
extern uint16_t ZeroL;
extern uint16_t AvLinear;

/**********************
 *  STATIC PROTOTYPES
 **********************/
static void lv_tick_task(void *arg);
static void guiTask(void *pvParameter);
static void create_demo_application(void);
/**********************
 *   UART PREPARE
 **********************/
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

 void btnStart_event_handler(lv_event_t * e) {
	 static uint32_t color = 0xFF0000;
	 static uint8_t state_start = 1;
     switch (state_start) {
	 case 1:
		 Requested.command = 0x0002;
		 state_start = 0;
	 break;
	 case 0:
		 Requested.command = 0x0200;
		 state_start = 1;
	 break;
	 }
     Requested.status = COMMAND_REQUESTED;
	 color = 0xFFFF00 - color;
 //    lv_obj_set_style_border_color(ui_StartMotorBtn, lv_color_hex(color), LV_PART_MAIN | LV_STATE_DEFAULT);
     if (color == 0xFF0000){
		     lv_label_set_text(ui_StartMotorLbl, "START\nMOTOR");
	 }else{
		     lv_label_set_text(ui_StartMotorLbl, "STOP\nMOTOR");
	 }
     ESP_LOGD(TAG_LVGL, "PRESSED START 0x%04X color 0x%08X !!!!!!!!!",(unsigned int)Requested.command, (unsigned int)color);
   }
   
void btnValve1_event_handler(lv_event_t * e){
	 static uint32_t color = 0x00FF00;
     static uint8_t state_Valve1 = 1;
     switch (state_Valve1) {
	 case 1:
		 Requested.command = 0x0004;
		 state_Valve1 = 0;
	 break;
	 case 0:
		 Requested.command = 0x0400;
		 state_Valve1 = 1;
	 break;
	 }
     Requested.status = COMMAND_REQUESTED;
     color = 0xFFFF00 - color;
 //    lv_obj_set_style_border_color(ui_Valve1Btn, lv_color_hex(color), LV_PART_MAIN | LV_STATE_DEFAULT);

     ESP_LOGD(TAG_LVGL, "PRESSED VALVE 1 0x%04X color 0x%08X !!!!!!!!!", (unsigned int)Requested.command, (unsigned int)color);
}

void btnValve2_event_handler(lv_event_t * e){
	 static uint32_t color = 0x00FF00;
     static uint8_t state_Valve2 = 1;
     switch (state_Valve2) {
	 case 1:
		 Requested.command = 0x0008;
		 state_Valve2 = 0;
	 break;
	 case 0:
		 Requested.command = 0x0800;
		 state_Valve2 = 1;
	 break; 
     }
     Requested.status = COMMAND_REQUESTED;
     color = 0xFFFF00 - color;
//     lv_obj_set_style_border_color(ui_Valve2Btn, lv_color_hex(color), LV_PART_MAIN | LV_STATE_DEFAULT);

     ESP_LOGD(TAG_LVGL, "PRESSED VALVE 2 0x%04X color 0x%08X !!!!!!!!!", (unsigned int)Requested.command, (unsigned int)color);
}

void btnZeroLinear_event_handler(lv_event_t * e){
	ZeroL = AvLinear + 255; //offset to noise derivation
	Requested.command = 0x0100;
    Requested.status = COMMAND_REQUESTED;
	
	}
	
/**********************
 *   APPLICATION MAIN
 **********************/

void app_main() {
	//uart init and start data receive from MCDSK based board 
	mcp_init();
	xTaskCreate(mcp_read_task, "uart_read_task", 4096, NULL, configMAX_PRIORITIES - 25, NULL);
	//xTaskCreate(aspep_task, "aspep_task", 4096, NULL, configMAX_PRIORITIES - 2, NULL);

	/* If you want to use a task to create the graphic, you NEED to create a
	 * Pinned task Otherwise there can be problem such as memory corruption and
	 * so on. NOTE: When not using Wi-Fi nor Bluetooth you can pin the guiTask
	 * to core 0 */
	xTaskCreatePinnedToCore(guiTask, "gui", 4096 * 2, NULL, 0, NULL, 1);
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
	disp_drv.rotated = 1;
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

		/* Try to take the semaphore, call lvgl related function on success */
		if (pdTRUE == xSemaphoreTake(xGuiSemaphore, portMAX_DELAY)) {
			lv_task_handler();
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
