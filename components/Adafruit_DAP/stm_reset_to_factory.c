/* stm_reset_to_factory.c
 *
 * Подготовка STM32G431 к прошивке.
 * Универсально обрабатывает любое штатное состояние чипа и приводит его
 * к: RDP=0xAA, PCROP/WRP disabled, флеш=0xFF, nSWBOOT0=0.
 *
 * Обрабатываемые состояния:
 *   CLEAN_EMPTY    — RDP=0xAA, защиты сняты, флеш=0xFF.
 *                    Действие: только проверить и установить nSWBOOT0=0.
 *   CLEAN_WITH_FW  — RDP=0xAA, защиты сняты, во флеше прошивка.
 *                    Действие: mass erase + nSWBOOT0=0.
 *   LEVEL1         — RDP=0xBB. Штатное защищённое состояние.
 *                    Действие: регрессия 1→0 (с автоматическим mass erase) + nSWBOOT0=0.
 *   CORRUPTED      — Level 0 с активным PCROP или WRP (битый OB).
 *                    Действие: полная 3-фазная регрессия 0→1→0 + nSWBOOT0=0.
 *   LEVEL2_LOCKED  — RDP=0xCC. Безвозвратно. Отказ.
 *   UNREACHABLE    — нет SWD-линка. Отказ.
 */

#include <stdint.h>
#include <stdbool.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_rom_sys.h"

#include "Ada_DAP.h"
#include "DAP_STM32.h"
#include "dap.h"
#include "dap_config.h"

/* Валидатор тракта ЧТЕНИЯ: после подготовки чипа (flash гарантированно 0xFF
 * после mass erase) потоково читаем всю память и ловим любые отклонения —
 * это отделяет глитчи ЧТЕНИЯ от записи. 1 = включить, 0 = выключить. */
#define TEST_AFTER_RESET_TO_FACTORY 1

/* STM32G4 flash controller (base 0x40022000) */
//#define P_FLASH_KEYR     0x40022008u
//#define P_FLASH_OPTKEYR  0x4002200Cu
//#define P_FLASH_SR       0x40022010u
//#define P_FLASH_CR       0x40022014u
//define P_FLASH_OPTR     0x40022020u
//#define P_FLASH_PCROP1SR 0x40022024u
//#define P_FLASH_PCROP1ER 0x40022028u
//#define P_FLASH_WRP1AR   0x4002202Cu
//#define P_FLASH_WRP1BR   0x40022030u
#define P_FLASH_SEC1R    (P_FLASH_BASE + 0x70u)  /* 0x40022070 — Secure area + BOOT_LOCK */
#define P_FLASH_ACR      (P_FLASH_BASE + 0x00u)  /* 0x40022000 — Access control / caches */
#define P_ACR_ICEN       (1u << 9)
#define P_ACR_DCEN       (1u << 10)
#define P_ACR_ICRST      (1u << 11)
#define P_ACR_DCRST      (1u << 12)

/* FLASH_CR bits */
#define P_CR_LOCK       (1u << 31)
#define P_CR_OPTLOCK    (1u << 30)
#define P_CR_OBL_LAUNCH (1u << 27)
#define P_CR_OPTSTRT    (1u << 17)
#define P_CR_STRT       (1u << 16)
#define P_CR_MER1       (1u << 2)

/* FLASH_SR bits */
#define P_SR_BSY        (1u << 16)
#define P_SR_OPTVERR    (1u << 15)
#define P_SR_RDERR      (1u << 14)
#define P_SR_FASTERR    (1u <<  9)
#define P_SR_MISERR     (1u <<  8)
#define P_SR_PGSERR     (1u <<  7)
#define P_SR_SIZERR     (1u <<  6)
#define P_SR_PGAERR     (1u <<  5)
#define P_SR_WRPERR     (1u <<  4)
#define P_SR_PROGERR    (1u <<  3)
#define P_SR_OPERR      (1u <<  1)
#define P_SR_EOP        (1u <<  0)

#define P_SR_CLEAR_MASK 0xC3FBu
#define OB_ERR_MASK     0x82FBu

/* Unlock keys */
#define P_FKEY1  0x45670123u
#define P_FKEY2  0xCDEF89ABu
#define P_OKEY1  0x08192A3Bu
#define P_OKEY2  0x4C5D6E7Fu

/* G431 factory OPTR with RDP=0xAA */
#define G431_OPTR_DEFAULT  0xFFEFF8AAu
#define WRP_DISABLED       0x0000007Fu

/* STM32G4 unique ID */
#define STM32_UID_BASE     0x1FFF7590u

extern void dap_dump_option_bytes(const char *label);

static const char *TAG = "STM";

/* ── State enum ──────────────────────────────────────────────── */

typedef enum {
    STM_STATE_CLEAN_EMPTY,
    STM_STATE_CLEAN_WITH_FW,
    STM_STATE_LEVEL1,
    STM_STATE_LEVEL2_LOCKED,
    STM_STATE_CORRUPTED,
    STM_STATE_UNREACHABLE,
} stm_chip_state_t;

static const char *state_name(stm_chip_state_t s) {
    switch (s) {
        case STM_STATE_CLEAN_EMPTY:    return "CLEAN_EMPTY";
        case STM_STATE_CLEAN_WITH_FW:  return "CLEAN_WITH_FW";
        case STM_STATE_LEVEL1:         return "LEVEL1";
        case STM_STATE_LEVEL2_LOCKED:  return "LEVEL2_LOCKED";
        case STM_STATE_CORRUPTED:      return "CORRUPTED";
        case STM_STATE_UNREACHABLE:    return "UNREACHABLE";
        default:                        return "?";
    }
}

/* ── Low-level helpers ───────────────────────────────────────── */

static bool flash_unlock_with_check(void) {
    uint32_t cr = dap_read_word(P_FLASH_CR);
    ESP_LOGI(TAG, "flash_unlock: CR=0x%08x", (unsigned)cr);

    if (cr & P_CR_LOCK) {
        dap_write_word(P_FLASH_KEYR, P_FKEY1);
        dap_write_word(P_FLASH_KEYR, P_FKEY2);
    }
    if (cr & P_CR_OPTLOCK) {
        dap_write_word(P_FLASH_OPTKEYR, P_OKEY1);
        dap_write_word(P_FLASH_OPTKEYR, P_OKEY2);
    }

    cr = dap_read_word(P_FLASH_CR);
    if (cr & (P_CR_LOCK | P_CR_OPTLOCK)) {
        ESP_LOGE(TAG, "flash_unlock failed: CR=0x%08x (LOCK=%u OPTLOCK=%u)",
                 (unsigned)cr, !!(cr & P_CR_LOCK), !!(cr & P_CR_OPTLOCK));
        return false;
    }
    ESP_LOGI(TAG, "flash_unlock OK: CR=0x%08x", (unsigned)cr);
    return true;
}

