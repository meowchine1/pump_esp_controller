/*
 * Copyright (c) 2013-2017, Alex Taradov <alex@taradov.com>, Adafruit
 * <info@adafruit.com>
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

#include "include/Ada_DAP.h"

#include <stdio.h>
#include <stdbool.h>
#include "include/DAP_STM32.h"
#include "esp_log.h"
#include "wifi_types.h"
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "esp_err.h"
#include "esp_vfs_fat.h"
#include "esp_rom_sys.h" 

static const char *TAG = "DAP";

static uint8_t hid_buffer[DAP_CONFIG_PACKET_SIZE];

bool check_extfw_files(firmware_type_t target);

bool ada_begin(int swclk, int swdio, int nreset){ //, ErrorHandler perr) {
//  perror_exit = perr;
  return dap_init(swclk, swdio, nreset);
  // dap_init(swclk, swdio, nreset);
  // dap_clock_test(0);
  // return true;
}

bool ada_targetConnect(uint32_t swj_clock) {
  // First disconnect, in case this really is e reconnect
  if (!dap_disconnect()) return false;
  if (!dap_connect()) return false;
  if (!dap_transfer_configure(8, 1024, 1024)) return false;
  if (!ada_dap_swd_configure(0))            return false;
  if (!dap_swj_clock(swj_clock))            return false;
  if (!dap_reset_link())                    return false;

  return true;
}

bool dbg_dap_cmd(uint8_t *data, int size, int rsize) {
  (void) rsize;

  // TODO: leaving off here, we can only write 64 bytes at a time
  char cmd = data[0];

 memset(hid_buffer, 0xff, DAP_CONFIG_PACKET_SIZE);

//  noInterrupts(); //TODO: interrupts required?
  dap_process_request(data, hid_buffer);
//  interrupts();

  if (hid_buffer[0] != cmd) {
//    error_message = (char *)"invalid response received";
	  printf("invalid response received");
    return false;
  }

  memcpy(data, &hid_buffer[1], size - 1);

  return true;
}

void check(bool cond, char *fmt) {
  if (!cond) {
    // va_list args;

    // dbg_close();

//    perror_exit(fmt);
  }
}

/*- DAP Implementations
 * ---------------------------------------------------------*/

//-----------------------------------------------------------------------------
bool dap_led(int index, int state) {
  uint8_t buf[3];

  buf[0] = ID_DAP_LED;
  buf[1] = index;
  buf[2] = state;
  if (!dbg_dap_cmd(buf, sizeof(buf), 3))
    return false;

  if (DAP_OK != buf[0]) {
//    error_message = (char *)"DAP_LED failed";
	  printf("DAP_LED failed");
    return false;
  }

  return true;
}

//-----------------------------------------------------------------------------
bool dap_connect(void) {
  uint8_t buf[2];

  buf[0] = ID_DAP_CONNECT;
  buf[1] = DAP_PORT_SWD;
  if (!dbg_dap_cmd(buf, sizeof(buf), 2))
    return false;

  if (DAP_PORT_SWD != buf[0]) {
//    error_message = (char *)"DAP_CONNECT failed";
	  printf("DAP_CONNECT failed");
    return false;
  }

  return true;
}

//-----------------------------------------------------------------------------
bool dap_disconnect(void) {
  uint8_t buf[1];

  buf[0] = ID_DAP_DISCONNECT;
  if (!dbg_dap_cmd(buf, sizeof(buf), 1)) {
    return false;
  }

  return true;
}

//-----------------------------------------------------------------------------
bool dap_swj_clock(uint32_t clock) {
  uint8_t buf[5];

  buf[0] = ID_DAP_SWJ_CLOCK;
  buf[1] = clock & 0xff;
  buf[2] = (clock >> 8) & 0xff;
  buf[3] = (clock >> 16) & 0xff;
  buf[4] = (clock >> 24) & 0xff;
  if (!dbg_dap_cmd(buf, sizeof(buf), 5)) {
    return false;
  }

  if (DAP_OK != buf[0]) {
//    error_message = (char *)"SWJ_CLOCK failed";
	  printf("SWJ_CLOCK failed");
    return false;
  }

  return true;
}

