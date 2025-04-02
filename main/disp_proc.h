


#define	dont_use					0x0001  //0
#define	ButtonMotorON_cmd			0x0002  //1
#define	ButtonElongON_cmd			0x0004  //2
#define	ButtonRetractON_cmd			0x0008  //3
#define	ButtonMotorPressed 			0x0010  //4
#define	ButtonElongPressed			0x0020  //5
#define	ButtonRetractPressed		0x0040  //6
#define	ButtonZeroPressed 			0x0080  //7
#define	ZeroLinear_cmd				0x0100  //8
#define	ButtonMotorOFF_cmd			0x0200  //9
#define	ButtonElongOFF_cmd			0x0400  //10
#define	ButtonRetractOFF_cmd		0x0800  //11
#define	ValveElongActiv				0x1000  //12
#define	ValveRetractActiv			0x2000  //13
#define	MotorRun					0x4000  //14
#define	Reserved					0x8000  //15



void btnStartON(void);
void btnStartOFF(void);
void btnValve1ON(void);
void btnValve1OFF(void);
void btnValve2ON(void);
void btnValve2OFF(void);
void btnZeroLinear(void);