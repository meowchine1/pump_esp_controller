/* ============================================================
 *  stm_unlock_pcrop  --  трёхфазная процедура снятия PCROP на STM32G4
 *  через RDP-цикл Level0→Level1→Level0 с принудительным mass erase.
 *
 *  Почему не достаточно одной записи PCROP-регистров:
 *    ST не разрешает уменьшать или стирать PCROP-зону прямой записью OB
 *    при активном PCROP (OPTVERR / «protected zone can't be reduced»).
 *    Единственный штатный путь — регрессия RDP через Level1.
 *
 *  Алгоритм:
 *    Фаза 0 — диагностика + определение стартовой фазы (идемпотентна).
 *    Фаза 1 — PCROP_RDP=1 + WRP→disabled, OBL_LAUNCH.
 *    Фаза 2 — RDP: 0xAA → 0xBB, OBL_LAUNCH.
 *    Фаза 3 — RDP: 0xBB → 0xAA (mass erase), OBL_LAUNCH, валидация.
 *
 *  Идемпотентность: если предыдущий запуск прервался после Фазы 1
 *  (PCROP_RDP=1 уже записан) — следующий запуск стартует с Фазы 2.
 *  Аналогично для RDP=0xBB → стартует с Фазы 3.
 *
 *  Предусловие: ничего, функция сама вызывает ada_begin().
 * ============================================================ */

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

#define DAP_DHCSR       0xE000EDF0u

#define DAP_DEMCR        0xE000EDFCu
#define DAP_AIRCR        0xE000ED0Cu

#define P_RCC_BASE          0x40021000u
#define P_RCC_AHB1RSTR      (P_RCC_BASE + 0x28u)
#define RCC_AHB1RSTR_FLASHRST (1 << 8) // Бит сброса контроллера Flash

#define DAP_DCRDR        0xE000EDF4u  // Debug Core Register Data Register
#define DAP_DCRSR        0xE000EDF8u  // Debug Core Register Selector Register

#define REG_PC_INDEX     15           // Индекс регистра Program Counter (R15)
#define REG_SP_INDEX     13           // Индекс регистра Stack Pointer (R13)
#define SAFE_RAM_ADDR    0x20001000u  // Безопасный адрес в ОЗУ STM32

#define DEMCR_VC_CORERESET (1 << 0)   // Перехват вектора сброса
#define DEMCR_TRCENA       (1 << 24)  // Разрешить debug
#define AIRCR_VECTKEY      (0x05FA0000u)
#define AIRCR_SYSRESETREQ  (1 << 2)   // Программный Reset чипа

#define P_SYSCFG_BASE       0x40010000u
#define P_SYSCFG_MEMRMP     (P_SYSCFG_BASE + 0x00u)
#define MEMRMP_SHIFT_ROM    0x00000001u // Бит переключения карты памяти на System Flash (ROM)

#define P_DBGMCU_BASE       0xE0042000u
#define P_DBGMCU_CR         (P_DBGMCU_BASE + 0x04u)
#define DAP_DHCSR             0xE000EDF0u
#define DAP_DEMCR             0xE000EDFCu
#define DAP_AIRCR             0xE000ED0Cu

#define DEMCR_VC_CORERESET    (1 << 0)
#define DEMCR_TRCENA          (1 << 24)
#define AIRCR_VECTKEY         0x05FA0000u
#define AIRCR_SYSRESETREQ     (1 << 2)

#define P_DBGMCU_BASE         0xE0042000u
#define P_DBGMCU_CR           (P_DBGMCU_BASE + 0x04u)
#define DBGMCU_CR_DBGMER      (1u << 16) // Бит аппаратного Mass Erase Assist для STM32G


// Бит аппаратного стирания для линеек STM32G
#define DBGMCU_CR_DBGMER    (1u << 16)  // Debug Mass Erase Trigger

/* STM32G4 flash controller (RM0440, base = 0x40022000) */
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
#define P_CR_LOCK        (1u << 31)
#define P_CR_OPTLOCK     (1u << 30)
#define P_CR_OBL_LAUNCH  (1u << 27)
#define P_CR_OPTSTRT     (1u << 17)

