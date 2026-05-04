// tb_metadata.c
// ESP-IDF implementation of pump metadata read/write against thingsboard.cloud.

#include "tb_metadata.h"

#include <string.h>
#include <stdlib.h>

#include "esp_log.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "cJSON.h"

// Provided by your project — same token used for telemetry.
extern const char *DEVICE_TOKEN;

static const char *TAG = "tb_metadata";

#define TB_HOST       "thingsboard.cloud"
#define HTTP_TIMEOUT  8000  // ms

// Comma-separated list of shared keys we expect on the server.
// Must match exactly what the dashboard widgets and Rule Chain write.
#define SHARED_KEYS \
    "email,projectName,strandDiameter,jackSerialNumber," \
    "requiredPressure,projectId,pourId,stressNumber"

// ---- response accumulator --------------------------------------------------

typedef struct {
    char  *buf;
    size_t len;
    size_t cap;
} response_buf_t;

static esp_err_t http_event_cb(esp_http_client_event_t *evt) {
    if (evt->event_id != HTTP_EVENT_ON_DATA) return ESP_OK;

    response_buf_t *rb = (response_buf_t *)evt->user_data;
    if (!rb || !evt->data || evt->data_len <= 0) return ESP_OK;

    size_t need = rb->len + evt->data_len + 1;  // + NUL
    if (need > rb->cap) {
        size_t new_cap = rb->cap ? rb->cap : 256;
        while (new_cap < need) new_cap *= 2;
        char *nb = realloc(rb->buf, new_cap);
        if (!nb) {
            ESP_LOGE(TAG, "OOM growing response buffer to %u", (unsigned)new_cap);
            return ESP_FAIL;
        }
        rb->buf = nb;
        rb->cap = new_cap;
    }
    memcpy(rb->buf + rb->len, evt->data, evt->data_len);
    rb->len += evt->data_len;
    rb->buf[rb->len] = '\0';
    return ESP_OK;
}

// ---- helpers ---------------------------------------------------------------

// Build "https://thingsboard.cloud/api/v1/<token><suffix>" into out.
static void build_url(char *out, size_t out_size, const char *suffix) {
    snprintf(out, out_size,
             "https://" TB_HOST "/api/v1/%s%s",
             DEVICE_TOKEN, suffix);
}

// Safe copy of a JSON string field into a fixed buffer.
// If the field is missing or not a string, dst is set to "".
static void json_copy_str(char *dst, size_t dst_size,
                          const cJSON *obj, const char *key) {
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (cJSON_IsString(item) && item->valuestring) {
        snprintf(dst, dst_size, "%s", item->valuestring);
    } else {
        dst[0] = '\0';
    }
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

    char url[256];
    build_url(url, sizeof(url), "/attributes");

    esp_http_client_config_t cfg = {
        .url               = url,
        .method            = HTTP_METHOD_POST,
        .timeout_ms        = HTTP_TIMEOUT,
        .crt_bundle_attach = esp_crt_bundle_attach,
    };
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (!client) {
        free(payload);
        return ESP_FAIL;
    }

    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_post_field(client, payload, strlen(payload));

    esp_err_t err = esp_http_client_perform(client);
    int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);
    free(payload);

    if (err != ESP_OK) {
        ESP_LOGW(TAG, "send_metadata: transport error %s", esp_err_to_name(err));
        return ESP_FAIL;
    }
    if (status != 200) {
        ESP_LOGW(TAG, "send_metadata: HTTP %d", status);
        return ESP_FAIL;
    }
    return ESP_OK;
}

// ---- read ------------------------------------------------------------------

esp_err_t read_metadata(pump_metadata_t *m) {
    if (!m) return ESP_ERR_INVALID_ARG;
    memset(m, 0, sizeof(*m));

    char url[320];
    build_url(url, sizeof(url), "/attributes?sharedKeys=" SHARED_KEYS);

    response_buf_t rb = { 0 };

    esp_http_client_config_t cfg = {
        .url               = url,
        .method            = HTTP_METHOD_GET,
        .timeout_ms        = HTTP_TIMEOUT,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .event_handler     = http_event_cb,
        .user_data         = &rb,
    };
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (!client) return ESP_FAIL;

    esp_err_t err = esp_http_client_perform(client);
    int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);

    if (err != ESP_OK) {
        ESP_LOGW(TAG, "read_metadata: transport error %s", esp_err_to_name(err));
        free(rb.buf);
        return ESP_FAIL;
    }
    if (status != 200) {
        ESP_LOGW(TAG, "read_metadata: HTTP %d", status);
        free(rb.buf);
        return ESP_FAIL;
    }
    if (rb.len == 0) {
        // 200 OK but empty body — no metadata stored yet, treat as success.
        free(rb.buf);
        return ESP_OK;
    }

    // Response shape: {"shared":{"email":"...","stressNumber":42, ...}}
    cJSON *root = cJSON_Parse(rb.buf);
    free(rb.buf);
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
        if (cJSON_IsNumber(sn)) {
            m->stress_number = sn->valueint;
        }
    }

    cJSON_Delete(root);
    return ESP_OK;
}
