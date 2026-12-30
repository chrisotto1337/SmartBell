/*
 * Browser simulator: implements the HAL with functions the web page provides,
 * and drives LVGL. Built as WebAssembly by sim/sim.mk.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lvgl.h"
#include "sb_core.h"
#include "sb_hal.h"
#include "sb_ui.h"

#define WIDTH 466
#define HEIGHT 466

#define IMPORT(name) __attribute__((import_module("env"), import_name(#name)))
#define EXPORT(name) __attribute__((export_name(#name)))

IMPORT(js_millis) double js_millis(void);
IMPORT(js_local_time) int js_local_time(int *out7);
IMPORT(js_time_zone) void js_time_zone(const char *rule);
IMPORT(js_random) void js_random(uint8_t *buf, size_t len);
IMPORT(js_audio_start) void js_audio_start(const char *sound);
IMPORT(js_audio_stop) void js_audio_stop(void);
IMPORT(js_storage_read) int js_storage_read(const char *key, char *buf, size_t len);
IMPORT(js_storage_write) void js_storage_write(const char *key, const char *value);
IMPORT(js_storage_erase) void js_storage_erase(const char *key);
IMPORT(js_net_send) void js_net_send(const char *json);
IMPORT(js_locale) int js_locale(void);
IMPORT(js_log) void js_log(const char *message);
IMPORT(js_brightness) void js_brightness(int percent);
IMPORT(js_battery) int js_battery(void); /* percent, +1000 while charging, -1 without battery */
IMPORT(js_voice_start) int js_voice_start(void);
IMPORT(js_voice_stop) void js_voice_stop(uint32_t id, const char *device_id, const char *secret, const char *local_time, int locale);
IMPORT(js_voice_cancel) void js_voice_cancel(void);
IMPORT(js_flush) void js_flush(int x1, int y1, int x2, int y2, const uint32_t *fb, int stride);

/* ---- HAL */

uint64_t sb_hal_millis(void) { return (uint64_t)js_millis(); }

bool sb_hal_local_time(sb_time_t *out) {
    int t[7];
    if (!js_local_time(t)) return false;
    *out = (sb_time_t){t[0], t[1], t[2], t[3], t[4], t[5], t[6]};
    return true;
}

void sb_hal_time_zone(const char *rule) { js_time_zone(rule); }
void sb_hal_random(uint8_t *buf, size_t len) { js_random(buf, len); }
void sb_hal_audio_start(const char *sound) { js_audio_start(sound); }
void sb_hal_audio_stop(void) { js_audio_stop(); }
bool sb_hal_storage_read(const char *key, char *buf, size_t len) { return js_storage_read(key, buf, len) != 0; }
bool sb_hal_storage_write(const char *key, const char *value) {
    js_storage_write(key, value);
    return true;
}
void sb_hal_storage_erase(const char *key) { js_storage_erase(key); }
void sb_hal_net_send(const char *json) { js_net_send(json); }
sb_locale_t sb_hal_default_locale(void) { return js_locale() == 1 ? SB_LOCALE_EN : SB_LOCALE_DE; }
void sb_hal_log(const char *message) { js_log(message); }
void sb_hal_display_brightness(int percent) { js_brightness(percent); }
IMPORT(js_button) int js_button(void);
IMPORT(js_power_off) void js_power_off(void);
sb_button_t sb_hal_power_button(void) { return (sb_button_t)js_button(); }
bool sb_hal_power_off(void) {
    js_power_off();
    return true;
}

/* ?battery=70 means on battery; without it, or with &charging, the simulator is on a cable. */
bool sb_hal_on_power(void) {
    const int b = js_battery();
    return b < 0 || b >= 1000;
}
/* The browser's connection is not a radio: the simulator stays online. */
void sb_hal_wifi_power(bool on) { (void)on; }

bool sb_hal_memory(int *internal_kb, int *psram_kb) {
    (void)internal_kb;
    (void)psram_kb;
    return false; /* the browser does not say */
}

bool sb_hal_battery(int *percent, bool *charging) {
    const int b = js_battery();
    if (b < 0) return false;
    *charging = b >= 1000;
    *percent = b % 1000;
    return true;
}
bool sb_hal_voice_start(void) { return js_voice_start() != 0; }
void sb_hal_voice_stop(const sb_voice_request_t *r) {
    js_voice_stop(r->id, r->device_id, r->secret, r->local_time, r->locale == SB_LOCALE_EN ? 1 : 0);
}
void sb_hal_voice_cancel(void) { js_voice_cancel(); }

