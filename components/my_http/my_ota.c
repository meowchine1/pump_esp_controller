#include "my_ota.h"
#include "esp_https_ota.h"
#include "esp_log.h"
//#include "esp_ota_ops.h"
#include "esp_timer.h"
#include "../../main/ui/ui.h"
#include "lvgl.h"

static const char *TAG = "OTA";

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