static bool wait_bsy_with_yield(uint32_t timeout_ms, const char *what) {
    uint32_t start = (uint32_t)(esp_timer_get_time() / 1000);
    while (1) {
        uint32_t sr = dap_read_word(P_FLASH_SR);
        if (!(sr & P_SR_BSY)) {
            return true;
        }
        if ((uint32_t)(esp_timer_get_time() / 1000) - start > timeout_ms) {
            ESP_LOGE(TAG, "[%s] BSY timeout, SR=0x%08x", what, (unsigned)sr);
            return false;
        }
        vTaskDelay(1);
    }
}

/* ── Reconnect strategies ────────────────────────────────────── */

/* Reconnect через vector catch — для случаев, когда чип на пустом флеше
 * (после mass erase) и ядро уходит в HardFault. */
static bool reconnect_and_halt(void) {
    dap_disconnect();
    vTaskDelay(pdMS_TO_TICKS(200));

    if (!ada_begin(DAP_CONFIG_SWCLK_PIN, DAP_CONFIG_SWDIO_PIN,
                   DAP_CONFIG_nRESET_PIN)) {
        ESP_LOGE(TAG, "reconnect: ada_begin failed");
        return false;
    }
    if (!ada_targetConnect(DAP_CONFIG_DEFAULT_CLOCK)) {
        ESP_LOGE(TAG, "reconnect: ada_targetConnect failed");
        return false;
    }
    dap_transfer_configure(8, 1024, 1024);
    if (!stm_halt_at_reset_vector()) {
        ESP_LOGE(TAG, "reconnect: stm_halt_at_reset_vector failed");
        return false;
    }
    return true;
}

/* Мягкий reconnect — БЕЗ SYSRESETREQ.
 * Используется сразу после OBL_LAUNCH, чтобы не прервать физический коммит OB. */
/*static bool reconnect_after_obl_launch_soft(void) {
    dap_disconnect();
    vTaskDelay(pdMS_TO_TICKS(100));

    if (!ada_begin(DAP_CONFIG_SWCLK_PIN, DAP_CONFIG_SWDIO_PIN,
                   DAP_CONFIG_nRESET_PIN)) {
        ESP_LOGE(TAG, "soft reconnect: ada_begin failed");
        return false;
    }
    if (!ada_targetConnect(DAP_CONFIG_DEFAULT_CLOCK)) {
        ESP_LOGE(TAG, "soft reconnect: ada_targetConnect failed");
        return false;
    }
    dap_setup_clock(2);
    dap_transfer_configure(8, 1024, 1024);

    dap_write_word(0xE000EDF0u, 0xA05F0003u);
    vTaskDelay(pdMS_TO_TICKS(20));
    dap_clear_sticky();

    uint32_t dhcsr = dap_read_word(0xE000EDF0u);
    ESP_LOGI(TAG, "soft reconnect: DHCSR=0x%08x", (unsigned)dhcsr);
    return true;
}*/

/* ── Diagnose ────────────────────────────────────────────────── */

static stm_chip_state_t stm_diagnose_internal(void) {
    uint32_t uid0 = dap_read_word(STM32_UID_BASE);
    uint32_t uid1 = dap_read_word(STM32_UID_BASE + 4u);
    uint32_t uid2 = dap_read_word(STM32_UID_BASE + 8u);
    bool uid_blocked = (uid0 == 0 && uid1 == 0 && uid2 == 0) || (uid0 == 0xFFFFFFFFu && uid1 == 0xFFFFFFFFu);

    ESP_LOGI(TAG, "Diag: UID=%08x-%08x-%08x blocked=%d", (unsigned)uid0, (unsigned)uid1, (unsigned)uid2, uid_blocked);

    if (uid_blocked) {
        /* AHB не пускает к system memory → Level 1 */
        dap_clear_sticky();
        return STM_STATE_LEVEL1;
    }

    /* Level 0 — читаем OB через peripheral */
    uint32_t optr = dap_read_word(P_FLASH_OPTR);
    uint32_t p1sr = dap_read_word(P_FLASH_PCROP1SR);
    uint32_t p1er = dap_read_word(P_FLASH_PCROP1ER);
    uint32_t wrp1a = dap_read_word(P_FLASH_WRP1AR);
    uint32_t wrp1b = dap_read_word(P_FLASH_WRP1BR);
    
    // === Чтение регистра FLASH_SEC1R (Secure Area) ===
    // Правильный адрес FLASH_SEC1R для STM32G4: P_FLASH_BASE + 0x70 (0x40022070).
    // 0x40022030 — это WRP1BR, НЕ SEC1R (это была ошибка).
    uint32_t sec1r = dap_read_word(P_FLASH_SEC1R);
    uint32_t sec_size = sec1r & 0xFFu; // Младшие 8 бит — количество защищённых страниц

    ESP_LOGI(TAG, "Diag: Level 0 OPTR=%08x PCSR=%08x PCER=%08x WRP1A=%08x WRP1B=%08x SEC1R=%08x (SEC_SIZE=%u)", 
             (unsigned)optr, (unsigned)p1sr, (unsigned)p1er, (unsigned)wrp1a, (unsigned)wrp1b, (unsigned)sec1r, (unsigned)sec_size);

    bool rdp_aa = ((optr & 0xFFu) == 0xAAu);
    bool pcrop_disabled = (p1sr & 0x7FFFu) > (p1er & 0x7FFFu);
    bool wrp1a_disabled = (wrp1a & 0x7Fu) > ((wrp1a >> 16) & 0x7Fu);
    bool wrp1b_disabled = (wrp1b & 0x7Fu) > ((wrp1b >> 16) & 0x7Fu);

    /* SEC_SIZE (securable area) НЕ блокирует чтение флеша через DAP на G431.
     * Это проверено: dap_dump_option_bytes успешно читает FLASH[0..4], UID и т.д.
     * при SEC_SIZE=0x80. Securable area защищает только во время secure-boot
     * исполнения, которого нет на пустом/отлаживаемом чипе.
     * Поэтому SEC_SIZE в критерии CORRUPTED НЕ входит. */

    if (!rdp_aa) {
        ESP_LOGW(TAG, "Diag: unexpected RDP=0x%02x in Level 0", (unsigned)(optr & 0xFFu));
        return STM_STATE_CORRUPTED;
    }

    /* CORRUPTED только если реально активны PCROP или WRP — они блокируют запись/стирание. */
    if (!pcrop_disabled || !wrp1a_disabled || !wrp1b_disabled) {
        ESP_LOGW(TAG, "Diag: protection active in Level 0 "
                       "(pcrop=%d wrp1a=%d wrp1b=%d)",
                 !pcrop_disabled, !wrp1a_disabled, !wrp1b_disabled);
        return STM_STATE_CORRUPTED;
    }

    if (sec_size != 0) {
        ESP_LOGW(TAG, "Diag: SEC_SIZE=0x%02x (securable area set, but does not block "
                       "erase/read — ignoring)", (unsigned)sec_size);
    }

    /* OB чистый. Различаем CLEAN_EMPTY vs CLEAN_WITH_FW по содержимому флеша. */
    uint32_t flash0 = dap_read_word(0x08000000u);
    uint32_t flash1 = dap_read_word(0x08000004u);

    if (flash0 == 0xFFFFFFFFu && flash1 == 0xFFFFFFFFu) {
        return STM_STATE_CLEAN_EMPTY;
    }

    return STM_STATE_CLEAN_WITH_FW;
}

