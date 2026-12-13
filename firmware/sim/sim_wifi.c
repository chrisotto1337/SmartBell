/*
 * Wi-Fi for the simulator: profiles live in the page's storage (a simulator has
 * nothing to protect), and a scan finds a few made-up networks after a moment.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sb_hal.h"

#define KEY "wifi_sim"
#define SCAN_MS 1500u
#define CONNECT_MS 1200u

static struct {
    bool loaded;
    sb_wifi_list_t list;
    char pass[SB_MAX_WIFI][SB_WIFI_PASS_LEN];
    uint64_t scan_until, used_at;
} W;

static const sb_wifi_net_t NEARBY[] = {
    {"SmartBell-Heim", -45, true},
    {"Nachbar-5G", -67, true},
    {"Bibliothek", -74, false},
    {"Gartenhaus", -82, true},
};

/* Stored as: active index, then name and password per line, separated by a tab. */
static void save(void) {
    static char buf[SB_MAX_WIFI * (SB_WIFI_NAME_LEN + SB_WIFI_PASS_LEN + 2) + 8];
    int n = snprintf(buf, sizeof(buf), "%d\n", W.list.active);
    for (int i = 0; i < W.list.count; i++) {
        n += snprintf(buf + n, sizeof(buf) - (size_t)n, "%s\t%s\n", W.list.names[i], W.pass[i]);
    }
    sb_hal_storage_write(KEY, buf);
}

static void load(void) {
    if (W.loaded) return;
    W.loaded = true;
    W.list.active = -1;
    static char buf[SB_MAX_WIFI * (SB_WIFI_NAME_LEN + SB_WIFI_PASS_LEN + 2) + 8];
    if (!sb_hal_storage_read(KEY, buf, sizeof(buf))) {
        /* A fresh simulator is already "online" through the first network. */
        snprintf(W.list.names[0], SB_WIFI_NAME_LEN, "%s", NEARBY[0].name);
        W.list.count = 1;
        W.list.active = 0;
        save();
        return;
    }
    char *line = strtok(buf, "\n");
    if (line) W.list.active = (int)strtol(line, NULL, 10);
    while ((line = strtok(NULL, "\n")) && W.list.count < SB_MAX_WIFI) {
        char *tab = strchr(line, '\t');
        if (!tab) continue;
        *tab = '\0';
        snprintf(W.list.names[W.list.count], SB_WIFI_NAME_LEN, "%s", line);
        snprintf(W.pass[W.list.count], SB_WIFI_PASS_LEN, "%s", tab + 1);
        W.list.count++;
    }
    if (W.list.active >= W.list.count) W.list.active = -1;
}

static int find(const char *name) {
    for (int i = 0; i < W.list.count; i++) if (strcmp(W.list.names[i], name) == 0) return i;
    return -1;
}

void sb_hal_wifi_list(sb_wifi_list_t *out) {
    load();
    W.list.link = W.list.active < 0                             ? SB_WIFI_OFF
                  : sb_hal_millis() - W.used_at < CONNECT_MS ? SB_WIFI_CONNECTING
                                                              : SB_WIFI_CONNECTED;
    *out = W.list;
}

bool sb_hal_wifi_save(const char *name, const char *password) {
    load();
    int i = find(name);
    if (i < 0) {
        if (W.list.count >= SB_MAX_WIFI) return false;
        i = W.list.count++;
        snprintf(W.list.names[i], SB_WIFI_NAME_LEN, "%s", name);
    }
    snprintf(W.pass[i], SB_WIFI_PASS_LEN, "%s", password);
    save();
    return true;
}

bool sb_hal_wifi_remove(const char *name) {
    load();
    const int i = find(name);
    if (i < 0) return false;
    if (W.list.active == i) W.list.active = -1;
    else if (W.list.active > i) W.list.active--;
    for (int j = i; j < W.list.count - 1; j++) {
        memcpy(W.list.names[j], W.list.names[j + 1], SB_WIFI_NAME_LEN);
        memcpy(W.pass[j], W.pass[j + 1], SB_WIFI_PASS_LEN);
    }
    W.list.count--;
    save();
    return true;
}

bool sb_hal_wifi_use(const char *name) {
    load();
    const int i = find(name);
    if (i < 0) return false;
    W.list.active = i;
    W.used_at = sb_hal_millis();
    save();
    return true;
}

/* A browser cannot open a hotspot: the screen shows what a real clock would. */
bool sb_hal_wifi_phone_start(sb_locale_t locale, char name[SB_WIFI_NAME_LEN], char code[SB_PHONE_CODE_LEN]) {
    (void)locale;
    snprintf(name, SB_WIFI_NAME_LEN, "SmartBell-51M0");
    snprintf(code, SB_PHONE_CODE_LEN, "28461937");
    return true;
}
void sb_hal_wifi_phone_stop(void) {}
sb_phone_t sb_hal_wifi_phone_poll(char saved[SB_WIFI_NAME_LEN]) {
    (void)saved;
    return SB_PHONE_WAITING;
}

void sb_hal_wifi_scan(void) { W.scan_until = sb_hal_millis() + SCAN_MS; }

int sb_hal_wifi_scan_results(sb_wifi_net_t *out, int max) {
    if (sb_hal_millis() < W.scan_until) return -1;
    const int n = (int)(sizeof(NEARBY) / sizeof(NEARBY[0]));
    const int count = n < max ? n : max;
    memcpy(out, NEARBY, sizeof(sb_wifi_net_t) * (size_t)count);
    return count;
}
