// tb_metadata_screen.c
// LVGL implementation of the pump metadata edit screen.
//
// Layout:
//
//   +------------------------------------------------+ y=0
//   | status (centered)                              |  ~24 px
//   +------------------------------------------------+
//   |  fields area (scrollable):                     |
//   |    Serial #                                    |
//   |    Company                                     |
//   |    Email             [textarea]                |
//   |    Project Name      [textarea]                |
//   |    ...                                         |
//   |    Stress Number     [spinbox]                 |
//   |                                                |
//   +------------------------------------------------+
//   |  [<- Back]                       [Update ->]  |  button bar
//   +------------------------------------------------+
//   |                                                |
//   |  virtual keyboard (always visible)             |
//   |                                                |
//   +------------------------------------------------+ y=H
//
// Built as a full-screen opaque overlay on the currently-active screen
// (lv_scr_act). This avoids the "fresh screen has no display bound" crash
// that affects this LVGL build when composite widgets like lv_textarea
// are placed on a freshly-created lv_obj_create(NULL).

#include "tb_metadata_screen.h"

#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#include "esp_log.h"
#include "esp_log_level.h"
#include "lvgl.h"
#include "cJSON.h"

#define LOADING_PLACEHOLDER  "Loading..."
#define TAG "tb_glue"


// vertical proportions of the overlay
#define KB_HEIGHT_PCT     45     // keyboard takes the bottom 45%
#define BTN_BAR_H         48     // pixels for the button strip

#define LEFT_PAD          12
#define ROW_LABEL_H       18
#define ROW_FIELD_H       30
#define ROW_GAP            6

// ---- internal state --------------------------------------------------------

typedef struct {
    lv_obj_t *root;              // full-screen opaque overlay
    lv_obj_t *fields;            // scrollable container with all rows
    lv_obj_t *btn_bar;           // strip with Back / Update
    lv_obj_t *kb;                // virtual keyboard, always visible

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

    pump_metadata_t original;
    bool original_loaded;

    tb_metadata_screen_callbacks_t cb;
} screen_state_t;

static screen_state_t S;

// ---- builders --------------------------------------------------------------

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

