/*
DATA workflow
REGISTERS → COMMAND_REQUESTED → COMMAND_PREPARED → WAS_SENT → RECIVED →
REGISTERS
*/

#include "aspep.h"
// #include "core/lv_disp.h"
#include "core/lv_obj.h"
// #include "esp_rtc_time.h"
// #include "extra/widgets/chart/lv_chart.h"
#include "data_proc.h"
#include "core/lv_obj_style.h"
#include "disp_proc.h"
// #include "lvgl.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_debug_helpers.h"

#include "screens/ui_AccessSetting.h"
#include "screens/ui_screenCalib.h"
#include "screens/ui_screenPump.h"
#include "widgets/lv_slider.h"
// #include <iomanip>
#include "freertos/FreeRTOS.h"
#include "freertos/timers.h"
#include "pump_data.h"
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/_intsup.h>
#include <time.h>
// #include "bleprph.h"
#include "my_http.h"
#include "my_lte.h"
#include "bleprph.h"
#include "logger.h"

extern bool walter_mode;
#define DATA_POINTS 120
bool Data_CRC_Valid = false;
extern uint16_t PressCalib;
extern aspep_t aspep_packet;
extern request_status_t Requested;
// uint16_t ZeroL = 59578; // R1 = 2200 R2 = 3300 ohm 5 V to 3 V
uint16_t AvLinear = 0;
uint32_t AvOilTemperature = 0;
uint32_t AvMotorTemperature = 20000;
float MotorTemperature = 20.0;
uint32_t AvBoardTemperature = 0;
// uint16_t CrossState = 0;
// uint16_t DispState = 0;
//uint16_t ButtonState = 0;
//extern void ChangeButtonsStates(void);
float flow_in = 0;
float flow_cm = 0;
extern void digit_enter(uint16_t to_MC);
extern uint16_t get_command(uint16_t command, uint16_t motor_id);
extern uint32_t compute_header_crc(uint32_t headerPtr);

extern void logger_write();
char fw_name[64] = {0};
uint32_t dallas_key = 0xffff;
bool dallas_received = false;
extern volatile bool wifi_connected_flag;
extern volatile bool lte_connected_flag;


// Инициализация: первым делом запрашиваем FW_NAME
request_status_t Requested = {
    //.type            = FW_NAME,
    .type            = REGISTERS,
    .status          = PREPARED,
    .command         = 0,
    .command_pending = false,
    .fw_name_pending = false
};

uint32_t DALLASKEY = 0xffffffff;
bool MaxPressureFlag = 0;
bool calib_pressure_editing;
static bool CalibInit = 0;
bool time_update_flag = 0;
extern uint16_t pending_command_reg;
static bool CalibAlarm = 0;
EXT_RAM_BSS_ATTR uint8_t mac[6];
EXT_RAM_BSS_ATTR char mac_value[18];
uint32_t ElongTime = 0;
int16_t MaxPressure = 0;
uint32_t TorqueNm = 0;
int16_t MaxBatU = 0;
int16_t MaxPower = 0;
float MaxLflow = 0;
uint32_t TimeStamp = 0;
int16_t To = 0;
int16_t Tm = 0;
int16_t Tb = 0;
// int32_t PWR = 0;
uint16_t mc_reg_name;
// uint16_t temp_pressure = 0;
TimerHandle_t timer;
static const char *LOG_TAG = "DATA";
EXT_RAM_BSS_ATTR char unix_time_str[32];
EXT_RAM_BSS_ATTR char str[64];
extern bool command_pending;
extern uint16_t pending_command;
// extern int run_internet_task(void);
void utc_update(uint32_t UnixTime);
//extern bool is_lte_connected;
//uint8_t new_state = 0;
// static const char *LOG_TAG1 = "presstest";
int32_t CtoF(int32_t *C) { // celsius to fahrenheit
	return (*C * 9 / 5) + 32;
}
float NTC_calc(uint16_t adc_ntc);
void ElongStarted(void);
void ElongStoped(void);
void RetractStarted(void);
void RetractStoped(void);
bool format_time_mmddyyyy_hhmm_ampm(uint32_t unix_time, char *out,
									size_t out_size, bool use_local);
//static uint8_t wifi_state = 0;
uint32_t color = 0;
// lv_chart_series_t *pressure_series;
// lv_chart_series_t *linear_series;

// init series in UI screen
// pressure_series = lv_chart_add_series(ui_Chart1, lv_color_hex(0xFF0018),
// LV_CHART_AXIS_SECONDARY_Y);; linear_series = lv_chart_add_series(ui_Chart1,
// lv_color_hex(0x0C00FF), LV_CHART_AXIS_PRIMARY_Y);;

EXT_RAM_BSS_ATTR volatile UiData_t ui_data; // shared data
EXT_RAM_BSS_ATTR volatile UiData_t temp;	  // as buffer
//extern bool wifi_connected;
volatile bool ui_data_ready = false;

