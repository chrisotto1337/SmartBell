#pragma once
/* Plugin manager inside the core: loading, safe mode, callbacks. See sb_plugin.h. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "sb_plugin.h"

typedef struct {
    sb_locale_t (*locale)(void);
    const char *(*owner)(void);
} sb_plugins_host_t;

/** At boot, before the first config. */
void sb_plugins_init(const sb_plugins_host_t *host);
void sb_plugins_set_drawer(const sb_draw_t *draw);

/** The approved plugins changed (or were loaded from storage at boot). */
void sb_plugins_config(const sb_plugin_ref_t *refs, int count, bool at_boot);

/**
 * Loads waiting plugins when may_load, and calls on_tick. Nothing runs while
 * paused (an alarm rings or snoozes).
 */
void sb_plugins_tick(uint64_t now_ms, bool may_load, bool paused);

/** Plugins with a screen, for the launcher. Returns how many; slots maps them back. */
int sb_plugins_screens(char names[][SB_APP_NAME_LEN], int *slots, int max);

/** Opens, taps and closes a plugin screen. Return false if the plugin broke (it is unloaded then). */
bool sb_plugins_open(int slot);
bool sb_plugins_tap(int slot, int x, int y);
void sb_plugins_close(int slot);
bool sb_plugins_loaded(int slot);

bool sb_plugins_safe_mode(void);

/** Status for the server as a JSON message. */
void sb_plugins_status_json(char *buf, size_t len);
