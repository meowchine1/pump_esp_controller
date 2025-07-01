#include <unistd.h>

#define	dont_use				0x0001  //MOTOR_ID bit
#define	ButtonMotorDisp			0x0002
#define	ButtonMotor1_ 			0x0004
#define	ButtonMotor2_			0x0008
#define	ButtonElongDisp			0x0010
#define	ButtonElong1_			0x0020
#define	ButtonElong2_			0x0040
#define	ButtonRetractDisp		0x0080
#define	ButtonRetract1_			0x0100
#define	ButtonRetract2_			0x0200
#define	ButtonZeroPressed 		0x0400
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
void btnZeroLinear(void);