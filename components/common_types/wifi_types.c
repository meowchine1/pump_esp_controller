/*
 * wifi_types.c
 *
 *  Created on: Dec 15, 2025
 *      Author: GTIUser
 */

#include "wifi_types.h"
#include "mbedtls/aes.h"
#include "mbedtls/base64.h"
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h" 
#include <stdio.h>
#include "esp_log.h"
#define AES_KEY_LEN 16

const uint8_t AES_KEY[AES_KEY_LEN] = {'h', 'Z', '4', 'i', 't', '2',
									  '0', 'a', 'b', 'c', '4', '8',
									  '9', 'd', '1', 'e'}; // 16 байт

int decrypt_aes_ctr_base64(const char *b64_input, uint8_t *output,
						   size_t *olen) {
	size_t b64_len = strlen(b64_input);
	uint8_t buf[256]; // буфер для base64 decode
	size_t decoded_len = 0;

	if (mbedtls_base64_decode(buf, sizeof(buf), &decoded_len,
							  (const uint8_t *)b64_input, b64_len) != 0)
		return -1;

	if (decoded_len < 8) // минимум nonce
		return -1;

	// первые 8 байт — nonce
	uint8_t nonce_counter[16] = {0};
	memcpy(nonce_counter, buf, 8); // nonce
	// вторые 8 байт = счётчик = 0 (начальное значение Counter.new)

	mbedtls_aes_context aes;
	mbedtls_aes_init(&aes);
	mbedtls_aes_setkey_enc(&aes, AES_KEY, 128);

	uint8_t stream_block[16] = {0};
	size_t nc_off = 0;

	// всё после nonce = ciphertext
	if (mbedtls_aes_crypt_ctr(&aes, decoded_len - 8, &nc_off, nonce_counter,
							  stream_block, buf + 8, output) != 0) {
		mbedtls_aes_free(&aes);
		return -1;
	}

	*olen = decoded_len - 8;
	mbedtls_aes_free(&aes);
	return 0;
}

const char *firmware_type_to_char(firmware_type_t firmware_type)
{
    switch (firmware_type)
    {
        case crossboard:
            return "crossboard";

        case motor_controller:
            return "mc";
        case esp: 
        	return "esp";

        default:
            return "unknown";
    }
}

void get_http_pump_data(char *payload, size_t payload_size) {
	// Формируем JSON-строку
	snprintf(payload, payload_size,
			 "{\"ID\":\"%s\",\"F\":%.2f,\"P\":%d,\"To\":%d,"
			 "\"Tm\":%d,\"Tb\":%.2f,\"Nm\":%.2f,\"U\":%d,\"t\":%.2f,\"UTC\":%"
			 "lu,\"DS\":%08lX}",
			 mac_value, MaxLflow, MaxPressure, To, Tm,
			 ((float)Tb * 9.0f / 5.0f) + 32.0f, // °C → °F
			 (float)TorqueNm,					// мН·м → Н·м
			 MaxBatU,
			 (float)ElongTime / 1000.0f, // мс → сек
			 (unsigned long)TimeStamp, (unsigned long)DALLASKEY);
}

 
extern QueueHandle_t internet_event_queue;
// Универсальный метод для добавления события в очередь
bool send_event_to_queue(Internet_state_t event) { 
	   
	if (internet_event_queue == NULL) {
        ESP_LOGE("QUEUE", "Queue not initialized");
        return false;
    }
    BaseType_t res = xQueueSend(internet_event_queue, &event, 0);
    if (res != pdPASS) {
        ESP_LOGE("QUEUE", "Failed to post event %d to queue", event);
        return false;
    }
    return true;
} 
