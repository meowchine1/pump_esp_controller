
#include "aspep.h"
#include "byteswap.h"
// #include <iostream>
/*#include <string.h>
#include "cmd.h"
#include "esp_freertos_hooks.h"
#include "esp_log.h"
#include "esp_system.h"

#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "hal/uart_types.h"
#include "misc/lv_anim.h"
#include "widgets/lv_slider.h"
#include <stdint.h>
#include <stdio.h>
// #include
"freertos/semphr.h"
// #include "freertos/task.h"
#define portTICK_RATE_MS 30*/

#define INVERT_BYTE(a)                                                         \
  ((a & 1) << 7) | ((a & 2) << 5) | ((a & 4) << 3) | ((a & 8) << 1) |          \
      ((a & 16) >> 1) | ((a & 32) >> 3) | ((a & 64) >> 5) | ((a & 128) >> 7)
#include "aspep.h"
#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "soc/gpio_num.h"
#include "string.h"
#include "ui.h"

#define UART_NUM UART_NUM_1

// static const int RX_BUF_SIZE = 1024;
#define RX_BUF_SIZE (1024)

#define TXD_PIN (GPIO_NUM_17)
#define RXD_PIN (GPIO_NUM_18)

#define L_LowPassFilterBW 4

uint16_t ZeroL = 59577; // R1 = 2200 R2 = 3300 ohm 5 V to 3 V
uint16_t AvLinear = 0;
int32_t AvOilTemperature = 0;
int32_t AvMotorTemperature = 0;
int32_t AvBoardTemperature = 0;
request_status_t Requested = {
    .type = REGISTERS, .status = RECIVED, .command = 0};
int32_t CtoF(uint32_t *C);
void mcp_init(void) {
  const uart_config_t uart_config = {
      .baud_rate = 115200, // 1843200,
      .data_bits = UART_DATA_8_BITS,
      .parity = UART_PARITY_DISABLE,
      .stop_bits = UART_STOP_BITS_1,
      .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
      .source_clk = UART_SCLK_DEFAULT,
  };
  // We won't use a buffer for sending data.
  uart_driver_install(UART_NUM, RX_BUF_SIZE * 2, 0, 0, NULL, 0);
  uart_param_config(UART_NUM, &uart_config);
  uart_set_pin(UART_NUM, TXD_PIN, RXD_PIN, UART_PIN_NO_CHANGE,
               UART_PIN_NO_CHANGE);
}

static uint8_t const CRC4_Lookup8[] = {
    /*          0,    1,    2,    3,    4,    5,    6,    7,    8,    9,   A, B,
       C,    D,    E,    F */
    /* 0 */ 0x00, 0x02, 0x04, 0x06, 0x08, 0x0a, 0x0c, 0x0e,
    0x07,         0x05, 0x03, 0x01, 0x0f, 0x0d, 0x0b, 0x09,
    /* 1 */ 0x07, 0x05, 0x03, 0x01, 0x0f, 0x0d, 0x0b, 0x09,
    0x00,         0x02, 0x04, 0x06, 0x08, 0x0a, 0x0c, 0x0e,
    /* 2 */ 0x0e, 0x0c, 0x0a, 0x08, 0x06, 0x04, 0x02, 0x00,
    0x09,         0x0b, 0x0d, 0x0f, 0x01, 0x03, 0x05, 0x07,
    /* 3 */ 0x09, 0x0b, 0x0d, 0x0f, 0x01, 0x03, 0x05, 0x07,
    0x0e,         0x0c, 0x0a, 0x08, 0x06, 0x04, 0x02, 0x00,
    /* 4 */ 0x0b, 0x09, 0x0f, 0x0d, 0x03, 0x01, 0x07, 0x05,
    0x0c,         0x0e, 0x08, 0x0a, 0x04, 0x06, 0x00, 0x02,
    /* 5 */ 0x0c, 0x0e, 0x08, 0x0a, 0x04, 0x06, 0x00, 0x02,
    0x0b,         0x09, 0x0f, 0x0d, 0x03, 0x01, 0x07, 0x05,
    /* 6 */ 0x05, 0x07, 0x01, 0x03, 0x0d, 0x0f, 0x09, 0x0b,
    0x02,         0x00, 0x06, 0x04, 0x0a, 0x08, 0x0e, 0x0c,
    /* 7 */ 0x02, 0x00, 0x06, 0x04, 0x0a, 0x08, 0x0e, 0x0c,
    0x05,         0x07, 0x01, 0x03, 0x0d, 0x0f, 0x09, 0x0b,
    /* 8 */ 0x01, 0x03, 0x05, 0x07, 0x09, 0x0b, 0x0d, 0x0f,
    0x06,         0x04, 0x02, 0x00, 0x0e, 0x0c, 0x0a, 0x08,
    /* 9 */ 0x06, 0x04, 0x02, 0x00, 0x0e, 0x0c, 0x0a, 0x08,
    0x01,         0x03, 0x05, 0x07, 0x09, 0x0b, 0x0d, 0x0f,
    /* A */ 0x0f, 0x0d, 0x0b, 0x09, 0x07, 0x05, 0x03, 0x01,
    0x08,         0x0a, 0x0c, 0x0e, 0x00, 0x02, 0x04, 0x06,
    /* B */ 0x08, 0x0a, 0x0c, 0x0e, 0x00, 0x02, 0x04, 0x06,
    0x0f,         0x0d, 0x0b, 0x09, 0x07, 0x05, 0x03, 0x01,
    /* C */ 0x0a, 0x08, 0x0e, 0x0c, 0x02, 0x00, 0x06, 0x04,
    0x0d,         0x0f, 0x09, 0x0b, 0x05, 0x07, 0x01, 0x03,
    /* D */ 0x0d, 0x0f, 0x09, 0x0b, 0x05, 0x07, 0x01, 0x03,
    0x0a,         0x08, 0x0e, 0x0c, 0x02, 0x00, 0x06, 0x04,
    /* E */ 0x04, 0x06, 0x00, 0x02, 0x0c, 0x0e, 0x08, 0x0a,
    0x03,         0x01, 0x07, 0x05, 0x0b, 0x09, 0x0f, 0x0d,
    /* F */ 0x03, 0x01, 0x07, 0x05, 0x0b, 0x09, 0x0f, 0x0d,
    0x04,         0x06, 0x00, 0x02, 0x0c, 0x0e, 0x08, 0x0a};

