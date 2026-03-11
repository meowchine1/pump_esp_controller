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
// #include "esp_err.h"
#include "esp_log.h"

#include "esp_heap_caps.h"

#include "nvs.h"
#include "nvs_flash.h"

#include "esp_spiffs.h"
#include "wifi_types.h"

#define TAG "LOGGER"
#define NVS_NAMESPACE "logger"
#define NVS_KEY_INDEX "log_index"

#define SPIFFS_BASE "/spiffs"
#define LOG_NAME_FMT SPIFFS_BASE "/tele%06lu.txt"

esp_err_t logger_nvs_init(void) {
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

esp_err_t logger_spiffs_init(void) {
	esp_vfs_spiffs_conf_t conf = {.base_path = SPIFFS_BASE,
								  .partition_label = "storage",
								  .max_files = 8,
								  .format_if_mount_failed = true};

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

#define NVS_KEY_WRITE_INDEX "w_idx"
#define NVS_KEY_READ_INDEX "r_idx"
#define MAX_RECORDS 7000
typedef enum {
	LOGGER_GET_NEXT_INDEX, // для записи (инкремент)
	LOGGER_READ_INDEX,	   // для чтения (без инкремента)
	LOGGER_INCREASE_READ_INDEX,
	LOGGER_GET_LAST_INDEX
} logger_index_type_t;

static esp_err_t logger_get_index(logger_index_type_t type, uint32_t *index) {
	if (!index) {
		return ESP_ERR_INVALID_ARG;
	}

	nvs_handle_t handle;
	esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
	if (err != ESP_OK) {
		return err;
	}

	const char *key;
	uint32_t value = 0;

	if (type == LOGGER_GET_NEXT_INDEX) {
		key = NVS_KEY_WRITE_INDEX;
	} else if (type == LOGGER_READ_INDEX) {
		key = NVS_KEY_READ_INDEX;
	} else if (type == LOGGER_INCREASE_READ_INDEX) {
		key = NVS_KEY_READ_INDEX;
	} else if (type == LOGGER_GET_LAST_INDEX) {
		key = NVS_KEY_WRITE_INDEX;
	} else {
		ESP_LOGE(TAG, "Invalid type of nvs key");
		nvs_close(handle);
		return ESP_ERR_INVALID_ARG;
	}

	err = nvs_get_u32(handle, key, &value);
	if (err == ESP_ERR_NVS_NOT_FOUND) {
		value = 0;
		err = ESP_OK;
	}
	if (err != ESP_OK) {
		nvs_close(handle);
		return err;
	}

	bool need_increment =
		(type == LOGGER_GET_NEXT_INDEX) || (type == LOGGER_INCREASE_READ_INDEX);
	if (need_increment) {
		value = (value + 1) % MAX_RECORDS;
		err = nvs_set_u32(handle, key, value);
		if (err == ESP_OK) {
			err = nvs_commit(handle);
		}
	}
	nvs_close(handle);

	if (err == ESP_OK) {
		*index = value;
	}

	return err;
}

bool exist_unsended_records(void) {
	uint32_t last_index;
	uint32_t read_index;
	logger_get_index(LOGGER_GET_LAST_INDEX, &last_index);
	logger_get_index(LOGGER_READ_INDEX, &read_index);
	ESP_LOGI(TAG, "last_index = %d, read_index = %d", last_index, read_index);

	return last_index != read_index;
}

esp_err_t logger_check_records_0_80(void) {
	char path[64];
	uint32_t found = 0;

	for (uint32_t i = 0; i <= 80; i++) {
		snprintf(path, sizeof(path), LOG_NAME_FMT, (unsigned long)i);

		FILE *f = fopen(path, "rb");
		if (f) {
			fclose(f);
			ESP_LOGI(TAG, "Record exists: %s", path);
			found++;
		}
	}

	ESP_LOGI(TAG, "Records found in range 0..80: %lu", (unsigned long)found);
	return found ? ESP_OK : ESP_ERR_NOT_FOUND;
}

esp_err_t logger_write_record(const void *data, size_t len) {

	// Get current write index
	uint32_t index;
	esp_err_t err = logger_get_index(LOGGER_GET_LAST_INDEX, &index);
	if (err != ESP_OK) {
		ESP_LOGE(TAG, "NVS index error (%s)", esp_err_to_name(err));
		return err;
	}

	// Get current read index
	uint32_t read_index;
	err = logger_get_index(LOGGER_READ_INDEX, &read_index);
	if (err != ESP_OK) {
		ESP_LOGE(TAG, "NVS read index error (%s)", esp_err_to_name(err));
		return err;
	}

	// Calculate next write index
	uint32_t next_index = (index + 1) % MAX_RECORDS;

	// Check buffer full
	if (next_index == read_index) {
		ESP_LOGW(TAG, "Logger buffer full");
		return ESP_ERR_NO_MEM;
	}

	index = next_index;

	char path[64];
	snprintf(path, sizeof(path), LOG_NAME_FMT, (unsigned long)index);
	ESP_LOGI(TAG, "Write into file path = %s", path);

	// Write pump data packet to SPIFFS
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

	// Update write index in NVS
	err = logger_get_index(LOGGER_GET_NEXT_INDEX, &index);
	if (err != ESP_OK) {
		ESP_LOGE(TAG, "NVS index error (%s)", esp_err_to_name(err));
		return err;
	}

	return ESP_OK;
}

EXT_RAM_BSS_ATTR char telemetry_record[TELEMETRY_RECORD_SIZE];
void logger_write(void) {
	size_t len = TELEMETRY_RECORD_SIZE;
	get_http_pump_data(telemetry_record, len);
	logger_write_record(telemetry_record, len);
	ESP_LOGI(TAG, "logger_write_record = %s", telemetry_record);
}

esp_err_t logger_increase_send_record_index() {
	// Get next uid for the pump record
	uint32_t read_idx;
	esp_err_t err = logger_get_index(LOGGER_INCREASE_READ_INDEX, &read_idx);

	return err;
}
esp_err_t logger_nvs_reset_indices(void) {
	nvs_handle_t nvs;
	esp_err_t err = nvs_open("logger", NVS_READWRITE, &nvs);
	if (err != ESP_OK) {
		ESP_LOGE(TAG, "nvs_open failed (%s)", esp_err_to_name(err));
		return err;
	}

	err = nvs_erase_key(nvs, NVS_KEY_WRITE_INDEX);
	if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND) {
		ESP_LOGE(TAG, "Failed to erase %s (%s)", NVS_KEY_WRITE_INDEX,
				 esp_err_to_name(err));
		nvs_close(nvs);
		return err;
	}

	err = nvs_erase_key(nvs, NVS_KEY_READ_INDEX);
	if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND) {
		ESP_LOGE(TAG, "Failed to erase %s (%s)", NVS_KEY_READ_INDEX,
				 esp_err_to_name(err));
		nvs_close(nvs);
		return err;
	}

	err = nvs_commit(nvs);
	if (err != ESP_OK) {
		ESP_LOGE(TAG, "nvs_commit failed (%s)", esp_err_to_name(err));
	} else {
		ESP_LOGI(TAG, "NVS indices reset (w_idx, r_idx)");
	}

	nvs_close(nvs);
	return err;
}
esp_err_t logger_get_record(char *data, size_t len) {
	if (!data || len < TELEMETRY_RECORD_SIZE) {
		return ESP_ERR_INVALID_ARG;
	}

	uint32_t read_idx;

	esp_err_t err = logger_get_index(LOGGER_READ_INDEX, &read_idx);
	if (err != ESP_OK) {
		return err;
	}

	read_idx = (read_idx + 1) % MAX_RECORDS;
	char path[64];
	snprintf(path, sizeof(path), LOG_NAME_FMT, (unsigned long)read_idx);
	ESP_LOGI(TAG, "Read file path = %s", path);

	FILE *f = fopen(path, "rb");
	if (!f) {
		ESP_LOGW(TAG, "No record to read: %s", path);
		logger_nvs_reset_indices();
		return ESP_ERR_NOT_FOUND;
	}

	size_t read = fread(data, 1, len, f);
	fclose(f);

	if (read == 0) {
		ESP_LOGE(TAG, "Read error: %s", path);
		return ESP_FAIL;
	}

	ESP_LOGI(TAG, "logger_get_record = %s", data);

	return ESP_OK;
}

