/* stm_reset_to_factory.c
 *
 * Universal factory-reset for STM32G431.
 * Leaves chip in: RDP=0xAA, PCROP/WRP disabled, flash fully erased (0xFF).
 *
 * States handled:
 *   FACTORY_READY    — nothing to do
 *   LEVEL0_PROTECTED — 3-phase RDP regression (0→1→0)
 *   LEVEL1           — direct regression (1→0)
 *   LEVEL2_LOCKED    — permanently locked, return false
 *   UNREACHABLE      — no SWD link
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

/* STM32G4 flash controller (base 0x40022000) */
#define P_FLASH_KEYR     0x40022008u
#define P_FLASH_OPTKEYR  0x4002200Cu
#define P_FLASH_SR       0x40022010u
#define P_FLASH_CR       0x40022014u
#define P_FLASH_OPTR     0x40022020u
#define P_FLASH_PCROP1SR 0x40022024u
#define P_FLASH_PCROP1ER 0x40022028u
#define P_FLASH_WRP1AR   0x4002202Cu
#define P_FLASH_WRP1BR   0x40022030u

/* FLASH_CR bits */
#define P_CR_LOCK       (1u << 31)
#define P_CR_OPTLOCK    (1u << 30)
#define P_CR_OBL_LAUNCH (1u << 27)
#define P_CR_OPTSTRT    (1u << 17)

/* FLASH_SR bits */
#define P_SR_BSY     (1u << 16)
#define P_SR_OPTVERR (1u << 15)
#define P_SR_RDERR   (1u << 14)
#define P_SR_FASTERR (1u <<  9)
#define P_SR_MISERR  (1u <<  8)
#define P_SR_PGSERR  (1u <<  7)
#define P_SR_SIZERR  (1u <<  6)
#define P_SR_PGAERR  (1u <<  5)
#define P_SR_WRPERR  (1u <<  4)
#define P_SR_PROGERR (1u <<  3)
#define P_SR_OPERR   (1u <<  1)
#define P_SR_EOP     (1u <<  0)

#define P_SR_CLEAR_MASK  0xC3FBu
/* fatal OB errors: OPTVERR|FASTERR|PGSERR|SIZERR|PGAERR|WRPERR|PROGERR|OPERR */
#define OB_ERR_MASK      0x82FBu

/* Unlock keys */
#define P_FKEY1  0x45670123u
#define P_FKEY2  0xCDEF89ABu
#define P_OKEY1  0x08192A3Bu
#define P_OKEY2  0x4C5D6E7Fu

/* G431 factory OPTR with RDP=0xAA (BOR/nBOOT defaults preserved) */
#define G431_OPTR_DEFAULT  0xFFEFF8AAu

/* WRP disabled: STRT(bits[6:0])=0x7F > END(bits[22:16])=0x00 */
#define WRP_DISABLED       0x0000007Fu

/* STM32G4 unique ID */
#define STM32_UID_BASE     0x1FFF7590u

extern void dap_dump_option_bytes(const char *label);

static const char *TAG = "STM";

static inline uint32_t p_millis(void) {
    return (uint32_t)(esp_timer_get_time() / 1000);
}

/* ── Low-level helpers ───────────────────────────────────────── */
/* ------------------------------------------------------------ */
/*  Переподключение после OBL_LAUNCH.
 *
 *  При переходе RDP 0xAA → 0xBB чип уходит в Level 1, и обычный
 *  halt запрос не работает — AHB заблокирован, ядро в HardFault
 *  на пустом флеше. Нужен vector catch.
 *
 *  При переходе RDP 0xBB → 0xAA чип делает mass erase + reload OB,
 *  AHB после reload доступен. Достаточно мягкого reconnect.
 *
 *  ВАЖНО: SYSRESETREQ в vector catch допустим ТОЛЬКО ПОСЛЕ того, 
 *  как чип физически закоммитил OB. Поэтому settle_ms должен быть
 *  достаточно длинным.
 * ------------------------------------------------------------ */
