/*
 * Server address. A build with it set (the USB flash script) stores it on the
 * clock; a build without it (the release that clocks install over Wi-Fi) keeps
 * what is stored. So an update never forgets the server. Wi-Fi is in wifi.c.
 */
#include <stdbool.h>
#include <string.h>

#include "board_io.h"
#include "esp_log.h"
#include "nvs.h"
#include "sdkconfig.h"

static const char *TAG = "settings";
static char server[128];

/* Placeholder of older builds, treated like "not set". */
#define OLD_PLACEHOLDER "smartbell.example.workers.dev"

/* Keeps the value from the build on the clock (writes only if it changed). */
static void store(nvs_handle_t h, const char *key, const char *built, char *out, size_t size) {
    strncpy(out, built, size - 1);
    out[size - 1] = '\0';
    char stored[128] = "";
    size_t len = sizeof(stored);
    if (nvs_get_str(h, key, stored, &len) != ESP_OK || strcmp(stored, out) != 0) nvs_set_str(h, key, out);
}

static void load(nvs_handle_t h, const char *key, char *out, size_t size) {
    size_t len = size;
    if (nvs_get_str(h, key, out, &len) != ESP_OK) out[0] = '\0';
}

static bool built(const char *value) { return value[0] && strcmp(value, OLD_PLACEHOLDER) != 0; }

void net_settings_load(void) {
    nvs_handle_t h;
    if (nvs_open("sbnet", NVS_READWRITE, &h) != ESP_OK) {
        ESP_LOGE(TAG, "cannot open storage");
        return;
    }
    if (built(CONFIG_SMARTBELL_SERVER)) {
        store(h, "server", CONFIG_SMARTBELL_SERVER, server, sizeof(server));
    } else {
        load(h, "server", server, sizeof(server));
    }
    nvs_commit(h);
    nvs_close(h);
    ESP_LOGI(TAG, "server '%s'", server[0] ? server : "(none)");
}

const char *net_server(void) { return server; }
