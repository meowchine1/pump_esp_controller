/*
 * logger.c
 *
 *  Created on: 5 янв. 2026 г.
 *      Author: dimer
 */

#include "logger.h"

#include <stdio.h>
#include <string.h>

#include "esp_attr.h"
#include "esp_log.h"
#include "esp_err.h"

#include "esp_heap_caps.h"

#include "nvs.h"
#include "nvs_flash.h"

#include "esp_spiffs.h"
#include "wifi_types.h"

#define TAG             "LOGGER"
#define NVS_NAMESPACE   "logger"
#define NVS_KEY_INDEX   "log_index"
#define SPIFFS_BASE     "/spiffs"
#define LOG_NAME_FMT    SPIFFS_BASE "/tele%06lu.txt"

esp_err_t logger_nvs_init(void)
{
    esp_err_t err = nvs_flash_init();

    switch (err) {

    case ESP_OK:
        // NVS инициализирована нами
        return ESP_OK;

    case ESP_ERR_NVS_NO_FREE_PAGES:
    case ESP_ERR_NVS_NEW_VERSION_FOUND:
        // NVS была инициализирована, но требует очистки
        ESP_ERROR_CHECK(nvs_flash_erase());
        return nvs_flash_init();

    case ESP_ERR_INVALID_STATE:
        // NVS уже инициализирована другим компонентом
        return ESP_OK;

    default:
        return err;
    }
}


esp_err_t logger_spiffs_init(void)
{
    esp_vfs_spiffs_conf_t conf = {
        .base_path = SPIFFS_BASE,
        .partition_label = NULL,
        .max_files = 8,
        .format_if_mount_failed = true
    };

    esp_err_t err = esp_vfs_spiffs_register(&conf);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "SPIFFS mount failed (%s)", esp_err_to_name(err));
        return err;
    }

    size_t total, used;
    esp_spiffs_info(NULL, &total, &used);
    ESP_LOGI(TAG, "SPIFFS: total=%d, used=%d", total, used);

    return ESP_OK;
}


static esp_err_t logger_get_next_index(uint32_t *index)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        return err;
    }

    uint32_t value = 0;
    err = nvs_get_u32(handle, NVS_KEY_INDEX, &value);
    if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND) {
        nvs_close(handle);
        return err;
    }

    value++;

    err = nvs_set_u32(handle, NVS_KEY_INDEX, value);
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }

    nvs_close(handle);

    if (err == ESP_OK) {
        *index = value;
    }

    return err;
}

esp_err_t logger_write_record(const void *data, size_t len)
{
    uint32_t index;
    esp_err_t err = logger_get_next_index(&index);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "NVS index error (%s)", esp_err_to_name(err));
        return err;
    }

    char path[64];
    snprintf(path, sizeof(path), LOG_NAME_FMT, (unsigned long)index);

    FILE *f = fopen(path, "wb");
    if (!f) {
        ESP_LOGE(TAG, "Failed to open file %s", path);
        return ESP_FAIL;
    }

    size_t written = fwrite(data, 1, len, f);
    fflush(f);
    fclose(f);

    if (written != len) {
        ESP_LOGE(TAG, "Write error (%d/%d)", written, len);
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Log written: %s (%d bytes)", path, len);
    return ESP_OK;
}


void app_using_example(void)
{
    ESP_ERROR_CHECK(logger_nvs_init());
    ESP_ERROR_CHECK(logger_spiffs_init());

    const char record[] =
        "temp=23.6;"
        "pressure=101.3;"
        "voltage=3.29\n";

    logger_write_record(record, sizeof(record) - 1);
}
void logger_init (void)
{
    ESP_ERROR_CHECK(logger_nvs_init());
    ESP_ERROR_CHECK(logger_spiffs_init());
	
	
}

EXT_RAM_BSS_ATTR  char telemetry_record[256];
void logger_write (void)
{ 
	
	//char record[144];

	get_http_pump_data(telemetry_record, sizeof(telemetry_record));
	logger_write_record(telemetry_record, sizeof(telemetry_record) - 1);
	ESP_LOGI(TAG, "logger_write_record = %s", telemetry_record);
	
}
#define NVS_KEY_LAST_SENT "last_sent"

bool update_last_telemetry_log_index(void){
	
}

void nvs_log_get_telemetry(void){
	
}

void print_nvs_saved_telemetry(void){
	
	
}

void logger_read (uint16_t  rec_num)
{
	
}