static bool reconnect_after_obl_launch(int settle_ms, bool need_vector_catch) {
    dap_disconnect();
    vTaskDelay(pdMS_TO_TICKS(settle_ms));

    if (!ada_begin(DAP_CONFIG_SWCLK_PIN, DAP_CONFIG_SWDIO_PIN,
                   DAP_CONFIG_nRESET_PIN)) {
        ESP_LOGE(TAG, "reconnect: ada_begin failed");
        return false;
    }
    if (!ada_targetConnect(DAP_CONFIG_DEFAULT_CLOCK)) {
        ESP_LOGE(TAG, "reconnect: ada_targetConnect failed");
        return false;
    }

    dap_setup_clock(2);
    dap_transfer_configure(8, 1024, 1024);

    if (need_vector_catch) {
        /* Чип возможно в Level 1 — ядро в HardFault на пустом флеше,
         * AHB заблокирован. Нужно поймать через vector catch. */
        ESP_LOGI(TAG, "reconnect: using vector catch (chip likely in Level 1)");
        if (!stm_halt_at_reset_vector()) {
            ESP_LOGE(TAG, "reconnect: vector catch failed");
            return false;
        }
    } else {
        /* Чип в Level 0 после mass erase. Обычный halt-запрос. */
        ESP_LOGI(TAG, "reconnect: using simple halt (chip in Level 0)");
        dap_write_word(0xE000EDF0u, 0xA05F0003u);
        vTaskDelay(pdMS_TO_TICKS(50));

        uint32_t dhcsr = dap_read_word(0xE000EDF0u);
        if (!(dhcsr & (1u << 17))) {
            ESP_LOGW(TAG, "reconnect: core not halted, DHCSR=0x%08x — continuing",
                     (unsigned)dhcsr);
        }
    }

    return true;
}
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
/* ------------------------------------------------------------ */
/*  Ожидание сброса BSY (бит 16 в FLASH_SR).
 *  vTaskDelay(1) в каждой итерации — обязательно, иначе блокируем
 *  idle-task и сработает task watchdog через ~5 секунд.
 * ------------------------------------------------------------ */
static bool wait_bsy_with_yield(uint32_t timeout_ms, const char *what) {
    uint32_t start = esp_timer_get_time()/1000;
    while (1) {
        uint32_t sr = dap_read_word(P_FLASH_SR);
        if (!(sr & (1u << 16))) {
            return true;     /* BSY сброшен */
        }
        if (esp_timer_get_time()/1000 - start > timeout_ms) {
            ESP_LOGE(TAG, "[%s] BSY timeout, SR=0x%08x", what, (unsigned)sr);
            return false;
        }
        vTaskDelay(1);       /* критично — yield для idle */
    }
}
/* Full disconnect + reconnect + vector-catch halt (catches core before first instruction). */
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

/* ── Phase helpers ───────────────────────────────────────────── */

/* ------------------------------------------------------------ */
/*  Phase 1: записать PCROP в disabled-state с PCROP_RDP=1.
 *  
 *  В одной OB-транзакции:
 *  - PCROP1SR=0x7FFF (STRT max, disabled)
 *  - PCROP1ER=0x80000000 (END=0, PCROP_RDP=1)
 *  - OPTR, WRP — оставляем как были
 *  
 *  При RDP=0 это допустимая операция, потому что мы устанавливаем
 *  PCROP_RDP=1 (готовность к снятию через regression) одновременно
 *  с приведением PCROP в disabled.
 * ------------------------------------------------------------ */
