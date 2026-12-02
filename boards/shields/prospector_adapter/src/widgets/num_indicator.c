// Num indicator: the text "123", blue while the layer
// CONFIG_PROSPECTOR_NUM_INDICATOR_LAYER is active (held, or turned on by a
// num word), dark grey otherwise, like the caps indicator below it.
#include "num_indicator.h"

#include <zmk/display.h>
#include <zmk/event_manager.h>
#include <zmk/events/layer_state_changed.h>
#include <zmk/keymap.h>

#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

LV_FONT_DECLARE(SF_Compact_Text_Medium_24);

static sys_slist_t widgets = SYS_SLIST_STATIC_INIT(&widgets);

struct num_indicator_state {
    bool active;
};

static void num_indicator_set_active(lv_obj_t *obj, struct num_indicator_state state) {
    lv_obj_set_style_text_color(obj, lv_color_hex(state.active ? 0x2080ff : 0x202020),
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
    widget->obj = lv_label_create(parent);
    lv_label_set_text(widget->obj, "123");
    lv_obj_set_style_text_font(widget->obj, &SF_Compact_Text_Medium_24, LV_PART_MAIN);
    lv_obj_set_style_text_color(widget->obj, lv_color_hex(0x202020), LV_PART_MAIN);

    sys_slist_append(&widgets, &widget->node);

    widget_num_indicator_init();
    return 0;
}

lv_obj_t *zmk_widget_num_indicator_obj(struct zmk_widget_num_indicator *widget) {
    return widget->obj;
}
