// net_http.h
// Unified HTTP client that routes requests through LTE (WalterModem) when
// available, or WiFi (esp_http_client) as a fallback. Designed so the rest
// of the project can have ONE call-site for any HTTP request, regardless of
// the active link.
//
// Routing rule (matches the project's existing macros):
//   - if lte_connection()  -> use the modem (HTTP profile is chosen by host)
//   - else if wifi_connection() -> use esp_http_client
//   - else -> NET_HTTP_ERR_NO_LINK
//
// Concurrency: a single internal mutex serializes all calls. This protects
// the modem state machine and the shared static buffers used by the LTE/WiFi
// implementations.
//
// TLS: certificate validation is intentionally NOT performed (matches the
// existing project policy on this product line).

#pragma once
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    NET_GET  = 0,
    NET_POST = 1,
} net_method_t;

// Negative codes are transport / dispatcher errors. Positive values are
// real HTTP status codes returned by the server (200, 404, 500, ...).
#define NET_HTTP_ERR_NO_LINK   (-1)   // neither LTE nor WiFi is up
#define NET_HTTP_ERR_TRANSPORT (-2)   // transport failed (timeout, DNS, ...)
#define NET_HTTP_ERR_INTERNAL  (-3)   // bad arguments, OOM, mutex failure
#define NET_HTTP_ERR_TIMEOUT   (-4)   // response did not arrive in time

typedef struct {
    net_method_t method;
    const char  *url;          // full URL: "https://host/path?query"
    const char  *body;         // request body for POST; NULL for GET
    size_t       body_len;     // 0 means strlen(body); ignored if body is NULL
    char        *resp;         // buffer to receive response; may be NULL
    size_t       resp_size;    // size of resp buffer; ignored if resp is NULL
    int          timeout_ms;   // 0 means use default (8000 ms)
} net_http_req_t;

// Initializes the internal mutex. Safe to call multiple times.
// Call once during startup, before any net_http_perform().
void net_http_init(void);

// Returns the HTTP status code (>= 100) on success, or one of NET_HTTP_ERR_*.
int net_http_perform(const net_http_req_t *req);

#ifdef __cplusplus
}
#endif