static uint8_t const CRC4_Lookup4[] = {
    /*   0,    1,    2,    3,    4,    5,    6,    7,    8,    9,   A,     B, C,
       D,    E,    F */
    0x00, 0x07, 0x0e, 0x09, 0x0b, 0x0c, 0x05, 0x02,
    0x01, 0x06, 0x0f, 0x08, 0x0a, 0x0d, 0x04, 0x03};

aspep_t aspep_packet;

static const char *LOG_TAG = "sensor";
sensors_t sensors[SENSOR_LAST];

uint32_t compute_header_crc(uint32_t headerPtr) {
  uint8_t crc = 0;
  uint32_t header = headerPtr;
  header &= 0x0fffffffU;

  crc = CRC4_Lookup8[crc ^ (uint8_t)(header & 0xffU)];
  crc = CRC4_Lookup8[crc ^ (uint8_t)((header >> 8U) & 0xffU)];
  crc = CRC4_Lookup8[crc ^ (uint8_t)((header >> 16U) & 0xffU)];
  crc = CRC4_Lookup4[crc ^ (uint8_t)((header >> 24U) & 0x0fU)];
  headerPtr |= (uint32_t)crc << 28;
  return headerPtr;
}

/*static bool check_header_crc(uint32_t header) {
  uint8_t crc = 0;
  crc = CRC4_Lookup8[crc ^ (uint8_t)(header         & 0xffU)];
  crc = CRC4_Lookup8[crc ^ (uint8_t)((header >> 8U) & 0xffU)];
  crc = CRC4_Lookup8[crc ^ (uint8_t)((header >> 16U) & 0xffU)];
  crc = CRC4_Lookup8[crc ^ (uint8_t)((header >> 24U) & 0xffU)];
  return (crc == 0U);
}
*/

void create_beacon(void) {
  //     0x05,
  //     0xc3,
  //     0x00,
  //     0x60};
  //   uint32_t packet = 0;
  //   aspep_capabilities_t capabilities;
  // capabilities.version =  (uint8_t)((packetHeader &0x70U) >> 4U); /*Bits 4 to
  // 6*/ capabilities.data_crc = 0 >> 7U;      /*Bit 7 */
  // capabilities.rx_max_size =  0 &0x3FU; /*Bits 8 to  13*/
  // capabilities.txs_max_size = (uint8_t)((packetHeader&0x01FC000U)  >> 14);
  // /*Bits 14 to 20 */ capabilities.txa_max_size =
  // (uint8_t)((packetHeader&0xFE00000U) >> 21); /*Bits 21 to 27  */ packet =
  // (BEACON
  //            | (((uint32_t)capabilities.version) << 4U)
  //            | (((uint32_t)capabilities.data_crc) << 7U)
  //            | (((uint32_t)capabilities.rx_max_size) << 8U)
  //            | (((uint32_t)capabilities.txs_max_size) << 14U)
  //            | (((uint32_t)capabilities.txa_max_size) << 21U));
  aspep_packet.tx_data_type = BEACON;
  aspep_packet.tx_data_length = 4;
  /*union {
      uint32_t u;
      uint8_t r[4];
  } data;
  data.u = __bswap_32(0x05c30060);
  //memcpy(aspep_packet.tx_data, data.r, aspep_packet.tx_data_length);*/
  *(uint32_t *)aspep_packet.tx_data = __bswap_32(0x05c30060); // По уму это значение надо получить от МС издесь использовать - при смене версии протокола перестанет работать
  //*(uint32_t *)aspep_packet.tx_data = (0x05c30060);
}