void wifi_disp(void)
{
    static bool prev_wifi = false;
    static bool prev_lte  = false;

    if (wifi_connected_flag == prev_wifi && lte_connected_flag == prev_lte)
        return;

    prev_wifi = wifi_connected_flag;
    prev_lte  = lte_connected_flag;

    color = ((wifi_connected_flag) ? 0x0000FF : 0) |
            ((lte_connected_flag)  ? 0x00FF00 : 0);

    sprintf(str, "%06X", (int)color);
    lv_label_set_text(ui_Label6, str);

    lv_obj_set_style_bg_color(ui_btnSettingsWiFi, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(ui_btnSettingsWiFi,
        (wifi_connected_flag || lte_connected_flag) ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_radius(ui_btnSettingsWiFi, 20, 0);
}

void ui_update_callback(void) {

	static typeof(ui_data) prev_data = {0};
	//char str[64];

	//sprintf(str, "%d", (int)aspep_packet.regs[5].value);
	//sprintf(str, "%d", (int)wifi_state);
	//lv_label_set_text(ui_Label6, str);
	// Fault Flag
	if (ui_data.fault_flags != prev_data.fault_flags) {
		sprintf(str, "%08X", (int)aspep_packet.regs[14].value);
		lv_label_set_text(ui_Label4, str);
	}
	
	
	// DALLAS
	static bool valid_flag = false;
	if ((DALLASKEY != dallas_key) || (valid_flag != get_valid_battery_flag())) {
		DALLASKEY = dallas_key;
		valid_flag = get_valid_battery_flag();
		lv_obj_set_style_bg_img_opa(ui_BatteryVolumeLbl, 255, 0);
		if (DALLASKEY != 0) {
			// Green state
			lv_obj_set_style_bg_img_recolor(ui_BatteryVolumeLbl, lv_color_hex(0x00FF00), 0);
		} else {
			if (valid_flag) {
				// Yellow state
				lv_obj_set_style_bg_img_recolor(ui_BatteryVolumeLbl, lv_color_hex(0xFFFF00), 0);
			} else {
				// Red state
				lv_obj_set_style_bg_img_recolor(ui_BatteryVolumeLbl, lv_color_hex(0xFF0000), 0);
			}
		}
	    lv_obj_set_style_bg_img_recolor_opa(ui_BatteryVolumeLbl, 255, 0);

		sprintf(str, "Battery code is %08X", (int)DALLASKEY);
		// lv_label_set_text(ui_Label2, str);
		lv_label_set_text(ui_GeneralInfo, str);
	}
	
	// torque
	if (ui_data.torque != prev_data.torque) {
		sprintf(str, "%.2f", ui_data.torque);
		lv_label_set_text(ui_TorqueNmValueLbl, str);
		prev_data.torque = ui_data.torque;
	}

	// speed_rpm
	if (ui_data.speed_rpm != prev_data.speed_rpm) {
		sprintf(str, "%d", ui_data.speed_rpm);
		lv_label_set_text(ui_SpeedRPMLbl, str);
		prev_data.speed_rpm = ui_data.speed_rpm;
	}

	// pressure_psi
	if (ui_data.pressure_psi != prev_data.pressure_psi) {
		sprintf(str, "%d", ui_data.pressure_psi);
		lv_label_set_text(ui_PressureVolLblpsi, str);
		lv_label_set_text(ui_lblPressureCalib1, str);
		prev_data.pressure_psi = ui_data.pressure_psi;
	}

	// pressure_threshold
	if (ui_data.pressure_threshold != prev_data.pressure_threshold) {
		sprintf(str, "%d", ui_data.pressure_threshold);
		lv_label_set_text(ui_PressureThreshold, str);
		if (!calib_pressure_editing)
			lv_label_set_text(uic_lblPressureCalib, str);
		prev_data.pressure_threshold = ui_data.pressure_threshold;
	}

	// oil temp
	if (ui_data.oil_temp_c != prev_data.oil_temp_c ||
		ui_data.oil_temp_f != prev_data.oil_temp_f) {
		sprintf(str, "%d°\n%d°", ui_data.oil_temp_c, ui_data.oil_temp_f);
		if (ui_data.oil_temp_c < 80) {
			lv_obj_set_style_text_color(ui_LabelOilTemperature,
										lv_color_hex(0x00FF00), 0);
		} else {
			lv_obj_set_style_text_color(ui_LabelOilTemperature,
										lv_color_hex(0xFF0000), 0);
		}
		lv_label_set_text(ui_LabelOilTemperature, str);
		lv_slider_set_value(ui_SliderOilTemperature, ui_data.oil_temp_c,
							LV_ANIM_OFF);
		prev_data.oil_temp_c = ui_data.oil_temp_c;
		prev_data.oil_temp_f = ui_data.oil_temp_f;
	}

	// motor temp
	if (ui_data.motor_temp_c != prev_data.motor_temp_c ||
		ui_data.motor_temp_f != prev_data.motor_temp_f) {
		sprintf(str, "%d°\n%d°", ui_data.motor_temp_c, ui_data.motor_temp_f);
		if (ui_data.motor_temp_c < 128) {
			lv_obj_set_style_text_color(ui_LabelMotorTemperature,
										lv_color_hex(0x00FF00), 0);
		} else {
			lv_obj_set_style_text_color(ui_LabelMotorTemperature,
										lv_color_hex(0xFF0000), 0);
		}
		lv_label_set_text(ui_LabelMotorTemperature, str);
		lv_slider_set_value(ui_SliderMotorTemperature, ui_data.motor_temp_c,
							LV_ANIM_OFF);
		prev_data.motor_temp_c = ui_data.motor_temp_c;
		prev_data.motor_temp_f = ui_data.motor_temp_f;
	}

	// board temp
	if (ui_data.board_temp != prev_data.board_temp) {
		sprintf(str, "%d°\n%d°", ui_data.board_temp,
				(ui_data.board_temp * 9 / 5 + 32));
		if (ui_data.board_temp < 100) {
			lv_obj_set_style_text_color(ui_LabelBoardTemperature,
										lv_color_hex(0x00FF00), 0);
		} else {
			lv_obj_set_style_text_color(ui_LabelBoardTemperature,
										lv_color_hex(0xFF0000), 0);
		}
		lv_label_set_text(ui_LabelBoardTemperature, str);
		lv_slider_set_value(ui_SliderBoardTemperature, ui_data.board_temp,
							LV_ANIM_OFF);
		prev_data.board_temp = ui_data.board_temp;
	}

	// flow_cm
	//static float max_elong;
	uint16_t valve_bits = ui_data.button_state & (ValveElongActiv | ValveRetractActiv);
	
	if ((ui_data.flow_cm != prev_data.flow_cm) //|| //MaxPressureFlag ||
	)//(ui_data.button_state != prev_data.button_state))
	{
		if (valve_bits == ValveElongActiv) {         // только elong
		    flow_cm = ui_data.flow_cm;
		    flow_in = ui_data.flow_in;
		} else if (valve_bits == ValveRetractActiv) { // только retract
		    flow_in = ((3 * MaxLflow - ui_data.flow_in) / 2);
		    flow_cm  = flow_in * 2.54F;
		}
		//if(MaxPressureFlag) flow_in = MaxLflow;
		lv_obj_set_x(ui_Piston,
					 ((int16_t)((365 * flow_cm / 22.5F) - 185)));
		lv_slider_set_value(ui_SliderLinear, abs((int32_t)(flow_cm * 10)),
							LV_ANIM_OFF);
		sprintf(str, "%.1f", flow_cm);
		lv_label_set_text(ui_FlowCmLbl, str);
		prev_data.flow_cm = ui_data.flow_cm;

	// flow_in
		sprintf(str, "%.2f", flow_in);
		lv_label_set_text(ui_FlowInchLbl, str);
		//prev_data.flow_in = ui_data.flow_in;
	}

	// battery_mv
	if (ui_data.battery_mv != prev_data.battery_mv) {
		sprintf(str, "%dv", ui_data.battery_mv);
		if (ui_data.battery_mv < 45) {
			lv_obj_set_style_text_color(ui_BatteryVolumeLbl,
										lv_color_hex(0xFF0000), 0);
		} else {
			lv_obj_set_style_text_color(ui_BatteryVolumeLbl,
										lv_color_hex(0x00FF00), 0);
		}
		lv_label_set_text(ui_BatteryVolumeLbl, str);
		prev_data.battery_mv = ui_data.battery_mv;
	}
// Elong&Retract Time
if (ui_data.elong_time_millis != prev_data.elong_time_millis ||
    ui_data.button_state      != prev_data.button_state) {

    static float elong_sec = 0.0f;
    static float retr_sec  = 0.0f;

    if (READ_BIT(ui_data.button_state, ButtonElongDisp)) {
        elong_sec = (float)ui_data.elong_time_millis / 1000.0f;
        sprintf(str, "Elong %.2f", elong_sec);

    } else if (READ_BIT(ui_data.button_state, ButtonRetractDisp)) {
        retr_sec = (float)ui_data.elong_time_millis / 1000.0f;
        sprintf(str, "Retr %.2f", retr_sec);

    } else {
        // оба бита сброшены — цикл завершён, показываем итог
        sprintf(str, "E %.2f R %.2f", elong_sec, retr_sec);
    }

    lv_label_set_text(ui_LinearLbl, str);
    prev_data.elong_time_millis = ui_data.elong_time_millis;
}
	// MaxPressureFlag
	static int prev_max_flag = -1;
	static int prev_max_pressure = -1;
	if (MaxPressureFlag != prev_max_flag || MaxPressure != prev_max_pressure) {
		if (MaxPressureFlag) {
			sprintf(str, "Max %d", MaxPressure);
		} else {
			sprintf(str, "Set Level");
		}
		lv_label_set_text(ui_PressureThresholdSetLevel, str);
		prev_max_flag = MaxPressureFlag;
		prev_max_pressure = MaxPressure;
	}

	// цвет при срабатывании тревоги
	static bool tempAlarm = 0;
	if ((tempAlarm == 0) && (CalibAlarm == 1)) {
		tempAlarm = 1;
		lv_obj_set_style_text_color(ui_PressureThreshold,
									lv_color_hex(0xFF0000),
									LV_PART_MAIN | LV_STATE_DEFAULT);
	} else if (((tempAlarm == 1) && (CalibAlarm == 0))) {
		tempAlarm = 0;
		lv_obj_set_style_text_color(ui_PressureThreshold,
									lv_color_hex(0xFFFF00),
									LV_PART_MAIN | LV_STATE_DEFAULT);
	}

// button_state — все кнопки и WiFi/LTE в одном блоке
if (ui_data.button_state != prev_data.button_state) {

    // MOTOR
    bool motor_on = READ_BIT(ui_data.button_state, ButtonMotorDisp);
    lv_obj_set_style_border_color(ui_StartMotorBtn,
        lv_color_hex(motor_on ? 0x00FF00 : 0xFF0000),
        LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_label_set_text(ui_StartMotorLbl, motor_on ? "STOP\nMOTOR" : "START\nMOTOR");

    // ELONG
    lv_obj_set_style_border_color(ui_Valve1Btn,
        lv_color_hex(READ_BIT(ui_data.button_state, ButtonElongDisp) ? 0xFF0000 : 0x00FF00),
        LV_PART_MAIN | LV_STATE_DEFAULT);

    // RETRACT
    lv_obj_set_style_border_color(ui_Valve2Btn,
        lv_color_hex(READ_BIT(ui_data.button_state, ButtonRetractDisp) ? 0xFF0000 : 0x00FF00),
        LV_PART_MAIN | LV_STATE_DEFAULT);
    prev_data.button_state = ui_data.button_state;
}

	// WiFi Status
    // WiFi / LTE
    wifi_disp();

	// Обновление времени
	static int32_t last_time_in_tens = -1;
	int32_t time_in_tens_of_s = esp_timer_get_time() / 100000;
	if (time_in_tens_of_s != last_time_in_tens) {
		sprintf(str, "%.1f", (float)(time_in_tens_of_s) / 10);
		lv_label_set_text(ui_Label1, str);
		last_time_in_tens = time_in_tens_of_s;
	}
	// ASPEP_errors
	static uint16_t aspep_errors_old = 0;
	if (aspep_errors_old != aspep_errors) {
		aspep_errors_old = aspep_errors;
		sprintf(str, "%d", aspep_errors_old);
		lv_obj_set_style_text_color(ui_Label5, lv_color_hex(0xFF0000), 0);
		lv_label_set_text(ui_Label5, str);
	}
	if (time_update_flag) {
		lv_label_set_text(ui_Data, unix_time_str);
		time_update_flag = 0;
	}
	static btn_event_t old_btn_event = btnEvent_Count;
	if (btn_event != old_btn_event) {
		sprintf(str, "%d", btn_event);
		lv_obj_set_style_text_color(ui_Label3, lv_color_hex(0xFF00FF),
									LV_PART_MAIN | LV_STATE_DEFAULT);
		lv_label_set_text(ui_Label3, str);
	}
//	ChangeButtonsStates(); // Можно обернуть тоже в проверку, если нужно

	ui_data_ready = false; // сброс флага
}


void extract_fw_name_data(void) {
   // strncpy(fw_name, (char *)aspep_packet.regs[0].str, sizeof(fw_name) - 1);
   // fw_name[sizeof(fw_name) - 1] = '\0';  // гарантируем завершение
    dallas_key = aspep_packet.regs[0].value;
    dallas_received = true;
    //ESP_LOGI(LOG_TAG, "%s, dallas %08X", fw_name, (unsigned int)dallas_key);
    ESP_LOGI(LOG_TAG, "Dallas %08X", (unsigned int)dallas_key);
}

void extract_command_answer(void) {
    // Контроллер вернул текущее значение регистра после SET.
    // Проверяем: если ответ не совпадает с тем что отправляли — логируем,
    // при необходимости повторяем.
    uint32_t answered_val = aspep_packet.regs[0].value;
    ESP_LOGI(LOG_TAG, "CMD answer reg=0x%04X val=%lu (sent=%lu)",
             mc_reg_name, (unsigned long)answered_val,
             (unsigned long)Requested.command);

   /* if (answered_val != Requested.command) {
        ESP_LOGW(LOG_TAG, "CMD mismatch! Retrying...");
        send_command(mc_reg_name, Requested.command); // повтор
    }*/
}

void extract_registers_data(void) {
    static uint32_t prev_raw[18] = {0};
    static uint16_t temp_state   = 0;
    bool any_changed = false;

    // --- Макрос-помощник ---
    // Обновляет prev_raw и возвращает true если значение изменилось
    #define REG_CHANGED(i) \
        (aspep_packet.regs[i].value != prev_raw[i] ? \
        (prev_raw[i] = aspep_packet.regs[i].value, true) : false)

    // reg[0] — pressure_threshold (CalibAlarm критичен, всегда проверяем)
    if (REG_CHANGED(0)) {
        temp.pressure_threshold = aspep_packet.regs[0].value;
        CalibAlarm = (temp.pressure_threshold != PressCalib) ? 1 : 0;
        if ((CalibInit == 0) && (CalibAlarm == 1)) {
            CalibInit = 1;
            send_command(MC_REG_OIL_PRESSURE, PressCalib);
            ESP_LOGD(LOG_TAG, "Sent calib %d", PressCalib);
        }
        any_changed = true;
    }

    if (REG_CHANGED(1)) {
        temp.pressure_psi = aspep_packet.regs[1].value;
        any_changed = true;
    }

    if (REG_CHANGED(2)) {
        temp.oil_temp_c = (aspep_packet.regs[2].value / 400) - 39;
        temp.oil_temp_f = temp.oil_temp_c * 9 / 5 + 32;
        any_changed = true;
    }

    if (REG_CHANGED(3)) {
        temp.battery_mv = aspep_packet.regs[3].value;
        any_changed = true;
    }

    if (REG_CHANGED(4)) {
        temp.speed_rpm = aspep_packet.regs[4].value / 8;
        any_changed = true;
    }

    // NTC_calc — вызываем ВСЕГДА: внутри работает IIR-фильтр (6 шагов).
    // Но в temp пишем только если выход изменился.
    {
        int16_t new_motor_c = (int16_t)NTC_calc(aspep_packet.regs[5].value);
        if (new_motor_c != temp.motor_temp_c) {
            temp.motor_temp_c = new_motor_c;
            temp.motor_temp_f = new_motor_c * 9 / 5 + 32;
            any_changed = true;
        }
    }

    if (REG_CHANGED(6)) {
        temp.flow_cm = aspep_packet.regs[6].value * 0.021F; // * 0.842F;
        temp.flow_in = aspep_packet.regs[6].value * 0.00827F; // * 0.842F;
        any_changed = true;
    }

    /*if (REG_CHANGED(8)) {
        temp.max_pressure = aspep_packet.regs[8].value;
        any_changed = true;
    }*/
    // !!! Обрабатывааем ДО EDGE DETECTION в regs[7].values 
	    // Всегда обновляем temp — нужен актуальный snapshot для ElongStopted()
	temp.max_pressure = aspep_packet.regs[8].value;
	
	// Но ui_data обновляем только при изменении
	if (aspep_packet.regs[8].value != prev_raw[8]) {
	    prev_raw[8] = aspep_packet.regs[8].value;
	    any_changed = true;
	}

    // reg[7] — button_state: event-detection нужна КАЖДЫЙ пакет
    {
        uint16_t new_btn = aspep_packet.regs[7].value;

		if      (BIT_ROSE(temp_state, new_btn, ValveElongActiv))   { ElongStarted();   }
		else if (BIT_FELL(temp_state, new_btn, ValveElongActiv))   { ElongStoped();   }
		
		if      (BIT_ROSE(temp_state, new_btn, ValveRetractActiv)) { RetractStarted(); }
		else if (BIT_FELL(temp_state, new_btn, ValveRetractActiv)) { RetractStoped(); }
		
		// Синхронизируем отслеживаемые биты одной операцией
		temp_state = (temp_state & ~(ValveElongActiv | ValveRetractActiv))
		           | (new_btn    &  (ValveElongActiv | ValveRetractActiv));
 
        if (new_btn != prev_raw[7]) {
            prev_raw[7] = new_btn;
            temp.button_state = new_btn;
            any_changed = true;
        }
    }



    if (REG_CHANGED(10)) {
        temp.elong_time_millis = aspep_packet.regs[10].value;
        any_changed = true;
    }

    if (REG_CHANGED(11)) {
        temp.torque = (float)aspep_packet.regs[11].value / 1000.0F;
        any_changed = true;
    }

    if (REG_CHANGED(12)) {
        temp.board_temp = aspep_packet.regs[12].value;
        any_changed = true;
    }

    if (REG_CHANGED(13)) {
        union { uint32_t u32; float f32; } u;
        u.u32 = (uint32_t)aspep_packet.regs[13].value;
        temp.power = u.f32;
        any_changed = true;
    }

    if (REG_CHANGED(14)) {
        temp.fault_flags = aspep_packet.regs[14].value;
        any_changed = true;
    }

    if (REG_CHANGED(15)) {
        temp.unix_time = aspep_packet.regs[15].value;
		ESP_LOGD(LOG_TAG, "Time string %s UTC %d", unix_time_str, temp.unix_time);
        if (format_time_mmddyyyy_hhmm_ampm(temp.unix_time, unix_time_str,
                                   sizeof(unix_time_str), true)) {
        time_update_flag = 1;
        }
        any_changed = true;
    }

    if (REG_CHANGED(16)) {
		    dallas_key = aspep_packet.regs[16].value;
    		dallas_received = true;
	    //ESP_LOGI(LOG_TAG, "%s, dallas %08X", fw_name, (unsigned int)dallas_key);
	    ESP_LOGI(LOG_TAG, "Dallas %08X", (unsigned int)dallas_key);

	}
    // Обновляем ui_data только если что-то реально изменилось
    if (any_changed) {
        ui_data = temp;
        ui_data_ready = true;
        send_ble_UIdata();
    }

    #undef REG_CHANGED
}
 
 static requested_type_t next_request_type(void) {
    // FW_NAME — наивысший приоритет (разовый запрос)
    if (Requested.fw_name_pending) {
        Requested.fw_name_pending = false;
        return FW_NAME;
    }
    // COMMAND — средний приоритет
    if (Requested.command_pending) {
        Requested.command_pending = false;
        return COMMAND;
    }
    // REGISTERS — фоновый непрерывный поток
    return REGISTERS;
}

void dataProc(void) {
    if (Requested.status != RECEIVED) {
        return;
    }

    // 1. Обработка полученного ответа
    switch (Requested.type) {

    case FW_NAME:
        extract_fw_name_data();
        ESP_LOGI(LOG_TAG, "FW_NAME received");
        break;

    case REGISTERS:
        if (!Data_CRC_Valid) {
            // CRC плохой — повторяем тот же запрос
            Requested.status = PREPARED;
            return;
        }
        extract_registers_data();
        /*if (fw_name[0] == '\0') {
        Requested.fw_name_pending = true;
    }*/
        break;

    case COMMAND:
        extract_command_answer();
        ESP_LOGI(LOG_TAG, "COMMAND received");
        break;

    case NONE:
    default:
        break;
    }

    // 2. Выбор следующего типа
    Requested.type   = next_request_type();
    Requested.status = PREPARED;
}

void create_data(void) {
    if (Requested.status != PREPARED) {
    	return;  // не отправляем новый запрос пока не получен ответ
    }
	uint32_t packet = 0;
	int len = 0;
	int ind = 0;

	union {
		uint16_t source;
		uint8_t res[2];
	} b16;
	union {
		uint32_t source;
		uint8_t res[4];
	} b32;

	switch (Requested.type) {
	case FW_NAME:
	    //aspep_packet.regs[len++].id = MC_REG_FW_NAME;
	    aspep_packet.regs[len++].id = MC_REG_PUMP_DALLASKEY;
	    aspep_packet.regs_nums = len;
	
	    // Команда GET_DATA_ELEMENT
	    aspep_packet.tx_data[ind++] = (uint8_t)(get_command(GET_DATA_ELEMENT, MOTOR_ID) & 0x00FF);
	    aspep_packet.tx_data[ind++] = (uint8_t)(get_command(GET_DATA_ELEMENT, MOTOR_ID) >> 8U);
	
	    // Упаковка ID регистров
	    for (int i = 0; i < len; i++) {
	        b16.source = aspep_packet.regs[i].id;
	        aspep_packet.tx_data[ind++] = b16.res[0] | MOTOR_ID;
	        aspep_packet.tx_data[ind++] = b16.res[1];
	    }
	    ESP_LOGD(LOG_TAG, "FW_NAME");
	  /*  ESP_LOGI(LOG_TAG, "FW_NAME TX ind=%d", ind);
    for (int i = 0; i < ind; i++) {
        ESP_LOGI(LOG_TAG, "TX[%d] = %02X", i, aspep_packet.tx_data[i]);
    }*/
	    break;	
    case REGISTERS:
		aspep_packet.regs[len++].id = MC_REG_LINEAR_VAL;   // 7889 Linear
		aspep_packet.regs[len++].id = MC_REG_OIL_PRESSURE; // 7761 oil pressure
		aspep_packet.regs[len++].id =
			MC_REG_OIL_TEMPERATURE;						  // 7825 oil temperatue
		aspep_packet.regs[len++].id = MC_REG_BUS_VOLTAGE; // 1425 bus voltage
		aspep_packet.regs[len++].id = MC_REG_HALL_SPEED;  // 3857 hall speed
		aspep_packet.regs[len++].id =
			MC_REG_MOTOR_TEMPERATURE; // 7697 motor temperature
		aspep_packet.regs[len++].id = MC_REG_FLOWMETER; // 7953 Flow meter
		aspep_packet.regs[len++].id = MC_REG_CROSS_STATE;
		aspep_packet.regs[len++].id = MC_REG_PUMP_PARAM1;
		aspep_packet.regs[len++].id = MC_REG_PUMP_PARAM2;
		aspep_packet.regs[len++].id = MC_REG_PUMP_PARAM3;
		aspep_packet.regs[len++].id = MC_REG_PUMP_PARAM4;
		aspep_packet.regs[len++].id = MC_REG_HEATS_TEMP;
		aspep_packet.regs[len++].id =
			MC_REG_MOTOR_POWER; // 32 bit//7001 motor power
		aspep_packet.regs[len++].id = MC_REG_FAULTS_FLAGS; // 32 bit
		aspep_packet.regs[len++].id = MC_REG_UNIX_TIME;	   // 32 bit
		aspep_packet.regs[len++].id = MC_REG_PUMP_DALLASKEY; // May be re-assined 
		aspep_packet.regs[len++].id = MC_REG_PUMP_DATA_CRC; // Must be last
		//    arrangement required
		aspep_packet.regs_nums = len;
		// ESP_LOGD(LOG_TAG, "REGISTERS");
		aspep_packet.tx_data[ind++] =
			(uint8_t)get_command(GET_DATA_ELEMENT, MOTOR_ID) & 0x00ff;
		aspep_packet.tx_data[ind++] =
			(uint8_t)get_command(GET_DATA_ELEMENT, MOTOR_ID) >> 8U;

		for (int i = 0; i < len; i++) {
			b16.source = aspep_packet.regs[i].id;
			aspep_packet.tx_data[ind++] = b16.res[0] | MOTOR_ID;
			aspep_packet.tx_data[ind++] = b16.res[1];
		}

		break;
	case COMMAND:
		aspep_packet.regs[len++].id = mc_reg_name;
		uint8_t type = (mc_reg_name & TYPE_POS_MASK) >> TYPE_POS;
		// aspep_packet.regs[len++].id = Requested.command;
		switch (type) {
		case TYPE_DATA_8BIT >> TYPE_POS:
			aspep_packet.regs[len++].id = (uint8_t)Requested.command;
			break;

		case TYPE_DATA_16BIT >> TYPE_POS:
			aspep_packet.regs[len++].id = (uint16_t)Requested.command;
			break;

		case TYPE_DATA_32BIT >> TYPE_POS:
			// В 32-битном случае значение займёт два элемента по 16 бит
			aspep_packet.regs[len++].id =
				(uint16_t)(Requested.command & 0xFFFFU);
			aspep_packet.regs[len++].id = (uint16_t)(Requested.command >> 16U);
			break;

		default:
			ESP_LOGW(LOG_TAG, "Unsupported type: %u", type);
			break;
		}
		aspep_packet.regs_nums = len;
		ESP_LOGD(LOG_TAG, "COMMAND %d type %d reg %04X %04X %04X %04X len %d",
				 mc_reg_name, type, aspep_packet.regs[0].id,
				 aspep_packet.regs[1].id, aspep_packet.regs[2].id,
				 aspep_packet.regs[3].id, len);

		// Заголовок команды
		aspep_packet.tx_data[ind++] =
			(uint8_t)(get_command(SET_DATA_ELEMENT, MOTOR_ID) & 0x00FF);
		aspep_packet.tx_data[ind++] =
			(uint8_t)(get_command(SET_DATA_ELEMENT, MOTOR_ID) >> 8U);

		// Упаковка в tx_data
		for (uint8_t i = 0; i < aspep_packet.regs_nums; i++) {
			uint16_t word = aspep_packet.regs[i].id;

			if (i == 0) {
				// первый байт — с MOTOR_ID
				aspep_packet.tx_data[ind++] =
					(uint8_t)(word & 0xFFU) | MOTOR_ID;
				aspep_packet.tx_data[ind++] = (uint8_t)(word >> 8U);
			} else {
				aspep_packet.tx_data[ind++] = (uint8_t)(word & 0xFFU);
				aspep_packet.tx_data[ind++] = (uint8_t)(word >> 8U);
			}
		}

		Requested.status = WAS_SENT;
		Requested.command = 0;
		// ESP_LOGD(LOG_TAG, "COMMAND");
		break;
	case NONE:
	default:
		aspep_packet.regs_nums = len;
		break;
	}

	aspep_packet.tx_data_length = ind;
	aspep_packet.tx_data_type = DATA_PACKET;
	packet = (DATA_PACKET | (((uint32_t)aspep_packet.tx_data_length) << 4U));
	packet = compute_header_crc(packet);
	b32.source = packet;
	memcpy(aspep_packet.tx_header, b32.res, sizeof(b32.res));
    Requested.status = WAS_SENT;
}

void send_command_(uint16_t mc_reg, uint32_t cmd_value) {
    if (Requested.command_pending) {
        ESP_LOGW(LOG_TAG, "Previous command not yet sent, overwriting");
    }
    mc_reg_name               = mc_reg;
    Requested.command         = cmd_value;
    Requested.command_pending = true;
}

void send_command(uint16_t mc_reg, uint32_t cmd_value) {
    // Лог с маркером — увидим, КТО и КОГДА ставит команду
    ESP_LOGW(LOG_TAG, "send_command: reg=0x%04X val=%lu state=%d pending=%d",
             mc_reg, (unsigned long)cmd_value,
             aspep_packet.state, Requested.command_pending);

    // Бэктрейс — увидим стек вызовов в самой первой постановке
    /*if (mc_reg == MC_REG_CROSS_STATE) {
        esp_backtrace_print(10);
    }*/

    // До коннекта команды не принимаем
    if (aspep_packet.state != ASPEP_CONNECTED) {
        ESP_LOGW(LOG_TAG, "Drop pre-connect cmd reg=0x%04X val=%lu",
                 mc_reg, (unsigned long)cmd_value);
        return;
    }

    if (Requested.command_pending) {
        ESP_LOGW(LOG_TAG, "Overwriting pending cmd 0x%04X with 0x%04X",
                 mc_reg_name, mc_reg);
    }
    mc_reg_name               = mc_reg;
    Requested.command         = cmd_value;
    Requested.command_pending = true;
}

void request_fw_name(void) {
    Requested.fw_name_pending = true;
}

float NTC_calc(uint16_t adc_ntc) {
	static uint8_t num = 0;
	static float temp = 4700.0, out = 20.0;
	static uint32_t MotorTemp_temp = 20000; // Motor Temperature
	uint8_t LowPassFilterBW = 6;
	MotorTemp_temp = (uint32_t)(LowPassFilterBW)-1U;
	MotorTemp_temp *= (uint32_t)AvMotorTemperature;
	MotorTemp_temp += adc_ntc;
	MotorTemp_temp /= (uint32_t)LowPassFilterBW;
	AvMotorTemperature = (uint16_t)MotorTemp_temp;
	// ESP_LOGD(TAG, "Temperature %d", AvMotorTemperature);
	switch (num) {
	case (0):
		temp = ((float)(10000.0 * AvMotorTemperature) /
				(float)(65535 - AvMotorTemperature));
		num = 1;
		// ESP_LOGD(TAG, "0 %.3f", temp);
		break;
	case (1):
		temp = temp / 4700.0;
		num = 2;
		// ESP_LOGD(TAG, "1 %.3f", temp);
		break;
	case (2):
		temp = logf(temp);
		num = 3;
		// ESP_LOGD(TAG, "2 %.3f", temp);
		break;
	case (3):
		temp = temp * 0.00029193706719922;
		num = 4;
		// ESP_LOGD(TAG, "3 %.3f", temp);
		break;
	case (4):
		temp = 0.00335401643468053 + temp;
		num = 5;
		// ESP_LOGD(TAG, "4 %.3f", temp);
		break;
	case (5):
		num = 0;
		out = (1 / temp - 273.15);
		// ESP_LOGD(TAG, "5 %.3f", out);
		break;
	default:
		num = 0;
	}
	return out;
}
void ElongStarted(void) {}
void ElongStoped(void) {
	MaxPressureFlag = 1;
	MaxPressure = temp.max_pressure;
	MaxBatU = temp.battery_mv;
	MaxLflow = temp.flow_in;
	To = temp.oil_temp_f;
	Tm = temp.motor_temp_f;
	Tb = temp.board_temp;
	TorqueNm = temp.torque;
	ElongTime = temp.elong_time_millis;
	TimeStamp = temp.unix_time;

	/*if (walter_mode) {
		lte_send_pump_telemetry();

	} else {
		http_send_pump_telemetry();
	}*/
	 
	logger_write();
	send_event_to_queue(INTERNET_STATE_SEND_TELEMETRY);

	ESP_LOGD(LOG_TAG, "%d %d %d %d %.2f %d %d %d %d %d",
			 temp.pressure_threshold, temp.max_pressure, MaxPressure, MaxBatU,
			 MaxLflow, To, Tm, Tb, TorqueNm, ElongTime);
}
void RetractStarted(void) {
	MaxBatU = 0;
	TorqueNm = 0;
	ElongTime = 0;
}
void RetractStoped(void) {
	MaxPressure = 0;
	MaxPressureFlag = 0;
	MaxLflow = 0;
	flow_cm = 0;
	flow_in = 0; 
}

void init_timezone_texas_central(void) {
	// CST=UTC-6, CDT=UTC-5
	// Переходы: 2-е воскресенье марта 02:00 и 1-е воскресенье ноября 02:00
	setenv("TZ", "CST6CDT,M3.2.0/2,M11.1.0/2", 1);
	tzset();
}

// Форматирует время в "MM/DD/YYYY HH:MM AM".
// Если use_local == true — использует локальную зону (нужен корректный TZ +
// tzset()). Если use_local == false — выводит в UTC. Возвращает true при
// успехе.
bool format_time_mmddyyyy_hhmm_ampm(uint32_t unix_time, char *out,
									size_t out_size, bool use_local) {
	if (!out || out_size == 0)
		return false;

	time_t t = (time_t)unix_time;
	struct tm tmv;

	if (use_local) {
		if (localtime_r(&t, &tmv) == NULL)
			return false;
	} else {
		if (gmtime_r(&t, &tmv) == NULL)
			return false;
	}

	// %m 01..12, %d 01..31, %Y 4-значный год, %I 01..12, %M 00..59, %p AM/PM
    size_t n = strftime(out, out_size, "%m/%d/%Y \n %I:%M:%S %p", &tmv);

	return n > 0;
}

void utc_update(uint32_t UnixTime) {
	if (UnixTime < 1700000000)
		return;
	if (abs((int)ui_data.unix_time - (int)UnixTime) > 3) {
		send_command(MC_REG_UNIX_TIME, UnixTime);
		ESP_LOGD(LOG_TAG, "Send UTC %d", UnixTime);
	}
}