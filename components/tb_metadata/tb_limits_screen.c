/*
 * tb_limits_screen.c
 *
 *  Created on: Jul 20, 2026
 *      Author: dimerm
 */

// tb_limits_screen.c
// Экран коррекции числовых лимитов устройства.
// Дизайн аналогичен tb_metadata_screen.c: тёмный оверлей, статус-строка,
// одна колонка полей, нижняя панель Back/Save, docked-клавиатура снизу.
// Поле значения — НЕ lv_textarea (см. баг с курсорным таймером), а обычный
// lv_label в кликабельном контейнере; клавиатура — lv_btnmatrix, только цифры.

#include "tb_limits_screen.h"

#include <stdbool.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

#define LOADING_PLACEHOLDER "..."

// ---- layout constants (как в tb_metadata_screen.c) -------------------------

#define KB_HEIGHT_PCT     36
#define BTN_BAR_H         48
#define STATUS_H          24

#define CAPTION_W        170
#define ROW_H_f           30     // высота поля-значения
#define ROW_GAP           12
#define ROW_PAD            8
#define FIELD_STATUS_W    28    // место под маленький индикатор справа от поля

#define VALUE_W    90    // под ~5 символов ("600.0")

// ---- параметры --------------------------------------------------------------

typedef enum {
    PARAM_PRESSURE_MAX = 0,
    PARAM_FLOW_MAX,
    PARAM_OIL_MAXTEMP,
    PARAM_MOTOR_MAXTEMP,
    PARAM_BOARD_MAXTEMP,
    PARAM_COUNT
} param_id_t;

typedef struct {
    const char *label;
    const char *unit;
    float min;
    float max;
    bool  show_decimal; 
} param_def_t;

static const param_def_t param_defs[PARAM_COUNT] = {
    { "Pressure",          "PSI",    0, 9999,  false},
    { "Max Stroke Length", "Inch",   0, 12,     true},
    { "Oil max temp",      "F",      0, 180,   false},
    { "Motor max temp",    "F",      0, 250,   false},
    { "Board max temp",    "F",      0, 230,   false},
};

typedef enum {
    ROW_IDLE = 0, ROW_DIRTY, ROW_SENDING, ROW_VERIFYING, ROW_OK, ROW_ERROR
} row_state_t;

typedef struct {
    lv_obj_t *box;         // кликабельный контейнер-"поле"
    lv_obj_t *lbl_value;   // текст значения внутри box
    lv_obj_t *lbl_unit;    // удиницы измерения
    lv_obj_t *lbl_status;  // маленький индикатор справа

    char  edit_buf[16];    // буфер, который редактируется клавиатурой
    float current_value;   // последнее подтверждённое устройством значение
    float pending_value;
    bool  dirty;
    row_state_t state;
} row_ui_t;

//----helper

static void format_value(char *buf, size_t buf_size, float val, bool with_decimal) {
    if (with_decimal) {
        int int_part = (int)val;
        int frac_part = (int)((val - int_part) * 10.0f + 0.5f);
        if (frac_part >= 10) { frac_part -= 10; int_part += 1; }
        snprintf(buf, buf_size, "%d.%d", int_part, frac_part);
    } else {
        int rounded = (int)(val + 0.5f);
        snprintf(buf, buf_size, "%d", rounded);
    }
}
// ---- числовая клавиатура (аналог kb_map_num, только цифры) -----------------

static const char *kb_map_num[] = {
    "7","8","9","\n",
    "4","5","6","\n",
    "1","2","3","\n",
    ".","0",LV_SYMBOL_BACKSPACE,""
};

// ---- состояние экрана --------------------------------------------------------

typedef struct {
    lv_obj_t *root;
    lv_obj_t *fields;
    lv_obj_t *btn_bar;
    lv_obj_t *kb;
    lv_obj_t *status;
    lv_obj_t *btn_save;

    row_ui_t rows[PARAM_COUNT];
    int focused_row;          // -1 если ничего не редактируется

    bool save_in_progress;
    int  save_current_row;

    tb_limits_screen_callbacks_t cb;
} screen_state_t;

static screen_state_t S;

static void process_next_dirty_row(void);
static void update_save_button_state(void);
static void update_row_status_ui(int idx);

// ---- работа с полем-значением (замена textarea) ----------------------------

