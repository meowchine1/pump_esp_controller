
#ifdef __cplusplus
extern "C" {
#endif

#include "aspep.h"
#include "ui.h"
#include <stdint.h>

 
void dataProc(void);
void check_command(void);
void create_data(void);
void init_timezone_texas_central(void);

/** @addtogroup Exported_macros
  * @{
  */
#define SET_BIT(REG, BIT)     ((REG) |= (BIT))

#define CLEAR_BIT(REG, BIT)   ((REG) &= ~(BIT))

#define READ_BIT(REG, BIT)    ((REG) & (BIT))

#define CLEAR_REG(REG)        ((REG) = (0x0))

#define WRITE_REG(REG, VAL)   ((REG) = (VAL))

#define READ_REG(REG)         ((REG))

#define MODIFY_REG(REG, CLEARMASK, SETMASK)  WRITE_REG((REG), (((READ_REG(REG)) & (~(CLEARMASK))) | (SETMASK)))

#define POSITION_VAL(VAL)     (__CLZ(__RBIT(VAL)))
 
extern void utc_update(uint32_t UnixTime);
#ifdef __cplusplus
}
#endif
/*typedef struct {
    float torque;
    int speed_rpm;
    int pressure_psi;
    int pressure_threshold;
    int oil_temp_c;
    int oil_temp_f;
    int motor_temp_c;
    int motor_temp_f;
    int board_temp;
    int power;
    //float linear_cm;
    //float linear_in;
    float flow_cm;
    float flow_in;
    uint16_t battery_mv;
    uint16_t vcpu;
    uint16_t elong_time;
    uint16_t button_state;
    char debug_str[128];
    
} UiData_t;*/
