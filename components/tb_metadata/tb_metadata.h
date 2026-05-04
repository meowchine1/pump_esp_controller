// tb_metadata.h
// ThingsBoard pump metadata read/write over device HTTP API (ESP-IDF).
//
// Storage model:
//   - send_metadata() POSTs to CLIENT_SCOPE; a Rule Chain copies CLIENT -> SHARED.
//   - read_metadata() GETs from SHARED_SCOPE — the canonical store visible
//     to both the device and the dashboard widgets.
//
// Requires: esp_http_client, json (cJSON), and the mbedTLS certificate bundle
// (enable CONFIG_MBEDTLS_CERTIFICATE_BUNDLE in menuconfig).

#pragma once
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    char email[64];
    char project_name[64];
    char strand_diameter[32];
    char jack_serial_number[32];
    char required_pressure[32];
    char project_id[32];
    char pour_id[32];
    int  stress_number;            // widget type: integer
} pump_metadata_t;

// POSTs all fields to /api/v1/<token>/attributes (CLIENT_SCOPE).
// Returns ESP_OK on HTTP 200, ESP_FAIL otherwise.
esp_err_t send_metadata(const pump_metadata_t *m);

// GETs SHARED_SCOPE values and fills *m. Missing keys are left empty / 0.
// Returns ESP_OK on HTTP 200 + successful parse (including the case where
// the server has no metadata yet — *m will simply be empty).
esp_err_t read_metadata(pump_metadata_t *m);

#ifdef __cplusplus
}
#endif
