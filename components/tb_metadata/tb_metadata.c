// tb_metadata.c
// Pump metadata read/write — uses the unified net_http layer, so it works
// over either LTE (modem) or WiFi (esp_http_client) automatically.

#include "tb_metadata.h"

#include <string.h>
#include <stdlib.h>
#include <stdio.h>

#include "esp_log.h"
#include "esp_heap_caps.h"
#include "cJSON.h"

#include "net_http.h"

extern char token[64]; //const char *DEVICE_TOKEN;

static const char *TAG = "tb_metadata";

#define TB_HOST  "https://thingsboard.cloud"

// All 10 keys queried in one read.
#define SHARED_KEYS \
    "email,projectName,strandDiameter,jackSerialNumber," \
    "requiredPressure,projectId,pourId,stressNumber," \
    "deviceName,companyName"

// ---- helpers ---------------------------------------------------------------

static void json_copy_str(char *dst, size_t dst_size,
                          const cJSON *obj, const char *key) {
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (cJSON_IsString(item) && item->valuestring) {
        snprintf(dst, dst_size, "%s", item->valuestring);
    } else {
        dst[0] = '\0';
    }
}

// Allocate a temporary buffer in PSRAM. Returns NULL on failure.
static char *psram_alloc(size_t size) {
    char *p = (char *)heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p) p = (char *)heap_caps_malloc(size, MALLOC_CAP_8BIT);  // fallback
    return p;
}

// `token` имеет формат "/api/v1/<TOKEN>/telemetry".
// Возвращает длину базовой части "/api/v1/<TOKEN>" (без "/telemetry").
// Если суффикс не найден — возвращает strlen(token), то есть берём как есть.
static size_t token_base_len(const char *t) {
    static const char SUFFIX[] = "/telemetry";
    static const size_t SUFFIX_LEN = sizeof(SUFFIX) - 1;

    size_t n = strlen(t);
    if (n >= SUFFIX_LEN &&
        memcmp(t + n - SUFFIX_LEN, SUFFIX, SUFFIX_LEN) == 0) {
        return n - SUFFIX_LEN;
    }
    return n;
}

// ---- write -----------------------------------------------------------------

esp_err_t send_metadata(const pump_metadata_t *m) {
    if (!m) return ESP_ERR_INVALID_ARG;

    cJSON *root = cJSON_CreateObject();
    if (!root) return ESP_ERR_NO_MEM;

    cJSON_AddStringToObject(root, "email",            m->email);
    cJSON_AddStringToObject(root, "projectName",      m->project_name);
    cJSON_AddStringToObject(root, "strandDiameter",   m->strand_diameter);
    cJSON_AddStringToObject(root, "jackSerialNumber", m->jack_serial_number);
    cJSON_AddStringToObject(root, "requiredPressure", m->required_pressure);
    cJSON_AddStringToObject(root, "projectId",        m->project_id);
    cJSON_AddStringToObject(root, "pourId",           m->pour_id);
    cJSON_AddNumberToObject(root, "stressNumber",     m->stress_number);

    char *payload = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (!payload) return ESP_ERR_NO_MEM;

    return send_metadata_raw(payload) == ESP_OK ? (free(payload), ESP_OK)
                                                : (free(payload), ESP_FAIL);
}

esp_err_t send_metadata_raw(const char *json_body) {
    if (!json_body || !*json_body) return ESP_ERR_INVALID_ARG;

    char url[128];
    //snprintf(url, sizeof(url), TB_HOST "%s/attributes", token);
    int base = (int)token_base_len(token);
	snprintf(url, sizeof(url), TB_HOST "%.*s/attributes", base, token);
	ESP_LOGD(TAG, "send URL %s", url);
    net_http_req_t req = {
        .method     = NET_POST,
        .url        = url,
        .body       = json_body,
        .body_len   = 0,        // strlen
        .resp       = NULL,     // we don't need the response body
        .resp_size  = 0,
        .timeout_ms = 20000,
    };

    int status = net_http_perform(&req);
    if (status == 200) return ESP_OK;
    ESP_LOGW(TAG, "send_metadata: status=%d", status);
    return ESP_FAIL;
}

// ---- read ------------------------------------------------------------------

esp_err_t read_metadata(pump_metadata_t *m) {
    if (!m) return ESP_ERR_INVALID_ARG;
    memset(m, 0, sizeof(*m));

    char url[256];
    //snprintf(url, sizeof(url),TB_HOST "/api/v1/%s/attributes?sharedKeys=" SHARED_KEYS,token);
    int base = (int)token_base_len(token);
	snprintf(url, sizeof(url), TB_HOST "%.*s/attributes?sharedKeys=" SHARED_KEYS, base, token);
	ESP_LOGD(TAG, "read URL %s", url);
    // 1024 bytes is enough for the full 10-key response (~500 bytes typical).
    const size_t RESP_CAP = 1024;
    char *resp = psram_alloc(RESP_CAP);
    if (!resp) return ESP_ERR_NO_MEM;
    resp[0] = '\0';

    net_http_req_t req = {
        .method     = NET_GET,
        .url        = url,
        .body       = NULL,
        .body_len   = 0,
        .resp       = resp,
        .resp_size  = RESP_CAP,
        .timeout_ms = 20000,
    };

    int status = net_http_perform(&req);
    if (status != 200) {
        ESP_LOGW(TAG, "read_metadata: status=%d", status);
        free(resp);
        return ESP_FAIL;
    }
    if (resp[0] == '\0') {
        // Server has no shared attributes for this device yet — not an error.
        free(resp);
        return ESP_OK;
    }

    cJSON *root = cJSON_Parse(resp);
    free(resp);
    if (!root) {
        ESP_LOGW(TAG, "read_metadata: JSON parse failed");
        return ESP_FAIL;
    }

    const cJSON *shared = cJSON_GetObjectItemCaseSensitive(root, "shared");
    if (cJSON_IsObject(shared)) {
        json_copy_str(m->email,              sizeof(m->email),              shared, "email");
        json_copy_str(m->project_name,       sizeof(m->project_name),       shared, "projectName");
        json_copy_str(m->strand_diameter,    sizeof(m->strand_diameter),    shared, "strandDiameter");
        json_copy_str(m->jack_serial_number, sizeof(m->jack_serial_number), shared, "jackSerialNumber");
        json_copy_str(m->required_pressure,  sizeof(m->required_pressure),  shared, "requiredPressure");
        json_copy_str(m->project_id,         sizeof(m->project_id),         shared, "projectId");
        json_copy_str(m->pour_id,            sizeof(m->pour_id),            shared, "pourId");

        const cJSON *sn = cJSON_GetObjectItemCaseSensitive(shared, "stressNumber");
        if (cJSON_IsNumber(sn)) m->stress_number = sn->valueint;

        json_copy_str(m->device_name,  sizeof(m->device_name),  shared, "deviceName");
        json_copy_str(m->company_name, sizeof(m->company_name), shared, "companyName");
    }

    cJSON_Delete(root);
    return ESP_OK;
}