static void unfocus_current_row(void) {
    if (S.focused_row < 0) return;
    lv_obj_set_style_border_color(S.rows[S.focused_row].box, lv_color_hex(0x606060), 0);
    lv_obj_invalidate(S.rows[S.focused_row].box); 
    S.focused_row = -1;
}

static void commit_focused_row(void) {
    if (S.focused_row < 0) return;
    int idx = S.focused_row;
    row_ui_t *r = &S.rows[idx];
    const param_def_t *def = &param_defs[idx];

    if (r->edit_buf[0] == '\0') {
        // пусто — просто выходим из режима редактирования, ничего не меняем
        unfocus_current_row();
        return;
    }

    float val = atof(r->edit_buf);
    if (val < def->min || val > def->max) {
        tb_limits_screen_set_status("Out of range");
        lv_obj_set_style_border_color(r->box, lv_color_hex(0xE74C3C), 0);
        lv_obj_invalidate(r->box);
        return; // не выходим — даём исправить
    }

    r->pending_value = val;
    r->dirty = (fabsf(val - r->current_value) > 0.0001f);
    r->state = r->dirty ? ROW_DIRTY : ROW_IDLE;
    char buf[16];
    format_value(buf, sizeof(buf), val, def->show_decimal);
    lv_label_set_text(r->lbl_value, buf);
    update_row_status_ui(idx);
    update_save_button_state();
    unfocus_current_row();
}

static void row_box_clicked_cb(lv_event_t *e) {
    if (S.save_in_progress) return;
    int idx = (int)(intptr_t)lv_event_get_user_data(e);

    if (S.focused_row == idx) {
        commit_focused_row();   // повторный тап = подтвердить введённое
        return;
    }
    if (S.focused_row >= 0) commit_focused_row();

    S.focused_row = idx;
    S.rows[idx].edit_buf[0] = '\0';
    lv_obj_set_style_border_color(S.rows[idx].box, lv_color_hex(0x3B82F6), 0); // подсветка "в фокусе"
	lv_obj_invalidate(S.rows[idx].box); 
}

static void kb_event_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_VALUE_CHANGED) return;
    lv_obj_t *btnm = lv_event_get_target(e);
    uint32_t id = lv_btnmatrix_get_selected_btn(btnm);
    const char *txt = lv_btnmatrix_get_btn_text(btnm, id);
    if (!txt || S.focused_row < 0) return;

    row_ui_t *r = &S.rows[S.focused_row];

    if (strcmp(txt, LV_SYMBOL_BACKSPACE) == 0) {
        size_t len = strlen(r->edit_buf);
        if (len > 0) r->edit_buf[len - 1] = '\0';
    } else if (strcmp(txt, ".") == 0) {
        if (strchr(r->edit_buf, '.') == NULL && strlen(r->edit_buf) < sizeof(r->edit_buf) - 1)
            strcat(r->edit_buf, ".");
    } else {
        size_t len = strlen(r->edit_buf);
        if (len < sizeof(r->edit_buf) - 1) {
            r->edit_buf[len] = txt[0];
            r->edit_buf[len + 1] = '\0';
        }
    }
    lv_label_set_text(r->lbl_value, r->edit_buf[0] ? r->edit_buf : "0");
}

// ---- индикатор статуса строки -----------------------------------------------

static void update_row_status_ui(int idx) {
    row_ui_t *r = &S.rows[idx];
    switch (r->state) {
        case ROW_IDLE:      lv_label_set_text(r->lbl_status, ""); break;
        case ROW_DIRTY:     lv_label_set_text(r->lbl_status, "*"); break;
        case ROW_SENDING:   lv_label_set_text(r->lbl_status, LV_SYMBOL_UPLOAD); break;
        case ROW_VERIFYING: lv_label_set_text(r->lbl_status, LV_SYMBOL_REFRESH); break;
        case ROW_OK:
            lv_label_set_text(r->lbl_status, LV_SYMBOL_OK);
            lv_obj_set_style_text_color(r->lbl_status, lv_color_hex(0x2ECC71), 0);
            break;
        case ROW_ERROR:
            lv_label_set_text(r->lbl_status, LV_SYMBOL_CLOSE);
            lv_obj_set_style_text_color(r->lbl_status, lv_color_hex(0xE74C3C), 0);
            break;
    }
}

// ---- Save: write -> ждать -> read -> сравнить, по одной строке за раз ------

