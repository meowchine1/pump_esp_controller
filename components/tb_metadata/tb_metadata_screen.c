// tb_metadata_screen.c
// Full pump metadata edit screen with custom on-screen keyboard
// (lv_btnmatrix-based, no lv_keyboard dependency).
//
// Layout: two columns, 5 rows each, all 10 fields visible without scrolling.
// Each row: caption on the left, value/textarea on the right.

#include "tb_metadata_screen.h"

#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#include "esp_log.h"
#include "lvgl.h"
#include "cJSON.h"

#define TAG "tb_screen"
#define LOADING_PLACEHOLDER  "Loading..."

// ---- screen layout constants -----------------------------------------------

#define KB_HEIGHT_PCT     45      // keyboard takes bottom 45%
#define BTN_BAR_H         48      // height of Back/Update strip
#define STATUS_H          24      // top status line

#define COL_GAP           12      // gap between left and right columns
#define ROW_GAP           24      // vertical gap between rows
#define CAPTION_W        130      // width of left "caption" label per row
#define ROW_H_f           16      // row height (field)
#define ROW_H_l           32      // row height (label)
#define ROW_PAD            4      // inner pad

// ---- keyboard map ----------------------------------------------------------

#define KB_BTN_SHIFT  "\xEF\x86\x9E"
#define KB_BTN_NUM    "123"
#define KB_BTN_ABC    "abc"

static void read_fields_from_screen(pump_metadata_t *m);

static const char *kb_map_lower[] = {
    "q","w","e","r","t","y","u","i","o","p",LV_SYMBOL_BACKSPACE,"\n",
    "a","s","d","f","g","h","j","k","l","-","\n",
    KB_BTN_SHIFT,"z","x","c","v","b","n","m",".","@","\n",
    KB_BTN_NUM,"_"," ","/",LV_SYMBOL_OK,""
};
static const char *kb_map_upper[] = {
    "Q","W","E","R","T","Y","U","I","O","P",LV_SYMBOL_BACKSPACE,"\n",
    "A","S","D","F","G","H","J","K","L","-","\n",
    KB_BTN_SHIFT,"Z","X","C","V","B","N","M",".","@","\n",
    KB_BTN_NUM,"_"," ","/",LV_SYMBOL_OK,""
};
static const char *kb_map_num[] = {
    "1","2","3","4","5","6","7","8","9","0",LV_SYMBOL_BACKSPACE,"\n",
    "-","+","=","/","(",")","[","]","#","$","\n",
    "&","*","%",":",";",",",".","?","!","@","\n",
    KB_BTN_ABC,"-"," ","_",LV_SYMBOL_OK,""
};

// ---- internal state --------------------------------------------------------

typedef struct {
    lv_obj_t *root;
    lv_obj_t *fields;
    lv_obj_t *btn_bar;
    lv_obj_t *kb;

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
    lv_obj_t *ta_stress_number;

    lv_obj_t *focused_ta;
    int       kb_layer;

    pump_metadata_t original;
    bool original_loaded;
    tb_metadata_screen_callbacks_t cb;
} screen_state_t;

static screen_state_t S;

// ---- row builders ----------------------------------------------------------
//
// Each row places a grey caption label at (x, y) and a field of `field_w`
// width immediately to its right. The field itself is created by the caller
// and re-positioned here.

static void place_row_caption(lv_obj_t *parent, int x, int y, const char *text) {
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_color(l, lv_color_hex(0xA0A0A0), 0);
    lv_obj_set_size(l, CAPTION_W, ROW_H_l);
    lv_obj_set_pos(l, x, y + 8);    // small vertical offset to center vs field
}

static lv_obj_t *make_value_label(lv_obj_t *parent, int x, int y, int width,
                                  const char *text) {
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_color(l, lv_color_white(), 0);
    lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    lv_obj_set_size(l, width, ROW_H_l);
    lv_obj_set_pos(l, x, y + 8);
    return l;
}

static lv_obj_t *make_textarea(lv_obj_t *parent, int x, int y, int width) {
    lv_obj_t *ta = lv_textarea_create(parent);
    lv_textarea_set_one_line(ta, true);
    lv_obj_set_size(ta, width, ROW_H_f);
    lv_obj_set_pos(ta, x, y);
    return ta;
}

