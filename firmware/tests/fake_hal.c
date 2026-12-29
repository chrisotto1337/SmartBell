/* A fake board for host tests: controllable clock, in-memory storage, recorded messages. */
#include "fake_hal.h"

#include <stdio.h>
#include <string.h>

fake_hal_t FAKE;

void fake_reset(void) { memset(&FAKE, 0, sizeof(FAKE)); FAKE.time_known = true; FAKE.wifi.active = -1; FAKE_DRAWN[0] = 0; }

void fake_set_time(int y, int mo, int d, int wday, int h, int mi, int s) {
    FAKE.now = (sb_time_t){y, mo, d, wday, h, mi, s};
}

void fake_advance_ms(uint64_t ms) {
    FAKE.millis += ms;
    int total = FAKE.now.hour * 3600 + FAKE.now.minute * 60 + FAKE.now.second + (int)(ms / 1000);
    while (total >= 86400) { /* same month is enough for these tests */
        total -= 86400;
        FAKE.now.day++;
        FAKE.now.wday = FAKE.now.wday % 7 + 1;
    }
    FAKE.now.hour = total / 3600;
    FAKE.now.minute = (total / 60) % 60;
    FAKE.now.second = total % 60;
}

const char *fake_last_sent(void) { return FAKE.sent_count ? FAKE.sent[(FAKE.sent_count - 1) % FAKE_MAX_SENT] : ""; }

uint64_t sb_hal_millis(void) { return FAKE.millis; }
bool sb_hal_local_time(sb_time_t *out) { *out = FAKE.now; return FAKE.time_known; }
void sb_hal_time_zone(const char *rule) { snprintf(FAKE.time_zone, sizeof(FAKE.time_zone), "%s", rule); FAKE.time_zone_calls++; }
void sb_hal_random(uint8_t *buf, size_t len) { for (size_t i = 0; i < len; i++) buf[i] = (uint8_t)(i * 37 + 11 + FAKE.random_seed); }
void sb_hal_audio_start(const char *sound) { FAKE.audio_on = true; snprintf(FAKE.sound, sizeof(FAKE.sound), "%s", sound); }
void sb_hal_audio_stop(void) { FAKE.audio_on = false; }

