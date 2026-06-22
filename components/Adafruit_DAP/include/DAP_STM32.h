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

#ifndef ADAFRUIT_DAP_STM32_H_
#define ADAFRUIT_DAP_STM32_H_

//#include <stdlib.h>
#include <stdbool.h>

#include "stm32g4_flash.h"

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
//#define PERIPH_BASE           (0x40000000UL) /*!< Peripheral base address */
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
//#define FLASH_KEYR (FLASH_R_BASE + 0x08) //0x04)
//#define FLASH_OPTKEYR (FLASH_R_BASE + 0x0C) //0x08)
//#define FLASH_SR (FLASH_R_BASE + 0x10) //0x0C)
//#define FLASH_CR (FLASH_R_BASE + 0x14) //0x10)
//#define FLASH_OPTCR (FLASH_R_BASE + 0x14)
//#define FLASH_OPTCR1 (FLASH_R_BASE + 0x18)


//--------------------------------------------------------------------------------------------------------------------------------------

/*******************  Bits definition for FLASH_SR register  ******************/
#define FLASH_SR_EOP_Pos                  (0U)
#define FLASH_SR_EOP_Msk                  (0x1UL << FLASH_SR_EOP_Pos)          /*!< 0x00000001 */
//#define FLASH_SR_EOP                      FLASH_SR_EOP_Msk
#define FLASH_SR_OPERR_Pos                (1U)
#define FLASH_SR_OPERR_Msk                (0x1UL << FLASH_SR_OPERR_Pos)        /*!< 0x00000002 */
//#define FLASH_SR_OPERR                    FLASH_SR_OPERR_Msk
#define FLASH_SR_PROGERR_Pos              (3U)
#define FLASH_SR_PROGERR_Msk              (0x1UL << FLASH_SR_PROGERR_Pos)      /*!< 0x00000008 */
//#define FLASH_SR_PROGERR                  FLASH_SR_PROGERR_Msk
#define FLASH_SR_WRPERR_Pos               (4U)
#define FLASH_SR_WRPERR_Msk               (0x1UL << FLASH_SR_WRPERR_Pos)       /*!< 0x00000010 */
//#define FLASH_SR_WRPERR                   FLASH_SR_WRPERR_Msk
#define FLASH_SR_PGAERR_Pos               (5U)
#define FLASH_SR_PGAERR_Msk               (0x1UL << FLASH_SR_PGAERR_Pos)       /*!< 0x00000020 */
//#define FLASH_SR_PGAERR                   FLASH_SR_PGAERR_Msk
#define FLASH_SR_SIZERR_Pos               (6U)
#define FLASH_SR_SIZERR_Msk               (0x1UL << FLASH_SR_SIZERR_Pos)       /*!< 0x00000040 */
//#define FLASH_SR_SIZERR                   FLASH_SR_SIZERR_Msk
#define FLASH_SR_PGSERR_Pos               (7U)
#define FLASH_SR_PGSERR_Msk               (0x1UL << FLASH_SR_PGSERR_Pos)       /*!< 0x00000080 */
//#define FLASH_SR_PGSERR                   FLASH_SR_PGSERR_Msk
#define FLASH_SR_MISERR_Pos               (8U)
#define FLASH_SR_MISERR_Msk               (0x1UL << FLASH_SR_MISERR_Pos)       /*!< 0x00000100 */
//#define FLASH_SR_MISERR                   FLASH_SR_MISERR_Msk
#define FLASH_SR_FASTERR_Pos              (9U)
#define FLASH_SR_FASTERR_Msk              (0x1UL << FLASH_SR_FASTERR_Pos)      /*!< 0x00000200 */
//#define FLASH_SR_FASTERR                  FLASH_SR_FASTERR_Msk
#define FLASH_SR_RDERR_Pos                (14U)
#define FLASH_SR_RDERR_Msk                (0x1UL << FLASH_SR_RDERR_Pos)        /*!< 0x00004000 */
//#define FLASH_SR_RDERR                    FLASH_SR_RDERR_Msk
#define FLASH_SR_OPTVERR_Pos              (15U)
#define FLASH_SR_OPTVERR_Msk              (0x1UL << FLASH_SR_OPTVERR_Pos)      /*!< 0x00008000 */
//#define FLASH_SR_OPTVERR                  FLASH_SR_OPTVERR_Msk
#define FLASH_SR_BSY_Pos                  (16U)
#define FLASH_SR_BSY_Msk                  (0x1UL << FLASH_SR_BSY_Pos)          /*!< 0x00010000 */
//#define FLASH_SR_BSY                      FLASH_SR_BSY_Msk

