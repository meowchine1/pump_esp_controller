// net_http.c
// Dispatcher and WiFi-side implementation. LTE side is in my_lte.cpp,
// reached via the lte_http_perform() extern below.

#include "net_http.h"

#include <string.h>
#include <stdlib.h>

#include "esp_log.h"
#include "esp_http_client.h"
#include "esp_heap_caps.h"

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

// Project-provided link state macros.
#include "bleprph.h"

static const char *TAG = "net_http";

#define DEFAULT_TIMEOUT_MS  20000
// CA cert — shared with my_http.c
extern const char ca_pem_start[] asm("_binary_ca_pem_start");
extern const char ca_pem_end[]   asm("_binary_ca_pem_end");
 
// ---- mutex -----------------------------------------------------------------

static SemaphoreHandle_t s_mutex = NULL;

void net_http_init(void) {
    if (s_mutex == NULL) {
        s_mutex = xSemaphoreCreateMutex();
        if (s_mutex == NULL) {
            ESP_LOGE(TAG, "failed to create mutex");
        }
    }
}

// ---- LTE side (implemented in my_lte.cpp) ---------------------------------

// Performs a request through the modem. Same parameters as net_http_req_t.
// Returns HTTP status code or NET_HTTP_ERR_*.
extern int lte_http_perform(int method,
                            const char *url,
                            const char *body, size_t body_len,
                            char *resp, size_t resp_size,
                            int timeout_ms);

// ---- WiFi side (esp_http_client) -------------------------------------------

typedef struct {
    char  *buf;       // user-provided buffer or NULL
    size_t cap;       // capacity
    size_t len;       // bytes written so far
} wifi_resp_t;

static esp_err_t wifi_event_cb(esp_http_client_event_t *evt) {
    if (evt->event_id != HTTP_EVENT_ON_DATA) return ESP_OK;

    wifi_resp_t *r = (wifi_resp_t *)evt->user_data;
    if (!r || !r->buf || r->cap == 0) return ESP_OK;
    if (esp_http_client_is_chunked_response(evt->client)) return ESP_OK;

    int copy = evt->data_len;
    if (r->len + copy >= r->cap) copy = (int)r->cap - 1 - (int)r->len;
    if (copy <= 0) return ESP_OK;

    memcpy(r->buf + r->len, evt->data, copy);
    r->len += copy;
    r->buf[r->len] = '\0';
    return ESP_OK;
}

static int wifi_perform(const net_http_req_t *req) {
    wifi_resp_t resp = {
        .buf = req->resp,
        .cap = req->resp_size,
        .len = 0,
    };
    if (resp.buf && resp.cap > 0) resp.buf[0] = '\0';

    esp_http_client_config_t cfg = {
        .url            = req->url,
        .method         = (req->method == NET_POST) ? HTTP_METHOD_POST
                                                    : HTTP_METHOD_GET,
        .timeout_ms     = req->timeout_ms ? req->timeout_ms : DEFAULT_TIMEOUT_MS,
        .buffer_size    = 1024,
        .buffer_size_tx = 1024,
        .event_handler  = wifi_event_cb,
        .user_data      = &resp,
        // TLS validation intentionally disabled (project policy).
        .cert_pem = ca_pem_start,          // Для всех вызовов используем
    	.cert_len = ca_pem_end - ca_pem_start, 
    };

    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (!client) {
        ESP_LOGE(TAG, "wifi: client init failed");
        return NET_HTTP_ERR_INTERNAL;
    }
	
    if (req->method == NET_POST && req->body) {
        size_t len = req->body_len ? req->body_len : strlen(req->body);
        esp_http_client_set_header(client, "Content-Type", "application/json");
        esp_http_client_set_post_field(client, req->body, (int)len);
    }

    esp_err_t err = esp_http_client_perform(client);
    int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);

    if (err != ESP_OK) {
        ESP_LOGW(TAG, "wifi: transport %s", esp_err_to_name(err));
        return NET_HTTP_ERR_TRANSPORT;
    }
    return status;
}

// ---- dispatcher ------------------------------------------------------------

int net_http_perform(const net_http_req_t *req) {
    if (!req || !req->url || !*req->url) return NET_HTTP_ERR_INTERNAL;
    if (req->method == NET_POST && !req->body) return NET_HTTP_ERR_INTERNAL;
    if (s_mutex == NULL) net_http_init();
    if (s_mutex == NULL) return NET_HTTP_ERR_INTERNAL;

    if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(30000)) != pdTRUE) {
        ESP_LOGW(TAG, "mutex timeout");
        return NET_HTTP_ERR_INTERNAL;
    }

    int rc;
    if (lte_connection()) {
        ESP_LOGD(TAG, "route: LTE");
        size_t body_len = req->body_len;
        if (req->body && body_len == 0) body_len = strlen(req->body);
        rc = lte_http_perform((int)req->method,
                              req->url,
                              req->body, body_len,
                              req->resp, req->resp_size,
                              req->timeout_ms ? req->timeout_ms : DEFAULT_TIMEOUT_MS);
    } else if (wifi_connection()) {
        ESP_LOGD(TAG, "route: WiFi");
        rc = wifi_perform(req);
    } else {
        ESP_LOGW(TAG, "no link available");
        rc = NET_HTTP_ERR_NO_LINK;
    }

    xSemaphoreGive(s_mutex);
    return rc;
}
