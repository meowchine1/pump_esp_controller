#include "aspep.h"
#include "ui.h"
#include <stdint.h>

extern bool Data_CRC_Valid;

void dataProc(void);
void check_command(void);
void create_data(void);
void init_timezone_texas_central(void);
void ui_update_callback(void);
extern volatile bool ui_data_ready;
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

#define BIT_ROSE(prev, curr, mask)   (!(READ_BIT(prev, mask)) &&  READ_BIT(curr, mask))
#define BIT_FELL(prev, curr, mask)   ( (READ_BIT(prev, mask)) && !READ_BIT(curr, mask))

typedef enum {
    FW_NAME,
    REGISTERS,
    COMMAND,
    NONE
} requested_type_t;

typedef enum {
    PREPARED,   // запрос готов к отправке
    WAS_SENT,   // отправлен, ждём ответ
    RECEIVED    // ответ получен, готов к обработке
} requested_status_t;

typedef struct {
    requested_type_t  type;
    requested_status_t status;
    uint32_t          command;
    bool              command_pending;  // флаг отложенной команды
    bool              fw_name_pending;  // флаг запроса fw_name
} request_status_t;
extern request_status_t Requested;

void send_command(uint16_t mc_reg, uint32_t cmd_value);
void request_fw_name(void);