static int find_key(const char *key) {
    for (int i = 0; i < FAKE_MAX_KEYS; i++) if (FAKE.keys[i][0] && strcmp(FAKE.keys[i], key) == 0) return i;
    return -1;
}
bool sb_hal_storage_read(const char *key, char *buf, size_t len) {
    int i = find_key(key);
    if (i < 0) return false;
    snprintf(buf, len, "%s", FAKE.values[i]);
    return true;
}
bool sb_hal_storage_write(const char *key, const char *value) {
    int i = find_key(key);
    for (int j = 0; i < 0 && j < FAKE_MAX_KEYS; j++) if (!FAKE.keys[j][0]) i = j;
    snprintf(FAKE.keys[i], sizeof(FAKE.keys[i]), "%s", key);
    snprintf(FAKE.values[i], sizeof(FAKE.values[i]), "%s", value);
    return true;
}
void sb_hal_storage_erase(const char *key) { int i = find_key(key); if (i >= 0) FAKE.keys[i][0] = '\0'; }
void sb_hal_net_send(const char *json) { snprintf(FAKE.sent[FAKE.sent_count++ % FAKE_MAX_SENT], 1024, "%s", json); }
sb_locale_t sb_hal_default_locale(void) { return SB_LOCALE_DE; }
const char *sb_hal_capabilities_json(void) { return "{\"board\":\"host-test\"}"; }
void sb_hal_log(const char *message) { (void)message; }
void sb_hal_display_brightness(int percent) { FAKE.brightness = percent; FAKE.brightness_calls++; }
bool sb_hal_battery(int *percent, bool *charging) {
    if (!FAKE.has_battery) return false;
    *percent = FAKE.battery;
    *charging = FAKE.charging;
    return true;
}
bool sb_hal_voice_start(void) {
    if (FAKE.no_mic) return false;
    FAKE.voice_starts++;
    FAKE.recording = true;
    return true;
}
void sb_hal_voice_stop(const sb_voice_request_t *request) {
    FAKE.voice_stops++;
    FAKE.recording = false;
    FAKE.last_voice = *request;
    snprintf(FAKE.last_voice_device, sizeof(FAKE.last_voice_device), "%s", request->device_id);
}
void sb_hal_voice_cancel(void) {
    FAKE.voice_cancels++;
    FAKE.recording = false;
}
void sb_hal_plugins_sync(const sb_plugin_ref_t *refs, int count) { (void)refs; FAKE.plugin_syncs++; FAKE.synced_count = count; }
bool sb_hal_plugin_load(const sb_plugin_ref_t *ref, const sb_plugin_api_t *api, char *err, size_t len) {
    for (int i = 0; i < 4; i++) {
        if (FAKE.plugin_files[i].name && strcmp(FAKE.plugin_files[i].name, ref->name) == 0) {
            FAKE.plugin_loads++;
            FAKE.plugin_files[i].entry(api);
            return true;
        }
    }
    snprintf(err, len, "not downloaded yet");
    return false;
}
void sb_hal_plugin_unload(const char *name) { (void)name; FAKE.plugin_unloads++; }
bool sb_hal_on_power(void) { return !FAKE.on_battery; }
void sb_hal_wifi_power(bool on) {
    FAKE.wifi_off = !on;
    FAKE.wifi_switches++;
}
sb_button_t sb_hal_power_button(void) {
    const sb_button_t b = FAKE.button;
    FAKE.button = SB_BUTTON_NONE;
    return b;
}
bool sb_hal_power_off(void) {
    FAKE.powered_off = true;
    return true;
}
bool sb_hal_memory(int *internal_kb, int *psram_kb) {
    *internal_kb = 120;
    *psram_kb = 7900;
    return true;
}
static int wifi_find(const char *name) {
    for (int i = 0; i < FAKE.wifi.count; i++) if (strcmp(FAKE.wifi.names[i], name) == 0) return i;
    return -1;
}
void sb_hal_wifi_list(sb_wifi_list_t *out) { *out = FAKE.wifi; }
bool sb_hal_wifi_save(const char *name, const char *password) {
    int i = wifi_find(name);
    if (i < 0) {
        if (FAKE.wifi.count >= SB_MAX_WIFI) return false;
        i = FAKE.wifi.count++;
        snprintf(FAKE.wifi.names[i], SB_WIFI_NAME_LEN, "%s", name);
    }
    snprintf(FAKE.wifi_pass[i], SB_WIFI_PASS_LEN, "%s", password);
    return true;
}
bool sb_hal_wifi_remove(const char *name) {
    const int i = wifi_find(name);
    if (i < 0) return false;
    if (FAKE.wifi.active == i) { FAKE.wifi.active = -1; FAKE.wifi.link = SB_WIFI_OFF; }
    else if (FAKE.wifi.active > i) FAKE.wifi.active--;
    for (int j = i; j < FAKE.wifi.count - 1; j++) {
        memcpy(FAKE.wifi.names[j], FAKE.wifi.names[j + 1], SB_WIFI_NAME_LEN);
        memcpy(FAKE.wifi_pass[j], FAKE.wifi_pass[j + 1], SB_WIFI_PASS_LEN);
    }
    FAKE.wifi.count--;
    return true;
}
bool sb_hal_wifi_use(const char *name) {
    const int i = wifi_find(name);
    if (i < 0) return false;
    FAKE.wifi.active = i;
    FAKE.wifi.link = SB_WIFI_CONNECTING;
    return true;
}
void sb_hal_wifi_scan(void) { FAKE.scanning = true; FAKE.wifi_scans++; }
int sb_hal_wifi_scan_results(sb_wifi_net_t *out, int max) {
    if (FAKE.scanning) return -1;
    const int n = FAKE.net_count < max ? FAKE.net_count : max;
    memcpy(out, FAKE.nets, sizeof(sb_wifi_net_t) * (size_t)n);
    return n;
}
bool sb_hal_wifi_phone_start(sb_locale_t locale, char name[SB_WIFI_NAME_LEN], char code[SB_PHONE_CODE_LEN]) {
    (void)locale;
    if (FAKE.phone_fails) return false;
    FAKE.phone_on = true;
    FAKE.phone_state = SB_PHONE_WAITING;
    snprintf(name, SB_WIFI_NAME_LEN, "SmartBell-4F2A");
    snprintf(code, SB_PHONE_CODE_LEN, "58391472");
    return true;
}
void sb_hal_wifi_phone_stop(void) { FAKE.phone_on = false; }
sb_phone_t sb_hal_wifi_phone_poll(char saved[SB_WIFI_NAME_LEN]) {
    if (FAKE.phone_state == SB_PHONE_SAVED) snprintf(saved, SB_WIFI_NAME_LEN, "%s", FAKE.phone_saved);
    return FAKE.phone_on ? FAKE.phone_state : SB_PHONE_OFF;
}
void sb_hal_ota_start(const char *url) { snprintf(FAKE.ota_url, sizeof(FAKE.ota_url), "%s", url); }

char FAKE_DRAWN[8192];
static void d_add(const char *s) { strncat(FAKE_DRAWN, s, sizeof(FAKE_DRAWN) - strlen(FAKE_DRAWN) - 1); }
static void d_begin(void) {}
static void d_end(void) {}
static void d_clear(uint32_t c) { char b[32]; snprintf(b, sizeof b, "clear(%06x);", (unsigned)c); d_add(b); }
static void d_text(const char *t, int x, int y, sb_text_size_t s, uint32_t c, sb_align_t a) {
    char b[300]; snprintf(b, sizeof b, "text(%s,%d,%d,%d,%06x,%d);", t, x, y, (int)s, (unsigned)c, (int)a); d_add(b);
}
static void d_circle(int x, int y, int r, uint32_t c, bool f) { char b[64]; snprintf(b, sizeof b, "circle(%d,%d,%d,%06x,%d);", x, y, r, (unsigned)c, f); d_add(b); }
static void d_rect(int x, int y, int w, int h, uint32_t c, int r) { char b[64]; snprintf(b, sizeof b, "rect(%d,%d,%d,%d,%06x,%d);", x, y, w, h, (unsigned)c, r); d_add(b); }
static void d_line(int x1, int y1, int x2, int y2, uint32_t c, int w) { char b[64]; snprintf(b, sizeof b, "line(%d,%d,%d,%d,%06x,%d);", x1, y1, x2, y2, (unsigned)c, w); d_add(b); }
const sb_draw_t FAKE_DRAW = {d_begin, d_end, d_clear, d_text, d_circle, d_rect, d_line};
