/*#pragma once
#include <stdint.h>

// Создаем фиктивные типы в глобальном пространстве имен для компилятора
struct lv_font_glyph_dsc_t {
    uint32_t adv_w;
    int32_t ofs_x;
    int32_t ofs_y;
    uint16_t box_w;
    uint16_t box_h;
    uint8_t format;
    uint8_t req_raw_bitmap;
    const struct lv_font_t* resolved_font;
};

struct lv_draw_buf_t {
    const uint8_t* data;
};

struct lv_font_t {
    uint16_t line_height;
    uint16_t base_line;
    bool (*get_glyph_dsc)(const struct lv_font_t *, lv_font_glyph_dsc_t *, uint32_t, uint32_t);
    const void * (*get_glyph_bitmap)(const lv_font_glyph_dsc_t *, lv_draw_buf_t *);
};

#define LV_FONT_GLYPH_FORMAT_A1         1
#define LV_FONT_GLYPH_FORMAT_A1_ALIGNED 2
#define LV_FONT_GLYPH_FORMAT_A2         3
#define LV_FONT_GLYPH_FORMAT_A2_ALIGNED 33
#define LV_FONT_GLYPH_FORMAT_A4         4
#define LV_FONT_GLYPH_FORMAT_A4_ALIGNED 44
#define LV_FONT_GLYPH_FORMAT_A8         5
#define LV_FONT_GLYPH_FORMAT_IMAGE      6 
#define LV_FONT_GLYPH_FORMAT_NONE       0
*/