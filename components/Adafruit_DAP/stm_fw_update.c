/* ============================================================
 *  stm_fw_update + get_stm32_crc  --  drop-in replacements for
 *  the placeholders at the bottom of Ada_DAP.c.
 *
 *  Зависимости (уже есть в проекте):
 *    - ada_begin / ada_targetConnect / stm_select / stm_deselect /
 *      dap_disconnect / dap_read_block / dap_transfer_configure
 *    - stm_program_start, stm_programFlash    (из flash.c - G4 модуль)
 *    - DAP_CONFIG_TARGET, check_extfw_files   (уже в Ada_DAP.c)
 *    - target_device                          (глобал из Adafruit_DAP_STM32.c)
 *    - MOUNT_BASE, TAG, TAG                (определены выше в Ada_DAP.c)
 *
 *  Поведение:
 *    get_stm32_crc(target):
 *      - подключается по SWD,
 *      - читает весь флеш (target_device.flash_size байт),
 *      - возвращает IEEE 802.3 CRC32 (тот же что zlib / стандартный crc32);
 *      - на ошибке возвращает 0, в лог пишет ESP_LOGE.
 *
 *    stm_fw_update(target):
 *      - DAP_CONFIG_TARGET - выбирает пины таргета;
 *      - проверяет наличие <target>.bin на разделе extfw;
 *      - если файла нет - читает CRC текущей прошивки в STM32 и логирует;
 *      - если есть - монтирует extfw, читает файл в RAM, подключается по SWD,
 *        стирает, программирует, верифицирует, отключается.
 *      - возвращает 1 (true) при успехе, 0 (false) - на любой ошибке.
 * ============================================================ */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "esp_vfs_fat.h"
#include "wear_levelling.h"

#include "Ada_DAP.h"
#include "DAP_STM32.h"
#include "dap.h"
#include "dap_config.h"

extern device_t target_device;          /* из Adafruit_DAP_STM32.c */
static const char *TAG = "STM";

extern uint32_t stm_program_start(uint32_t addr, uint32_t size);
extern bool check_extfw_files(firmware_type_t target);
extern void dap_dump_option_bytes(const char *label);
/* ------------------------------------------------------------ */
/*  CRC32 - bitwise, IEEE 802.3 / zlib совместимый              */
/* ------------------------------------------------------------ */
/* Используем bitwise чтобы совпадал с любым внешним хостом
 * без зависимости от поведения ROM-функции в конкретной версии
 * ESP-IDF (которые иногда инвертируют crc внутри сами).        */
static uint32_t crc32_update(uint32_t crc, const uint8_t *data, uint32_t len) {
    for (uint32_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int j = 0; j < 8; j++) {
            crc = (crc >> 1) ^ ((crc & 1) ? 0xEDB88320u : 0);
        }
    }
    return crc;
}

/* ------------------------------------------------------------ */
/*  Утилита: путь к .bin для таргета                            */
/* ------------------------------------------------------------ */
/*static const char *target_to_path(stm32_target_module_t target) {
    switch (target) {
        case cross: return MOUNT_BASE "/cross.bin";
        case motor: return MOUNT_BASE "/motor.bin";
        default:    return NULL;
    }
}*/
static const char *target_to_path(firmware_type_t target)
{
    switch (target)
    {
        case crossboard:
            return MOUNT_BASE "/cross/cross.bin";

        case motor_controller:
            return MOUNT_BASE "/motor/motor.bin";   // или "/mc" если так у тебя называется

        default:
            return NULL;
    }
}

