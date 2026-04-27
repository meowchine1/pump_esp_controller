/*
 * dap_config.c  --  ESP32-S3 / ESP-IDF backend for Adafruit_DAP / Free-DAP.
 *
 * Supports:
 *   - Hot-swapping pin assignments at runtime: ada_begin can be called
 *     repeatedly with different pin numbers; old pins are released first.
 *   - SWD without hardware nRESET: pass nRESET = -1; all nRESET ops
 *     become no-ops and target reset relies on the SWD line-reset
 *     sequence sent by dap_reset_link().
 *
 * Hot-path GPIO ops are static inline in dap_config.h.
 */

#include <string.h>

#include "freertos/FreeRTOS.h"
#include "driver/gpio.h"
#include "soc/gpio_reg.h"
#include "soc/gpio_struct.h"
#include "esp_log.h"

#include "dap_config.h"

extern int DAP_CONFIG_SWCLK_PIN;
extern int DAP_CONFIG_SWDIO_PIN;
extern int DAP_CONFIG_nRESET_PIN;

dap_pin_ctx_t dap_swclk_pin;
dap_pin_ctx_t dap_swdio_pin;
dap_pin_ctx_t dap_nreset_pin;

portMUX_TYPE  dap_spinlock = portMUX_INITIALIZER_UNLOCKED;

static const char *TAG = "dap_cfg";

/* Pins currently held by the DAP layer.  -1 = none / not in use.   */
static int s_active_swclk  = -1;
static int s_active_swdio  = -1;
static int s_active_nreset = -1;

/* ------------------------------------------------------------------ */
/*  Pin context — picks the correct MMIO bank for ESP32-S3.           */
/*  S3 has GPIOs 0..48; bank A = 0..31, bank B = 32..48.              */
/* ------------------------------------------------------------------ */
static void dap_pin_ctx_init(dap_pin_ctx_t *ctx, int pin) {
    ctx->pin = pin;

    if (pin < 0) {
        /* Sentinel — point everything at a sink so accidental reads/writes
         * don't crash. mask=0 means w1ts/w1tc with this mask are nops. */
        static volatile uint32_t sink;
        ctx->out_w1ts    = &sink;
        ctx->out_w1tc    = &sink;
        ctx->enable_w1ts = &sink;
        ctx->enable_w1tc = &sink;
        ctx->in_reg      = &sink;
        ctx->mask        = 0;
        return;
    }

    if (pin < 32) {
        ctx->out_w1ts    = (volatile uint32_t *)GPIO_OUT_W1TS_REG;
        ctx->out_w1tc    = (volatile uint32_t *)GPIO_OUT_W1TC_REG;
        ctx->enable_w1ts = (volatile uint32_t *)GPIO_ENABLE_W1TS_REG;
        ctx->enable_w1tc = (volatile uint32_t *)GPIO_ENABLE_W1TC_REG;
        ctx->in_reg      = (volatile uint32_t *)GPIO_IN_REG;
        ctx->mask        = 1u << pin;
    } else {
        ctx->out_w1ts    = (volatile uint32_t *)GPIO_OUT1_W1TS_REG;
        ctx->out_w1tc    = (volatile uint32_t *)GPIO_OUT1_W1TC_REG;
        ctx->enable_w1ts = (volatile uint32_t *)GPIO_ENABLE1_W1TS_REG;
        ctx->enable_w1tc = (volatile uint32_t *)GPIO_ENABLE1_W1TC_REG;
        ctx->in_reg      = (volatile uint32_t *)GPIO_IN1_REG;
        ctx->mask        = 1u << (pin - 32);
    }
}

/* Release a pin previously claimed: input, no pull. */
static void dap_pin_release(int pin) {
    if (pin < 0) return;
    gpio_reset_pin((gpio_num_t)pin);
    gpio_set_direction((gpio_num_t)pin, GPIO_MODE_INPUT);
    gpio_set_pull_mode((gpio_num_t)pin, GPIO_FLOATING);
}

