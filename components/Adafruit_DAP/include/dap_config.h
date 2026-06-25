/*
 * dap_config.h  --  ESP32-S3 / ESP-IDF backend for Free-DAP / Adafruit_DAP.
 *
 * Provides every DAP_CONFIG_* symbol referenced from dap.c.  All bit-bang
 * primitives go through pre-computed register pointers + masks so the hot
 * path is exactly one MMIO write (no driver/HAL calls).
 *
 * Include this from dap.h, OR uncomment the
 *     //#include "dap_config.h"
 * in dap.c.
 */

#ifndef DAP_CONFIG_H_
#define DAP_CONFIG_H_

#include <stdint.h>
#include <stdbool.h>
#include "wifi_types.h"
#ifdef __cplusplus
extern "C" {
#endif

#define motor_swclk  5
#define motor_swdio  4
#define cross_swclk 15
#define cross_swdio 16

extern int DAP_CONFIG_SWCLK_PIN;
extern int DAP_CONFIG_SWDIO_PIN;
extern int DAP_CONFIG_nRESET_PIN;

// Определение точки монтирования
#define MOUNT_BASE "/extfw"
#define min(a,b) ((a) < (b) ? (a) : (b))

/* ------------------------------------------------------------------ */
/*  Feature selection                                                  */
/* ------------------------------------------------------------------ */
#define DAP_CONFIG_ENABLE_SWD
/* JTAG is not implemented in this port - leave undefined. */
/* #define DAP_CONFIG_ENABLE_JTAG */

#define DAP_CONFIG_DEFAULT_PORT     1   /* DAP_PORT_SWD */

/* dap_swj_clock() raw value - see note in source.  0 = fast (no NOPs). */
#define DAP_CONFIG_DEFAULT_CLOCK    16

#define DAP_CONFIG_PACKET_COUNT     1
#define DAP_CONFIG_PACKET_SIZE      512   /* keep in sync with hid_buffer */

/* Identifier strings reported by ID_DAP_INFO. */
#define DAP_CONFIG_VENDOR_STR        "Espressif"
#define DAP_CONFIG_PRODUCT_STR       "ESP32-S3 CMSIS-DAP"
#define DAP_CONFIG_SER_NUM_STR       "0001"
#define DAP_CONFIG_FW_VER_STR        "1.0"
#define DAP_CONFIG_DEVICE_VENDOR_STR NULL
#define DAP_CONFIG_DEVICE_NAME_STR   NULL

/* ------------------------------------------------------------------ */
/*  Pin context - populated by DAP_CONFIG_SETUP() from runtime pin nrs */
/* ------------------------------------------------------------------ */
typedef struct {
    volatile uint32_t *out_w1ts;     /* write mask -> drive high           */
    volatile uint32_t *out_w1tc;     /* write mask -> drive low            */
    volatile uint32_t *enable_w1ts;  /* write mask -> output enable        */
    volatile uint32_t *enable_w1tc;  /* write mask -> output disable (HiZ) */
    volatile uint32_t *in_reg;       /* read -> bit reflects pin level     */
    uint32_t mask;                   /* 1 << (pin % 32)                    */
    int      pin;                    /* original pin number, for IO-MUX    */
} dap_pin_ctx_t;

extern dap_pin_ctx_t dap_swclk_pin;
extern dap_pin_ctx_t dap_swdio_pin;
extern dap_pin_ctx_t dap_nreset_pin;

/* ------------------------------------------------------------------ */
/*  SWCLK - always output                                              */
/* ------------------------------------------------------------------ */
static inline void DAP_CONFIG_SWCLK_TCK_set(void) {
    *dap_swclk_pin.out_w1ts = dap_swclk_pin.mask;
}
static inline void DAP_CONFIG_SWCLK_TCK_clr(void) {
    *dap_swclk_pin.out_w1tc = dap_swclk_pin.mask;
}
static inline void DAP_CONFIG_SWCLK_TCK_write(int v) {
    if (v) *dap_swclk_pin.out_w1ts = dap_swclk_pin.mask;
    else   *dap_swclk_pin.out_w1tc = dap_swclk_pin.mask;
}
static inline int  DAP_CONFIG_SWCLK_TCK_read(void) {
    return (*dap_swclk_pin.in_reg & dap_swclk_pin.mask) ? 1 : 0;
}
static inline void DAP_CONFIG_SWCLK_TCK_in(void)  {
    *dap_swclk_pin.enable_w1tc = dap_swclk_pin.mask;
}
static inline void DAP_CONFIG_SWCLK_TCK_out(void) {
    *dap_swclk_pin.enable_w1ts = dap_swclk_pin.mask;
}

/* ------------------------------------------------------------------ */
/*  SWDIO - bidirectional; OE flips with TMS_in/TMS_out                */
/* ------------------------------------------------------------------ */
static inline void DAP_CONFIG_SWDIO_TMS_set(void) {
    *dap_swdio_pin.out_w1ts = dap_swdio_pin.mask;
}
static inline void DAP_CONFIG_SWDIO_TMS_clr(void) {
    *dap_swdio_pin.out_w1tc = dap_swdio_pin.mask;
}
static inline void DAP_CONFIG_SWDIO_TMS_write(int v) {
    if (v) *dap_swdio_pin.out_w1ts = dap_swdio_pin.mask;
    else   *dap_swdio_pin.out_w1tc = dap_swdio_pin.mask;
}
static inline int  DAP_CONFIG_SWDIO_TMS_read(void) {
    return (*dap_swdio_pin.in_reg & dap_swdio_pin.mask) ? 1 : 0;
}
static inline void DAP_CONFIG_SWDIO_TMS_in(void)  {
    *dap_swdio_pin.enable_w1tc = dap_swdio_pin.mask;
}
static inline void DAP_CONFIG_SWDIO_TMS_out(void) {
    *dap_swdio_pin.enable_w1ts = dap_swdio_pin.mask;
}

/* ------------------------------------------------------------------ */
/*  nRESET - open-drain output with internal pull-up                   */
/* ------------------------------------------------------------------ */
static inline void DAP_CONFIG_nRESET_write(int v) {
    /* Open-drain emulation: '1' = HiZ (pull-up to target Vcc),
     *                       '0' = drive low.                         */
    if (v) *dap_nreset_pin.enable_w1tc = dap_nreset_pin.mask;
    else { *dap_nreset_pin.out_w1tc   = dap_nreset_pin.mask;
           *dap_nreset_pin.enable_w1ts = dap_nreset_pin.mask; }
}
static inline int  DAP_CONFIG_nRESET_read(void) {
    return (*dap_nreset_pin.in_reg & dap_nreset_pin.mask) ? 1 : 0;
}

/* ------------------------------------------------------------------ */
/*  JTAG-only signals - not used (DAP_CONFIG_ENABLE_JTAG undefined),   */
/*  but referenced by dap_swj_pins() so we provide harmless stubs.     */
/* ------------------------------------------------------------------ */
static inline void DAP_CONFIG_TDI_write(int v)   { (void)v; }
static inline void DAP_CONFIG_TDO_write(int v)   { (void)v; }
static inline void DAP_CONFIG_nTRST_write(int v) { (void)v; }
static inline int  DAP_CONFIG_TDI_read(void)     { return 1; }
static inline int  DAP_CONFIG_TDO_read(void)     { return 1; }
static inline int  DAP_CONFIG_nTRST_read(void)   { return 1; }

/* ------------------------------------------------------------------ */
/*  LED, lifecycle                                                     */
/* ------------------------------------------------------------------ */
void DAP_CONFIG_LED(int index, int state);
void DAP_CONFIG_SETUP(void);
void DAP_CONFIG_CONNECT_SWD(void);
void DAP_CONFIG_DISCONNECT(void);

/* JTAG path is dead but the symbol is referenced inside #ifdef'd code.
 * Define empty in case someone enables the macro accidentally. */
#define DAP_CONFIG_CONNECT_JTAG()   ((void)0)

/* ------------------------------------------------------------------ */
/*  Critical section helpers - use around dap_process_request()        */
/* ------------------------------------------------------------------ */
#include "freertos/FreeRTOS.h"
extern portMUX_TYPE dap_spinlock;
#define DAP_ENTER_CRITICAL()  taskENTER_CRITICAL(&dap_spinlock)
#define DAP_EXIT_CRITICAL()   taskEXIT_CRITICAL(&dap_spinlock)

#ifdef __cplusplus
}
#endif

#endif /* DAP_CONFIG_H_ */