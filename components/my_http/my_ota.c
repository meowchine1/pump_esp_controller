#include "my_ota.h"
#include "esp_https_ota.h"
#include "esp_log.h"
//#include "esp_ota_ops.h"
#include "esp_timer.h"
#include "../../main/ui/ui.h"
#include "lvgl.h"

 
static const char *TAG = "OTA";

EXT_RAM_BSS_ATTR uint8_t fw_buffer[4096];

esp_err_t download_file_to_partition(
    esp_http_client_config_t http_config,
    firmware_type_t type)
{
    const char *dir_path = NULL;
    const char *file_path = NULL;

    switch (type)
    {
        case crossboard:
            dir_path  = FIRMWARE_MOUNT_BASE "/cross";
            file_path = FIRMWARE_MOUNT_BASE "/cross/cross.bin";
            break;

        case motor_controller:
            dir_path  = FIRMWARE_MOUNT_BASE "/motor";
            file_path = FIRMWARE_MOUNT_BASE "/motor/motor.bin";
            break;

        default:
            ESP_LOGE("OTA", "Unknown firmware type");
            return ESP_FAIL;
    }

    // --------------------------------------------------
    // 1. Проверка / создание директории
    // --------------------------------------------------
    struct stat st;

    if (stat(dir_path, &st) != 0)
    {
        if (mkdir(dir_path, 0777) != 0)
        {
            ESP_LOGE("OTA", "mkdir failed: %s", dir_path);
            return ESP_FAIL;
        }
    }

    // --------------------------------------------------
    // 2. Удаляем старый файл (если есть)
    // --------------------------------------------------
    if (stat(file_path, &st) == 0)
    {
        ESP_LOGW("OTA", "Old firmware found, deleting: %s", file_path);

        if (remove(file_path) != 0)
        {
            ESP_LOGE("OTA", "Failed to remove old firmware");
            return ESP_FAIL;
        }
    }

    // --------------------------------------------------
    // 3. HTTP client init
    // --------------------------------------------------
    esp_http_client_handle_t client = esp_http_client_init(&http_config);

    if (!client)
    {
        ESP_LOGE("OTA", "HTTP client init failed");
        return ESP_FAIL;
    }

    esp_err_t err = esp_http_client_open(client, 0);

    if (err != ESP_OK)
    {
        ESP_LOGE("OTA", "HTTP open failed: %s", esp_err_to_name(err));
        esp_http_client_cleanup(client);
        return err;
    }

    int total_size = esp_http_client_fetch_headers(client);

    if (total_size <= 0)
    {
        ESP_LOGW("OTA", "Unknown content length");
        esp_http_client_cleanup(client);
        return ESP_FAIL;
    }

    ESP_LOGI("OTA", "Firmware size: %d KB", total_size / 1024);

    // --------------------------------------------------
    // 4. Открываем файл для записи
    // --------------------------------------------------
    FILE *f = fopen(file_path, "wb");

    if (!f)
    {
        ESP_LOGE("OTA", "Failed to open file for write: %s", file_path);
        esp_http_client_cleanup(client);
        return ESP_FAIL;
    }

    // --------------------------------------------------
    // 5. Download loop
    // --------------------------------------------------
    int offset = 0;
    int last_pct = -1;
    int64_t t_start = esp_timer_get_time();

    while (1)
    {
        int read_bytes = esp_http_client_read(
            client,
            (char *)fw_buffer,
            sizeof(fw_buffer));

        if (read_bytes < 0)
        {
            ESP_LOGE("OTA", "HTTP read failed");
            err = ESP_FAIL;
            break;
        }

        if (read_bytes == 0)
        {
            err = ESP_OK;
            break;
        }

        if (fwrite(fw_buffer, 1, read_bytes, f) != read_bytes)
        {
            ESP_LOGE("OTA", "File write failed");
            err = ESP_FAIL;
            break;
        }

        offset += read_bytes;

        int pct = (total_size > 0)
                    ? (offset * 100 / total_size)
                    : -1;

        if (pct != last_pct && pct % 5 == 0)
        {
            last_pct = pct;

            float elapsed_s =
                (esp_timer_get_time() - t_start) / 1e6f;

            float speed_kbps =
                (elapsed_s > 0)
                ? (offset / 1024.0f / elapsed_s)
                : 0;

            int eta_s =
                (speed_kbps > 0)
                ? (int)((total_size - offset) / 1024.0f / speed_kbps)
                : -1;

            ESP_LOGI("OTA",
                     "Progress: %3d%%  %6d/%d KB  %.1f KB/s ETA: %ds",
                     pct,
                     offset / 1024,
                     total_size / 1024,
                     speed_kbps,
                     eta_s);
        }
    }

    // --------------------------------------------------
    // 6. Cleanup
    // --------------------------------------------------
    fclose(f);
    esp_http_client_close(client);
    esp_http_client_cleanup(client);

    if (err == ESP_OK)
    {
        ESP_LOGI("OTA", "Download complete: %s (%d KB)",
                 file_path,
                 offset / 1024);
    }
    else
    {
        ESP_LOGE("OTA", "Download failed, removing partial file");
        remove(file_path);
    }

    return err;
}

