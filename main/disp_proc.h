#include <unistd.h>

#define	dont_use				0x0001  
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

void CheckCrossStatesChanges(void);
void init_button_map(void);
void btn_event_handler(uint16_t btn_code);
/*void btnStartON(void);
void btnStartOFF(void);
void btnValve1ON(void);
void btnValve1OFF(void);
void btnValve2ON(void);
void btnValve2OFF(void);*/
void btnZeroLinear(void);