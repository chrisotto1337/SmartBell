/*
 * Crash test, for grown-ups only. It crashes the clock on purpose a few
 * seconds after loading, to check that safe mode works and the alarm keeps
 * ringing: after two crashes the clock starts without plugins.
 * Never leave it switched on.
 */
#include <stddef.h>

#include "sb_plugin.h"

static const sb_plugin_api_t *api;
static uint64_t started;

static bool on_tick(void) {
    if (api->millis() - started > 3000) {
        api->log(api, "crashing now, on purpose");
        volatile int *nowhere = NULL;
        *nowhere = 42;
    }
    return true;
}

int app_main(int argc, char *argv[]) {
    if (argc < 1 || !argv[0]) return -1;
    api = (const sb_plugin_api_t *)argv[0];
    started = api->millis();
    static const sb_plugin_ops_t ops = {.api_version = SB_PLUGIN_API_VERSION, .on_tick = on_tick};
    return api->register_plugin(api, &ops) ? 0 : -1;
}
