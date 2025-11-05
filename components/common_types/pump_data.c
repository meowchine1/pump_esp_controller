/*
 * pump_data.c
 *
 *  Created on: 17 сент. 2025 г.
 *      Author: katev
 */
 #include <stdio.h>   // для snprintf, printf 
#include <string.h>

#include "pump_data.h"

#include "mbedtls/aes.h"
#include "mbedtls/base64.h"

const uint8_t AES_KEY[AES_KEY_LEN] = {'h', 'Z', '4', 'i', 't', '2', '0', 'a', 'b', 'c', '4', '8', '9', 'd', '1', 'e'}; // 16 байт
ota_state_t ota_state = OTA_NO_UPDATES;


void get_http_pump_data(char *payload, size_t payload_size) {

    // Формируем JSON-строку
    snprintf(payload, payload_size,
             "{\"ID\":\"%s\",\"F\":%.2f,\"P\":%d,\"To\":%d,"
             "\"Tm\":%d,\"Tb\":%.2f,\"Nm\":%.2f,\"U\":%d,\"t\":%.2f,\"UTC\":%lu}",
             mac_value,
             MaxLflow,
             MaxPressure,
             To,
             Tm,
             ((float)Tb * 9.0f / 5.0f) + 32.0f,   // °C → °F
             (float)TorqueNm,                      // мН·м → Н·м
             MaxV,
             (float)ElongTime / 1000.0f,          // мс → сек
             (unsigned long)TimeStamp);
}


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


