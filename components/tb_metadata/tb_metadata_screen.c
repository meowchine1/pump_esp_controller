// tb_metadata_screen.c
// LVGL implementation of the pump metadata edit screen.
//
// IMPORTANT: in this LVGL build, creating a fresh screen via lv_obj_create(NULL)
// and then creating composite widgets (textarea, spinbox) on it crashes inside
// lv_obj_mark_layout_as_dirty because the new screen is not yet bound to a
// display. lv_scr_load() does not fix this synchronously in our version.
//
// Workaround: instead of a new screen, we build a full-size opaque container
// directly on the currently-active screen. The container is the "metadata
// screen" from the user's perspective. To return to the previous UI we just
// delete the container — the underlying screen is already there.

#include "tb_metadata_screen.h"

#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#include "esp_log.h"
#include "lvgl.h"
#include "cJSON.h"

#define LOADING_PLACEHOLDER  "Loading..."

#define LEFT_PAD          12
#define ROW_LABEL_H       18
#define ROW_FIELD_H       30
#define ROW_GAP            6
#define HEADER_TOP_Y      32

// ---- internal state --------------------------------------------------------

typedef struct {
    lv_obj_t *root;              // full-screen overlay container

    lv_obj_t *status;
    lv_obj_t *lbl_serial;
    lv_obj_t *lbl_company;

    lv_obj_t *ta_email;
    lv_obj_t *ta_project_name;
    lv_obj_t *ta_strand_diameter;
    lv_obj_t *ta_jack_serial_number;
    lv_obj_t *ta_required_pressure;
    lv_obj_t *ta_project_id;
    lv_obj_t *ta_pour_id;
    lv_obj_t *sb_stress_number;

    lv_obj_t *kb;

    pump_metadata_t original;
    bool original_loaded;

    tb_metadata_screen_callbacks_t cb;
} screen_state_t;

static screen_state_t S;

// ---- small helpers ---------------------------------------------------------

static lv_obj_t *put_caption(lv_obj_t *parent, int y, const char *text) {
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_color(l, lv_color_hex(0x808080), 0);
    lv_obj_set_pos(l, LEFT_PAD, y);
    return l;
}

static lv_obj_t *put_value_label(lv_obj_t *parent, int y, const char *text) {
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_color(l, lv_color_white(), 0);
    lv_obj_set_pos(l, LEFT_PAD, y);
    return l;
}

static lv_obj_t *put_textarea(lv_obj_t *parent, int y, int width) {
    lv_obj_t *ta = lv_textarea_create(parent);
    lv_textarea_set_one_line(ta, true);
    lv_obj_set_size(ta, width, ROW_FIELD_H);
    lv_obj_set_pos(ta, LEFT_PAD, y);
    return ta;
}

static void textarea_event_cb(lv_event_t *e) {
    if (!S.kb) return;
    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t *ta = lv_event_get_target(e);
    if (code == LV_EVENT_FOCUSED) {
        lv_keyboard_set_textarea(S.kb, ta);
        lv_obj_clear_flag(S.kb, LV_OBJ_FLAG_HIDDEN);
    } else if (code == LV_EVENT_DEFOCUSED) {
        lv_keyboard_set_textarea(S.kb, NULL);
        lv_obj_add_flag(S.kb, LV_OBJ_FLAG_HIDDEN);
    }
}

// ---- diff & JSON -----------------------------------------------------------

static void collect_current(pump_metadata_t *out) {
    memset(out, 0, sizeof(*out));
    snprintf(out->email,              sizeof(out->email),              "%s", lv_textarea_get_text(S.ta_email));
    snprintf(out->project_name,       sizeof(out->project_name),       "%s", lv_textarea_get_text(S.ta_project_name));
    snprintf(out->strand_diameter,    sizeof(out->strand_diameter),    "%s", lv_textarea_get_text(S.ta_strand_diameter));
    snprintf(out->jack_serial_number, sizeof(out->jack_serial_number), "%s", lv_textarea_get_text(S.ta_jack_serial_number));
    snprintf(out->required_pressure,  sizeof(out->required_pressure),  "%s", lv_textarea_get_text(S.ta_required_pressure));
    snprintf(out->project_id,         sizeof(out->project_id),         "%s", lv_textarea_get_text(S.ta_project_id));
    snprintf(out->pour_id,            sizeof(out->pour_id),            "%s", lv_textarea_get_text(S.ta_pour_id));
    out->stress_number = lv_spinbox_get_value(S.sb_stress_number);
}

