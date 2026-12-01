#pragma once

#include <lvgl.h>

struct zmk_widget_fireworks {
    lv_obj_t *obj;
};

// One instance only: the burst state is static.
int zmk_widget_fireworks_init(struct zmk_widget_fireworks *widget, lv_obj_t *parent);
lv_obj_t *zmk_widget_fireworks_obj(struct zmk_widget_fireworks *widget);
