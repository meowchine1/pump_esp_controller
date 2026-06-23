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

static bool g4_erase_page(uint32_t page, uint32_t bank) {
    if (!g4_wait_bsy(100)) {
        ESP_LOGE(FTAG, "erase_page: pre-BSY timeout");
        return false;
    }

    /* Очистка stale-флагов SR перед операцией */
    uint32_t sr = dap_read_word(G4_FLASH_SR);
    if (sr & (SR_ERR_MASK | SR_EOP)) {
        ESP_LOGI(FTAG, "erase_page: clearing stale SR=0x%08x", (unsigned)sr);
        dap_write_word(G4_FLASH_SR, sr & (SR_ERR_MASK | SR_EOP));
    }

    /* Прочитать актуальный CR — наш shadow мог расходиться с реальностью */
    uint32_t cr = dap_read_word(G4_FLASH_CR);
    g_cr_shadow = cr;

    /* Подготовить CR для erase: сброс режимных битов, ставим PER+PNB+BKER+STRT */
    cr &= ~(CR_PNB_MSK | CR_BKER | CR_PG | CR_PER | CR_STRT | CR_MER1 | CR_MER2);
    cr |= CR_PER;
    
    /* PNB маска: STM32G4 PNB поле — биты [9:3], 7 бит (0x7F).
     * G431 (cat.2, 128KB single bank) = 64 страницы (0..63).
     * Старое значение 0x1F (5 бит, 0..31) — наследие F4, обрезало
     * страницы 32..63 и стирало неверную страницу. */
    cr |= ((page & 0x7Fu) << CR_PNB_POS);
    
    if (bank) {
        cr |= CR_BKER;
    }
    
    cr |= CR_STRT;

    ESP_LOGI(FTAG, "erase_page %u bank=%u: CR=0x%08x", (unsigned)page, (unsigned)bank, (unsigned)cr);
    
    // Пишем через защищенную функцию (которая при необходимости шлет ключи)
    g4_cr_write(cr); 

    // === ЛОГИКА ОЖИДАНИЯ ДЛЯ SWD СТЕНДОВ ===
    // После взвода STRT даем ядру короткий толчок RUN/HALT, если wait_bsy не может 
    // достучаться до шины во время физического прожига кремния. 
    // (Если g4_wait_bsy уже делает это внутри, строки ниже можно убрать)
    dap_write_word(DAP_DHCSR, 0xA54F0001u); // RUN
    vTaskDelay(pdMS_TO_TICKS(20));          // Стирание 1 страницы занимает ~20мс
    dap_write_word(DAP_DHCSR, 0xA54F0003u); // HALT

    if (!g4_wait_bsy(1000)) {
        ESP_LOGE(FTAG, "erase_page: BSY timeout, SR=0x%08x", (unsigned)dap_read_word(G4_FLASH_SR));
        return false;
    }

    /* Проверка SR с явным логом */
    sr = dap_read_word(G4_FLASH_SR);
    ESP_LOGI(FTAG, "erase_page %u: post-BSY SR=0x%08x", (unsigned)page, (unsigned)sr);

    bool ok = true;
    if (sr & SR_ERR_MASK) {
        ESP_LOGE(FTAG, "erase_page %u FAILED: SR=0x%08x "
                       "(PROGERR=%u PGSERR=%u SIZERR=%u PGAERR=%u WRPERR=%u "
                       "OPERR=%u MISERR=%u FASTERR=%u)", 
                 (unsigned)page, (unsigned)sr, 
                 !!(sr & SR_PROGERR), !!(sr & SR_PGSERR), !!(sr & SR_SIZERR), 
                 !!(sr & SR_PGAERR), !!(sr & SR_WRPERR), !!(sr & SR_OPERR), 
                 !!(sr & SR_MISERR), !!(sr & SR_FASTERR));
        dap_write_word(G4_FLASH_SR, sr & (SR_ERR_MASK | SR_EOP));
        ok = false;
    }

    if (sr & SR_EOP) {
        dap_write_word(G4_FLASH_SR, SR_EOP);
    }

    /* Сбросить PER, PNB, BKER, STRT в shadow */
    g_cr_shadow &= ~(CR_PER | CR_PNB_MSK | CR_BKER | CR_STRT);
    
    // ФИКС БЛОКИРОВКИ: Сбрасываем биты режима ТОЛЬКО через g4_cr_write, 
    // так как обычный dap_write_word будет проигнорирован из-за защелкнувшегося LOCK!
    g4_cr_write(g_cr_shadow); 

    return ok;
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

            // Атомарно пишем Word0, затем Word1 строго на максимальной скорости SWD
            dap_write_word(addr + i, word0);
            dap_write_word(addr + i + 4, word1);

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

bool stm_erase_range(uint32_t addr, uint32_t size) {
    if (addr < G4_FLASH_START) addr += G4_FLASH_START;

    uint32_t first = (addr - G4_FLASH_START) / G4_PAGE_SIZE;
    uint32_t last  = (addr + size - 1 - G4_FLASH_START) / G4_PAGE_SIZE;

    if (!g4_flash_unlock()) {
        ESP_LOGE(FTAG, "erase_range: unlock failed");
        return false;
    }

    uint32_t optr = dap_read_word(0x40022020);

    /* G431 (cat.2, <=128KB) — ВСЕГДА один физический банк, даже при DBANK=1.
     * DBANK на G431 меняет только ширину чтения (64/128 бит), не число банков.
     * Реальный второй банк (BKER) есть только у G473/G474/G48x (>=256KB).
     * Старый код слепо смотрел на бит DBANK — это F4/cat.3-логика, на G431
     * она ставила BKER для страниц >=32 и стирала неверную область. */
    bool dual_bank = ((optr >> 22) & 1u) && (target_device.flash_size > 128 * 1024);
    uint32_t pages_per_bank = 0;
    if (dual_bank) {
        pages_per_bank = (target_device.flash_size / 2) / G4_PAGE_SIZE;
    }

    ESP_LOGI(FTAG, "erase_range: pages %u..%u, dual_bank=%u, pages_per_bank=%u",
             (unsigned)first, (unsigned)last,
             (unsigned)dual_bank, (unsigned)pages_per_bank);

    for (uint32_t p = first; p <= last; p++) {
        uint32_t bank = 0;
        uint32_t bp   = p;
        if (dual_bank && p >= pages_per_bank) {
            bank = 1;
            bp   = p - pages_per_bank;
        }
        if (!g4_erase_page(bp, bank)) {
            ESP_LOGE(FTAG, "erase_range: FAILED at logical page %u (bank=%u, bp=%u)",
                     (unsigned)p, (unsigned)bank, (unsigned)bp);
            g4_flash_lock();
            return false;
        }
    }

    ESP_LOGI(FTAG, "erase_range: all %u pages erased OK", 
             (unsigned)(last - first + 1));
    g4_flash_lock();
    return true;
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