/*#include <dirent.h>
static char found_name[256];
static const char *target_to_name(firmware_type_t target)
{
    const char *dir_path = NULL;

    switch (target)
    {
        case crossboard:
            dir_path = MOUNT_BASE "/cross";
            break;

        case motor_controller:
            dir_path = MOUNT_BASE "/motor";
            break;

        default:
            return "unknown_type";
    }

    DIR *dir = opendir(dir_path);
    if (!dir)
    {
        return "unknown_dir";
    }

    struct dirent *entry;

    while ((entry = readdir(dir)) != NULL)
    {
        if (entry->d_name[0] == '.')
            continue;

        const char *ext = strrchr(entry->d_name, '.');
        if (!ext || strcmp(ext, ".bin") != 0)
            continue;

        int len = snprintf(found_name,
                           sizeof(found_name),
                           "%s",
                           entry->d_name);

        closedir(dir);
        return found_name;
    }

    closedir(dir);
    return "unknown";
}*/

/*static const char *target_to_name(stm32_target_module_t target) {
    switch (target) {
        case cross: return "cross";
        case motor: return "motor";
        default:    return "unknown";
    }
}*/

/* ------------------------------------------------------------ */
/*  get_stm32_crc - прочитать весь флеш STM32 и посчитать CRC32 */
/* ------------------------------------------------------------ */
uint32_t get_stm32_crc(firmware_type_t target) {
    DAP_CONFIG_TARGET(target);

    if (!ada_begin(DAP_CONFIG_SWCLK_PIN, DAP_CONFIG_SWDIO_PIN,
                   DAP_CONFIG_nRESET_PIN)) {
        ESP_LOGE(TAG, "get_stm32_crc: ada_begin failed");
        return 0;
    }
    if (!ada_targetConnect(DAP_CONFIG_DEFAULT_CLOCK)) {
        ESP_LOGE(TAG, "get_stm32_crc: ada_targetConnect failed");
        dap_disconnect();
        return 0;
    }
    if (!stm_halt_at_reset_vector()) {
        ESP_LOGE(TAG, "get_stm32_crc: stm_halt_at_reset_vector failed");
        dap_disconnect();
        return 0;
    }

    uint32_t did = 0;
    if (!stm_select(&did)) {
        ESP_LOGE(TAG, "get_stm32_crc: stm_select failed (DID=0x%03x)",
                 (unsigned)did);
        dap_disconnect();
        return 0;
    }
	dap_dump_option_bytes("profiled target");
	ESP_LOGI(TAG, "get_stm32_crc: DID=0x%03x  name=%s  flash_size=%u",
	         (unsigned)did,
	         target_device.name ? target_device.name : "(null)",
	         (unsigned)target_device.flash_size);
	
	if (target_device.flash_size == 0) {
	    ESP_LOGE(TAG, "flash_size=0 - DID not in _stm32_devices table");
	    stm_deselect();
	    dap_disconnect();
	    return 0;
	}
	    const uint32_t chunk = 4096;
	    uint8_t *buf = (uint8_t *)malloc(chunk);
	    if (!buf) {
	        ESP_LOGE(TAG, "get_stm32_crc: OOM (chunk=%u)", (unsigned)chunk);
	        stm_deselect();
	        dap_disconnect();
	        return 0;
	    }

    uint32_t crc       = 0xFFFFFFFFu;       /* init value          */
    uint32_t addr      = 0x08000000u;       /* STM32 flash base    */
    uint32_t remaining = target_device.flash_size;
    bool     ok        = true;

    int64_t  t0 = esp_timer_get_time();

    while (remaining > 0) {
        uint32_t n = (remaining > chunk) ? chunk : remaining;
	    if (addr + n > 0x08000000u + target_device.flash_size) {
	        n = (0x08000000u + target_device.flash_size) - addr;
	    }
        if (n == 0) break;        
        if (!dap_read_block(addr, buf, n)) {
            ESP_LOGE(TAG, "s: read failed at 0x%08x",
                     (unsigned)addr);
            dap_clear_sticky();         
            ok = false;
            break;
        }
        crc       = crc32_update(crc, buf, n);
        addr     += n;
        remaining -= n;
    }
    crc ^= 0xFFFFFFFFu;                     /* final XOR           */

    free(buf);
    stm_deselect();
    dap_disconnect();

    if (!ok) return 0;

    ESP_LOGI(TAG, "STM32 (%s) flash CRC32 = 0x%08x  [%u KB, %lld ms]",
             firmware_type_to_char(target), (unsigned)crc,
             (unsigned)(target_device.flash_size / 1024),
             (esp_timer_get_time() - t0) / 1000);
    return crc;
}

