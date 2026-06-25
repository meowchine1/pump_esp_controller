/*
 * STM32G4 flash erase + programming over SWD/DAP.
 *
 * Drop-in replacement for stm_program_start / stm_programBlock in
 * Adafruit_DAP_STM32.c. Targets STM32G431 (128 KB, single bank, 2 KB pages),
 * but also handles dual-bank G4 (G473/G474/G483/G484) via BKER.
 *
 * Requires dap_read_word / dap_write_word / dap_write_block from
 * Adafruit_DAP.c, and `target_device` populated by stm_select().
 *
 * Expected preconditions (already done by existing code):
 *   - SWD connected, CSYSPWRUPACK/CDBGPWRUPACK confirmed
 *   - AP_CSW = 0x23000052 (word, auto-increment single)
 *   - Core halted (DHCSR = 0xA05F0003)
 *
 * Recommended dap_transfer_configure: idle=8, count=1024, retry=1024.
 * The default (0, 128, 128) is too tight for flash WAIT retries.
 */

#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include "dap.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "include/Ada_DAP.h"
#include "include/DAP_STM32.h"


static inline uint32_t millis(void) {
    return (uint32_t)(esp_timer_get_time() / 1000);
}
extern device_t target_device;
static const char *FTAG = "STM";


/* Software shadow of FLASH_CR: core is halted and only we write it,
 * so no need to read-modify-write over SWD every time. */
static uint32_t g_cr_shadow;

/* ------------------------------------------------------------------ */
/*  Low-level helpers                                                  */
/* ------------------------------------------------------------------ */

static bool g4_wait_bsy(uint32_t timeout_ms) {
    uint32_t start = millis();
    while (dap_read_word(G4_FLASH_SR) & SR_BSY) {
        if (millis() - start > timeout_ms) {
            printf("FLASH BSY timeout\r\n");
            return false;
        }
    }
    return true;
}

static bool g4_check_sr(void) {
    uint32_t sr = dap_read_word(G4_FLASH_SR);
    if (sr & SR_ERR_MASK) {
        printf("FLASH_SR error: 0x%08x\r\n", (unsigned)sr);
        /* write-1-to-clear all latched errors + EOP */
        dap_write_word(G4_FLASH_SR, sr & (SR_ERR_MASK | SR_EOP));
        return false;
    }
    if (sr & SR_EOP) {
        dap_write_word(G4_FLASH_SR, SR_EOP);
    }
    return true;
}

static void g4_cr_write(uint32_t cr) {
    g_cr_shadow = cr;
    dap_write_word(G4_FLASH_CR, cr);
}

static bool g4_flash_unlock(void) {
    uint32_t cr = dap_read_word(G4_FLASH_CR);
    g_cr_shadow = cr;

    if (cr & CR_LOCK) {
        dap_write_word(G4_FLASH_KEYR, FLASH_KEY1);
        dap_write_word(G4_FLASH_KEYR, FLASH_KEY2);
        cr = dap_read_word(G4_FLASH_CR);
        g_cr_shadow = cr;
        if (cr & CR_LOCK) {
            printf("FLASH unlock failed (CR=0x%08x)\r\n", (unsigned)cr);
            return false;
        }
    }

    /* wipe any stale errors from a previous session */
    uint32_t sr = dap_read_word(G4_FLASH_SR);
    if (sr & (SR_ERR_MASK | SR_EOP)) {
        dap_write_word(G4_FLASH_SR, sr & (SR_ERR_MASK | SR_EOP));
    }
    return true;
}

static void g4_flash_lock(void) {
    g_cr_shadow |= CR_LOCK;
    dap_write_word(G4_FLASH_CR, g_cr_shadow);
}


/* ------------------------------------------------------------------ */
/*  Program a buffer  (STM32G4 requires 64-bit double-word writes)     */
/* ------------------------------------------------------------------ */
/* addr must be 8-byte aligned. size is rounded up to 8-byte with 0xFF
 * padding (flash read-after-write still matches whatever caller wrote
 * in the first `size` bytes). */
