// tb_metadata_screen.c
// LVGL implementation of the pump metadata edit screen.

#include "tb_metadata_screen.h"

#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#include "lvgl.h"
#include "cJSON.h"

// ---- internal state --------------------------------------------------------

typedef struct {
    lv_obj_t *screen;

    lv_obj_t *status;            // top status label ("Loading…" / errors)
    lv_obj_t *lbl_serial;        // read-only header
    lv_obj_t *lbl_company;       // read-only header

    // editable fields
    lv_obj_t *ta_email;
    lv_obj_t *ta_project_name;
    lv_obj_t *ta_strand_diameter;
    lv_obj_t *ta_jack_serial_number;
    lv_obj_t *ta_required_pressure;
    lv_obj_t *ta_project_id;
    lv_obj_t *ta_pour_id;
    lv_obj_t *sb_stress_number;  // spinbox

    // shared keyboard, attached to focused textarea
    lv_obj_t *kb;

    pump_metadata_t original;
    bool original_loaded;

    tb_metadata_screen_callbacks_t cb;
} screen_state_t;

static screen_state_t S;

// ---- helpers ---------------------------------------------------------------

static lv_obj_t *add_field_label(lv_obj_t *parent, const char *text) {
    lv_obj_t *lbl = lv_label_create(parent);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_color(lbl, lv_color_hex(0x808080), 0);
    return lbl;
}

static lv_obj_t *add_textarea(lv_obj_t *parent, bool one_line) {
    lv_obj_t *ta = lv_textarea_create(parent);
    lv_textarea_set_one_line(ta, one_line);
    lv_obj_set_width(ta, lv_pct(100));
    return ta;
}

static void textarea_event_cb(lv_event_t *e) {
    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t *ta = lv_event_get_target(e);
    if (code == LV_EVENT_FOCUSED && S.kb) {
        lv_keyboard_set_textarea(S.kb, ta);
        lv_obj_clear_flag(S.kb, LV_OBJ_FLAG_HIDDEN);
    } else if (code == LV_EVENT_DEFOCUSED && S.kb) {
        lv_keyboard_set_textarea(S.kb, NULL);
        lv_obj_add_flag(S.kb, LV_OBJ_FLAG_HIDDEN);
    }
}

// ---- diff & JSON -----------------------------------------------------------

// Read current UI values into out. Returns false if anything looks wrong.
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

// Build a JSON string with only fields that differ from `original`.
// Returns malloc'ed string (caller frees), or NULL if nothing changed.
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
    free(json);
}

// ---- public API ------------------------------------------------------------
void tb_metadata_screen(lv_event_t * e){
	    static const tb_metadata_screen_callbacks_t cb = {
        .on_back   = on_metadata_back,
        .on_update = on_metadata_update,
    };
    // serial_number и company берёте из своих источников —
    // например, из NVS или статики, заполненной при провижионинге
    tb_metadata_screen_create(device_serial, device_company, &cb);

    // запустить асинхронное чтение
    queue_read_metadata_task();
}

void tb_metadata_screen_create(const char *serial_number,
                               const char *company,
                               const tb_metadata_screen_callbacks_t *cb) {
    memset(&S, 0, sizeof(S));
    if (cb) S.cb = *cb;

    S.screen = lv_obj_create(NULL);
    lv_obj_set_style_pad_all(S.screen, 8, 0);

    // ---- top status line --------------------------------------------------
    S.status = lv_label_create(S.screen);
    lv_label_set_text(S.status, "Loading...");
    lv_obj_align(S.status, LV_ALIGN_TOP_MID, 0, 0);

    // ---- scrollable content ----------------------------------------------
    lv_obj_t *content = lv_obj_create(S.screen);
    lv_obj_set_size(content, lv_pct(100), lv_pct(78));
    lv_obj_align(content, LV_ALIGN_TOP_MID, 0, 24);
    lv_obj_set_flex_flow(content, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(content, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(content, 6, 0);

    // read-only header
    add_field_label(content, "Serial #");
    S.lbl_serial = lv_label_create(content);
    lv_label_set_text(S.lbl_serial, serial_number ? serial_number : "");

    add_field_label(content, "Company");
    S.lbl_company = lv_label_create(content);
    lv_label_set_text(S.lbl_company, company ? company : "");

    // editable fields
    add_field_label(content, "Email");
    S.ta_email = add_textarea(content, true);

    add_field_label(content, "Project Name");
    S.ta_project_name = add_textarea(content, true);

    add_field_label(content, "Strand Diameter");
    S.ta_strand_diameter = add_textarea(content, true);

    add_field_label(content, "Jack Serial #");
    S.ta_jack_serial_number = add_textarea(content, true);

    add_field_label(content, "Required Pressure");
    S.ta_required_pressure = add_textarea(content, true);

    add_field_label(content, "Project Id");
    S.ta_project_id = add_textarea(content, true);

    add_field_label(content, "Pour Id");
    S.ta_pour_id = add_textarea(content, true);

    add_field_label(content, "Stress Number");
    S.sb_stress_number = lv_spinbox_create(content);
    lv_spinbox_set_range(S.sb_stress_number, 0, 999999);
    lv_spinbox_set_digit_format(S.sb_stress_number, 6, 0);
    lv_obj_set_width(S.sb_stress_number, lv_pct(60));

    // wire up keyboard for textareas
    lv_obj_t *tas[] = {
        S.ta_email, S.ta_project_name, S.ta_strand_diameter,
        S.ta_jack_serial_number, S.ta_required_pressure,
        S.ta_project_id, S.ta_pour_id,
    };
    for (size_t i = 0; i < sizeof(tas)/sizeof(tas[0]); ++i) {
        lv_obj_add_event_cb(tas[i], textarea_event_cb, LV_EVENT_FOCUSED,   NULL);
        lv_obj_add_event_cb(tas[i], textarea_event_cb, LV_EVENT_DEFOCUSED, NULL);
    }

    // ---- bottom button bar -----------------------------------------------
    lv_obj_t *bar = lv_obj_create(S.screen);
    lv_obj_set_size(bar, lv_pct(100), lv_pct(14));
    lv_obj_align(bar, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_SPACE_BETWEEN,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *btn_back = lv_btn_create(bar);
    lv_obj_t *lbl_back = lv_label_create(btn_back);
    lv_label_set_text(lbl_back, LV_SYMBOL_LEFT " Back");
    lv_obj_add_event_cb(btn_back, back_clicked, LV_EVENT_CLICKED, NULL);

    lv_obj_t *btn_upd = lv_btn_create(bar);
    lv_obj_t *lbl_upd = lv_label_create(btn_upd);
    lv_label_set_text(lbl_upd, LV_SYMBOL_UPLOAD " Update");
    lv_obj_add_event_cb(btn_upd, update_clicked, LV_EVENT_CLICKED, NULL);

    // ---- shared keyboard, hidden until focus ------------------------------
    S.kb = lv_keyboard_create(S.screen);
    lv_obj_add_flag(S.kb, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_size(S.kb, lv_pct(100), lv_pct(45));
    lv_obj_align(S.kb, LV_ALIGN_BOTTOM_MID, 0, 0);

    lv_scr_load(S.screen);
}

void tb_metadata_screen_apply(const pump_metadata_t *m) {
    if (!m || !S.screen) return;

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

void tb_metadata_screen_close(lv_obj_t *return_screen) {
    lv_obj_t *to_delete = S.screen;
    if (return_screen) lv_scr_load(return_screen);
    if (to_delete) lv_obj_del(to_delete);
    memset(&S, 0, sizeof(S));
}
