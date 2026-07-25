#include "disp_proc.h"
#include "aspep.h"
#include "core/lv_obj.h"
#include "data_proc.h"
#include "esp_log.h"
#include "screens/ui_screenCalib.h"
#include "screens/ui_screenPump.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "nvs_flash.h"
#include "esp_wifi.h"
#include "bleprph.h"
#include "pump_data.h"
#include "tb_limits_screen.h"

#define NVS_STORAGE_NAMESPACE "nvs"
static const char *TAG = "DISP";
static const char *TAG_CALIB = "CALIB";
static const char *TAG_BTN_EVNT = "BTN_EVNT";


esp_err_t SavePressCalib(uint16_t value);
esp_err_t ReadPressCalib(uint16_t* value);

extern request_status_t Requested;
//extern uint16_t ZeroL, AvLinear;
extern aspep_t aspep_packet;
//extern uint16_t CrossState;
//extern uint16_t DispState;
//extern uint16_t ButtonState;
extern volatile UiData_t ui_data;
extern uint16_t mc_reg_name;
//extern uint16_t temp_pressure;
uint8_t state_lvgl_screens = 0;
extern bool calib_pressure_editing;
uint16_t PressCalib = 0; 
uint16_t psi_input = 0;
btn_event_t btn_event;
// wifi new
extern esp_err_t connect_to_wifi(const char *ssid, const char *password);
extern void wifi_scan(wifi_ap_record_t *wifi_list, uint16_t *ap_count);
extern esp_err_t get_password_by_ssid(const char *ssid, char *password_out, size_t maxlen);

/*typedef struct {
    lv_obj_t *btn;
    lv_obj_t *label;        // Можно NULL, если надпись не меняется
    const char *text_on;
    const char *text_off;
    uint16_t bit_mask;
} ButtonMap;*/

void btn_event_handler(TouchButtonType btn_code) {
	switch (btn_code) {
	case Touch_Calib_Save:
		/*esp_err_t save_ret = SavePressCalib(PressCalib);
		if (save_ret == ESP_OK) {
			ESP_LOGD(TAG_CALIB, "PressCalib сохранен: %d\n", PressCalib);
			lv_obj_set_style_text_color(ui_lblPressureCalib,
										lv_color_hex(0x00FF00),
										LV_PART_MAIN | LV_STATE_DEFAULT);
		} else {
			ESP_LOGD(TAG_CALIB, "Ошибка при сохранении PressCalib: %s\n",
					 esp_err_to_name(save_ret));
			lv_obj_set_style_text_color(ui_lblPressureCalib,
										lv_color_hex(0x000000),
										LV_PART_MAIN | LV_STATE_DEFAULT);
		}*/
		break;
		case Touch_Motor:
		case Touch_Elong:
		case Touch_Retract:
			send_command(MC_REG_CROSS_STATE, btn_code);
		break;
	default:
		if ((dallas_key != 0) || (get_valid_battery_flag())) {
			send_command(MC_REG_CROSS_STATE, btn_code);
		}
		ESP_LOGD(TAG_BTN_EVNT, "touch event occured %d", btn_code);
		break;
	}
	ESP_LOGD(TAG, "Reg 0x%04X Btn 0x%04X", mc_reg_name, btn_code);
}
// disp_proc.c
void force_button_state_refresh(void) {
    // вызвать при восстановлении связи
    extern volatile UiData_t ui_data;
    // сбрасываем кеш — следующий ui_update_callback обновит всё
    ui_data.button_state ^= 0xFFFF; // гарантируем несовпадение с prev_data
}
void ChangeButtonsStates_(void) {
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

    ESP_LOGD(TAG, "DispState %04X %04X", ui_data.button_state, aspep_packet.regs[7].value);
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
		PressCalib = to_MC;
		//Requested.command = to_MC;  //ошибка протокола TODO:
		//PressCalib = Requested.command;
		//mc_reg_name = MC_REG_OIL_PRESSURE;
		//Requested.status = COMMAND_REQUESTED;
		send_command(MC_REG_OIL_PRESSURE, to_MC);

}

