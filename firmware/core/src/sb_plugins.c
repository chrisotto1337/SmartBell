#include "sb_plugins.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sb_core.h"
#include "sb_hal.h"

#define KEY_BOOTS "plug_boot"
#define KEY_SAFE "plug_safe"

typedef enum { P_WAITING, P_LOADED, P_FAILED } p_state_t;

typedef struct {
    sb_plugin_ref_t ref;
    p_state_t state;
    sb_plugin_ops_t ops;
    sb_plugin_api_t api;
    bool registered;
    uint64_t last_try;
    bool tried;
    char error[80];
} plugin_t;

static struct {
    const sb_plugins_host_t *host;
    const sb_draw_t *draw;
    plugin_t p[SB_MAX_PLUGINS];
    int count;
    bool safe;
    char set_id[12];
    bool armed; /* this boot counted as a plugin boot, not stable yet */
    uint64_t armed_at;
    uint64_t last_tick;
    int calling;    /* slot whose callback runs right now, or -1 */
    int open_slot;  /* slot whose screen is open, or -1 */
} P;

/* ---- Helpers */

static uint32_t fnv(uint32_t h, const char *s) {
    for (; *s; s++) h = (h ^ (uint8_t)*s) * 16777619u;
    return (h ^ 0xffu) * 16777619u; /* separator */
}

static void make_set_id(const sb_plugin_ref_t *refs, int count, char *out, size_t len) {
    uint32_t h = 2166136261u;
    for (int i = 0; i < count; i++) {
        h = fnv(h, refs[i].name);
        h = fnv(h, refs[i].version);
        h = fnv(h, refs[i].sha256);
    }
    snprintf(out, len, "%08x", (unsigned)h);
}

static int read_int(const char *key) {
    char buf[16];
    return sb_hal_storage_read(key, buf, sizeof(buf)) ? atoi(buf) : 0;
}

static void write_int(const char *key, int value) {
    char buf[16];
    snprintf(buf, sizeof(buf), "%d", value);
    sb_hal_storage_write(key, buf);
}

static void unload(int slot) {
    plugin_t *p = &P.p[slot];
    if (P.open_slot == slot) {
        if (p->ops.on_close) {
            P.calling = slot;
            p->ops.on_close();
            P.calling = -1;
        }
        P.open_slot = -1;
    }
    if (p->state == P_LOADED) sb_hal_plugin_unload(p->ref.name);
    memset(&p->ops, 0, sizeof(p->ops));
    p->registered = false;
}

static void fail(int slot, const char *what) {
    plugin_t *p = &P.p[slot];
    unload(slot);
    p->state = P_FAILED;
    snprintf(p->error, sizeof(p->error), "%s", what);
    char msg[120];
    snprintf(msg, sizeof(msg), "plugin %s stopped: %s", p->ref.name, what);
    sb_hal_log(msg);
}

/* ---- The API a plugin sees */

static int slot_of(const sb_plugin_api_t *api) {
    for (int i = 0; i < P.count; i++) {
        if (&P.p[i].api == api) return i;
    }
    return -1;
}

static bool api_register(const sb_plugin_api_t *api, const sb_plugin_ops_t *ops) {
    const int slot = slot_of(api);
    if (slot < 0 || slot != P.calling || !ops || ops->api_version != SB_PLUGIN_API_VERSION) return false;
    P.p[slot].ops = *ops;
    P.p[slot].registered = true;
    return true;
}

static void api_log(const sb_plugin_api_t *api, const char *message) {
    const int slot = slot_of(api);
    char msg[160];
    snprintf(msg, sizeof(msg), "[%s] %s", slot >= 0 ? P.p[slot].ref.name : "?", message ? message : "");
    sb_hal_log(msg);
}

static sb_locale_t api_locale(void) {
    return P.host->locale();
}

static const char *api_owner(void) {
    return P.host->owner();
}

/** Storage keys are short (the ESP32 allows 15 characters): "q" + hash of plugin and key. */
static bool store_key(const sb_plugin_api_t *api, const char *key, char *out, size_t len) {
    const int slot = slot_of(api);
    if (slot < 0 || !key || !*key || strlen(key) > 64) return false;
    snprintf(out, len, "q%08x", (unsigned)fnv(fnv(2166136261u, P.p[slot].ref.name), key));
    return true;
}

static bool api_store_get(const sb_plugin_api_t *api, const char *key, char *buf, size_t len) {
    char k[16];
    return store_key(api, key, k, sizeof(k)) && buf && sb_hal_storage_read(k, buf, len);
}

