/*
 * wifi_types.h
 *
 *  Created on: 9 сент. 2025 г.
 *      Author: katev
 */

#pragma once
#ifndef COMPONENTS_COMMON_TYPES_WIFI_TYPES_H_
#define COMPONENTS_COMMON_TYPES_WIFI_TYPES_H_
#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

extern uint32_t dallas_key;

#define MAX_SSID_LEN 32
#define MAX_PASSWORD_LEN 16
#define MAX_WIFI 3
#define URL_BUF_LEN 256
#define PATH_BUF_LEN 256
#define RESP_BUF_LEN 512
#define CTBUF_LEN 32

#define MAX_HTTP_OUTPUT_BUFFER 2048

// =========================
// BASE
// =========================
#define BASE_HOST "pump.iotex.biz"
#define BASE_URL_NOT_HTTPS "http://" BASE_HOST
#define BASE_URL "https://" BASE_HOST

// =========================
// PATHS (убрали дубли домена)
// =========================
#define GET_OTA_STATUS_WALTER "/api?mac=%s&type=OTA&firmware_type=%s"
#define GET_COMMON_INFO_WALTER "/api?mac=%s&type=INIT&memory_type=%d&dallas_key=%08lX"

// =========================
// ORBIC (теперь через BASE_URL)
// =========================
#define GET_OTA_STATUS_ORBIC BASE_URL GET_OTA_STATUS_WALTER
#define GET_COMMON_INFO_ORBIC BASE_URL GET_COMMON_INFO_WALTER
#define DOWNLOAD_FIRMWARE_ORBIC BASE_URL "/download_firmware?mac=%s&firmware_type=%s"

// =========================
// THINGSBOARD (убрали хардкод домена в строке)
// =========================
#define THINGSBOARD_HOST "thingsboard.cloud"
#define POST_PUMP_THINGSBOARD "https://" THINGSBOARD_HOST "%s"

// =========================
// CONFIG
// =========================
#define PYTHON_HOST BASE_HOST
#define PYTHON_PORT 8000
#define THINGSBOARD_PORT 80

#define PUMP_DATA_LEN 256
#define TELEMETRY_RECORD_SIZE 256

#define FIRMWARE_MOUNT_BASE "/extfw"

extern int16_t MaxPressure, MaxSpeed, MaxBatU, To, Tm, Tb;
extern uint32_t TorqueNm;
extern uint32_t TimeStamp;
extern uint32_t DALLASKEY;
extern uint32_t ElongTime;
extern float MaxLflow;
extern uint8_t mac[6];
extern char token[64];
extern char mac_value[18];

typedef struct {
	char ssid[MAX_SSID_LEN];
	char password[MAX_PASSWORD_LEN];
} wifi_cred_t;


/*  valid_battery field rules
		valid battery      approved battery
		0                             1         =  запрещена работа без далласа и даллас лицензирован 
		1                             0         =  разешена работа без далласа и даллас не лицензирован
		1                             1         =  разрешена работа без далласа и даллас лицензирован
		0                             0         =  запрещена работа без далласа и даллас не лицензирован 
		*/ 
typedef struct {
	wifi_cred_t wifi_credentials[MAX_WIFI];
	int cred_count;
	char location[64];
	char mac_val[32];
	char pumpname[64];
	char sernum[64];
	char token[64];
	uint32_t utc;
	bool valid;
	int8_t valid_battery;
} server_data_t;

typedef enum {
	INTERNET_STATE_SEND_TELEMETRY = 0,
	INTERNET_STATE_CHECK_SERVER_UPDATES,
	INTERNET_STATE_CHECK_CROSS_UPDATES,
	INTERNET_STATE_CHECK_MOTOR_UPDATES,
	INTERNET_STATE_FIX_CONNECTION,
	INTERNET_STATE_PRINT_ALL_FILES

} Internet_state_t;

typedef enum{
	cross,
	motor
} stm32_target_module_t;


typedef enum{
	crossboard,
	motor_controller,
	esp
} firmware_type_t;

const char* firmware_type_to_char(firmware_type_t firmware_type);

/*
typedef enum {
	INTERNET_STATE_INIT = 0,
	INTERNET_STATE_SEND_TELEMETRY,
	INTERNET_STATE_WAITING,
	INTERNET_STATE_ERROR,
	INTERNET_STATE_STOPPED
} Internet_state_t;*/

int decrypt_aes_ctr_base64(const char *b64_input, uint8_t *output,
						   size_t *olen);

bool send_event_to_queue(Internet_state_t event);

void get_http_pump_data(char *payload, size_t payload_size);
#ifdef __cplusplus
}
#endif

#endif /* COMPONENTS_COMMON_TYPES_WIFI_TYPES_H_ */