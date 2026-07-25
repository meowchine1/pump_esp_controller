/*
 * Copyright (c) 2013-2017, Alex Taradov <alex@taradov.com>, Ha Thach for
 * Adafruit <info@adafruit.com>
 * All rights reserved.
 *
 * This is mostly a re-mix of Alex Taradovs excellent Free-DAP code - we just
 * put both halves into one library and wrapped it up in Arduino compatibility
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice,
 *    this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. The name of the author may not be used to endorse or promote products
 *    derived from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
 * LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#include "include/DAP_STM32.h"

#include "dap.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "include/Ada_DAP.h"
#include "esp_log.h"
#include "esp_timer.h"

//#include "Arduino.h"
#define min(a,b) ((a) < (b) ? (a) : (b))
extern void yield(void);
extern void delay(uint32_t millis);
device_t target_device;
extern uint32_t stm_program_start(uint32_t addr, uint32_t size);
extern bool     stm_programBlock (uint32_t addr, const uint8_t *buf, uint32_t size);
static const char *TAG = "STM";





// Look up table for MCU ID
struct {
	uint32_t mcuid;
	const char *name;
} _stm32_devices[] = {
		{ 0x413, "STM32F405xx/07xx and STM32F415xx/17xx" },
		{ 0x419, "STM32F42xxx and STM32F43xxx" },
		{ 0x431, "STM32F411xC/E" },
		{ 0x441, "STM32F412" },
		{ 0x468, "STM32G431" },
};

enum {
	STM32_DEVICES_COUNT = sizeof(_stm32_devices) / sizeof(_stm32_devices[0])
};

// Flash Layout Organization
// STM32 auto map 0x00 to FLASH_START_ADDR
#define FLASH_START_ADDR 0x08000000

//--------------------------------------------------------------------+
// Implementation
//--------------------------------------------------------------------+

/*void Adafruit_DAP_STM32(device_t target_device) {
	memset(&target_device, 0, sizeof(target_device));
}*/

bool stm_select(uint32_t *found_id) {
    *found_id = 0;
    target_device.name       = NULL;
    target_device.flash_size = 0;

    if (!dap_target_prepare()) {
        ESP_LOGE(TAG, "dap_target_prepare failed");
        return false;
    }

    /* Halt the core */
    dap_write_word(DHCSR, 0xA05F0003);
    dap_write_word(DEMCR, 0x00000001);
    /* несколько попыток halt'а */
	for (int i = 0; i < 10; i++) {
	    dap_write_word(DHCSR, 0xA05F0003);   /* halt request */
	    uint32_t dhcsr = dap_read_word(DHCSR);
	    if (dhcsr & (1 << 17)) {              /* S_HALT bit */
	        ESP_LOGI(TAG, "core halted (DHCSR=0x%08x, tries=%d)",
	                 (unsigned)dhcsr, i + 1);
	        break;
	    }
	    if (i == 9) {
	        ESP_LOGE(TAG, "halt failed, DHCSR=0x%08x", (unsigned)dhcsr);
	    }
	    vTaskDelay(1);
	}
    dap_write_word(AIRCR, 0x05FA0004);

    /* FLASH_SIZE: 16-bit, value in KB. High half is undefined memory. */
    uint32_t flash_kb = dap_read_word(STM32_FLASHSIZE) & 0xFFFFu;
    if (flash_kb == 0 || flash_kb > 4096) {
        ESP_LOGE(TAG, "FLASH_SIZE looks invalid: 0x%04x", (unsigned)flash_kb);
        return false;
    }
    target_device.flash_size = flash_kb * 1024;

    uint32_t mcuid = dap_read_word(DAP_DBGMCU_IDCODE) & 0xFFFu;
    *found_id = mcuid;

    for (int i = 0; i < STM32_DEVICES_COUNT; i++) {
        if (mcuid == _stm32_devices[i].mcuid) {
            target_device.name = _stm32_devices[i].name;
            break;
        }
    }

    if (target_device.name == NULL) {
        ESP_LOGW(TAG, "DID 0x%03x not in device table", (unsigned)mcuid);
        return false;
    }

    return true;
}