/*esp_err_t download_file_to_partition( esp_http_client_config_t http_config, firmware_type_t type)
{
	const char *dir_path = NULL;

    switch (type)
    {
        case crossboard:
            dir_path = FIRMWARE_MOUNT_BASE "/cross";
            break;

        case motor_controller:
            dir_path = FIRMWARE_MOUNT_BASE "/motor";
            break;

        default:
            ESP_LOGE("OTA", "Unknown firmware type");
            return ESP_FAIL;
    }
    
    
    struct stat st;
    if (stat(dir_path, &st) != 0)
    {
        if (mkdir(dir_path, 0777) != 0)
        {
            ESP_LOGE("OTA", "mkdir failed: %s", dir_path);
            return ESP_FAIL;
        }
    }
    
    
	
    esp_err_t err;

    const esp_partition_t* partition =
        esp_partition_find_first(
            ESP_PARTITION_TYPE_DATA,
            (esp_partition_subtype_t)0x40,
            "extfw"
        );

    if (!partition) {
        ESP_LOGE("OTA", "extfw partition not found");
        return ESP_FAIL;
    }

    ESP_LOGI("OTA",
             "Partition addr: 0x%08X size: %d KB",
             partition->address,
             partition->size / 1024);

    err = esp_partition_erase_range(
        partition,
        0,
        partition->size
    );

    if (err != ESP_OK) {

        ESP_LOGE("OTA",
                 "Partition erase failed");

        return err;
    }

    esp_http_client_handle_t client =
        esp_http_client_init(&http_config);

    if (!client) {

        ESP_LOGE("OTA",
                 "HTTP client init failed");

        return ESP_FAIL;
    }

    err = esp_http_client_open(client, 0);

    if (err != ESP_OK) {

        ESP_LOGE("OTA",
                 "HTTP open failed: %s",
                 esp_err_to_name(err));

        esp_http_client_cleanup(client);

        return err;
    }

    int total_size =
        esp_http_client_fetch_headers(client);
        
     if (total_size <= 0) {
	    ESP_LOGW("OTA", "unknown content length");
	    esp_http_client_cleanup(client);

        return err;
	}

    ESP_LOGI("OTA",
             "Firmware size: %d KB",
             total_size / 1024);

    if (total_size > partition->size) {

        ESP_LOGE("OTA",
                 "Firmware too large");

        esp_http_client_close(client);
        esp_http_client_cleanup(client);

        return ESP_FAIL;
    }
 
    int offset = 0;

    int last_pct = -1;

    int64_t t_start =
        esp_timer_get_time();

    while (true) {

        int read_bytes =
            esp_http_client_read(
                client,
                (char*)fw_buffer,
                sizeof(fw_buffer)
            );

        if (read_bytes < 0) {

            ESP_LOGE("OTA",
                     "HTTP read failed");

            err = ESP_FAIL;

            break;
        }

        if (read_bytes == 0) {

            err = ESP_OK;

            break;
        }
        
        if (offset + read_bytes > partition->size) {
		    ESP_LOGE("OTA", "overflow");
		    break;
		}
         

        err = esp_partition_write(
            partition,
            offset,
            fw_buffer,
            read_bytes
        );

        if (err != ESP_OK) {

            ESP_LOGE("OTA",
                     "Partition write failed");

            break;
        }

        offset += read_bytes;

        int pct =
            (total_size > 0)
            ? (offset * 100 / total_size)
            : -1;

        if (pct != last_pct &&
            pct % 5 == 0) {

            last_pct = pct;

            int64_t elapsed_us =
                esp_timer_get_time() - t_start;

            float elapsed_s =
                elapsed_us / 1e6f;

            float speed_kbps =
                (elapsed_s > 0)
                ? (offset / 1024.0f / elapsed_s)
                : 0;

            int eta_s =
                (speed_kbps > 0)
                ? (int)((total_size - offset)
                         / 1024.0f
                         / speed_kbps)
                : -1;

            ESP_LOGI("OTA",
                     "Progress: %3d%%  "
                     "%6d / %d KB  "
                     "%.1f KB/s  ETA: %ds",
                     pct,
                     offset / 1024,
                     total_size / 1024,
                     speed_kbps,
                     eta_s);

            lv_label_set_text_fmt(
                ui_GeneralInfo,
                "Progress: %3d%%\n"
                "%6d / %d KB\n"
                "%.1f KB/s\n"
                "ETA: %ds",
                pct,
                offset / 1024,
                total_size / 1024,
                speed_kbps,
                eta_s
            );
        }
    }

    esp_http_client_close(client);

    esp_http_client_cleanup(client);

    if (err == ESP_OK) {

        ESP_LOGI("OTA",
                 "Download complete: %d KB",
                 offset / 1024);
    }

    return err;
}*/