void create_ping(void) {
  Requested.type = REGISTERS; // Если COMMAND не отработана и сброщено
                              // соединение - начинаем с чтения регистров
  aspep_packet.tx_data_type = PING;
  aspep_packet.tx_data_length = 4;
  /*union {
      uint32_t u;
      uint8_t r[4];
  } data;
  data.u = __bswap_32(0x06000060);
  memcpy(aspep_packet.tx_data, data.r, aspep_packet.tx_data_length);
  */
  *(uint32_t *)aspep_packet.tx_data = __bswap_32(0x06000060);
}

uint16_t get_command(uint16_t command, uint16_t motor_id) {
  command |= motor_id;
  return command;
}
void check_command(void) { //ToDataProc
  if (Requested.status == COMMAND_REQUESTED) {
    Requested.status = PREPARED;
    Requested.type = COMMAND;
  } else {
    if (Requested.type == COMMAND) {
      Requested.status = RECIVED;
      Requested.type = REGISTERS;
    }
  }
}
void create_data(void) { //ToDataProc
  uint32_t packet = 0;
  int len = 0;
  int ind = 0;

  union {
    uint16_t source;
    uint8_t res[2];
  } b16;
  union {
    uint32_t source;
    uint8_t res[4];
  } b32;

  /*  sensors[SENSOR_TEMP].value = aspep_packet.regs[0].value;
      sensors[SENSOR_VBUS_MAX].value = aspep_packet.regs[1].value;
      sensors[SENSOR_VBUS_MIN].value value = aspep_packet.regs[3].value;
      sensors[SENSOR_BCK_ENERGY].value = aspep_packet.regs[4].value;
      sensors[SENSOR_FWD_TIME].value = aspep_packet.regs[5].value;
      sensors[SENSOR_BCK_TIME].value = aspep_packet.regs[6].value;
   // список получаемых регситров в произвольном порядке
        aspep_packet.regs[len++].id = MC_REG_HEATS_TEMP;
          aspep_packet.regs[len++].id = MC_REG_VBUS_MAX;
          aspep_packet.regs[len++].id = MC_REG_VBUS_MIN;
          aspep_packet.regs[len++].id = MC_REG_NRGFRWD;
          aspep_packet.regs[len++].id = MC_REG_NRGBACK;
          aspep_packet.regs[len++].id = MC_REG_CUTTING_TIME;
          aspep_packet.regs[len++].id = MC_REG_REVERSE_TIME;*/
  switch (Requested.type) {
  case FW_NAME:
    aspep_packet.regs[len++].id = MC_REG_FW_NAME;
    aspep_packet.regs_nums = len;
    ESP_LOGD(LOG_TAG, "FW_NAME");
    break;
  case REGISTERS:
    aspep_packet.regs[len++].id = MC_REG_LINEAR_VAL;      // 7889 Linear
    aspep_packet.regs[len++].id = MC_REG_OIL_PRESSURE;    // 7761 oil pressure
    aspep_packet.regs[len++].id = MC_REG_OIL_TEMPERATURE; // 7825 oil temperatue
    aspep_packet.regs[len++].id = MC_REG_BUS_VOLTAGE;     // 1425 bus voltage
    aspep_packet.regs[len++].id = MC_REG_HALL_SPEED;      // 3857 hall speed
    aspep_packet.regs[len++].id = MC_REG_MOTOR_TEMPERATURE;// 7697 motor temperature
    aspep_packet.regs[len++].id = MC_REG_FLOWMETER; // 7953 Flow meter
    aspep_packet.regs[len++].id = MC_REG_CROSS_STATE;
    aspep_packet.regs[len++].id = MC_REG_PUMP_PARAM1;
    aspep_packet.regs[len++].id = MC_REG_PUMP_PARAM2;
    aspep_packet.regs[len++].id = MC_REG_PUMP_PARAM3;
    aspep_packet.regs[len++].id = MC_REG_PUMP_PARAM4;
    aspep_packet.regs[len++].id = MC_REG_HEATS_TEMP;
    //    aspep_packet.regs[len++].id = MC_REG_MOTOR_POWER; // 32 bit
    //    arrangement required //7001 motor power
    aspep_packet.regs_nums = len;
    ESP_LOGD(LOG_TAG, "REGISTERS");
    aspep_packet.tx_data[ind++] =
        (uint8_t)get_command(GET_DATA_ELEMENT, MOTOR_ID) & 0x00ff;
    aspep_packet.tx_data[ind++] =
        (uint8_t)get_command(GET_DATA_ELEMENT, MOTOR_ID) >> 8U;
    break;
  case COMMAND:
    aspep_packet.regs[len++].id = MC_REG_CROSS_STATE;
    aspep_packet.regs[len++].id = Requested.command; 
    Requested.command = 0;
    aspep_packet.regs_nums = len;
    aspep_packet.tx_data[ind++] =
        (uint8_t)get_command(SET_DATA_ELEMENT, MOTOR_ID) & 0x00ff;
    aspep_packet.tx_data[ind++] =
        (uint8_t)get_command(SET_DATA_ELEMENT, MOTOR_ID) >> 8U;

    ESP_LOGD(LOG_TAG, "COMMAND");
    break;
  case NONE:
  default:
    aspep_packet.regs_nums = len;
    break;
  }

  for (int i = 0; i < len; i++) {
    b16.source = aspep_packet.regs[i].id;
    aspep_packet.tx_data[ind++] = b16.res[0] | MOTOR_ID;
    aspep_packet.tx_data[ind++] = b16.res[1];
  }
  aspep_packet.tx_data_length = ind;
  aspep_packet.tx_data_type = DATA_PACKET;
  packet = (DATA_PACKET | (((uint32_t)aspep_packet.tx_data_length) << 4U));
  packet = compute_header_crc(packet);
  b32.source = packet;
  memcpy(aspep_packet.tx_header, b32.res, sizeof(b32.res));
}

