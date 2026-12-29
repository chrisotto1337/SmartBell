#pragma once
/*
 * Hardware abstraction layer. Every board (and the browser simulator)
 * implements these functions. The core never touches hardware directly.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "sb_types.h"

/** Monotonic milliseconds since boot. Never jumps. */
uint64_t sb_hal_millis(void);

/** Local time in the device's time zone. Returns false while the time is unknown. */
bool sb_hal_local_time(sb_time_t *out);

/** Sets the time zone for sb_hal_local_time, as a POSIX rule. Empty: the zone the board was
 *  built with. The core calls it at every start and when the zone changes. */
void sb_hal_time_zone(const char *rule);

/** Fills buf with random bytes from a good source. */
void sb_hal_random(uint8_t *buf, size_t len);

/** Starts the alarm sound (looping) / stops it. Sound names: "chime", "birds", "beep". */
void sb_hal_audio_start(const char *sound);
void sb_hal_audio_stop(void);

/** Small key/value storage that survives power loss. Returns false if the key is missing. */
bool sb_hal_storage_read(const char *key, char *buf, size_t len);
bool sb_hal_storage_write(const char *key, const char *value);
void sb_hal_storage_erase(const char *key);

/** Sends one text message to the server. Dropped silently while offline. */
void sb_hal_net_send(const char *json);

/** Language to show before the device is paired. */
sb_locale_t sb_hal_default_locale(void);

/** Capability profile as a JSON object, see docs/ARCHITECTURE.md section 7. */
const char *sb_hal_capabilities_json(void);

void sb_hal_log(const char *message);

/** Display brightness in percent (5..100); 0 switches the display off. The core calls it only when the value changes. */
void sb_hal_display_brightness(int percent);

/** Battery level in percent. Returns false on boards without a battery. */
bool sb_hal_battery(int *percent, bool *charging);

/** Downloads and installs firmware from an https URL, then restarts. The core
 *  only calls this when no alarm is due soon. Boards without updates ignore it. */
void sb_hal_ota_start(const char *url);

/* ---- Power: is a cable connected (or no battery at all)? And Wi-Fi on or off to save power. */
bool sb_hal_on_power(void);
/** Switches the Wi-Fi radio. Off, the clock still keeps time and rings. */
void sb_hal_wifi_power(bool on);

/* ---- Power button, on boards that have one (others always return NONE). */
typedef enum { SB_BUTTON_NONE, SB_BUTTON_SHORT, SB_BUTTON_LONG } sb_button_t;
/** The last press of the power button since the previous call. */
sb_button_t sb_hal_power_button(void);
/** Switches the whole clock off; the power button switches it on again. False if the board cannot. */
bool sb_hal_power_off(void);

/* ---- Info: free memory in KB, for the info screen. False if the board cannot tell. */
bool sb_hal_memory(int *internal_kb, int *psram_kb);

/* ---- Wi-Fi profiles. The board keeps names and passwords (encrypted where it can);
 *  the core only ever sees names. The clock uses the profile that was chosen last,
 *  it never switches by itself. */
#define SB_MAX_WIFI 10
#define SB_WIFI_NAME_LEN 33 /* 32 bytes, the Wi-Fi maximum */
#define SB_WIFI_PASS_LEN 65 /* 64 bytes, the WPA maximum */
#define SB_MAX_NETS 12

typedef enum { SB_WIFI_OFF, SB_WIFI_CONNECTING, SB_WIFI_CONNECTED } sb_wifi_link_t;

typedef struct {
    int count;
    char names[SB_MAX_WIFI][SB_WIFI_NAME_LEN];
    int active; /* index of the chosen profile, -1 if none */
    sb_wifi_link_t link;
} sb_wifi_list_t;

typedef struct {
    char name[SB_WIFI_NAME_LEN];
    int rssi;
    bool locked; /* needs a password */
} sb_wifi_net_t;

void sb_hal_wifi_list(sb_wifi_list_t *out);
/** Adds a profile or changes its password. False if the list is full. */
bool sb_hal_wifi_save(const char *name, const char *password);
/** Removing the chosen profile disconnects. */
bool sb_hal_wifi_remove(const char *name);
/** Chooses this profile and connects to it. */
bool sb_hal_wifi_use(const char *name);
/** Starts looking for networks in the background. */
void sb_hal_wifi_scan(void);
/** Networks found by the last scan, strongest first. -1 while still looking. */
int sb_hal_wifi_scan_results(sb_wifi_net_t *out, int max);

/* Setting up Wi-Fi with a phone: the clock opens a small Wi-Fi of its own
 * (protected by a code shown on the display) with a page to pick the network
 * and type the password. The board stores and uses what the phone sends. */
typedef enum { SB_PHONE_OFF, SB_PHONE_WAITING, SB_PHONE_JOINED, SB_PHONE_SAVED, SB_PHONE_FAILED } sb_phone_t;
#define SB_PHONE_CODE_LEN 9 /* 8 digits */
/** Opens the hotspot. name gets its Wi-Fi name, code its password. False if it cannot. */
bool sb_hal_wifi_phone_start(sb_locale_t locale, char name[SB_WIFI_NAME_LEN], char code[SB_PHONE_CODE_LEN]);
void sb_hal_wifi_phone_stop(void);
/** What happened so far. On SAVED, saved gets the network the phone chose (stored and in use). */
sb_phone_t sb_hal_wifi_phone_poll(char saved[SB_WIFI_NAME_LEN]);

/* ---- Voice: push-to-talk with Claude, through the server (docs/AI.md). */
typedef struct {
    uint32_t id;           /* echoed back in sb_core_voice_result */
    const char *device_id; /* the board sends these to the server to prove who it is */
    const char *secret;
    char local_time[6];    /* "HH:MM", for quiet hours on the server */
    sb_locale_t locale;
} sb_voice_request_t;

/** Starts recording. False if the board has no microphone. */
bool sb_hal_voice_start(void);
/** Stops recording and sends it. The board answers later with sb_core_voice_result, from the main loop. */
void sb_hal_voice_stop(const sb_voice_request_t *request);
/** Stops recording, upload and the spoken answer. The core calls this right before an alarm
 *  rings, so it must never stop or delay the alarm sound that follows. */
void sb_hal_voice_cancel(void);

/* ---- Plugins (see sb_plugin.h). Boards without plugin support return false. */
struct sb_plugin_api;

/** Keeps exactly these plugins on the board: downloads new ones in the background,
 *  stores them only if the signature is valid, deletes the others. */
void sb_hal_plugins_sync(const sb_plugin_ref_t *refs, int count);

/** Loads a stored plugin, checks its signature again and runs its entry point,
 *  which calls api->register_plugin. False with a reason if it is not there (yet) or broken. */
bool sb_hal_plugin_load(const sb_plugin_ref_t *ref, const struct sb_plugin_api *api, char *err, size_t err_len);

/** Frees a loaded plugin. */
void sb_hal_plugin_unload(const char *name);
