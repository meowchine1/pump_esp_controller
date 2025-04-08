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

void btnStartON(void) {
  SET_BIT(CrossState, ButtonMotor0);
  Requested.command = CrossState;
  lv_label_set_text(ui_StartMotorLbl, "STOP\nMOTOR");
  Requested.status = COMMAND_REQUESTED;
  ESP_LOGD(TAG, "PRESSED MOTOR ON");
}

void btnStartOFF(void) {
  CLEAR_BIT(CrossState, ButtonMotor0);
  Requested.command = CrossState;
  lv_label_set_text(ui_StartMotorLbl, "START\nMOTOR");
  Requested.status = COMMAND_REQUESTED;
  ESP_LOGD(TAG, "PRESSED MOTOR OFF");
}

void btnValve1ON(void) {
  SET_BIT(CrossState, ButtonElong0);
  Requested.command = CrossState;
  Requested.status = COMMAND_REQUESTED;
  ESP_LOGD(TAG, "PRESSED VALVE 1 ON");
}

void btnValve1OFF(void) {
  CLEAR_BIT(CrossState, ButtonElong0);
  Requested.command = CrossState;
  Requested.status = COMMAND_REQUESTED;
  ESP_LOGD(TAG, "PRESSED VALVE 1 OFF");
}

void btnValve2ON(void) {
  SET_BIT(CrossState, ButtonRetract0);
  Requested.command = CrossState;
  Requested.status = COMMAND_REQUESTED;
  ESP_LOGD(TAG, "PRESSED VALVE 2 ON");
}

void btnValve2OFF(void) {
  CLEAR_BIT(CrossState, ButtonRetract0);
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
  if (READ_BIT(CrossState, (ButtonMotor1 | ButtonElong1 | ButtonRetract1)) ==
      READ_BIT(param, (ButtonMotor1 | ButtonElong1 | ButtonRetract1))) {
    // nothing
  } else {
    // Включение кнопки со стороны МС или Remote
    if ((READ_BIT(CrossState, ButtonMotor1) == 0) && // пришел запрос
        (READ_BIT(param, ButtonMotor1) == ButtonMotor1)) { // на поднятие кнопки
      SET_BIT(CrossState, ButtonMotor1);
      if (READ_BIT(CrossState, ButtonMotor0) == 0) { // кнопка Мотор не нажата
        SET_BIT(CrossState, ButtonMotor0); // статус кнопки сменили
        lv_obj_add_state(ui_StartMotorBtn, LV_STATE_CHECKED);
        lv_label_set_text(ui_StartMotorLbl, "STOP\nMOTOR"); // изменение надписи
      }
    }
    // Выключение кнопки со стороны МС или Remote
    if ((READ_BIT(CrossState, ButtonMotor1) == ButtonMotor1) &&
        (READ_BIT(param, ButtonMotor1) == 0)) {
      CLEAR_BIT(CrossState, ButtonMotor1);
      if (READ_BIT(CrossState, ButtonMotor0) == ButtonMotor0) {
        CLEAR_BIT(CrossState, ButtonMotor0);
        lv_obj_clear_state(ui_StartMotorBtn, LV_STATE_CHECKED);
        lv_label_set_text(ui_StartMotorLbl, "START\nMOTOR");
      }
    }
    if ((READ_BIT(CrossState, ButtonElong1) == 0) &&
        (READ_BIT(param, ButtonElong1) == ButtonElong1)) {
      SET_BIT(CrossState, ButtonElong1);
      if (READ_BIT(CrossState, ButtonElong0) == 0) {
        SET_BIT(CrossState, ButtonElong0);
        lv_obj_add_state(ui_Valve1Btn, LV_STATE_CHECKED);
      }
    }
    if ((READ_BIT(CrossState, ButtonElong1) == ButtonElong1) &&
        (READ_BIT(param, ButtonElong1) == 0)) {
      CLEAR_BIT(CrossState, ButtonElong1);
      if (READ_BIT(CrossState, ButtonElong0) == ButtonElong0) {
        CLEAR_BIT(CrossState, ButtonElong0);
        lv_obj_clear_state(ui_Valve1Btn, LV_STATE_CHECKED);
      }
    }
    if ((READ_BIT(CrossState, ButtonRetract1) == 0) &&
        (READ_BIT(param, ButtonRetract1) == ButtonRetract1)) {
      SET_BIT(CrossState, ButtonRetract1);
      if ((READ_BIT(CrossState, ButtonRetract0) == 0)) {
        SET_BIT(CrossState, ButtonRetract0);
        lv_obj_clear_state(ui_Valve2Btn, LV_STATE_CHECKED);
      }
    }
    if ((READ_BIT(CrossState, ButtonRetract1) == ButtonRetract1) &&
        (READ_BIT(param, ButtonRetract1) == 0)) {
      CLEAR_BIT(CrossState, ButtonRetract1);
      if ((READ_BIT(CrossState, ButtonRetract0) == 0)) {
        CLEAR_BIT(CrossState, ButtonRetract0);
        lv_obj_clear_state(ui_Valve2Btn, LV_STATE_CHECKED);
      }
    }
    // in the end we set new value
    ESP_LOGD("CHECK", "CrossState %04X param %04X", CrossState, param);
    Requested.command = CrossState;
    Requested.status = COMMAND_REQUESTED;
  }
}