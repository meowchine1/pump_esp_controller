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
static const char *TAG = "STM";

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

#define FLASH_CR_OPTSTRT      (1u << 17)
#define FLASH_CR_OBL_LAUNCH   (1u << 27)
#define FLASH_SR_ERR_MASK     0x0000C3FAu 

// Пакетный штурм регистров Flash в момент сброса чипа
static void stm_bombard_flash_unlock(uint32_t optr_value) {
    dap_write_word(DAP_AIRCR, AIRCR_VECTKEY | AIRCR_SYSRESETREQ);
    dap_write_word(P_FLASH_KEYR, 0x45670123u);
    dap_write_word(P_FLASH_KEYR, 0xCDEF89ABu);
    dap_write_word(P_FLASH_OPTKEYR, 0x08192A3Bu);
    dap_write_word(P_FLASH_OPTKEYR, 0x4C5D6E7Fu);
    dap_write_word(P_FLASH_OPTR, optr_value);
    dap_write_word(P_FLASH_CR, FLASH_CR_OPTSTRT); 
}

// Стандартное стирание флеша для незаблокированного чипа (подготовка к Firmware)
static bool stm_standard_mass_erase(void) {
    uint32_t cr;
    // Разблокируем Flash
    dap_write_word(P_FLASH_KEYR, 0x45670123u);
    dap_write_word(P_FLASH_KEYR, 0xCDEF89ABu);
    
    // Очищаем старые ошибки и взводим биты Mass Erase (MER1 + MER2 для G4)
    dap_write_word(P_FLASH_SR, FLASH_SR_ERR_MASK);
    cr = dap_read_word(P_FLASH_CR);
    
    // Бит MER1 (бит 2) и биты стирания страниц
    dap_write_word(P_FLASH_CR, cr | (1u << 2)); 
    
    // Запускаем стирание (Бит STRT = бит 16)
    cr = dap_read_word(P_FLASH_CR);
    dap_write_word(P_FLASH_CR, cr | (1u << 16));
    
    // Даем процессору стереть память в RUN
    dap_write_word(DAP_DHCSR, 0xA54F0001u); 
    vTaskDelay(pdMS_TO_TICKS(400));
    dap_write_word(DAP_DHCSR, 0xA54F0003u); // HALT
    
    // Убираем бит MER1 из CR
    cr = dap_read_word(P_FLASH_CR);
    dap_write_word(P_FLASH_CR, cr & ~(1u << 2));
    
    return (dap_read_word(0x08000000u) == 0xFFFFFFFFu);
}