/* ------------------------------------------------------------ */
/*  Считать .bin с extfw в свежевыделенный буфер.               */
/*  *out_buf освобождать через free(); *out_size - реальный     */
/*  размер файла (без padding до 8-byte).                        */
/* ------------------------------------------------------------ */
static bool load_fw_image(const char *file_path,
                          uint8_t **out_buf, uint32_t *out_size) {
    *out_buf  = NULL;
    *out_size = 0;

// монтируется при старте
/*    const esp_vfs_fat_mount_config_t mount_config = {
        .max_files               = 1,
        .format_if_mount_failed  = false,
        .allocation_unit_size    = CONFIG_WL_SECTOR_SIZE,
    };
    wl_handle_t wl = WL_INVALID_HANDLE;

    esp_err_t err = esp_vfs_fat_spiflash_mount_rw_wl(MOUNT_BASE, "extfw",
                                                     &mount_config, &wl);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "load_fw: mount failed (0x%X)", err);
        return false;
    }*/

    bool ok = false;
    do {
        struct stat st;
        if (stat(file_path, &st) != 0) {
            ESP_LOGE(TAG, "load_fw: stat(%s) failed", file_path);
            break;
        }
        uint32_t size   = (uint32_t)st.st_size;
        uint32_t padded = (size + 7u) & ~7u;     /* G4 double-word align */

        uint8_t *buf = (uint8_t *)malloc(padded);
        if (!buf) {
            ESP_LOGE(TAG, "load_fw: OOM for %u bytes  file_path= %s", (unsigned)padded, file_path);  // <!> got: load_fw: OOM for 0 bytes
            break;
        }

        FILE *f = fopen(file_path, "rb");
        if (!f) {
            ESP_LOGE(TAG, "load_fw: fopen failed");
            free(buf);
            break;
        }
        size_t got = fread(buf, 1, size, f);
        fclose(f);

        if (got != size) {
            ESP_LOGE(TAG, "load_fw: short read (%u of %u)",
                     (unsigned)got, (unsigned)size);
            free(buf);
            break;
        }

        if (padded > size) {
            memset(buf + size, 0xFF, padded - size);   /* erase pattern */
        }

        *out_buf  = buf;
        *out_size = padded;
        ok = true;
    } while (0);
	// зачем размонтировывать?
   // esp_vfs_fat_spiflash_unmount_rw_wl(MOUNT_BASE, wl);
    return ok;
}

/* Сбросить sticky-биты в DP. Вызывать после получения FAULT,
 * иначе все последующие транзакции тоже будут FAULT. */
void dap_clear_sticky(void) {
    dap_write_reg(SWD_DP_W_ABORT, 0x0000001E);
}

static void pin_dance(int pin) {
    gpio_reset_pin(pin);
    gpio_set_direction(pin, GPIO_MODE_OUTPUT);
    for (int i = 0; i < 20; i++) {
        gpio_set_level(pin, 1);
        esp_rom_delay_us(500);
        gpio_set_level(pin, 0);
        esp_rom_delay_us(500);
    }
}

