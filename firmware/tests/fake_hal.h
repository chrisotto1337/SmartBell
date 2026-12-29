#pragma once
#include "sb_hal.h"
#include "sb_plugin.h"

#define FAKE_MAX_KEYS 16
#define FAKE_MAX_SENT 32

typedef struct {
    sb_time_t now;
    bool time_known;
    uint64_t millis;
    char time_zone[64];
    int time_zone_calls;
    int random_seed;
    bool audio_on;
    char sound[16];
    char keys[FAKE_MAX_KEYS][32];
    char values[FAKE_MAX_KEYS][17000];
    char sent[FAKE_MAX_SENT][1024];
    int sent_count;
    char ota_url[200];
    int brightness;
    int brightness_calls;
    bool has_battery;
    int battery;
    bool charging;
    /* plugins: entries the test provides, as if the board had downloaded them */
    struct {
        const char *name;
        void (*entry)(const struct sb_plugin_api *api);
    } plugin_files[4];
    int plugin_loads, plugin_unloads, plugin_syncs, synced_count;
    /* voice */
    bool no_mic;
    bool recording;
    int voice_starts, voice_stops, voice_cancels;
    sb_voice_request_t last_voice;
    char last_voice_device[40];
    /* Wi-Fi */
    sb_wifi_list_t wifi;
    char wifi_pass[SB_MAX_WIFI][SB_WIFI_PASS_LEN];
    bool scanning;
    int net_count;
    sb_wifi_net_t nets[SB_MAX_NETS];
    int wifi_scans;
    bool phone_on, phone_fails;
    sb_button_t button;
    bool on_battery; /* default: on a cable */
    bool wifi_off;
    int wifi_switches;
    bool powered_off;
    sb_phone_t phone_state;
    char phone_saved[SB_WIFI_NAME_LEN];
} fake_hal_t;

extern fake_hal_t FAKE;

void fake_reset(void);
void fake_set_time(int y, int mo, int d, int wday, int h, int mi, int s);
void fake_advance_ms(uint64_t ms);
const char *fake_last_sent(void);

/* A drawer that writes every call into FAKE_DRAWN, for app tests. */
#include "sb_app.h"
extern const sb_draw_t FAKE_DRAW;
extern char FAKE_DRAWN[8192];
