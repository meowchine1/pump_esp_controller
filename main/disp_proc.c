#include "disp_proc.h"
#include "core/lv_obj.h"
#include "data_proc.h"
#include "esp_log.h"
#include "ui.h"
#include <stdint.h>

#define TAG "DISP"
extern request_status_t Requested;
extern uint16_t ZeroL, AvLinear;
extern aspep_t aspep_packet;
extern uint32_t millis(void);
extern uint16_t CrossState;

void ButtonStates(void) {
  if ((lv_obj_has_state(ui_StartMotorBtn, LV_STATE_CHECKED) == true)) {
    SET_BIT(CrossState, ButtonMotorDisp);
  } else {
    CLEAR_BIT(CrossState, ButtonMotorDisp);
  }
  if ((lv_obj_has_state(ui_Valve1Btn, LV_STATE_CHECKED) == true)) {
    SET_BIT(CrossState, ButtonElongDisp);
  } else {
    CLEAR_BIT(CrossState, ButtonElongDisp);
  }
  if ((lv_obj_has_state(ui_Valve2Btn, LV_STATE_CHECKED) == true)) {
    SET_BIT(CrossState, ButtonRetractDisp);
  } else {
    CLEAR_BIT(CrossState, ButtonRetractDisp);
  }
}

void btnStartON(void) {
  SET_BIT(CrossState, ButtonMotorDisp);
  //  ButtonStates();
  Requested.command = CrossState;
  lv_label_set_text(ui_StartMotorLbl, "STOP\nMOTOR");
  Requested.status = COMMAND_REQUESTED;
  ESP_LOGD(TAG, "PRESSED MOTOR ON");
}

void btnStartOFF(void) {
  CLEAR_BIT(CrossState, ButtonMotorDisp);
  //  ButtonStates();
  Requested.command = CrossState;
  lv_label_set_text(ui_StartMotorLbl, "START\nMOTOR");
  Requested.status = COMMAND_REQUESTED;
  ESP_LOGD(TAG, "PRESSED MOTOR OFF");
}

void btnValve1ON(void) {
  SET_BIT(CrossState, ButtonElongDisp);
  //  ButtonStates();
  Requested.command = CrossState;
  Requested.status = COMMAND_REQUESTED;
  ESP_LOGD(TAG, "PRESSED VALVE 1 ON");
}

void btnValve1OFF(void) {
  CLEAR_BIT(CrossState, ButtonElongDisp);
  //  ButtonStates();
  Requested.command = CrossState;
  Requested.status = COMMAND_REQUESTED;
  ESP_LOGD(TAG, "PRESSED VALVE 1 OFF");
}

void btnValve2ON(void) {
  SET_BIT(CrossState, ButtonRetractDisp);
  //  ButtonStates();
  Requested.command = CrossState;
  Requested.status = COMMAND_REQUESTED;
  ESP_LOGD(TAG, "PRESSED VALVE 2 ON");
}

void btnValve2OFF(void) {
  CLEAR_BIT(CrossState, ButtonRetractDisp);
  //  ButtonStates();
  Requested.command = CrossState;
  Requested.status = COMMAND_REQUESTED;
  ESP_LOGD(TAG, "PRESSED VALVE 2 ");
}

void btnZeroLinear(void) {
  ZeroL = AvLinear;
  SET_BIT(CrossState, ZeroLinear_cmd);
  Requested.command = CrossState;
  // Requested.command = 0x0100;
  Requested.status = COMMAND_REQUESTED;
}

void CheckCrossStatesChanges(void) {
  uint16_t param = aspep_packet.regs[7].value;
  // Manage new states
  if (READ_BIT(CrossState, StrobeMC) == READ_BIT(param, StrobeMC)) {
    // nothing
  } else {
	  if(READ_BIT(param, StrobeMC) == StrobeMC){
		  SET_BIT(CrossState, StrobeMC);
	  }else{
		  CLEAR_BIT(CrossState, StrobeMC);
	  }
    // Enable Motor Button
    if (READ_BIT(param, ButtonMotorDisp) == ButtonMotorDisp) {
      SET_BIT(CrossState, ButtonMotorDisp);
      lv_obj_add_state(ui_StartMotorBtn, LV_STATE_CHECKED);
      lv_label_set_text(ui_StartMotorLbl, "STOP\nMOTOR"); // изменение надписи
    } else {
      // Disable Motor Button
      CLEAR_BIT(CrossState, ButtonMotorDisp);
      lv_obj_clear_state(ui_StartMotorBtn, LV_STATE_CHECKED);
      lv_label_set_text(ui_StartMotorLbl, "START\nMOTOR"); // изменение надписи
    }

    
    if (READ_BIT(param, ButtonElongDisp) == ButtonElongDisp) {
      SET_BIT(CrossState, ButtonElongDisp);
      lv_obj_add_state(ui_Valve1Btn, LV_STATE_CHECKED);
    } else {
      // Disable Elongation Button
      CLEAR_BIT(CrossState, ButtonElongDisp);
      lv_obj_clear_state(ui_Valve1Btn, LV_STATE_CHECKED);
    }
    // Enable Retract Button
    if (READ_BIT(param, ButtonRetractDisp) == ButtonRetractDisp) {
      SET_BIT(CrossState, ButtonRetractDisp);
      lv_obj_add_state(ui_Valve2Btn, LV_STATE_CHECKED);
    } else {
      // Disable Retract Button
      CLEAR_BIT(CrossState, ButtonRetractDisp);
      lv_obj_clear_state(ui_Valve2Btn, LV_STATE_CHECKED);
    }
    ESP_LOGD("CHECK", "CrossState %04X param %04X", CrossState, param);
//    Requested.command = CrossState;
//    Requested.status = COMMAND_REQUESTED;
  }
}