/* ── Phase 1: PCROP→disabled + PCROP_RDP=1 ───────────────────── */

static bool phase_set_pcrop_rdp(void) {
    uint32_t cur_optr, cur_wrp1a, cur_wrp1b;
    ESP_LOGI(TAG, "phase1: set PCROP disabled + PCROP_RDP=1");

    cur_optr  = dap_read_word(P_FLASH_OPTR);
    cur_wrp1a = dap_read_word(P_FLASH_WRP1AR);
    cur_wrp1b = dap_read_word(P_FLASH_WRP1BR);

    ESP_LOGI(TAG, "phase1 shadow before: OPTR=%08x WRP1A=%08x WRP1B=%08x",
             (unsigned)cur_optr, (unsigned)cur_wrp1a, (unsigned)cur_wrp1b);

    if (!flash_unlock_with_check()) return false;

    uint32_t sr = dap_read_word(P_FLASH_SR);
    if (sr & P_SR_CLEAR_MASK) {
        dap_write_word(P_FLASH_SR, sr & P_SR_CLEAR_MASK);
    }

    dap_write_word(P_FLASH_OPTR,     cur_optr);
    dap_write_word(P_FLASH_PCROP1SR, 0xFFFF7FFFu);
    dap_write_word(P_FLASH_PCROP1ER, 0x80000000u);
    dap_write_word(P_FLASH_WRP1AR,   cur_wrp1a);
    dap_write_word(P_FLASH_WRP1BR,   cur_wrp1b);

    uint32_t cr = dap_read_word(P_FLASH_CR);
    dap_write_word(P_FLASH_CR, cr | P_CR_OPTSTRT);

    if (!wait_bsy_with_yield(5000, "phase1-OPTSTRT")) return false;

    sr = dap_read_word(P_FLASH_SR);
    ESP_LOGI(TAG, "phase1: after OPTSTRT SR=0x%08x", (unsigned)sr);
    if (sr & OB_ERR_MASK) {
        ESP_LOGE(TAG, "phase1: OPTSTRT errors, SR=0x%08x", (unsigned)sr);
        return false;
    }

    ESP_LOGI(TAG, "phase1 pre-OBL_LAUNCH: OPTR=%08x PCSR=%08x PCER=%08x",
             (unsigned)dap_read_word(P_FLASH_OPTR),
             (unsigned)dap_read_word(P_FLASH_PCROP1SR),
             (unsigned)dap_read_word(P_FLASH_PCROP1ER));

    cr = dap_read_word(P_FLASH_CR);
    ESP_LOGI(TAG, "phase1: CR before OBL_LAUNCH=0x%08x (LOCK=%u OPTLOCK=%u)",
             (unsigned)cr,
             (unsigned)((cr >> 31) & 1),
             (unsigned)((cr >> 30) & 1));

    dap_write_word(P_FLASH_CR, cr | P_CR_OBL_LAUNCH);
    return true;
}

/* ── Phase 2/3: смена RDP байта ──────────────────────────────── */

static bool phase_change_rdp(uint8_t new_rdp, const char *phase_name) {
    ESP_LOGI(TAG, "%s: RDP→0x%02x", phase_name, new_rdp);

    uint32_t cur_optr  = dap_read_word(P_FLASH_OPTR);
    uint32_t cur_pcsr  = dap_read_word(P_FLASH_PCROP1SR);
    uint32_t cur_pcer  = dap_read_word(P_FLASH_PCROP1ER);
    uint32_t cur_wrp1a = dap_read_word(P_FLASH_WRP1AR);
    uint32_t cur_wrp1b = dap_read_word(P_FLASH_WRP1BR);

    ESP_LOGI(TAG, "%s shadow: OPTR=%08x PCSR=%08x PCER=%08x WRP1A=%08x WRP1B=%08x",
             phase_name,
             (unsigned)cur_optr, (unsigned)cur_pcsr, (unsigned)cur_pcer,
             (unsigned)cur_wrp1a, (unsigned)cur_wrp1b);

    uint32_t new_optr = (cur_optr & 0xFFFFFF00u) | new_rdp;

    if (!flash_unlock_with_check()) {
        ESP_LOGE(TAG, "%s: unlock failed", phase_name);
        return false;
    }

    uint32_t sr = dap_read_word(P_FLASH_SR);
    if (sr & P_SR_CLEAR_MASK) {
        dap_write_word(P_FLASH_SR, sr & P_SR_CLEAR_MASK);
    }

    dap_write_word(P_FLASH_OPTR,     new_optr);
    dap_write_word(P_FLASH_PCROP1SR, cur_pcsr);
    dap_write_word(P_FLASH_PCROP1ER, cur_pcer);
    dap_write_word(P_FLASH_WRP1AR,   cur_wrp1a);
    dap_write_word(P_FLASH_WRP1BR,   cur_wrp1b);

    uint32_t cr = dap_read_word(P_FLASH_CR);
    dap_write_word(P_FLASH_CR, cr | P_CR_OPTSTRT);

    if (!wait_bsy_with_yield(5000, phase_name)) return false;

    sr = dap_read_word(P_FLASH_SR);
    if (sr & OB_ERR_MASK) {
        ESP_LOGE(TAG, "%s: OPTSTRT failed, SR=0x%08x", phase_name, (unsigned)sr);
        return false;
    }

    ESP_LOGI(TAG, "%s pre-OBL_LAUNCH: OPTR=%08x PCSR=%08x PCER=%08x",
             phase_name,
             (unsigned)dap_read_word(P_FLASH_OPTR),
             (unsigned)dap_read_word(P_FLASH_PCROP1SR),
             (unsigned)dap_read_word(P_FLASH_PCROP1ER));

    cr = dap_read_word(P_FLASH_CR);
    dap_write_word(P_FLASH_CR, cr | P_CR_OBL_LAUNCH);

    ESP_LOGI(TAG, "%s: phase complete (verification deferred)", phase_name);
    return true;
}

