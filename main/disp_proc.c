
#include "disp_proc.h"
#include "data_proc.h"
#include "esp_log.h"
#include "ui.h"

#define TAG "DISP:"
extern request_status_t Requested;
extern uint16_t ZeroL, AvLinear;

void btnStartON(void) {
	Requested.command = SET_BIT(CrossState, ButtonMotorPressed); 
	lv_label_set_text(ui_StartMotorLbl, "STOP\nMOTOR");
    Requested.status = COMMAND_REQUESTED;
    ESP_LOGD(TAG, "PRESSED MOTOR ON");
}	
	
void btnStartOFF(void) {
	Requested.command = CLEAR_BIT(CrossState, ButtonMotorPressed);  
	lv_label_set_text(ui_StartMotorLbl, "START\nMOTOR");
    Requested.status = COMMAND_REQUESTED;
    ESP_LOGD(TAG, "PRESSED MOTOR OFF");
   }
   
void btnValve1ON(void){
	Requested.command = SET_BIT(CrossState, ButtonElongPressed); 
    Requested.status = COMMAND_REQUESTED;
    ESP_LOGD(TAG, "PRESSED VALVE 1 ON");
}

void btnValve1OFF(void){
	Requested.command = CLEAR_BIT(CrossState, ButtonElongPressed); 
    Requested.status = COMMAND_REQUESTED;
    ESP_LOGD(TAG, "PRESSED VALVE 1 OFF");
}

void btnValve2ON(void){
    Requested.command = SET_BIT(CrossState, ButtonRetractPressed); 
    Requested.status = COMMAND_REQUESTED;
    ESP_LOGD(TAG, "PRESSED VALVE 2 ON");
}

void btnValve2OFF(void){
	Requested.command = CLEAR_BIT(CrossState, ButtonRetractPressed); 
	Requested.status = COMMAND_REQUESTED;
    ESP_LOGD(TAG, "PRESSED VALVE 2 ");
}

void btnZeroLinear(void){
	ZeroL = AvLinear; 
	Requested.command = SET_BIT(CrossState, ZeroLinear_cmd);
	//Requested.command = 0x0100;
    Requested.status = COMMAND_REQUESTED;
}