static bool api_store_set(const sb_plugin_api_t *api, const char *key, const char *value) {
    char k[16];
    if (!store_key(api, key, k, sizeof(k)) || !value || strlen(value) > SB_APP_STORE_MAX) return false;
    return sb_hal_storage_write(k, value);
}

/* Drawing reaches the screen only from the plugin whose screen is open. */
static bool may_draw(void) {
    return P.draw && P.calling >= 0 && P.calling == P.open_slot;
}
static void d_begin(void) { if (may_draw()) P.draw->begin(); }
static void d_end(void) { if (may_draw()) P.draw->end(); }
static void d_clear(uint32_t c) { if (may_draw()) P.draw->clear(c); }
static void d_text(const char *t, int x, int y, sb_text_size_t s, uint32_t c, sb_align_t a) {
    if (may_draw() && t) P.draw->text(t, x, y, s, c, a);
}
static void d_circle(int x, int y, int r, uint32_t c, bool f) { if (may_draw()) P.draw->circle(x, y, r, c, f); }
static void d_rect(int x, int y, int w, int h, uint32_t c, int r) { if (may_draw()) P.draw->rect(x, y, w, h, c, r); }
static void d_line(int x1, int y1, int x2, int y2, uint32_t c, int w) {
    if (may_draw()) P.draw->line(x1, y1, x2, y2, c, w);
}
static const sb_draw_t GUARDED_DRAW = {d_begin, d_end, d_clear, d_text, d_circle, d_rect, d_line};

static void make_api(int slot) {
    P.p[slot].api = (sb_plugin_api_t){
        .version = SB_PLUGIN_API_VERSION,
        .register_plugin = api_register,
        .log = api_log,
        .millis = sb_hal_millis,
        .local_time = sb_hal_local_time,
        .locale = api_locale,
        .owner = api_owner,
        .store_get = api_store_get,
        .store_set = api_store_set,
        .draw = &GUARDED_DRAW,
        .slot = slot,
    };
}

/* ---- Lifecycle */

void sb_plugins_init(const sb_plugins_host_t *host) {
    for (int i = 0; i < P.count; i++) unload(i);
    memset(&P, 0, sizeof(P));
    P.host = host;
    P.calling = -1;
    P.open_slot = -1;
}

void sb_plugins_set_drawer(const sb_draw_t *draw) {
    P.draw = draw;
}

void sb_plugins_config(const sb_plugin_ref_t *refs, int count, bool at_boot) {
    char set_id[12];
    make_set_id(refs, count, set_id, sizeof(set_id));
    const bool same = !at_boot && strcmp(set_id, P.set_id) == 0;
    if (same) {
        for (int i = 0; i < count; i++) P.p[i].ref = refs[i]; /* titles may change */
        return;
    }

    for (int i = 0; i < P.count; i++) unload(i);
    memset(P.p, 0, sizeof(P.p));
    P.count = count < SB_MAX_PLUGINS ? count : SB_MAX_PLUGINS;
    for (int i = 0; i < P.count; i++) {
        P.p[i].ref = refs[i];
        P.p[i].state = P_WAITING;
        make_api(i);
    }
    snprintf(P.set_id, sizeof(P.set_id), "%s", set_id);
    sb_hal_plugins_sync(refs, P.count);

    char safe_set[12] = "";
    sb_hal_storage_read(KEY_SAFE, safe_set, sizeof(safe_set));
    if (P.count == 0) {
        P.safe = false;
        sb_hal_storage_erase(KEY_SAFE);
        write_int(KEY_BOOTS, 0);
    } else if (safe_set[0] && strcmp(safe_set, set_id) == 0) {
        P.safe = true; /* still the plugins that crashed the clock */
    } else if (at_boot && read_int(KEY_BOOTS) >= SB_PLUGIN_MAX_CRASHES) {
        P.safe = true;
        sb_hal_storage_write(KEY_SAFE, set_id);
        write_int(KEY_BOOTS, 0);
        sb_hal_log("plugins crashed the clock, starting in safe mode");
    } else {
        if (safe_set[0]) sb_hal_storage_erase(KEY_SAFE); /* other plugins: a new chance */
        if (!at_boot) write_int(KEY_BOOTS, 0);
        P.safe = false;
    }
    P.armed = false;
}

