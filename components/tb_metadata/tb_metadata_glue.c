// tb_metadata_glue.c
// Bridge between the Squareline-generated UI button and the metadata screen.
// The button on ui_screenPump calls tb_metadata_screen(e) — this file
// implements it: opens the metadata screen and triggers an async read.

#include "lvgl.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include <string.h>
#include <stdlib.h>

#include "tb_metadata.h"
#include "tb_metadata_screen.h"

static const char *TAG = "tb_glue";

// Screen we return to when Back is pressed.
// Captured at the moment the metadata screen is opened.
static lv_obj_t *return_screen;

// Long-lived buffer for the async result of read_metadata().
// Lives in BSS so the pointer passed to lv_async_call() stays valid
// across thread boundaries.
static pump_metadata_t g_read_result;

// ---- worker tasks ----------------------------------------------------------

// Read task: runs read_metadata(), then bounces back to the LVGL thread
// via lv_async_call to fill the screen.

static void read_apply_async(void *arg) {
    tb_metadata_screen_apply((const pump_metadata_t *)arg);
}

static void read_status_async(void *arg) {
    tb_metadata_screen_set_status((const char *)arg);
}

static void read_task_(void *arg) {
    (void)arg;
        lv_async_call(read_apply_async, &g_read_result);
    	vTaskDelete(NULL);
		return;
    if (read_metadata(&g_read_result) == ESP_OK) {
        lv_async_call(read_apply_async, &g_read_result);
    } else {
        lv_async_call(read_status_async, "Read failed");
    }
    vTaskDelete(NULL);
}
static void read_task(void *arg) {
    (void)arg;
    
    esp_err_t err = read_metadata(&g_read_result);
    ESP_LOGI(TAG, "read_metadata returned %s", esp_err_to_name(err));
    ESP_LOGI(TAG, "device_name='%s' company='%s' email='%s' projectName='%s'",
             g_read_result.device_name, g_read_result.company_name,
             g_read_result.email, g_read_result.project_name);
    
    if (err == ESP_OK) {
        lv_async_call(read_apply_async, &g_read_result);
    } else {
        lv_async_call(read_status_async, "Read failed");
    }
    vTaskDelete(NULL);
}
// Write task: takes ownership of a heap-allocated JSON string, posts it,
// frees the string, reports status back to the screen.

typedef struct {
    char *json;   // heap, owned by this task
} write_args_t;

static void write_status_async(void *arg) {
    tb_metadata_screen_set_status((const char *)arg);
}

static void write_task(void *arg) {
    write_args_t *w = (write_args_t *)arg;
    esp_err_t r = send_metadata_raw(w->json);
    free(w->json);
    free(w);
    lv_async_call(write_status_async, r == ESP_OK ? "Saved" : "Send failed");
    vTaskDelete(NULL);
}

// ---- screen callbacks ------------------------------------------------------

static void on_metadata_back(void) {
    tb_metadata_screen_close(return_screen);
}

static void on_metadata_update(const char *changed_json) {
    // changed_json is freed right after we return — copy it before queueing.
    write_args_t *w = malloc(sizeof(*w));
    if (!w) {
        tb_metadata_screen_set_status("Out of memory");
        return;
    }
    w->json = strdup(changed_json);
    if (!w->json) {
        free(w);
        tb_metadata_screen_set_status("Out of memory");
        return;
    }
    BaseType_t ok = xTaskCreate(write_task, "tb_md_write", 6144,
                                w, tskIDLE_PRIORITY + 3, NULL);
    if (ok != pdPASS) {
        free(w->json);
        free(w);
        tb_metadata_screen_set_status("Task spawn failed");
    }
}

// ---- public entry point (called from generated UI code) --------------------

// Helper: actually do the work, called from LVGL main loop, NOT from inside
// an event handler. By the time this runs, the previous event_send_core has
// fully unwound and LVGL is in a clean state.
static void deferred_open(void *arg) {
    (void)arg;
    
    // лог памяти LVGL
    lv_mem_monitor_t mon;
    lv_mem_monitor(&mon);
    ESP_LOGI(TAG, "lvgl mem: total=%u, free=%u, largest=%u, used=%u%%, frag=%u%%",
             (unsigned)mon.total_size,
             (unsigned)mon.free_size,
             (unsigned)mon.free_biggest_size,
             (unsigned)mon.used_pct,
             (unsigned)mon.frag_pct);
    
    static const tb_metadata_screen_callbacks_t cb = {
        .on_back   = on_metadata_back,
        .on_update = on_metadata_update,
    };
    return_screen = lv_scr_act();
    ESP_LOGI(TAG, "deferred: creating screen, return=%p", return_screen);
    tb_metadata_screen_create(&cb);
    ESP_LOGI(TAG, "deferred: screen created");

    if (xTaskCreate(read_task, "tb_md_read", 6144,
                    NULL, tskIDLE_PRIORITY + 3, NULL) != pdPASS) {
        ESP_LOGE(TAG, "failed to spawn read task");
        tb_metadata_screen_set_status("Read failed");
    }
}

void tb_metadata_screen(lv_event_t *e) {
    (void)e;
    ESP_LOGI(TAG, "Fild screen requested (deferring)");
    // Don't build the screen from inside the event callback —
    // schedule it for the next LVGL tick instead.
    lv_async_call(deferred_open, NULL);
}