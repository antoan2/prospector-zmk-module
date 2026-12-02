#include "fireworks.h"

#include <string.h>

#include <zephyr/kernel.h>

#include <zmk/display.h>
#include <zmk/events/position_state_changed.h>
#include <zmk/event_manager.h>

// A burst of small sparkles for every key press: each particle is a 3 px
// cross with a brighter centre pixel, and flickers at random from frame to
// frame (twinkle).
//
// Memory: one LVGL object and one LVGL timer, both created at init. Nothing is
// allocated afterwards. The particles are not objects: the draw callback
// computes their place from the age of the burst and fills plain rectangles.
// No opacity, no fade, no transform, no radius: none of these fills needs a
// layer buffer or a mask buffer from the LVGL heap.
//
// Threads: the key listener only stores one byte under a spinlock and submits
// a work item. All LVGL calls run on the display work queue. The timer runs
// only while a burst is alive.

// Keep 6 px free between this area and any other widget: LVGL 8.3 grows every
// invalidated area by 5 px (lv_obj_get_transformed_area), and each frame
// redraws all widgets that the grown area touches. Touching the layer roller
// redraws it 25 times per second: its fade masks take buffers from the LVGL
// heap and its text layout keeps the display thread busy.
#define FW_WIDTH 50
#define FW_HEIGHT 74
#define FW_PERIOD_MS 40    // 25 frames per second
#define FW_DURATION_MS 500 // life of a burst
#define FW_RADIUS 20       // farthest reach of a particle, in pixels
#define FW_DROP 6          // fall at the end of life, in pixels
#define FW_SIZE 3          // side of a particle (a cross), in pixels
#define FW_MARGIN (FW_RADIUS + FW_SIZE)
#define FW_QUEUE_LEN 8

#define FW_PARTICLES CONFIG_PROSPECTOR_FIREWORKS_PARTICLES
#define FW_MAX_BURSTS CONFIG_PROSPECTOR_FIREWORKS_MAX_BURSTS

BUILD_ASSERT(FW_WIDTH >= 2 * FW_MARGIN + 2 && FW_HEIGHT >= 2 * FW_MARGIN + FW_DROP + 4,
             "the fireworks area is too small for one burst");

struct burst {
    uint32_t start; // uptime in ms
    uint16_t seed;
    uint8_t x; // origin, relative to the widget
    uint8_t y;
    uint8_t source;
    bool active;
};

static struct burst bursts[FW_MAX_BURSTS];
static lv_obj_t *fw_obj;
static lv_timer_t *fw_timer;
static uint32_t rng = 0x2545F491;

// Key presses waiting for the display thread: the source of each press.
static struct k_spinlock queue_lock;
static uint8_t queue[FW_QUEUE_LEN];
static uint8_t queue_count;
static bool ready;

// Peripheral order: left half, right half, left pedals, right pedals.
static const uint32_t source_colors[] = {0x00ffe5, 0xff4fd8, 0xffd21f, 0x7dff4f};

// cos(2 * pi * k / 32) * 127, first quarter.
static const int8_t cos_q[] = {127, 125, 117, 106, 90, 71, 49, 25, 0};

static int cos32(unsigned int k) {
    k &= 31;
    if (k > 16) {
        k = 32 - k;
    }
    return k > 8 ? -cos_q[16 - k] : cos_q[k];
}

static uint32_t next_random(void) {
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
}

static void invalidate_burst(const struct burst *b) {
    lv_area_t area;
    lv_obj_get_coords(fw_obj, &area);
    lv_coord_t x = area.x1 + b->x;
    lv_coord_t y = area.y1 + b->y;
    area.x1 = x - FW_MARGIN;
    area.x2 = x + FW_MARGIN;
    area.y1 = y - FW_MARGIN;
    area.y2 = y + FW_MARGIN + FW_DROP;
    lv_obj_invalidate_area(fw_obj, &area);
}

