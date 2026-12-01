#include "num_lock_indicator.h"

#include <zmk/display.h>
#include <zmk/events/hid_indicators_changed.h>
#include <zmk/event_manager.h>
#include <zmk/hid_indicators.h>

#include <fonts.h>

#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

// HID LED usage 0x01 (Num Lock) is bit 0 of the indicators; Caps Lock is bit 1.
#define NUM_LOCK_BIT BIT(0)

static sys_slist_t widgets = SYS_SLIST_STATIC_INIT(&widgets);

struct num_lock_indicator_state {
    bool active;
};

// Same colors as the caps word indicator. Only the text color changes: no
// opacity, no animation, no allocation.
static void num_lock_indicator_set_active(lv_obj_t *label, struct num_lock_indicator_state state) {
    lv_obj_set_style_text_color(label, lv_color_hex(state.active ? 0x00ffe5 : 0x202020),
                                LV_PART_MAIN);
}

static void num_lock_indicator_update_cb(struct num_lock_indicator_state state) {
    struct zmk_widget_num_lock_indicator *widget;
    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) {
        num_lock_indicator_set_active(widget->obj, state);
    }
}

// Reads the indicators of the current endpoint, so it also gives the right
// state at init (eh == NULL) and after an endpoint change.
static struct num_lock_indicator_state num_lock_indicator_get_state(const zmk_event_t *eh) {
    ARG_UNUSED(eh);
    return (struct num_lock_indicator_state){
        .active = (zmk_hid_indicators_get_current_profile() & NUM_LOCK_BIT) != 0,
    };
}

ZMK_DISPLAY_WIDGET_LISTENER(widget_num_lock_indicator, struct num_lock_indicator_state,
                            num_lock_indicator_update_cb, num_lock_indicator_get_state)
ZMK_SUBSCRIPTION(widget_num_lock_indicator, zmk_hid_indicators_changed);

int zmk_widget_num_lock_indicator_init(struct zmk_widget_num_lock_indicator *widget,
                                       lv_obj_t *parent) {
    widget->obj = lv_label_create(parent);

    lv_label_set_text(widget->obj, "1");
    lv_obj_set_style_text_font(widget->obj, &SF_Compact_Text_Bold_32, LV_PART_MAIN);
    lv_obj_set_style_text_align(widget->obj, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);

    sys_slist_append(&widgets, &widget->node);

    // Sets the color from the current state.
    widget_num_lock_indicator_init();
    return 0;
}

lv_obj_t *zmk_widget_num_lock_indicator_obj(struct zmk_widget_num_lock_indicator *widget) {
    return widget->obj;
}