//-----------------------------------------------------------------------------
bool dap_transfer_configure(uint8_t idle, uint16_t count,
                                          uint16_t retry) {
  uint8_t buf[6];

  buf[0] = ID_DAP_TRANSFER_CONFIGURE;
  buf[1] = idle;
  buf[2] = count & 0xff;
  buf[3] = (count >> 8) & 0xff;
  buf[4] = retry & 0xff;
  buf[5] = (retry >> 8) & 0xff;
  if (!dbg_dap_cmd(buf, sizeof(buf), 6)) {
    return false;
  }

  if (DAP_OK != buf[0]) {
//    error_message = (char *)"TRANSFER_CONFIGURE failed";
	  printf("TRANSFER_CONFIGURE failed");
    return false;
  }

  return true;
}

//-----------------------------------------------------------------------------
bool ada_dap_swd_configure(uint8_t cfg) {
  uint8_t buf[2];

  buf[0] = ID_DAP_SWD_CONFIGURE;
  buf[1] = cfg;
  if (!dbg_dap_cmd(buf, sizeof(buf), 2))
    return false;

  if (DAP_OK != buf[0]) {
//    error_message = (char *)"SWD_CONFIGURE failed";
	  printf("SWD_CONFIGURE failed");
    return false;
  }

  return true;
}

//-----------------------------------------------------------------------------
bool dap_get_debugger_info(char *str) {
  uint8_t buf[100];

  str[0] = 0;

  buf[0] = ID_DAP_INFO;
  buf[1] = DAP_INFO_VENDOR;
  if (!dbg_dap_cmd(buf, sizeof(buf), 2))
    return false;
  strncat(str, (char *)&buf[1], buf[0]);
  strcat(str, " ");

  buf[0] = ID_DAP_INFO;
  buf[1] = DAP_INFO_PRODUCT;
  if (!dbg_dap_cmd(buf, sizeof(buf), 2))
    return false;
  strncat(str, (char *)&buf[1], buf[0]);
  strcat(str, " ");

  buf[0] = ID_DAP_INFO;
  buf[1] = DAP_INFO_SER_NUM;
  if (!dbg_dap_cmd(buf, sizeof(buf), 2))
    return false;
  strncat(str, (char *)&buf[1], buf[0]);
  strcat(str, " ");

  buf[0] = ID_DAP_INFO;
  buf[1] = DAP_INFO_FW_VER;
  if (!dbg_dap_cmd(buf, sizeof(buf), 2))
    return false;
  strncat(str, (char *)&buf[1], buf[0]);
  strcat(str, " ");

  buf[0] = ID_DAP_INFO;
  buf[1] = DAP_INFO_CAPABILITIES;
  if (!dbg_dap_cmd(buf, sizeof(buf), 2))
    return false;

  strcat(str, "(");

  if (buf[1] & DAP_PORT_SWD)
    strcat(str, "S");

  if (buf[1] & DAP_PORT_JTAG)
    strcat(str, "J");

  strcat(str, ")");

  if (!(buf[1] & DAP_PORT_SWD)) {
//    error_message = (char *)"SWD support required";
	  printf("SWD support required");
    return false;
  }

  return true;
}

//-----------------------------------------------------------------------------
bool dap_reset_target(void) {
  uint8_t buf[1];

  buf[0] = ID_DAP_RESET_TARGET;
  if (!dbg_dap_cmd(buf, sizeof(buf), 1))
    return false;

  if (DAP_OK != buf[0]) {
//    error_message = (char *)"RESET_TARGET failed";
	  printf("RESET_TARGET failed");
    return false;
  }

  return true;
}

//-----------------------------------------------------------------------------
bool dap_reset_target_hw(int state) {
  uint8_t buf[7];
  int value = state ? (DAP_SWJ_SWCLK_TCK | DAP_SWJ_SWDIO_TMS) : 0;

  //-------------
  buf[0] = ID_DAP_SWJ_PINS;
  buf[1] = value;                                                  // Value
  buf[2] = DAP_SWJ_nRESET | DAP_SWJ_SWCLK_TCK | DAP_SWJ_SWDIO_TMS; // Select
  buf[3] = 0;                                                      // Wait
  buf[4] = 0;
  buf[5] = 0;
  buf[6] = 0;
  if (!dbg_dap_cmd(buf, sizeof(buf), 7))
    return false;

   delay(10);

  //-------------
  buf[0] = ID_DAP_SWJ_PINS;
  buf[1] = DAP_SWJ_nRESET | value;                                 // Value
  buf[2] = DAP_SWJ_nRESET | DAP_SWJ_SWCLK_TCK | DAP_SWJ_SWDIO_TMS; // Select
  buf[3] = 0;                                                      // Wait
  buf[4] = 0;
  buf[5] = 0;
  buf[6] = 0;
  if (!dbg_dap_cmd(buf, sizeof(buf), 7))
    return false;

  return true;
}

