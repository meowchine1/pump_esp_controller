/*
 * tb_limits_screen.h
 *
 *  Created on: Jul 20, 2026
 *      Author: dimerm
 */

#ifndef TB_LIMITS_SCREEN_H
#define TB_LIMITS_SCREEN_H

#include "lvgl.h"

typedef struct {
    void (*on_back)(void);
    // вызывается один раз на изменённый параметр в рамках Save
    // (после подтверждения записи и совпадения read-back)
    void (*on_param_saved)(int param_id, float value);
} tb_limits_screen_callbacks_t;

void tb_limits_screen_create(const tb_limits_screen_callbacks_t *cb);
void tb_limits_screen_close(void);
void tb_limits_screen_set_status(const char *text);

// вызвать когда от устройства пришло значение параметра (в т.ч. при первичной
// загрузке экрана и в ходе верификации после Save)
void tb_limits_screen_on_device_value(int param_id, float value);

#endif