bool stm_programBlock(uint32_t addr, const uint8_t *buf, uint32_t size) {
    if (!size) return true;
    if (addr < G4_FLASH_START) addr += G4_FLASH_START;
    
    // Проверка аппаратного выравнивания STM32G4 на 8 байт (Double-Word)
    if (addr & 0x7u) {
        printf("stm_programBlock: addr 0x%08x not 8-byte aligned\r\n", (unsigned)addr);
        return false;
    }

    uint32_t padded = (size + 7u) & ~7u;
    uint8_t *padbuf = NULL;
    if (padded != size) {
        padbuf = (uint8_t *)malloc(padded);
        if (!padbuf) {
            printf("stm_programBlock: OOM for pad buffer\r\n");
            return false;
        }
        memcpy(padbuf, buf, size);
        memset(padbuf + size, 0xFF, padded - size);
        buf = padbuf;
    }

    bool ok = g4_flash_unlock();
    if (ok) ok = g4_wait_bsy(100);
    
    if (ok) {
        /* Очистка stale-флагов SR перед программированием */
        uint32_t sr = dap_read_word(G4_FLASH_SR);
        if (sr & (SR_ERR_MASK | SR_EOP)) {
            dap_write_word(G4_FLASH_SR, sr & (SR_ERR_MASK | SR_EOP));
        }

        /* Входим в режим программирования.
         * Сбрасываем остальные режимные биты, оставляем только CR_PG */
        uint32_t cr = g_cr_shadow & ~(CR_PER | CR_STRT | CR_MER1 | CR_MER2 | CR_PNB_MSK | CR_BKER);
        cr |= CR_PG;
        g4_cr_write(cr);

        // === ИСПРАВЛЕНИЕ: ПАКЕТНЫЙ SWD-ПРОЖИГ ПАРАМИ ПО 32 БИТА ===
        // Вместо dap_write_block, который вешал шину, мы адаптируем логику 
        // вашей функции flash_program_double_word для удаленного выполнения через SWD.
        for (uint32_t i = 0; i < padded; i += 8) {
            uint32_t word0, word1;
            // Извлекаем 64-битное значение как два 32-битных слова
            memcpy(&word0, buf + i, 4);
            memcpy(&word1, buf + i + 4, 4);

            // Атомарно пишем Word0, затем Word1. Проверяем шину: если взвёлся
            // sticky-FAULT, нет смысла молотить по мёртвому AP до конца образа.
            if (!dap_write_word(addr + i, word0) ||
                !dap_write_word(addr + i + 4, word1)) {
                printf("stm_programBlock: SWD write fault at addr 0x%08x\r\n",
                       (unsigned)(addr + i));
                dap_clear_sticky();
                ok = false;
                break;
            }

            // Ждем завершения операции записи этой пары в кремний (обычно 20-40 мкс)
            if (!g4_wait_bsy(100)) {
                printf("stm_programBlock: BSY timeout at addr 0x%08x\r\n", (unsigned)(addr + i));
                ok = false;
                break;
            }

            // Быстрая проверка ошибок на этой итерации
            uint32_t current_sr = dap_read_word(G4_FLASH_SR);
            if (current_sr & SR_ERR_MASK) {
                printf("stm_programBlock: Flash error 0x%08x at addr 0x%08x\r\n", (unsigned)current_sr, (unsigned)(addr + i));
                ok = false;
                break;
            }
        }

        if (ok) ok = g4_check_sr();

        /* Выходим из режима программирования (leave PG off) */
        g4_cr_write(g_cr_shadow & ~CR_PG);
    }
    
    g4_flash_lock();
    if (padbuf) free(padbuf);
    return ok;
}

/* ------------------------------------------------------------------ */
/*  Public entry points matching the existing API                      */
/* ------------------------------------------------------------------ */

/* Called from stm_programPrepare() -> replaces the old sector-based stub. */
uint32_t stm_program_start(uint32_t addr, uint32_t size) { 
    // Поскольку stm_reset_to_factory уже очистила весь кристалл до 0xFF,
    // мы просто транслируем относительный адрес в физический адрес Flash STM32G4
    if (addr < G4_FLASH_START) {
        addr += G4_FLASH_START;
    }
    
    // Возвращаем 0x08000000, сигнализируя верхнему уровню об успехе
    return addr; 
}



/* Full-chip mass erase using MER1 (+MER2 if dual-bank). */
void stm_erase(void) {
    if (!g4_flash_unlock()) return;
    if (!g4_wait_bsy(100))  { g4_flash_lock(); return; }

    /* MER2 нужен только при наличии ВТОРОГО ФИЗИЧЕСКОГО банка
     * (G473/G474/G48x, >=256 КБ). У G431 один банк даже при DBANK=1 —
     * MER1 стирает его целиком. */
    bool has_bank2 = (target_device.flash_size > 128 * 1024);

    uint32_t cr = g_cr_shadow & ~(CR_PNB_MSK | CR_BKER | CR_PG |
                                   CR_PER | CR_STRT | CR_MER1 | CR_MER2);
    cr |= CR_MER1;
    if (has_bank2) cr |= CR_MER2;
    g4_cr_write(cr);
    g4_cr_write(cr | CR_STRT);

    g4_wait_bsy(10000);
    g4_check_sr();

    g4_cr_write(g_cr_shadow & ~(CR_MER1 | CR_MER2));
    g4_flash_lock();
}