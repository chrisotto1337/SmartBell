/*
 * Night light: the screen glows in a warm colour. Tap to change it. The
 * colour is remembered. A small example of the plugin interface.
 */
#include "sb_plugin.h"

static const sb_plugin_api_t *api;
static int colour;

static const uint32_t GLOW[] = {0xff9a3c, 0xffd36b, 0xff7a8a, 0x8ec5ff, 0xa6f0a0};
static const char *const NAMES[2][5] = {
    {"Kerze", "Sonne", "Rose", "Mond", "Wiese"},
    {"Candle", "Sun", "Rose", "Moon", "Meadow"},
};
#define COUNT 5

static uint32_t dim(uint32_t c, int percent) {
    const uint32_t r = ((c >> 16) & 0xff) * (uint32_t)percent / 100;
    const uint32_t g = ((c >> 8) & 0xff) * (uint32_t)percent / 100;
    const uint32_t b = (c & 0xff) * (uint32_t)percent / 100;
    return r << 16 | g << 8 | b;
}

static void draw(void) {
    const uint32_t c = GLOW[colour];
    api->draw->begin();
    api->draw->clear(dim(c, 12));
    for (int i = 0; i < 4; i++) api->draw->circle(233, 233, 200 - i * 40, dim(c, 25 + i * 20), true);
    api->draw->text(NAMES[api->locale() == SB_LOCALE_EN][colour], 233, 400, SB_TEXT_SMALL, dim(c, 35), SB_ALIGN_CENTER);
    api->draw->end();
}

static bool on_open(void) {
    char saved[4];
    if (api->store_get(api, "colour", saved, sizeof(saved)) && saved[0] >= '0' && saved[0] < '0' + COUNT) {
        colour = saved[0] - '0';
    }
    draw();
    return true;
}

static bool on_tap(int x, int y) {
    (void)x;
    (void)y;
    colour = (colour + 1) % COUNT;
    const char saved[2] = {(char)('0' + colour), '\0'};
    api->store_set(api, "colour", saved);
    draw();
    return true;
}

int app_main(int argc, char *argv[]) {
    if (argc < 1 || !argv[0]) return -1;
    const sb_plugin_api_t *a = (const sb_plugin_api_t *)argv[0];
    if (a->version < 1) return -1;
    api = a;
    static const sb_plugin_ops_t ops = {
        .api_version = SB_PLUGIN_API_VERSION,
        .on_open = on_open,
        .on_tap = on_tap,
    };
    return api->register_plugin(api, &ops) ? 0 : -1;
}