uint8_t send_mcp_packet(void) {
  uint8_t sent = 0;
  if (aspep_packet.tx_data_length == 0) {
    return sent;
  }
  char hexstring[255] = "";
  if (DATA_PACKET == aspep_packet.tx_data_type) {
    for (int i = 0; i < sizeof(aspep_packet.tx_header); i++) {
      sprintf(&hexstring[i * 2], "%02x", aspep_packet.tx_header[i]);
    }
    ESP_LOGD(LOG_TAG, "TX_HEADER %s", hexstring);
  }
  for (int i = 0; i < (aspep_packet.tx_data_length); i++) {
    sprintf(&hexstring[i * 2], "%02x", aspep_packet.tx_data[i]);
  }
  hexstring[aspep_packet.tx_data_length * 2] = 0;
  ESP_LOGD(LOG_TAG, "TX_PACKET %s", hexstring);
  if (DATA_PACKET == aspep_packet.tx_data_type) {
    uart_write_bytes(UART_NUM, aspep_packet.tx_header,
                     sizeof(aspep_packet.tx_header));
    vTaskDelay(1);
  }
  sent = uart_write_bytes(UART_NUM, aspep_packet.tx_data,
                          aspep_packet.tx_data_length);
  aspep_packet.tx_data_length = 0;
  // vTaskDelay(1);
  return sent;
}