static void read_timeout_guard_cb(lv_timer_t *t) {
    (void)t;
    if (S.save_current_row < 0) return;
    if (S.rows[S.save_current_row].state == ROW_VERIFYING) {
        S.rows[S.save_current_row].state = ROW_ERROR;
        update_row_status_ui(S.save_current_row);
        tb_limits_screen_set_status("No response");
        process_next_dirty_row();
    }
}

static void write_settle_timeout_cb(lv_timer_t *t) {
    (void)t;
    int idx = S.save_current_row;
    S.rows[idx].state = ROW_VERIFYING;
    update_row_status_ui(idx);
    tb_limits_screen_set_status("Checking...");

    /* TODO: замените на вашу реальную функцию запроса чтения параметра */
    //device_request_param(idx);

    lv_timer_t *guard = lv_timer_create(read_timeout_guard_cb, 3000, NULL);
    lv_timer_set_repeat_count(guard, 1);
}

static void process_next_dirty_row(void) {
    for (int i = 0; i < PARAM_COUNT; i++) {
        if (S.rows[i].dirty && S.rows[i].state != ROW_OK) {
            S.save_current_row = i;
            S.rows[i].state = ROW_SENDING;
            update_row_status_ui(i);
            tb_limits_screen_set_status("Sending...");

            /* TODO: замените на вашу реальную функцию записи параметра */
            //device_write_param(i, S.rows[i].pending_value);

            lv_timer_t *t = lv_timer_create(write_settle_timeout_cb, 300, NULL);
            lv_timer_set_repeat_count(t, 1);
            return;
        }
    }
    S.save_in_progress = false;
    S.save_current_row = -1;
    tb_limits_screen_set_status("Ready");
    update_save_button_state();
}

static void update_save_button_state(void) {
    bool any_dirty = false;
    for (int i = 0; i < PARAM_COUNT; i++)
        if (S.rows[i].dirty) any_dirty = true;

    if (any_dirty && !S.save_in_progress)
        lv_obj_clear_state(S.btn_save, LV_STATE_DISABLED);
    else
        lv_obj_add_state(S.btn_save, LV_STATE_DISABLED);
}

// ---- кнопки нижней панели ---------------------------------------------------

static void back_clicked(lv_event_t *e) {
    (void)e;
    if (S.focused_row >= 0) commit_focused_row();
    if (S.cb.on_back) S.cb.on_back();
    tb_limits_screen_close();
}

static void save_clicked(lv_event_t *e) {
    (void)e;
    if (S.save_in_progress) return;
    if (S.focused_row >= 0) commit_focused_row();

    S.save_in_progress = true;
    lv_obj_add_state(S.btn_save, LV_STATE_DISABLED);
    process_next_dirty_row();
}

// ---- построение строки -------------------------------------------------------
#define UNIT_W     50    // ширина под "Inches" — самое длинное слово

