#include "battery_bar.h"

#include <zmk/display.h>
#include <zmk/battery.h>
#include <zmk/ble.h>
#include <zmk/events/battery_state_changed.h>
#include <zmk/events/split_central_status_changed.h>
#include <zmk/event_manager.h>

#include <fonts.h>
#include <source_colors.h>

#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

// From central_status_changed_observer.c.
bool psptr_peripheral_slot_connected(int index);

static sys_slist_t widgets = SYS_SLIST_STATIC_INIT(&widgets);

bool initialized = false;

// Simplified state structures for each event type
struct battery_update_state {
    uint8_t source;
    uint8_t level;
};

struct connection_update_state {
    uint8_t source;
    bool connected;
};

static void set_battery_bar_value(lv_obj_t *widget, struct battery_update_state state) {
    if (initialized && state.source < ZMK_SPLIT_BLE_PERIPHERAL_COUNT) {
        lv_obj_t *info_container = lv_obj_get_child(widget, state.source);
        lv_obj_t *bar = lv_obj_get_child(info_container, 0);
        lv_obj_t *num = lv_obj_get_child(info_container, 1);

        lv_bar_set_value(bar, state.level, LV_ANIM_ON);
        lv_label_set_text_fmt(num, "%d", state.level);

        if (state.level < 20) {
            lv_obj_set_style_bg_color(bar, lv_color_hex(0xD3900F), LV_PART_INDICATOR);
            lv_obj_set_style_bg_grad_color(bar, lv_color_hex(0xE8AC11), LV_PART_INDICATOR);
            lv_obj_set_style_bg_color(bar, lv_color_hex(0x6E4E07), LV_PART_MAIN);
            lv_obj_set_style_text_color(num, lv_color_hex(0xFFB802), 0);
        } else {
            // Same colour as this peripheral's fireworks; the gradient starts
            // from a darker shade of it.
            lv_color_t color = lv_color_white();
            if (state.source < ARRAY_SIZE(psptr_source_colors)) {
                color = lv_color_hex(psptr_source_colors[state.source]);
            }
            lv_obj_set_style_bg_color(bar, lv_color_mix(color, lv_color_black(), 140),
                                      LV_PART_INDICATOR);
            lv_obj_set_style_bg_grad_color(bar, color, LV_PART_INDICATOR);
            lv_obj_set_style_bg_color(bar, lv_color_hex(0x202020), LV_PART_MAIN);
            lv_obj_set_style_text_color(num, color, 0);
        }
    }
}

// Show slot `slot` as linked or not. No fade: a fading object has an opacity
// between 0 and 255, which LVGL renders through a layer buffer taken from its
// heap (several kB). When that heap runs out, lv_mem_buf_get() spins forever
// in LV_ASSERT_HANDLER and the display thread never returns. Opacity 0 or 255
// needs no layer and no allocation.
static void show_link(lv_obj_t *widget, int slot, bool connected) {
    lv_obj_t *info_container = lv_obj_get_child(widget, slot);
    lv_opa_t on = connected ? LV_OPA_COVER : LV_OPA_TRANSP;
    lv_opa_t off = connected ? LV_OPA_TRANSP : LV_OPA_COVER;

    lv_obj_set_style_opa(lv_obj_get_child(info_container, 0), on, 0);  // bar
    lv_obj_set_style_opa(lv_obj_get_child(info_container, 1), on, 0);  // num
    lv_obj_set_style_opa(lv_obj_get_child(info_container, 2), off, 0); // nc_bar
    lv_obj_set_style_opa(lv_obj_get_child(info_container, 3), off, 0); // nc_num
}

// The listener keeps only the last event, so two events raised before the
// display thread runs would lose one. Ignore the event content and redraw
// every slot from the observer's slot table (a plain memory read).
static void set_battery_bar_connected(lv_obj_t *widget, struct connection_update_state state) {
    ARG_UNUSED(state);
    if (!initialized) {
        return;
    }
    for (int i = 0; i < ZMK_SPLIT_BLE_PERIPHERAL_COUNT; i++) {
        show_link(widget, i, psptr_peripheral_slot_connected(i));
    }
}

// Battery event handling
void battery_bar_battery_update_cb(struct battery_update_state state) {
    LOG_DBG("Battery update: source=%d, level=%d", state.source, state.level);

    struct zmk_widget_battery_bar *widget;
    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) {
        set_battery_bar_value(widget->obj, state);
    }
}

static struct battery_update_state battery_bar_get_battery_state(const zmk_event_t *eh) {
    // The listener's init calls this with NULL: no event, no slot.
    if (eh == NULL) {
        return (struct battery_update_state){.source = UINT8_MAX};
    }
    const struct zmk_peripheral_battery_state_changed *bat_ev =
        as_zmk_peripheral_battery_state_changed(eh);

    LOG_DBG("Received battery event: source=%d, level=%d", bat_ev->source, bat_ev->state_of_charge);

    return (struct battery_update_state){
        .source = bat_ev->source,
        .level = bat_ev->state_of_charge,
    };
}

// Connection event handling
void battery_bar_connection_update_cb(struct connection_update_state state) {
    LOG_DBG("Connection update: source=%d, connected=%s", state.source, state.connected ? "true" : "false");

    struct zmk_widget_battery_bar *widget;
    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) {
        set_battery_bar_connected(widget->obj, state);
    }
}

static struct connection_update_state battery_bar_get_connection_state(const zmk_event_t *eh) {
    if (eh == NULL) {
        return (struct connection_update_state){.source = UINT8_MAX};
    }
    const struct zmk_split_central_status_changed *conn_ev =
        as_zmk_split_central_status_changed(eh);

