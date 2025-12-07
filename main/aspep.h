#pragma once

#include <stdint.h>
#include <stdio.h>

// #include <string>
// #include <cstring>
#ifdef __cplusplus
extern "C" {
#endif


#define L_LowPassFilterBW 4


#define MAX_REG 20                   // Максимальное число регистров при обьединении в пакет 

#define MOTOR_ID 1
//KJ
#define ENERGY_FWD_LIMIT_ERROR 6000
#define ENERGY_FWD_LIMIT_WARNING 4000

//KJ
#define ENERGY_BCK_LIMIT_ERROR 1000
#define ENERGY_BCK_LIMIT_WARNING 600

//ms
#define TIME_LIMIT_ERROR 10000
#define TIME_LIMIT_WARNING 5000

// F/C
#define TEMP_C_LIMIT_ERROR 60
#define TEMP_C_LIMIT_WARNING 40

//CYCLE
#define CYCLE_LIMIT_ERROR 100
#define CYCLE_LIMIT_WARNING 50

//V NOM
#define BATTERY_NOM_LIMIT_ERROR 32
#define BATTERY_NOM_LIMIT_WARNING 34

//V LOAD
#define BATTERY_LOAD_LIMIT_ERROR 32
#define BATTERY_LOAD_LIMIT_WARNING 34

#define HEADER_SIZE 100

#define DATA_PACKET ((uint32_t)0x09)
#define PING        ((uint32_t)0x06)
#define BEACON      ((uint32_t)0x05)
#define NACK        ((uint32_t)0x0f)
#define ACK         ((uint32_t)0xA)

#define TYPE_POS 3U
#define ELT_IDENTIFIER_POS 6U
#define TYPE_POS_MASK 0x38

#define TYPE_DATA_SEG_END (0U << TYPE_POS)
#define TYPE_DATA_8BIT    (1U << TYPE_POS)
#define TYPE_DATA_16BIT   (2U << TYPE_POS)
#define TYPE_DATA_32BIT   (3U << TYPE_POS)
#define TYPE_DATA_STRING  (4U << TYPE_POS)
#define TYPE_DATA_RAW     (5U << TYPE_POS)
#define TYPE_DATA_FLAG    (6U << TYPE_POS)
#define TYPE_DATA_SEG_BEG (7U << TYPE_POS)

// TYPE_DATA_8BIT registers definition
// The list of available command from mcp.c
#define GET_MCP_VERSION  0x0
#define SET_DATA_ELEMENT 0x8
#define GET_DATA_ELEMENT 0x10
#define START_MOTOR      0x18
#define STOP_MOTOR       0x20
#define STOP_RAMP        0x28
#define START_STOP       0x30
#define FAULT_ACK        0x38
#define IQDREF_CLEAR     0x48
#define PFC_ENABLE       0x50
#define PFC_DISABLE      0x58
#define PFC_FAULT_ACK    0x60
#define SW_RESET         0x78
#define MCP_USER_CMD     0x100

// look in file register_interface.c in src directory for description of what registers from the list below could be written
#define MC_REG_STATUS                   ((1U << ELT_IDENTIFIER_POS) | TYPE_DATA_8BIT )
#define MC_REG_CONTROL_MODE             ((2U << ELT_IDENTIFIER_POS) | TYPE_DATA_8BIT )
#define MC_REG_RUC_STAGE_NBR            ((3U << ELT_IDENTIFIER_POS) | TYPE_DATA_8BIT )
#define MC_REG_PFC_STATUS               ((13U << ELT_IDENTIFIER_POS) | TYPE_DATA_8BIT )
#define MC_REG_PFC_ENABLED              ((14U << ELT_IDENTIFIER_POS) | TYPE_DATA_8BIT )
#define MC_REG_SC_CHECK                 ((15U << ELT_IDENTIFIER_POS) | TYPE_DATA_8BIT )
#define MC_REG_SC_STATE                 ((16U << ELT_IDENTIFIER_POS) | TYPE_DATA_8BIT )
#define MC_REG_SC_STEPS                 ((17U << ELT_IDENTIFIER_POS) | TYPE_DATA_8BIT )
#define MC_REG_SC_PP                    ((18U << ELT_IDENTIFIER_POS) | TYPE_DATA_8BIT )
#define MC_REG_SC_FOC_REP_RATE          ((19U << ELT_IDENTIFIER_POS) | TYPE_DATA_8BIT )
#define MC_REG_SC_COMPLETED             ((20U << ELT_IDENTIFIER_POS) | TYPE_DATA_8BIT )
#define MC_REG_POSITION_CTRL_STATE      ((21U << ELT_IDENTIFIER_POS) | TYPE_DATA_8BIT )
#define MC_REG_POSITION_ALIGN_STATE     ((22U << ELT_IDENTIFIER_POS) | TYPE_DATA_8BIT )
#define MC_REG_HT_STATE                 ((23U << ELT_IDENTIFIER_POS) | TYPE_DATA_8BIT }
#define MC_REG_HT_PROGRESS              ((24U << ELT_IDENTIFIER_POS) | TYPE_DATA_8BIT )
#define MC_REG_HT_PLACEMENT             ((25U << ELT_IDENTIFIER_POS) | TYPE_DATA_8BIT )
#define MC_REG_HT_MECH_WANTED_DIRECTION ((26U << ELT_IDENTIFIER_POS) | TYPE_DATA_8BIT )
#define MC_REG_FAST_DEMAG               ((27U << ELT_IDENTIFIER_POS) | TYPE_DATA_8BIT )
#define MC_REG_QUASI_SYNCH              ((28U << ELT_IDENTIFIER_POS) | TYPE_DATA_8BIT )


// TYPE_DATA_16BIT registers definition
#define MC_REG_SPEED_KP               ((2U   << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_SPEED_KI               ((3U   << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT)
#define MC_REG_SPEED_KD               ((4U   << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_I_Q_KP                 ((6U   << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_I_Q_KI                 ((7U   << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_I_Q_KD                 ((8U   << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_I_D_KP                 ((10U  << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_I_D_KI                 ((11U  << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_I_D_KD                 ((12U  << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_STOPLL_C1              ((13U  << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_STOPLL_C2              ((14U  << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_STOCORDIC_C1           (15U  << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_STOCORDIC_C2           ((16U  << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_STOPLL_KI              ((17U  << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_STOPLL_KP              ((18U  << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_FLUXWK_KP              ((19U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_FLUXWK_KI              ((20U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_FLUXWK_BUS             ((21U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_BUS_VOLTAGE            ((22U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_HEATS_TEMP             ((23U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
// #define MC_REG_MOTOR_POWER           ((24U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_SHAFT_POS              ((24U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )                    // Custom point - 24 was empty
#define MC_REG_DAC_OUT1               ((25U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_DAC_OUT2               ((26U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_DAC_OUT3               ((27U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_FLUXWK_BUS_MEAS        ((30U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_I_A                    ((31U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_I_B                    ((32U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_I_ALPHA_MEAS           ((33U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_I_BETA_MEAS            ((34U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_I_Q_MEAS               ((35U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_I_D_MEAS               ((36U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_I_Q_REF                ((37U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_I_D_REF                ((38U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_V_Q                    ((39U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_V_D                    ((40U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_V_ALPHA                ((41U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_V_BETA                 ((42U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_ENCODER_EL_ANGLE       ((43U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_ENCODER_SPEED          ((44U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_STOPLL_EL_ANGLE        ((45U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_STOPLL_ROT_SPEED       ((46U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_STOPLL_I_ALPHA         ((47U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_STOPLL_I_BETA          ((48U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_STOPLL_BEMF_ALPHA      ((49U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_STOPLL_BEMF_BETA       ((50U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_STOCORDIC_EL_ANGLE     ((51U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_STOCORDIC_ROT_SPEED    ((52U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_STOCORDIC_I_ALPHA      ((53U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_STOCORDIC_I_BETA       ((54U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_STOCORDIC_BEMF_ALPHA   ((55U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_STOCORDIC_BEMF_BETA    ((56U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_DAC_USER1              ((57U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_DAC_USER2              ((58U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_HALL_EL_ANGLE          ((59U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_HALL_SPEED             ((60U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_FF_VQ                  ((62U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_FF_VD                  ((63U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_FF_VQ_PIOUT            ((64U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_FF_VD_PIOUT            ((65U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_PFC_DCBUS_REF          ((66U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_PFC_DCBUS_MEAS         ((67U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_PFC_ACBUS_FREQ         ((68U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_PFC_ACBUS_RMS          ((69U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_PFC_I_KP               ((70U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_PFC_I_KI               ((71U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_PFC_I_KD               ((72U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_PFC_V_KP               ((73U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_PFC_V_KI               ((74U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_PFC_V_KD               ((75U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_PFC_STARTUP_DURATION   ((76U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_SC_PWM_FREQUENCY       ((77U  << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_POSITION_KP            ((78U  << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_POSITION_KI            ((79U  << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_POSITION_KD            ((80U  << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_SPEED_KP_DIV           ((81U  << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_SPEED_KI_DIV           ((82U  << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_SPEED_KD_DIV           ((83U  << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_I_D_KP_DIV             ((84U  << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_I_D_KI_DIV             ((85U  << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_I_D_KD_DIV             ((86U  << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_I_Q_KP_DIV             ((87U  << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_I_Q_KI_DIV             ((88U  << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_I_Q_KD_DIV             ((89U  << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_POSITION_KP_DIV        ((90U  << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_POSITION_KI_DIV        ((91U  << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_POSITION_KD_DIV        ((92U  << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_PFC_I_KP_DIV           ((93U  << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_PFC_I_KI_DIV           ((94U  << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_PFC_I_KD_DIV           ((95U  << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_PFC_V_KP_DIV           ((96U  << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_PFC_V_KI_DIV           ((97U  << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_PFC_V_KD_DIV           ((98U  << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_STOPLL_KI_DIV          ((99U  << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_STOPLL_KP_DIV          ((100U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_FLUXWK_KP_DIV          ((101U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_FLUXWK_KI_DIV          ((102U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_STARTUP_CURRENT_REF    ((105U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_PULSE_VALUE            ((106U << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_FOC_VDREF              ((107 << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_BEMF_ZCR               ((108 << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_BEMF_U                 ((109 << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_BEMF_V                 ((110 << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_BEMF_W                 ((111 << ELT_IDENTIFIER_POS) | TYPE_DATA_16BIT )
#define MC_REG_OVERVOLTAGETHRESHOLD   ((112U << ELT_IDENTIFIER_POS)| TYPE_DATA_16BIT )
#define MC_REG_UNDERVOLTAGETHRESHOLD  ((113U << ELT_IDENTIFIER_POS)| TYPE_DATA_16BIT )

#define MC_REG_CUTTING_TIME           ((114U << ELT_IDENTIFIER_POS)| TYPE_DATA_16BIT )  // Custom 114 was empty
#define MC_REG_REVERSE_TIME           ((115U << ELT_IDENTIFIER_POS)| TYPE_DATA_16BIT )  // Custom 115 was empty
#define MC_REG_CUTTING_STATUS         ((116U << ELT_IDENTIFIER_POS)| TYPE_DATA_16BIT )  // Custom point - 116 was empty
#define MC_REG_NRGFRWD                ((117U << ELT_IDENTIFIER_POS)| TYPE_DATA_16BIT )  // Custom point - 117 was empty
#define MC_REG_NRGBACK                ((118U << ELT_IDENTIFIER_POS)| TYPE_DATA_16BIT )  // Custom point - 118 was empty
#define MC_REG_VBUS_MAX               ((119U << ELT_IDENTIFIER_POS)| TYPE_DATA_16BIT )  // Custom point - 119 was empty
#define MC_REG_VBUS_MIN               ((120U << ELT_IDENTIFIER_POS)| TYPE_DATA_16BIT )  // Custom point - 120 was empty

#define MC_REG_OIL_PRESSURE           ((121U << ELT_IDENTIFIER_POS)| TYPE_DATA_16BIT )  // Custom point - 121 was empty
#define MC_REG_OIL_TEMPERATURE        ((122U << ELT_IDENTIFIER_POS)| TYPE_DATA_16BIT )  // Custom point - 122 was empty
#define MC_REG_LINEAR_VAL             ((123U << ELT_IDENTIFIER_POS)| TYPE_DATA_16BIT )  // Custom point - 123 was empty
#define MC_REG_FLOWMETER              ((124U << ELT_IDENTIFIER_POS)| TYPE_DATA_16BIT )  // Custom point - 124 was empty
#define MC_REG_CROSS_STATE            ((125U << ELT_IDENTIFIER_POS)| TYPE_DATA_16BIT )  // Custom point - 124 was empty
#define MC_REG_PUMP_PARAM1            ((126U << ELT_IDENTIFIER_POS)| TYPE_DATA_16BIT )  // Custom point - 124 was empty
#define MC_REG_PUMP_PARAM2            ((127U << ELT_IDENTIFIER_POS)| TYPE_DATA_16BIT )  // Custom point - 124 was empty
#define MC_REG_PUMP_PARAM3            ((128U << ELT_IDENTIFIER_POS)| TYPE_DATA_16BIT )  // Custom point - 124 was empty
#define MC_REG_PUMP_PARAM4            ((129U << ELT_IDENTIFIER_POS)| TYPE_DATA_16BIT )  // Custom point - 124 was empty

#define MC_REG_MOTOR_TEMPERATURE      ((130U << ELT_IDENTIFIER_POS)| TYPE_DATA_16BIT )  // Custom point - 120 was in Pocket share
#define MC_REG_PUMP_DATA_CRC          ((131U << ELT_IDENTIFIER_POS)| TYPE_DATA_16BIT)   //Must be last in the list


// TYPE_DATA_32BIT registers definition
#define MC_REG_FAULTS_FLAGS           ((0U << ELT_IDENTIFIER_POS) | TYPE_DATA_32BIT )
#define MC_REG_SPEED_MEAS             ((1U << ELT_IDENTIFIER_POS) | TYPE_DATA_32BIT )
#define MC_REG_SPEED_REF              ((2U << ELT_IDENTIFIER_POS) | TYPE_DATA_32BIT )
#define MC_REG_STOPLL_EST_BEMF        ((3U << ELT_IDENTIFIER_POS) | TYPE_DATA_32BIT ) /* To be checked shifted by >> 16*/
#define MC_REG_STOPLL_OBS_BEMF        ((4U << ELT_IDENTIFIER_POS) | TYPE_DATA_32BIT ) /* To be checked shifted by >> 16*/
#define MC_REG_STOCORDIC_EST_BEMF     ((5U << ELT_IDENTIFIER_POS) | TYPE_DATA_32BIT ) /* To be checked shifted by >> 16*/
#define MC_REG_STOCORDIC_OBS_BEMF     ((6U << ELT_IDENTIFIER_POS) | TYPE_DATA_32BIT ) /* To be checked shifted by >> 16*/
#define MC_REG_FF_1Q                  ((7U << ELT_IDENTIFIER_POS) | TYPE_DATA_32BIT ) /* To be checked shifted by >> 16*/
#define MC_REG_FF_1D                  ((8U << ELT_IDENTIFIER_POS) | TYPE_DATA_32BIT ) /* To be checked shifted by >> 16*/
#define MC_REG_FF_2                   ((9U << ELT_IDENTIFIER_POS) | TYPE_DATA_32BIT ) /* To be checked shifted by >> 16*/
#define MC_REG_PFC_FAULTS             ((40U << ELT_IDENTIFIER_POS) | TYPE_DATA_32BIT )
#define MC_REG_CURRENT_POSITION       ((41U << ELT_IDENTIFIER_POS) | TYPE_DATA_32BIT )
#define MC_REG_SC_RS                  ((91U << ELT_IDENTIFIER_POS) | TYPE_DATA_32BIT )
#define MC_REG_SC_LS                  ((92U << ELT_IDENTIFIER_POS) | TYPE_DATA_32BIT )
#define MC_REG_SC_KE                  ((93U << ELT_IDENTIFIER_POS) | TYPE_DATA_32BIT )
#define MC_REG_SC_VBUS                ((94U << ELT_IDENTIFIER_POS) | TYPE_DATA_32BIT )
#define MC_REG_SC_MEAS_NOMINALSPEED   ((95U << ELT_IDENTIFIER_POS) | TYPE_DATA_32BIT )
#define MC_REG_SC_CURRENT             ((96U << ELT_IDENTIFIER_POS) | TYPE_DATA_32BIT )
#define MC_REG_SC_SPDBANDWIDTH        ((97U << ELT_IDENTIFIER_POS) | TYPE_DATA_32BIT )
#define MC_REG_SC_LDLQRATIO           ((98U << ELT_IDENTIFIER_POS) | TYPE_DATA_32BIT )
#define MC_REG_SC_NOMINAL_SPEED       ((99U << ELT_IDENTIFIER_POS) | TYPE_DATA_32BIT )
#define MC_REG_SC_CURRBANDWIDTH       ((100U << ELT_IDENTIFIER_POS) | TYPE_DATA_32BIT )
#define MC_REG_SC_J                   ((101U << ELT_IDENTIFIER_POS) | TYPE_DATA_32BIT )
#define MC_REG_SC_F                   ((102U << ELT_IDENTIFIER_POS) | TYPE_DATA_32BIT )
#define MC_REG_SC_MAX_CURRENT         ((103U << ELT_IDENTIFIER_POS) | TYPE_DATA_32BIT )
#define MC_REG_SC_STARTUP_SPEED       ((104U << ELT_IDENTIFIER_POS) | TYPE_DATA_32BIT )
#define MC_REG_SC_STARTUP_ACC         ((105U << ELT_IDENTIFIER_POS) | TYPE_DATA_32BIT )
#define MC_REG_MOTOR_POWER            ((109U << ELT_IDENTIFIER_POS) | TYPE_DATA_32BIT )
#define MC_REG_UNIX_TIME              ((110U << ELT_IDENTIFIER_POS) | TYPE_DATA_32BIT )
#define MC_REG_PUMP_DALLASKEY         ((132U << ELT_IDENTIFIER_POS) | TYPE_DATA_32BIT )
#define MC_REG_FW_NAME                ((0U << ELT_IDENTIFIER_POS) | TYPE_DATA_STRING )
#define MC_REG_CTRL_STAGE_NAME        ((1U << ELT_IDENTIFIER_POS) | TYPE_DATA_STRING )
#define MC_REG_PWR_STAGE_NAME         ((2U << ELT_IDENTIFIER_POS) | TYPE_DATA_STRING )
#define MC_REG_MOTOR_NAME             ((3U << ELT_IDENTIFIER_POS) | TYPE_DATA_STRING )

#define MC_REG_GLOBAL_CONFIG          ((0U << ELT_IDENTIFIER_POS) | TYPE_DATA_RAW )
#define MC_REG_MOTOR_CONFIG           ((1U << ELT_IDENTIFIER_POS) | TYPE_DATA_RAW )
#define MC_REG_APPLICATION_CONFIG     ((2U << ELT_IDENTIFIER_POS) | TYPE_DATA_RAW )
#define MC_REG_FOCFW_CONFIG           ((3U << ELT_IDENTIFIER_POS) | TYPE_DATA_RAW )
#define MC_REG_SPEED_RAMP             ((6U << ELT_IDENTIFIER_POS) | TYPE_DATA_RAW )
#define MC_REG_TORQUE_RAMP            ((7U << ELT_IDENTIFIER_POS) | TYPE_DATA_RAW )
#define MC_REG_REVUP_DATA             ((8U << ELT_IDENTIFIER_POS) | TYPE_DATA_RAW ) /* Configure all steps*/
#define MC_REG_CURRENT_REF            ((13U << ELT_IDENTIFIER_POS) | TYPE_DATA_RAW )
#define MC_REG_POSITION_RAMP          ((14U << ELT_IDENTIFIER_POS) | TYPE_DATA_RAW )
#define MC_REG_ASYNC_UARTA            ((20U << ELT_IDENTIFIER_POS) | TYPE_DATA_RAW )
#define MC_REG_ASYNC_UARTB            ((21U << ELT_IDENTIFIER_POS) | TYPE_DATA_RAW )
#define MC_REG_ASYNC_STLNK            ((22U << ELT_IDENTIFIER_POS) | TYPE_DATA_RAW )
#define MC_REG_ASYNC_STLNK            ((22U << ELT_IDENTIFIER_POS) | TYPE_DATA_RAW )
#define MC_REG_HT_HEW_PINS            ((28U << ELT_IDENTIFIER_POS) | TYPE_DATA_RAW )
#define MC_REG_HT_CONNECTED_PINS      ((29U << ELT_IDENTIFIER_POS) | TYPE_DATA_RAW )
#define MC_REG_HT_PHASE_SHIFT         ((30U << ELT_IDENTIFIER_POS) | TYPE_DATA_RAW )

/*#define LIMITS { 
              { MC_REG_HEATS_TEMP[0], 0, 60 },
              { MC_REG_VBUS_MAX[0], 10 , 20 },
              { MC_REG_VBUS_MIN[0], 10 , 20 },
        }*/


typedef struct limit {
   uint32_t error;
   uint32_t warning;
} limit_t;

typedef struct sensors {
   uint32_t type;
   uint32_t value;
   limit_t limit;
   uint32_t state;
} sensors_t;

typedef uint32_t aspep_packet_t;

typedef enum {
  ASPEP_IDLE,
  ASPEP_CONFIGURED,
  ASPEP_CONNECTED,
} aspep_state_t;

typedef struct {
  uint16_t id;
  uint16_t type;
  uint32_t value;
  uint8_t str[255];
} aspep_regs_t;

typedef struct {
  uint8_t data_crc;
  uint8_t rx_max_size;
  uint8_t txs_max_size;
  uint8_t txa_max_size;
  uint8_t version;
} aspep_capabilities_t;

typedef struct {
  uint8_t buffer[HEADER_SIZE];
} aspep_ctrl_buff_t;

typedef struct {
  uint32_t tx_data_type;
  uint32_t rx_data_type;
  uint16_t tx_data_length;
  uint16_t rx_data_length;
  uint8_t tx_header[4];
  uint8_t tx_data[255];
  uint8_t rx_data[255];
  aspep_state_t state;
  aspep_regs_t regs[MAX_REG];
  uint8_t regs_nums;
  uint8_t packet_sent;
} aspep_t;

typedef enum {
	FW_NAME,
	REGISTERS,
	COMMAND,
	NONE
}requested_type_t;

typedef enum {
	COMMAND_REQUESTED,
	PREPARED,
	WAS_SENT,
	RECIVED,
}requested_status_t;

typedef struct {
	requested_type_t type;
	requested_status_t status;
	uint32_t command;
} request_status_t;

enum SENSORS {
    SENSOR_FWD_ENERGY,
    SENSOR_BCK_ENERGY,
    SENSOR_TEMP,
    SENSOR_CYCLE,
    SENSOR_FWD_TIME,
    SENSOR_BCK_TIME,
    SENSOR_VBUS_MIN,
    SENSOR_VBUS_MAX,
    SENSOR_LAST          // Должна быть последней. На нее нельзя указывать
};

enum LIMITS {
    LIMIT_WARNING,
    LIMIT_ERROR, 
    LIMIT_LAST
};

enum STATES {
    STATE_OK,
    STATE_WAITING,
    STATE_CONFIGURED,
    STATE_WARNING,
    STATE_ERROR,
    STATE_CONNECTING,
    STATE_CONNECTED,
    STATE_DISCONNECTED
};
void mcp_uart_init(void);
//      void mcp_read_task(void *arg);
 //	void mcp_rx_task(void *arg);
 //	void mcp_request_task(void *arg);
void mcp_transaction_task(void *arg);
void send_command(uint16_t mc_reg, uint32_t cmd_value);
uint8_t mcp_stm_loop(void);
extern uint16_t aspep_errors;
#ifdef __cplusplus
}
#endif

//#endif