// ── вызывается из вашего кода вместо esp_https_ota() ──────────────────────
esp_err_t ota_update_with_progress(esp_https_ota_config_t *ota_cfg)
{
    esp_https_ota_handle_t ota_handle = NULL;

    // 1. Открываем соединение и читаем заголовки
    esp_err_t err = esp_https_ota_begin(ota_cfg, &ota_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_https_ota_begin failed: %s", esp_err_to_name(err));
        return err;
    }

    // 2. Получаем размер прошивки из Content-Length
    int total_size = esp_https_ota_get_image_size(ota_handle);
    if (total_size <= 0) {
        ESP_LOGW(TAG, "Размер прошивки неизвестен (нет Content-Length)");
    } else {
        ESP_LOGI(TAG, "Размер прошивки: %d байт (%.1f КБ)", 
                 total_size, total_size / 1024.0f);
    }

    int    last_pct     = -1;
    int64_t t_start     = esp_timer_get_time();  // мкс

    // 3. Цикл записи по кускам
    while (1) {
        err = esp_https_ota_perform(ota_handle);

        if (err == ESP_ERR_HTTPS_OTA_IN_PROGRESS) {
            // --- считаем прогресс ---
            int received = esp_https_ota_get_image_len_read(ota_handle);
            int pct = (total_size > 0) ? (received * 100 / total_size) : -1;

            // выводим каждые 5%
            if (pct != last_pct && pct % 5 == 0) {
                last_pct = pct;

                int64_t elapsed_us = esp_timer_get_time() - t_start;
                float   elapsed_s  = elapsed_us / 1e6f;
                float   speed_kbps = (elapsed_s > 0)
                                     ? (received / 1024.0f / elapsed_s)
                                     : 0;

                // ETA
                int eta_s = (speed_kbps > 0 && total_size > 0)
                            ? (int)((total_size - received) / 1024.0f / speed_kbps)
                            : -1;

                if (pct >= 0) {
                    ESP_LOGI(TAG, "Progress: %3d%%  %6d / %d KB  "
                                  "%.1f KB/s  ETA: %ds",
                             pct,
                             received / 1024, total_size / 1024,
                             speed_kbps,
                             eta_s);
                } else {
                    ESP_LOGI(TAG, "Download: %d   %.1f KB/s",
                             received / 1024, speed_kbps);
                }

                // ── сюда добавьте вывод на дисплей ──────────────────
                // display_ota_progress(pct, received, total_size, speed_kbps);
                   lv_label_set_text_fmt(ui_GeneralInfo,
                  "Progress: %3d%%  %6d / %d KB  "
                  "%.1f KB/s  ETA: %ds",
                  pct,
                  received / 1024, total_size / 1024,
                  speed_kbps,
                  eta_s                    
        );
            }

        } else {
            // err == ESP_OK  →  запись завершена
            // любая ошибка  →  выходим
            break;
        }
    }

    // 4. Финализация
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_https_ota_perform failed: %s", esp_err_to_name(err));
        esp_https_ota_abort(ota_handle);
        return err;
    }

    if (!esp_https_ota_is_complete_data_received(ota_handle)) {
        ESP_LOGE(TAG, "Partially Received");
        esp_https_ota_abort(ota_handle);
        return ESP_FAIL;
    }

    // итоговая статистика
    int64_t total_us   = esp_timer_get_time() - t_start;
    int     total_read = esp_https_ota_get_image_len_read(ota_handle);
    ESP_LOGI(TAG, "Done: %d KB in %.1f s  (%.1f KB/s",
             total_read / 1024,
             total_us / 1e6f,
             (total_read / 1024.0f) / (total_us / 1e6f));

    err = esp_https_ota_finish(ota_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_https_ota_finish failed: %s", esp_err_to_name(err));
        return err;
    }

    return ESP_OK;
}