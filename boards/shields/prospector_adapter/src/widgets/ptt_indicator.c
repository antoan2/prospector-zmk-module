// Push-to-talk indicator: a small square, red while F14 (the push-to-talk
// key) is held. Plain rectangle: no radius, no opacity, no animation, so
// LVGL allocates nothing when it redraws (see the battery bar fix).
#include "ptt_indicator.h"

#include <zmk/display.h>
#include <zmk/event_manager.h>
#include <zmk/events/keycode_state_changed.h>
#include <dt-bindings/zmk/hid_usage.h>
#include <dt-bindings/zmk/hid_usage_pages.h>

#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#define PTT_SIZE 14

static sys_slist_t widgets = SYS_SLIST_STATIC_INIT(&widgets);
static bool talking;

struct ptt_indicator_state {
    bool active;
};

static void ptt_indicator_set_active(lv_obj_t *obj, struct ptt_indicator_state state) {
    lv_obj_set_style_bg_color(obj, lv_color_hex(state.active ? 0xff2020 : 0x202020),
                              LV_PART_MAIN);
}

static void ptt_indicator_update_cb(struct ptt_indicator_state state) {
    struct zmk_widget_ptt_indicator *widget;
    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) {
        ptt_indicator_set_active(widget->obj, state);
    }
}

static struct ptt_indicator_state ptt_indicator_get_state(const zmk_event_t *eh) {
    const struct zmk_keycode_state_changed *ev =
        eh != NULL ? as_zmk_keycode_state_changed(eh) : NULL;
    if (ev != NULL && ev->usage_page == HID_USAGE_KEY &&
        ev->keycode == HID_USAGE_KEY_KEYBOARD_F14) {
        talking = ev->state;
    }
    return (struct ptt_indicator_state){.active = talking};
}

ZMK_DISPLAY_WIDGET_LISTENER(widget_ptt_indicator, struct ptt_indicator_state,
                            ptt_indicator_update_cb, ptt_indicator_get_state)
ZMK_SUBSCRIPTION(widget_ptt_indicator, zmk_keycode_state_changed);

int zmk_widget_ptt_indicator_init(struct zmk_widget_ptt_indicator *widget, lv_obj_t *parent) {
    widget->obj = lv_obj_create(parent);
    lv_obj_remove_style_all(widget->obj);
    lv_obj_set_size(widget->obj, PTT_SIZE, PTT_SIZE);
    lv_obj_set_style_bg_opa(widget->obj, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_clear_flag(widget->obj, LV_OBJ_FLAG_SCROLLABLE);

    sys_slist_append(&widgets, &widget->node);

    widget_ptt_indicator_init();
    return 0;
}

lv_obj_t *zmk_widget_ptt_indicator_obj(struct zmk_widget_ptt_indicator *widget) {
    return widget->obj;
}