//-----------------------------------------------------------------------------
uint32_t dap_read_reg(uint8_t reg) {
  uint8_t buf[8];

  buf[0] = ID_DAP_TRANSFER;
  buf[1] = 0x00; // DAP index
  buf[2] = 0x01; // Request size
  buf[3] = reg | DAP_TRANSFER_RnW;
  dbg_dap_cmd(buf, sizeof(buf), 4);

  if (1 != buf[0] || DAP_TRANSFER_OK != buf[1]) {
    // error_exit("invalid response while reading the register 0x%02x (count =
    // %d, value = %d)",
    //    reg, buf[0], buf[1]);
    printf("invalid response reading reg ");
    printf("%x" ,reg); //, HEX);

    printf(" (count = ");
    printf("%d", buf[0]);
    printf(", value = ");
    printf("%d", buf[1]);
//    perror_exit(")");
    printf(")");
  }

  return ((uint32_t)buf[5] << 24) | ((uint32_t)buf[4] << 16) |
         ((uint32_t)buf[3] << 8) | (uint32_t)buf[2];
}

//-----------------------------------------------------------------------------
bool dap_write_reg(uint8_t reg, uint32_t data) {
  uint8_t buf[8];

  buf[0] = ID_DAP_TRANSFER;
  buf[1] = 0x00; // DAP index
  buf[2] = 0x01; // Request size
  buf[3] = reg;
  buf[4] = data & 0xff;
  buf[5] = (data >> 8) & 0xff;
  buf[6] = (data >> 16) & 0xff;
  buf[7] = (data >> 24) & 0xff;
  dbg_dap_cmd(buf, sizeof(buf), 8);

  if (1 != buf[0] || DAP_TRANSFER_OK != buf[1]) {
    printf("invalid response writing to reg ");
    printf("%x", reg); // , HEX);

    printf(" (count = ");
    printf("%d", buf[0]);
    printf(", value = ");
    printf("%d", buf[1]);
//    perror_exit(")");
    printf(")");
  }
  return true;
}

//-----------------------------------------------------------------------------
uint32_t dap_read_word(uint32_t addr) {
  dap_write_reg(SWD_AP_TAR, addr);
  return dap_read_reg(SWD_AP_DRW);
}

//-----------------------------------------------------------------------------
bool dap_write_word(uint32_t addr, uint32_t data) {
  dap_write_reg(SWD_AP_TAR, addr);
  dap_write_reg(SWD_AP_DRW, data);
  return true;
}

//-----------------------------------------------------------------------------
bool dap_read_block(uint32_t addr, uint8_t *data, int size) {
    int max_size = (DAP_CONFIG_PACKET_SIZE - 5) & ~3;
    int offs = 0;

    while (size) {
        int align, sz;
        uint8_t buf[DAP_CONFIG_PACKET_SIZE];

        align = 0x400 - (addr - (addr & ~0x3ff));
        sz = (size > max_size) ? max_size : size;
        sz = (sz > align) ? align : sz;

        if (!dap_write_reg(SWD_AP_TAR, addr)) {
            ESP_LOGW(TAG, "read_block: TAR write failed @0x%08x",
                     (unsigned)addr);
            dap_clear_sticky();
            return false;
        }

        buf[0] = ID_DAP_TRANSFER_BLOCK;
        buf[1] = 0x00;
        buf[2] = (sz / 4) & 0xff;
        buf[3] = ((sz / 4) >> 8) & 0xff;
        buf[4] = SWD_AP_DRW | DAP_TRANSFER_RnW | DAP_TRANSFER_APnDP;
        dbg_dap_cmd(buf, sizeof(buf), 5);

        if (DAP_TRANSFER_OK != buf[2]) {
            ESP_LOGW(TAG, "read_block: ACK=%d @0x%08x (asked %d words)",
                     buf[2], (unsigned)addr, sz / 4);
            dap_clear_sticky();
            return false;                /* <-- ВЫХОДИМ, не memcpy'им мусор */
        }

        memcpy(&data[offs], &buf[3], sz);

        size -= sz;
        addr += sz;
        offs += sz;
    }
    return true;
}
//-----------------------------------------------------------------------------
bool dap_write_block(uint32_t addr, const uint8_t *data, int size) {
    int max_size = (DAP_CONFIG_PACKET_SIZE - 5) & ~3;
    int offs = 0;

    while (size) {
        int align, sz;
        uint8_t buf[DAP_CONFIG_PACKET_SIZE];

        align = 0x400 - (addr - (addr & ~0x3ff));
        sz = (size > max_size) ? max_size : size;
        sz = (sz > align) ? align : sz;

        if (!dap_write_reg(SWD_AP_TAR, addr)) {
            ESP_LOGW(TAG, "write_block: TAR write failed @0x%08x",
                     (unsigned)addr);
            dap_clear_sticky();
            return false;
        }

        buf[0] = ID_DAP_TRANSFER_BLOCK;
        buf[1] = 0x00;
        buf[2] = (sz / 4) & 0xff;
        buf[3] = ((sz / 4) >> 8) & 0xff;
        buf[4] = SWD_AP_DRW | DAP_TRANSFER_APnDP;
        memcpy(&buf[5], &data[offs], sz);
        dbg_dap_cmd(buf, sizeof(buf), 5 + sz);

        if (DAP_TRANSFER_OK != buf[2]) {
            ESP_LOGW(TAG, "write_block: ACK=%d @0x%08x", buf[2], (unsigned)addr);
            dap_clear_sticky();
            return false;
        }

        size -= sz;
        addr += sz;
        offs += sz;
    }
    return true;
}

