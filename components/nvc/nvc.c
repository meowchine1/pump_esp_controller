/*
 * nvc.c
 *
 *  Created on: 5 авг. 2025 г.
 *      Author: katev
 */
#include "nvc.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include <stdint.h>

#define SERVER_DATA_NAMESPACE "nvc"
#define WIFI_NAMESPACE "wifi_nvs"
#define WIFI_KEY_SSID "ssid"
#define WIFI_KEY_PASS "pass"
#define PASSWORD_MAXLEN 32
#define VERSION_NAMESPACE "v_nsp"

static const char *TAG = "NVC";
int save_wifi_credentials(const char *ssid, const char *password) {
	nvs_handle_t nvs;
	esp_err_t err = nvs_open(WIFI_NAMESPACE, NVS_READWRITE, &nvs);
	if (err != ESP_OK) {
		ESP_LOGE(TAG, "Ошибка открытия NVS: %s", esp_err_to_name(err));
		return err;
	}

	err = nvs_set_str(nvs, WIFI_KEY_SSID, ssid);
	if (err != ESP_OK) {
		ESP_LOGE(TAG, "Ошибка записи SSID: %s", esp_err_to_name(err));
		nvs_close(nvs);
		return err;
	}

	err = nvs_set_str(nvs, WIFI_KEY_PASS, password);
	if (err != ESP_OK) {
		ESP_LOGE(TAG, "Ошибка записи пароля: %s", esp_err_to_name(err));
		nvs_close(nvs);
		return err;
	}

	err = nvs_commit(nvs);
	if (err != ESP_OK) {
		ESP_LOGE(TAG, "Ошибка коммита NVS: %s", esp_err_to_name(err));
	} else {
		ESP_LOGI(TAG, "Wi-Fi данные успешно сохранены");
	}

	nvs_close(nvs);
	return err;
}

// Загрузка SSID и пароля из NVS
int load_wifi_credentials(char *ssid_out, size_t ssid_size, char *pass_out,
						  size_t pass_size) {
	nvs_handle_t nvs;
	esp_err_t err = nvs_open(WIFI_NAMESPACE, NVS_READONLY, &nvs);
	if (err != ESP_OK) {
		ESP_LOGE(TAG, "Ошибка открытия NVS: %s", esp_err_to_name(err));
		return err;
	}

	err = nvs_get_str(nvs, WIFI_KEY_SSID, ssid_out, &ssid_size);
	if (err != ESP_OK) {
		ESP_LOGW(TAG, "SSID не найден или ошибка чтения: %s",
				 esp_err_to_name(err));
		nvs_close(nvs);
		return err;
	}

	err = nvs_get_str(nvs, WIFI_KEY_PASS, pass_out, &pass_size);
	if (err != ESP_OK) {
		ESP_LOGW(TAG, "Пароль не найден или ошибка чтения: %s",
				 esp_err_to_name(err));
		nvs_close(nvs);
		return err;
	}

	nvs_close(nvs);
	ESP_LOGI(TAG, "Wi-Fi данные успешно загружены");
	return ESP_OK;
}

void reset_all_nvs() {
	nvs_flash_erase();
	nvs_flash_init();
}

int get_password_by_ssid(const char *ssid, char *password_out) {
	nvs_handle_t nvs;
	esp_err_t err = nvs_open(WIFI_NAMESPACE, NVS_READONLY, &nvs);
	if (err != ESP_OK) {
		ESP_LOGE(TAG, "Ошибка открытия NVS: %s", esp_err_to_name(err));
		return err;
	}

	char stored_ssid[32] = {0};
	size_t ssid_size = sizeof(stored_ssid);
	err = nvs_get_str(nvs, WIFI_KEY_SSID, stored_ssid, &ssid_size);
	if (err != ESP_OK) {
		ESP_LOGW(TAG, "SSID не найден: %s", esp_err_to_name(err));
		nvs_close(nvs);
		return err;
	}

	if (strcmp(ssid, stored_ssid) != 0) {
		ESP_LOGW(TAG, "Запрошенный SSID не совпадает с сохранённым");
		nvs_close(nvs);
		return ESP_ERR_NOT_FOUND;
	}

	size_t pass_size = PASSWORD_MAXLEN;
	err = nvs_get_str(nvs, WIFI_KEY_PASS, password_out, &pass_size);
	if (err != ESP_OK) {
		ESP_LOGW(TAG, "Пароль не найден: %s", esp_err_to_name(err));
	} else {
		ESP_LOGI(TAG, "Пароль для SSID %s успешно загружен", ssid);
	}

	nvs_close(nvs);
	return err;
}