/* ── Clear Secure Area (SEC1R) — отдельная OB-сессия в Level 0 ──── */

/* SEC_SIZE=0x80 (вся флеш под secure area) блокирует чтение через DAP даже
 * в Level 0. SEC1R программируется через OPTSTRT как обычный OB, но в той же
 * сессии что и mass erase он не успевает закоммититься. Поэтому делаем
 * отдельную OB-сессию когда чип уже стабильно в Level 0. */
/* Не используется в текущем флоу (SEC_SIZE не блокирует чтение/стирание на G431),
 * но оставлено на случай чипов где securable area реально мешает. */
static bool clear_secure_area(void) __attribute__((unused));
static bool clear_secure_area(void) {
    uint32_t sec1r = dap_read_word(P_FLASH_SEC1R);
    uint32_t sec_size = sec1r & 0xFFu;
    unsigned boot_lock = (sec1r >> 16) & 1u;

    ESP_LOGI(TAG, "clear_secure_area: SEC1R=0x%08x SEC_SIZE=0x%02x BOOT_LOCK=%u",
             (unsigned)sec1r, (unsigned)sec_size, boot_lock);

    if (sec_size == 0 && boot_lock == 0) {
        ESP_LOGI(TAG, "clear_secure_area: already clear, nothing to do");
        return true;
    }

    if (!flash_unlock_with_check()) {
        ESP_LOGE(TAG, "clear_secure_area: unlock failed");
        return false;
    }

    uint32_t sr = dap_read_word(P_FLASH_SR);
    if (sr & P_SR_CLEAR_MASK) {
        dap_write_word(P_FLASH_SR, sr & P_SR_CLEAR_MASK);
    }

    /* Записываем SEC1R с SEC_SIZE=0, BOOT_LOCK=0.
     * Старшие/reserved биты сохраняем как прочитали, чистим только [7:0] и [16]. */
    uint32_t new_sec1r = sec1r & ~(0xFFu | (1u << 16));
    dap_write_word(P_FLASH_SEC1R, new_sec1r);

    uint32_t cr = dap_read_word(P_FLASH_CR);
    dap_write_word(P_FLASH_CR, cr | P_CR_OPTSTRT);

    if (!wait_bsy_with_yield(5000, "clear_secure_area-OPTSTRT")) return false;

    sr = dap_read_word(P_FLASH_SR);
    if (sr & OB_ERR_MASK) {
        ESP_LOGE(TAG, "clear_secure_area: OPTSTRT errors SR=0x%08x", (unsigned)sr);
        return false;
    }

    /* OBL_LAUNCH — применить новые OB */
    cr = dap_read_word(P_FLASH_CR);
    dap_write_word(P_FLASH_CR, cr | P_CR_OBL_LAUNCH);

    vTaskDelay(pdMS_TO_TICKS(500));
    if (!reconnect_and_halt()) {
        ESP_LOGE(TAG, "clear_secure_area: reconnect failed");
        return false;
    }

    sec1r = dap_read_word(P_FLASH_SEC1R);
    sec_size = sec1r & 0xFFu;
    if (sec_size != 0) {
        ESP_LOGE(TAG, "clear_secure_area: SEC_SIZE still 0x%02x after OB write (SEC1R=0x%08x)",
                 (unsigned)sec_size, (unsigned)sec1r);
        return false;
    }

    ESP_LOGI(TAG, "clear_secure_area: SEC_SIZE=0 confirmed");
    return true;
}

/* ── Full regression (Level 0 with active PCROP/WRP) ─────────── */

static bool perform_full_regression(void) {
    uint32_t p1er, optr;

    /* Phase 1: set PCROP_RDP=1 если ещё не установлен */
    p1er = dap_read_word(P_FLASH_PCROP1ER);
    if (!(p1er & (1u << 31))) {
        if (!phase_set_pcrop_rdp()) return false;
        vTaskDelay(pdMS_TO_TICKS(500));
        if (!reconnect_and_halt()) return false;

        p1er = dap_read_word(P_FLASH_PCROP1ER);
        uint32_t p1sr = dap_read_word(P_FLASH_PCROP1SR);
        ESP_LOGI(TAG, "phase1 post: PCROP1ER=0x%08x PCROP1SR=0x%08x",
                 (unsigned)p1er, (unsigned)p1sr);
        if (!(p1er & (1u << 31))) {
            ESP_LOGE(TAG, "phase1 failed: PCROP_RDP not set");
            return false;
        }
        if ((p1sr & 0x7FFFu) <= (p1er & 0x7FFFu)) {
            ESP_LOGE(TAG, "phase1 failed: PCROP still active");
            return false;
        }
    } else {
        ESP_LOGI(TAG, "phase1: PCROP_RDP already set, skipping");
    }

    /* Phase 2: RDP 0xAA → 0xBB */
    if (!phase_change_rdp(0xBBu, "0->1")) return false;
    vTaskDelay(pdMS_TO_TICKS(500));
    if (!reconnect_and_halt()) return false;

    optr = dap_read_word(P_FLASH_OPTR);
    ESP_LOGI(TAG, "phase2 post: OPTR=0x%08x RDP=0x%02x",
             (unsigned)optr, (unsigned)(optr & 0xFFu));
    if ((optr & 0xFFu) != 0xBBu) {
        ESP_LOGE(TAG, "phase2 failed: RDP not 0xBB");
        return false;
    }

    /* Phase 3: RDP 0xBB → 0xAA (mass erase) */
    if (!phase_change_rdp(0xAAu, "1->0")) return false;
    vTaskDelay(pdMS_TO_TICKS(1000));
    if (!reconnect_and_halt()) return false;

    return true;
}

/* ------------------------------------------------------------ */
/*  Универсальная регрессия RDP к 0xAA.
 *
 *  Работает из любого non-0xAA состояния:
 *  - штатный Level 1 (RDP=0xBB)
 *  - битый OB (RDP=0x00 или другое)
 *
 *  Принцип: меняем ТОЛЬКО младший байт OPTR на 0xAA.
 *  Остальные OB-регистры копируются из shadow как есть.
 *  Это та же логика, что использует CubeProgrammer для regression.
 *
 *  В shadow в Level 1 / битом состоянии PCROP/WRP/прочее
 *  могут читаться как нули — это OK, мы их обратно записываем
 *  как нули, чтобы не менять. Чип сам всё сбросит при mass erase
 *  во время regression.
 * ------------------------------------------------------------ */