static void spawn_burst(uint8_t source, uint32_t now) {
    // Take a free slot, or else replace the oldest burst.
    struct burst *b = &bursts[0];
    for (int i = 0; i < FW_MAX_BURSTS; i++) {
        if (!bursts[i].active) {
            b = &bursts[i];
            break;
        }
        if ((now - bursts[i].start) > (now - b->start)) {
            b = &bursts[i];
        }
    }
    if (b->active) {
        invalidate_burst(b);
    }

    // The area mirrors the battery grid: halves on top, pedals below, left
    // devices on the left. A local key (no peripheral) lands anywhere.
    uint32_t r = next_random() ^ now;
    rng ^= now;
    if (rng == 0) {
        rng = 0x2545F491;
    }
    lv_coord_t free_w = FW_WIDTH - 2 * FW_MARGIN;
    lv_coord_t free_h = FW_HEIGHT - 2 * FW_MARGIN - FW_DROP;
    lv_coord_t x = r % free_w;
    lv_coord_t y = (r >> 8) % free_h;
    if (source < ARRAY_SIZE(source_colors)) {
        x = (source % 2) * (free_w / 2) + x / 2;
        y = (source / 2) * (free_h / 2) + y / 2;
    }

    b->start = now;
    b->seed = r >> 16;
    b->x = FW_MARGIN + x;
    b->y = FW_MARGIN + y;
    b->source = source;
    b->active = true;
    invalidate_burst(b);
}

static void draw_burst(lv_draw_ctx_t *draw_ctx, const lv_area_t *coords, const struct burst *b,
                       uint32_t now) {
    uint32_t age = now - b->start;
    if (age >= FW_DURATION_MS) {
        return;
    }

    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc); // plain opaque fill: no radius, border or shadow
    lv_area_t a;
    lv_coord_t ox = coords->x1 + b->x;
    lv_coord_t oy = coords->y1 + b->y;

    int t = (age * 256) / FW_DURATION_MS; // 0..255
    int ease = 256 - (((256 - t) * (256 - t)) >> 8); // fast start, slow end
    int drop = (FW_DROP * t * t) >> 16;
    uint32_t color = b->source < ARRAY_SIZE(source_colors) ? source_colors[b->source] : 0xffffff;
    lv_color_t arm = lv_color_hex(color);
    lv_color_t core = lv_color_mix(lv_color_white(), arm, 110); // brighter centre
    unsigned int frame = age / FW_PERIOD_MS;

    for (int i = 0; i < FW_PARTICLES; i++) {
        unsigned int angle = b->seed + (i * 32) / FW_PARTICLES;
        // Each particle reaches 75 % to 100 % of the radius.
        int reach = 192 + (((b->seed >> 5) + i * 37) & 63);
        int dist = (FW_RADIUS * reach * ease) >> 16;
        lv_coord_t cx = ox + (dist * cos32(angle)) / 128 + 1;
        lv_coord_t cy = oy + (dist * cos32(angle + 24)) / 128 + drop + 1; // cos(a - 90 deg) = sin(a)

        // Twinkle: a hash of (burst, particle, frame) picks the look of this
        // frame. Arms drop out more often, and the whole particle sometimes
        // blinks off, as the burst ages.
        uint32_t h = (b->seed ^ (i * 0x9E37u) ^ (frame * 0x85EBu)) * 0x2C1B3C6Du;
        h ^= h >> 15;
        unsigned int roll = h & 255;
        if (t > 96 && roll < (unsigned int)(t - 96) / 3) {
            continue; // off this frame
        }
        if (roll >= 32 + t / 2) {
            dsc.bg_color = arm; // full cross: horizontal then vertical bar
            a.x1 = cx - 1;
            a.x2 = cx + 1;
            a.y1 = a.y2 = cy;
            lv_draw_rect(draw_ctx, &dsc, &a);
            a.x1 = a.x2 = cx;
            a.y1 = cy - 1;
            a.y2 = cy + 1;
            lv_draw_rect(draw_ctx, &dsc, &a);
        }
        dsc.bg_color = core;
        a.x1 = a.x2 = cx;
        a.y1 = a.y2 = cy;
        lv_draw_rect(draw_ctx, &dsc, &a);
    }

    // White flash at the origin for the first frames.
    if (t < 40) {
        dsc.bg_color = lv_color_white();
        a.x1 = ox - 2;
        a.y1 = oy - 2;
        a.x2 = ox + 2;
        a.y2 = oy + 2;
        lv_draw_rect(draw_ctx, &dsc, &a);
    }
}