/* Plugins are native code for the clock's chip; the simulator cannot run them. */
void sb_hal_plugins_sync(const sb_plugin_ref_t *refs, int count) {
    (void)refs;
    (void)count;
}
bool sb_hal_plugin_load(const sb_plugin_ref_t *ref, const struct sb_plugin_api *api, char *err, size_t len) {
    (void)ref;
    (void)api;
    snprintf(err, len, "plugins run only on a real clock");
    return false;
}
void sb_hal_plugin_unload(const char *name) { (void)name; }
/* The simulator is updated with the website, not over the air. */
void sb_hal_ota_start(const char *url) { (void)url; }

const char *sb_hal_capabilities_json(void) {
    return "{\"board\":\"simulator\",\"arch\":\"wasm32\",\"display\":{\"shape\":\"round\",\"width\":466,"
           "\"height\":466},\"touch\":true,\"audioOut\":true,\"mic\":false,\"imu\":false,\"rtc\":false,"
           "\"battery\":false,\"psramMB\":0,\"plugins\":false,\"timeZone\":true,\"appLimit\":true}";
}

/* ---- Display and touch */

static uint32_t framebuffer[WIDTH * HEIGHT];

/* Touch events are queued, so a quick tap (press and release between two
 * LVGL reads) is not lost. */
#define POINTER_QUEUE 32
typedef struct {
    int32_t x, y;
    bool pressed;
} pointer_event_t;
static pointer_event_t queue[POINTER_QUEUE];
static int queue_head, queue_len;
static pointer_event_t pointer;

static void flush(lv_display_t *display, const lv_area_t *area, uint8_t *px) {
    (void)px;
    js_flush(area->x1, area->y1, area->x2, area->y2, framebuffer, WIDTH);
    lv_display_flush_ready(display);
}

static void read_pointer(lv_indev_t *indev, lv_indev_data_t *data) {
    (void)indev;
    if (queue_len > 0) {
        pointer = queue[queue_head];
        queue_head = (queue_head + 1) % POINTER_QUEUE;
        queue_len--;
    }
    data->continue_reading = queue_len > 0;
    data->point.x = pointer.x;
    data->point.y = pointer.y;
    data->state = pointer.pressed && sb_core_touch() ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static uint32_t tick(void) { return (uint32_t)js_millis(); }

/* ---- Exports for the web page */

EXPORT(sim_init) void sim_init(void) {
    lv_init();
    lv_tick_set_cb(tick);
    lv_display_t *display = lv_display_create(WIDTH, HEIGHT);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_XRGB8888);
    lv_display_set_buffers(display, framebuffer, NULL, sizeof(framebuffer), LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(display, flush);
    lv_indev_t *touch = lv_indev_create();
    lv_indev_set_type(touch, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(touch, read_pointer);

    sb_core_init();
    sb_ui_init();
    sb_ui_render(sb_core_view());
}

EXPORT(sim_tick) void sim_tick(void) {
    sb_core_tick();
    sb_ui_render(sb_core_view());
    lv_timer_handler();
}

EXPORT(sim_pointer) void sim_pointer(int x, int y, int pressed) {
    const pointer_event_t event = {x, y, pressed != 0};
    if (queue_len == POINTER_QUEUE) { /* full: drop the oldest */
        queue_head = (queue_head + 1) % POINTER_QUEUE;
        queue_len--;
    }
    queue[(queue_head + queue_len) % POINTER_QUEUE] = event;
    queue_len++;
}

EXPORT(sim_net_state) void sim_net_state(int connected) { sb_core_net_state(connected != 0); }
EXPORT(sim_dismiss) void sim_dismiss(void) { sb_core_dismiss(); }
EXPORT(sim_preview_app) void sim_preview_app(const char *code) { sb_core_preview_app(code); }
EXPORT(sim_close_app) void sim_close_app(void) { sb_core_close_app(); }
EXPORT(sim_net_message) void sim_net_message(const char *json) { sb_core_net_message(json); }
EXPORT(sim_voice_result) void sim_voice_result(uint32_t id, int ok, const char *heard, const char *reply) {
    sb_core_voice_result(id, ok != 0, heard, reply);
}
EXPORT(sim_device_id) const char *sim_device_id(void) { return sb_core_device_id(); }
EXPORT(sim_alloc) void *sim_alloc(size_t size) { return malloc(size); }
EXPORT(sim_free) void sim_free(void *ptr) { free(ptr); }