static bool perform_direct_regression__(void) {
    ESP_LOGW(TAG, "direct_regression: RDP→0xAA (universal regression)");

    /* Очистить sticky-биты DP после diagnose */
    dap_clear_sticky();

    /* Прочитать ВСЕ OB как есть, без замены на defaults.
     * В Level 1 они читаются как 0 — это нормально, так и запишем. */
    uint32_t cur_optr  = dap_read_word(P_FLASH_OPTR);
    uint32_t cur_pcsr  = dap_read_word(P_FLASH_PCROP1SR);
    uint32_t cur_pcer  = dap_read_word(P_FLASH_PCROP1ER);
    uint32_t cur_wrp1a = dap_read_word(P_FLASH_WRP1AR);
    uint32_t cur_wrp1b = dap_read_word(P_FLASH_WRP1BR);

    ESP_LOGI(TAG, "direct_regression shadow: OPTR=%08x PCSR=%08x PCER=%08x "
             "WRP1A=%08x WRP1B=%08x",
             (unsigned)cur_optr, (unsigned)cur_pcsr, (unsigned)cur_pcer,
             (unsigned)cur_wrp1a, (unsigned)cur_wrp1b);

    /* Меняем ТОЛЬКО младший байт OPTR на 0xAA */
    uint32_t new_optr = (cur_optr & 0xFFFFFF00u) | 0xAAu;

    ESP_LOGI(TAG, "direct_regression: new OPTR=0x%08x (was 0x%08x)",
             (unsigned)new_optr, (unsigned)cur_optr);

    /* Unlock */
    dap_write_word(P_FLASH_KEYR,    P_FKEY1);
    dap_write_word(P_FLASH_KEYR,    P_FKEY2);
    dap_write_word(P_FLASH_OPTKEYR, P_OKEY1);
    dap_write_word(P_FLASH_OPTKEYR, P_OKEY2);

    uint32_t cr = dap_read_word(P_FLASH_CR);
    ESP_LOGI(TAG, "direct_regression: after unlock CR=0x%08x (LOCK=%u OPTLOCK=%u)",
             (unsigned)cr,
             (unsigned)((cr >> 31) & 1),
             (unsigned)((cr >> 30) & 1));

    if (cr & (P_CR_LOCK | P_CR_OPTLOCK)) {
        ESP_LOGE(TAG, "direct_regression: unlock failed");
        return false;
    }

    /* Очистка stale SR */
    uint32_t sr = dap_read_word(P_FLASH_SR);
    if (sr & P_SR_CLEAR_MASK) {
        dap_write_word(P_FLASH_SR, sr & P_SR_CLEAR_MASK);
    }

    /* Запись OB. Меняем ТОЛЬКО OPTR (с новым RDP байтом).
     * Все остальные регистры — как прочитали из shadow. */
    dap_write_word(P_FLASH_OPTR,     new_optr);
    dap_write_word(P_FLASH_PCROP1SR, cur_pcsr);
    dap_write_word(P_FLASH_PCROP1ER, cur_pcer);
    dap_write_word(P_FLASH_WRP1AR,   cur_wrp1a);
    dap_write_word(P_FLASH_WRP1BR,   cur_wrp1b);

    /* OPTSTRT */
    cr = dap_read_word(P_FLASH_CR);
    dap_write_word(P_FLASH_CR, cr | P_CR_OPTSTRT);

    if (!wait_bsy_with_yield(5000, "direct_regression-OPTSTRT")) {
        return false;
    }

    sr = dap_read_word(P_FLASH_SR);
    ESP_LOGI(TAG, "direct_regression: after OPTSTRT SR=0x%08x", (unsigned)sr);
    if (sr & OB_ERR_MASK) {
        ESP_LOGE(TAG, "direct_regression: OPTSTRT errors, SR=0x%08x", (unsigned)sr);
        return false;
    }

    /* Лог shadow перед OBL_LAUNCH — должны быть наши новые значения */
    ESP_LOGI(TAG, "direct_regression: pre-OBL_LAUNCH shadow: "
             "OPTR=%08x PCSR=%08x PCER=%08x",
             (unsigned)dap_read_word(P_FLASH_OPTR),
             (unsigned)dap_read_word(P_FLASH_PCROP1SR),
             (unsigned)dap_read_word(P_FLASH_PCROP1ER));

    /* OBL_LAUNCH — read-modify-write, OPTLOCK уже снят */
    cr = dap_read_word(P_FLASH_CR);
    ESP_LOGI(TAG, "direct_regression: CR before OBL_LAUNCH=0x%08x", (unsigned)cr);

    dap_write_word(P_FLASH_CR, cr | P_CR_OBL_LAUNCH);
    /* Чип уходит в internal reset, mass erase запустится автоматически
     * (это переход RDP non-AA → AA, что триггерит regression). */

    /* Длинное ожидание: коммит OB + mass erase 128KB + reset cycle.
     * Mass erase ~25-50мс, OB commit ещё ~100мс, reset ~10мс.
     * 3000мс с большим запасом. */
    ESP_LOGI(TAG, "direct_regression: waiting 3000ms for mass erase + commit");
    vTaskDelay(pdMS_TO_TICKS(3000));

    /* Reconnect: после mass erase флеш пуст, ядро в HardFault loop.
     * Нужен vector catch чтобы поймать в halt. Mass erase уже закончен,
     * SYSRESETREQ безопасен. */
    if (!reconnect_and_halt()) {
        ESP_LOGE(TAG, "direct_regression: reconnect_and_halt failed");
        return false;
    }

    /* Проверка результата */
    uint32_t result_optr = dap_read_word(P_FLASH_OPTR);
    ESP_LOGI(TAG, "direct_regression: post-reconnect OPTR=0x%08x RDP=0x%02x",
             (unsigned)result_optr, (unsigned)(result_optr & 0xFFu));

    if ((result_optr & 0xFFu) != 0xAAu) {
        ESP_LOGE(TAG, "direct_regression: RDP not 0xAA after regression");
        return false;
    }

    ESP_LOGI(TAG, "direct_regression: complete, RDP=0xAA");
    return true;
}