static bool phase_set_pcrop_rdp(void) {
    ESP_LOGI(TAG, "phase1: set PCROP disabled + PCROP_RDP=1");

    /* Прочитать текущий shadow для OPTR и WRP — их не меняем */
    uint32_t cur_optr  = dap_read_word(P_FLASH_OPTR);
    uint32_t cur_wrp1a = dap_read_word(P_FLASH_WRP1AR);
    uint32_t cur_wrp1b = dap_read_word(P_FLASH_WRP1BR);

    ESP_LOGI(TAG, "phase1 shadow before: OPTR=%08x WRP1A=%08x WRP1B=%08x",
             (unsigned)cur_optr, (unsigned)cur_wrp1a, (unsigned)cur_wrp1b);

    /* Unlock FLASH + OB */
    if (!flash_unlock_with_check()) {
        ESP_LOGE(TAG, "phase1: unlock failed");
        return false;
    }

    /* Очистка stale SR */
    uint32_t sr = dap_read_word(P_FLASH_SR);
    if (sr & P_SR_CLEAR_MASK) {
        dap_write_word(P_FLASH_SR, sr & P_SR_CLEAR_MASK);
    }

    /* Запись OB: PCROP в disabled с PCROP_RDP=1, остальное как было */
    dap_write_word(P_FLASH_OPTR,     cur_optr);
    dap_write_word(P_FLASH_PCROP1SR, 0xFFFF7FFFu);   /* STRT=0x7FFF */
    dap_write_word(P_FLASH_PCROP1ER, 0x80000000u);   /* END=0, PCROP_RDP=1 */
    dap_write_word(P_FLASH_WRP1AR,   cur_wrp1a);
    dap_write_word(P_FLASH_WRP1BR,   cur_wrp1b);

    /* OPTSTRT — read-modify-write, БЕЗ установки LOCK/OPTLOCK */
    uint32_t cr = dap_read_word(P_FLASH_CR);
    dap_write_word(P_FLASH_CR, cr | P_CR_OPTSTRT);

    if (!wait_bsy_with_yield(5000, "phase1-OPTSTRT")) {
        return false;
    }

    sr = dap_read_word(P_FLASH_SR);
    ESP_LOGI(TAG, "phase1: after OPTSTRT SR=0x%08x", (unsigned)sr);
    if (sr & OB_ERR_MASK) {
        ESP_LOGE(TAG, "phase1: OPTSTRT errors, SR=0x%08x", (unsigned)sr);
        return false;
    }

    /* Лог состояния перед OBL_LAUNCH — это shadow, должно соответствовать тому, что записали */
    ESP_LOGI(TAG, "phase1 pre-OBL_LAUNCH: OPTR=%08x PCSR=%08x PCER=%08x",
             (unsigned)dap_read_word(P_FLASH_OPTR),
             (unsigned)dap_read_word(P_FLASH_PCROP1SR),
             (unsigned)dap_read_word(P_FLASH_PCROP1ER));

    /* OBL_LAUNCH — read-modify-write, БЕЗ повторной установки LOCK/OPTLOCK!
     * OBL_LAUNCH должен быть записан при OPTLOCK=0 и LOCK=0, иначе он
     * не имеет права применить OB в физику. */
    cr = dap_read_word(P_FLASH_CR);
    ESP_LOGI(TAG, "phase1: CR before OBL_LAUNCH=0x%08x (LOCK=%u OPTLOCK=%u)",
             (unsigned)cr,
             (unsigned)((cr >> 31) & 1),
             (unsigned)((cr >> 30) & 1));
    
    dap_write_word(P_FLASH_CR, cr | P_CR_OBL_LAUNCH);
    /* Чип ушёл в internal reset с применением новых OB.
     * Линк рвётся, дальше нужен reconnect. */

    return true;
}

/* ------------------------------------------------------------ */
/*  Сменить RDP в FLASH_OPTR на new_rdp (0xBB или 0xAA).
 *
 *  Записывает все 5 OB-регистров со значениями из shadow,
 *  меняя только младший байт OPTR. После OBL_LAUNCH делает
 *  правильный reconnect под новый уровень защиты.
 *
 *  Не верифицирует post-OPTR через AHB — это бессмысленно, если
 *  чип перешёл в Level 1 (AHB заблокирован). Результат проверим
 *  в финальной валидации после полной регрессии.
 * ------------------------------------------------------------ */