void SetCalibValue(void *arg) {
	uint16_t psi = *(uint16_t *)arg; // Приводим void * к uint16_t *
	char str[64] = {};
	if (psi > 20000) {
		sprintf(str, "*****");
		psi = 0;
	} else {
		sprintf(str, "%d", psi);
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
	//lv_async_call(SetCalibValue, &psi_input);
	SetCalibValue(&psi_input);
	//temp_prSetCalibValueessure = psi_input;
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


void btnStart_event_handler(lv_event_t * e)
{
	// Your code here
}

void btnValve1_event_handler(lv_event_t * e)
{
	// Your code here
}

void btnValve2_event_handler(lv_event_t * e)
{
	// Your code here
}

void btnZeroLinear_event_handler(lv_event_t * e)
{
	//btn_event_handler(Touch_Zero);
	// Your code here
}

void btnMotor_checked(lv_event_t * e)
{
	// Your code here
}

void btnMotor_unchecked(lv_event_t * e)
{
	// Your code here
}

void btnValve1_checked(lv_event_t * e)
{
	// Your code here
}

void btnValve1_unchecked(lv_event_t * e)
{
	// Your code here
}

void btnValve2_checked(lv_event_t * e)
{
	// Your code here
}

void btnValve2_unchecked(lv_event_t * e)
{
	// Your code here
}

void btnMotor_pressed(lv_event_t * e)
{
	// Your code here
	btn_event_handler(Touch_Motor);
}

void btnValve1_pressed(lv_event_t * e)
{
	// Your code here
	btn_event_handler(Touch_Elong);
}

void btnValve2_pressed(lv_event_t * e)
{
	// Your code here
	btn_event_handler(Touch_Retract);
}

void btnCalibStart_pressed(lv_event_t * e)
{
	// Your code here
	btn_event_handler(Touch_Elong);
}

void btnCalibStop_pressed(lv_event_t * e)
{
	// Your code here
	btn_event_handler(Touch_Calib_Stop);
}

void btnCalibElong1sec_pressed(lv_event_t * e)
{
	// Your code here
	btn_event_handler(Touch_Calib_Elong1sec);
}

void btnCalibElong01sec_pressed(lv_event_t * e)
{
	// Your code here
	btn_event_handler(Touch_Calib_Elong01sec);
}

void btnCalibRetract1sec_pressed(lv_event_t * e)
{
	// Your code here
	//btn_event_handler(Touch_Retract); 
	// Testinig new calibration screen
	    tb_limits_screen_callbacks_t cb = {
        .on_back         = NULL, //limits_on_back,
        .on_param_saved  = NULL, //limits_on_param_saved,
    };

    tb_limits_screen_create(&cb);
	
	
}

void btnCalibRetract01sec_pressed(lv_event_t * e)
{
	// Your code here
	btn_event_handler(Touch_Calib_Retract01sec);
}

void btnCalibSave_pressed(lv_event_t * e)
{
	// Your code here
	btn_event_handler(Touch_Calib_Save);
}

void fn_dig_0(lv_event_t * e)
{
	// Your code here
	btn_digit_pressure(0);
}

void fn_dig_1(lv_event_t * e)
{
	// Your code here
	btn_digit_pressure(1);
}

void fn_dig_2(lv_event_t * e)
{
	// Your code here
	btn_digit_pressure(2);
}

void fn_dig_3(lv_event_t * e)
{
	// Your code here
	btn_digit_pressure(3);
}

void fn_dig_4(lv_event_t * e)
{
	// Your code here
	btn_digit_pressure(4);
}

void fn_dig_5(lv_event_t * e)
{
	// Your code here
	btn_digit_pressure(5);
}

void fn_dig_6(lv_event_t * e)
{
	// Your code here
	btn_digit_pressure(6);
}

void fn_dig_7(lv_event_t * e)
{
	// Your code here
	btn_digit_pressure(7);
}

void fn_dig_8(lv_event_t * e)
{
	// Your code here
	btn_digit_pressure(8);
}

void fn_dig_9(lv_event_t * e)
{
	// Your code here
	btn_digit_pressure(9);
}

void fn_dig_BKSP(lv_event_t * e)
{
	// Your code here
	btn_digit_pressure(10);
}

void fn_dig_ENTER(lv_event_t * e)
{
	// Your code here
	btn_digit_pressure(11);
}

void btnCalibPressureField(lv_event_t * e)
{
	btn_calib_pressure();
	// Your code here
}

void ble_button_callback(uint16_t button_state) {
	ESP_LOGD(TAG, "ble_button_callback %d", button_state);
	btn_event = (btn_event_t)button_state;
	switch (btn_event) {
	case btnStart:
		break;
	case btnValve1:
		break;
	case btnValve2:
		break;
	case btnZeroLinear:
		break;
	case btnMotor_checked_ev:
		break;
	case btnMotor_unchecked_ev:
		break;
	case btnValve1_checked_ev:
		break;
	case btnValve1_unchecked_ev:
		break;
	case btnValve2_checked_ev:
		break;
	case btnValve2_unchecked_ev:
		break;
	case btnMotor_pressed_ev:
		btn_event_handler(Touch_Motor);
		break;
	case btnValve1_pressed_ev:
		btn_event_handler(Touch_Elong);
		break;
	case btnValve2_pressed_ev:
		btn_event_handler(Touch_Retract);
		break;
	case btnCalibStart_pressed_ev:
		btn_event_handler(Touch_Elong);
		break;
	case btnCalibStop_pressed_ev:
		btn_event_handler(Touch_Calib_Stop);
		break;
	case btnCalibElong1sec_pressed_ev:
		btn_event_handler(Touch_Calib_Elong1sec);
		break;
	case btnCalibElong01sec_pressed_ev:
		btn_event_handler(Touch_Calib_Elong01sec);
		break;
	case btnCalibRetract1sec_pressed_ev:
		btn_event_handler(Touch_Retract);
		break;
	case btnCalibRetract01sec_pressed_ev:
		btn_event_handler(Touch_Calib_Retract01sec);
		break;
	case btnCalibSave_pressed_ev:
		btn_event_handler(Touch_Calib_Save);
		break;
	case fn_dig_0_ev:
	btn_digit_pressure(0);
		break;
	case fn_dig_1_ev:
	btn_digit_pressure(1);
		break;
	case fn_dig_2_ev:
	btn_digit_pressure(2);
		break;
	case fn_dig_3_ev:
	btn_digit_pressure(3);
		break;
	case fn_dig_4_ev:
	btn_digit_pressure(4);
		break;
	case fn_dig_5_ev:
	btn_digit_pressure(5);
		break;
	case fn_dig_6_ev:
	btn_digit_pressure(6);
		break;
	case fn_dig_7_ev:
	btn_digit_pressure(7);
		break;
	case fn_dig_8_ev:
	btn_digit_pressure(8);
		break;
	case fn_dig_9_ev:
	btn_digit_pressure(9);
		break;
	case fn_dig_BKSP_ev:
	btn_digit_pressure(10);
		break;
	case fn_dig_ENTER_ev:
	btn_digit_pressure(11);
		break;
	case btnCalibPressureField_ev:
		btn_calib_pressure();
		break;
	case btnEvent_Count:
		break;
	default:
	break;
	
	}
}
