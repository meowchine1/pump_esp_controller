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
    if (!item || cJSON_IsNull(item)) {
        dst[0] = '\0';
        return;
    }

    if (cJSON_IsString(item) && item->valuestring) {
        snprintf(dst, dst_size, "%s", item->valuestring);
    } 
    else if (cJSON_IsNumber(item)) {
        // Если пришло число, конвертируем его в строку
        if (item->valuedouble == (double)item->valueint) {
            snprintf(dst, dst_size, "%d", item->valueint);
        } else {
            snprintf(dst, dst_size, "%g", item->valuedouble);
        }
    } 
    else {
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

esp_err_t send_metadata_(const pump_metadata_t *m) {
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
    cJSON_AddStringToObject(root, "stressNumber",     m->stress_number);

    char *payload = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (!payload) return ESP_ERR_NO_MEM;

    return send_metadata_raw(payload) == ESP_OK ? (free(payload), ESP_OK)
                                                : (free(payload), ESP_FAIL);
}

esp_err_t send_metadata(const char *json_body) {
    if (!json_body) return ESP_FAIL;

    char url[256];
    //snprintf(url, sizeof(url), TB_HOST "/api/v1/%s/attributes", token);
    int base = (int)token_base_len(token);
	snprintf(url, sizeof(url), TB_HOST "%.*s/attributes", base, token);

    net_http_req_t req = {
        .method = NET_POST,
        .url = url,
        .body = json_body,
        .body_len = strlen(json_body) // Обязательно указываем длину!
    };

    return net_http_perform(&req);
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
        //.body_len   = 0,        // strlen
        .body_len   = strlen(json_body), // Вместо 0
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
    int base = (int)token_base_len(token);
    snprintf(url, sizeof(url), TB_HOST "%.*s/attributes?sharedKeys=" SHARED_KEYS, base, token);
    
    ESP_LOGD(TAG, "read URL %s", url);
    
    const size_t RESP_CAP = 1024;
    char *resp = psram_alloc(RESP_CAP);
    if (!resp) return ESP_ERR_NO_MEM;
    resp[0] = '\0';

    net_http_req_t req = {
        .method     = NET_GET,
        .url        = url,
        .resp       = resp,
        .resp_size  = RESP_CAP,
        .timeout_ms = 20000,
    };

    int status = net_http_perform(&req);
    
    if (status != 200) {
        ESP_LOGW(TAG, "read_metadata: network status=%d", status);
        free(resp);
        return ESP_FAIL;
    }

    // КРИТИЧЕСКОЕ ИЗМЕНЕНИЕ: 
    // Если буфер пуст, хотя статус 200 — это провал транспорта (LTE/Modem), а не успех.
    if (resp[0] == '\0') {
        ESP_LOGE(TAG, "read_metadata: status 200 but EMPTY response");
        free(resp);
        return ESP_FAIL; // Ретрай в glue сработает правильно
    }

    cJSON *root = cJSON_Parse(resp);
    if (!root) {
        ESP_LOGW(TAG, "read_metadata: JSON parse failed. Raw: %s", resp);
        free(resp);
        return ESP_FAIL;
    }
    free(resp); // Освобождаем сырой буфер сразу после парсинга

    const cJSON *shared = cJSON_GetObjectItemCaseSensitive(root, "shared");
    if (!cJSON_IsObject(shared)) {
        ESP_LOGE(TAG, "read_metadata: 'shared' object not found in JSON");
        cJSON_Delete(root);
        return ESP_FAIL; // Сообщаем об ошибке структуры данных
    }

    // Используем обновленную json_copy_str (которая поддерживает Numbers)
    json_copy_str(m->email,              sizeof(m->email),              shared, "email");
    json_copy_str(m->project_name,       sizeof(m->project_name),       shared, "projectName");
    json_copy_str(m->strand_diameter,    sizeof(m->strand_diameter),    shared, "strandDiameter");
    json_copy_str(m->jack_serial_number, sizeof(m->jack_serial_number), shared, "jackSerialNumber");
    json_copy_str(m->required_pressure,  sizeof(m->required_pressure),  shared, "requiredPressure");
    json_copy_str(m->project_id,         sizeof(m->project_id),         shared, "projectId");
    json_copy_str(m->pour_id,            sizeof(m->pour_id),            shared, "pourId");
    json_copy_str(m->stress_number,      sizeof(m->stress_number),      shared, "stressNumber");
    json_copy_str(m->device_name,        sizeof(m->device_name),        shared, "deviceName");
    json_copy_str(m->company_name,       sizeof(m->company_name),       shared, "companyName");

    cJSON_Delete(root);
    return ESP_OK; // Вот теперь это честный успех с данными
}

// Функция сравнивает два набора данных и создает JSON только с измененными полями.
// Возвращает строку JSON или NULL, если изменений нет.
char *make_update_json(const pump_metadata_t *new_data, const pump_metadata_t *old_data) {
    cJSON *root = cJSON_CreateObject();
    bool changed = false;

    // Макрос для сокращения кода сравнения строк
    #define ADD_IF_CHANGED(field, json_key) \
        if (strcmp(new_data->field, old_data->field) != 0) { \
            cJSON_AddStringToObject(root, json_key, new_data->field); \
            changed = true; \
        }

    ADD_IF_CHANGED(email,              "email");
    ADD_IF_CHANGED(project_name,       "projectName");
    ADD_IF_CHANGED(strand_diameter,    "strandDiameter");
    ADD_IF_CHANGED(jack_serial_number, "jackSerialNumber");
    ADD_IF_CHANGED(required_pressure,  "requiredPressure");
    ADD_IF_CHANGED(project_id,         "projectId");
    ADD_IF_CHANGED(pour_id,            "pourId");
    ADD_IF_CHANGED(stress_number,      "stressNumber");

    if (!changed) {
        cJSON_Delete(root);
        return NULL;
    }

    char *out = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return out;
}