//-----------------------------------------------------------------------------
bool dap_reset_link(void) {
  uint8_t buf[128];

  //-------------
  buf[0] = ID_DAP_SWJ_SEQUENCE;
  buf[1] = (7 + 2 + 7 + 1) * 8;
  buf[2] = 0xff;
  buf[3] = 0xff;
  buf[4] = 0xff;
  buf[5] = 0xff;
  buf[6] = 0xff;
  buf[7] = 0xff;
  buf[8] = 0xff;
  buf[9] = 0x9e;
  buf[10] = 0xe7;
  buf[11] = 0xff;
  buf[12] = 0xff;
  buf[13] = 0xff;
  buf[14] = 0xff;
  buf[15] = 0xff;
  buf[16] = 0xff;
  buf[17] = 0xff;
  buf[18] = 0x00;

  dbg_dap_cmd(buf, sizeof(buf), 19);
  check(DAP_OK == buf[0], (char *)"SWJ_SEQUENCE failed");

  //-------------
  buf[0] = ID_DAP_TRANSFER;
  buf[1] = 0; // DAP index
  buf[2] = 1; // Request size
  buf[3] = SWD_DP_R_IDCODE | DAP_TRANSFER_RnW;
  dbg_dap_cmd(buf, sizeof(buf), 4);

  return true;
}

//-----------------------------------------------------------------------------
bool dap_read_idcode(uint32_t *v) {
  *v = dap_read_reg(SWD_DP_R_IDCODE);
  return true;
}

