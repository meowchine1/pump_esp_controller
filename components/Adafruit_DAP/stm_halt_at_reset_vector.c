/* ============================================================
 *  stm_halt_at_reset_vector  --  поймать STM32 в halt сразу
 *  после старта ядра, не дав прошивке выполниться.
 *
 *  Механизм: Vector Catch на сброс (DEMCR.VC_CORERESET) +
 *  программный сброс системы (AIRCR.SYSRESETREQ). Аппаратный
 *  сигнал NRST не используется и не нужен - оба таргета
 *  (cross, motor) не имеют разведённого NRST.
 *
 *  После SYSRESETREQ ядро встаёт в halt на Reset_Handler
 *  (первый исполняемый вектор), прошивка не стартует, GPIO
 *  не трогаются, SWD остаётся стабильным.
 *
 *  Это ТОЛЬКО вход в halt - ничего не пишет во флеш и OB.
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

static bool grab_once(int max_tries) {
    for (int i = 0; i < max_tries; i++) {
        dap_clear_sticky();
        if (dap_reset_link()) {
            uint32_t id = 0;
            if (dap_read_idcode(&id) && id == 0x2BA01477u)
                return true;
        }
        esp_rom_delay_us(100);
    }
    return false;
}

/* ------------------------------------------------------------ */
/*  Главная функция: vector catch + SYSRESETREQ halt            */
/* ------------------------------------------------------------ */

bool stm_halt_at_reset_vector(void) {
    for (int attempt = 0; attempt < 50; attempt++) {
        if (!grab_once(50)) continue;

        /* Поймали линк - НЕМЕДЛЕННО ставим debug + vector catch,
         * пока прошивка ещё не сорвала связь. */
        if (!dap_target_prepare()) continue;

        dap_write_word(DHCSR, DHCSR_DBGKEY | DHCSR_C_DEBUGEN | DHCSR_C_HALT);
        dap_write_word(DEMCR, DEMCR_TRCENA | DEMCR_VC_CORERESET);

        /* freeze watchdogs */
        uint32_t fz = dap_read_word(0xE0042008u);
        dap_write_word(0xE0042008u, fz | (1u << 11) | (1u << 12));

        /* программный сброс - ядро встанет на Reset_Handler */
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
                dap_write_word(DEMCR, DEMCR_TRCENA);   /* снять vector catch */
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
