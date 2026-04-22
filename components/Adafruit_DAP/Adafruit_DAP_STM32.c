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

#include "Adafruit_DAP.h"
#include "Adafruit_DAP_STM32.h"

//#include "stm32g4_flash.h"
#include "dap.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

//#include "Arduino.h"
#define min(a,b) ((a) < (b) ? (a) : (b))
extern void yield(void);
extern void delay(uint32_t millis);
device_t target_device;

//--------------------------------------------------------------------+
// MACRO TYPEDEF CONSTANT ENUM DECLARATION
//--------------------------------------------------------------------+
#define DHCSR 0xe000edf0
#define DEMCR 0xe000edfc
#define AIRCR 0xe000ed0c

#define DAP_DBGMCU_IDCODE 0xE0042000
//#define STM32_FLASHSIZE 0x1FFF7A22
#define STM32_FLASHSIZE 0x1FFF75E0UL


// defined in the stm32g431xx.h
#define PERIPH_BASE           (0x40000000UL) /*!< Peripheral base address */
#define AHB1PERIPH_BASE       (PERIPH_BASE + 0x00020000UL)

#define FLASH_R_BASE          (AHB1PERIPH_BASE + 0x2000UL)

/* from black magic probe
    static const uint32_t stm32l4_flash_regs_map[FLASH_REGS_COUNT] = {
	STM32L4_FPEC_BASE + 0x08U, // KEYR
	STM32L4_FPEC_BASE + 0x0cU, // OPTKEYR
	STM32L4_FPEC_BASE + 0x10U, // SR
	STM32L4_FPEC_BASE + 0x14U, // CR
	STM32L4_FPEC_BASE + 0x20U, // OPTR
	STM32L4_FLASH_SIZE_REG,    // FLASHSIZE
};*/

// Flash Interface Registers
//#define FLASH_R_BASE 0x40023C00UL
//#define FLASH_ACR (FLASH_R_BASE + 0x00)
#define FLASH_KEYR (FLASH_R_BASE + 0x08) //0x04)
#define FLASH_OPTKEYR (FLASH_R_BASE + 0x0C) //0x08)
#define FLASH_SR (FLASH_R_BASE + 0x10) //0x0C)
#define FLASH_CR (FLASH_R_BASE + 0x14) //0x10)
//#define FLASH_OPTCR (FLASH_R_BASE + 0x14)
//#define FLASH_OPTCR1 (FLASH_R_BASE + 0x18)


//--------------------------------------------------------------------------------------------------------------------------------------

