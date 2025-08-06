#include "disp_proc.h"
#include "aspep.h"
#include "core/lv_obj.h"
#include "data_proc.h"
#include "esp_log.h"
#include "screens/ui_screenCalib.h"
#include "screens/ui_screenPump.h"
#include "ui.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "nvs_flash.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "core/lv_obj.h"

#include "my_http.h"
 #include "pump_data.h"

#define NVS_STORAGE_NAMESPACE "storage"
#define TAG "DISP"

esp_err_t SavePressCalib(uint16_t value);
esp_err_t ReadPressCalib(uint16_t* value);

extern request_status_t Requested;
extern uint16_t ZeroL, AvLinear;
extern aspep_t aspep_packet;
extern uint32_t millis(void);
extern uint16_t CrossState;
extern uint16_t DispState;
extern uint16_t ButtonState;
extern UiData_t ui_data;
extern uint16_t mc_reg_value;
extern uint16_t temp_pressure;
uint8_t state_lvgl_screens = 0;
extern bool calib_pressure_editing;
uint16_t PressCalib = 0; 
uint16_t psi_input = 0;
 
extern bool MaxPressureFlag;
extern bool executed;


// wifi new
extern esp_err_t connect_to_wifi(const char *ssid, const char *password);
extern void wifi_scan(wifi_ap_record_t *wifi_list, uint16_t *ap_count);
extern esp_err_t get_password_by_ssid(const char *ssid, char *password_out, size_t maxlen);

typedef struct {
    lv_obj_t *btn;
    lv_obj_t *label;        // Можно NULL, если надпись не меняется
    const char *text_on;
    const char *text_off;
    uint16_t bit_mask;
} ButtonMap;

/*#define BUTTON_COUNT 3
static ButtonMap button_map[BUTTON_COUNT];

void init_button_map(void) {
    button_map[0] = (ButtonMap){ ui_StartMotorBtn, ui_StartMotorLbl, "STOP\nMOTOR", "START\nMOTOR", ButtonMotorDisp };
    button_map[1] = (ButtonMap){ ui_Valve1Btn, NULL, NULL, NULL, ButtonElongDisp };
    button_map[2] = (ButtonMap){ ui_Valve2Btn, NULL, NULL, NULL, ButtonRetractDisp };
}

void UpdateButtonUIStates(void) {
    for (size_t i = 0; i < BUTTON_COUNT; ++i) {
        if (lv_obj_has_state(button_map[i].btn, LV_STATE_CHECKED)) {
            SET_BIT(CrossState, button_map[i].bit_mask);
        } else {
            CLEAR_BIT(CrossState, button_map[i].bit_mask);
        }
    }
}

void UpdateButtonFromController(uint16_t new_state) {
    if (DispState == new_state)
        return;

    for (size_t i = 0; i < BUTTON_COUNT; ++i) {
        bool is_set = READ_BIT(new_state, button_map[i].bit_mask);
        if (is_set) {
            SET_BIT(DispState, button_map[i].bit_mask);
            lv_obj_set_style_border_color(button_map[i].btn, lv_color_hex(0x00FF00), LV_PART_MAIN | LV_STATE_DEFAULT);
            if (button_map[i].label && button_map[i].text_on)
                lv_label_set_text(button_map[i].label, button_map[i].text_on);
        } else {
            CLEAR_BIT(DispState, button_map[i].bit_mask);
            lv_obj_set_style_border_color(button_map[i].btn, lv_color_hex(0xFF0000), LV_PART_MAIN | LV_STATE_DEFAULT);
            if (button_map[i].label && button_map[i].text_off)
                lv_label_set_text(button_map[i].label, button_map[i].text_off);
        }
    }

    ESP_LOGD(TAG, "DispState %04X new_state %04X", DispState, new_state);
}
*/
void btn_event_handler(TouchButtonType btn_code) {
	/*  if (btn_code >= 1 && btn_code <= BUTTON_COUNT) {
		  uint16_t bit_mask = button_map[btn_code - 1].bit_mask;

		  // Инвертировать бит: если был установлен — сбросится, если не был —
	   установится ButtonState ^= bit_mask;
  */
	switch (btn_code) {

	case Touch_Calib_Save:
    esp_err_t save_ret = SavePressCalib(PressCalib);
    if (save_ret == ESP_OK) {
        printf("PressCalib сохранен: %d\n", PressCalib);
        lv_obj_set_style_text_color(ui_lblPressureCalib, lv_color_hex(0x00FF00), LV_PART_MAIN | LV_STATE_DEFAULT);
    } else {
        printf("Ошибка при сохранении PressCalib: %s\n", esp_err_to_name(save_ret));
        lv_obj_set_style_text_color(ui_lblPressureCalib, lv_color_hex(0x000000), LV_PART_MAIN | LV_STATE_DEFAULT);
    }
		break;
	default:
		//Requested.command = btn_code << 1;
		//mc_reg_value = MC_REG_CROSS_STATE;
		//Requested.status = COMMAND_REQUESTED;
		send_command(mc_reg_value, btn_code << 1);
		break;
	}
	ESP_LOGD(TAG, "Reg 0x%04X Btn 0x%04X", mc_reg_value, btn_code);
	//  }
}
/*void btnZeroLinear(void) {
  ZeroL = AvLinear;
  SET_BIT(ButtonState, ZeroLinear_cmd);
  Requested.command = ButtonState;
  Requested.status = COMMAND_REQUESTED;
}*/