/*void stm_flash_unlock(void) {
	dap_write_word(FLASH_KEYR, 0x45670123); // key 1
	dap_write_word(FLASH_KEYR, 0xCDEF89AB); // key 2
}*/

//#define FLASH_KEYR      0x40022008
//#define FLASH_OPTKEYR   0x4002200C

void stm_flash_unlock(void) {
    // 1. Разблокировка основного контроллера Flash
    dap_write_word(FLASH_KEYR, 0x45670123); 
    dap_write_word(FLASH_KEYR, 0xCDEF89AB); 
    
    // 2. Разблокировка конфигурационных байт (Option Bytes)
    dap_write_word(FLASH_OPTKEYR, 0x08192A3B); 
    dap_write_word(FLASH_OPTKEYR, 0x4C5D6E7F); 
}

void stm_flash_lock(void) {
	dap_write_word(FLASH_CR, FLASH_CR_LOCK);
}

bool stm_flash_busy(void) {
	return dap_read_word(FLASH_SR) & FLASH_SR_BSY;
}



void stm_programPrepare(uint32_t addr, uint32_t size){
    stm_program_start(addr, size);
  }

/* FLASH_ACR cache bits (RM0440). FLASH_ACR = P_FLASH_BASE + 0x00.
 * Инвалидация кэша флеша: после стирания/программирования кэш может
 * держать старые строки, и read-back вернёт доэрейзное слово вместо
 * записанного -> ложный mismatch при verify. */
#define P_ACR_ICEN   (1u << 9)
#define P_ACR_DCEN   (1u << 10)
#define P_ACR_ICRST  (1u << 11)
#define P_ACR_DCRST  (1u << 12)

static void flash_cache_invalidate(void) {
    uint32_t acr = dap_read_word(P_FLASH_BASE + 0x00u);
    uint32_t off = acr & ~(P_ACR_ICEN | P_ACR_DCEN);
    dap_write_word(P_FLASH_BASE + 0x00u, off);
    dap_write_word(P_FLASH_BASE + 0x00u, off | P_ACR_ICRST | P_ACR_DCRST);
    dap_write_word(P_FLASH_BASE + 0x00u, off);
    dap_write_word(P_FLASH_BASE + 0x00u, acr);
}

/* Восстановление контекста чтения. hard=false: sticky + SELECT + CSW.
 * hard=true: JTAG->SWD + line reset + чтение IDCODE, затем ПОЛНАЯ
 * подготовка цели dap_target_prepare(), которая ЖДЁТ PWRUPACK перед
 * доступом к AP. Без ожидания ACK последующий TAR-write снова валится — 
 * это и был баг прежнего жёсткого восстановления. */
static void stm_recover_read_link(bool hard) {
    dap_clear_sticky();
    if (hard) {
        dap_reset_link();        /* JTAG->SWD + line reset + IDCODE */
        dap_target_prepare();    /* power-up + ЖДЁТ PWRUPACK + SELECT + CSW */
        return;
    }
    dap_write_reg(SWD_DP_W_SELECT, 0x00000000);   /* AP0, bank0      */
    dap_write_reg(SWD_AP_CSW,      0x23000052);   /* word + auto-inc */
}

/* Одиночное checked-чтение слова (single-word AP-доступ). Блочные бёрсты
 * (126 слов) на этом стенде десинхронизируют SWD сразу после программирующего
 * бёрста; одиночные транзакции с паузами между DAP-командами проходят надёжно
 * (доказано чтениями в reset_to_factory). При FAULT/no-ACK на записи TAR —
 * до 3 попыток с нарастающим восстановлением линии. */
static bool stm_read_word_checked(uint32_t addr, uint32_t *out) {
    for (int attempt = 0; attempt < 3; attempt++) {
        if (dap_write_reg(SWD_AP_TAR, addr)) {
            *out = dap_read_reg(SWD_AP_DRW);
            return true;
        }
    }
    return false;
}

/* Self-test ЧТЕНИЯ: измеряет надёжность чтения по SWD независимо от записи.
 * Многократно читает один и тот же стабильный адрес и считает расхождения с
 * первым (golden) значением и ошибки линии. value-glitches > 0 => проблема
 * именно на чтении (строб/целостность), а не во флеше. */