/*******************  Bits definition for FLASH_SR register  ******************/
#define FLASH_SR_EOP_Pos                  (0U)
#define FLASH_SR_EOP_Msk                  (0x1UL << FLASH_SR_EOP_Pos)          /*!< 0x00000001 */
#define FLASH_SR_EOP                      FLASH_SR_EOP_Msk
#define FLASH_SR_OPERR_Pos                (1U)
#define FLASH_SR_OPERR_Msk                (0x1UL << FLASH_SR_OPERR_Pos)        /*!< 0x00000002 */
#define FLASH_SR_OPERR                    FLASH_SR_OPERR_Msk
#define FLASH_SR_PROGERR_Pos              (3U)
#define FLASH_SR_PROGERR_Msk              (0x1UL << FLASH_SR_PROGERR_Pos)      /*!< 0x00000008 */
#define FLASH_SR_PROGERR                  FLASH_SR_PROGERR_Msk
#define FLASH_SR_WRPERR_Pos               (4U)
#define FLASH_SR_WRPERR_Msk               (0x1UL << FLASH_SR_WRPERR_Pos)       /*!< 0x00000010 */
#define FLASH_SR_WRPERR                   FLASH_SR_WRPERR_Msk
#define FLASH_SR_PGAERR_Pos               (5U)
#define FLASH_SR_PGAERR_Msk               (0x1UL << FLASH_SR_PGAERR_Pos)       /*!< 0x00000020 */
#define FLASH_SR_PGAERR                   FLASH_SR_PGAERR_Msk
#define FLASH_SR_SIZERR_Pos               (6U)
#define FLASH_SR_SIZERR_Msk               (0x1UL << FLASH_SR_SIZERR_Pos)       /*!< 0x00000040 */
#define FLASH_SR_SIZERR                   FLASH_SR_SIZERR_Msk
#define FLASH_SR_PGSERR_Pos               (7U)
#define FLASH_SR_PGSERR_Msk               (0x1UL << FLASH_SR_PGSERR_Pos)       /*!< 0x00000080 */
#define FLASH_SR_PGSERR                   FLASH_SR_PGSERR_Msk
#define FLASH_SR_MISERR_Pos               (8U)
#define FLASH_SR_MISERR_Msk               (0x1UL << FLASH_SR_MISERR_Pos)       /*!< 0x00000100 */
#define FLASH_SR_MISERR                   FLASH_SR_MISERR_Msk
#define FLASH_SR_FASTERR_Pos              (9U)
#define FLASH_SR_FASTERR_Msk              (0x1UL << FLASH_SR_FASTERR_Pos)      /*!< 0x00000200 */
#define FLASH_SR_FASTERR                  FLASH_SR_FASTERR_Msk
#define FLASH_SR_RDERR_Pos                (14U)
#define FLASH_SR_RDERR_Msk                (0x1UL << FLASH_SR_RDERR_Pos)        /*!< 0x00004000 */
#define FLASH_SR_RDERR                    FLASH_SR_RDERR_Msk
#define FLASH_SR_OPTVERR_Pos              (15U)
#define FLASH_SR_OPTVERR_Msk              (0x1UL << FLASH_SR_OPTVERR_Pos)      /*!< 0x00008000 */
#define FLASH_SR_OPTVERR                  FLASH_SR_OPTVERR_Msk
#define FLASH_SR_BSY_Pos                  (16U)
#define FLASH_SR_BSY_Msk                  (0x1UL << FLASH_SR_BSY_Pos)          /*!< 0x00010000 */
#define FLASH_SR_BSY                      FLASH_SR_BSY_Msk

/*******************  Bits definition for FLASH_CR register  ******************/
#define FLASH_CR_PG_Pos                   (0U)
#define FLASH_CR_PG_Msk                   (0x1UL << FLASH_CR_PG_Pos)           /*!< 0x00000001 */
#define FLASH_CR_PG                       FLASH_CR_PG_Msk
#define FLASH_CR_PER_Pos                  (1U)
#define FLASH_CR_PER_Msk                  (0x1UL << FLASH_CR_PER_Pos)          /*!< 0x00000002 */
#define FLASH_CR_PER                      FLASH_CR_PER_Msk
#define FLASH_CR_MER1_Pos                 (2U)
#define FLASH_CR_MER1_Msk                 (0x1UL << FLASH_CR_MER1_Pos)         /*!< 0x00000004 */
#define FLASH_CR_MER1                     FLASH_CR_MER1_Msk
#define FLASH_CR_PNB_Pos                  (3U)
#define FLASH_CR_PNB_Msk                  (0x3FUL << FLASH_CR_PNB_Pos)         /*!< 0x000001F8 */
#define FLASH_CR_PNB                      FLASH_CR_PNB_Msk
#define FLASH_CR_STRT_Pos                 (16U)
#define FLASH_CR_STRT_Msk                 (0x1UL << FLASH_CR_STRT_Pos)         /*!< 0x00010000 */
#define FLASH_CR_STRT                     FLASH_CR_STRT_Msk
#define FLASH_CR_OPTSTRT_Pos              (17U)
#define FLASH_CR_OPTSTRT_Msk              (0x1UL << FLASH_CR_OPTSTRT_Pos)      /*!< 0x00020000 */
#define FLASH_CR_OPTSTRT                  FLASH_CR_OPTSTRT_Msk
#define FLASH_CR_FSTPG_Pos                (18U)
#define FLASH_CR_FSTPG_Msk                (0x1UL << FLASH_CR_FSTPG_Pos)        /*!< 0x00040000 */
#define FLASH_CR_FSTPG                    FLASH_CR_FSTPG_Msk
#define FLASH_CR_EOPIE_Pos                (24U)
#define FLASH_CR_EOPIE_Msk                (0x1UL << FLASH_CR_EOPIE_Pos)        /*!< 0x01000000 */
#define FLASH_CR_EOPIE                    FLASH_CR_EOPIE_Msk
#define FLASH_CR_ERRIE_Pos                (25U)
#define FLASH_CR_ERRIE_Msk                (0x1UL << FLASH_CR_ERRIE_Pos)        /*!< 0x02000000 */
#define FLASH_CR_ERRIE                    FLASH_CR_ERRIE_Msk
#define FLASH_CR_RDERRIE_Pos              (26U)
#define FLASH_CR_RDERRIE_Msk              (0x1UL << FLASH_CR_RDERRIE_Pos)      /*!< 0x04000000 */
#define FLASH_CR_RDERRIE                  FLASH_CR_RDERRIE_Msk
#define FLASH_CR_OBL_LAUNCH_Pos           (27U)
#define FLASH_CR_OBL_LAUNCH_Msk           (0x1UL << FLASH_CR_OBL_LAUNCH_Pos)   /*!< 0x08000000 */
#define FLASH_CR_OBL_LAUNCH               FLASH_CR_OBL_LAUNCH_Msk
#define FLASH_CR_SEC_PROT1_Pos            (28U)
#define FLASH_CR_SEC_PROT1_Msk            (0x1UL << FLASH_CR_SEC_PROT1_Pos)    /*!< 0x10000000 */
#define FLASH_CR_SEC_PROT1                FLASH_CR_SEC_PROT1_Msk
#define FLASH_CR_OPTLOCK_Pos              (30U)
#define FLASH_CR_OPTLOCK_Msk              (0x1UL << FLASH_CR_OPTLOCK_Pos)      /*!< 0x40000000 */
#define FLASH_CR_OPTLOCK                  FLASH_CR_OPTLOCK_Msk
#define FLASH_CR_LOCK_Pos                 (31U)
#define FLASH_CR_LOCK_Msk                 (0x1UL << FLASH_CR_LOCK_Pos)         /*!< 0x80000000 */
#define FLASH_CR_LOCK                     FLASH_CR_LOCK_Msk