static char *build_diff_json(const pump_metadata_t *cur,
                             const pump_metadata_t *orig) {
    cJSON *root = cJSON_CreateObject();
    int n = 0;

    #define ADD_STR(field, key) \
        if (strcmp(cur->field, orig->field) != 0) { \
            cJSON_AddStringToObject(root, key, cur->field); n++; }

    ADD_STR(email,              "email");
    ADD_STR(project_name,       "projectName");
    ADD_STR(strand_diameter,    "strandDiameter");
    ADD_STR(jack_serial_number, "jackSerialNumber");
    ADD_STR(required_pressure,  "requiredPressure");
    ADD_STR(project_id,         "projectId");
    ADD_STR(pour_id,            "pourId");
    #undef ADD_STR

    if (cur->stress_number != orig->stress_number) {
        cJSON_AddNumberToObject(root, "stressNumber", cur->stress_number);
        n++;
    }

    char *out = NULL;
    if (n > 0) out = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return out;
}

// ---- button handlers -------------------------------------------------------

static void back_clicked(lv_event_t *e) {
    (void)e;
    if (S.cb.on_back) S.cb.on_back();
}

static void update_clicked(lv_event_t *e) {
    (void)e;
    if (!S.original_loaded) {
        tb_metadata_screen_set_status("Wait until data loads");
        return;
    }
    pump_metadata_t cur;
    collect_current(&cur);

    char *json = build_diff_json(&cur, &S.original);
    if (!json) {
        tb_metadata_screen_set_status("No changes");
        return;
    }
    tb_metadata_screen_set_status("Sending...");
    if (S.cb.on_update) S.cb.on_update(json);
    S.original = cur;
    free(json);
}

// ---- public API ------------------------------------------------------------

