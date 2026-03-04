/*
 * my_gpio.c
 *
 *  Created on: 14 авг. 2025 г.
 *      Author: dimer
 */

#include "my_gpio.h"
#include "disp_proc.h"
#include "data_proc.h"
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "bleprph.h"
// ====== Настройки GPIO ====== 
/* ORBIC PCB
GPIO_NUM_41 // CH_D
GPIO_NUM_40 // CH_C
GPIO_NUM_39 // CH_B
GPIO_NUM_42 // CH_A
*/

/*
Программирование приемника:
Режим 1
Очистка - нажать на кнопку 8 раз для входа в программирование
Выбор режима 1 - один раз нажать на кнопку и сразу нажать на любую кнопку пульта
Привязка пульта прошла в момент нажатия кнопки на нем
*/

#if CONFIG_SPIRAM_MODE_QUAD   // плата WALTER с QSPI PSRAM

#define REM_START  GPIO_NUM_42
#define REM_ELONG  GPIO_NUM_40
#define REM_RETRA  GPIO_NUM_39
#define REM_RESRV  GPIO_NUM_41

#else                        // плата ORBIC с OPI PSRAM

#define REM_START  GPIO_NUM_41
#define REM_ELONG  GPIO_NUM_39
#define REM_RETRA  GPIO_NUM_42
#define REM_RESRV  GPIO_NUM_40

#endif

static const char *TAG = "MY_GPIO";

// Очередь для передачи событий из ISR в задачу
static QueueHandle_t gpio_evt_queue = NULL;

// ====== ISR ======
static void IRAM_ATTR gpio_isr_handler(void *arg)
{
    gpio_num_t pin = (gpio_num_t)arg;
    // Передаём номер пина в очередь
    xQueueSendFromISR(gpio_evt_queue, &pin, NULL);
}

// ====== Задача обработки событий GPIO ======
static void gpio_task(void *arg) {
	gpio_num_t pin;
	while(1) {
		if (xQueueReceive(gpio_evt_queue, &pin, portMAX_DELAY)) {
			int level = gpio_get_level(pin);
			ESP_LOGI(TAG, "GPIO %d changed to level %d", pin, level);
			// Здесь можно добавить вашу логику обработки
			if ((dallas_key != 0) || (get_valid_battery_flag())) {
				if (level) {
					switch (pin) {
					case REM_START: // CH_A
						//btn_event_handler(Touch_Motor);
						send_command(MC_REG_CROSS_STATE, Touch_Motor);
						break;
	
					case REM_ELONG: // CH_C
						//btn_event_handler(Touch_Elong);
						send_command(MC_REG_CROSS_STATE, Touch_Elong);
						break;
	
					case REM_RETRA: // CH_D
						//btn_event_handler(Touch_Retract);
						send_command(MC_REG_CROSS_STATE, Touch_Retract);
						break;
	
					case REM_RESRV: // CH_B
						// btn_event_handler(Touch_CaliMotor);
						break;
					default:
					break;
					}
				}
			}
		}
		vTaskDelay(pdMS_TO_TICKS(50));
	}
}

// ====== Настройка GPIO и прерываний ======
static void setup_gpio_interrupts(void)
{
    gpio_config_t io_conf = {
        .intr_type = GPIO_INTR_ANYEDGE,   // Прерывание по фронту и спаду
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE
    };

    gpio_num_t pins[] = {REM_START, REM_ELONG, REM_RETRA, REM_RESRV};
    const size_t pin_count = sizeof(pins) / sizeof(pins[0]);

    for (size_t i = 0; i < pin_count; i++) {
        io_conf.pin_bit_mask = (1ULL << pins[i]);
        esp_err_t ret = gpio_config(&io_conf);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Failed to config GPIO %d, err=0x%x", pins[i], ret);
        }
    }

    // Инициализация службы ISR
    gpio_install_isr_service(0);
    for (size_t i = 0; i < pin_count; i++) {
        gpio_isr_handler_add(pins[i], gpio_isr_handler, (void *)pins[i]);
    }

    ESP_LOGI(TAG, "GPIO interrupts initialized");
}

// ====== Публичная функция ======
void my_gpio_init(void)
{
    gpio_evt_queue = xQueueCreate(10, sizeof(gpio_num_t));
    if (gpio_evt_queue == NULL) {
        ESP_LOGE(TAG, "Failed to create GPIO event queue");
        return;
    }

    setup_gpio_interrupts();

    // Настройка выходных GPIO: IO4, IO5, IO15, IO16
 /*   gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << GPIO_NUM_4) | 
                        (1ULL << GPIO_NUM_5) | 
                        (1ULL << GPIO_NUM_15) | 
                        (1ULL << GPIO_NUM_16),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    gpio_config(&io_conf);

    // Устанавливаем низкий уровень на этих пинах
    gpio_set_level(GPIO_NUM_4, 0);
    gpio_set_level(GPIO_NUM_5, 0);
    gpio_set_level(GPIO_NUM_15, 0);
    gpio_set_level(GPIO_NUM_16, 0);
*/
    // Создаём задачу для обработки событий GPIO
    xTaskCreate(gpio_task, "gpio_task", 3072, NULL, 10, NULL);
}