/*******************  Bits definition for FLASH_CR register  ******************/
#define FLASH_CR_PG_Pos                   (0U)
#define FLASH_CR_PG_Msk                   (0x1UL << FLASH_CR_PG_Pos)           /*!< 0x00000001 */
//#define FLASH_CR_PG                       FLASH_CR_PG_Msk
#define FLASH_CR_PER_Pos                  (1U)
#define FLASH_CR_PER_Msk                  (0x1UL << FLASH_CR_PER_Pos)          /*!< 0x00000002 */
//#define FLASH_CR_PER                      FLASH_CR_PER_Msk
#define FLASH_CR_MER1_Pos                 (2U)
#define FLASH_CR_MER1_Msk                 (0x1UL << FLASH_CR_MER1_Pos)         /*!< 0x00000004 */
//#define FLASH_CR_MER1                     FLASH_CR_MER1_Msk
#define FLASH_CR_PNB_Pos                  (3U)
#define FLASH_CR_PNB_Msk                  (0x3FUL << FLASH_CR_PNB_Pos)         /*!< 0x000001F8 */
#define FLASH_CR_PNB                      FLASH_CR_PNB_Msk
#define FLASH_CR_STRT_Pos                 (16U)
#define FLASH_CR_STRT_Msk                 (0x1UL << FLASH_CR_STRT_Pos)         /*!< 0x00010000 */
#define FLASH_CR_STRT                     FLASH_CR_STRT_Msk
#define FLASH_CR_OPTSTRT_Pos              (17U)
#define FLASH_CR_OPTSTRT_Msk              (0x1UL << FLASH_CR_OPTSTRT_Pos)      /*!< 0x00020000 */
//#define FLASH_CR_OPTSTRT                  FLASH_CR_OPTSTRT_Msk
#define FLASH_CR_FSTPG_Pos                (18U)
#define FLASH_CR_FSTPG_Msk                (0x1UL << FLASH_CR_FSTPG_Pos)        /*!< 0x00040000 */
//#define FLASH_CR_FSTPG                    FLASH_CR_FSTPG_Msk
#define FLASH_CR_EOPIE_Pos                (24U)
#define FLASH_CR_EOPIE_Msk                (0x1UL << FLASH_CR_EOPIE_Pos)        /*!< 0x01000000 */
//#define FLASH_CR_EOPIE                    FLASH_CR_EOPIE_Msk
#define FLASH_CR_ERRIE_Pos                (25U)
#define FLASH_CR_ERRIE_Msk                (0x1UL << FLASH_CR_ERRIE_Pos)        /*!< 0x02000000 */
//#define FLASH_CR_ERRIE                    FLASH_CR_ERRIE_Msk
#define FLASH_CR_RDERRIE_Pos              (26U)
#define FLASH_CR_RDERRIE_Msk              (0x1UL << FLASH_CR_RDERRIE_Pos)      /*!< 0x04000000 */
//#define FLASH_CR_RDERRIE                  FLASH_CR_RDERRIE_Msk
#define FLASH_CR_OBL_LAUNCH_Pos           (27U)
#define FLASH_CR_OBL_LAUNCH_Msk           (0x1UL << FLASH_CR_OBL_LAUNCH_Pos)   /*!< 0x08000000 */
//#define FLASH_CR_OBL_LAUNCH               FLASH_CR_OBL_LAUNCH_Msk
#define FLASH_CR_SEC_PROT1_Pos            (28U)
#define FLASH_CR_SEC_PROT1_Msk            (0x1UL << FLASH_CR_SEC_PROT1_Pos)    /*!< 0x10000000 */
//#define FLASH_CR_SEC_PROT1                FLASH_CR_SEC_PROT1_Msk
#define FLASH_CR_OPTLOCK_Pos              (30U)
#define FLASH_CR_OPTLOCK_Msk              (0x1UL << FLASH_CR_OPTLOCK_Pos)      /*!< 0x40000000 */
//#define FLASH_CR_OPTLOCK                  FLASH_CR_OPTLOCK_Msk
#define FLASH_CR_LOCK_Pos                 (31U)
#define FLASH_CR_LOCK_Msk                 (0x1UL << FLASH_CR_LOCK_Pos)         /*!< 0x80000000 */
//#define FLASH_CR_LOCK                     FLASH_CR_LOCK_Msk