static bool perform_direct_regression(void) {
    ESP_LOGW(TAG, "direct_regression: RDP 0xBB→0xAA");

    /*
     * RM0440 §3.3.1: При записи RDP non-AA→AA автомат безопасности сам
     * запускает System Reset + Mass Erase сразу после OPTSTRT.
     * OBL_LAUNCH для этого НЕ НУЖЕН и даже вреден — к моменту его записи
     * SWD уже мёртв (автомат заблокировал шину во время стирания).
     *
     * Правила для Level 1:
     *  - Никаких dap_read_word к периферии Flash до регрессии.
     *    Любое чтение 0x400220xx → AHB FAULT → sticky → все writes игнорируются.
     *  - Только write-only последовательность: KEYR → OPTKEYR → OPTR → CR[OPTSTRT].
     *  - После OPTSTRT отпустить ядро в RUN (DHCSR) и немедленно рвать SWD.
     */

    const uint32_t new_optr = 0xabeff8AAu;  /* G431 factory defaults + RDP=0xAA */
    ESP_LOGI(TAG, "direct_regression: target OPTR=0x%08x", (unsigned)new_optr);

    /* Unlock FLASH */
    dap_write_word(P_FLASH_KEYR, P_FKEY1);
    dap_write_word(P_FLASH_KEYR, P_FKEY2);
    esp_rom_delay_us(10);

    /* Unlock OB */
    dap_write_word(P_FLASH_OPTKEYR, P_OKEY1);
    dap_write_word(P_FLASH_OPTKEYR, P_OKEY2);
    esp_rom_delay_us(10);

    /* Очистка флагов SR вслепую */
    dap_write_word(P_FLASH_SR, P_SR_CLEAR_MASK);

    /* Записываем RDP=0xAA в shadow */
    dap_write_word(P_FLASH_OPTR, new_optr);

    /* OPTSTRT: commit shadow → NVM.
     * Пишем только бит 17, без read-modify-write (CR читается как 0 в Level 1). */
    dap_write_word(P_FLASH_CR, P_CR_OPTSTRT);

    /* Отпускаем ядро в RUN — автомат регрессии требует активного CPU
     * для запуска внутреннего Mass Erase. */
    dap_write_word(DAP_DHCSR, 0xA54F0001u);

    /* Немедленно рвём SWD — автомат заблокировал шину и начал стирать флеш.
     * Любые дальнейшие транзакции вызовут крах конвейера на ESP32S3. */
    dap_disconnect();

    ESP_LOGI(TAG, "direct_regression: SWD closed, waiting for mass erase (3s)...");
    vTaskDelay(pdMS_TO_TICKS(3000));

    /* Переподключаемся с нуля. Флеш пуст → ядро в HardFault loop. */
    ESP_LOGI(TAG, "direct_regression: reconnecting...");
    if (!ada_begin(DAP_CONFIG_SWCLK_PIN, DAP_CONFIG_SWDIO_PIN,
                   DAP_CONFIG_nRESET_PIN)) {
        ESP_LOGE(TAG, "direct_regression: ada_begin failed");
        return false;
    }
    if (!reconnect_and_halt()) {
        ESP_LOGE(TAG, "direct_regression: reconnect_and_halt failed");
        return false;
    }

    /* Level 0: AHB открыт, OPTR читается нормально */
    uint32_t result_optr = dap_read_word(P_FLASH_OPTR);
    ESP_LOGI(TAG, "direct_regression: OPTR=0x%08x RDP=0x%02x",
             (unsigned)result_optr, (unsigned)(result_optr & 0xFFu));

    if ((result_optr & 0xFFu) != 0xAAu) {
        ESP_LOGE(TAG, "direct_regression: RDP not 0xAA — regression failed");
        return false;
    }

    ESP_LOGI(TAG, "direct_regression: complete, RDP=0xAA");
    return true;
}

/* ── Mass erase (for CLEAN_WITH_FW) ──────────────────────────── */

/* Инвалидация кэшей флеша STM32G4 (ICACHE/DCACHE).
 * После mass erase массив чист, но кэш хранит доэрейзные строки —
 * чтение 0x08000000 через DAP вернёт старое слово (page 0 фетчился
 * ядром на reset). RM0440: сброс кэша допустим только при выключенном
 * кэше. FLASH_ACR не под защитой KEYR, пишется свободно. */
static void flash_cache_invalidate(void) {
    uint32_t acr = dap_read_word(P_FLASH_ACR);
    uint32_t off = acr & ~(P_ACR_ICEN | P_ACR_DCEN);
    dap_write_word(P_FLASH_ACR, off);                              /* выключить кэши   */
    dap_write_word(P_FLASH_ACR, off | P_ACR_ICRST | P_ACR_DCRST);  /* assert reset     */
    dap_write_word(P_FLASH_ACR, off);                              /* снять reset      */
    dap_write_word(P_FLASH_ACR, acr);                              /* вернуть как было */
}

static bool perform_mass_erase(void) {
    ESP_LOGI(TAG, "mass_erase: starting");

    if (!flash_unlock_with_check()) return false;

    /* Очистка SR */
    uint32_t sr = dap_read_word(P_FLASH_SR);
    if (sr & P_SR_CLEAR_MASK) {
        dap_write_word(P_FLASH_SR, sr & P_SR_CLEAR_MASK);
    }

    /* MER1: для G431 один банк, MER2 не нужен. */
    uint32_t cr = dap_read_word(P_FLASH_CR);
    cr |= P_CR_MER1;
    dap_write_word(P_FLASH_CR, cr);

    /* Start */
    cr |= P_CR_STRT;
    dap_write_word(P_FLASH_CR, cr);

    if (!wait_bsy_with_yield(10000, "mass_erase")) return false;

    sr = dap_read_word(P_FLASH_SR);
    if (sr & OB_ERR_MASK) {
        ESP_LOGE(TAG, "mass_erase: SR errors 0x%08x", (unsigned)sr);
        return false;
    }

    /* Снять MER1 */
    cr = dap_read_word(P_FLASH_CR);
    cr &= ~P_CR_MER1;
    dap_write_word(P_FLASH_CR, cr);

    /* Инвалидировать кэш флеша: иначе validate_clean_empty прочитает
     * доэрейзное слово из кэша на 0x08000000 и решит, что стирание не
     * сработало (хотя массив чист). */
    flash_cache_invalidate();

    ESP_LOGI(TAG, "mass_erase: complete");
    return true;
}

/* ── nSWBOOT0 = 0 ────────────────────────────────────────────── */