void pin_test(void) {
    ESP_LOGI(TAG, "Pin dance: GPIO4 (motor SWCLK)");
    pin_dance(4);
    ESP_LOGI(TAG, "Pin dance: GPIO5 (motor SWDIO)");
    pin_dance(5);
    ESP_LOGI(TAG, "Pin dance: GPIO15 (cross SWCLK)");
    pin_dance(15);
    ESP_LOGI(TAG, "Pin dance: GPIO16 (cross SWDIO)");
    pin_dance(16);
}
/* ------------------------------------------------------------ */
/*  stm_fw_update - основная процедура                          */
/* ------------------------------------------------------------ */
extern void test_motor_unlock(void);
uint8_t stm_fw_update(firmware_type_t target) {
    DAP_CONFIG_TARGET(target);
    ESP_LOGI(TAG, "stm_fw_update: target=%s, SWCLK=%d SWDIO=%d",
             firmware_type_to_char(target),
             DAP_CONFIG_SWCLK_PIN, DAP_CONFIG_SWDIO_PIN);

    /* --- нет файла прошивки: только сообщаем текущий CRC --- */
    if (!check_extfw_files(target)) {
        ESP_LOGE(TAG, "Target FW file absent");
        uint32_t crc = get_stm32_crc(target);
        ESP_LOGI(TAG, "Current STM32 (%s) firmware CRC32 = 0x%08x",
                 firmware_type_to_char(target), (unsigned)crc);
        return false;
    }

    /* --- читаем файл в RAM --- */
    const char *file_path = target_to_path(target);
    if (!file_path) {
        ESP_LOGE(TAG, "stm_fw_update: unknown target");
        return false;
    }

    uint8_t  *fw_buf  = NULL;
    uint32_t  fw_size = 0;
    if (!load_fw_image(file_path, &fw_buf, &fw_size)) {
        return false;
    }
    ESP_LOGI(TAG, "FW image loaded: %u bytes from %s",
             (unsigned)fw_size, file_path);

    /* --- привести чип к заводскому состоянию перед прошивкой --- */
    if (!stm_reset_to_factory(target)) {
        ESP_LOGE(TAG, "stm_fw_update: cannot bring chip to factory state");
        free(fw_buf);
        return 0;
    }

    /* --- подключаемся к STM32 --- */
    bool result = false;
    do {
        if (!ada_begin(DAP_CONFIG_SWCLK_PIN, DAP_CONFIG_SWDIO_PIN,
                       DAP_CONFIG_nRESET_PIN)) {
            ESP_LOGE(TAG, "ada_begin failed"); break;
        }
        if (!ada_targetConnect(DAP_CONFIG_DEFAULT_CLOCK)) {
            ESP_LOGE(TAG, "ada_targetConnect failed"); dap_disconnect(); break;
        }
        if (!stm_halt_at_reset_vector()) {
            ESP_LOGE(TAG, "stm_halt_at_reset_vector failed"); dap_disconnect(); break;
        }

        uint32_t did = 0;
        if (!stm_select(&did)) {
            ESP_LOGE(TAG, "No STM32 detected (DID=0x%03x)", (unsigned)did);
            dap_disconnect();
            break;
        }
        ESP_LOGI(TAG, "Target: %s, %u KB flash, DID=0x%03x",
                 target_device.name,
                 (unsigned)(target_device.flash_size / 1024),
                 (unsigned)did);

        if (fw_size > target_device.flash_size) {
            ESP_LOGE(TAG, "FW (%u) larger than flash (%u)",
                     (unsigned)fw_size, (unsigned)target_device.flash_size);
            stm_deselect(); dap_disconnect();
            break;
        }

        /* --- program + verify ---
         * Стирание здесь НЕ делаем: чип уже приведён к 0xFF полным
         * mass-erase'ом в stm_reset_to_factory (обязателен для
         * будущего Level 1). stm_program_start был пустышкой-заглушкой
         * из F4-ветки и только вводил в заблуждение логом "Erased". */
        ESP_LOGI(TAG, "Skip erase: chip already mass-erased (%u KB image)",
                 (unsigned)(fw_size / 1024));

        int64_t t0 = esp_timer_get_time();
        bool ok = stm_programFlash(0, fw_buf, fw_size, true);
        int64_t dur_ms = (esp_timer_get_time() - t0) / 1000;

        stm_deselect();
        dap_disconnect();

        if (!ok) {
            ESP_LOGE(TAG, "Programming/verify failed");
            break;
        }

        ESP_LOGI(TAG, "Programmed + verified %u KB in %lld ms (%s)",
                 (unsigned)(fw_size / 1024), dur_ms, firmware_type_to_char(target));
        result = true;
    } while (0);

    free(fw_buf);
    return result ? 1 : 0;
}