static bool phase_change_rdp(uint8_t new_rdp, const char *phase_name) {
    ESP_LOGI(TAG, "%s: RDP→0x%02x", phase_name, new_rdp);

    /* Прочитать shadow */
    uint32_t cur_optr  = dap_read_word(P_FLASH_OPTR);
    uint32_t cur_pcsr  = dap_read_word(P_FLASH_PCROP1SR);
    uint32_t cur_pcer  = dap_read_word(P_FLASH_PCROP1ER);
    uint32_t cur_wrp1a = dap_read_word(P_FLASH_WRP1AR);
    uint32_t cur_wrp1b = dap_read_word(P_FLASH_WRP1BR);

    ESP_LOGI(TAG, "%s shadow: OPTR=%08x PCSR=%08x PCER=%08x WRP1A=%08x WRP1B=%08x",
             phase_name,
             (unsigned)cur_optr, (unsigned)cur_pcsr, (unsigned)cur_pcer,
             (unsigned)cur_wrp1a, (unsigned)cur_wrp1b);

    /* Меняем только младший байт OPTR */
    uint32_t new_optr = (cur_optr & 0xFFFFFF00u) | new_rdp;

    /* Unlock */
    if (!flash_unlock_with_check()) {
        ESP_LOGE(TAG, "%s: unlock failed", phase_name);
        return false;
    }

    /* Очистка stale SR */
    uint32_t sr = dap_read_word(P_FLASH_SR);
    if (sr & 0xC3FBu) {
        dap_write_word(P_FLASH_SR, sr & 0xC3FBu);
    }

    /* Запись всех 5 OB-регистров */
    dap_write_word(P_FLASH_OPTR,     new_optr);
    dap_write_word(P_FLASH_PCROP1SR, cur_pcsr);
    dap_write_word(P_FLASH_PCROP1ER, cur_pcer);
    dap_write_word(P_FLASH_WRP1AR,   cur_wrp1a);
    dap_write_word(P_FLASH_WRP1BR,   cur_wrp1b);

    /* OPTSTRT */
    uint32_t cr = dap_read_word(P_FLASH_CR);
    dap_write_word(P_FLASH_CR, cr | (1u << 17));

    if (!wait_bsy_with_yield(5000, phase_name)) {
        return false;
    }

    sr = dap_read_word(P_FLASH_SR);
    if (sr & 0x82FBu) {
        ESP_LOGE(TAG, "%s: OPTSTRT failed, SR=0x%08x", phase_name, (unsigned)sr);
        return false;
    }

    /* Лог состояния перед OBL_LAUNCH (это shadow, не физика) */
    ESP_LOGI(TAG, "%s pre-OBL_LAUNCH: OPTR=%08x PCSR=%08x PCER=%08x",
             phase_name,
             (unsigned)dap_read_word(P_FLASH_OPTR),
             (unsigned)dap_read_word(P_FLASH_PCROP1SR),
             (unsigned)dap_read_word(P_FLASH_PCROP1ER));

    /* OBL_LAUNCH */
    cr = dap_read_word(P_FLASH_CR);
    dap_write_word(P_FLASH_CR, cr | (1u << 27));
    /* Чип уходит в internal reset, линк рвётся */

    /* Reconnect под новый уровень защиты:
     * - new_rdp=0xBB → переход в Level 1, нужен vector catch, 1000мс settle
     * - new_rdp=0xAA → переход в Level 0 (с mass erase), мягкий halt, 1500мс
     */
    bool need_vector_catch = (new_rdp == 0xBB);
    int  settle = (new_rdp == 0xAA) ? 1500 : 1000;

    if (!reconnect_after_obl_launch(settle, need_vector_catch)) {
        ESP_LOGE(TAG, "%s: reconnect failed", phase_name);
        return false;
    }

    /* НЕ проверяем post_optr через AHB здесь.
     * В Level 1 это вернёт нули, что не отражает реальное физическое
     * состояние OB. Результат всей регрессии проверим в validate_factory_state. */
    ESP_LOGI(TAG, "%s: phase complete (verification deferred to final validation)",
             phase_name);

    return true;
}

/* ── Regression paths ────────────────────────────────────────── */

