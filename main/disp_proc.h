#ifndef MAIN_DISP_PROC_H_
#define MAIN_DISP_PROC_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <unistd.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "pump_data.h"

#define	dont_use				0x0001  //MOTOR_ID bit
#define	ButtonMotorDisp			0x0002
#define	ButtonMotor1_ 			0x0004
#define	ButtonMotor2_			0x0008
#define	ButtonElongDisp			0x0010
#define	ButtonElong1_			0x0020
#define	ButtonElong2_			0x0040
#define	ButtonRetractDisp		0x0080
#define wifi_connected_          0x0100
#define lte_connected_           0x0200
#define	UnixTimeUpdateNeed 		0x0400
#define	ZeroLinear_cmd			0x0800
#define	ValveElongActiv			0x1000
#define	ValveRetractActiv		0x2000
#define	MotorRun				0x4000
#define	StrobeMC				0x8000

// Main defenition for MC
typedef enum {
    Touch_Motor,
    Touch_Elong,
    Touch_Retract,
    Touch_Zero,
    Touch_Calib_Start,
    Touch_Calib_Stop,
    Touch_Calib_Save,
    Touch_Calib_Elong1sec,
    Touch_Calib_Elong01sec,
    Touch_Calib_Retract1sec,
    Touch_Calib_Retract01sec,
    // Добавьте дополнительные кнопки по мере необходимости
    Touch_Count // Счетчик для количества кнопок
} TouchButtonType;

typedef enum {
    // Основные кнопки
    btnStart,
    btnValve1,
    btnValve2,
    btnZeroLinear,

    // Состояния переключателей
    btnMotor_checked_ev,
    btnMotor_unchecked_ev,
    btnValve1_checked_ev,
    btnValve1_unchecked_ev,
    btnValve2_checked_ev,
    btnValve2_unchecked_ev,

    // Нажатия кнопок
    btnMotor_pressed_ev,
    btnValve1_pressed_ev,
    btnValve2_pressed_ev,
    btnCalibStart_pressed_ev,
    btnCalibStop_pressed_ev,
    btnCalibElong1sec_pressed_ev,
    btnCalibElong01sec_pressed_ev,
    btnCalibRetract1sec_pressed_ev,
    btnCalibRetract01sec_pressed_ev,
    btnCalibSave_pressed_ev,

    // Цифровые кнопки
    fn_dig_0_ev,
    fn_dig_1_ev,
    fn_dig_2_ev,
    fn_dig_3_ev,
    fn_dig_4_ev,
    fn_dig_5_ev,
    fn_dig_6_ev,
    fn_dig_7_ev,
    fn_dig_8_ev,
    fn_dig_9_ev,
    fn_dig_BKSP_ev,
    fn_dig_ENTER_ev,

    // Поле давления
    btnCalibPressureField_ev,

    // Общее количество событий (можно использовать для проверки диапазона)
    btnEvent_Count
} btn_event_t;
extern btn_event_t btn_event;

//void CheckCrossStatesChanges(void);
void init_button_map(void);
void btn_event_handler(TouchButtonType btn_code);
void btn_calib_pressure (void);
void btn_digit_pressure (uint8_t digit);
/*void btnStartON(void);
void btnStartOFF(void);
void btnValve1ON(void);
void btnValve1OFF(void);
void btnValve2ON(void);
void btnValve2OFF(void);*/
//void btnZeroLinear(void);


#ifdef __cplusplus
}
#endif

#endif /* MAIN_DISP_PROC_H_ */