static void try_load(int slot, uint64_t now_ms) {
    plugin_t *p = &P.p[slot];
    p->last_try = now_ms;
    p->tried = true;
    if (!P.armed) { /* from here on, a restart counts against the plugins */
        write_int(KEY_BOOTS, read_int(KEY_BOOTS) + 1);
        P.armed = true;
        P.armed_at = now_ms;
    }
    char err[80] = "";
    P.calling = slot;
    const bool ok = sb_hal_plugin_load(&p->ref, &p->api, err, sizeof(err));
    P.calling = -1;
    if (!ok) {
        snprintf(p->error, sizeof(p->error), "%s", err[0] ? err : "not loaded");
        return; /* maybe still downloading: try again later */
    }
    if (!p->registered) {
        p->state = P_LOADED; /* so unload frees it */
        fail(slot, "did not register");
        return;
    }
    p->state = P_LOADED;
    p->error[0] = '\0';
}

void sb_plugins_tick(uint64_t now_ms, bool may_load, bool paused) {
    if (P.safe || P.count == 0 || paused) return;
    if (P.armed && now_ms - P.armed_at >= SB_PLUGIN_STABLE_MS) {
        write_int(KEY_BOOTS, 0);
        P.armed = false;
    }
    if (may_load) {
        for (int i = 0; i < P.count; i++) {
            plugin_t *p = &P.p[i];
            if (p->state == P_WAITING && (!p->tried || now_ms - p->last_try >= SB_PLUGIN_RETRY_MS)) try_load(i, now_ms);
        }
    }
    if (now_ms - P.last_tick < SB_APP_TICK_MS) return;
    P.last_tick = now_ms;
    for (int i = 0; i < P.count; i++) {
        plugin_t *p = &P.p[i];
        if (p->state != P_LOADED || !p->ops.on_tick) continue;
        P.calling = i;
        const bool ok = p->ops.on_tick();
        P.calling = -1;
        if (!ok) fail(i, "on_tick");
    }
}

int sb_plugins_screens(char names[][SB_APP_NAME_LEN], int *slots, int max) {
    int n = 0;
    for (int i = 0; i < P.count && n < max; i++) {
        if (P.safe || P.p[i].state != P_LOADED || !P.p[i].ops.on_open) continue;
        snprintf(names[n], SB_APP_NAME_LEN, "%s", P.p[i].ref.title);
        slots[n++] = i;
    }
    return n;
}

bool sb_plugins_loaded(int slot) {
    return slot >= 0 && slot < P.count && P.p[slot].state == P_LOADED;
}

bool sb_plugins_open(int slot) {
    if (!sb_plugins_loaded(slot) || !P.p[slot].ops.on_open) return false;
    P.open_slot = slot;
    P.calling = slot;
    const bool ok = P.p[slot].ops.on_open();
    P.calling = -1;
    if (!ok) fail(slot, "on_open");
    return ok;
}

bool sb_plugins_tap(int slot, int x, int y) {
    if (!sb_plugins_loaded(slot) || P.open_slot != slot) return false;
    if (!P.p[slot].ops.on_tap) return true;
    P.calling = slot;
    const bool ok = P.p[slot].ops.on_tap(x, y);
    P.calling = -1;
    if (!ok) fail(slot, "on_tap");
    return ok;
}

void sb_plugins_close(int slot) {
    if (slot < 0 || slot >= P.count || P.open_slot != slot) return;
    if (P.p[slot].state == P_LOADED && P.p[slot].ops.on_close) {
        P.calling = slot;
        P.p[slot].ops.on_close();
        P.calling = -1;
    }
    P.open_slot = -1;
}

bool sb_plugins_safe_mode(void) {
    return P.safe;
}

void sb_plugins_status_json(char *buf, size_t len) {
    static const char *const STATES[] = {"waiting", "loaded", "failed"};
    int n = snprintf(buf, len, "{\"type\":\"plugins\",\"safeMode\":%s,\"plugins\":[", P.safe ? "true" : "false");
    for (int i = 0; i < P.count && n > 0 && (size_t)n < len; i++) {
        /* Errors come from the board or the core: plain ASCII without quotes. */
        char err[80];
        snprintf(err, sizeof(err), "%s", P.p[i].error);
        for (char *c = err; *c; c++) {
            if (*c == '"' || *c == '\\' || (unsigned char)*c < 0x20) *c = '\'';
        }
        n += snprintf(buf + n, len - (size_t)n, "%s{\"name\":\"%s\",\"version\":\"%s\",\"state\":\"%s\",\"error\":\"%s\"}",
                      i ? "," : "", P.p[i].ref.name, P.p[i].ref.version, P.safe ? "off" : STATES[P.p[i].state], err);
    }
    if (n > 0 && (size_t)n < len) snprintf(buf + n, len - (size_t)n, "]}");
}