#define FLASH_CR_MER2			(1 << 15)
#define FLASH_CR_START			(1 << 16)

//--------------------------------------------------------------------------------------------------------------------------------------




///*******************  Bits definition for FLASH_SR register  ******************/
//#define FLASH_SR_EOP_Pos (0U)
//#define FLASH_SR_EOP_Msk (0x1UL << FLASH_SR_EOP_Pos) /*!< 0x00000001 */
//#define FLASH_SR_EOP FLASH_SR_EOP_Msk
//#define FLASH_SR_SOP_Pos (1U)
//#define FLASH_SR_SOP_Msk (0x1UL << FLASH_SR_SOP_Pos) /*!< 0x00000002 */
//#define FLASH_SR_SOP FLASH_SR_SOP_Msk
//#define FLASH_SR_WRPERR_Pos (4U)
//#define FLASH_SR_WRPERR_Msk (0x1UL << FLASH_SR_WRPERR_Pos) /*!< 0x00000010 */
//#define FLASH_SR_WRPERR FLASH_SR_WRPERR_Msk
//#define FLASH_SR_PGAERR_Pos (5U)
//#define FLASH_SR_PGAERR_Msk (0x1UL << FLASH_SR_PGAERR_Pos) /*!< 0x00000020 */
//#define FLASH_SR_PGAERR FLASH_SR_PGAERR_Msk
//#define FLASH_SR_PGPERR_Pos (6U)
//#define FLASH_SR_PGPERR_Msk (0x1UL << FLASH_SR_PGPERR_Pos) /*!< 0x00000040 */
//#define FLASH_SR_PGPERR FLASH_SR_PGPERR_Msk
//#define FLASH_SR_PGSERR_Pos (7U)
//#define FLASH_SR_PGSERR_Msk (0x1UL << FLASH_SR_PGSERR_Pos) /*!< 0x00000080 */
//#define FLASH_SR_PGSERR FLASH_SR_PGSERR_Msk
//#define FLASH_SR_BSY_Pos (16U)
//#define FLASH_SR_BSY_Msk (0x1UL << FLASH_SR_BSY_Pos) /*!< 0x00010000 */
//#define FLASH_SR_BSY FLASH_SR_BSY_Msk
//
///*******************  Bits definition for FLASH_CR register  ******************/
//#define FLASH_CR_PG_Pos (0U)
//#define FLASH_CR_PG_Msk (0x1UL << FLASH_CR_PG_Pos) /*!< 0x00000001 */
//#define FLASH_CR_PG FLASH_CR_PG_Msk
//#define FLASH_CR_SER_Pos (1U)
//#define FLASH_CR_SER_Msk (0x1UL << FLASH_CR_SER_Pos) /*!< 0x00000002 */
//#define FLASH_CR_SER FLASH_CR_SER_Msk
//#define FLASH_CR_MER_Pos (2U)
//#define FLASH_CR_MER_Msk (0x1UL << FLASH_CR_MER_Pos) /*!< 0x00000004 */
//#define FLASH_CR_MER FLASH_CR_MER_Msk
//#define FLASH_CR_SNB_Pos (3U)
//#define FLASH_CR_SNB_Msk (0x1FUL << FLASH_CR_SNB_Pos) /*!< 0x000000F8 */
//#define FLASH_CR_SNB FLASH_CR_SNB_Msk
//#define FLASH_CR_SNB_0 (0x01UL << FLASH_CR_SNB_Pos) /*!< 0x00000008 */
//#define FLASH_CR_SNB_1 (0x02UL << FLASH_CR_SNB_Pos) /*!< 0x00000010 */
//#define FLASH_CR_SNB_2 (0x04UL << FLASH_CR_SNB_Pos) /*!< 0x00000020 */
//#define FLASH_CR_SNB_3 (0x08UL << FLASH_CR_SNB_Pos) /*!< 0x00000040 */
//#define FLASH_CR_SNB_4 (0x10UL << FLASH_CR_SNB_Pos) /*!< 0x00000080 */
//#define FLASH_CR_PSIZE_Pos (8U)
//#define FLASH_CR_PSIZE_Msk (0x3UL << FLASH_CR_PSIZE_Pos) /*!< 0x00000300 */
//#define FLASH_CR_PSIZE FLASH_CR_PSIZE_Msk
//#define FLASH_CR_PSIZE_0 (0x1UL << FLASH_CR_PSIZE_Pos) /*!< 0x00000100 */
//#define FLASH_CR_PSIZE_1 (0x2UL << FLASH_CR_PSIZE_Pos) /*!< 0x00000200 */
//#define FLASH_CR_STRT_Pos (16U)
//#define FLASH_CR_STRT_Msk (0x1UL << FLASH_CR_STRT_Pos) /*!< 0x00010000 */
//#define FLASH_CR_STRT FLASH_CR_STRT_Msk
//#define FLASH_CR_EOPIE_Pos (24U)
//#define FLASH_CR_EOPIE_Msk (0x1UL << FLASH_CR_EOPIE_Pos) /*!< 0x01000000 */
//#define FLASH_CR_EOPIE FLASH_CR_EOPIE_Msk
//#define FLASH_CR_LOCK_Pos (31U)
//#define FLASH_CR_LOCK_Msk (0x1UL << FLASH_CR_LOCK_Pos) /*!< 0x80000000 */
//#define FLASH_CR_LOCK FLASH_CR_LOCK_Msk

