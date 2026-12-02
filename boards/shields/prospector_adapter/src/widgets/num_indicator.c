// Num indicator: a small square, blue while the layer
// CONFIG_PROSPECTOR_NUM_INDICATOR_LAYER is active (held, or turned on by a
// num word). Plain rectangle like the push-to-talk square: no radius, no
// opacity, no animation, so LVGL allocates nothing when it redraws.
#include "num_indicator.h"

#include <zmk/display.h>
#include <zmk/event_manager.h>
#include <zmk/events/layer_state_changed.h>
#include <zmk/keymap.h>

#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#define NUM_SIZE 14

static sys_slist_t widgets = SYS_SLIST_STATIC_INIT(&widgets);

struct num_indicator_state {
    bool active;
};

static void num_indicator_set_active(lv_obj_t *obj, struct num_indicator_state state) {
    lv_obj_set_style_bg_color(obj, lv_color_hex(state.active ? 0x2080ff : 0x202020),
                              LV_PART_MAIN);
}

static void num_indicator_update_cb(struct num_indicator_state state) {
    struct zmk_widget_num_indicator *widget;
    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) {
        num_indicator_set_active(widget->obj, state);
    }
}

static struct num_indicator_state num_indicator_get_state(const zmk_event_t *eh) {
    return (struct num_indicator_state){
        .active = zmk_keymap_layer_active(CONFIG_PROSPECTOR_NUM_INDICATOR_LAYER)};
}

ZMK_DISPLAY_WIDGET_LISTENER(widget_num_indicator, struct num_indicator_state,
                            num_indicator_update_cb, num_indicator_get_state)
ZMK_SUBSCRIPTION(widget_num_indicator, zmk_layer_state_changed);

int zmk_widget_num_indicator_init(struct zmk_widget_num_indicator *widget, lv_obj_t *parent) {
    widget->obj = lv_obj_create(parent);
    lv_obj_remove_style_all(widget->obj);
    lv_obj_set_size(widget->obj, NUM_SIZE, NUM_SIZE);
    lv_obj_set_style_bg_opa(widget->obj, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_clear_flag(widget->obj, LV_OBJ_FLAG_SCROLLABLE);

    sys_slist_append(&widgets, &widget->node);

    widget_num_indicator_init();
    return 0;
}

lv_obj_t *zmk_widget_num_indicator_obj(struct zmk_widget_num_indicator *widget) {
    return widget->obj;
}