static void fireworks_draw_cb(lv_event_t *e) {
    lv_draw_ctx_t *draw_ctx = lv_event_get_draw_ctx(e);
    lv_area_t coords;
    lv_obj_get_coords(lv_event_get_target(e), &coords);
    uint32_t now = k_uptime_get_32();

    for (int i = 0; i < FW_MAX_BURSTS; i++) {
        if (bursts[i].active) {
            draw_burst(draw_ctx, &coords, &bursts[i], now);
        }
    }
}

// One frame: redraw the live bursts, retire the old ones. Pauses itself when
// nothing is left, so an idle keyboard costs nothing.
static void fireworks_frame_cb(lv_timer_t *timer) {
    uint32_t now = k_uptime_get_32();
    bool any = false;

    for (int i = 0; i < FW_MAX_BURSTS; i++) {
        struct burst *b = &bursts[i];
        if (!b->active) {
            continue;
        }
        invalidate_burst(b);
        if ((now - b->start) >= FW_DURATION_MS) {
            b->active = false;
        } else {
            any = true;
        }
    }
    if (!any) {
        lv_timer_pause(timer);
    }
}

// Display thread: turn the queued key presses into bursts.
static void fireworks_work_cb(struct k_work *work) {
    uint8_t sources[FW_QUEUE_LEN];
    uint8_t count;

    k_spinlock_key_t key = k_spin_lock(&queue_lock);
    count = queue_count;
    memcpy(sources, queue, count);
    queue_count = 0;
    k_spin_unlock(&queue_lock, key);

    if (count == 0 || fw_obj == NULL) {
        return;
    }
    uint32_t now = k_uptime_get_32();
    for (int i = 0; i < count; i++) {
        spawn_burst(sources[i], now);
    }
    lv_timer_resume(fw_timer);
}

static K_WORK_DEFINE(fireworks_work, fireworks_work_cb);

// Key path: no LVGL call, no wait. Presses beyond the queue length are dropped.
static int prospector_fireworks_cb(const zmk_event_t *eh) {
    const struct zmk_position_state_changed *ev = as_zmk_position_state_changed(eh);
    if (ev == NULL || !ev->state || !ready) {
        return ZMK_EV_EVENT_BUBBLE;
    }

    k_spinlock_key_t key = k_spin_lock(&queue_lock);
    if (queue_count < FW_QUEUE_LEN) {
        queue[queue_count++] = ev->source;
    }
    k_spin_unlock(&queue_lock, key);

    k_work_submit_to_queue(zmk_display_work_q(), &fireworks_work);
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(prospector_fireworks, prospector_fireworks_cb);
ZMK_SUBSCRIPTION(prospector_fireworks, zmk_position_state_changed);

int zmk_widget_fireworks_init(struct zmk_widget_fireworks *widget, lv_obj_t *parent) {
    widget->obj = lv_obj_create(parent);
    fw_timer = lv_timer_create(fireworks_frame_cb, FW_PERIOD_MS, NULL);
    if (widget->obj == NULL || fw_timer == NULL) {
        return -ENOMEM; // stays off: `ready` is never set
    }
    lv_timer_pause(fw_timer);

    // No background, border, padding or scrollbar: the object draws only the
    // particles.
    lv_obj_remove_style_all(widget->obj);
    lv_obj_clear_flag(widget->obj, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(widget->obj, FW_WIDTH, FW_HEIGHT);
    lv_obj_add_event_cb(widget->obj, fireworks_draw_cb, LV_EVENT_DRAW_MAIN, NULL);

    fw_obj = widget->obj;
    ready = true;
    return 0;
}

lv_obj_t *zmk_widget_fireworks_obj(struct zmk_widget_fireworks *widget) { return widget->obj; }