static void create_param_row(lv_obj_t *parent, int idx, int x, int y) {
    const param_def_t *def = &param_defs[idx];

    lv_obj_t *caption = lv_label_create(parent);
    lv_label_set_text(caption, def->label);
    lv_obj_set_style_text_color(caption, lv_color_hex(0xA0A0A0), 0);
    lv_obj_set_size(caption, CAPTION_W, ROW_H_f);
    lv_obj_set_pos(caption, x, y);

    row_ui_t *r = &S.rows[idx];

    r->box = lv_obj_create(parent);
    lv_obj_set_size(r->box, VALUE_W, ROW_H_f);
    lv_obj_set_pos(r->box, x + CAPTION_W, y);
    lv_obj_set_style_bg_color(r->box, lv_color_hex(0x202020), 0);
    lv_obj_set_style_bg_opa(r->box, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(r->box, lv_color_hex(0x606060), 0);
    lv_obj_set_style_border_width(r->box, 1, 0);
    lv_obj_set_style_border_side(r->box, LV_BORDER_SIDE_FULL, 0);  
    lv_obj_set_style_radius(r->box, 4, 0);
    lv_obj_clear_flag(r->box, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(r->box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(r->box, row_box_clicked_cb, LV_EVENT_CLICKED, (void *)(intptr_t)idx);

    r->lbl_value = lv_label_create(r->box);
    lv_label_set_text(r->lbl_value, "0000");
    lv_obj_set_style_text_color(r->lbl_value, lv_color_white(), 0);
    lv_obj_center(r->lbl_value);

    // единицы измерения — сразу после поля
    r->lbl_unit = lv_label_create(parent);
    lv_label_set_text(r->lbl_unit, def->unit);
    lv_obj_set_style_text_color(r->lbl_unit, lv_color_hex(0xA0A0A0), 0);
    lv_obj_set_pos(r->lbl_unit, x + CAPTION_W + VALUE_W + 8, y + 7);

    // статус-индикатор — теперь после единиц измерения
    r->lbl_status = lv_label_create(parent);
    lv_label_set_text(r->lbl_status, "");
    lv_obj_set_pos(r->lbl_status, x + CAPTION_W + VALUE_W + 8 + UNIT_W, y + 7);

    r->state = ROW_IDLE;
    r->dirty = false;
    r->edit_buf[0] = '\0';
}

// ---- public API ---------------------------------------------------------------

void tb_limits_screen_create(const tb_limits_screen_callbacks_t *cb) {
    if (S.root != NULL) {
        lv_obj_del(S.root);
        S.root = NULL;
    }
    memset(&S, 0, sizeof(S));
    S.focused_row = -1;
    S.save_current_row = -1;
    if (cb) S.cb = *cb;

    int w = lv_disp_get_hor_res(NULL);
    int h = lv_disp_get_ver_res(NULL);
    int kb_h = h * KB_HEIGHT_PCT / 100;
    int btn_y = h - kb_h - BTN_BAR_H;
    int fields_h_avail = btn_y - STATUS_H;
/* 
    S.root = lv_obj_create(lv_scr_act());
    lv_obj_set_size(S.root, w, h);
    lv_obj_set_pos(S.root, 0, 0);
    lv_obj_set_style_pad_all(S.root, 0, 0);
    lv_obj_set_style_border_width(S.root, 0, 0);
    lv_obj_set_style_radius(S.root, 0, 0);
    lv_obj_set_style_bg_color(S.root, lv_color_hex(0x1A1A1A), 0);
    lv_obj_set_style_bg_opa(S.root, LV_OPA_COVER, 0);
    lv_obj_clear_flag(S.root, LV_OBJ_FLAG_SCROLLABLE);

int w = lv_disp_get_hor_res(NULL);
int h = lv_disp_get_ver_res(NULL);
*/
lv_obj_t *parent_scr = lv_scr_act();
int pad_top    = lv_obj_get_style_pad_top(parent_scr,    LV_PART_MAIN);
int pad_bottom = lv_obj_get_style_pad_bottom(parent_scr, LV_PART_MAIN);
int pad_left   = lv_obj_get_style_pad_left(parent_scr,   LV_PART_MAIN);
int pad_right  = lv_obj_get_style_pad_right(parent_scr,  LV_PART_MAIN);

S.root = lv_obj_create(parent_scr);
lv_obj_set_size(S.root, w + pad_left + pad_right, h + pad_top + pad_bottom);
lv_obj_set_pos(S.root, -pad_left, -pad_top);
lv_obj_set_style_pad_all(S.root, 0, 0);
lv_obj_set_style_border_width(S.root, 0, 0);
lv_obj_set_style_radius(S.root, 0, 0);
lv_obj_set_style_bg_color(S.root, lv_color_hex(0x1A1A1A), 0);
lv_obj_set_style_bg_opa(S.root, LV_OPA_COVER, 0);
lv_obj_clear_flag(S.root, LV_OBJ_FLAG_SCROLLABLE);


    S.status = lv_label_create(S.root);
    lv_label_set_text(S.status, "");
    lv_obj_set_style_text_color(S.status, lv_color_white(), 0);
    lv_obj_align(S.status, LV_ALIGN_TOP_MID, 0, 4);

    S.fields = lv_obj_create(S.root);
    lv_obj_set_style_pad_all(S.fields, ROW_PAD, 0);
    lv_obj_set_style_border_width(S.fields, 0, 0);
    lv_obj_set_style_bg_opa(S.fields, LV_OPA_TRANSP, 0);
    lv_obj_set_size(S.fields, w, fields_h_avail);
    lv_obj_set_pos(S.fields, 0, STATUS_H);
    lv_obj_clear_flag(S.fields, LV_OBJ_FLAG_SCROLLABLE);

    //int row_w = w - 2 * ROW_PAD;
	int y = 0;
	for (int i = 0; i < PARAM_COUNT; i++) {
	    create_param_row(S.fields, i, 0, y);
	    y += ROW_H_f + ROW_GAP;
	}

    // ---- нижняя панель: Back слева, Save справа ---------------------------
    S.btn_bar = lv_obj_create(S.root);
    lv_obj_set_style_pad_all(S.btn_bar, 0, 0);
    lv_obj_set_style_border_width(S.btn_bar, 0, 0);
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

    S.btn_save = lv_btn_create(S.btn_bar);
    lv_obj_set_size(S.btn_save, 110, BTN_BAR_H - 8);
    lv_obj_align(S.btn_save, LV_ALIGN_RIGHT_MID, -8, 0);
    lv_obj_add_event_cb(S.btn_save, save_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_add_state(S.btn_save, LV_STATE_DISABLED);
    lv_obj_t *lbl_s = lv_label_create(S.btn_save);
    lv_label_set_text(lbl_s, LV_SYMBOL_UPLOAD " Save");
    lv_obj_center(lbl_s);

    // ---- числовая клавиатура (docked, тот же стиль что в reference) -------
    S.kb = lv_btnmatrix_create(S.root);
    lv_btnmatrix_set_map(S.kb, kb_map_num);
    lv_obj_set_size(S.kb, w, kb_h);
    lv_obj_set_pos(S.kb, 0, h - kb_h);

    lv_obj_set_style_bg_color(S.kb, lv_color_hex(0x202020), 0);
    lv_obj_set_style_bg_opa(S.kb, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(S.kb, 0, 0);
    lv_obj_set_style_pad_all(S.kb, 4, 0);

    lv_obj_set_style_bg_color(S.kb, lv_color_hex(0x484848), LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(S.kb, LV_OPA_COVER, LV_PART_ITEMS);
    lv_obj_set_style_text_color(S.kb, lv_color_white(), LV_PART_ITEMS);
    lv_obj_set_style_border_width(S.kb, 1, LV_PART_ITEMS);
    lv_obj_set_style_border_color(S.kb, lv_color_hex(0x606060), LV_PART_ITEMS);
    lv_obj_set_style_radius(S.kb, 4, LV_PART_ITEMS);
    lv_obj_set_style_pad_all(S.kb, 6, LV_PART_ITEMS);

    lv_obj_add_event_cb(S.kb, kb_event_cb, LV_EVENT_VALUE_CHANGED, NULL);

    // запрашиваем текущие значения всех параметров сразу при открытии экрана
    for (int i = 0; i < PARAM_COUNT; i++) {
        S.rows[i].current_value = 0;
        lv_label_set_text(S.rows[i].lbl_value, "****");
        /* TODO: замените на вашу реальную функцию запроса чтения параметра */
        //device_request_param(i);
    }
}

void tb_limits_screen_close(void) {
    if (S.root) lv_obj_del(S.root);
    memset(&S, 0, sizeof(S));
    S.focused_row = -1;
    S.save_current_row = -1;
}

void tb_limits_screen_set_status(const char *text) {
    if (S.root && S.status && text) lv_label_set_text(S.status, text);
}

void tb_limits_screen_on_device_value(int param_id, float value) {
    if (!S.root || param_id < 0 || param_id >= PARAM_COUNT) return;
    row_ui_t *r = &S.rows[param_id];
    const param_def_t *def = &param_defs[param_id];

    r->current_value = value;
    if (S.focused_row != param_id) {
        // не мешаем пользователю, если он прямо сейчас редактирует это поле
      	char buf[16];
        format_value(buf, sizeof(buf), value, def->show_decimal);
        lv_label_set_text(r->lbl_value, buf);   // было: lv_label_set_text_fmt(r->lbl_value, "%.1f", value);
      }

    if (S.save_in_progress && param_id == S.save_current_row &&
        r->state == ROW_VERIFYING) {
        if (fabsf(value - r->pending_value) < 0.05f) {
            r->state = ROW_OK;
            r->dirty = false;
            if (S.cb.on_param_saved) S.cb.on_param_saved(param_id, value);
        } else {
            r->state = ROW_ERROR;
        }
        update_row_status_ui(param_id);
        process_next_dirty_row();
    }
}


