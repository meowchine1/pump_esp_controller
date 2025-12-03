/*
 * my_ota.c
 */

#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_spiffs.h"
#include "mbedtls/sha256.h"
#include "my_ota.h"
#include "wifi_types.h"

static const char *TAG = "OTA";

// Храним ожидаемый SHA256 в виде строки (64 hex + '\0')
static char expected_sha256[65] = {0};

bool calc_file_sha256(char *out_hex, size_t out_len) {
    if (!out_hex || out_len < 65)
        return false;

    FILE *f = fopen(FIRMWARE_FILE_PATH_SPIFFS, "rb");
    if (!f)
        return false;

    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    mbedtls_sha256_starts(&ctx, 0);

    static uint8_t buf[512];
    size_t r;

    while ((r = fread(buf, 1, sizeof(buf), f)) > 0) {
        mbedtls_sha256_update(&ctx, buf, r);
    }
    fclose(f);

    uint8_t hash[32];
    mbedtls_sha256_finish(&ctx, hash);

    for (int i = 0; i < 32; i++) {
        sprintf(out_hex + i * 2, "%02x", hash[i]);
    }
    out_hex[64] = '\0';
    return true;
}

bool download_firmware_to_spiffs() {

    esp_http_client_config_t cfg = {
        .url = BASE_URL DOWNLOAD_FIRMWARE,
        .timeout_ms = 1500,
    };

    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (!client)
        return false;

    if (esp_http_client_open(client, 0) != ESP_OK) {
        ESP_LOGE(TAG, "open failed");
        esp_http_client_cleanup(client);
        return false;
    }

    esp_http_client_fetch_headers(client);

    // читаем SHA256 с сервера
    char *sha_hdr = NULL;
    if (esp_http_client_get_header(client, "X-Firmware-SHA256", &sha_hdr) != ESP_OK ||
        sha_hdr == NULL) {
        ESP_LOGE(TAG, "No SHA256 header");
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
        return false;
    }

    if (strlen(sha_hdr) != 64) {
        ESP_LOGE(TAG, "Invalid SHA header: %s", sha_hdr);
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
        return false;
    }

    // сохраняем строку SHA256
    strncpy(expected_sha256, sha_hdr, 64);
    expected_sha256[64] = 0;

    FILE *fw = fopen(FIRMWARE_FILE_PATH_SPIFFS, "wb");
    if (!fw) {
        ESP_LOGE(TAG, "Cannot open file for writing");
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
        return false;
    }

    static uint8_t buf[1024];
    int read_len;

    while ((read_len = esp_http_client_read(client, (char *)buf, sizeof(buf))) > 0) {
        fwrite(buf, 1, read_len, fw);
    }

    fclose(fw);
    esp_http_client_close(client);
    esp_http_client_cleanup(client);

    char calc_sha[65];
    if (!calc_file_sha256(calc_sha, sizeof(calc_sha))) {
        ESP_LOGE(TAG, "Failed to calc SHA");
        return false;
    }

    if (strcasecmp(calc_sha, expected_sha256) != 0) {
        ESP_LOGE(TAG, "SHA mismatch: expected %s, got %s", expected_sha256, calc_sha);
        return false;
    }

    ESP_LOGI(TAG, "Firmware downloaded OK");
    return true;
}
 