    LOG_DBG("Received connection event: slot=%d, connected=%s", conn_ev->slot, conn_ev->connected ? "true" : "false");

    return (struct connection_update_state){
        .source = conn_ev->slot,
        .connected = conn_ev->connected,
    };
}

// Separate widget listeners for each event type
ZMK_DISPLAY_WIDGET_LISTENER(widget_battery_bar_battery, struct battery_update_state,
                            battery_bar_battery_update_cb, battery_bar_get_battery_state);
ZMK_SUBSCRIPTION(widget_battery_bar_battery, zmk_peripheral_battery_state_changed);

ZMK_DISPLAY_WIDGET_LISTENER(widget_battery_bar_connection, struct connection_update_state,
                            battery_bar_connection_update_cb, battery_bar_get_connection_state);
ZMK_SUBSCRIPTION(widget_battery_bar_connection, zmk_split_central_status_changed);

int zmk_widget_battery_bar_init(struct zmk_widget_battery_bar *widget, lv_obj_t *parent) {
    widget->obj = lv_obj_create(parent);
    lv_obj_set_width(widget->obj, lv_pct(100));
    // 2x2 grid, placed by hand (a flex-grow item ignores its width, so flex
    // wrap kept all four in one row). Peripheral i sits in column i % 2,
    // row i / 2: halves (0-1) on top, number above bar; pedals (2-3) below,
    // bar above number.
    // lv_obj_set_style_pad_all(widget->obj, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(widget->obj, 12, LV_PART_MAIN);
    // lv_obj_set_style_pad_top(widget->obj, 30, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(widget->obj, 16, LV_PART_MAIN);

    // lv_obj_add_flag(widget->obj, LV_OBJ_FLAG_OVERFLOW_VISIBLE);

    for (int i = 0; i < ZMK_SPLIT_BLE_PERIPHERAL_COUNT; i++) {
        lv_obj_t *info_container = lv_obj_create(widget->obj);
        bool bottom_row = i >= 2;
        lv_align_t bar_align = bottom_row ? LV_ALIGN_TOP_MID : LV_ALIGN_BOTTOM_MID;
        lv_align_t num_align = bottom_row ? LV_ALIGN_BOTTOM_MID : LV_ALIGN_TOP_MID;

        lv_obj_set_size(info_container, lv_pct(46), 36);
        lv_obj_align(info_container, (i % 2) ? LV_ALIGN_TOP_RIGHT : LV_ALIGN_TOP_LEFT, 0,
                     (i / 2) * 42);

        lv_obj_t *bar = lv_bar_create(info_container);
        lv_obj_set_size(bar, lv_pct(100), 4);
        lv_obj_align(bar, bar_align, 0, 0);
        lv_obj_set_style_bg_color(bar, lv_color_hex(0x202020), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(bar, 255, LV_PART_MAIN);
        lv_obj_set_style_radius(bar, 1, LV_PART_MAIN);
        lv_obj_set_style_bg_color(bar, lv_color_hex(0x909090), LV_PART_INDICATOR);
        lv_obj_set_style_bg_opa(bar, 255, LV_PART_INDICATOR);
        lv_obj_set_style_bg_grad_color(bar, lv_color_hex(0xf0f0f0), LV_PART_INDICATOR);
        lv_obj_set_style_bg_dither_mode(bar, LV_DITHER_ERR_DIFF, LV_PART_INDICATOR);
        lv_obj_set_style_bg_grad_dir(bar, LV_GRAD_DIR_HOR, LV_PART_INDICATOR);
        lv_obj_set_style_radius(bar, 1, LV_PART_INDICATOR);
        lv_obj_set_style_anim_time(bar, 250, 0);

        lv_bar_set_value(bar, 0, LV_ANIM_OFF);
        lv_obj_set_style_opa(bar, 0, LV_PART_MAIN);
        lv_obj_set_style_opa(bar, 255, LV_PART_INDICATOR);

        lv_obj_t *num = lv_label_create(info_container);
        lv_obj_set_style_text_font(num, &FoundryGridnikMedium_20, 0);
        lv_obj_set_style_text_color(num, lv_color_white(), 0);
        lv_obj_set_style_opa(num, 255, 0);
        lv_obj_align(num, num_align, 0, 0);
        lv_label_set_text(num, "N/A");

        lv_obj_set_style_opa(num, 0, 0);

        lv_obj_t *nc_bar = lv_obj_create(info_container);
        lv_obj_set_size(nc_bar, lv_pct(100), 4);
        lv_obj_align(nc_bar, bar_align, 0, 0);
        lv_obj_set_style_bg_color(nc_bar, lv_color_hex(0x9e2121), LV_PART_MAIN);
        lv_obj_set_style_radius(nc_bar, 1, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(nc_bar, 255, 0);

        lv_obj_t *nc_num = lv_label_create(info_container);
        lv_obj_set_style_text_color(nc_num, lv_color_hex(0xe63030), 0);
        lv_obj_align(nc_num, num_align, 0, 0);
        lv_label_set_text(nc_num, LV_SYMBOL_CLOSE);
        lv_obj_set_style_opa(nc_num, 255, 0);

        // Events raised before the display started were dropped: start from
        // the current link state, not from "disconnected".
        show_link(widget->obj, i, psptr_peripheral_slot_connected(i));
    }

    sys_slist_append(&widgets, &widget->node);

    widget_battery_bar_battery_init();
    widget_battery_bar_connection_init();
    initialized = true;

    return 0;
}

lv_obj_t *zmk_widget_battery_bar_obj(struct zmk_widget_battery_bar *widget) { return widget->obj; }