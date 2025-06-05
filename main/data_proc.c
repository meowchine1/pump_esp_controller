#include "aspep.h"
#include "core/lv_obj.h"
#include "extra/widgets/chart/lv_chart.h"
#include "data_proc.h"
#include "lvgl.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "widgets/lv_slider.h"
//#include <iomanip>
#include <sys/_intsup.h>
#include <math.h>
#define DATA_POINTS 120
extern aspep_t aspep_packet;
extern request_status_t Requested;
uint16_t ZeroL = 59578; // R1 = 2200 R2 = 3300 ohm 5 V to 3 V
uint16_t AvLinear = 0;
uint32_t AvOilTemperature = 0;
uint32_t AvMotorTemperature = 20000;
float MotorTemperature = 20.0;
uint32_t AvBoardTemperature = 0;
uint16_t CrossState = 0; 
extern uint16_t get_command(uint16_t command, uint16_t motor_id);
extern uint32_t compute_header_crc(uint32_t headerPtr);
 int16_t dPressure = 0; 
 int16_t dSpeed = 0;
 int16_t V = 0;
 int16_t L = 0;
 int16_t To = 0;
 int16_t Tm = 0; 


static const char *LOG_TAG = "DATA";
static const char *LOG_TAG1 = "presstest";
int32_t CtoF(int32_t *C) { // celsius to fahrenheit  
  return (*C * 9 / 5) + 32;
}
float NTC_calc(uint16_t adc_ntc);
extern void CheckCrossStatesChanges(void);
lv_chart_series_t *pressure_series;
lv_chart_series_t *linear_series;

//init series in UI screen
//pressure_series = lv_chart_add_series(ui_Chart1, lv_color_hex(0xFF0018), LV_CHART_AXIS_SECONDARY_Y);;
//linear_series = lv_chart_add_series(ui_Chart1, lv_color_hex(0x0C00FF), LV_CHART_AXIS_PRIMARY_Y);;