//#define FLASH_CR_PSIZE_WORD (2UL << FLASH_CR_PSIZE_Pos)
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

void Adafruit_DAP_STM32(device_t target_device) {
	memset(&target_device, 0, sizeof(target_device));
}

bool stm_select(uint32_t *found_id) {
	uint32_t mcuid;

	dap_target_prepare();

	// Stop the core
	dap_write_word(DHCSR, 0xa05f0003);
	dap_write_word(DEMCR, 0x00000001);
	dap_write_word(AIRCR, 0x05fa0004);

	target_device.flash_size = (dap_read_word(STM32_FLASHSIZE) >> 16) * 1024;

	*found_id = mcuid = (dap_read_word(DAP_DBGMCU_IDCODE) & 0xFFFUL);
	for (int i = 0; i < STM32_DEVICES_COUNT; i++) {
		if (mcuid == _stm32_devices[i].mcuid) {
			target_device.name = _stm32_devices[i].name;
			break;
		}
	}

	if (target_device.name == NULL)
		return false;

	return true;
}

void stm_flash_unlock(void) {
	dap_write_word(FLASH_KEYR, 0x45670123); // key 1
	dap_write_word(FLASH_KEYR, 0xCDEF89AB); // key 2
}

void stm_flash_lock(void) {
	dap_write_word(FLASH_CR, FLASH_CR_LOCK);
}

