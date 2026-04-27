/*
 * dual_stm32_flash.c  --  flash two STM32G431 targets over SWD,
 *                         no nRESET line, ESP32-S3 host (ESP-IDF).
 *
 * Wiring:
 *   Target A:  SWDIO = GPIO4 ,  SWCLK = GPIO5
 *   Target B:  SWDIO = GPIO16,  SWCLK = GPIO15
 *   nRESET:    not connected on either target
 *
 * Reset relies on SWD line-reset (50+ clocks of SWDIO=1) issued by
 * dap_reset_link() during ada_targetConnect().  The Cortex-M debug
 * port is reachable that way without touching the chip's NRST pin.
 *
 * Replaces STM32_flash.c — drop that one and link this instead.
 */

#include <stdio.h>
#include <string.h>
#include <stdbool.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "dap.h"
#include "include/Ada_DAP.h"
#include "include/DAP_STM32.h"

/* ------------------------------------------------------------------ */
/*  Pin map                                                            */
/* ------------------------------------------------------------------ */
#define TGT_A_SWDIO     4
#define TGT_A_SWCLK     5

#define TGT_B_SWDIO     16
#define TGT_B_SWCLK     15

#define NO_RESET        -1      /* nRESET not connected */

/* Flash starts at 0; STM32 maps 0x00000000 → 0x08000000 on boot. */
#define FLASH_START     0

/* Test image size (must be multiple of 8 for G4 double-word writes). */
#define IMG_SIZE        (16 * 1024)

static uint8_t img_buf[IMG_SIZE] __attribute__((aligned(8)));

extern device_t target_device;
static const char *TAG = "dual_flash";

/* ------------------------------------------------------------------ */
/*  Forward decls from the rewritten G4 flash module                   */
/* ------------------------------------------------------------------ */
extern uint32_t stm_program_start(uint32_t addr, uint32_t size);
extern bool     stm_programBlock (uint32_t addr, const uint8_t *buf, uint32_t size);

/* ------------------------------------------------------------------ */
/*  Flash one target. Returns true on success.                         */
/* ------------------------------------------------------------------ */
static bool flash_one(const char *name, int swclk, int swdio,
                      const uint8_t *image, uint32_t size)
{
    ESP_LOGI(TAG, "=== %s : SWCLK=%d SWDIO=%d ===", name, swclk, swdio);

    /* (Re-)init pins for this target.  Old target's pins are released
     * automatically inside DAP_CONFIG_SETUP. */
    if (!ada_begin(swclk, swdio, NO_RESET)) {
        ESP_LOGE(TAG, "%s: ada_begin failed", name);
        return false;
    }

    /* DAP_CONFIG_DEFAULT_CLOCK = 0 → fast mode (no NOP delay). */
    if (!ada_targetConnect(DAP_CONFIG_DEFAULT_CLOCK)) {
        ESP_LOGE(TAG, "%s: ada_targetConnect failed", name);
        return false;
    }

    /* Tighter retry budget than the (0,128,128) default — flash WAITs
     * during programming need room. */
    dap_transfer_configure(8, 1024, 1024);

    char dbg_info[100] = {0};
    dap_get_debugger_info(dbg_info);
    ESP_LOGI(TAG, "%s: debugger=\"%s\"", name, dbg_info);

    uint32_t did = 0;
    if (!stm_select(&did)) {
        ESP_LOGE(TAG, "%s: no STM32 detected (DID=0x%08x)", name, (unsigned)did);
        dap_disconnect();
        return false;
    }
    ESP_LOGI(TAG, "%s: target=%s, %u KB flash, DID=0x%08x",
             name, target_device.name,
             (unsigned)(target_device.flash_size / 1024), (unsigned)did);

    /* ---------- erase ---------- */
    int64_t t0 = esp_timer_get_time();
    if (!stm_program_start(FLASH_START, size)) {
        ESP_LOGE(TAG, "%s: erase failed", name);
        stm_deselect(); dap_disconnect();
        return false;
    }
    ESP_LOGI(TAG, "%s: erased %u KB in %lld ms",
             name, (unsigned)(size / 1024),
             (esp_timer_get_time() - t0) / 1000);

    /* ---------- program ---------- */
    t0 = esp_timer_get_time();
    bool ok = stm_programBlock(FLASH_START, image, size);
    int64_t dur_us = esp_timer_get_time() - t0;

    if (!ok) {
        ESP_LOGE(TAG, "%s: programming failed", name);
        stm_deselect(); dap_disconnect();
        return false;
    }
    ESP_LOGI(TAG, "%s: programmed %u KB in %lld ms (%lld KB/s)",
             name, (unsigned)(size / 1024), dur_us / 1000,
             (int64_t)size * 1000 / (dur_us ? dur_us : 1));

    /* ---------- verify ---------- */
    t0 = esp_timer_get_time();
    bool match = stm_verifyFlash(FLASH_START, image, size);
    ESP_LOGI(TAG, "%s: verify %s in %lld ms",
             name, match ? "OK" : "MISMATCH",
             (esp_timer_get_time() - t0) / 1000);

    /* ---------- release SWD bus ---------- */
    stm_deselect();
    dap_disconnect();

    /* Give the wires a moment to settle before the next target —
     * pull-ups need to charge through any line capacitance. */
    vTaskDelay(pdMS_TO_TICKS(20));

    return match;
}

/* ------------------------------------------------------------------ */
/*  Task: program both targets, then idle.                             */
/* ------------------------------------------------------------------ */
static void dual_stm_task(void *arg)
{
    (void)arg;

    /* Build a deterministic test image.  Replace with your real
     * firmware: memcpy(img_buf, your_fw_blob, your_fw_size). */
    for (uint32_t i = 0; i < IMG_SIZE; i++) img_buf[i] = (uint8_t)i;

    bool a_ok = flash_one("Target-A (main)", TGT_A_SWCLK, TGT_A_SWDIO,
                          img_buf, IMG_SIZE);

    bool b_ok = flash_one("Target-B (sens)", TGT_B_SWCLK, TGT_B_SWDIO,
                          img_buf, IMG_SIZE);

    ESP_LOGI(TAG, "------------------------------------");
    ESP_LOGI(TAG, "Result:  A=%s   B=%s",
             a_ok ? "OK" : "FAIL", b_ok ? "OK" : "FAIL");
    ESP_LOGI(TAG, "------------------------------------");

    while (1) vTaskDelay(pdMS_TO_TICKS(1000));
}

/* ------------------------------------------------------------------ */
/*  Public entry point — call from app_main().                         */
/*                                                                     */
/*  Pinned to core 1 with high priority and 8 KB stack:                */
/*   - core 1 isolates SWD bit-bang from Wi-Fi/BT (which live on 0)    */
/*   - high priority keeps scheduler from preempting mid-transaction   */
/*   - 8 KB stack covers temporary buffers in dap_read/write_block     */
/* ------------------------------------------------------------------ */
void dual_stm_swd(void)
{
    xTaskCreatePinnedToCore(dual_stm_task,
                            "dual_swd", 8192, NULL,
                            configMAX_PRIORITIES - 2,
                            NULL, 1);
}