static bool ensure_nswboot0_zero(void) {
    uint32_t optr = dap_read_word(P_FLASH_OPTR);
    unsigned nswboot0 = (optr >> 26) & 1u;

    ESP_LOGI(TAG, "nswboot0 check: OPTR=0x%08x nSWBOOT0=%u",
             (unsigned)optr, nswboot0);

    if (nswboot0 == 0) {
        ESP_LOGI(TAG, "nswboot0 already 0, nothing to do");
        return true;
    }

    ESP_LOGI(TAG, "Setting nSWBOOT0=0");

    uint32_t cur_pcsr  = dap_read_word(P_FLASH_PCROP1SR);
    uint32_t cur_pcer  = dap_read_word(P_FLASH_PCROP1ER);
    uint32_t cur_wrp1a = dap_read_word(P_FLASH_WRP1AR);
    uint32_t cur_wrp1b = dap_read_word(P_FLASH_WRP1BR);

    uint32_t new_optr = optr & ~(1u << 26);

    if (!flash_unlock_with_check()) return false;

    uint32_t sr = dap_read_word(P_FLASH_SR);
    if (sr & P_SR_CLEAR_MASK) {
        dap_write_word(P_FLASH_SR, sr & P_SR_CLEAR_MASK);
    }

    dap_write_word(P_FLASH_OPTR,     new_optr);
    dap_write_word(P_FLASH_PCROP1SR, cur_pcsr);
    dap_write_word(P_FLASH_PCROP1ER, cur_pcer);
    dap_write_word(P_FLASH_WRP1AR,   cur_wrp1a);
    dap_write_word(P_FLASH_WRP1BR,   cur_wrp1b);

    uint32_t cr = dap_read_word(P_FLASH_CR);
    dap_write_word(P_FLASH_CR, cr | P_CR_OPTSTRT);

    if (!wait_bsy_with_yield(5000, "nswboot0-OPTSTRT")) return false;

    sr = dap_read_word(P_FLASH_SR);
    if (sr & OB_ERR_MASK) {
        ESP_LOGE(TAG, "nswboot0: OPTSTRT errors SR=0x%08x", (unsigned)sr);
        return false;
    }

    cr = dap_read_word(P_FLASH_CR);
    dap_write_word(P_FLASH_CR, cr | P_CR_OBL_LAUNCH);

    vTaskDelay(pdMS_TO_TICKS(500));
    if (!reconnect_and_halt()) {
        ESP_LOGE(TAG, "nswboot0: reconnect failed");
        return false;
    }

    optr = dap_read_word(P_FLASH_OPTR);
    nswboot0 = (optr >> 26) & 1u;
    if (nswboot0 != 0) {
        ESP_LOGE(TAG, "nswboot0: still %u after OB write, OPTR=0x%08x",
                 nswboot0, (unsigned)optr);
        return false;
    }

    ESP_LOGI(TAG, "nSWBOOT0=0 confirmed");
    return true;
}

/* ── Validation ──────────────────────────────────────────────── */

/* Проверка состояния после регрессии: RDP=0xAA, защиты сняты, флеш пуст. */
static bool validate_clean_empty(void) {
    uint32_t uid0      = dap_read_word(STM32_UID_BASE);
    uint32_t uid1      = dap_read_word(STM32_UID_BASE + 4u);
    uint32_t uid2      = dap_read_word(STM32_UID_BASE + 8u);
    uint32_t optr      = dap_read_word(P_FLASH_OPTR);
    uint32_t p1sr      = dap_read_word(P_FLASH_PCROP1SR);
    uint32_t p1er      = dap_read_word(P_FLASH_PCROP1ER);
    uint32_t flash0    = dap_read_word(0x08000000u);
    uint32_t flash_mid = dap_read_word(0x08010000u);
    uint32_t flash_end = dap_read_word(0x0801F800u);

    bool uid_ok   = (uid0 != 0 && uid0 != 0xFFFFFFFFu)
                 || (uid1 != 0 && uid1 != 0xFFFFFFFFu)
                 || (uid2 != 0 && uid2 != 0xFFFFFFFFu);
    bool rdp_ok   = ((optr & 0xFFu) == 0xAAu);
    bool pcrop_ok = ((p1sr & 0x7FFFu) > (p1er & 0x7FFFu));
    bool flash_ok = (flash0 == 0xFFFFFFFFu)
                 && (flash_mid == 0xFFFFFFFFu)
                 && (flash_end == 0xFFFFFFFFu);

    dap_dump_option_bytes("validate_clean_empty");

    ESP_LOGI(TAG, "Validation: UID=%s RDP=%s PCROP=%s flash=%s",
             uid_ok   ? "OK" : "FAIL",
             rdp_ok   ? "OK" : "FAIL",
             pcrop_ok ? "OK" : "FAIL",
             flash_ok ? "OK" : "FAIL");

    if (!uid_ok)
        ESP_LOGE(TAG, "  UID=%08x-%08x-%08x",
                 (unsigned)uid0, (unsigned)uid1, (unsigned)uid2);
    if (!rdp_ok)
        ESP_LOGE(TAG, "  OPTR=0x%08x RDP=0x%02x",
                 (unsigned)optr, (unsigned)(optr & 0xFFu));
    if (!pcrop_ok)
        ESP_LOGE(TAG, "  PCROP1SR=0x%08x PCROP1ER=0x%08x",
                 (unsigned)p1sr, (unsigned)p1er);
    if (!flash_ok)
        ESP_LOGE(TAG, "  FLASH[0/mid/end]=0x%08x/0x%08x/0x%08x",
                 (unsigned)flash0, (unsigned)flash_mid, (unsigned)flash_end);

    return uid_ok && rdp_ok && pcrop_ok && flash_ok;
}

/* ── Public diagnose ─────────────────────────────────────────── */

stm_chip_state_t stm_diagnose(stm32_target_module_t target) {
    DAP_CONFIG_TARGET(target);

    if (!ada_begin(DAP_CONFIG_SWCLK_PIN, DAP_CONFIG_SWDIO_PIN,
                   DAP_CONFIG_nRESET_PIN)) {
        ESP_LOGE(TAG, "stm_diagnose: ada_begin failed");
        return STM_STATE_UNREACHABLE;
    }
    if (!ada_targetConnect(DAP_CONFIG_DEFAULT_CLOCK)) {
        ESP_LOGE(TAG, "stm_diagnose: ada_targetConnect failed");
        dap_disconnect();
        return STM_STATE_UNREACHABLE;
    }

    stm_chip_state_t state = stm_diagnose_internal();

    stm_deselect();
    dap_disconnect();
    return state;
}

/* ── Main entry point ────────────────────────────────────────── */

#if TEST_AFTER_RESET_TO_FACTORY
/* Checked single-word read (как в verify): запись TAR с проверкой, чтение DRW. */
static bool memtest_read_word(uint32_t addr, uint32_t *out) {
    if (!dap_write_reg(SWD_AP_TAR, addr)) return false;
    *out = dap_read_reg(SWD_AP_DRW);
    return true;
}

/* Полный реконнект после каскада чтения (line reset + power-up с ожиданием). */
static void memtest_reconnect(void) {
    dap_clear_sticky();
    dap_reset_link();
    dap_target_prepare();
    dap_write_reg(SWD_DP_W_SELECT, 0x00000000);
    dap_write_reg(SWD_AP_CSW,      0x23000052);
}

/* Потоковое чтение range пословно против эталона 0xFFFFFFFF (стёртый flash).
 * Не останавливается на первом отклонении; копит статистику. */
