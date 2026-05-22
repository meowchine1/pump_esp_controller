/* ============================================================
 *  stm_connect_under_reset  --  поймать «убегающий» STM32 в halt
 *  сразу после reset, не дав прошивке выполниться и отобрать SWD.
 *
 *  Аналог ST-Link "connect under reset", но без аппаратного NRST:
 *  используем Vector Catch (DEMCR.VC_CORERESET) + программный
 *  system reset (AIRCR.SYSRESETREQ). После reset ядро встаёт в
 *  halt на векторе Reset, прошивка main() не стартует, GPIO не
 *  трогаются, SWD остаётся стабильным.
 *
 *  Это ТОЛЬКО диагностика — ничего не пишет во флеш и OB.
 *  Возвращает true, если удалось поймать стабильный halt.
 *
 *  Требует: dap_reset_link, dap_read_idcode, dap_read_word,
 *  dap_write_word, dap_clear_sticky, dap_target_prepare.
 * ============================================================ */

#include <stdint.h>
#include <stdbool.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_rom_sys.h"

#include "Ada_DAP.h"
#include "dap.h"
#include "dap_config.h"

/* Cortex-M debug registers */
#define DHCSR   0xE000EDF0u
#define DCRSR   0xE000EDF4u
#define DCRDR   0xE000EDF8u
#define DEMCR   0xE000EDFCu
#define AIRCR   0xE000ED0Cu

/* DHCSR bits */
#define DHCSR_DBGKEY    0xA05F0000u
#define DHCSR_C_DEBUGEN (1u << 0)
#define DHCSR_C_HALT    (1u << 1)
#define DHCSR_S_HALT    (1u << 17)

/* DEMCR bits */
#define DEMCR_VC_CORERESET (1u << 0)
#define DEMCR_TRCENA       (1u << 24)

/* AIRCR */
#define AIRCR_VECTKEY      0x05FA0000u
#define AIRCR_SYSRESETREQ  (1u << 2)


static const char *TAG = "CUR";
/* ------------------------------------------------------------ */
/*  Поймать стабильный SWD-линк: долбим line-reset + IDCODE,    */
/*  пока не получим валидный ответ N раз подряд.                */
/* ------------------------------------------------------------ */
static bool grab_stable_link(int want_streak, int max_tries) {
    int streak = 0;
    for (int i = 0; i < max_tries; i++) {
        dap_clear_sticky();
        if (dap_reset_link()) {
            uint32_t id = 0;
            if (dap_read_idcode(&id) && id == 0x2BA01477u) {
                if (++streak >= want_streak) {
                    ESP_LOGI(TAG, "stable link after %d tries", i + 1);
                    return true;
                }
            } else {
                streak = 0;
            }
        } else {
            streak = 0;
        }
        esp_rom_delay_us(200);
    }
    ESP_LOGE(TAG, "could not get stable link in %d tries", max_tries);
    return false;
}

	static bool grab_once(int max_tries) {
	    for (int i = 0; i < max_tries; i++) {
	        dap_clear_sticky();
	        if (dap_reset_link()) {
	            uint32_t id = 0;
	            if (dap_read_idcode(&id) && id == 0x2BA01477u) {
	                return true;
	            }
	        }
	        esp_rom_delay_us(100);
	    }
	    return false;
	}

/* ------------------------------------------------------------ */
/*  Главная функция: connect-under-reset через vector catch.    */
/* ------------------------------------------------------------ */

bool stm_connect_under_reset(void) {
    for (int attempt = 0; attempt < 50; attempt++) {
        if (!grab_once(50)) continue;

        /* Поймали линк — НЕМЕДЛЕННО ставим debug + vector catch,
         * пока прошивка ещё не сорвала связь. */
        if (!dap_target_prepare()) continue;

        dap_write_word(DHCSR, DHCSR_DBGKEY | DHCSR_C_DEBUGEN | DHCSR_C_HALT);
        dap_write_word(DEMCR, DEMCR_TRCENA | DEMCR_VC_CORERESET);

        /* freeze watchdogs */
        uint32_t fz = dap_read_word(0xE0042008u);
        dap_write_word(0xE0042008u, fz | (1u << 11) | (1u << 12));

        /* system reset — ядро встанет на векторе */
        dap_write_word(AIRCR, AIRCR_VECTKEY | AIRCR_SYSRESETREQ);
        esp_rom_delay_us(2000);

        /* переустановить линк и проверить halt */
        for (int i = 0; i < 50; i++) {
            esp_rom_delay_us(500);
            dap_clear_sticky();
            if (!dap_reset_link()) continue;
            uint32_t id = 0;
            if (!dap_read_idcode(&id) || id != 0x2BA01477u) continue;
            if (!dap_target_prepare()) continue;

            dap_write_word(DHCSR, DHCSR_DBGKEY | DHCSR_C_DEBUGEN | DHCSR_C_HALT);
            uint32_t dhcsr = dap_read_word(DHCSR);
            if (dhcsr & DHCSR_S_HALT) {
                dap_write_word(DEMCR, DEMCR_TRCENA);   /* снять catch */
                ESP_LOGI(TAG, "core halted after reset (DHCSR=0x%08x, attempt %d)",
                         (unsigned)dhcsr, attempt + 1);
                /* стабильность */
                uint32_t u0 = dap_read_word(0x1FFF7590u);
                bool stable = true;
                for (int k = 0; k < 8; k++)
                    if (dap_read_word(0x1FFF7590u) != u0) { stable = false; break; }
                if (stable) {
                    ESP_LOGI(TAG, "STABLE: UID[0]=0x%08x", (unsigned)u0);
                    return true;
                }
            }
        }
    }
    ESP_LOGE(TAG, "could not catch core after reset");
    return false;
}

extern void dap_dump_option_bytes(const char *label);
void test_motor_unlock(void) {
    DAP_CONFIG_TARGET(motor);
    ada_begin(DAP_CONFIG_SWCLK_PIN, DAP_CONFIG_SWDIO_PIN, DAP_CONFIG_nRESET_PIN);

    dap_connect();                          /* настроить SWD-режим без reset */
    dap_setup_clock(2);                     /* 250 кГц */
    dap_transfer_configure(8, 1024, 1024);

    if (stm_connect_under_reset()) {
        dap_dump_option_bytes("motor");
    } else {
        ESP_LOGE(TAG, "could not stabilize motor");
    }
    dap_disconnect();
}