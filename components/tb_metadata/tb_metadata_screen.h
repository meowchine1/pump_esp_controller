// tb_metadata_screen.h
// LVGL screen for viewing/editing pump metadata.
//
// Network is intentionally decoupled: the screen does not call read_metadata()
// or send_metadata() itself. Instead:
//   - on entry, the caller starts a read task and later calls
//     tb_metadata_screen_apply() with the result
//   - on Update, the screen builds a JSON payload of changed fields only
//     and passes it to the on_update callback; the caller submits it to
//     the existing HTTP task queue.

#pragma once
#include <stdbool.h>
#include "tb_metadata.h"   // pump_metadata_t
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    void (*on_back)(void);                           // back button pressed
    void (*on_update)(const char *changed_json);     // update button pressed,
                                                     // changed_json owned by
                                                     // the screen, copy if
                                                     // you keep it past callback
} tb_metadata_screen_callbacks_t;
void tb_metadata_screen(lv_event_t * e);
// Create the screen and activate it (lv_scr_load).
// Editable fields start empty (loading state). Read-only header values
// (serial / company) are displayed as passed.
void tb_metadata_screen_create(const char *serial_number,
                               const char *company,
                               const tb_metadata_screen_callbacks_t *cb);

// Fill editable fields after a successful read_metadata().
// Saves a snapshot used to compute the diff on Update.
void tb_metadata_screen_apply(const pump_metadata_t *m);

// Display a short status string at the top (e.g. "Loading…", "Read failed").
void tb_metadata_screen_set_status(const char *text);

// Close the screen and load `return_screen` (typically the main screen).
void tb_metadata_screen_close(lv_obj_t *return_screen);

#ifdef __cplusplus
}
#endif