uint8_t decode_reg_values(void) {
  char str[50];
  uint8_t el = 0;
  uint8_t ind = 4;
  uint8_t len_str;
  for (int i = 0; i < aspep_packet.regs_nums; i++) {
    if ((aspep_packet.regs[i].id & TYPE_POS_MASK) == TYPE_DATA_8BIT) { //.type
      aspep_packet.regs[i].value = aspep_packet.rx_data[ind++];
      ESP_LOGD(LOG_TAG, "REGID %d 8BIT %02X %d",
               (int)aspep_packet.regs[i].id | MOTOR_ID,
               (unsigned int)aspep_packet.regs[i].value,
               (int)aspep_packet.regs[i].value);
    } else if ((aspep_packet.regs[i].id & TYPE_POS_MASK) == TYPE_DATA_16BIT) {
      aspep_packet.regs[i].value =
          aspep_packet.rx_data[ind] | (aspep_packet.rx_data[ind + 1] << 8U);
      ind = ind + 2;
      ESP_LOGD(LOG_TAG, "REGID %d 16BIT %04X %d",
               (int)aspep_packet.regs[i].id | MOTOR_ID,
               (unsigned int)aspep_packet.regs[i].value,
               (int)aspep_packet.regs[i].value);
    } else if ((aspep_packet.regs[i].id & TYPE_POS_MASK) == TYPE_DATA_32BIT) {
      aspep_packet.regs[i].value = aspep_packet.rx_data[ind] |
                                   (aspep_packet.rx_data[ind + 1] << 8U) |
                                   (aspep_packet.rx_data[ind + 2] << 16U) |
                                   (aspep_packet.rx_data[ind + 3] << 24U);
      ind = ind + 4;
      ESP_LOGD(LOG_TAG, "REGID %d 32BIT %08X %d",
               (int)aspep_packet.regs[i].id | MOTOR_ID,
               (unsigned int)aspep_packet.regs[i].value,
               (int)aspep_packet.regs[i].value);
    } else if ((aspep_packet.regs[i].id & TYPE_POS_MASK) == TYPE_DATA_STRING) {
      aspep_packet.regs[i].str[0] = '0';
      el = aspep_packet.rx_data[ind++];
      while (el != 0x00) {
        ESP_LOGD(LOG_TAG, "EL %c", (char)el);
        len_str = sizeof(aspep_packet.regs[i].str);
        aspep_packet.regs[i].str[len_str] = (char)el;
        aspep_packet.regs[i].str[len_str + 1] = '0';

        ESP_LOGD(LOG_TAG, "ELS %s", aspep_packet.regs[i].str);
        el = aspep_packet.rx_data[ind++];
        // sprintf(aspep_packet.regs[i].str, "%s%c", aspep_packet.regs[i].str,
        // (char)el);

        // sprintf(ch, "%c", (char)el);
        // aspep_packet.regs[i].str += ch;

        // aspep_packet.regs[i].str.concat(ch);
        // sprintf(aspep_packet.regs[i].str, "%s%c", aspep_packet.regs[i].str,
        // ch); aspep_packet.regs[i].string_length++;
      }
      ESP_LOGD(LOG_TAG, "REGID %d STRING %s",
               aspep_packet.regs[i].id | MOTOR_ID, aspep_packet.regs[i].str);
    } else {
      ESP_LOGD(LOG_TAG, "REGID %d ERROR TYPE %d",
               aspep_packet.regs[i].id, // here receive
               (aspep_packet.regs[i].id & TYPE_POS_MASK));
      return 0;
    }
  }
  //ToDataProc
  float Torque;
  switch (Requested.type) { // Received packet parsing 
  case COMMAND:
    // nothing
    break;
  case REGISTERS:
    //  sensors[SENSOR_TEMP].value = aspep_packet.regs[0].value;
    Torque = (float)aspep_packet.regs[11].value / 100;
    sprintf(str, "%.2f", Torque); // LINEAR
    lv_label_set_text(ui_TorqueNmValueLbl, str);
    sprintf(str, "%d", (uint16_t)aspep_packet.regs[4].value / 8); // Speed RPM
    lv_label_set_text(ui_SpeedRPMLbl, str);
    sprintf(str, "%d", (uint16_t)aspep_packet.regs[1].value / 65); // Oil Pressure
    lv_label_set_text(ui_PressureVolLblpsi, str);
    sprintf(str, "%d", (uint16_t)aspep_packet.regs[1].value / 20); // Oil Pressure
    lv_label_set_text(ui_PressureVolLblbar, str);
    uint32_t OilTemp_temp; // Oil Temperature
    OilTemp_temp = (uint32_t)(L_LowPassFilterBW)-1U;
    OilTemp_temp *= (uint32_t)AvOilTemperature;
    OilTemp_temp += aspep_packet.regs[2].value;
    OilTemp_temp /= (uint32_t)L_LowPassFilterBW;
    AvOilTemperature = (uint16_t)OilTemp_temp/ 426 - 40;  // In Celsium 
    //sprintf(str, "%d°\r\n%d°",(int) AvOilTemperature, (int)AvOilTemperature * 5/9 + 32); // Oil Temperature
    sprintf(str, "%d°",(int) AvOilTemperature); // Oil Temperature
    lv_label_set_text(ui_LabelOilTemperature, str);
    uint32_t MotorTemp_temp; // Motor Temperature
    MotorTemp_temp = (uint32_t)(L_LowPassFilterBW)-1U;
    MotorTemp_temp *= (uint32_t)AvMotorTemperature;
    MotorTemp_temp += aspep_packet.regs[5].value;
    MotorTemp_temp /= (uint32_t)L_LowPassFilterBW;
    AvMotorTemperature = (uint16_t)MotorTemp_temp/ 387 - 151;  // In Celsium //Todo:
//    sprintf(str, "%d°\r\n%d°", (int)AvMotorTemperature, (int)AvOilTemperature * 5/9 + 32); // Oil Temperature
    sprintf(str, "%d°", (int)AvMotorTemperature); // Oil Temperature
    lv_label_set_text(ui_LabelMotorTemperature, str);
    uint32_t BoardTemp_temp; // Board Temperature
    BoardTemp_temp = (uint32_t)(L_LowPassFilterBW)-1U;
    BoardTemp_temp *= (uint32_t)AvBoardTemperature;
    BoardTemp_temp += aspep_packet.regs[12].value;
    BoardTemp_temp /= (uint32_t)L_LowPassFilterBW;
    AvBoardTemperature = (uint16_t)BoardTemp_temp;  // In Celsium 
    sprintf(str, "%d°C\r\n%d°F", (int)AvBoardTemperature, (int)AvOilTemperature * 5/9 + 32); // Oil Temperature
    lv_label_set_text(ui_LabelBoardTemperature, str);
    
    
    uint32_t L_temp; // Linear
    L_temp = (uint32_t)(L_LowPassFilterBW)-1U;
    L_temp *= (uint32_t)AvLinear;
    L_temp += aspep_packet.regs[0].value;
    L_temp /= (uint32_t)L_LowPassFilterBW;
    AvLinear = (uint16_t)L_temp;
    int32_t Linear = ZeroL - AvLinear;
    if (Linear < 0)
      Linear = 0;
    if (Linear > 65535)
      Linear = 65535;
    float LinearInches, LinearSantims;    //  291,2711111   7398,286219
    LinearInches = Linear * 8.86 / ZeroL; // / 7398.286219F;
    LinearSantims = Linear * 22.5 /
                    ZeroL; // / 2912.711111F; // 0 - ZeroL eq 0 - 22.5 cm | cm =
    lv_obj_set_x(ui_Piston, (-185 + (365 * LinearSantims / 22.5)));
    lv_slider_set_value(ui_SliderLinear, (int32_t)LinearSantims, LV_ANIM_OFF);
    sprintf(str, "%.1f", LinearSantims); // LINEAR
    lv_label_set_text(ui_ElongCmValueLbl, str);
    sprintf(str, "%.1f", LinearInches); // LINEAR
    lv_label_set_text(ui_ElongInchValueLbl, str);
    uint16_t FlowPulses = aspep_packet.regs[6].value;
    float ElongInches, ElongSantims;
    ElongInches = FlowPulses * 0.03107F;
    ElongSantims = FlowPulses * 0.07892F;
    sprintf(str, "%.1f", ElongSantims); // FLOW cm
    lv_label_set_text(ui_FlowCmLbl, str);
    sprintf(str, "%.1f", ElongInches); // FLOW inch
    lv_label_set_text(ui_FlowInchLbl, str);
    uint16_t CrossState = aspep_packet.regs[7].value;
    sprintf(str, "%04X", CrossState); // Cross state
    lv_label_set_text(ui_Data, str);
    int32_t tF = CtoF(&aspep_packet.regs[12].value);
    lv_slider_set_value(ui_SliderBoardTemperature,
                        (int32_t)aspep_packet.regs[12].value, LV_ANIM_OFF);
    sprintf(str, "%d°C\n%d°F", (int)aspep_packet.regs[12].value,
            (int)tF); // Board temperature
    lv_label_set_text(ui_LabelBoardTemperature, str);

    /*
      sensors[SENSOR_VBUS_MAX].value = aspep_packet.regs[1].value;
      sensors[SENSOR_VBUS_MIN].value = aspep_packet.regs[2].value;
      sensors[SENSOR_FWD_ENERGY].value = (aspep_packet.regs[3].value);
      sensors[SENSOR_BCK_ENERGY].value = (aspep_packet.regs[4].value);
      sensors[SENSOR_FWD_TIME].value = (aspep_packet.regs[5].value) / 10;
      sensors[SENSOR_BCK_TIME].value = (aspep_packet.regs[6].value) / 10;
    */

    break;
  case FW_NAME:
  case NONE:
  default:
    break;
  }
  return 1;
}
/*
SENSOR_SENSOR() {
    int sensor_type = 0;
    uint8_t packet_last_state;
}

void SENSOR_init(void) {
  aspep_packet.state = ASPEP_IDLE;

  sensors[SENSOR_FWD_ENERGY].value = 0;
  sensors[SENSOR_FWD_ENERGY].limit.error = ENERGY_FWD_LIMIT_ERROR;
  sensors[SENSOR_FWD_ENERGY].limit.warning = ENERGY_FWD_LIMIT_WARNING;

  sensors[SENSOR_BCK_ENERGY].value = 0;
  sensors[SENSOR_BCK_ENERGY].limit.error = ENERGY_BCK_LIMIT_ERROR;
  sensors[SENSOR_BCK_ENERGY].limit.warning = ENERGY_BCK_LIMIT_WARNING;

  sensors[SENSOR_FWD_TIME].value = 0;
  sensors[SENSOR_FWD_TIME].limit.error = TIME_LIMIT_ERROR;
  sensors[SENSOR_FWD_TIME].limit.warning = TIME_LIMIT_WARNING;

  sensors[SENSOR_TEMP].value = 0;
  sensors[SENSOR_TEMP].limit.error = TEMP_C_LIMIT_ERROR;
  sensors[SENSOR_TEMP].limit.warning = TEMP_C_LIMIT_WARNING;

  sensors[SENSOR_CYCLE].value = 0;
  sensors[SENSOR_CYCLE].limit.error = CYCLE_LIMIT_ERROR;
  sensors[SENSOR_CYCLE].limit.warning = CYCLE_LIMIT_WARNING;

  sensors[SENSOR_VBUS_MIN].value = 0;
  sensors[SENSOR_VBUS_MIN].limit.error = BATTERY_LOAD_LIMIT_ERROR;
  sensors[SENSOR_VBUS_MIN].limit.warning = BATTERY_LOAD_LIMIT_WARNING;

  sensors[SENSOR_VBUS_MAX].value = 0;
  sensors[SENSOR_VBUS_MAX].limit.error = BATTERY_LOAD_LIMIT_ERROR;
  sensors[SENSOR_VBUS_MAX].limit.warning = BATTERY_LOAD_LIMIT_WARNING;
}

uint8_t SENSOR_stm_uart_rx_callback() {
    aspep_packet.rx_data_length = uart_available();
    uart_readBytes(aspep_packet.rx_data, aspep_packet.rx_data_length);
    aspep_packet.rx_data_type = ((uint32_t)(aspep_packet.rx_data[0] & 0x0f));
    return 1;
}
*/
/*
void uart_write(const char *data) {
        uart_write_bytes(UART_NUM, data, strlen(data));
}
*/
void mcp_read_task(void *arg) {

  // esp_log_level_set(LOG_TAG, ESP_LOG_DEBUG);
  while (1) {
    mcp_stm_loop(); // Подготовка соединения, отправка пакета

    aspep_packet.rx_data_length =
        uart_read_bytes(UART_NUM, aspep_packet.rx_data, RX_BUF_SIZE - 1,
                        300 / portTICK_PERIOD_MS); // portTICK_RATE_MS
    aspep_packet.rx_data_type = ((uint32_t)(aspep_packet.rx_data[0] & 0x0f));
    for (int i = 0; i < aspep_packet.rx_data_length; i++) {
      // ESP_LOGI(LOG_TAG, "%02X", aspep_packet.rx_data[i]);
    }
    ESP_LOGD(LOG_TAG, "Recieved %d", aspep_packet.rx_data_length);
    /*if (aspep_packet.rx_data_length > 0) {
      aspep_packet.rx_data[aspep_packet.rx_data_length] =
          '0'; // Null-terminate the string
    }*/
    ESP_LOGI(LOG_TAG, "Recieved %d", aspep_packet.rx_data_length);

    vTaskDelay(3);
  }
  // free(data);
  vTaskDelete(NULL);
}
/*
void aspep_task(void *arg) {
  while (1) {
    mcp_stm_loop();
    // vTaskDelay(50);
  }
  vTaskDelete(NULL);
}*/
uint8_t mcp_stm_loop(void) {
  char hexstring[255] = "";
  //    uint8_t nn = 0;
  uint8_t cc = 0;
  aspep_packet.tx_data_length = 0;
  for (int i = 0; i < aspep_packet.rx_data_length; i++) {
    // sprintf(hexstring, "%s %02X", hexstring, aspep_packet.rx_data[i]);
    // sprintf(hexstring, "%02X", aspep_packet.rx_data[i]);
    sprintf(&hexstring[i * 2], "%02x", aspep_packet.rx_data[i]);
  }
  hexstring[aspep_packet.rx_data_length * 2] = 0;
  // ESP_LOGI(LOG_TAG, "before switch state - %d", aspep_packet.state);
  switch (aspep_packet.state) {
  case ASPEP_IDLE: {
    if (BEACON == aspep_packet.rx_data_type) {
      ESP_LOGI(LOG_TAG, "beacon created and check RX");
      if ((aspep_packet.rx_data[0] == 0x05) &&
          (aspep_packet.rx_data[1] == 0xC3) &&
          (aspep_packet.rx_data[2] == 0x00) &&
          (aspep_packet.rx_data[3] == 0x60)) {
        aspep_packet.state = ASPEP_CONFIGURED;
        ESP_LOGD(LOG_TAG, "CONFIGURED %s", hexstring);
        create_ping();
      } else {
        create_beacon();
      }
    } else if (PING == aspep_packet.rx_data_type) {
      cc = (aspep_packet.rx_data[0] >> 4) & 0x03;
      //              nn = aspep_packet.rx_data[0] >> 6;
      if (cc == 0x03) {
        aspep_packet.state = ASPEP_CONNECTED;
        ESP_LOGD(LOG_TAG, "CONNECTED %s", hexstring);
      }
    } else {
      create_beacon();
    }
    break;
  }
  case ASPEP_CONFIGURED: {
    if (PING == aspep_packet.rx_data_type) {
      cc = (aspep_packet.rx_data[0] >> 4) & 0x03;
      //                nn = aspep_packet.rx_data[0] >> 6;
      if (cc == 0x03) {
        aspep_packet.state = ASPEP_CONNECTED;
        ESP_LOGD(LOG_TAG, "CONNECTED %s", hexstring);
      }
    } else {
      create_ping();
      ESP_LOGD(LOG_TAG, "after create_ping()");
    }
    break;
  }
  case ASPEP_CONNECTED: {
    if (PING == aspep_packet.rx_data_type) {
      cc = (aspep_packet.rx_data[0] >> 4) & 0x03;
      //               nn = aspep_packet.rx_data[0] >> 6;
      if (cc == 0x03) {
        aspep_packet.state = ASPEP_CONNECTED;
        ESP_LOGD(LOG_TAG, "CONNECTED %s", hexstring);
      }
    } else if (NACK == aspep_packet.rx_data_type) {
      ESP_LOGD(LOG_TAG, "NACK %s", hexstring);
      switch (aspep_packet.rx_data[1]) {
      case 1:
        ESP_LOGE(LOG_TAG,
                 "Bad Packet Type: the type of the packet sent by the "
                 "Controller is either unknown or not allowed. %s",
                 hexstring);
        break;
      case 2:
        ESP_LOGE(LOG_TAG,
                 "Bad Packet Size: The payload of the last REQUEST packet sent "
                 "by the Controller is too large: the value of its Payload "
                 "Length field is greater than the RXS Max parameter "
                 "negotiated on the connection. %s",
                 hexstring);
        break;
      case 4:
        ESP_LOGE(
            LOG_TAG,
            "Bad Header: Verification of the CRCH field of the last " // here
                                                                      // receive
            "packet received from the Controller failed. %s",
            hexstring);
        break;
      case 5:
        ESP_LOGE(LOG_TAG,
                 "Bad Payload CRC: Verification of the CRC field of the last "
                 "packet received from the Controller failed. %s",
                 hexstring);
        break;
      default:
        ESP_LOGE(LOG_TAG, "Unknown error %s", hexstring);
        break;
      }
    } else if (ACK == aspep_packet.rx_data_type) {
      ESP_LOGD(LOG_TAG, "ACK %s %d %d", hexstring, Requested.type, Requested.status);
      decode_reg_values();
      check_command();
    } else {
      ESP_LOGD(LOG_TAG, "UNKNOWN TYPE %d  %s", (int)aspep_packet.rx_data_type,
               hexstring);
    }
    create_data(); // Новый запрос на создание пакета
                   // ------------------------------------------------------------------------
    break;
  }
  default:
    ESP_LOGD(LOG_TAG, "UNKNOWN STATE %d  %s", aspep_packet.state, hexstring);
    break;
  }
  ESP_LOGD(LOG_TAG, "State - %d, TXLEN - %d %d %d", aspep_packet.state,
           aspep_packet.tx_data_length, Requested.type, Requested.status);

  uint8_t s = send_mcp_packet(); //
  ESP_LOGD(LOG_TAG, "Tx sent %d", s);
  // vTaskDelay(20);
  return 1;
}