static void stm_read_memtest(uint32_t base, uint32_t bytes) {
    const uint32_t words = bytes / 4u;
    ESP_LOGI(TAG, "read memtest: %u bytes @0x%08x vs 0xFFFFFFFF (erased)",
             (unsigned)bytes, (unsigned)base);

    /* стёртый flash мог закэшироваться при connect/halt-фетче ядра */
    flash_cache_invalidate();

    uint32_t bit_glitch = 0;   /* валидное чтение, но != 0xFFFFFFFF */
    uint32_t link_drop  = 0;   /* ошибка чтения -> реконнект        */
    uint32_t reconnects = 0;
    uint32_t shown      = 0;
    int64_t  t0 = esp_timer_get_time();

    for (uint32_t i = 0; i < words; i++) {
        uint32_t a = base + i * 4u;
        uint32_t v;

        if (!memtest_read_word(a, &v)) {
            link_drop++;
            if (reconnects < 64u) { memtest_reconnect(); reconnects++; }
            else {
                ESP_LOGE(TAG, "read memtest: link unrecoverable, abort @0x%08x", (unsigned)a);
                break;
            }
            if (!memtest_read_word(a, &v)) {
                if (shown < 16u) {
                    ESP_LOGW(TAG, "  memtest: link down @0x%08x (drop #%u)",
                             (unsigned)a, (unsigned)link_drop);
                    shown++;
                }
                continue;
            }
        }

        if (v != 0xFFFFFFFFu) {
            bit_glitch++;
            if (shown < 16u) {
                ESP_LOGW(TAG, "  memtest: @0x%08x got=0x%08x xor=0x%08x",
                         (unsigned)a, (unsigned)v, (unsigned)(v ^ 0xFFFFFFFFu));
                shown++;
            }
        }
    }

    int64_t ms = (esp_timer_get_time() - t0) / 1000;
    if (bit_glitch || link_drop)
        ESP_LOGW(TAG, "read memtest DONE in %lld ms: %u bit-glitches, %u link-drops (%u reconnects) over %u words - READ path marginal",
                 ms, (unsigned)bit_glitch, (unsigned)link_drop,
                 (unsigned)reconnects, (unsigned)words);
    else
        ESP_LOGI(TAG, "read memtest DONE in %lld ms: %u words all 0xFFFFFFFF, READ path CLEAN",
                 ms, (unsigned)words);
}
#endif /* TEST_AFTER_RESET_TO_FACTORY */

bool stm_reset_to_factory(stm32_target_module_t target) {
    stm_chip_state_t state;
    bool ok = false;
    bool need_validate = false;

    ESP_LOGI(TAG, "=== stm_reset_to_factory: target=%d ===", (int)target);

    DAP_CONFIG_TARGET(target);

    if (!ada_begin(DAP_CONFIG_SWCLK_PIN, DAP_CONFIG_SWDIO_PIN,
                   DAP_CONFIG_nRESET_PIN)) {
        ESP_LOGE(TAG, "ada_begin failed");
        return false;
    }
    if (!ada_targetConnect(DAP_CONFIG_DEFAULT_CLOCK)) {
        ESP_LOGE(TAG, "ada_targetConnect failed");
        dap_disconnect();
        return false;
    }
    dap_transfer_configure(8, 1024, 1024);

    if (!stm_halt_at_reset_vector()) {
        ESP_LOGE(TAG, "cannot halt core at reset vector");
        stm_deselect();
        dap_disconnect();
        return false;
    }

    /* Быстрая диагностика RDP без чтения периферии Flash.
     * В Level 1 любое чтение 0x400220xx даёт AHB FAULT → sticky.
     * stm_diagnose_internal читает только UID (system memory) — это безопасно
     * в Level 1, он просто вернёт нули, и мы правильно определим LEVEL1. */
    state = stm_diagnose_internal();
    ESP_LOGI(TAG, "Diagnosed state: %s", state_name(state));

    /* dap_dump_option_bytes делаем только если Level 0 — там периферия доступна.
     * В Level 1 пропускаем чтобы не загрязнять AP sticky FAULT'ами. */
    if (state != STM_STATE_LEVEL1) {
        dap_dump_option_bytes("pre-reset");
    }

    switch (state) {

    case STM_STATE_CLEAN_EMPTY:
        ESP_LOGI(TAG, "Chip is clean and empty — only nSWBOOT0 check");
        ok = true;
        break;

    case STM_STATE_CLEAN_WITH_FW:
        ESP_LOGI(TAG, "Chip has firmware — performing mass erase");
        ok = perform_mass_erase();
        if (ok) need_validate = true;
        break;

	case STM_STATE_LEVEL1:
	    ESP_LOGI(TAG, "Chip in Level 1 — regression to Level 0");
	    ok = perform_direct_regression();
	    /* perform_direct_regression сам делает reconnect_and_halt в конце */
	    if (ok) need_validate = true;
	    break;
	    
    case STM_STATE_CORRUPTED:
        ESP_LOGW(TAG, "Chip in corrupted Level 0 — 3-phase regression");
        ok = perform_full_regression();
        if (ok) need_validate = true;
        break;

    case STM_STATE_LEVEL2_LOCKED:
        ESP_LOGE(TAG, "RDP Level 2 — permanently locked");
        ok = false;
        break;

    case STM_STATE_UNREACHABLE:
        ESP_LOGE(TAG, "SWD not responding");
        ok = false;
        break;
    }

    if (ok && need_validate) {
        if (!validate_clean_empty()) {
            ESP_LOGE(TAG, "Validation failed after regression/erase");
            ok = false;
        }
    }

    /* Установить nSWBOOT0=0 — финальный шаг подготовки к прошивке */
    if (ok) {
        if (!ensure_nswboot0_zero()) {
            ESP_LOGE(TAG, "Failed to set nSWBOOT0=0");
            ok = false;
        }
    }

    if (ok)
        ESP_LOGI(TAG, "=== stm_reset_to_factory: SUCCESS (chip ready for programming) ===");
    else
        ESP_LOGE(TAG, "=== stm_reset_to_factory: FAILED ===");

#if TEST_AFTER_RESET_TO_FACTORY
    /* Валидация тракта чтения: flash после подготовки == 0xFF, любое
     * отклонение = глитч ЧТЕНИЯ (не записи). Только на успешной подготовке. */
    if (ok) stm_read_memtest(0x08000000u, 128u * 1024u);
#endif

    stm_deselect();
    dap_disconnect();
    return ok;
}

/* ── Test entry ──────────────────────────────────────────────── */

void test_reset_to_factory(void) {
    ESP_LOGI(TAG, "=== test_reset_to_factory start ===");
    bool ok = stm_reset_to_factory(motor);
    ESP_LOGI(TAG, "=== test_reset_to_factory: %s ===", ok ? "SUCCESS" : "FAIL");
}