void test_nvs(void *arg) {
	char *ssid = "KATE";
	char *password = "123";
	save_wifi_credentials(ssid, password);
	char password_out[PASSWORD_MAXLEN];

	esp_err_t err = get_password_by_ssid(ssid, password_out);
	if (err == ESP_OK) {
		ESP_LOGI(TAG, "get_password_by_ssid: %s\n", password_out);
	} else {
		ESP_LOGE(TAG, "Failed to get password. err=0x%x\n", err);
	}
}

esp_err_t write_to_nvc(nvs_handle_t nvs, const char *key, const char *data) {
	esp_err_t err = nvs_set_str(nvs, key, data);
	if (err != ESP_OK) {
		ESP_LOGE(TAG, "Ошибка записи %s: %s", key, esp_err_to_name(err));
	}
	return err;
}

int nvc_write_new_version(const char *version_str) {
	if (!version_str) {
		ESP_LOGE(TAG, "Передана пустая строка версии");
		return ESP_ERR_INVALID_ARG;
	}

	nvs_handle_t nvs;
	esp_err_t err = nvs_open(VERSION_NAMESPACE, NVS_READWRITE, &nvs);
	if (err != ESP_OK) {
		ESP_LOGE(TAG, "Ошибка открытия NVS: %s", esp_err_to_name(err));
		return err;
	}

	err = nvs_set_str(nvs, "version", version_str);
	if (err != ESP_OK) {
		ESP_LOGE(TAG, "Ошибка записи версии: %s", esp_err_to_name(err));
		nvs_close(nvs);
		return err;
	}

	err = nvs_commit(nvs);
	if (err == ESP_OK) {
		ESP_LOGI(TAG, "Номер версии прошивки успешно сохранён: %s",
				 version_str);
	} else {
		ESP_LOGE(TAG, "Ошибка коммита NVS: %s", esp_err_to_name(err));
	}

	nvs_close(nvs);
	return err;
}

int nvc_get_actual_version(char *bufout, size_t buf_size) {
	if (!bufout || buf_size == 0) {
		ESP_LOGE(TAG, "Некорректный буфер для чтения версии");
		return ESP_ERR_INVALID_ARG;
	}

	nvs_handle_t nvs;
	esp_err_t err = nvs_open(VERSION_NAMESPACE, NVS_READONLY, &nvs);
	if (err != ESP_OK) {
		ESP_LOGE(TAG, "Ошибка открытия NVS: %s", esp_err_to_name(err));
		return err;
	}

	size_t required_size = buf_size;
	err = nvs_get_str(nvs, "version", bufout, &required_size);

	switch (err) {
	case ESP_OK:
		ESP_LOGI(TAG, "Текущая версия прошивки: %s", bufout);
		break;
	case ESP_ERR_NVS_NOT_FOUND:
		ESP_LOGW(TAG, "Версия не найдена в NVS");
		break;
	case ESP_ERR_NVS_INVALID_LENGTH:
		ESP_LOGE(TAG, "Буфер слишком мал: требуется %zu байт, доступно %zu",
				 required_size, buf_size);
		break;
	default:
		ESP_LOGE(TAG, "Ошибка чтения версии: %s", esp_err_to_name(err));
		break;
	}

	nvs_close(nvs);
	return err;
}

extern char  version_from_nvs[50];

int nvc_init(){
	nvc_get_actual_version(version_from_nvs);
	
}
/*esp_err_t write_server_data_to_nvc(server_data_t *server_data) {
	nvs_handle_t nvs;
	esp_err_t err = nvs_open(SERVER_DATA_NAMESPACE, NVS_READWRITE, &nvs);
	if (err != ESP_OK) {
		ESP_LOGE(TAG, "Ошибка открытия NVS: %s", esp_err_to_name(err));
		return err;
	}

	esp_err_t res;
	res = write_to_nvc(nvs, "location", server_data->location);
	if (res != ESP_OK) goto fail;
	res = write_to_nvc(nvs, "mac_val", server_data->mac_val);
	if (res != ESP_OK) goto fail;
	res = write_to_nvc(nvs, "pumpname", server_data->pumpname);
	if (res != ESP_OK) goto fail;
	res = write_to_nvc(nvs, "sernum", server_data->sernum);
	if (res != ESP_OK) goto fail;
	res = write_to_nvc(nvs, "token", server_data->token);
	if (res != ESP_OK) goto fail;

	err = nvs_commit(nvs);
	if (err != ESP_OK) {
		ESP_LOGE(TAG, "Ошибка коммита NVS: %s", esp_err_to_name(err));
	} else {
		ESP_LOGI(TAG, "Данные успешно сохранены в NVS");
	}

	nvs_close(nvs);
	return err;

fail:
	ESP_LOGE(TAG, "Ошибка записи ключа: %s", esp_err_to_name(res));
	nvs_close(nvs);
	return res;
}*/
