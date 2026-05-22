# Проект: pump_disp_esp — ESP32-S3 как SWD-программатор для STM32G431

## Что это
ESP32-S3 (ESP-IDF) прошивает два STM32G431CBU6 по SWD (bit-bang),
без аппаратного NRST. Порт Free-DAP / Adafruit_DAP из Arduino.
Компонент: components/Adafruit_DAP/

## Железо
- Таргет "cross":  SWCLK=GPIO15, SWDIO=GPIO16  — РАБОТАЕТ, прошивается
- Таргет "motor":  SWCLK=GPIO5,  SWDIO=GPIO4   — ЗАЛОЧЕН (WRP/PCROP на Bank1)
- NRST и BOOT0 у обоих НЕДОСТУПНЫ (не разведены)
- Оба чипа: DID=0x468, 128 KB, DBANK=1 (dual-bank режим, страницы 2 КБ, 64 стр)

## Текущее состояние
- cross: IDCODE 0x2BA01477, RDP=0xAA, CRC32 флеша = 0x3d7f04fc, дамп OB читается
- motor: ST-Link/CubeProgrammer коннектятся без NRST и видят RDP=0,
  но Bank1 защищён WRP/PCROP. Снять можно только регрессией RDP 0->1->0
  (mass erase). Через ESP линк к motor нестабилен / NO_TARGET.
- Прошивка motor НЕ нужна, можно стирать.

## Ключевые файлы компонента
- dap.c / dap.h         — низкоуровневый SWD (bit-bang)
- dap_config.c/.h       — GPIO ESP32-S3 (прямой MMIO), pin contexts, nRESET optional
- Ada_DAP.c/.h          — DAP transport (dap_read/write_word/block, reset_link, target_prepare)
- DAP_STM32.c/.h        — stm_select, flash unlock/lock
- DAP_STM32G4_flash.c   — erase/program под G4 (двойные слова, PG bit)
- stm_fw_update.c       — get_stm32_crc, stm_fw_update, load_fw_image
- stm_connect_under_reset.c — vector-catch connect-under-reset (для убегающего motor)
- dap_dump_option_bytes.c   — чтение/парсинг OB

## Известные нюансы (НЕ регрессировать)
- DAP_CONFIG_PACKET_SIZE=512; hid_buffer[] должен быть >= этого
- dap_read_block/write_block: max_size = (PACKET_SIZE-5)&~3, при FAULT -> dap_clear_sticky()+return false
- dap_target_prepare: ОБЯЗАН ждать CDBGPWRUPACK|CSYSPWRUPACK (0xA0000000)
- dap_swj_clock баг: частота шла как кол-во NOP; dap_setup_clock теперь us-задержка
- FLASH_SIZE регистр: брать & 0xFFFF (не >>16)
- stm_erase_range: dual_bank определять по (FLASH_OPTR>>22)&1, НЕ по размеру флеша
- Память: крупные буферы класть в PSRAM (heap_caps_malloc MALLOC_CAP_SPIRAM),
  internal RAM дефицитна (LVGL)

## Логи / теги
esp_log_level_set настроен на теги: MAIN, DAP, STM, CUR, EXTFW_CHECK, OB.
Использовать ТОЛЬКО эти теги, иначе строки режутся фильтром ESP_LOG_ERROR.

## Текущая задача
Поймать motor в стабильный halt (vector catch без NRST), прочитать OB,
затем автономно снять WRP/PCROP двухфазной регрессией RDP 0->1->0 + mass erase.
Если поймать не удаётся — рассматриваем разводку NRST на свободный GPIO.