/* ============================================================
 *  dap_dump_option_bytes  --  чтение и парсинг option bytes
 *                              STM32G4 через SWD/DAP.
 *
 *  Использование:
 *    DAP_CONFIG_TARGET(target);
 *    ada_begin(...);  ada_targetConnect(...);  stm_select(&did);
 *    dap_dump_option_bytes("cross");
 *    stm_deselect();  dap_disconnect();
 *
 *  Адреса регистров (RM0440, STM32G4):
 *    FLASH_OPTR     0x40022020   — main option register (RDP, BOR, nBOOT…)
 *    FLASH_PCROP1SR 0x40022024   — PCROP1 start address
 *    FLASH_PCROP1ER 0x40022028   — PCROP1 end + PCROP_RDP bit
 *    FLASH_WRP1AR   0x4002202C   — Write protect area A
 *    FLASH_WRP1BR   0x40022030   — Write protect area B
 *    FLASH_SEC1R    0x40022070   — Secure area + BOOT_LOCK
 *
 *  Bank2 registers (только для G473+, dual-bank), на G431 нерелевантны:
 *    FLASH_PCROP2SR 0x40022044
 *    FLASH_PCROP2ER 0x40022048
 *    FLASH_WRP2AR   0x4002204C
 *    FLASH_WRP2BR   0x40022050
 *    FLASH_SEC2R    0x40022074
 *
 *  Bonus checks: читаем первые слова флеша (vector table) и UID,
 *  чтобы понять, есть ли в реальности доступ к main memory.
 * ============================================================ */

#include <stdint.h>
#include <stdbool.h>

#include "esp_log.h"
#include "Ada_DAP.h"

/* G4 OB registers */
#define G4_FLASH_OPTR        0x40022020u
#define G4_FLASH_PCROP1SR    0x40022024u
#define G4_FLASH_PCROP1ER    0x40022028u
#define G4_FLASH_WRP1AR      0x4002202Cu
#define G4_FLASH_WRP1BR      0x40022030u
#define G4_FLASH_SEC1R       0x40022070u

/* Sanity-check адреса */
#define G4_DBGMCU_IDCODE     0xE0042000u
#define G4_FLASHSIZE         0x1FFF75E0u
#define G4_UID0              0x1FFF7590u
#define G4_UID1              0x1FFF7594u
#define G4_UID2              0x1FFF7598u
#define G4_FLASH_BASE        0x08000000u

static const char *TAG = "OB";

static const char *rdp_name(uint8_t rdp) {
    switch (rdp) {
        case 0xAA: return "Level 0 (open)";
        case 0xCC: return "Level 2 (PERMANENT lock)";
        default:   return "Level 1 (protected)";
    }
}

static const char *nrst_mode_name(unsigned m) {
    switch (m) {
        case 1: return "Input only";
        case 2: return "GPIO";
        case 3: return "Bidirectional";
        default: return "Reserved";
    }
}

