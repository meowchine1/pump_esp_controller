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
static void on_metadata_update(const pump_metadata_t *m);
static void write_status_async(void *arg);
// Screen we return to when Back is pressed.
// Captured at the moment the metadata screen is opened.
static lv_obj_t *return_screen;

// Long-lived buffer for the async result of read_metadata().
// Lives in BSS so the pointer passed to lv_async_call() stays valid
// across thread boundaries.
static pump_metadata_t g_read_result;

// Структура для передачи контекста в задачу записи
typedef struct {
    char *json;                     // Сформированная строка для отправки
    pump_metadata_t local_copy;     // Копия данных, которую мы пытаемся зафиксировать
} write_context_t;

// Переменная для хранения последнего успешно подтвержденного сервером состояния
static pump_metadata_t confirmed_metadata;
// ---- worker tasks ----------------------------------------------------------

// Read task: runs read_metadata(), then bounces back to the LVGL thread
// via lv_async_call to fill the screen.

static void read_apply_async(void *arg) {
    tb_metadata_screen_apply((const pump_metadata_t *)arg);
}

static void read_status_async(void *arg) {
    tb_metadata_screen_set_status((const char *)arg);
}

static void read_task(void *arg) {
    (void)arg;
    pump_metadata_t m;
    memset(&m, 0, sizeof(m));

    esp_err_t res = ESP_FAIL;
    int retries = 3; // Пробуем 3 раза

    while (retries > 0) {
        res = read_metadata(&m);
        if (res == ESP_OK) break;
        
        retries--;
        ESP_LOGW(TAG, "Read failed, retrying in 2s... (%d left)", retries);
        vTaskDelay(pdMS_TO_TICKS(2000));
    }

    if (res == ESP_OK) {
        memcpy(&confirmed_metadata, &m, sizeof(pump_metadata_t));
        memcpy(&g_read_result, &m, sizeof(pump_metadata_t));
        lv_async_call(read_apply_async, &g_read_result);
    } else {
        // Если после всех попыток не вышло — пишем ошибку на экран
        lv_async_call(write_status_async, (void *)"Read Error (LTE)");
    }

    vTaskDelete(NULL);
}



// Write task: takes ownership of a heap-allocated JSON string, posts it,
// frees the string, reports status back to the screen.

typedef struct {
    char *json;   // heap, owned by this task
} write_args_t;

static void write_status_async(void *arg) {
    // ВАЖНО: проверяем, что аргумент не NULL
    const char *status_msg = (const char *)arg;
    if (status_msg) {
        tb_metadata_screen_set_status(status_msg);
    }
}

static void write_task(void *arg) {
    write_context_t *w = (write_context_t *)arg;
    
    ESP_LOGI(TAG, "Starting metadata write transaction...");
    
    // Увеличиваем таймаут до 30 секунд (30000)
    int res = send_metadata(w->json); 
    
    ESP_LOGI(TAG, "Write result code: %d", res);

    if (res == 0) { // ESP_OK
        memcpy(&confirmed_metadata, &w->local_copy, sizeof(pump_metadata_t));
        lv_async_call(write_status_async, (void *)"Update OK");
    } else if (res == -4) { // Обычно это код таймаута в вашем net_http
        lv_async_call(write_status_async, (void *)"Timeout (Retry?)");
    } else {
        lv_async_call(write_status_async, (void *)"Update Failed");
    }

    if (w->json) free(w->json);
    free(w);
    vTaskDelete(NULL);
}

// ---- screen callbacks ------------------------------------------------------

static void on_metadata_back(void) {
    tb_metadata_screen_close(return_screen);
}

static void on_metadata_update_(const char *changed_json) {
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

/*static void on_metadata_update_(const pump_metadata_t *m) {
    // 1. Формируем JSON (ваша существующая логика)
    char *changed_json = make_update_json(m, &confirmed_metadata); 
    if (!changed_json) {
		ESP_LOGI(TAG, "No changes");
		return;
	}

    // 2. Создаем контекст для задачи
    write_context_t *ctx = malloc(sizeof(write_context_t));
    if (!ctx) {
        free(changed_json);
        return;
    }

    ctx->json = changed_json;
    memcpy(&ctx->local_copy, m, sizeof(pump_metadata_t)); // Запоминаем, ЧТО отправляем

    // 3. Запускаем задачу
    if (xTaskCreate(write_task, "tb_md_write", 6144,
                    ctx, tskIDLE_PRIORITY + 3, NULL) != pdPASS) {
        free(ctx->json);
        free(ctx);
    }
}*/

// Аргумент m должен быть (const pump_metadata_t *)
static void on_metadata_update(const pump_metadata_t *m) {
    // 1. Сравниваем текущий ввод (m) с последним успешным (confirmed_metadata)
    char *json = make_update_json(m, &confirmed_metadata);
    
    if (!json) {
        ESP_LOGI(TAG, "No changes to send");
        return; 
    }

    write_context_t *ctx = malloc(sizeof(write_context_t));
    if (!ctx) {
        free(json);
        return;
    }

    ctx->json = json;
    memcpy(&ctx->local_copy, m, sizeof(pump_metadata_t));

    // Создаем задачу на отправку
    xTaskCreate(write_task, "tb_md_write", 6144, ctx, tskIDLE_PRIORITY + 3, NULL);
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

// В tb_metadata_glue.c

// Добавляем структуру для хранения "подтвержденного" состояния
static pump_metadata_t confirmed_metadata;