void dataProc(void){ 
  char str[80];
  float Torque;
  switch (Requested.type) { // Received packet parsing 
  case COMMAND:
    // nothing
    break;
  case REGISTERS:
    //  sensors[SENSOR_TEMP].value = aspep_packet.regs[0].value;
    Torque = (float)aspep_packet.regs[11].value / 100;
    sprintf(str, "%.2f", Torque); // LINEAR
    lv_label_set_text(ui_TorqueNmValueLbl, str);
    dSpeed = (uint16_t)aspep_packet.regs[4].value / 800;
    sprintf(str, "%d", (uint16_t)aspep_packet.regs[4].value / 8); // Speed RPM
	lv_label_set_text(ui_SpeedRPMLbl, str);
    uint32_t pressure_psi = (uint32_t)aspep_packet.regs[1].value * 1000 / 4016;
    dPressure = pressure_psi / 100;
    lv_slider_set_value(ui_SliderPressure, pressure_psi, LV_ANIM_OFF); 
    sprintf(str, "%d", (uint16_t)pressure_psi); // Oil Pressure // todo: определить значения делителей
    lv_label_set_text(ui_PressureVolLblpsi, str);
   // sprintf(str, "%d", (uint16_t)aspep_packet.regs[1].value * 100 / 5825); // Oil Pressure
   // lv_label_set_text(ui_PressureVolLblbar, str);
    //uint32_t OilTemp_temp; // Oil Temperature
    //OilTemp_temp = (uint32_t)(L_LowPassFilterBW)-1U;
    //OilTemp_temp *= (uint32_t)AvOilTemperature;
    //OilTemp_temp += aspep_packet.regs[2].value;
    //OilTemp_temp /= (uint32_t)L_LowPassFilterBW;
    //AvOilTemperature = (uint16_t)OilTemp_temp;  
    AvOilTemperature = aspep_packet.regs[2].value;  
    int32_t Temperature = AvOilTemperature / 425 - 40;// In Celsium 
	To = Temperature;
    sprintf(str, "%d°\n%d°",(int) Temperature, (int)(Temperature * 9 / 5) + 32); // Oil Temperature
    //ESP_LOGD(LOG_TAG, "OilTemperature %d", (int)Temperature);
    lv_label_set_text(ui_LabelOilTemperature, str);
    lv_slider_set_value(ui_SliderOilTemperature, Temperature, LV_ANIM_OFF); 

	MotorTemperature = NTC_calc(aspep_packet.regs[5].value);
	Tm = MotorTemperature;
    sprintf(str, "%d°\n%d°", (int)MotorTemperature, (int)(MotorTemperature * 9 / 5) + 32); // Oil Temperature
    //ESP_LOGD(LOG_TAG, "MotorTemperature %d", (int)Temperature);
    lv_label_set_text(ui_LabelMotorTemperature, str);
    lv_slider_set_value(ui_SliderMotorTemperature, MotorTemperature, LV_ANIM_OFF); 
    
    lv_slider_set_value(ui_SliderBoardTemperature, (int32_t)aspep_packet.regs[12].value, LV_ANIM_OFF);
    sprintf(str, "%d°\n%d°", (int)aspep_packet.regs[12].value, (int)(aspep_packet.regs[12].value * 9 / 5)+32); // Board temperature
    lv_label_set_text(ui_LabelBoardTemperature, str);


    lv_label_set_text(ui_LabelBoardTemperature, str);
    lv_slider_set_value(ui_SliderBoardTemperature, Temperature, LV_ANIM_OFF); 
    
    //uint32_t L_temp; // Linear
    //L_temp = (uint32_t)(L_LowPassFilterBW)-1U;
    //L_temp *= (uint32_t)AvLinear;
    //L_temp += aspep_packet.regs[0].value;
    //L_temp /= (uint32_t)L_LowPassFilterBW;
    //AvLinear = (uint16_t)L_temp;
    AvLinear = aspep_packet.regs[0].value;
    int32_t Linear = ZeroL - AvLinear;
    if (Linear < 0)
      Linear = 0;
    if (Linear > 65535)
      Linear = 65535;
    float LinearInches, LinearSantims;    
    LinearInches = Linear * 8.86F / ZeroL; //  7398.286219F;
    LinearSantims = Linear * 22.5F / ZeroL; //  2912.711111F; // 0 - ZeroL eq 0 - 22.5 cm | cm =
    lv_obj_set_x(ui_Piston, (int16_t)((365 * LinearSantims / 22.5F)-185));
    lv_slider_set_value(ui_SliderLinear, (int32_t)LinearSantims*10, LV_ANIM_OFF);
     ESP_LOGD(LOG_TAG, "LinearSlider %.2f", LinearSantims);
    sprintf(str, "%.1f", LinearSantims); // LINEAR
    lv_label_set_text(ui_ElongCmValueLbl, str);
    sprintf(str, "%.1f", LinearInches); // LINEAR
    lv_label_set_text(ui_ElongInchValueLbl, str);
    uint16_t FlowPulses = aspep_packet.regs[6].value;
    float ElongInches, ElongSantims;
    ElongInches = FlowPulses *  0.0078564305F; // 0,015712861f - для одного цилиндра 
	L = (int16_t)ElongInches * 10.0f;
    ElongSantims = FlowPulses * 0.01995533347F; 
    //ElongInches = FlowPulses *  0.007572524F; // Retract
    //ElongSantims = FlowPulses * 0.019234212F;
    sprintf(str, "%.1f", ElongSantims); // FLOW cm
    lv_label_set_text(ui_FlowCmLbl, str);
    sprintf(str, "%.1f", ElongInches); // FLOW inch
    lv_label_set_text(ui_FlowInchLbl, str);
//    CrossState = aspep_packet.regs[7].value;
    // Check states changes
    static uint32_t oldtime = 0;
    static uint32_t curtime = 0;
    curtime = esp_timer_get_time();
	
	// Массивы для хранения данных
	//static int pressure_data[DATA_POINTS] = {0};
	//static int linear_data[DATA_POINTS] = {0};
	static int index = 0;

    if (curtime - oldtime > 250){
		oldtime = curtime;
		//pressure_data[index] = (int)pressure_psi/1000;
		//if(pressure_data[index] > 9) pressure_data[index] = 9;
		//linear_data[index] = (int)LinearInches;
		//if(linear_data[index] >9 ) linear_data[index] = 9;
		index++;
		if (index >= DATA_POINTS) index = 0;
    // Добавление новых данных в график
    lv_chart_set_value_by_id(ui_Chart1, pressure_series, index, (int)pressure_psi / 100);
    lv_chart_set_value_by_id(ui_Chart1, linear_series, index, (int)LinearInches * 10);
   // Обновление графика
    lv_chart_refresh(ui_Chart1);
	}
    CheckCrossStatesChanges();
    uint16_t Vbat = aspep_packet.regs[3].value;
    V = Vbat;
    sprintf(str, "%dv", Vbat);
    lv_label_set_text(ui_BatteryVolumeLbl, str);
    uint16_t Tcpu = aspep_packet.regs[8].value/1000;
    uint16_t Vcpu = aspep_packet.regs[9].value;
    uint16_t Vref = aspep_packet.regs[10].value;
    sprintf(str, "%04X\nBat  Cross %d°\nVbat %dmV Vref %dmV", CrossState, Tcpu, Vcpu, Vref); // Cross state
    lv_label_set_text(ui_Data, str);
    //float pwr = aspep_packet.regs[13].value & aspep_packet.regs[13].value; 
	uint32_t fault_st = ((uint32_t)aspep_packet.regs[15].value << 16) | (uint32_t)aspep_packet.regs[14].value;
    ESP_LOGI(LOG_TAG1, "%d %d %d %d %d %d", (int)pressure_psi, ((int)aspep_packet.regs[4].value / 8), (int)Vbat, (int)aspep_packet.regs[13].value, (int)aspep_packet.regs[11].value, (int)fault_st);
    /*
      sensors[SENSOR_VBUS_MAX].value = aspep_packet.regs[1].value;
      sensors[SENSOR_VBUS_MIN].value = aspep_packet.regs[2].value;
      sensors[SENSOR_FWD_ENERGY].value = (aspep_packet.regs[3].value);
      sensors[SENSOR_BCK_ENERGY].value = (aspep_packet.regs[4].value);
      sensors[SENSOR_FWD_TIME].value = (aspep_packet.regs[5].value) / 10;
      sensors[SENSOR_BCK_TIME].value = (aspep_packet.regs[6].value) / 10;
    */

    break;
  case FW_NAME:
  case NONE:
  default:
    break;
  }
}