void dap_dump_option_bytes(const char *label) {
    ESP_LOGI(TAG, "==== Option Bytes dump : %s ====", label);

    /* --- main flash & UID sanity ---------------------------- */
    uint32_t sp      = dap_read_word(G4_FLASH_BASE + 0);
    uint32_t pc      = dap_read_word(G4_FLASH_BASE + 4);
    uint32_t uid0    = dap_read_word(G4_UID0);
    uint32_t uid1    = dap_read_word(G4_UID1);
    uint32_t uid2    = dap_read_word(G4_UID2);
    uint32_t fsize   = dap_read_word(G4_FLASHSIZE);
    uint32_t dbgid   = dap_read_word(G4_DBGMCU_IDCODE);

    ESP_LOGI(TAG, "FLASH[0]      = 0x%08x   (initial SP)",  (unsigned)sp);
    ESP_LOGI(TAG, "FLASH[4]      = 0x%08x   (Reset_Handler)", (unsigned)pc);
    ESP_LOGI(TAG, "UID           = %08x-%08x-%08x",
             (unsigned)uid0, (unsigned)uid1, (unsigned)uid2);
    ESP_LOGI(TAG, "FLASHSIZE_REG = 0x%08x   (low16=%u KB)",
             (unsigned)fsize, (unsigned)(fsize & 0xFFFF));
    ESP_LOGI(TAG, "DBGMCU_IDCODE = 0x%08x   (DEV_ID=0x%03x  REV_ID=0x%04x)",
             (unsigned)dbgid,
             (unsigned)(dbgid & 0xFFF), (unsigned)(dbgid >> 16));

    /* --- main OB register ---------------------------------- */
    uint32_t optr = dap_read_word(G4_FLASH_OPTR);
    ESP_LOGI(TAG, "FLASH_OPTR    = 0x%08x", (unsigned)optr);

    unsigned rdp        =  optr        & 0xFFu;
    unsigned bor_lev    = (optr >>  8) & 0x7u;
    unsigned nrst_stop  = (optr >> 12) & 1u;
    unsigned nrst_stdby = (optr >> 13) & 1u;
    unsigned nrst_shdw  = (optr >> 14) & 1u;
    unsigned iwdg_sw    = (optr >> 16) & 1u;
    unsigned iwdg_stop  = (optr >> 17) & 1u;
    unsigned iwdg_stdby = (optr >> 18) & 1u;
    unsigned wwdg_sw    = (optr >> 19) & 1u;
    unsigned bfb2       = (optr >> 20) & 1u;
    unsigned dbank      = (optr >> 22) & 1u;
    unsigned nboot1     = (optr >> 23) & 1u;
    unsigned sram_pe    = (optr >> 24) & 1u;
    unsigned ccmsram    = (optr >> 25) & 1u;
    unsigned nswboot0   = (optr >> 26) & 1u;
    unsigned nboot0     = (optr >> 27) & 1u;
    unsigned nrst_mode  = (optr >> 28) & 0x3u;
    unsigned irhen      = (optr >> 30) & 1u;

    ESP_LOGI(TAG, "  RDP        = 0x%02x   (%s)", rdp, rdp_name(rdp));
    ESP_LOGI(TAG, "  BOR_LEV    = %u",            bor_lev);
    ESP_LOGI(TAG, "  nRST_STOP  = %u   nRST_STDBY = %u   nRST_SHDW = %u",
             nrst_stop, nrst_stdby, nrst_shdw);
    ESP_LOGI(TAG, "  IWDG_SW    = %u   IWDG_STOP  = %u   IWDG_STDBY= %u",
             iwdg_sw, iwdg_stop, iwdg_stdby);
    ESP_LOGI(TAG, "  WWDG_SW    = %u",            wwdg_sw);
    ESP_LOGI(TAG, "  BFB2       = %u   DBANK      = %u   nBOOT1    = %u",
             bfb2, dbank, nboot1);
    ESP_LOGI(TAG, "  SRAM_PE    = %u   CCMSRAM_RST= %u",
             sram_pe, ccmsram);
    ESP_LOGI(TAG, "  nSWBOOT0   = %u   nBOOT0     = %u",
             nswboot0, nboot0);
    ESP_LOGI(TAG, "  NRST_MODE  = %u   (%s)", nrst_mode, nrst_mode_name(nrst_mode));
    ESP_LOGI(TAG, "  IRHEN      = %u", irhen);

    /* --- PCROP1 ------------------------------------------- */
    uint32_t pcrop1sr = dap_read_word(G4_FLASH_PCROP1SR);
    uint32_t pcrop1er = dap_read_word(G4_FLASH_PCROP1ER);
    ESP_LOGI(TAG, "FLASH_PCROP1SR= 0x%08x   STRT=0x%04x",
             (unsigned)pcrop1sr, (unsigned)(pcrop1sr & 0x7FFF));
    ESP_LOGI(TAG, "FLASH_PCROP1ER= 0x%08x   END =0x%04x   PCROP_RDP=%u",
             (unsigned)pcrop1er,
             (unsigned)(pcrop1er & 0x7FFF),
             (unsigned)((pcrop1er >> 31) & 1u));

    /* На G4 PCROP1_STRT > PCROP1_END означает «область отключена». */
    if ((pcrop1sr & 0x7FFF) > (pcrop1er & 0x7FFF)) {
        ESP_LOGI(TAG, "  PCROP1 disabled (STRT > END)");
    } else {
        ESP_LOGW(TAG, "  PCROP1 ACTIVE: pages 0x%04x..0x%04x",
                 (unsigned)(pcrop1sr & 0x7FFF), (unsigned)(pcrop1er & 0x7FFF));
    }

    /* --- WRP1A / WRP1B ------------------------------------ */
    uint32_t wrp1a = dap_read_word(G4_FLASH_WRP1AR);
    uint32_t wrp1b = dap_read_word(G4_FLASH_WRP1BR);
    unsigned wrp1a_strt = wrp1a & 0x7Fu;
    unsigned wrp1a_end  = (wrp1a >> 16) & 0x7Fu;
    unsigned wrp1b_strt = wrp1b & 0x7Fu;
    unsigned wrp1b_end  = (wrp1b >> 16) & 0x7Fu;

    ESP_LOGI(TAG, "FLASH_WRP1AR  = 0x%08x   STRT=0x%02x END=0x%02x",
             (unsigned)wrp1a, wrp1a_strt, wrp1a_end);
    ESP_LOGI(TAG, "FLASH_WRP1BR  = 0x%08x   STRT=0x%02x END=0x%02x",
             (unsigned)wrp1b, wrp1b_strt, wrp1b_end);

    /* WRPxy_STRT > WRPxy_END => область отключена */
    if (wrp1a_strt > wrp1a_end)  ESP_LOGI(TAG, "  WRP1A disabled");
    else                          ESP_LOGW(TAG, "  WRP1A ACTIVE on pages %u..%u",
                                           wrp1a_strt, wrp1a_end);
    if (wrp1b_strt > wrp1b_end)  ESP_LOGI(TAG, "  WRP1B disabled");
    else                          ESP_LOGW(TAG, "  WRP1B ACTIVE on pages %u..%u",
                                           wrp1b_strt, wrp1b_end);

    /* --- SEC / BOOT_LOCK ---------------------------------- */
    uint32_t sec1 = dap_read_word(G4_FLASH_SEC1R);
    unsigned sec_size  = sec1 & 0xFFu;
    unsigned boot_lock = (sec1 >> 16) & 1u;
    ESP_LOGI(TAG, "FLASH_SEC1R   = 0x%08x   SEC_SIZE=0x%02x   BOOT_LOCK=%u",
             (unsigned)sec1, sec_size, boot_lock);
    if (sec_size)   ESP_LOGW(TAG, "  SECURE area covers first %u pages", sec_size);
    if (boot_lock)  ESP_LOGW(TAG, "  BOOT_LOCK active — boot from flash only");

    ESP_LOGI(TAG, "==== end of dump : %s ====", label);
}