/* Level 0 with active PCROP/WRP: 3-phase RDP cycle 0→1→0. */
static bool perform_full_regression(void) {
    uint32_t p1er, optr;

    /* Phase 1: set PCROP_RDP=1 unless already done from a previous run */
    p1er = dap_read_word(P_FLASH_PCROP1ER);
    if (!(p1er & (1u << 31))) {
        if (!phase_set_pcrop_rdp()) return false;
        vTaskDelay(pdMS_TO_TICKS(500));
        if (!reconnect_and_halt()) return false;

        p1er = dap_read_word(P_FLASH_PCROP1ER);
        ESP_LOGI(TAG, "phase1 post: PCROP1ER=0x%08x PCROP1SR=0x%08x",
                 (unsigned)p1er, (unsigned)dap_read_word(P_FLASH_PCROP1SR));
        if (!(p1er & (1u << 31))) {
            ESP_LOGE(TAG, "phase1 failed: PCROP_RDP not set");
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

    /* Phase 3: RDP 0xBB → 0xAA (triggers mass erase) */
    if (!phase_change_rdp(0xAAu, "1->0")) return false;
    vTaskDelay(pdMS_TO_TICKS(1000));
    if (!reconnect_and_halt()) return false;

    return true;
}


/* ------------------------------------------------------------ */
/*  Мягкий reconnect — БЕЗ SYSRESETREQ.
 *  Используется после OBL_LAUNCH, когда:
 *  - чип уже сам сделал internal reset с применением OB
 *  - физический коммит мог ещё продолжаться
 *  - наш дополнительный reset мог бы прервать коммит
 *
 *  Просто переустанавливаем SWD-линк и пытаемся halt через DHCSR.
 *  Если ядро уже в Level 0 с пустым флешем — оно в HardFault,
 *  но AHB всё ещё доступен (debug-режим включён до полного отключения).
 * ------------------------------------------------------------ */
static bool reconnect_after_obl_launch_soft(void) {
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

    /* Сразу halt-запрос — пока debug ещё активен после OBL_LAUNCH reset */
    dap_write_word(0xE000EDF0u, 0xA05F0003u);
    vTaskDelay(pdMS_TO_TICKS(20));

    /* Очистить любые sticky-FAULT'ы от HardFault loop'а */
    dap_clear_sticky();

    uint32_t dhcsr = dap_read_word(0xE000EDF0u);
    ESP_LOGI(TAG, "soft reconnect: DHCSR=0x%08x", (unsigned)dhcsr);

    return true;
}


/* ------------------------------------------------------------ */
/*  Прямая регрессия из Level 1 в Level 0.
 *
 *  Предусловие: ядро уже halt'нуто (вызывающий обеспечил).
 *  AHB-AP может быть в sticky-error состоянии после неудачных
 *  чтений system memory — очищаем sticky перед началом.
 *
 *  В Level 1 чтение AHB-AP в защищённые регионы блокировано:
 *  UID, system memory, main flash — нули. Но FLASH peripheral
 *  (0x40022000) доступен. Используем factory defaults для OB,
 *  не пытаясь читать shadow через AHB.
 * ------------------------------------------------------------ */
static bool perform_direct_regression(void) {
    ESP_LOGW(TAG, "direct_regression: Level 1 → Level 0");

    /* Очистить sticky-биты DP — после диагностики в Level 1 могли
     * накопиться FAULT'ы от чтения недоступных регионов. */
    dap_clear_sticky();

    /* Unlock: KEYR + OPTKEYR */
    dap_write_word(P_FLASH_KEYR,    0x45670123u);
    dap_write_word(P_FLASH_KEYR,    0xCDEF89ABu);
    dap_write_word(P_FLASH_OPTKEYR, 0x08192A3Bu);
    dap_write_word(P_FLASH_OPTKEYR, 0x4C5D6E7Fu);

    /* Прочитать CR — должен быть с LOCK=0, OPTLOCK=0.
     * CR=0 — валидное unlocked-состояние, НЕ ошибка. */
    uint32_t cr = dap_read_word(P_FLASH_CR);
    ESP_LOGI(TAG, "direct_regression: after unlock CR=0x%08x (LOCK=%u OPTLOCK=%u)",
             (unsigned)cr,
             (unsigned)((cr >> 31) & 1),
             (unsigned)((cr >> 30) & 1));

    if (cr & ((1u << 31) | (1u << 30))) {
        ESP_LOGE(TAG, "direct_regression: unlock failed");
        return false;
    }

    /* Очистка stale SR */
    uint32_t sr = dap_read_word(P_FLASH_SR);
    if (sr & 0xC3FBu) {
        dap_write_word(P_FLASH_SR, sr & 0xC3FBu);
    }

    /* Factory defaults для G431. В Level 1 AHB к OB-shadow не пускает,
     * читать текущее значение бесполезно — используем чистые дефолты. */
    const uint32_t default_optr   = 0xFFEFF8AAu;
    const uint32_t default_pcsr   = 0xFFFF7FFFu;
    const uint32_t default_pcer   = 0x00000000u;
    const uint32_t default_wrp1a  = 0xFF00FF00u;
    const uint32_t default_wrp1b  = 0xFF00FF00u;

    ESP_LOGI(TAG, "direct_regression: writing factory defaults — "
                  "OPTR=%08x PCSR=%08x PCER=%08x WRP1A=%08x WRP1B=%08x",
             (unsigned)default_optr, (unsigned)default_pcsr,
             (unsigned)default_pcer, (unsigned)default_wrp1a,
             (unsigned)default_wrp1b);

    dap_write_word(P_FLASH_OPTR,     default_optr);
    dap_write_word(P_FLASH_PCROP1SR, default_pcsr);
    dap_write_word(P_FLASH_PCROP1ER, default_pcer);
    dap_write_word(P_FLASH_WRP1AR,   default_wrp1a);
    dap_write_word(P_FLASH_WRP1BR,   default_wrp1b);

    /* OPTSTRT (read-modify-write CR) */
    cr = dap_read_word(P_FLASH_CR);
    dap_write_word(P_FLASH_CR, cr | (1u << 17));

    if (!wait_bsy_with_yield(5000, "direct_regression-OPTSTRT")) {
        return false;
    }

    sr = dap_read_word(P_FLASH_SR);
    ESP_LOGI(TAG, "direct_regression: after OPTSTRT SR=0x%08x", (unsigned)sr);
    if (sr & 0x82FBu) {
        ESP_LOGE(TAG, "direct_regression: OPTSTRT errors, SR=0x%08x", (unsigned)sr);
        return false;
    }

    /* OBL_LAUNCH — запустит mass erase (regression 0xBB→0xAA) + reset */
    ESP_LOGI(TAG, "direct_regression: launching OBL_LAUNCH (mass erase + RDP regression)");
    cr = dap_read_word(P_FLASH_CR);
    dap_write_word(P_FLASH_CR, cr | (1u << 27));

    /* Mass erase + reload OB + reset цикл. Даём с запасом. */
//    ESP_LOGI(TAG, "direct_regression: waiting 1500ms for mass erase");
//    vTaskDelay(pdMS_TO_TICKS(1500));
    
    
	    /* После OBL_LAUNCH */
	ESP_LOGI(TAG, "direct_regression: waiting 5000ms for full OB commit + mass erase");
	vTaskDelay(pdMS_TO_TICKS(5000));
	
	/* Soft reconnect — без SYSRESETREQ */
	if (!reconnect_after_obl_launch_soft()) {
	    ESP_LOGE(TAG, "soft reconnect failed");
	    return false;
	}
    
    

    /* Reconnect: после mass erase флеш=0xFF, ядро при первом запуске
     * уйдёт в HardFault loop (initial SP=0xFFFFFFFF). Нужен vector catch. */
    /*if (!reconnect_after_obl_launch(500, true)) {
        ESP_LOGE(TAG, "direct_regression: reconnect after mass erase failed");
        return false;
    }*/

    ESP_LOGI(TAG, "direct_regression: complete");
    return true;
}
/* ── Validation ──────────────────────────────────────────────── */

static bool validate_factory_state(void) {
    uint32_t uid0     = dap_read_word(STM32_UID_BASE);
    uint32_t uid1     = dap_read_word(STM32_UID_BASE + 4u);
    uint32_t uid2     = dap_read_word(STM32_UID_BASE + 8u);
    uint32_t optr     = dap_read_word(P_FLASH_OPTR);
    uint32_t p1sr     = dap_read_word(P_FLASH_PCROP1SR);
    uint32_t p1er     = dap_read_word(P_FLASH_PCROP1ER);
    uint32_t flash0   = dap_read_word(0x08000000u);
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

    dap_dump_option_bytes("validate_factory_state");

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

static stm_chip_state_t stm_diagnose_internal(void) {
    uint32_t uid0 = dap_read_word(0x1FFF7590u);
    uint32_t uid1 = dap_read_word(0x1FFF7594u);
    uint32_t uid2 = dap_read_word(0x1FFF7598u);

    bool uid_blocked = (uid0 == 0 && uid1 == 0 && uid2 == 0) ||
                       (uid0 == 0xFFFFFFFFu && uid1 == 0xFFFFFFFFu);

    ESP_LOGI(TAG, "Diag: UID=%08x-%08x-%08x blocked=%d",
             (unsigned)uid0, (unsigned)uid1, (unsigned)uid2, uid_blocked);

    if (uid_blocked) {
        /* AHB к system memory заблокирован — возможно Level 1 или Level 2.
         * Различить сможем только попыткой регрессии. */
        dap_clear_sticky();   /* очистить FAULT'ы от UID-чтений */
        return STM_STATE_LEVEL1;
    }

    /* Level 0 — читаем OB через peripheral */
    uint32_t optr   = dap_read_word(P_FLASH_OPTR);
    uint32_t p1sr   = dap_read_word(P_FLASH_PCROP1SR);
    uint32_t p1er   = dap_read_word(P_FLASH_PCROP1ER);
    uint32_t wrp1a  = dap_read_word(P_FLASH_WRP1AR);
    uint32_t wrp1b  = dap_read_word(P_FLASH_WRP1BR);

    ESP_LOGI(TAG, "Diag: Level 0 OPTR=%08x PCSR=%08x PCER=%08x WRP1A=%08x WRP1B=%08x",
             (unsigned)optr, (unsigned)p1sr, (unsigned)p1er,
             (unsigned)wrp1a, (unsigned)wrp1b);

    bool pcrop_active = (p1sr & 0x7FFF) <= (p1er & 0x7FFF);
    bool wrp1a_active = (wrp1a & 0x7F) <= ((wrp1a >> 16) & 0x7F);
    bool wrp1b_active = (wrp1b & 0x7F) <= ((wrp1b >> 16) & 0x7F);
    bool rdp_clean    = ((optr & 0xFF) == 0xAA);

    if (rdp_clean && !pcrop_active && !wrp1a_active && !wrp1b_active) {
        return STM_STATE_FACTORY_READY;
    }

    return STM_STATE_LEVEL0_PROTECTED;
}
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

bool stm_reset_to_factory(stm32_target_module_t target) {
    stm_chip_state_t state;
    bool ok = false;

    ESP_LOGI(TAG, "=== stm_reset_to_factory: target=%d ===", (int)target);

    DAP_CONFIG_TARGET(target);

    if (!ada_begin(DAP_CONFIG_SWCLK_PIN, DAP_CONFIG_SWDIO_PIN,
                   DAP_CONFIG_nRESET_PIN)) {
        ESP_LOGE(TAG, "stm_reset_to_factory: ada_begin failed");
        return false;
    }
    if (!ada_targetConnect(DAP_CONFIG_DEFAULT_CLOCK)) {
        ESP_LOGE(TAG, "stm_reset_to_factory: ada_targetConnect failed");
        dap_disconnect();
        return false;
    }

    dap_transfer_configure(8, 1024, 1024);

    /* Vector-catch halt: catches core at reset vector before any code runs.
     * Required for Level 1 where the core may be in a HardFault loop on
     * empty flash — a raw DHCSR halt cannot break out of that state. */
    if (!stm_halt_at_reset_vector()) {
        ESP_LOGE(TAG, "stm_reset_to_factory: cannot halt core at reset vector");
        stm_deselect();
        dap_disconnect();
        return false;
    }

    dap_dump_option_bytes("pre-factory-reset");
    state = stm_diagnose_internal();

    switch (state) {

    case STM_STATE_FACTORY_READY:
        ESP_LOGI(TAG, "Chip already at factory defaults — nothing to do");
        ok = true;
        break;

    case STM_STATE_LEVEL2_LOCKED:
        ESP_LOGE(TAG, "RDP Level 2 — permanently locked");
        ok = false;
        break;

    case STM_STATE_UNREACHABLE:
        ESP_LOGE(TAG, "SWD not responding");
        ok = false;
        break;

    case STM_STATE_LEVEL0_PROTECTED:
        ESP_LOGI(TAG, "Level 0 with active protection — 3-phase regression");
        ok = perform_full_regression();
        if (ok) ok = validate_factory_state();
        break;

    case STM_STATE_LEVEL1:
        ESP_LOGI(TAG, "RDP Level 1 — direct regression");
        ok = perform_direct_regression();
        if (ok && !reconnect_and_halt()) { ok = false; }
        if (ok) ok = validate_factory_state();
        break;

    case STM_STATE_UNKNOWN:
    default:
        ESP_LOGW(TAG, "Unknown state — attempting direct regression");
        ok = perform_direct_regression();
        if (ok && !reconnect_and_halt()) { ok = false; }
        if (ok) ok = validate_factory_state();
        break;
    }

    if (ok)
        ESP_LOGI(TAG, "=== stm_reset_to_factory: SUCCESS ===");
    else
        ESP_LOGE(TAG, "=== stm_reset_to_factory: FAILED ===");

    stm_deselect();
    dap_disconnect();
    return ok;
}

void test_reset_to_factory(void) {
    ESP_LOGI(TAG, "=== test_reset_to_factory start ===");
    bool ok = stm_reset_to_factory(motor);
    ESP_LOGI(TAG, "=== test_reset_to_factory: %s ===", ok ? "SUCCESS" : "FAIL");
}