bool stm_unlock_pcrop(stm32_target_module_t target) {
    bool halted = false;
    uint32_t optr_val, p1sr_val, p1er_val, sec1r_val;
    bool is_locked = false;
    ESP_LOGI(TAG, "stm_unlock_pcrop: Init target diagnostics");
    DAP_CONFIG_TARGET(target);

    if (!ada_begin(DAP_CONFIG_SWCLK_PIN, DAP_CONFIG_SWDIO_PIN, DAP_CONFIG_nRESET_PIN)) return false;
    if (!ada_targetConnect(DAP_CONFIG_DEFAULT_CLOCK)) return false;

    dap_write_word(DAP_DHCSR, 0xA54F0003u); // HALT
    vTaskDelay(pdMS_TO_TICKS(10));
    halted = true;
    
    dap_dump_option_bytes("pre-unlock");
    
    // Читаем текущую конфигурацию защит чипа
    optr_val = dap_read_word(P_FLASH_OPTR);
    p1sr_val = dap_read_word(P_FLASH_PCROP1SR);
    p1er_val = dap_read_word(P_FLASH_PCROP1ER);
    sec1r_val = dap_read_word(P_FLASH_BASE + 0x30u); // Чтение регистра SEC1R

    // Определяем, заблокирован ли чип (активен ли PCROP_RDP или SECURE area)
    bool pcrop_active = (p1er_val & (1u << 31)) != 0;
    bool secure_active = (sec1r_val & 0xFFu) > 0; // SEC_SIZE > 0

    if (pcrop_active || secure_active || (optr_val & 0xFFu) == 0xBBu) {
        is_locked = true;
    }

    // === ВАРИАНТ 1: ЧИП НЕ БЫЛ БЛОКИРОВАН ===
    if (!is_locked) {
        ESP_LOGI(TAG, "Checked: unlocked. Preparing FLASH...");
        
        if (stm_standard_mass_erase()) {
            ESP_LOGI(TAG, "FLASH was locked. Successfully unlocked. Preparing FLASH");
            stm_deselect();
            dap_disconnect();
            return true;
        } else {
            ESP_LOGE(TAG, "ERROR PREPARING unlocked chip");
            if (halted) stm_deselect();
            dap_disconnect();
            return false;
        }
    }

    // === ВАРИАНТ 2: ЧИП ЗАБЛОКИРОВАН, ВКЛЮЧАЕМ ХАРД-РАЗБЛОКИРОВКУ ===
    ESP_LOGW(TAG, "Внимание: Обнаружена аппаратная блокировка чипа (SECURE/PCROP). Запуск штурма шины...");

    // Шаг 1: Штурм 0xAA -> 0xBB
    uint32_t target_optr = (optr_val & ~0xFFu) | 0xBBu;
    dap_write_word(DAP_DEMCR, DEMCR_TRCENA | DEMCR_VC_CORERESET);

    for (int i = 0; i < 5; i++) {
        stm_bombard_flash_unlock(target_optr);
        vTaskDelay(pdMS_TO_TICKS(5)); 
    }

    dap_write_word(DAP_DEMCR, DEMCR_TRCENA);
    dap_write_word(DAP_DHCSR, 0xA54F0003u); // HALT
    vTaskDelay(pdMS_TO_TICKS(100)); 

    dap_write_word(P_FLASH_CR, FLASH_CR_OBL_LAUNCH);
    dap_disconnect();
    vTaskDelay(pdMS_TO_TICKS(300));

    // Шаг 2: Переподключение в Level 1
    if (!ada_begin(DAP_CONFIG_SWCLK_PIN, DAP_CONFIG_SWDIO_PIN, DAP_CONFIG_nRESET_PIN)) return false;
    if (!ada_targetConnect(DAP_CONFIG_DEFAULT_CLOCK)) return false;
    
    dap_write_word(DAP_DEMCR, DEMCR_TRCENA | DEMCR_VC_CORERESET);
    dap_write_word(DAP_AIRCR, AIRCR_VECTKEY | AIRCR_SYSRESETREQ);
    vTaskDelay(pdMS_TO_TICKS(20));
    dap_write_word(DAP_DEMCR, DEMCR_TRCENA);
    dap_write_word(DAP_DHCSR, 0xA54F0003u); // HALT

    // Шаг 3: Регрессия RDP (0xBB -> 0xAA) и Аппаратный Mass Erase
    dap_write_word(P_FLASH_SR, FLASH_SR_ERR_MASK);

    uint32_t regression_optr = (target_optr & ~0xFFu) | 0xAAu;
    for (int i = 0; i < 3; i++) {
        stm_bombard_flash_unlock(regression_optr);
        vTaskDelay(pdMS_TO_TICKS(5));
    }

    dap_write_word(DAP_DHCSR, 0xA54F0001u); // RUN
    
    // Разрываем SWD на время аппаратного стирания кремния
    dap_disconnect();
    vTaskDelay(pdMS_TO_TICKS(600)); 

    // Шаг 4: Чистый финальный старт для проверки результатов
    if (!ada_begin(DAP_CONFIG_SWCLK_PIN, DAP_CONFIG_SWDIO_PIN, DAP_CONFIG_nRESET_PIN)) return false;
    if (!ada_targetConnect(DAP_CONFIG_DEFAULT_CLOCK)) return false;
    if (!stm_halt_at_reset_vector()) return false;

    /* ── Валидация результатов ────────────────────────── */
    {
        uint32_t v_optr = dap_read_word(P_FLASH_OPTR);
        uint32_t p1sr = dap_read_word(P_FLASH_PCROP1SR);
        uint32_t p1er = dap_read_word(P_FLASH_PCROP1ER);
        uint32_t v_base = dap_read_word(0x08000000u);

        bool rdp_ok = ((v_optr & 0xFFu) == 0xAAu);
        bool pcrop_ok = ((p1sr & 0x7FFFu) > (p1er & 0x7FFFu)) || (p1sr == 0x00000000u); 
        bool erase_ok = (v_base == 0xFFFFFFFFu);

        dap_dump_option_bytes("final validation");

        if (rdp_ok && pcrop_ok && erase_ok) {
            ESP_LOGI(TAG, "Чип был заблокирован и теперь нормальный. Флеш-память очищена для firmware!");
            stm_deselect();
            dap_disconnect();
            return true;
        }
    }

    stm_deselect();
    dap_disconnect();
    return false;
}