bool stm_flash_busy(void) {
	return dap_read_word(FLASH_SR) & FLASH_SR_BSY;
}

void stm_erase(void) {
	stm_flash_unlock();

	while (stm_flash_busy()){
		yield();
	}

	// Mass erase with FLASH_VOLTAGE_RANGE_3 (32-bit operation)
	// Set MER bit ( and MER1 if STM32F42xxx and STM32F43xxx)
	// Set STRT bit
//	dap_write_word(FLASH_CR, FLASH_CR_MER | FLASH_CR_STRT | FLASH_CR_PSIZE_WORD);


//	FLASH_CR |= FLASH_CR_MER1 | FLASH_CR_MER2;
	dap_write_word(FLASH_CR, FLASH_CR_MER1 | FLASH_CR_MER2);
//	FLASH_CR |= FLASH_CR_START;
	dap_write_word(FLASH_CR, FLASH_CR_START);

	while (stm_flash_busy()){
		yield();
	}

//	FLASH_CR &= ~FLASH_CR_MER1 & ~FLASH_CR_MER2;
	dap_write_word(FLASH_CR, ~FLASH_CR_MER1 & ~FLASH_CR_MER2);


//	 Mass erase take ~8-9 seconds
	while (stm_flash_busy()){
		delay(100);
	}

	stm_flash_lock();
}

void stm_programPrepare(uint32_t addr, uint32_t size){
    stm_program_start(addr, size);
  }

uint32_t stm_program_start(uint32_t addr, uint32_t size) {
	if (addr >= FLASH_START_ADDR) {
		addr -= FLASH_START_ADDR;
	}

	// in unit of KBs
	const uint32_t flash_sectors[] = {
	// Bank 0 : sector 0-3 : 16 KB, sector 4: 64 KB, sector 5-11: 128 KB
			16, 16, 16, 16, 64, 128, 128, 128, 128, 128, 128, 128,
	// Bank 1 : sector 0-3 : 16 KB, sector 4: 64 KB, sector 5-11: 128 KB
			16, 16, 16, 16, 64, 128, 128, 128, 128, 128, 128, 128,
			0 };
	const uint32_t sector_count = sizeof(flash_sectors)
			/ sizeof(flash_sectors[0]);
	uint32_t sec_start = 0;
	uint32_t sec_end = 0;
	uint32_t tempaddr = 0;

	for (uint32_t i = 0; i < sector_count; i++) {
		if (tempaddr <= addr) {
			sec_start = i;
		}

		if ((addr + size) <= tempaddr) {
			sec_end = i - 1;
			break;
		}

		tempaddr += flash_sectors[i] * 1024;
	}

	stm_flash_unlock();

	for (uint32_t i = sec_start; i <= sec_end; i++) {
		while (stm_flash_busy()) {
			yield();
		}

		// Set SER, Sector Number, and PSize and Start bit
//		dap_write_word(FLASH_CR, FLASH_CR_SER | FLASH_CR_STRT | (i << FLASH_CR_SNB_Pos) | FLASH_CR_PSIZE_WORD);
	}

	while (stm_flash_busy()) {
		yield();
	}

	stm_flash_lock();

	return addr;
}

void stm_programBlock(uint32_t addr, const uint8_t *buf, uint32_t size) {
	if (!size) {
		return;
	}

	stm_flash_unlock();

	while (stm_flash_busy()) {
		yield();
	}

	// Enable programming bit: PG
//	dap_write_word(FLASH_CR, FLASH_CR_PG | FLASH_CR_PSIZE_WORD);

	// Program the whole buffer
	dap_write_block(addr, buf, size);

	while (stm_flash_busy()) {
		yield();
	}

	stm_flash_lock();
}

bool stm_verifyFlash(uint32_t addr, const uint8_t *data, uint32_t size) {
	uint8_t buf[4 * 1024];

	while (size) {
		uint32_t const count = min(size, sizeof(buf));

		dap_read_block(addr, buf, count);

		if (memcmp(data, buf, count)) {
			return false;
		}

		data += count;
		addr += count;
		size -= count;
	}

	return true;
}

bool stm_programFlash(uint32_t addr, const uint8_t *buf, uint32_t count,
		bool do_verify) {
	stm_programBlock(addr, buf, count);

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

