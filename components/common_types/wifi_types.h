/*
 * wifi_types.h
 *
 *  Created on: 9 сент. 2025 г.
 *      Author: katev
 */

#ifdef __cplusplus
extern "C" {
#endif

#pragma once
#ifndef COMPONENTS_COMMON_TYPES_WIFI_TYPES_H_
#define COMPONENTS_COMMON_TYPES_WIFI_TYPES_H_

#include <stdint.h>

#define MAX_HTTP_OUTPUT_BUFFER 2048

#define  BASE_URL "http://162.214.96.65:8000"

#define GET_URL "http://162.214.96.65:8000"
// THINGSBOARD_PATH_POST "/api/v1/vyHliCXI34N7OzhWaDl7/telemetry"
#define THINGSBOARD_HOST "thingsboard.cloud"
#define THINGSBOARD_PORT 80

// GET_STRING = "http://162.214.96.65:8000/api?mac="
#define GET_STR_WALTER "/api?mac="

/*#define GET_LAST_FIRMWARE_VERSION "/last_firmware_version"
#define GET_LAST_FIRMWARE "/last_firmware"*/

#define CHECK_OTA_UPDATES "/updates_check"
#define DOWNLOAD_FIRMWARE "/download_firmware"
#define FIRMWARE_FILE_PATH_SPIFFS "/spiffs/firmware.bin"
//#define DOWNLOAD_FIRMWARE_BIN "http://162.214.96.65:8000/download_firmware_bin"
#define FIRMWARE_CHUNK_SIZE  512 

#define GET_SHA256_FIRMWARE "/firmware_sha"
 

#define FIRMWARE_VERSION_CTBUF_SIZE 64
#define FIRMWARE_VERSION_RESPBUF_SIZE 512
#define OTA_BUFFER_SIZE 512

#define LAST_FIRMWARE_CTBUF_SIZE 64
#define LAST_FIRMWARE_RESPBUF_SIZE 512

#define GET_STR_ORBIC "http://162.214.96.65:8000/api?mac="
#define PYTHON_SERVER_HOST "162.214.96.65"
#define PYTHON_SERVER_PORT 8000

#define MAX_SSID_LEN 32
#define MAX_PASSWORD_LEN 256
#define MAX_WIFI 5
typedef struct {
	char ssid[MAX_SSID_LEN];
	char password[MAX_PASSWORD_LEN];
} wifi_cred_t;

typedef struct {
	wifi_cred_t wifi_credentials[MAX_WIFI];
	int cred_count;
	char location[64];
	char mac_val[32];
	char pumpname[64];
	char sernum[64];
	char token[64];
	uint32_t utc;
} server_data_t;

enum OTA_Server_return_t {
	UPDATES,
	NO_UPDATES,
	QUERY_ERROR,
	RING_ERROR,
	UNDEFINED,
	JSON_ERROR
};

#ifdef __cplusplus
}
#endif

#endif /* COMPONENTS_COMMON_TYPES_WIFI_TYPES_H_ */