// ---- keyboard / focus tracking --------------------------------------------

static void ta_focused_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_FOCUSED) {
        S.focused_ta = lv_event_get_target(e);
    }
}

static void kb_event_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_VALUE_CHANGED) return;
    lv_obj_t *btnm = lv_event_get_target(e);
    uint32_t id = lv_btnmatrix_get_selected_btn(btnm);
    const char *txt = lv_btnmatrix_get_btn_text(btnm, id);
    if (!txt) return;

    if (strcmp(txt, KB_BTN_SHIFT) == 0) {
        S.kb_layer = (S.kb_layer == 0) ? 1 : 0;
        lv_btnmatrix_set_map(S.kb, S.kb_layer ? kb_map_upper : kb_map_lower);
        return;
    }
    if (strcmp(txt, KB_BTN_NUM) == 0) {
        S.kb_layer = 2;
        lv_btnmatrix_set_map(S.kb, kb_map_num);
        return;
    }
    if (strcmp(txt, KB_BTN_ABC) == 0) {
        S.kb_layer = 0;
        lv_btnmatrix_set_map(S.kb, kb_map_lower);
        return;
    }
    if (!S.focused_ta) return;

    if (strcmp(txt, LV_SYMBOL_BACKSPACE) == 0) {
        lv_textarea_del_char(S.focused_ta);
        return;
    }
    if (strcmp(txt, LV_SYMBOL_OK) == 0) {
        lv_obj_clear_state(S.focused_ta, LV_STATE_FOCUSED);
        S.focused_ta = NULL;
        return;
    }
    lv_textarea_add_text(S.focused_ta, txt);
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
    const char *sn_text = lv_textarea_get_text(S.ta_stress_number);
	//out->stress_number = (sn_text && *sn_text) ? atoi(sn_text) : 0;
	if (sn_text) {
    snprintf(out->stress_number, sizeof(out->stress_number), "%s", sn_text);
}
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
        cJSON_AddStringToObject(root, "stressNumber", cur->stress_number); n++;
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
    //if (S.cb.on_update) S.cb.on_update(json);
    
    // 1. Создаем временную структуру
pump_metadata_t current_data;
memset(&current_data, 0, sizeof(pump_metadata_t));

// 2. Собираем данные из всех TextArea экрана в эту структуру
// (используйте вашу функцию сборки, например tb_metadata_screen_collect или аналогичную)
//lv_textarea_get_text(S.ta_email); // ... и так далее для всех полей ...
// Допустим, у вас есть функция, которая заполняет структуру из UI:
read_fields_from_screen(&current_data); 

// 3. Передаем структуру в коллбэк
if (S.cb.on_update) {
    S.cb.on_update(&current_data); 
}
    
    S.original = cur;
    free(json);
}

// ---- public API ------------------------------------------------------------

