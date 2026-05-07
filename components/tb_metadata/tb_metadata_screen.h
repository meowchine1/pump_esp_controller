// tb_metadata_screen.h
// LVGL screen for viewing/editing pump metadata.
//
// All 10 fields come from read_metadata() on the server. The screen is
// created in a "Loading…" state, and is filled later by tb_metadata_screen_apply().
//
// Network is decoupled: the screen does not call any HTTP function itself.
// The owner is responsible for queueing read/write tasks and feeding results
// back via tb_metadata_screen_apply() / tb_metadata_screen_set_status().

#pragma once
#include "tb_metadata.h"
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    void (*on_back)(void);                           // back button pressed
    void (*on_update)(const char *changed_json);     // update pressed; JSON of
                                                     // changed editable fields.
                                                     // String is freed right
                                                     // after callback returns —
                                                     // copy it if you need it
                                                     // longer (e.g. strdup).
} tb_metadata_screen_callbacks_t;

// Create the screen and activate it. All header and editable fields show
// "Loading…" / blank until apply() is called.
void tb_metadata_screen_create(const tb_metadata_screen_callbacks_t *cb);

// Fill all 10 fields from a successful read_metadata().
// Saves a snapshot used to compute the diff on Update.
void tb_metadata_screen_apply(const pump_metadata_t *m);

// Display a short status string at the top (e.g. "Read failed", "Saved").
void tb_metadata_screen_set_status(const char *text);

// Close the screen and load `return_screen` (typically the main screen).
void tb_metadata_screen_close(lv_obj_t *return_screen);

#ifdef __cplusplus
}
#endif