/* ------------------------------------------------------------------ */
/*  One-time / re-init setup. Called from dap_init() in dap.c.         */
/* ------------------------------------------------------------------ */
void DAP_CONFIG_SETUP(void) {
    ESP_LOGI(TAG, "SETUP: SWCLK=%d SWDIO=%d nRESET=%d",
             DAP_CONFIG_SWCLK_PIN, DAP_CONFIG_SWDIO_PIN, DAP_CONFIG_nRESET_PIN);

    /* Free pins from a previous target, except those reused. */
    if (s_active_swclk  >= 0 && s_active_swclk  != DAP_CONFIG_SWCLK_PIN)
        dap_pin_release(s_active_swclk);
    if (s_active_swdio  >= 0 && s_active_swdio  != DAP_CONFIG_SWDIO_PIN)
        dap_pin_release(s_active_swdio);
    if (s_active_nreset >= 0 && s_active_nreset != DAP_CONFIG_nRESET_PIN)
        dap_pin_release(s_active_nreset);

    /* Build new MMIO contexts. */
    dap_pin_ctx_init(&dap_swclk_pin,  DAP_CONFIG_SWCLK_PIN);
    dap_pin_ctx_init(&dap_swdio_pin,  DAP_CONFIG_SWDIO_PIN);
    dap_pin_ctx_init(&dap_nreset_pin, DAP_CONFIG_nRESET_PIN);

    /* SWCLK: push-pull output, idle high. */
    if (DAP_CONFIG_SWCLK_PIN >= 0) {
        gpio_reset_pin((gpio_num_t)DAP_CONFIG_SWCLK_PIN);
        gpio_set_direction((gpio_num_t)DAP_CONFIG_SWCLK_PIN, GPIO_MODE_OUTPUT);
        gpio_set_drive_capability((gpio_num_t)DAP_CONFIG_SWCLK_PIN, GPIO_DRIVE_CAP_3);
        *dap_swclk_pin.out_w1ts = dap_swclk_pin.mask;
    }

    /* SWDIO: INPUT_OUTPUT (FUN_IE always on so reads work after OE flip). */
    if (DAP_CONFIG_SWDIO_PIN >= 0) {
        gpio_reset_pin((gpio_num_t)DAP_CONFIG_SWDIO_PIN);
        gpio_set_direction((gpio_num_t)DAP_CONFIG_SWDIO_PIN, GPIO_MODE_INPUT_OUTPUT);
        gpio_set_pull_mode((gpio_num_t)DAP_CONFIG_SWDIO_PIN, GPIO_PULLUP_ONLY);
        gpio_set_drive_capability((gpio_num_t)DAP_CONFIG_SWDIO_PIN, GPIO_DRIVE_CAP_3);
        *dap_swdio_pin.out_w1ts = dap_swdio_pin.mask;
    }

    /* nRESET: optional. If pin < 0, all nRESET ops are no-ops. */
    if (DAP_CONFIG_nRESET_PIN >= 0) {
        gpio_reset_pin((gpio_num_t)DAP_CONFIG_nRESET_PIN);
        gpio_set_direction((gpio_num_t)DAP_CONFIG_nRESET_PIN, GPIO_MODE_INPUT_OUTPUT_OD);
        gpio_set_pull_mode((gpio_num_t)DAP_CONFIG_nRESET_PIN, GPIO_PULLUP_ONLY);
        gpio_set_drive_capability((gpio_num_t)DAP_CONFIG_nRESET_PIN, GPIO_DRIVE_CAP_3);
        *dap_nreset_pin.out_w1ts    = dap_nreset_pin.mask;
        *dap_nreset_pin.enable_w1tc = dap_nreset_pin.mask;
    }

    s_active_swclk  = DAP_CONFIG_SWCLK_PIN;
    s_active_swdio  = DAP_CONFIG_SWDIO_PIN;
    s_active_nreset = DAP_CONFIG_nRESET_PIN;
}

/* ------------------------------------------------------------------ */
/*  CONNECT/DISCONNECT — called from dap_connect / dap_disconnect.     */
/* ------------------------------------------------------------------ */
void DAP_CONFIG_CONNECT_SWD(void) {
    if (DAP_CONFIG_SWCLK_PIN >= 0) {
        *dap_swclk_pin.out_w1ts    = dap_swclk_pin.mask;
        *dap_swclk_pin.enable_w1ts = dap_swclk_pin.mask;
    }
    if (DAP_CONFIG_SWDIO_PIN >= 0) {
        *dap_swdio_pin.out_w1ts    = dap_swdio_pin.mask;
        *dap_swdio_pin.enable_w1ts = dap_swdio_pin.mask;
    }
}

void DAP_CONFIG_DISCONNECT(void) {
    /* HiZ both lines so the next target sharing the wires isn't pulled. */
    if (DAP_CONFIG_SWCLK_PIN >= 0)
        *dap_swclk_pin.enable_w1tc = dap_swclk_pin.mask;
    if (DAP_CONFIG_SWDIO_PIN >= 0)
        *dap_swdio_pin.enable_w1tc = dap_swdio_pin.mask;
    if (DAP_CONFIG_nRESET_PIN >= 0)
        *dap_nreset_pin.enable_w1tc = dap_nreset_pin.mask;
}

/* ------------------------------------------------------------------ */
/*  LED stub — wire to your status LED if present.                     */
/* ------------------------------------------------------------------ */
void DAP_CONFIG_LED(int index, int state) {
    (void)index; (void)state;
}