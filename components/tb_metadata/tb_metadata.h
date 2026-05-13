// tb_metadata.h
// ThingsBoard pump metadata read/write over device HTTP API (ESP-IDF).
//
// Storage model:
//   - send_metadata() POSTs the 8 editable fields to CLIENT_SCOPE;
//     a Rule Chain copies CLIENT -> SHARED.
//   - read_metadata() GETs 10 fields from SHARED_SCOPE:
//       8 editable  : email, projectName, strandDiameter,
//                     jackSerialNumber, requiredPressure,
//                     projectId, pourId, stressNumber
//       2 read-only : deviceName, companyName
//
// Requires: esp_http_client, json (cJSON), and the mbedTLS certificate
// bundle (CONFIG_MBEDTLS_CERTIFICATE_BUNDLE in menuconfig).

#pragma once
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    // editable
    char email[64];
    char project_name[64];
    char strand_diameter[10];
    char jack_serial_number[32];
    char required_pressure[10];
    char project_id[32];
    char pour_id[32];
    char stress_number[10];

    // read-only mirrors of entity fields
    char device_name[64];
    char company_name[64];
} pump_metadata_t;

char *make_update_json(const pump_metadata_t *new_data, const pump_metadata_t *old_data);

// POSTs the 8 editable fields. The 2 read-only fields are never sent.
// `m` may contain anything in device_name/company_name — it is ignored.
//esp_err_t send_metadata(const pump_metadata_t *m);
esp_err_t send_metadata(const char *json_body);

// Convenience: POST an arbitrary already-built JSON body (e.g. a diff)
// to /api/v1/<token>/attributes. Useful for "send only changed fields".
// `json_body` must be a valid JSON object string.
esp_err_t send_metadata_raw(const char *json_body);

// GETs all 10 fields. Missing keys are left empty / 0.
esp_err_t read_metadata(pump_metadata_t *m);

#ifdef __cplusplus
}
#endif