void ChangeButtonsStates(void) {
    static uint16_t prev_button_state = 0xFFFF; // любое невозможное значение для гарантированного первого обновления
    static uint16_t temp_elong = 0;

    // Обновляем только при изменении
    if (ui_data.button_state == prev_button_state)
        return;  // Ничего не менялось — выходим

    prev_button_state = ui_data.button_state; // Сохраняем новое состояние

    // START/STOP MOTOR
    if (READ_BIT(ui_data.button_state, ButtonMotorDisp) == ButtonMotorDisp) {
        lv_obj_set_style_border_color(ui_StartMotorBtn, lv_color_hex(0x00FF00), LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_label_set_text(ui_StartMotorLbl, "STOP\nMOTOR");
    } else {
        lv_obj_set_style_border_color(ui_StartMotorBtn, lv_color_hex(0xFF0000), LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_label_set_text(ui_StartMotorLbl, "START\nMOTOR");
    }

    // ELONG BUTTON (с временным флагом temp_elong)
    if (READ_BIT(ui_data.button_state, ButtonElongDisp) == ButtonElongDisp) {
        if ((temp_elong & ButtonElongDisp) == 0) {
            temp_elong |= ButtonElongDisp;
            ESP_LOGD(TAG, "ButtonElongDispUP temp_elong %d", temp_elong);
            lv_obj_set_style_border_color(ui_Valve1Btn, lv_color_hex(0xFF0000), LV_PART_MAIN | LV_STATE_DEFAULT);
        }
    } else {
        if (READ_BIT(temp_elong, ButtonElongDisp) == ButtonElongDisp) {
            CLEAR_BIT(temp_elong, ButtonElongDisp);
            ESP_LOGD(TAG, "ButtonElongDispDOWN temp_elong %d", temp_elong);
            lv_obj_set_style_border_color(ui_Valve1Btn, lv_color_hex(0x00FF00), LV_PART_MAIN | LV_STATE_DEFAULT);
        }
    }

    // RETRACT BUTTON
    if (READ_BIT(ui_data.button_state, ButtonRetractDisp) == ButtonRetractDisp) {
        lv_obj_set_style_border_color(ui_Valve2Btn, lv_color_hex(0xFF0000), LV_PART_MAIN | LV_STATE_DEFAULT);
    } else {
        lv_obj_set_style_border_color(ui_Valve2Btn, lv_color_hex(0x00FF00), LV_PART_MAIN | LV_STATE_DEFAULT);
    }

    ESP_LOGD(TAG, "DispState %04X", ui_data.button_state);
}


void btn_calib_pressure(void) {
		calib_pressure_editing = 1;
	    lv_obj_set_style_text_color(ui_lblPressureCalib, lv_color_hex(0xFF0000), LV_PART_MAIN | LV_STATE_DEFAULT);
		lv_label_set_text(uic_lblPressureCalib,"0");
 		psi_input = 0;
 		lv_obj_clear_flag(ui_pnlDigNum, LV_OBJ_FLAG_HIDDEN);     /// Flags
}

void digit_enter(uint16_t to_MC){
	    lv_obj_set_style_text_color(ui_lblPressureCalib, lv_color_hex(0x0000FF), LV_PART_MAIN | LV_STATE_DEFAULT);
		calib_pressure_editing = 0;
		Requested.command = to_MC;  //ошибка протокола TODO:
		//PressCalib = Requested.command;
		//mc_reg_value = MC_REG_OIL_PRESSURE;
		//Requested.status = COMMAND_REQUESTED;
		send_command(MC_REG_CROSS_STATE, Requested.command);

}

void SetCalibValue(void *arg) {
	uint16_t psi_input = *(uint16_t *)arg; // Приводим void * к uint16_t *
	char str[64] = {};
	if (psi_input > 20000) {
		sprintf(str, "*****");
		psi_input = 0;
	} else {
		sprintf(str, "%d", psi_input);
	}
	lv_label_set_text(uic_lblPressureCalib, str);
}

void btn_digit_pressure(uint8_t digit) {
	if (digit < 10) {
		psi_input = (psi_input * 10) + digit;
	} else if (digit == 10) { // BKSP
		psi_input = psi_input / 10;
	} else if (digit == 11) { // ENTER
		digit_enter((psi_input));
		lv_obj_add_flag(ui_pnlDigNum, LV_OBJ_FLAG_HIDDEN);     /// Flags
	}
	lv_async_call(SetCalibValue, &psi_input);
	temp_pressure = psi_input;
}

// Функция для сохранения значения PressCalib в NVS
esp_err_t SavePressCalib(uint16_t value) {
    nvs_handle_t my_handle;
    esp_err_t err = nvs_open(NVS_STORAGE_NAMESPACE, NVS_READWRITE, &my_handle);
    if (err != ESP_OK) {
        return err; // Ошибка при открытии NVS
    }

    err = nvs_set_u16(my_handle, "PressCalib", value);
    if (err != ESP_OK) {
        nvs_close(my_handle);
        return err; // Ошибка при записи
    }

    err = nvs_commit(my_handle); // Сохранение изменений
    nvs_close(my_handle); // Закрытие NVS
    return err;
}
void calib_init(void){
	// Инициализация NVS
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);
	ReadPressCalib( &PressCalib);
}
// Функция для чтения значения PressCalib из NVS
esp_err_t ReadPressCalib(uint16_t* value) {
    nvs_handle_t my_handle;
    esp_err_t err = nvs_open(NVS_STORAGE_NAMESPACE, NVS_READONLY, &my_handle);
    if (err != ESP_OK) {
        return err; // Ошибка при открытии NVS
    }

    //size_t required_size = sizeof(uint16_t);
    err = nvs_get_u16(my_handle, "PressCalib", value);
    if (err == ESP_OK) {
        // Успешно прочитано
    } else if (err == ESP_ERR_NVS_NOT_FOUND) {
        // Ключ не найден, можно установить значение по умолчанию
        *value = 7000; // Значение по умолчанию
    }

    nvs_close(my_handle); // Закрытие NVS
    return err;
}
