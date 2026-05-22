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
#include "include/Ada_DAP.h"
#include "include/DAP_STM32.h"
static inline uint32_t millis(void) {
    return (uint32_t)(esp_timer_get_time() / 1000);
}
extern device_t target_device;

/* ------------------------------------------------------------------ */
/*  Register definitions (STM32G4 RM0440)                              */
/* ------------------------------------------------------------------ */
#define G4_FLASH_BASE   0x40022000UL
#define G4_FLASH_KEYR   (G4_FLASH_BASE + 0x08)
#define G4_FLASH_SR     (G4_FLASH_BASE + 0x10)
#define G4_FLASH_CR     (G4_FLASH_BASE + 0x14)

/* FLASH_CR */
#define CR_PG           (1u << 0)
#define CR_PER          (1u << 1)
#define CR_MER1         (1u << 2)
#define CR_PNB_POS      3
#define CR_PNB_MSK      (0xFFu << CR_PNB_POS)   /* PNB[10:3] */
#define CR_BKER         (1u << 11)
#define CR_MER2         (1u << 15)
#define CR_STRT         (1u << 16)
#define CR_LOCK         (1u << 31)

/* FLASH_SR */
#define SR_EOP          (1u << 0)
#define SR_OPERR        (1u << 1)
#define SR_PROGERR      (1u << 3)
#define SR_WRPERR       (1u << 4)
#define SR_PGAERR       (1u << 5)
#define SR_SIZERR       (1u << 6)
#define SR_PGSERR       (1u << 7)
#define SR_MISERR       (1u << 8)
#define SR_FASTERR      (1u << 9)
#define SR_RDERR        (1u << 14)
#define SR_OPTVERR      (1u << 15)
#define SR_BSY          (1u << 16)
#define SR_ERR_MASK     (SR_OPERR | SR_PROGERR | SR_WRPERR | SR_PGAERR | \
                         SR_SIZERR | SR_PGSERR | SR_MISERR | SR_FASTERR | \
                         SR_RDERR)

#define G4_FLASH_START  0x08000000UL
#define G4_PAGE_SIZE    0x800UL              /* 2 KB */
#define FLASH_KEY1      0x45670123UL
#define FLASH_KEY2      0xCDEF89ABUL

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
/*  Erase one page                                                     */
/* ------------------------------------------------------------------ */
/* `page` is index inside the bank; `bank` = 0 (bank1) or 1 (bank2). */
static bool g4_erase_page(uint32_t page, uint32_t bank) {
    if (!g4_wait_bsy(100)) return false;

    uint32_t cr = g_cr_shadow;
    cr &= ~(CR_PNB_MSK | CR_BKER | CR_PG | CR_PER | CR_STRT |
            CR_MER1 | CR_MER2);
    cr |= CR_PER;
    cr |= (page & 0xFF) << CR_PNB_POS;
    if (bank) cr |= CR_BKER;
    g4_cr_write(cr);

    /* start */
    g4_cr_write(cr | CR_STRT);

    if (!g4_wait_bsy(1000)) {
        printf("page erase timeout (page=%u bank=%u)\r\n",
               (unsigned)page, (unsigned)bank);
        return false;
    }

    bool ok = g4_check_sr();

    /* leave PER off for next op */
    g4_cr_write(g_cr_shadow & ~CR_PER);
    return ok;
}

/* ------------------------------------------------------------------ */
/*  Erase range [addr, addr+size)  —  page-granular                    */
/* ------------------------------------------------------------------ */
bool stm_erase_range(uint32_t addr, uint32_t size) {
    if (addr < G4_FLASH_START) addr += G4_FLASH_START;      /* tolerate 0-based */

    uint32_t first = (addr - G4_FLASH_START) / G4_PAGE_SIZE;
    uint32_t last  = (addr + size - 1 - G4_FLASH_START) / G4_PAGE_SIZE;

    if (!g4_flash_unlock()) return false;

    /* Dual-bank only for parts with >= 256 KB total flash that actually
     * have DBANK enabled. For G431 (128 KB) this branch is never taken. */
    uint32_t pages_per_bank = 0;
    uint32_t optr = dap_read_word(0x40022020);
	bool dual_bank = (optr >> 22) & 1u;        /* DBANK */
	if (dual_bank)
	    pages_per_bank = (target_device.flash_size / 2) / G4_PAGE_SIZE;
    
    if (dual_bank) {
        pages_per_bank = target_device.flash_size / 2 / G4_PAGE_SIZE;
    }

    for (uint32_t p = first; p <= last; p++) {
        uint32_t bank = 0;
        uint32_t bp   = p;
        if (dual_bank && p >= pages_per_bank) {
            bank = 1;
            bp   = p - pages_per_bank;
        }
        if (!g4_erase_page(bp, bank)) {
            g4_flash_lock();
            return false;
        }
    }

    g4_flash_lock();
    return true;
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

    if (addr & 0x7u) {
        printf("stm_programBlock: addr 0x%08x not 8-byte aligned\r\n",
               (unsigned)addr);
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
        /* Enter programming mode.  From here every pair of 32-bit writes
         * into flash area programs one 64-bit word.  The flash controller
         * asserts WAIT on the AHB while BSY; DAP retries automatically. */
        g4_cr_write((g_cr_shadow & ~(CR_PER | CR_STRT |
                                      CR_MER1 | CR_MER2)) | CR_PG);

        ok = dap_write_block(addr, buf, padded);

        if (ok) ok = g4_wait_bsy(2000);
        if (ok) ok = g4_check_sr();

        /* leave PG off */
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
    stm_erase_range(addr, size);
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