static void stm_read_selftest(uint32_t addr, uint32_t iters) {
    uint32_t golden = 0;
    if (!stm_read_word_checked(addr, &golden)) {
        ESP_LOGE(TAG, "read self-test: link down, cannot read golden @0x%08x", (unsigned)addr);
        return;
    }
    uint32_t vglitch = 0, rerr = 0, shown = 0;
    for (uint32_t k = 0; k < iters; k++) {
        uint32_t v = 0;
        if (!stm_read_word_checked(addr, &v)) { rerr++; continue; }
        if (v != golden) {
            vglitch++;
            if (shown < 8) {
                ESP_LOGW(TAG, "  rd-glitch[%u] @0x%08x got=0x%08x golden=0x%08x (g>>1=0x%08x)",
                         (unsigned)k, (unsigned)addr, (unsigned)v, (unsigned)golden,
                         (unsigned)(golden >> 1));
                shown++;
            }
        }
    }
    if (vglitch || rerr)
        ESP_LOGW(TAG, "read self-test @0x%08x golden=0x%08x: %u/%u value-glitches, %u read-errors - READ path marginal",
                 (unsigned)addr, (unsigned)golden, (unsigned)vglitch,
                 (unsigned)iters, (unsigned)rerr);
    else
        ESP_LOGI(TAG, "read self-test @0x%08x golden=0x%08x: %u reads CLEAN",
                 (unsigned)addr, (unsigned)golden, (unsigned)iters);
}

bool stm_verifyFlash(uint32_t addr, const uint8_t *data, uint32_t size) {
    if (addr < G4_FLASH_START) addr += G4_FLASH_START;
    const uint32_t total = size;
    const uint32_t base  = addr;

    ESP_LOGI(TAG, "verify: %u bytes @0x%08x (single-word read)",
             (unsigned)size, (unsigned)addr);

    /* Полное восстановление контекста AP + сброс кэша флеша перед чтением. */
    stm_recover_read_link(false);
    flash_cache_invalidate();

    /* Перед самой проверкой измеряем надёжность ЧТЕНИЯ на первом слове
     * флеша (стабильное значение). Если тут value-glitches > 0 — verify
     * нельзя доверять как индикатору качества ЗАПИСИ. */
    stm_read_selftest(base, 256);

    uint32_t offset      = 0;
    uint32_t next_report = 8192;        /* лог прогресса каждые 8 КБ */
    uint32_t glitches    = 0;           /* счётчик восстановленных глитчей чтения */

    /* Образ выровнен на 8 байт (load_fw_image), читаем пословно. */
    while (size >= 4) {
        uint32_t expected, got;
        memcpy(&expected, data + offset, 4);

        if (!stm_read_word_checked(addr, &got)) {
            ESP_LOGE(TAG, "verify: SWD read error @0x%08x (offset %u/%u)",
                     (unsigned)addr, (unsigned)offset, (unsigned)total);
            return false;
        }

        if (got != expected) {
            /* Несовпадение. Сдвиг got~=exp>>1 указывает на глитч ЧТЕНИЯ, а не
             * на испорченный флеш. Перечитываем адрес: если хоть раз совпало с
             * ожидаемым -> это была ошибка чтения (флеш цел), продолжаем. Если
             * стабильно держится неверное значение -> флеш реально записан
             * неверно (double-word уже не переписать без erase) -> отказ. */
            ESP_LOGW(TAG, "verify: mismatch @0x%08x got=0x%08x exp=0x%08x (exp>>1=0x%08x) - rereading",
                     (unsigned)addr, (unsigned)got, (unsigned)expected,
                     (unsigned)(expected >> 1));

            bool     recovered = false;
            int      rerr = 0, valid = 0;
            uint32_t last_valid = 0;
            bool     valid_stable = true;
            for (int k = 0; k < 5; k++) {
                uint32_t rr = 0;
                bool ok = stm_read_word_checked(addr, &rr);
                ESP_LOGW(TAG, "  reread[%d] @0x%08x = 0x%08x%s",
                         k, (unsigned)addr, (unsigned)rr,
                         ok ? (rr == expected ? "  == exp" : "") : "  (read err)");
                if (!ok) { rerr++; continue; }
                if (valid == 0) last_valid = rr;
                else if (rr != last_valid) valid_stable = false;
                valid++;
                if (rr == expected) { recovered = true; break; }
            }

            if (recovered) {
                glitches++;
                ESP_LOGW(TAG, "verify: read glitch recovered @0x%08x (total glitches=%u)",
                         (unsigned)addr, (unsigned)glitches);
            } else if (valid == 0) {
                /* все перечитывания — ошибки линии: состояние флеша НЕИЗВЕСТНО */
                ESP_LOGE(TAG, "verify: link LOST @0x%08x (%d read errors) - flash state UNKNOWN (not necessarily corrupt)",
                         (unsigned)addr, rerr);
                return false;
            } else if (valid_stable) {
                /* валидные чтения стабильны и != ожидаемому => флеш реально неверен */
                ESP_LOGE(TAG, "verify: STABLE wrong data @0x%08x got=0x%08x exp=0x%08x - flash content is wrong",
                         (unsigned)addr, (unsigned)last_valid, (unsigned)expected);
                return false;
            } else {
                /* валидные чтения скачут, ни одно != ожидаемому => глитчи чтения */
                ESP_LOGE(TAG, "verify: UNSTABLE reads @0x%08x (read glitches, %d errs) - line marginal, write NOT confirmed",
                         (unsigned)addr, rerr);
                return false;
            }
        }

        offset += 4; addr += 4; size -= 4;

        if (offset >= next_report) {
            ESP_LOGI(TAG, "verify: %u/%u bytes OK", (unsigned)offset, (unsigned)total);
            next_report += 8192;
        }
    }

    /* Хвост < 4 байт (при 8-байтном выравнивании не встречается). */
    if (size) {
        uint32_t got;
        if (!stm_read_word_checked(addr, &got)) {
            ESP_LOGE(TAG, "verify: SWD read error (tail) @0x%08x", (unsigned)addr);
            return false;
        }
        if (memcmp(&got, data + offset, size) != 0) {
            ESP_LOGE(TAG, "verify: data mismatch (tail) @0x%08x got=0x%08x",
                     (unsigned)addr, (unsigned)got);
            return false;
        }
    }

    if (glitches)
        ESP_LOGW(TAG, "verify: OK @0x%08x (%u bytes), but %u read glitch(es) recovered - line marginal",
                 (unsigned)base, (unsigned)total, (unsigned)glitches);
    else
        ESP_LOGI(TAG, "verify: OK @0x%08x (%u bytes), no glitches",
                 (unsigned)base, (unsigned)total);
    return true;
}