int32_t CtoF(uint32_t *C) { // celsius to fahrenheit

  return (C[0] * 9 / 5) + 32;
}
/*
uint32_t SENSOR_get_value(uint8_t sensor_type) {
  if (sensors[sensor_type].value > sensors[sensor_type].limit.error)
    sensors[sensor_type].state = STATE_ERROR;
  else if (sensors[sensor_type].value >= sensors[sensor_type].limit.warning &&
           sensors[sensor_type].value < sensors[sensor_type].limit.error)
    sensors[sensor_type].state = STATE_WARNING;
  else
    sensors[sensor_type].state = STATE_OK;
  //   sensors[sensor_type].value = (uint8_t)rand()/10; // SYNTETIC mode only
  return sensors[sensor_type].value;
}

uint8_t SENSOR_get_state(uint8_t sensor_type) {
  return sensors[sensor_type].state;
}

uint32_t SENSOR_get_limit_error(uint8_t sensor_type) {
  return sensors[sensor_type].limit.error;
}

uint32_t SENSOR_get_limit_warning(uint8_t sensor_type) {
  return sensors[sensor_type].limit.warning;
}

void SENSOR_set_limit_error(uint8_t sensor_type, uint32_t value) {
  sensors[sensor_type].limit.error = value;
}

void SENSOR_set_limit_warning(uint8_t sensor_type, uint32_t value) {
  sensors[sensor_type].limit.warning = value;
}

// // FW_NAME 0x20
// void SENSOR_stm_get_reg_32() {
//     // stm_get_reg(0x20, 0x00, 25);
// }

// //STATUS 0x49
// void SENSOR_stm_get_reg_73() {
//     // stm_get_reg(0x49, 0x00, 6);
// }

// // MOTORNAME 0xe1
// void SENSOR_stm_get_reg_225() {
// //    stm_get_reg(0xe1, 0x00, 6);
// }

// // BUS_VOLTAGE 0x05 0x91
// void SENSOR_stm_get_reg_1425() {
//     // stm_get_reg(0x91, 0x05, 8);
// }

// // HEATS_TEMP 0x05 0xd1
// void SENSOR_stm_get_reg_1489() {
//     // 0100 1001 0000 0000 0000 0000 0111 0000 0001 0001 0000 0000
//     uint8_t msg[] = {0x49, 0x00, 0x00, 0x70, 0x11, 0x00};
//     uint8_t msg_reg[] = {0xd1, 0x05};
//     ESP_LOGE(LOG_TAG, "Send get 1489");
//     get_last_state = STATE_WAITING;
//     uart_write(msg, sizeof(msg));
//     delay(1);
//     uart_write(msg_reg, sizeof(msg_reg));
//     delay(100);
// }

// void SENSOR_stm_get_reg() {
//     // 1001 0100 0001 0000 0000 1000 0000 00000
//     // 0010 1001 0000 1000 0001 0000 0000 00000
//     // 2    9    0    8    1    0    0    0

//     uint8_t msg[] = {0x49, 0x00, 0x00, 0x70, 0x11, 0x00};
//     uint8_t msg_reg[] = {0x20, 0x00, 0x49, 0x00, 0xe1, 0x00, 0x91, 0x05,
//     0xd1, 0x05, 0x11, 0x0f, 0x59, 0x1b}; ESP_LOGE(LOG_TAG, "Send get reg");
//     get_last_state = STATE_WAITING;
//     uart_write(msg, sizeof(msg));
//     delay(1);
//     uart_write(msg_reg, sizeof(msg_reg));
//     delay(100);
// }

// // HALL_SPEED 0x0f 0x11
// void SENSOR_stm_get_reg_3857() {
//     // stm_get_reg(0x11, 0x0f, 4);
// }

// // MOTOR_POWER 0x1b 0x59
// void SENSOR_stm_get_reg_7001() {
//     // stm_get_reg(0x59, 0x1b, 9);
// }

// void SENSOR_stm_ping() {
//     create_ping();
//     delay(100);
// }

// 1001 1001 0000 0000 0000 0000 0000 0000  1000 1000 0000 0000 1010 0100 0000
// 0000  0010 1001 0000 0000 0111  0001 0000 0000 1000 1001 1010  0000  0001
// 1011 1010  0000 0001 0001 1111  0000  1001  1010 1101 1000  7001 1001 1001
*/