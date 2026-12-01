#include <lvgl.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/display.h>

#include "widgets/layer_roller.h"
#include "widgets/battery_bar.h"
#include "widgets/caps_word_indicator.h"
#include "widgets/num_lock_indicator.h"
#include "widgets/fireworks.h"

#include <fonts.h>
#include <sf_symbols.h>

#include <zmk/keymap.h>

#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

static struct zmk_widget_layer_roller layer_roller_widget;
static struct zmk_widget_battery_bar battery_bar_widget;
static struct zmk_widget_caps_word_indicator caps_word_indicator_widget;
#if IS_ENABLED(CONFIG_ZMK_HID_INDICATORS)
static struct zmk_widget_num_lock_indicator num_lock_indicator_widget;
#endif
#if IS_ENABLED(CONFIG_PROSPECTOR_FIREWORKS)
static struct zmk_widget_fireworks fireworks_widget;
#endif

lv_obj_t *zmk_display_status_screen() {
    lv_obj_t *screen;
    screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x000000), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(screen, 255, LV_PART_MAIN);

#ifdef CONFIG_DT_HAS_ZMK_BEHAVIOR_CAPS_WORD_ENABLED
    zmk_widget_caps_word_indicator_init(&caps_word_indicator_widget, screen);
    lv_obj_align(zmk_widget_caps_word_indicator_obj(&caps_word_indicator_widget), LV_ALIGN_RIGHT_MID, -10, 10);
#endif

#if IS_ENABLED(CONFIG_ZMK_HID_INDICATORS)
    // Above the caps word indicator, centered on it. Both stay right of the
    // layer roller (224 px wide), so a long layer name never runs under them.
    zmk_widget_num_lock_indicator_init(&num_lock_indicator_widget, screen);
    lv_obj_align(zmk_widget_num_lock_indicator_obj(&num_lock_indicator_widget), LV_ALIGN_RIGHT_MID, -22, -22);
#endif

    zmk_widget_battery_bar_init(&battery_bar_widget, screen);
    // lv_obj_set_width(zmk_widget_battery_bar_obj(&battery_bar_widget), lv_pct(100));
    lv_obj_set_size(zmk_widget_battery_bar_obj(&battery_bar_widget), lv_pct(100), 92);
    lv_obj_align(zmk_widget_battery_bar_obj(&battery_bar_widget), LV_ALIGN_BOTTOM_MID, 0, 0);

    zmk_widget_layer_roller_init(&layer_roller_widget, screen);
    lv_obj_set_size(zmk_widget_layer_roller_obj(&layer_roller_widget), 224, 140);
    lv_obj_align(zmk_widget_layer_roller_obj(&layer_roller_widget), LV_ALIGN_LEFT_MID, 0, -45);

#if IS_ENABLED(CONFIG_PROSPECTOR_FIREWORKS)
    // Top-right corner, 6 px clear of the roller (left) and of the num lock
    // indicator (below): see the note on FW_WIDTH in fireworks.c.
    if (zmk_widget_fireworks_init(&fireworks_widget, screen) == 0) {
        lv_obj_align(zmk_widget_fireworks_obj(&fireworks_widget), LV_ALIGN_TOP_RIGHT, 0, 0);
    }
#endif

    return screen;
}