void tb_metadata_screen_create(const tb_metadata_screen_callbacks_t *cb) {
    memset(&S, 0, sizeof(S));
    if (cb) S.cb = *cb;

    // Build a full-size opaque container on the CURRENT active screen.
    // That screen is already bound to a display (it's been visible),
    // so all child widgets — including textarea/spinbox — initialize
    // correctly without the NULL-display crash.
    lv_obj_t *parent_scr = lv_scr_act();

    S.root = lv_obj_create(parent_scr);
    lv_obj_set_size(S.root, lv_pct(100), lv_pct(100));
    lv_obj_set_pos(S.root, 0, 0);
    lv_obj_set_style_bg_color(S.root, lv_color_hex(0x1A1A1A), 0);
    lv_obj_set_style_bg_opa(S.root, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(S.root, 0, 0);
    lv_obj_set_style_pad_all(S.root, 0, 0);
    lv_obj_clear_flag(S.root, LV_OBJ_FLAG_SCROLLABLE);

    int w = lv_obj_get_width(S.root);
    int h = lv_obj_get_height(S.root);
    int field_w = w - 2 * LEFT_PAD;

    // status line at top
    S.status = lv_label_create(S.root);
    lv_label_set_text(S.status, LOADING_PLACEHOLDER);
    lv_obj_set_style_text_color(S.status, lv_color_white(), 0);
    lv_obj_align(S.status, LV_ALIGN_TOP_MID, 0, 6);

    // rows
    int y = HEADER_TOP_Y;

    put_caption(S.root, y, "Serial #");
    y += ROW_LABEL_H;
    S.lbl_serial = put_value_label(S.root, y, LOADING_PLACEHOLDER);
    y += ROW_FIELD_H + ROW_GAP;

    put_caption(S.root, y, "Company");
    y += ROW_LABEL_H;
    S.lbl_company = put_value_label(S.root, y, LOADING_PLACEHOLDER);
    y += ROW_FIELD_H + ROW_GAP;

    put_caption(S.root, y, "Email");
    y += ROW_LABEL_H;
    S.ta_email = put_textarea(S.root, y, field_w);
    y += ROW_FIELD_H + ROW_GAP;

    put_caption(S.root, y, "Project Name");
    y += ROW_LABEL_H;
    S.ta_project_name = put_textarea(S.root, y, field_w);
    y += ROW_FIELD_H + ROW_GAP;

    put_caption(S.root, y, "Strand Diameter");
    y += ROW_LABEL_H;
    S.ta_strand_diameter = put_textarea(S.root, y, field_w);
    y += ROW_FIELD_H + ROW_GAP;

    put_caption(S.root, y, "Jack Serial #");
    y += ROW_LABEL_H;
    S.ta_jack_serial_number = put_textarea(S.root, y, field_w);
    y += ROW_FIELD_H + ROW_GAP;

    put_caption(S.root, y, "Required Pressure");
    y += ROW_LABEL_H;
    S.ta_required_pressure = put_textarea(S.root, y, field_w);
    y += ROW_FIELD_H + ROW_GAP;

    put_caption(S.root, y, "Project Id");
    y += ROW_LABEL_H;
    S.ta_project_id = put_textarea(S.root, y, field_w);
    y += ROW_FIELD_H + ROW_GAP;

    put_caption(S.root, y, "Pour Id");
    y += ROW_LABEL_H;
    S.ta_pour_id = put_textarea(S.root, y, field_w);
    y += ROW_FIELD_H + ROW_GAP;

    put_caption(S.root, y, "Stress Number");
    y += ROW_LABEL_H;
    S.sb_stress_number = lv_spinbox_create(S.root);
    lv_spinbox_set_range(S.sb_stress_number, 0, 999999);
    lv_spinbox_set_digit_format(S.sb_stress_number, 6, 0);
    lv_obj_set_size(S.sb_stress_number, field_w / 2, ROW_FIELD_H);
    lv_obj_set_pos(S.sb_stress_number, LEFT_PAD, y);

    // attach virtual keyboard to all textareas
    lv_obj_t *tas[] = {
        S.ta_email, S.ta_project_name, S.ta_strand_diameter,
        S.ta_jack_serial_number, S.ta_required_pressure,
        S.ta_project_id, S.ta_pour_id,
    };
    for (size_t i = 0; i < sizeof(tas)/sizeof(tas[0]); ++i) {
        lv_obj_add_event_cb(tas[i], textarea_event_cb, LV_EVENT_FOCUSED,   NULL);
        lv_obj_add_event_cb(tas[i], textarea_event_cb, LV_EVENT_DEFOCUSED, NULL);
    }

    // bottom buttons
    lv_obj_t *btn_back = lv_btn_create(S.root);
    lv_obj_set_size(btn_back, 100, 40);
    lv_obj_align(btn_back, LV_ALIGN_BOTTOM_LEFT, 10, -10);
    lv_obj_add_event_cb(btn_back, back_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lbl_b = lv_label_create(btn_back);
    lv_label_set_text(lbl_b, LV_SYMBOL_LEFT " Back");
    lv_obj_center(lbl_b);

    lv_obj_t *btn_upd = lv_btn_create(S.root);
    lv_obj_set_size(btn_upd, 100, 40);
    lv_obj_align(btn_upd, LV_ALIGN_BOTTOM_RIGHT, -10, -10);
    lv_obj_add_event_cb(btn_upd, update_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lbl_u = lv_label_create(btn_upd);
    lv_label_set_text(lbl_u, LV_SYMBOL_UPLOAD " Update");
    lv_obj_center(lbl_u);

    // virtual keyboard, hidden until focus
    S.kb = lv_keyboard_create(S.root);
    lv_obj_add_flag(S.kb, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_size(S.kb, w, h / 2);
    lv_obj_align(S.kb, LV_ALIGN_BOTTOM_MID, 0, 0);
}

void tb_metadata_screen_apply(const pump_metadata_t *m) {
    if (!m || !S.root) return;

    lv_label_set_text(S.lbl_serial,  m->device_name[0]  ? m->device_name  : "(unnamed)");
    lv_label_set_text(S.lbl_company, m->company_name[0] ? m->company_name : "Tenant");

    lv_textarea_set_text(S.ta_email,              m->email);
    lv_textarea_set_text(S.ta_project_name,       m->project_name);
    lv_textarea_set_text(S.ta_strand_diameter,    m->strand_diameter);
    lv_textarea_set_text(S.ta_jack_serial_number, m->jack_serial_number);
    lv_textarea_set_text(S.ta_required_pressure,  m->required_pressure);
    lv_textarea_set_text(S.ta_project_id,         m->project_id);
    lv_textarea_set_text(S.ta_pour_id,            m->pour_id);
    lv_spinbox_set_value(S.sb_stress_number,      m->stress_number);

    S.original = *m;
    S.original_loaded = true;
    tb_metadata_screen_set_status("Ready");
}

void tb_metadata_screen_set_status(const char *text) {
    if (S.status && text) lv_label_set_text(S.status, text);
}

// `return_screen` is now ignored (we never left the original screen),
// but the parameter is kept for API stability.
void tb_metadata_screen_close(lv_obj_t *return_screen) {
    (void)return_screen;
    if (S.root) {
        lv_obj_del(S.root);
    }
    memset(&S, 0, sizeof(S));
}