// When a textarea gains focus, route the keyboard to it.
static void textarea_event_cb(lv_event_t *e) {
	ESP_LOGD(TAG, "Keyboard in focus");
    if (!S.kb) return;
 	ESP_LOGD(TAG, "Keyboard exist");
    if (lv_event_get_code(e) == LV_EVENT_FOCUSED) {
        lv_keyboard_set_textarea(S.kb, lv_event_get_target(e));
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

// ---- buttons ---------------------------------------------------------------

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

    // Use the actual physical display size — bypasses any inherited padding
    // or sizing weirdness from the parent screen.
    int w = 800; //lv_disp_get_hor_res(NULL);
    int h = 480; //lv_disp_get_ver_res(NULL);

    int kb_h    = h * KB_HEIGHT_PCT / 100;
    int btn_y   = h - kb_h - BTN_BAR_H;
    int fields_h = btn_y;                  // top zone for the form

    // ---- root: full-screen opaque overlay on the active screen ------------
    S.root = lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(S.root);                     // no padding, no border
    lv_obj_set_size(S.root, w, h);
    lv_obj_set_pos(S.root, 0, 0);
    lv_obj_set_style_bg_color(S.root, lv_color_hex(0x1A1A1A), 0);
    lv_obj_set_style_bg_opa(S.root, LV_OPA_COVER, 0);
    lv_obj_clear_flag(S.root, LV_OBJ_FLAG_SCROLLABLE);

    // ---- status line (top) -------------------------------------------------
    S.status = lv_label_create(S.root);
    lv_label_set_text(S.status, LOADING_PLACEHOLDER);
    lv_obj_set_style_text_color(S.status, lv_color_white(), 0);
    lv_obj_align(S.status, LV_ALIGN_TOP_MID, 0, 4);

    // ---- fields container (scrollable) -------------------------------------
    S.fields = lv_obj_create(S.root);
    lv_obj_remove_style_all(S.fields);
    lv_obj_set_size(S.fields, w, fields_h - 24);  // -24 leaves room for status
    lv_obj_set_pos(S.fields, 0, 24);
    lv_obj_set_style_bg_opa(S.fields, LV_OPA_TRANSP, 0);
    lv_obj_set_scroll_dir(S.fields, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(S.fields, LV_SCROLLBAR_MODE_AUTO);

    int field_w = w - 2 * LEFT_PAD;
    int y = 0;

    put_caption(S.fields, y, "Serial #");
    y += ROW_LABEL_H;
    S.lbl_serial = put_value_label(S.fields, y, LOADING_PLACEHOLDER);
    y += ROW_FIELD_H + ROW_GAP;

    put_caption(S.fields, y, "Company");
    y += ROW_LABEL_H;
    S.lbl_company = put_value_label(S.fields, y, LOADING_PLACEHOLDER);
    y += ROW_FIELD_H + ROW_GAP;

    put_caption(S.fields, y, "Email");
    y += ROW_LABEL_H;
    S.ta_email = put_textarea(S.fields, y, field_w);
    y += ROW_FIELD_H + ROW_GAP;

    put_caption(S.fields, y, "Project Name");
    y += ROW_LABEL_H;
    S.ta_project_name = put_textarea(S.fields, y, field_w);
    y += ROW_FIELD_H + ROW_GAP;

    put_caption(S.fields, y, "Strand Diameter");
    y += ROW_LABEL_H;
    S.ta_strand_diameter = put_textarea(S.fields, y, field_w);
    y += ROW_FIELD_H + ROW_GAP;

    put_caption(S.fields, y, "Jack Serial #");
    y += ROW_LABEL_H;
    S.ta_jack_serial_number = put_textarea(S.fields, y, field_w);
    y += ROW_FIELD_H + ROW_GAP;

    put_caption(S.fields, y, "Required Pressure");
    y += ROW_LABEL_H;
    S.ta_required_pressure = put_textarea(S.fields, y, field_w);
    y += ROW_FIELD_H + ROW_GAP;

    put_caption(S.fields, y, "Project Id");
    y += ROW_LABEL_H;
    S.ta_project_id = put_textarea(S.fields, y, field_w);
    y += ROW_FIELD_H + ROW_GAP;

    put_caption(S.fields, y, "Pour Id");
    y += ROW_LABEL_H;
    S.ta_pour_id = put_textarea(S.fields, y, field_w);
    y += ROW_FIELD_H + ROW_GAP;

    put_caption(S.fields, y, "Stress Number");
    y += ROW_LABEL_H;
    S.sb_stress_number = lv_spinbox_create(S.fields);
    lv_spinbox_set_range(S.sb_stress_number, 0, 999999);
    lv_spinbox_set_digit_format(S.sb_stress_number, 6, 0);
    lv_obj_set_size(S.sb_stress_number, field_w / 2, ROW_FIELD_H);
    lv_obj_set_pos(S.sb_stress_number, LEFT_PAD, y);

    // wire focus events for keyboard routing
    lv_obj_t *tas[] = {
        S.ta_email, S.ta_project_name, S.ta_strand_diameter,
        S.ta_jack_serial_number, S.ta_required_pressure,
        S.ta_project_id, S.ta_pour_id,
    };
    for (size_t i = 0; i < sizeof(tas)/sizeof(tas[0]); ++i) {
        lv_obj_add_event_cb(tas[i], textarea_event_cb, LV_EVENT_FOCUSED, NULL);
    }

    // ---- button bar (above keyboard) ---------------------------------------
    S.btn_bar = lv_obj_create(S.root);
    lv_obj_remove_style_all(S.btn_bar);
    lv_obj_set_size(S.btn_bar, w, BTN_BAR_H);
    lv_obj_set_pos(S.btn_bar, 0, btn_y);
    lv_obj_set_style_bg_color(S.btn_bar, lv_color_hex(0x202020), 0);
    lv_obj_set_style_bg_opa(S.btn_bar, LV_OPA_COVER, 0);
    lv_obj_clear_flag(S.btn_bar, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *btn_back = lv_btn_create(S.btn_bar);
    lv_obj_set_size(btn_back, 110, BTN_BAR_H - 8);
    lv_obj_align(btn_back, LV_ALIGN_LEFT_MID, 8, 0);
    lv_obj_add_event_cb(btn_back, back_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lbl_b = lv_label_create(btn_back);
    lv_label_set_text(lbl_b, LV_SYMBOL_LEFT " Back");
    lv_obj_center(lbl_b);

    lv_obj_t *btn_upd = lv_btn_create(S.btn_bar);
    lv_obj_set_size(btn_upd, 110, BTN_BAR_H - 8);
    lv_obj_align(btn_upd, LV_ALIGN_RIGHT_MID, -8, 0);
    lv_obj_add_event_cb(btn_upd, update_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lbl_u = lv_label_create(btn_upd);
    lv_label_set_text(lbl_u, LV_SYMBOL_UPLOAD " Update");
    lv_obj_center(lbl_u);

    // ---- keyboard (always visible at the bottom) ---------------------------
    S.kb = lv_keyboard_create(S.root);
    lv_obj_set_size(S.kb, w, kb_h);
    lv_obj_set_pos(S.kb, 0, h - kb_h);
    // No textarea bound yet — it'll attach when user focuses one.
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

void tb_metadata_screen_close(lv_obj_t *return_screen) {
    (void)return_screen;
    if (S.root) {
        lv_obj_del(S.root);
    }
    memset(&S, 0, sizeof(S));
}