void tb_metadata_screen_create(const tb_metadata_screen_callbacks_t *cb) {
	// Удаляем предыдущий экран если он существует
    if (S.root != NULL) {
        lv_obj_del(S.root);
        S.root = NULL;
    }
    memset(&S, 0, sizeof(S));
    if (cb) S.cb = *cb;

    int w = lv_disp_get_hor_res(NULL);
    int h = lv_disp_get_ver_res(NULL);
    int kb_h    = h * KB_HEIGHT_PCT / 100;
    int btn_y   = h - kb_h - BTN_BAR_H;
    int fields_h_avail = btn_y - STATUS_H;

    // ---- root: opaque overlay on the active screen ------------------------
    S.root = lv_obj_create(lv_scr_act());
    lv_obj_set_size(S.root, w, h + 26);
    lv_obj_set_pos(S.root, 0, -13);     // compensate ui_screenPump pad_top=13
    lv_obj_set_style_pad_all(S.root, 0, 0);
    lv_obj_set_style_border_width(S.root, 0, 0);
    lv_obj_set_style_radius(S.root, 0, 0);
    lv_obj_set_style_bg_color(S.root, lv_color_hex(0x1A1A1A), 0);
    lv_obj_set_style_bg_opa(S.root, LV_OPA_COVER, 0);
    lv_obj_clear_flag(S.root, LV_OBJ_FLAG_SCROLLABLE);

    // ---- status line ------------------------------------------------------
    S.status = lv_label_create(S.root);
    lv_label_set_text(S.status, LOADING_PLACEHOLDER);
    lv_obj_set_style_text_color(S.status, lv_color_white(), 0);
    lv_obj_align(S.status, LV_ALIGN_TOP_MID, 0, 4 + 13);

    // ---- fields area (two columns, no scroll) -----------------------------
    S.fields = lv_obj_create(S.root);
    lv_obj_set_style_pad_all(S.fields, ROW_PAD, 0);
    lv_obj_set_style_border_width(S.fields, 0, 0);
    lv_obj_set_size(S.fields, w, fields_h_avail);
    lv_obj_set_pos(S.fields, 0, STATUS_H + 13);
    lv_obj_set_style_bg_opa(S.fields, LV_OPA_TRANSP, 0);
    lv_obj_clear_flag(S.fields, LV_OBJ_FLAG_SCROLLABLE);

    int col_w   = (w - COL_GAP) / 2 - 2 * ROW_PAD;   // width of one column area
    int field_w = col_w - CAPTION_W - 4;              // width of value/textarea
    int col_left_x  = 0;
    int col_right_x = col_w + COL_GAP + 2 * ROW_PAD;

    // Left column: identification
    int y = 0;

    place_row_caption(S.fields, col_left_x, y, "Serial #");
    S.lbl_serial = make_value_label(S.fields, col_left_x + CAPTION_W, y, field_w, LOADING_PLACEHOLDER);
    y += ROW_H_f + ROW_GAP;

    place_row_caption(S.fields, col_left_x, y, "Company");
    S.lbl_company = make_value_label(S.fields, col_left_x + CAPTION_W, y, field_w, LOADING_PLACEHOLDER);
    y += ROW_H_f + ROW_GAP;

    place_row_caption(S.fields, col_left_x, y, "Email");
    S.ta_email = make_textarea(S.fields, col_left_x + CAPTION_W, y, field_w);
    y += ROW_H_f + ROW_GAP;

    place_row_caption(S.fields, col_left_x, y, "Project Name");
    S.ta_project_name = make_textarea(S.fields, col_left_x + CAPTION_W, y, field_w);
    y += ROW_H_f + ROW_GAP;

    place_row_caption(S.fields, col_left_x, y, "Project Id");
    S.ta_project_id = make_textarea(S.fields, col_left_x + CAPTION_W, y, field_w);

    // Right column: technical parameters
    y = 0;

    place_row_caption(S.fields, col_right_x, y, "Strand Diameter");
    S.ta_strand_diameter = make_textarea(S.fields, col_right_x + CAPTION_W, y, field_w);
	lv_textarea_set_accepted_chars(S.ta_strand_diameter, ".0123456789");
	lv_textarea_set_max_length(S.ta_strand_diameter, 6);
    y += ROW_H_f + ROW_GAP;

    place_row_caption(S.fields, col_right_x, y, "Jack Serial #");
    S.ta_jack_serial_number = make_textarea(S.fields, col_right_x + CAPTION_W, y, field_w);
    y += ROW_H_f + ROW_GAP;

    place_row_caption(S.fields, col_right_x, y, "Req Pressure");
    S.ta_required_pressure = make_textarea(S.fields, col_right_x + CAPTION_W, y, field_w);
	lv_textarea_set_accepted_chars(S.ta_required_pressure, "0123456789");
	lv_textarea_set_max_length(S.ta_required_pressure, 6);
    y += ROW_H_f + ROW_GAP;

    place_row_caption(S.fields, col_right_x, y, "Pour Id");
    S.ta_pour_id = make_textarea(S.fields, col_right_x + CAPTION_W, y, field_w);
    y += ROW_H_f + ROW_GAP;
    
    place_row_caption(S.fields, col_right_x, y, "Stress Number");
	S.ta_stress_number = make_textarea(S.fields, col_right_x + CAPTION_W, y, field_w);
	lv_textarea_set_accepted_chars(S.ta_stress_number, "0123456789");
	lv_textarea_set_max_length(S.ta_stress_number, 6);

    // wire focus events on every editable textarea
    lv_obj_t *tas[] = {
        S.ta_email, S.ta_project_name, S.ta_strand_diameter,
        S.ta_jack_serial_number, S.ta_required_pressure,
        S.ta_project_id, S.ta_pour_id, S.ta_stress_number,
    };
    for (size_t i = 0; i < sizeof(tas)/sizeof(tas[0]); ++i) {
        lv_obj_add_event_cb(tas[i], ta_focused_cb, LV_EVENT_FOCUSED, NULL);
    }

    // ---- button bar -------------------------------------------------------
    S.btn_bar = lv_obj_create(S.root);
    lv_obj_set_style_pad_all(S.btn_bar, 0, 0);
    lv_obj_set_style_border_width(S.btn_bar, 0, 0);
    lv_obj_set_size(S.btn_bar, w, BTN_BAR_H);
    lv_obj_set_pos(S.btn_bar, 0, btn_y + 13);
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

    // ---- custom keyboard via btnmatrix -----------------------------------
    S.kb_layer = 0;
    S.kb = lv_btnmatrix_create(S.root);
    lv_btnmatrix_set_map(S.kb, kb_map_lower);
    lv_obj_set_size(S.kb, w, kb_h);
    lv_obj_set_pos(S.kb, 0, h - kb_h + 13);

    lv_obj_set_style_bg_color(S.kb, lv_color_hex(0x202020), 0);
    lv_obj_set_style_bg_opa(S.kb, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(S.kb, 0, 0);
    lv_obj_set_style_pad_all(S.kb, 4, 0);

    lv_obj_set_style_bg_color(S.kb, lv_color_hex(0x484848), LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(S.kb,   LV_OPA_COVER,            LV_PART_ITEMS);
    lv_obj_set_style_text_color(S.kb, lv_color_white(),      LV_PART_ITEMS);
    lv_obj_set_style_border_width(S.kb, 1,                   LV_PART_ITEMS);
    lv_obj_set_style_border_color(S.kb, lv_color_hex(0x606060), LV_PART_ITEMS);
    lv_obj_set_style_radius(S.kb, 4,                         LV_PART_ITEMS);
    lv_obj_set_style_pad_all(S.kb, 6,                        LV_PART_ITEMS);

    lv_obj_add_event_cb(S.kb, kb_event_cb, LV_EVENT_VALUE_CHANGED, NULL);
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
	char sn_buf[16];
	snprintf(sn_buf, sizeof(sn_buf), "%s", m->stress_number);
	lv_textarea_set_text(S.ta_stress_number, sn_buf);
    S.original = *m;
    S.original_loaded = true;
    tb_metadata_screen_set_status("Ready");
}

void tb_metadata_screen_set_status(const char *text) {
        // S.root — главный объект экрана. Если он NULL, значит экрана нет
    if (S.root && S.status && text) {
        lv_label_set_text(S.status, text);
    }
}

void tb_metadata_screen_close(lv_obj_t *return_screen) {
    (void)return_screen;
    if (S.root) lv_obj_del(S.root);
    memset(&S, 0, sizeof(S));
}

static void read_fields_from_screen(pump_metadata_t *m) {
    snprintf(m->email, sizeof(m->email), "%s", lv_textarea_get_text(S.ta_email));
    snprintf(m->project_name, sizeof(m->project_name), "%s", lv_textarea_get_text(S.ta_project_name));
    snprintf(m->strand_diameter, sizeof(m->strand_diameter), "%s", lv_textarea_get_text(S.ta_strand_diameter));
    snprintf(m->jack_serial_number, sizeof(m->jack_serial_number), "%s", lv_textarea_get_text(S.ta_jack_serial_number));
    snprintf(m->required_pressure, sizeof(m->required_pressure), "%s", lv_textarea_get_text(S.ta_required_pressure));
    snprintf(m->project_id, sizeof(m->project_id), "%s", lv_textarea_get_text(S.ta_project_id));
    snprintf(m->pour_id, sizeof(m->pour_id), "%s", lv_textarea_get_text(S.ta_pour_id));
    
    // Для stress_number (так как это массив char в структуре)
    snprintf(m->stress_number, sizeof(m->stress_number), "%s", lv_textarea_get_text(S.ta_stress_number));
}