void print_all_pump_records(void) {
	uint32_t read_idx = 20;
	char path[64];
	char data[270];
	 

	while (read_idx < 1000) {
		snprintf(path, sizeof(path), LOG_NAME_FMT, (unsigned long)read_idx);
		ESP_LOGI(TAG, "Read file path = %s", path);

		FILE *f = fopen(path, "rb");
		if (!f) {
			ESP_LOGW(TAG, "No record to read: %s", path);
			//break;
		} else {

			size_t read = fread(data, 1, 250, f);
			fclose(f);

			if (read == 0) {
				ESP_LOGE(TAG, "Read error: %s", path);
				//break;
			}

			ESP_LOGI(TAG, "logger_get_record = %s", data);
			 
		}
		
		read_idx++;
	}
}

/*void test_print_nvs_saved_telemetry(void) {
	char body[TELEMETRY_RECORD_SIZE];
	logger_get_record(body, TELEMETRY_RECORD_SIZE);
	ESP_LOGI(TAG, "logger_read_record = %s", body);
}*/

void app_using_example(void) {
	ESP_ERROR_CHECK(logger_nvs_init());
	ESP_ERROR_CHECK(logger_spiffs_init());

	const char record[] = "temp=23.6;"
						  "pressure=101.3;"
						  "voltage=3.29\n";

	logger_write_record(record, sizeof(record) - 1);
}
void logger_init(void) {
	ESP_ERROR_CHECK(logger_nvs_init());
	ESP_ERROR_CHECK(logger_spiffs_init());
}