//-----------------------------------------------------------------------------
bool dap_target_prepare(void) {
    /* 1. Сбросить sticky-биты от предыдущей сессии или ошибки.
     * DAPABORT(1) | STKCMPCLR(2) | STKERRCLR(4) | WDERRCLR(8) | ORUNERRCLR(0x10) */
    dap_write_reg(SWD_DP_W_ABORT, 0x0000001E);

    /* 2. Выбрать AP0, банк 0. */
    dap_write_reg(SWD_DP_W_SELECT, 0x00000000);

    /* 3. Запросить power-up домена дебага и системы. */
    dap_write_reg(SWD_DP_W_CTRL_STAT, 0x50000F00);

    /* 4. ОБЯЗАТЕЛЬНО дождаться CDBGPWRUPACK (bit 29) и CSYSPWRUPACK (bit 31).
     * Без этого следующий доступ к AP идёт в полумёртвый AP -> FAULT. */
	for (int i = 0; i < 100; i++) {
	    uint32_t stat = dap_read_reg(SWD_DP_R_CTRL_STAT);
	    if ((stat & 0xA0000000) == 0xA0000000) {
	        ESP_LOGI(TAG, "PWRUPACK ok in %d ms, CTRL/STAT=0x%08x",
	                 i, (unsigned)stat);
	        uint32_t dhcsr = dap_read_word(0xE000EDF0);    /* Core Debug DHCSR  */
			uint32_t cpuid = dap_read_word(0xE000ED00);    /* SCB CPUID         */
			uint32_t optr  = dap_read_word(0x40022020);    /* FLASH_OPTR        */
			ESP_LOGI(TAG, "DHCSR=0x%08x CPUID=0x%08x FLASH_OPTR=0x%08x RDP=0x%02x",
         (unsigned)dhcsr, (unsigned)cpuid, (unsigned)optr,
         (unsigned)(optr & 0xFFu));
	        break;
	    }
	    if (i == 99) {
	        ESP_LOGE(TAG, "PWRUPACK timeout, CTRL/STAT=0x%08x", (unsigned)stat);
	        return false;
	    }
	    esp_rom_delay_us(100);
	}

    /* 5. Если на CTRL/STAT висят sticky-ошибки — снова чистим. */
    {
        uint32_t stat = dap_read_reg(SWD_DP_R_CTRL_STAT);
        if (stat & 0x000000B2) {     /* STICKYERR|STICKYCMP|STICKYORUN|WDATAERR */
            ESP_LOGW(TAG, "DP sticky on connect, CTRL/STAT=0x%08x — clearing",
                     (unsigned)stat);
            dap_write_reg(SWD_DP_W_ABORT, 0x0000001E);
        }
    }

    /* 6. Настроить AP CSW: 32-bit word, auto-increment single, DeviceEn, prot=0x23. */
    dap_write_reg(SWD_AP_CSW, 0x23000052);

    return true;
}
void dap_set_clock(uint32_t clock) { dap_setup_clock(clock); }

//uint32_t computeFlashCRC32(uint32_t addr, uint32_t size) {
uint32_t computeFlashCRC32(uint32_t addr, uint32_t size) {

//struct	Adafruit_DAP_CRC32 crc32;
  uint8_t buf[512];
  uint32_t crc = 0;
  while(size) {
    uint32_t count = min(size, sizeof(buf));
    dap_read_block(addr, buf, (int) count);
//    crc = crc32.add(buf, count);
    crc = add(buf, count);
    addr += count;
    size -= count;
  }
  return crc; // crc32.get();
}

uint32_t getTypeID(void) {
return DAP_TYPEID_STM32;
}
  void programPrepare(uint32_t addr, uint32_t size) {
    program_start(addr, size);
  }

  uint32_t add(const void *d, uint32_t len) {
    const uint8_t *data = (const uint8_t *)d;
    uint32_t crc = 0;
    for (uint32_t i = 0; i < len; i++) {
      crc ^= data[i];
      for (int j = 0; j < 8; j++) {
        if (crc & 1) {
          crc = (crc >> 1) ^ 0xedb88320;
        } else {
          crc >>= 1;
        }
      }
    }
    return crc;
  }

void DAP_CONFIG_TARGET(firmware_type_t target){
	switch(target){
		case crossboard:
			DAP_CONFIG_SWCLK_PIN = cross_swclk;
			DAP_CONFIG_SWDIO_PIN = cross_swdio;
			break;
		case motor_controller:
			DAP_CONFIG_SWCLK_PIN = motor_swclk;
			DAP_CONFIG_SWDIO_PIN = motor_swdio;
			break;
		default:
			ESP_LOGE(TAG, "Unexpected target");
			break;
	}
	DAP_CONFIG_nRESET_PIN = -1;
}


/* fs structure example:
/extfw/
   cross/
       2026_01_24.bin
   motor/
       2026_01_25.bin
*/
#define PARTITION_LABEL "extfw"

static wl_handle_t g_extfw_wl_handle = WL_INVALID_HANDLE;
static bool g_extfw_mounted = false;

void extfw_unmount_fs(void)
{
    if (!g_extfw_mounted) {
        return;
    }

    esp_vfs_fat_spiflash_unmount_rw_wl(MOUNT_BASE, g_extfw_wl_handle);

    g_extfw_mounted = false;
    g_extfw_wl_handle = WL_INVALID_HANDLE;

    ESP_LOGI(TAG, "extfw unmounted");
}