void check_command(void) { //ToDataProc
  if (Requested.status == COMMAND_REQUESTED) {
    Requested.status = PREPARED;
    Requested.type = COMMAND;
  } else {
    if (Requested.type == COMMAND) {
      Requested.status = RECIVED;
      Requested.type = REGISTERS;
      }
    }
  }
 

void create_data(void) { //ToDataProc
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

  /*  sensors[SENSOR_TEMP].value = aspep_packet.regs[0].value;
      sensors[SENSOR_VBUS_MAX].value = aspep_packet.regs[1].value;
      sensors[SENSOR_VBUS_MIN].value value = aspep_packet.regs[3].value;
      sensors[SENSOR_BCK_ENERGY].value = aspep_packet.regs[4].value;
      sensors[SENSOR_FWD_TIME].value = aspep_packet.regs[5].value;
      sensors[SENSOR_BCK_TIME].value = aspep_packet.regs[6].value;
   // список получаемых регситров в произвольном порядке
        aspep_packet.regs[len++].id = MC_REG_HEATS_TEMP;
          aspep_packet.regs[len++].id = MC_REG_VBUS_MAX;
          aspep_packet.regs[len++].id = MC_REG_VBUS_MIN;
          aspep_packet.regs[len++].id = MC_REG_NRGFRWD;
          aspep_packet.regs[len++].id = MC_REG_NRGBACK;
          aspep_packet.regs[len++].id = MC_REG_CUTTING_TIME;
          aspep_packet.regs[len++].id = MC_REG_REVERSE_TIME;*/
  switch (Requested.type) {
  case FW_NAME:
    aspep_packet.regs[len++].id = MC_REG_FW_NAME;
    aspep_packet.regs_nums = len;
    ESP_LOGD(LOG_TAG, "FW_NAME");
    break;
  case REGISTERS:
    aspep_packet.regs[len++].id = MC_REG_LINEAR_VAL;      // 7889 Linear
    aspep_packet.regs[len++].id = MC_REG_OIL_PRESSURE;    // 7761 oil pressure
    aspep_packet.regs[len++].id = MC_REG_OIL_TEMPERATURE; // 7825 oil temperatue
    aspep_packet.regs[len++].id = MC_REG_BUS_VOLTAGE;     // 1425 bus voltage
    aspep_packet.regs[len++].id = MC_REG_HALL_SPEED;      // 3857 hall speed
    aspep_packet.regs[len++].id = MC_REG_MOTOR_TEMPERATURE;// 7697 motor temperature
    aspep_packet.regs[len++].id = MC_REG_FLOWMETER; // 7953 Flow meter
    aspep_packet.regs[len++].id = MC_REG_CROSS_STATE;
    aspep_packet.regs[len++].id = MC_REG_PUMP_PARAM1;
    aspep_packet.regs[len++].id = MC_REG_PUMP_PARAM2;
    aspep_packet.regs[len++].id = MC_REG_PUMP_PARAM3;
    aspep_packet.regs[len++].id = MC_REG_PUMP_PARAM4;
    aspep_packet.regs[len++].id = MC_REG_HEATS_TEMP;
    aspep_packet.regs[len++].id = MC_REG_STATUS;
    aspep_packet.regs[len++].id = MC_REG_FAULTS_FLAGS;
    //    aspep_packet.regs[len++].id = MC_REG_MOTOR_POWER; // 32 bit
    //    arrangement required //7001 motor power
    aspep_packet.regs_nums = len;
    ESP_LOGD(LOG_TAG, "REGISTERS");
    aspep_packet.tx_data[ind++] =
        (uint8_t)get_command(GET_DATA_ELEMENT, MOTOR_ID) & 0x00ff;
    aspep_packet.tx_data[ind++] =
        (uint8_t)get_command(GET_DATA_ELEMENT, MOTOR_ID) >> 8U;
    break;
  case COMMAND:
    aspep_packet.regs[len++].id = MC_REG_CROSS_STATE;
    aspep_packet.regs[len++].id = Requested.command; 
    Requested.command = 0;
    aspep_packet.regs_nums = len;
    aspep_packet.tx_data[ind++] =
        (uint8_t)get_command(SET_DATA_ELEMENT, MOTOR_ID) & 0x00ff;
    aspep_packet.tx_data[ind++] =
        (uint8_t)get_command(SET_DATA_ELEMENT, MOTOR_ID) >> 8U;

    ESP_LOGD(LOG_TAG, "COMMAND");
    break;
  case NONE:
  default:
    aspep_packet.regs_nums = len;
    break;
  }

  for (int i = 0; i < len; i++) {
    b16.source = aspep_packet.regs[i].id;
    aspep_packet.tx_data[ind++] = b16.res[0] | MOTOR_ID;
    aspep_packet.tx_data[ind++] = b16.res[1];
  }
  aspep_packet.tx_data_length = ind;
  aspep_packet.tx_data_type = DATA_PACKET;
  packet = (DATA_PACKET | (((uint32_t)aspep_packet.tx_data_length) << 4U));
  packet = compute_header_crc(packet);
  b32.source = packet;
  memcpy(aspep_packet.tx_header, b32.res, sizeof(b32.res));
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
	//ESP_LOGD("MotorHeat", "Temperature %d", AvMotorTemperature);
	switch (num) {
	case (0):
		temp = ((float)(10000.0 * AvMotorTemperature) /
				(float)(65535 - AvMotorTemperature));
		num = 1;
		//ESP_LOGD("MotorHeat", "0 %.3f", temp);
		break;
	case (1):
		temp = temp / 4700.0;
		num = 2;
		//ESP_LOGD("MotorHeat", "1 %.3f", temp);
		break;
	case (2):
		temp = logf(temp);
		num = 3;
		//ESP_LOGD("MotorHeat", "2 %.3f", temp);
		break;
	case (3):
		temp = temp * 0.00029193706719922;
		num = 4;
		//ESP_LOGD("MotorHeat", "3 %.3f", temp);
		break;
	case (4):
		temp = 0.00335401643468053 + temp;
		num = 5;
		//ESP_LOGD("MotorHeat", "4 %.3f", temp);
		break;
	case (5):
		num = 0;
		out = (1 / temp - 273.15);
		//ESP_LOGD("MotorHeat", "5 %.3f", out);
		break;
	default:
		num = 0;
	}
	return out;
}
