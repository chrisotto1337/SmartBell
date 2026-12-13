#pragma once
/*
 * Plugins: native features that script apps cannot do (for example audio
 * streaming). They are compiled C, built and signed by CI from plugins/,
 * approved per clock by a family admin, and loaded at runtime by the board
 * (ELF loader on the ESP32-S3). The core itself never changes.
 *
 * Plugins are not sandboxed, so the core guards the alarm instead:
 *   - Plugins are never loaded shortly before an alarm and pause while an
 *     alarm rings or snoozes.
 *   - Safe mode: if the clock restarts twice before plugins ran stable for
 *     SB_PLUGIN_STABLE_MS, the next boot starts without plugins and tells the
 *     server. A new plugin version (or another set) gets a new chance.
 *   - A plugin callback that reports an error is unloaded until the next boot.
 *
 * A plugin only talks to the clock through this versioned interface. Its ELF
 * entry point is `int app_main(int argc, char *argv[])`; argv[0] points to an
 * sb_plugin_api_t. The plugin checks api->version and calls
 * api->register_plugin(api, &ops) once.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "sb_app.h"
#include "sb_types.h"

#define SB_PLUGIN_API_VERSION 1u
/** Plugins load this long after boot, so the clock shows the time first. */
#define SB_PLUGIN_LOAD_DELAY_MS 5000u
/** Plugins that did not load yet (still downloading) are retried this often. */
#define SB_PLUGIN_RETRY_MS 60000u
/** No plugin loads when an alarm is due within this many minutes. */
#define SB_PLUGIN_ALARM_GAP_MIN 2
/** Plugins count as stable after running this long without a restart. */
#define SB_PLUGIN_STABLE_MS (10u * 60u * 1000u)
/** Restarts before plugins were stable that switch on safe mode. */
#define SB_PLUGIN_MAX_CRASHES 2

struct sb_plugin_api;

/** What a plugin gives the clock. Callbacks return false when something broke. */
typedef struct {
    uint32_t api_version;            /* SB_PLUGIN_API_VERSION the plugin was built for */
    bool (*on_tick)(void);           /* every SB_APP_TICK_MS, also in the background; may be NULL */
    bool (*on_open)(void);           /* the plugin has a screen if this is set */
    bool (*on_tap)(int x, int y);    /* only while its screen is open; may be NULL */
    void (*on_close)(void);          /* its screen closed; may be NULL */
} sb_plugin_ops_t;

/** What the clock gives a plugin. Each plugin gets its own copy. */
typedef struct sb_plugin_api {
    uint32_t version; /* SB_PLUGIN_API_VERSION */
    /** Call once from app_main. Returns false if the ops do not fit this clock. */
    bool (*register_plugin)(const struct sb_plugin_api *api, const sb_plugin_ops_t *ops);
    void (*log)(const struct sb_plugin_api *api, const char *message);
    uint64_t (*millis)(void);
    bool (*local_time)(sb_time_t *out);
    sb_locale_t (*locale)(void);
    const char *(*owner)(void);
    /** Small per-plugin storage that survives restarts (up to SB_APP_STORE_MAX bytes per value). */
    bool (*store_get)(const struct sb_plugin_api *api, const char *key, char *buf, size_t len);
    bool (*store_set)(const struct sb_plugin_api *api, const char *key, const char *value);
    /** Drawing works only while the plugin's own screen is open. */
    const sb_draw_t *draw;
    int slot; /* used by the core */
} sb_plugin_api_t;