#define FLASH_CR_MER2			(1 << 15)
#define FLASH_CR_START			(1 << 16)

//--------------------------------------------------------------------------------------------------------------------------------------



#define DAP_DHCSR             0xE000EDF0u
#define DAP_DEMCR             0xE000EDFCu
#define DAP_AIRCR             0xE000ED0Cu

#define AIRCR_VECTKEY         0x05FA0000u
#define AIRCR_SYSRESETREQ     (1 << 2)
#define DEMCR_VC_CORERESET    (1 << 0)
#define DEMCR_TRCENA          (1 << 24)

#define P_FLASH_BASE          0x40022000u
#define P_FLASH_KEYR          (P_FLASH_BASE + 0x08u)
#define P_FLASH_OPTKEYR       (P_FLASH_BASE + 0x0Cu)
#define P_FLASH_SR            (P_FLASH_BASE + 0x10u)
#define P_FLASH_CR            (P_FLASH_BASE + 0x14u)
#define P_FLASH_OPTR          (P_FLASH_BASE + 0x20u)
#define P_FLASH_PCROP1SR      (P_FLASH_BASE + 0x24u)
#define P_FLASH_PCROP1ER      (P_FLASH_BASE + 0x28u)
#define P_FLASH_WRP1AR        (P_FLASH_BASE + 0x2Cu)
#define P_FLASH_WRP1BR        (P_FLASH_BASE + 0x30u)

//#define FLASH_CR_OPTSTRT      (1u << 17)
//#define FLASH_CR_OBL_LAUNCH   (1u << 27)
#define FLASH_SR_ERR_MASK     0x0000C3FAu 
extern uint32_t program_start(uint32_t addr, uint32_t size);


uint32_t getTypeID(void);
bool stm_select(uint32_t *id);
void stm_deselect(void);
bool stm_protectBoot(void);
bool stm_unprotectBoot(void);
bool stm_programFlash(uint32_t addr, const uint8_t *buf, uint32_t count, bool do_verify); // = true);
bool stm_verifyFlash(uint32_t addr, const uint8_t *data, uint32_t size);
void stm_programPrepare(uint32_t addr, uint32_t size); // {
bool stm_flash_busy(void);
void stm_flash_unlock(void);
void stm_flash_lock(void);


struct Adafruit_DAP_STM32{

  //------------- Common API -------------//
//  virtual
	uint32_t (*getTypeID)(void);// {
//    return DAP_TYPEID_STM32;
//  }

  bool (*stm_select)(uint32_t *id);
  void (*stm_deselect)(void);


  bool (*stm_protectBoot)(void);
  bool (*stm_unprotectBoot)(void);

  bool (*stm_programFlash)(uint32_t addr, const uint8_t *buf, uint32_t count, bool do_verify); // = true);
  bool (*stm_verifyFlash)(uint32_t addr, const uint8_t *data, uint32_t size);

  // backward compatible
  void (*stm_programPrepare)(uint32_t addr, uint32_t size); // {
//    program_start(addr, size);
//  }

//private:
  bool (*stm_flash_busy)(void);
  void (*stm_flash_unlock)(void);
  void (*stm_flash_lock)(void);
};


#endif /* ADAFRUIT_DAP_STM32_H_ */
