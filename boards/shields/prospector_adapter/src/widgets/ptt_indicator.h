#pragma once

#include <lvgl.h>
#include <zephyr/kernel.h>

struct zmk_widget_ptt_indicator {
    sys_snode_t node;
    lv_obj_t *obj;
};

int zmk_widget_ptt_indicator_init(struct zmk_widget_ptt_indicator *widget, lv_obj_t *parent);
lv_obj_t *zmk_widget_ptt_indicator_obj(struct zmk_widget_ptt_indicator *widget);