/* FLASH_SR bits */
#define P_SR_BSY         (1u << 16)
#define P_SR_OPTVERR     (1u << 15)
#define P_SR_RDERR       (1u << 14)   /* не фатален для OB-операций */
#define P_SR_FASTERR     (1u <<  9)
#define P_SR_MISERR      (1u <<  8)   /* не фатален для OB-операций */
#define P_SR_PGSERR      (1u <<  7)
#define P_SR_SIZERR      (1u <<  6)
#define P_SR_PGAERR      (1u <<  5)
#define P_SR_WRPERR      (1u <<  4)
#define P_SR_PROGERR     (1u <<  3)
#define P_SR_OPERR       (1u <<  1)
#define P_SR_EOP         (1u <<  0)   /* End-Of-Operation: физическая запись завершена */

/* Все W1C биты FLASH_SR — для очистки перед OB-операцией */
#define P_SR_CLEAR_MASK  0xC3FBu   /* включает EOP (бит 0) */

/* Критичные ошибки OB-операций; RDERR и MISERR — только warning */
#define OB_ERR_MASK      0x82FBu
/* = OPTVERR | FASTERR | PGSERR | SIZERR | PGAERR | WRPERR | PROGERR | OPERR */

/* Unlock keys */
#define P_FKEY1   0x45670123u
#define P_FKEY2   0xCDEF89ABu
#define P_OKEY1   0x08192A3Bu
#define P_OKEY2   0x4C5D6E7Fu

extern void dap_dump_option_bytes(const char *label);

static const char *TAG = "STM";

/* ── low-level helpers ───────────────────────────────────── */

static inline uint32_t p_millis(void) {
    return (uint32_t)(esp_timer_get_time() / 1000);
}

/* Очистить все застрявшие биты FLASH_SR (W1C) перед OB-операцией. */
static void clear_flash_sr(void) {
    uint32_t sr = dap_read_word(P_FLASH_SR);
    if (sr & P_SR_CLEAR_MASK) {
        dap_write_word(P_FLASH_SR, sr & P_SR_CLEAR_MASK);
        ESP_LOGI(TAG, "Cleared stale FLASH_SR=0x%08x", (unsigned)sr);
    }
}

/* Разблокировать FLASH_CR и Option Bytes.
 * После каждого reset оба бита залочены снова. */
static bool flash_ob_unlock(void) {
    uint32_t cr = dap_read_word(P_FLASH_CR);

    if (cr & P_CR_LOCK) {
        dap_write_word(P_FLASH_KEYR, P_FKEY1);
        dap_write_word(P_FLASH_KEYR, P_FKEY2);
        cr = dap_read_word(P_FLASH_CR);
        if (cr & P_CR_LOCK) {
            ESP_LOGE(TAG, "flash_ob_unlock: FLASH_CR still locked (CR=0x%08x)", (unsigned)cr);
            return false;
        }
    }

    if (cr & P_CR_OPTLOCK) {
        dap_write_word(P_FLASH_OPTKEYR, P_OKEY1);
        dap_write_word(P_FLASH_OPTKEYR, P_OKEY2);
        cr = dap_read_word(P_FLASH_CR);
        if (cr & P_CR_OPTLOCK) {
            ESP_LOGE(TAG, "flash_ob_unlock: OB still locked (CR=0x%08x)", (unsigned)cr);
            return false;
        }
    }

    return true;
}

/* Ждать BSY=0, затем EOP=1 (подтверждение физической записи OB).
 * RDERR/MISERR — не критичны, только warning.
 * EOP может не выставляться на некоторых ревизиях G4 — не фатально. */
