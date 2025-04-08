


#define	dont_use				0x0001  
#define	ButtonMotor0			0x0002
#define	ButtonMotor1 			0x0004
#define	ButtonMotor2			0x0008
#define	ButtonElong0			0x0010
#define	ButtonElong1			0x0020
#define	ButtonElong2			0x0040
#define	ButtonRetract0			0x0080
#define	ButtonRetract1			0x0100
#define	ButtonRetract2			0x0200
#define	ButtonZeroPressed 		0x0400
#define	ZeroLinear_cmd			0x0800
#define	ValveElongActiv			0x1000
#define	ValveRetractActiv		0x2000
#define	MotorRun				0x4000
#define	Reserved				0x8000

void CheckCrossStatesChanges(void);

void btnStartON(void);
void btnStartOFF(void);
void btnValve1ON(void);
void btnValve1OFF(void);
void btnValve2ON(void);
void btnValve2OFF(void);
void btnZeroLinear(void);