bool extfw_mount_fs(void)
{
    if (g_extfw_mounted) {
        ESP_LOGW(TAG, "extfw already mounted");
        return true;
    }

    const esp_vfs_fat_mount_config_t mount_config = {
        .max_files = 8,
        .format_if_mount_failed = true,
        .allocation_unit_size = CONFIG_WL_SECTOR_SIZE
    };

    esp_err_t err = esp_vfs_fat_spiflash_mount_rw_wl(
        MOUNT_BASE,
        PARTITION_LABEL,
        &mount_config,
        &g_extfw_wl_handle
    );

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to mount extfw (0x%X)", err);
        return false;
    }

    g_extfw_mounted = true;

    ESP_LOGI(TAG, "extfw mounted successfully");

    // Создаём директории, если их нет
    struct stat st;

    if (stat(MOUNT_BASE "/cross", &st) != 0) {
        ESP_LOGI(TAG, "Creating /cross directory");
        mkdir(MOUNT_BASE "/cross", 0775);
    }

    if (stat(MOUNT_BASE "/motor", &st) != 0) {
        ESP_LOGI(TAG, "Creating /motor directory");
        mkdir(MOUNT_BASE "/motor", 0775);
    }

    return true;
}
#include <dirent.h>
 
const char *get_firmwarename_from_flash(firmware_type_t firmware_type)
{
    static char found_name[256];

    const char *dir_path = NULL;

    switch (firmware_type)
    {
        case crossboard:
            dir_path = MOUNT_BASE "/cross";
            break;

        case motor_controller:
            dir_path = MOUNT_BASE "/motor";
            break;

        default:
            return NULL;
    }

    DIR *dir = opendir(dir_path);
    if (!dir)
        return NULL;

    struct dirent *entry;

    while ((entry = readdir(dir)) != NULL)
    {
        if (entry->d_name[0] == '.')
            continue;

        // важно: фильтр только прошивок
        if (strstr(entry->d_name, ".bin") == NULL)
            continue;

        snprintf(found_name, sizeof(found_name),  "%s",entry->d_name);

        closedir(dir);
        return found_name;
    }

    closedir(dir);
    return NULL;
}

bool check_extfw_files(firmware_type_t target){
	return get_firmwarename_from_flash(target) != NULL;
	
}
/*bool check_extfw_files(stm32_target_module_t target)
{
    const char *file_path = NULL;

    switch (target)
    {
        case cross:
            file_path = MOUNT_BASE "/cross/cross.bin";
            break;

        case motor:
            file_path = MOUNT_BASE "/motor/motor.bin";
            break;

        default:
            ESP_LOGE(TAG, "Unknown tartype");get file 
            return false;
    }

    struct stat st;

    if (stat(file_path, &st) == 0)
    {
        ESP_LOGI(TAG, "File exists: %s (%ld bytes)", file_path, (long)st.st_size);
        return true;
    }

    ESP_LOGW(TAG, "File not found: %s", file_path);
    return false;
}*/

//зачем тут монтировка
/*bool check_extfw_files(stm32_target_module_t target) {
    bool file_exists = false;
    const char *file_path = NULL;

    // 1. Определяем путь к файлу в зависимости от параметра
    switch (target) {
        case cross:
            file_path = MOUNT_BASE "/cross.bin";
            break;
        case motor:
            file_path = MOUNT_BASE "/motor.bin";
            break;
        default:
            ESP_LOGE(TAG, "Unknown target file type");
            return false;
    }

    // 2. Настройка параметров монтирования FATFS
    const esp_vfs_fat_mount_config_t mount_config = {
        .max_files = 1,
        .format_if_mount_failed = false, // Важно: не форматировать при ошибке
        .allocation_unit_size = CONFIG_WL_SECTOR_SIZE
    };
    
    wl_handle_t s_wl_handle = WL_INVALID_HANDLE;
    
    // 3. Монтируем раздел "extfw"
    esp_err_t err = esp_vfs_fat_spiflash_mount_rw_wl(MOUNT_BASE, "extfw", &mount_config, &s_wl_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Error mounting extfw (0x%X)", err);
        return false;
    }
    
    // 4. Проверяем наличие конкретного файла
    struct stat st;
    if (stat(file_path, &st) == 0) {
        ESP_LOGI(TAG, "File %s exist. Size: %ld bytes", file_path, st.st_size);
        file_exists = true;
    } else {
        ESP_LOGW(TAG, "File %s not found", file_path);
    }
    
    // 5. Освобождаем ресурсы и размонтируем раздел
    //esp_vfs_fat_spiflash_unmount_rw_wl(MOUNT_BASE, s_wl_handle);
    
    return file_exists;
}*/