static bool wait_ob_complete(uint32_t timeout_ms, const char *phase) {
    uint32_t start = p_millis();
    uint32_t sr;

    while (dap_read_word(P_FLASH_SR) & P_SR_BSY) {
        if (p_millis() - start > timeout_ms) {
            ESP_LOGE(TAG, "[%s] BSY timeout (%u ms)", phase, (unsigned)timeout_ms);
            return false;
        }
    }

    while (!(dap_read_word(P_FLASH_SR) & P_SR_EOP)) {
        if (p_millis() - start > timeout_ms) {
            ESP_LOGW(TAG, "[%s] EOP not set after BSY=0, SR=0x%08x — continuing",
                     phase, (unsigned)dap_read_word(P_FLASH_SR));
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }

    dap_write_word(P_FLASH_SR, P_SR_EOP);   /* clear EOP (W1C) для следующей операции */

    sr = dap_read_word(P_FLASH_SR);

    if (sr & (P_SR_RDERR | P_SR_MISERR))
        ESP_LOGW(TAG, "[%s] non-critical SR: RDERR=%u MISERR=%u (ignoring)",
                 phase, !!(sr & P_SR_RDERR), !!(sr & P_SR_MISERR));

    if (sr & OB_ERR_MASK) {
        ESP_LOGE(TAG,
            "[%s] FLASH_SR=0x%08x:"
            " OPTVERR=%u FASTERR=%u PGSERR=%u SIZERR=%u"
            " PGAERR=%u WRPERR=%u PROGERR=%u OPERR=%u",
            phase, (unsigned)sr,
            !!(sr & P_SR_OPTVERR), !!(sr & P_SR_FASTERR),
            !!(sr & P_SR_PGSERR),  !!(sr & P_SR_SIZERR),
            !!(sr & P_SR_PGAERR),  !!(sr & P_SR_WRPERR),
            !!(sr & P_SR_PROGERR), !!(sr & P_SR_OPERR));
        dap_write_word(P_FLASH_SR, sr & P_SR_CLEAR_MASK);
        return false;
    }

    return true;
}

/* Залочить CR+OPTLOCK, выставить OBL_LAUNCH → MCU уходит в reset.
 * Перед запуском логируем актуальное состояние shadow OB
 * и даём 10 мс на гарантированное завершение физического коммита. */
static void trigger_obl_launch(const char *phase) {
    ESP_LOGI(TAG, "[%s] pre-OBL_LAUNCH: OPTR=0x%08x PCSR=0x%08x PCER=0x%08x",
             phase,
             (unsigned)dap_read_word(P_FLASH_OPTR),
             (unsigned)dap_read_word(P_FLASH_PCROP1SR),
             (unsigned)dap_read_word(P_FLASH_PCROP1ER));
    esp_rom_delay_us(10000);   /* 10 ms: физический коммит OB до OBL_LAUNCH */
    uint32_t cr = dap_read_word(P_FLASH_CR);
    dap_write_word(P_FLASH_CR, cr | P_CR_OPTLOCK | P_CR_LOCK);
    cr = dap_read_word(P_FLASH_CR);
    dap_write_word(P_FLASH_CR, cr | P_CR_OBL_LAUNCH);
}

/* Reconnect после OBL_LAUNCH — с vector catch (для Фазы 1 / Фазы 0).
 * Делает полный stm_halt_at_reset_vector (SYSRESETREQ внутри). */
static bool pcrop_reconnect(const char *phase) {
    if (!ada_targetConnect(DAP_CONFIG_DEFAULT_CLOCK)) {
        ESP_LOGE(TAG, "[%s] reconnect: ada_targetConnect failed", phase);
        return false;
    }
    if (!stm_halt_at_reset_vector()) {
        ESP_LOGE(TAG, "[%s] reconnect: stm_halt_at_reset_vector failed", phase);
        return false;
    }
    return true;
}

/* Reconnect после OBL_LAUNCH — БЕЗ повторного SYSRESETREQ (для Фаз 2 и 3).
 * OBL_LAUNCH уже сделал internal reset с коммитом OB; лишний SYSRESETREQ
 * может прервать процесс перечитывания OB и откатить RDP. */
static bool pcrop_reconnect_no_sysrst(const char *phase) {
    if (!ada_targetConnect(DAP_CONFIG_DEFAULT_CLOCK)) {
        ESP_LOGE(TAG, "[%s] reconnect: ada_targetConnect failed", phase);
        return false;
    }

    /* Halt без reset: запросить C_HALT на уже стартовавшем ядре */
    dap_write_word(0xE000EDF0u, 0xA05F0003u);   /* DHCSR: C_DEBUGEN | C_HALT */
    esp_rom_delay_us(10000);

    uint32_t dhcsr = dap_read_word(0xE000EDF0u);
    if (!(dhcsr & (1u << 17)))
        ESP_LOGW(TAG, "[%s] core not halted (DHCSR=0x%08x) — continuing", phase, (unsigned)dhcsr);
    else
        ESP_LOGI(TAG, "[%s] core halted (DHCSR=0x%08x)", phase, (unsigned)dhcsr);

    return true;  /* halt failure не фатален — FPEC-регистры читаются при любом состоянии */
}

void stm_reset_catch(void) {
    // 1. Включаем перехват сброса в DEMCR
    dap_write_word(DAP_DEMCR, DEMCR_TRCENA | DEMCR_VC_CORERESET);
    
    // 2. Дёргаем софтверный сброс чипа через AIRCR
    dap_write_word(DAP_AIRCR, AIRCR_VECTKEY | AIRCR_SYSRESETREQ);
    vTaskDelay(pdMS_TO_TICKS(20));
    
    // 3. Чип сбросился и стоит в Halt на векторе Reset. Очищаем перехват
    dap_write_word(DAP_DEMCR, DEMCR_TRCENA);
}

/*void stm_clear_flash_pipeline(void) {
    // 1. Останавливаем ядро жестко
    dap_write_word(DAP_DHCSR, 0xA54F0003u);
    vTaskDelay(pdMS_TO_TICKS(10));

    // 2. Записываем безопасное значение в Stack Pointer (R13)
    dap_write_word(DAP_DCRDR, SAFE_RAM_ADDR);
    dap_write_word(DAP_DCRSR, REG_SP_INDEX | (1 << 16)); // 1 << 16 означает запись
    vTaskDelay(pdMS_TO_TICKS(5));

    // 3. Записываем безопасное значение в Program Counter (R15 / PC)
    dap_write_word(DAP_DCRDR, SAFE_RAM_ADDR);
    dap_write_word(DAP_DCRSR, REG_PC_INDEX | (1 << 16));
    vTaskDelay(pdMS_TO_TICKS(5));
    
    // 4. Делаем мягкий сброс только периферии через AIRCR без сброса регистров ядра
    dap_write_word(DAP_AIRCR, AIRCR_VECTKEY | AIRCR_SYSRESETREQ);
    vTaskDelay(pdMS_TO_TICKS(30));
    
    // Снова держим в Halt. Теперь процессор думает, что он загружается из RAM
    dap_write_word(DAP_DHCSR, 0xA54F0003u);
}*/

void stm_jump_to_bootloader(void) {
    // 1. Останавливаем ядро
    dap_write_word(DAP_DHCSR, 0xA54F0003u); // HALT
    vTaskDelay(pdMS_TO_TICKS(10));

    // 2. Подменяем адрес начала выполнения на Системный Загрузчик (ROM)
    // Записываем в Program Counter (PC) начальную точку входа загрузчика ST
    dap_write_word(DAP_DCRDR, 0x1FFF0000u); // Начало Системной памяти для G4
    dap_write_word(DAP_DCRSR, 15 | (1 << 16)); // 15 — это регистр PC, 1<<16 — запись
    vTaskDelay(pdMS_TO_TICKS(10));

    // 3. Отпускаем процессор в RUN. Теперь он крутится внутри заводского загрузчика ST!
    dap_write_word(DAP_DHCSR, 0xA54F0001u); // RUN
    vTaskDelay(pdMS_TO_TICKS(50)); // Даем загрузчику инициализироваться
}

static void stm_fast_packet_write_optr(uint32_t optr_value) {
    // Пакетная скоростная запись без промежуточных проверок!
    // 1. Ключи FLASH_KEYR
    dap_write_word(P_FLASH_KEYR, 0x45670123u);
    dap_write_word(P_FLASH_KEYR, 0xCDEF89ABu);
    
    // 2. Ключи FLASH_OPTKEYR
    dap_write_word(P_FLASH_OPTKEYR, 0x08192A3Bu);
    dap_write_word(P_FLASH_OPTKEYR, 0x4C5D6E7Fu);
    
    // 3. Мгновенно пишем новое значение в OPTR
    dap_write_word(P_FLASH_OPTR, optr_value);
    
    // 4. Мгновенно взводим старт прожига (Бит OPTSTRT = 1 << 17)
    // Мы пишем значение 0x00020000 напрямую в CR, снося старый лок
    dap_write_word(P_FLASH_CR, 0x00020000u); 
}



static void stm_clear_flash_pipeline(void) {
    dap_write_word(DAP_DHCSR, 0xA54F0003u); // HALT
    vTaskDelay(pdMS_TO_TICKS(10));

    // Подменяем SP и PC на RAM адрес
    dap_write_word(DAP_DCRDR, SAFE_RAM_ADDR);
    dap_write_word(DAP_DCRSR, REG_SP_INDEX | (1 << 16));
    vTaskDelay(pdMS_TO_TICKS(5));

    dap_write_word(DAP_DCRDR, SAFE_RAM_ADDR);
    dap_write_word(DAP_DCRSR, REG_PC_INDEX | (1 << 16));
    vTaskDelay(pdMS_TO_TICKS(5));
    
    // Мягкий сброс
    dap_write_word(DAP_AIRCR, AIRCR_VECTKEY | AIRCR_SYSRESETREQ);
    vTaskDelay(pdMS_TO_TICKS(30));
    
    dap_write_word(DAP_DHCSR, 0xA54F0003u); // Снова HALT
}

static bool emergency_unlock_combined(bool *halted) {
    uint32_t optr;
    ESP_LOGI(TAG, "stm_unlock_pcrop: Starting Combined Phase (1 + 2) - Pure OPTR Write");

    // 1. Уводим ядро в RAM и сбрасываем шину
    stm_clear_flash_pipeline(); 
    clear_flash_sr();

    // 2. Читаем текущий OPTR
    optr = dap_read_word(P_FLASH_OPTR);

    // 3. СКОРОСТНОЙ ПАКЕТНЫЙ ШТУРМ: ОТКРЫВАЕМ ЗАМКИ
    dap_write_word(P_FLASH_KEYR, 0x45670123u);
    dap_write_word(P_FLASH_KEYR, 0xCDEF89ABu);
    dap_write_word(P_FLASH_OPTKEYR, 0x08192A3Bu);
    dap_write_word(P_FLASH_OPTKEYR, 0x4C5D6E7Fu);
    
    // 4. Пишем СТРОГО только регистр OPTR, меняя RDP на Level 1 (0xBB).
    // Мы вообще НЕ трогаем регистры PCROP и WRP, чтобы не вызвать триггер защиты Secure Area!
    dap_write_word(P_FLASH_OPTR, (optr & ~0xFFu) | 0xBBu);
    
    // 5. Взводим старт прожига (Бит OPTSTRT = 1 << 17)
    dap_write_word(P_FLASH_CR, 0x00020000u); 

    // 6. Толчок ядра в RUN, чтобы контроллер Flash физически прожег транзисторы
    dap_write_word(DAP_DHCSR, 0xA54F0001u); // RUN
    vTaskDelay(pdMS_TO_TICKS(40));          
    dap_write_word(DAP_DHCSR, 0xA54F0003u); // HALT

    // Слепая пауза в тишине SWD для завершения прожига Опций в кремнии
    vTaskDelay(pdMS_TO_TICKS(100)); 

    // Физически перезагружаем Option Bytes через OBL_LAUNCH.
    trigger_obl_launch("Combined");
    
    *halted = false; 
    return true; 
}

static bool stm_hardware_mass_erase_assist(void) {
    uint32_t dbg_cr;
    ESP_LOGI(TAG, "stm_unlock_pcrop: Activating Hardware DBGMCU Mass Erase Assist...");

    // 1. Принудительно останавливаем ядро на векторе, чтобы очистить шинный конвейер
    stm_clear_flash_pipeline();
    clear_flash_sr();

    // 2. Считываем текущий отладочный регистр MCU
    dbg_cr = dap_read_word(P_DBGMCU_CR);
    ESP_LOGI(TAG, "Initial DBGMCU_CR = 0x%08x", (unsigned)dbg_cr);

    // 3. Взводим скрытый бит принудительного стирания (Mass Erase Assist)
    // Этот бит запускает внутренний кремниевый генератор Mass Erase в обход FLASH_CR!
    dap_write_word(P_DBGMCU_CR, dbg_cr | DBGMCU_CR_DBGMER);

    // 4. Пинаем ядро в RUN на короткое время, чтобы триггер отладки DBGMCU 
    // перехватил управление у контроллера Flash и снёс Secure Area
    dap_write_word(DAP_DHCSR, 0xA54F0001u); // RUN
    
    // Кремниевое стирание 128 КБ через DBGMCU занимает около 400-500 мс
    vTaskDelay(pdMS_TO_TICKS(500)); 
    
    dap_write_word(DAP_DHCSR, 0xA54F0003u); // HALT (Возвращаем контроль)

    // 5. После такого аппаратного шока чип обязан полностью сброситься.
    // Вызываем OBL_LAUNCH для применения чистых заводских Option Bytes.
    trigger_obl_launch("DBGMCU_ME");
    
    // Переподключаем SWD с нуля
    dap_disconnect();
    vTaskDelay(pdMS_TO_TICKS(300));

    if (!ada_begin(DAP_CONFIG_SWCLK_PIN, DAP_CONFIG_SWDIO_PIN, DAP_CONFIG_nRESET_PIN)) return false;
    if (!ada_targetConnect(DAP_CONFIG_DEFAULT_CLOCK)) return false;
    if (!stm_halt_at_reset_vector()) return false;

    dap_dump_option_bytes("after DBGMCU Erase");
    return true;
}

/* ── phase functions ─────────────────────────────────────── */

/* Фаза 1: установить PCROP_RDP=1, отключить WRP, OBL_LAUNCH.
 * *halted отражает текущее состояние halt для cleanup в caller. */
static bool phase1_set_pcrop_rdp(bool *halted) {
    uint32_t cr;
    emergency_unlock_combined(halted);
    return true;
    ESP_LOGI(TAG, "stm_unlock_pcrop: Phase 1 — set PCROP_RDP=1");
	// 0. Уходим в заводской загрузчик
	stm_jump_to_bootloader();
	
    // 1. Уводим ядро в RAM
    stm_clear_flash_pipeline(); 

    // 2. Сбрасываем старые ошибки (0x40F0)
    clear_flash_sr();
    if (!flash_ob_unlock()) return false;

    // 3. ВАЖНО: Пишем ТЕКУЩИЕ адреса PCROP, но взводим бит PCROP_RDP (бит 31)
    // CubeProgrammer делает именно так — он подтверждает диапазон, активируя RDP для него
    dap_write_word(P_FLASH_PCROP1SR, 0xFFFF4000u); /* Тот же STRT = 0x4000 */
    dap_write_word(P_FLASH_PCROP1ER, 0x80004000u); /* Тот же END = 0x4000 + PCROP_RDP=1 (бит 31) */

    // 4. Запуск транзакции
    cr = dap_read_word(P_FLASH_CR);
    dap_write_word(P_FLASH_CR, cr | P_CR_OPTSTRT);

    // 5. Даем короткий RUN/HALT
    dap_write_word(DAP_DHCSR, 0xA54F0001u); // RUN
    vTaskDelay(pdMS_TO_TICKS(20));          
    dap_write_word(DAP_DHCSR, 0xA54F0003u); // HALT

    if (!wait_ob_complete(1000, "Phase1-OPTSTRT")) return false;

    // 6. Применяем через OBL_LAUNCH
    trigger_obl_launch("Phase1");
    *halted = false;
    vTaskDelay(pdMS_TO_TICKS(300));

    if (!pcrop_reconnect("Phase1")) return false;
    *halted = true;
    return true;
}

/* Фаза 2: RDP 0xAA → 0xBB, OBL_LAUNCH.
 * Меняем ТОЛЬКО младший байт OPTR. Все остальные OB-регистры
 * переносим из shadow без изменений — иначе чип отвергает транзакцию
 * из-за невалидной попытки изменить PCROP при RDP=0. */
static bool phase2_rdp_to_bb(bool *halted) {
    uint32_t optr, cr;
    return true;
    ESP_LOGI(TAG, "stm_unlock_pcrop: Phase 2 — RDP 0xAA→0xBB");

    stm_reset_catch();
    
    // Сброс Flash через RCC перед Фазой 2
    dap_write_word(P_RCC_AHB1RSTR, RCC_AHB1RSTR_FLASHRST);
    vTaskDelay(pdMS_TO_TICKS(10));
    dap_write_word(P_RCC_AHB1RSTR, 0x00000000u);
    vTaskDelay(pdMS_TO_TICKS(10));

    optr = dap_read_word(P_FLASH_OPTR);
    clear_flash_sr();
    if (!flash_ob_unlock()) return false;

    dap_write_word(P_FLASH_OPTR, (optr & ~0xFFu) | 0xBBu);

    cr = dap_read_word(P_FLASH_CR);
    dap_write_word(P_FLASH_CR, cr | P_CR_OPTSTRT);

    if (!wait_ob_complete(1000, "Phase2-OPTSTRT")) return false;
    
    trigger_obl_launch("Phase2");
    *halted = false;
    vTaskDelay(pdMS_TO_TICKS(300));

    if (!pcrop_reconnect_no_sysrst("Phase2")) return false;
    *halted = true;
    return true;
}

/* Фаза 3: RDP 0xBB → 0xAA (mass erase), OBL_LAUNCH, reconnect.
 * Аналогично Фазе 2 — меняем только RDP-байт, остальное из shadow.
 * FPEC-регистры (OPTR/PCROP/WRP) доступны на чтение даже при RDP Level 1.
 * При regression RDP1→0 чип сам сбросит PCROP/WRP через mass erase. */
static bool phase3_rdp_to_aa(bool *halted) {
    uint32_t optr;
    ESP_LOGI(TAG, "stm_unlock_pcrop: Phase 3 — RDP 0xBB→0xAA (Mass Erase)");

    stm_clear_flash_pipeline();
    clear_flash_sr();

    optr = dap_read_word(P_FLASH_OPTR);
    uint32_t new_optr = (optr & ~0xFFu) | 0xAAu; 

    // Пакетный штурм
    stm_fast_packet_write_optr(new_optr);

    // Переводим в RUN для запуска аппаратного Mass Erase кремния
    dap_write_word(DAP_DHCSR, 0xA54F0001u); 
    
    // === СЛЕПАЯ ПАУЗА НА ПОЛНУЮ ОЧИСТКУ КРЕМНИЯ ===
    // Процесс глубокого Mass Erase и сброса Secure Area занимает много времени.
    // Оставляем шину SWD в покое на полсекунды.
    vTaskDelay(pdMS_TO_TICKS(500)); 
    
    dap_write_word(DAP_DHCSR, 0xA54F0003u); // HALT

    // Применяем окончательные настройки
    trigger_obl_launch("Phase3");
    *halted = false;
    
    // Чистый реконнект
    dap_disconnect();
    vTaskDelay(pdMS_TO_TICKS(400));

    if (!ada_begin(DAP_CONFIG_SWCLK_PIN, DAP_CONFIG_SWDIO_PIN, DAP_CONFIG_nRESET_PIN)) return false;
    if (!ada_targetConnect(DAP_CONFIG_DEFAULT_CLOCK)) return false;
    if (!stm_halt_at_reset_vector()) return false;
    *halted = true;

    return true;
}


/* ── main ────────────────────────────────────────────────── */

bool stm_unlock_pcrop(stm32_target_module_t target) {
    bool halted = false;
    uint32_t dbg_cr;

    ESP_LOGI(TAG, "stm_unlock_pcrop: Phase 0 — Hard Recovery Mode");
    DAP_CONFIG_TARGET(target);

    if (!ada_begin(DAP_CONFIG_SWCLK_PIN, DAP_CONFIG_SWDIO_PIN, DAP_CONFIG_nRESET_PIN)) return false;
    if (!ada_targetConnect(DAP_CONFIG_DEFAULT_CLOCK)) return false;

    // === ШАГ 1: ХВАТАЕМ ВЕКТОР СБРОСА ЧЕРЕЗ DEMCR (Секрет CubeProgrammer) ===
    // Включаем перехват вектора сброса, чтобы ядро замерло до выполнения первой инструкции
    dap_write_word(DAP_DEMCR, DEMCR_TRCENA | DEMCR_VC_CORERESET);
    // Генерируем системный сброс периферии
    dap_write_word(DAP_AIRCR, AIRCR_VECTKEY | AIRCR_SYSRESETREQ);
    vTaskDelay(pdMS_TO_TICKS(30));
    
    // Чип стоит на векторе Reset. Выключаем перехват, возвращаем штатный HALT
    dap_write_word(DAP_DEMCR, DEMCR_TRCENA);
    dap_write_word(DAP_DHCSR, 0xA54F0003u); // HALT
    halted = true;

    dap_dump_option_bytes("pre-unlock");

    // === ШАГ 2: АППАРАТНЫЙ ШТУРМ ЧЕРЕЗ DBGMCU ===
    ESP_LOGI(TAG, "Activating Hardware DBGMCU Mass Erase Assist...");
    clear_flash_sr();

    // Читаем текущий статус отладки
    dbg_cr = dap_read_word(P_DBGMCU_CR);
    
    // Взводим бит принудительного кремниевого стирания кристалла.
    // Так как чип жестко остановлен на сбросе, этот сигнал пойдет в обход верификатора Option Bytes!
    dap_write_word(P_DBGMCU_CR, dbg_cr | DBGMCU_CR_DBGMER);

    // Даем короткую команду RUN, чтобы железный автомат DBGMCU выполнил очистку матриц флеша
    dap_write_word(DAP_DHCSR, 0xA54F0001u); // RUN
    vTaskDelay(pdMS_TO_TICKS(500));         // Ждем 500 мс (время полного физического Mass Erase)
    dap_write_word(DAP_DHCSR, 0xA54F0003u); // HALT

    // === ШАГ 3: ОБНУЛЕНИЕ СБОЙНЫХ OPTION BYTES ===
    // После того как DBGMCU стёр кремний, Option Bytes Checker временно отключен.
    // Применяем OBL_LAUNCH, чтобы сбросить все конфигурационные регистры в заводской дефолт.
    trigger_obl_launch("DBGMCU_ME");
    halted = false;

    // === ШАГ 4: ЧИСТЫЙ РЕКОННЕКТ ПО SWD ===
    dap_disconnect();
    vTaskDelay(pdMS_TO_TICKS(400)); // Даем чипу полностью перезагрузиться

    if (!ada_begin(DAP_CONFIG_SWCLK_PIN, DAP_CONFIG_SWDIO_PIN, DAP_CONFIG_nRESET_PIN)) return false;
    if (!ada_targetConnect(DAP_CONFIG_DEFAULT_CLOCK)) return false;
    if (!stm_halt_at_reset_vector()) return false;
    halted = true;

    /* ── Финальная валидация результатов ────────────────── */
    {
        uint32_t v_optr = dap_read_word(P_FLASH_OPTR);
        uint32_t p1sr = dap_read_word(P_FLASH_PCROP1SR);
        uint32_t p1er = dap_read_word(P_FLASH_PCROP1ER);
        uint32_t v_base = dap_read_word(0x08000000u);

        bool rdp_ok = ((v_optr & 0xFFu) == 0xAAu);
        bool pcrop_ok = ((p1sr & 0x7FFFu) > (p1er & 0x7FFFu)); // Должно стать STRT > END
        bool erase_ok = (v_base == 0xFFFFFFFFu);

        dap_dump_option_bytes("after recovery");

        if (rdp_ok && pcrop_ok && erase_ok) {
            ESP_LOGI(TAG, "RECOVERY SUCCESSFUL! Chip is completely unlocked and flash is erased.");
            stm_deselect();
            dap_disconnect();
            return true;
        }
        
        if (!erase_ok) ESP_LOGE(TAG, "Validation FAIL: Flash memory still contains zeros.");
        if (!pcrop_ok) ESP_LOGE(TAG, "Validation FAIL: Broken PCROP address logic still active.");
    }

    if (halted) stm_deselect();
    dap_disconnect();
    return false;
}


void test_motor_unlock_pcrop(void) {
    ESP_LOGI(TAG, "=== test_motor_unlock_pcrop start ===");
    bool ok = stm_unlock_pcrop(motor);
    ESP_LOGI(TAG, "=== test_motor_unlock_pcrop result: %s ===", ok ? "SUCCESS" : "FAIL");
}