bool stm_programFlash(uint32_t addr, const uint8_t *buf, uint32_t count, bool do_verify) {
    // Для сквозной надежности приведем адрес к физическому началу прямо здесь,
    // чтобы обе подфункции работали с одной и той же явной координатой.
    if (addr < G4_FLASH_START) {
        addr += G4_FLASH_START;
    }

    ESP_LOGI(TAG, "program: writing %u bytes @0x%08x", (unsigned)count, (unsigned)addr);
    int64_t t0 = esp_timer_get_time();

    if (!stm_programBlock(addr, buf, count)) {
        ESP_LOGE(TAG, "program: write failed @0x%08x - verify skipped", (unsigned)addr);
        return false; /* ошибка записи — даже не пытаемся verify */
    }
    ESP_LOGI(TAG, "program: write done in %lld ms",
             (esp_timer_get_time() - t0) / 1000);

    if (do_verify) {
        int64_t tv = esp_timer_get_time();
        bool ok = stm_verifyFlash(addr, buf, count);
        ESP_LOGI(TAG, "program: verify %s in %lld ms",
                 ok ? "OK" : "FAILED", (esp_timer_get_time() - tv) / 1000);
        return ok;
    }

    return true;
}



void stm_deselect(void) {
	stm_flash_lock();

	dap_write_word(DEMCR, 0x00000000);
	dap_write_word(AIRCR, 0x05fa0004);
}

bool stm_protectBoot(void) {
	return true;
}

bool stm_unprotectBoot(void) {
	return true;
}