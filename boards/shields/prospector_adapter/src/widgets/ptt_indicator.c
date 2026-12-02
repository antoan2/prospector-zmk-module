// Push-to-talk indicator: a red frame around the whole screen while F14 (the
// push-to-talk key) is held. Four plain rectangles, hidden when idle: no
// radius, no opacity, no animation, so LVGL allocates nothing when it redraws
// (see the battery bar fix), and a toggle only redraws the screen edges.
// Create it last so the frame stays above the other widgets.
#include "ptt_indicator.h"

#include <zmk/display.h>
#include <zmk/event_manager.h>
#include <zmk/events/keycode_state_changed.h>
#include <dt-bindings/zmk/hid_usage.h>
#include <dt-bindings/zmk/hid_usage_pages.h>

#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#define PTT_EDGE 4 // frame thickness, in pixels

static sys_slist_t widgets = SYS_SLIST_STATIC_INIT(&widgets);
static bool talking;

struct ptt_indicator_state {
    bool active;
};

static void ptt_indicator_set_active(struct zmk_widget_ptt_indicator *widget,
                                     struct ptt_indicator_state state) {
    for (int i = 0; i < ARRAY_SIZE(widget->edges); i++) {
        if (state.active) {
            lv_obj_clear_flag(widget->edges[i], LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(widget->edges[i], LV_OBJ_FLAG_HIDDEN);
        }
    }
}

static void ptt_indicator_update_cb(struct ptt_indicator_state state) {
    struct zmk_widget_ptt_indicator *widget;
    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) {
        ptt_indicator_set_active(widget, state);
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
    static const lv_align_t aligns[] = {LV_ALIGN_TOP_MID, LV_ALIGN_BOTTOM_MID, LV_ALIGN_LEFT_MID,
                                        LV_ALIGN_RIGHT_MID};
    for (int i = 0; i < ARRAY_SIZE(widget->edges); i++) {
        lv_obj_t *edge = lv_obj_create(parent);
        lv_obj_remove_style_all(edge);
        if (i < 2) {
            lv_obj_set_size(edge, lv_pct(100), PTT_EDGE);
        } else {
            lv_obj_set_size(edge, PTT_EDGE, lv_pct(100));
        }
        lv_obj_set_style_bg_color(edge, lv_color_hex(0xff2020), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(edge, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_clear_flag(edge, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(edge, LV_OBJ_FLAG_HIDDEN);
        lv_obj_align(edge, aligns[i], 0, 0);
        widget->edges[i] = edge;
    }
    widget->obj = widget->edges[0];

    sys_slist_append(&widgets, &widget->node);

    widget_ptt_indicator_init();
    return 0;
}

lv_obj_t *zmk_widget_ptt_indicator_obj(struct zmk_widget_ptt_indicator *widget) {
    return widget->obj;
}
