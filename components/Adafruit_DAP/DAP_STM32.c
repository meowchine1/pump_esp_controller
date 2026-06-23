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

bool stm_verifyFlash(uint32_t addr, const uint8_t *data, uint32_t size) {
    uint8_t buf[4 * 1024];
    uint32_t offset = 0; // Вводим смещение, чтобы не сбивать указатель `data`

    // ФИКС АДРЕСАЦИИ: Если адрес пришел относительным (0), 
    // принудительно переводим его на физический старт флеш-памяти STM32G4
    if (addr < G4_FLASH_START) {
        addr += G4_FLASH_START;
    }

    /* После программирования Flash controller мог оставить sticky-FAULT в DP
     * (например, от последней write-транзакции или из-за режима PG).
     * Чистим перед чтением, иначе первый же read_block словит ACK=FAULT. */
    dap_clear_sticky();

    while (size) {
        uint32_t const count = (size > sizeof(buf)) ? sizeof(buf) : size;

        // Читаем блок по правильному физическому адресу флеша
        if (!dap_read_block(addr, buf, count)) {
            /* Одна повторная попытка после сброса sticky — частая ситуация
             * сразу после программирования, когда DP ещё не "остыл". */
            dap_clear_sticky();
            if (!dap_read_block(addr, buf, count)) {
                printf("stm_verifyFlash: SWD Read error at address 0x%08x\r\n", (unsigned)addr);
                return false;
            }
        }

        // ФИКС СРАВНЕНИЯ: Сравниваем считанный блок строго с текущим смещением прошивки
        if (memcmp(data + offset, buf, count) != 0) {
            printf("stm_verifyFlash: Data mismatch at address 0x%08x\r\n", (unsigned)addr);
            return false;
        }

        offset += count;
        addr += count;
        size -= count;
    }

    return true;
}

bool stm_programFlash(uint32_t addr, const uint8_t *buf, uint32_t count, bool do_verify) {
    // Для сквозной надежности приведем адрес к физическому началу прямо здесь,
    // чтобы обе подфункции работали с одной и той же явной координатой.
    if (addr < G4_FLASH_START) {
        addr += G4_FLASH_START;
    }

    if (!stm_programBlock(addr, buf, count)) {
        return false; /* ошибка записи — даже не пытаемся verify */
    }

    if (do_verify) {
        return stm_verifyFlash(addr, buf, count);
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