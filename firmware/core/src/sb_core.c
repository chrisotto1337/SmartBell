#include "sb_core.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "sb_alarm.h"
#include "sb_config.h"
#include "sb_hal.h"
#include "sb_plugins.h"
#include "sb_text.h"

#define KEY_ID "dev_id"
#define KEY_SECRET "dev_secret"
#define KEY_CONFIG "config"
#define KEY_BRIGHTNESS "brightness"
#define KEY_POWER "power"
#define KEY_APP_TIME "app_time"
#define CONFIG_JSON_MAX 12288

typedef enum { UI_CLOCK, UI_LAUNCHER, UI_APP, UI_PLUGIN, UI_TALK, UI_WIFI, UI_APPS, UI_BRIGHTNESS, UI_INFO, UI_BATTERY } ui_mode_t;

static struct {
    char device_id[40];
    char secret[72];
    sb_config_t config;
    sb_ringer_t ringer;
    bool online;
    char pairing_code[12];
    sb_view_t view;
    /* apps */
    const sb_draw_t *draw;
    ui_mode_t ui;
    char app_error[160];
    uint64_t last_app_tick, last_touch;
    sb_app_env_t app_env;
    int64_t app_day; /* the day app_used_ms belongs to */
    uint64_t app_used_ms, app_saved_ms, app_counted;
    sb_time_t now;
    bool time_known;
    bool ota_started;
    /* night mode and battery */
    uint64_t wake_until;
    int brightness;
    int day_brightness;
    bool dim;
    bool screen_off, power_ask;
    sb_update_t update;
    uint64_t update_asked;
    /* power modes */
    sb_power_t power_mode, power_now;
    bool on_power, wifi_radio, dark; /* dark: display off after SB_POWER_DARK_AFTER_MS in SLEEP */
    uint64_t sync_start, next_sync, online_since, synced_window;
    uint64_t rt_start_ms;
    int rt_start_pct, runtime_min;
    uint64_t power_ask_until;
    int battery, battery_sent;
    bool charging, charging_sent;
    uint64_t battery_checked;
    bool battery_checked_once, battery_due;
    /* plugins */
    int open_plugin;
    int launcher_slots[SB_MAX_APPS]; /* plugin slot per launcher entry after the apps */
    char plugin_status[600];
    bool plugin_status_due;
    /* voice */
    sb_talk_t talk;
    uint32_t voice_id;
    uint64_t voice_since;
    char talk_note[96]; /* an error or hint instead of the usual status */
    char talk_heard[160];
    char talk_text[SB_TALK_TEXT_LEN];
    /* Wi-Fi */
    sb_wifi_screen_t wifi_screen;
    char wifi_name[SB_WIFI_NAME_LEN];
    char wifi_note[96];
    bool wifi_report_due;
    sb_phone_t phone;
    char phone_name[SB_WIFI_NAME_LEN];
    char phone_code[SB_PHONE_CODE_LEN];
    uint64_t phone_since, phone_saved_at;
    char wifi_report[700]; /* last list sent to the server */
} S;

static bool apps_locked(void) {
    return S.config.app_minutes > 0 && S.app_used_ms >= (uint64_t)S.config.app_minutes * 60000u;
}

static sb_locale_t host_locale(void) { return S.config.locale; }
static const char *host_owner(void) { return S.config.owner; }
static const sb_plugins_host_t PLUGIN_HOST = {host_locale, host_owner};

static void app_key(char *out, size_t len, const char *prefix, const char *id) {
    snprintf(out, len, "%s%.8s", prefix, id);
}

/* ---- Identity: created once, kept forever (until a factory reset). */

static void to_hex(const uint8_t *in, size_t len, char *out) {
    static const char HEX[] = "0123456789abcdef";
    for (size_t i = 0; i < len; i++) {
        out[i * 2] = HEX[in[i] >> 4];
        out[i * 2 + 1] = HEX[in[i] & 15];
    }
    out[len * 2] = '\0';
}

static void load_identity(void) {
    if (!sb_hal_storage_read(KEY_ID, S.device_id, sizeof(S.device_id)) ||
        !sb_hal_storage_read(KEY_SECRET, S.secret, sizeof(S.secret)) || strlen(S.device_id) != 36 ||
        strlen(S.secret) != 64) {
        uint8_t raw[16], secret[32];
        sb_hal_random(raw, sizeof(raw));
        raw[6] = (raw[6] & 0x0f) | 0x40; /* UUID version 4 */
        raw[8] = (raw[8] & 0x3f) | 0x80; /* variant */
        char hex[33];
        to_hex(raw, sizeof(raw), hex);
        snprintf(S.device_id, sizeof(S.device_id), "%.8s-%.4s-%.4s-%.4s-%.12s", hex, hex + 8, hex + 12, hex + 16,
                 hex + 20);
        sb_hal_random(secret, sizeof(secret));
        to_hex(secret, sizeof(secret), S.secret);
        sb_hal_storage_write(KEY_ID, S.device_id);
        sb_hal_storage_write(KEY_SECRET, S.secret);
        sb_hal_storage_erase(KEY_CONFIG);
    }
}

/* ---- Config */

static void use_time_zone(void) {
    sb_hal_time_zone(S.config.time_zone);
    /* The same local time can come twice when the clock goes back: alarms may ring again. */
    memset(S.ringer.fired, 0, sizeof(S.ringer.fired));
}

static void save_config(void) {
    static char json[CONFIG_JSON_MAX];
    if (sb_config_to_json(&S.config, json, sizeof(json))) {
        sb_hal_storage_write(KEY_CONFIG, json);
    } else {
        sb_hal_log("config too large to store");
    }
}

static void load_config(void) {
    static char json[CONFIG_JSON_MAX];
    memset(&S.config, 0, sizeof(S.config));
    S.config.locale = sb_hal_default_locale();
    sb_theme_default(&S.config.theme);
    sb_night_default(&S.config);
    if (sb_hal_storage_read(KEY_CONFIG, json, sizeof(json)) && !sb_config_parse(json, &S.config)) {
        sb_hal_log("stored config is broken, ignoring it");
        memset(&S.config, 0, sizeof(S.config));
        S.config.locale = sb_hal_default_locale();
        sb_theme_default(&S.config.theme);
        sb_night_default(&S.config);
    }
}

/* ---- Messages to the server */

static void send_hello(void) {
    char msg[640];
    snprintf(msg, sizeof(msg),
             "{\"type\":\"hello\",\"deviceId\":\"%s\",\"secret\":\"%s\",\"fw\":\"%s\",\"configVersion\":%lld,"
             "\"caps\":%s}",
             S.device_id, S.secret, SB_FIRMWARE_VERSION, (long long)S.config.version, sb_hal_capabilities_json());
    sb_hal_net_send(msg);
}

static void send_ring_event(const char *event) {
    char msg[160];
    snprintf(msg, sizeof(msg), "{\"type\":\"ring\",\"alarmId\":\"%s\",\"event\":\"%s\"}", S.ringer.alarm.id, event);
    sb_hal_net_send(msg);
}

/* ---- Ringing */

/** A one-time alarm switches itself off after ringing, also without the server. */
static void finish_once_alarm(void) {
    if (S.ringer.alarm.days != 0) return;
    for (int i = 0; i < S.config.alarm_count; i++) {
        if (strcmp(S.config.alarms[i].id, S.ringer.alarm.id) == 0 && S.config.alarms[i].enabled) {
            S.config.alarms[i].enabled = false;
            save_config();
        }
    }
}

static void stop_voice(void);

static void handle_ring_event(sb_ring_event_t event) {
    switch (event) {
    case SB_RING_STARTED:
    case SB_RING_RESUMED:
        if (S.ui == UI_TALK) stop_voice(); /* the microphone and Claude's voice make way first */
        sb_hal_audio_start(S.ringer.alarm.sound);
        send_ring_event(event == SB_RING_STARTED ? "started" : "resumed");
        break;
    case SB_RING_SNOOZED:
        sb_hal_audio_stop();
        send_ring_event("snoozed");
        break;
    case SB_RING_DISMISSED:
    case SB_RING_TIMEOUT:
        sb_hal_audio_stop();
        finish_once_alarm();
        send_ring_event(event == SB_RING_DISMISSED ? "dismissed" : "timeout");
        break;
    case SB_RING_NONE:
        break;
    }
}

void sb_core_snooze(void) {
    handle_ring_event(sb_ringer_snooze(&S.ringer, sb_hal_millis()));
}

void sb_core_dismiss(void) {
    handle_ring_event(sb_ringer_dismiss(&S.ringer));
}

/* ---- Wi-Fi */

/** Names are 1 to 32 bytes; passwords empty (open network) or 8 to 64. */
static bool wifi_valid(const char *name, const char *password) {
    const size_t n = strlen(name), p = strlen(password);
    return n >= 1 && n < SB_WIFI_NAME_LEN && (p == 0 || (p >= SB_WIFI_PASS_MIN && p < SB_WIFI_PASS_LEN));
}

/** Tells the server which profiles the clock has (names only, never passwords). */
static void report_wifi(void) {
    if (!S.wifi_report_due || !S.online || !S.config.paired) return;
    sb_wifi_list_t list;
    sb_hal_wifi_list(&list);
    cJSON *msg = cJSON_CreateObject();
    cJSON_AddStringToObject(msg, "type", "wifi");
    cJSON *names = cJSON_AddArrayToObject(msg, "profiles");
    for (int i = 0; i < list.count && i < SB_MAX_WIFI; i++) cJSON_AddItemToArray(names, cJSON_CreateString(list.names[i]));
    if (list.active >= 0 && list.active < list.count) {
        cJSON_AddStringToObject(msg, "active", list.names[list.active]);
    } else {
        cJSON_AddNullToObject(msg, "active");
    }
    char *json = cJSON_PrintUnformatted(msg);
    cJSON_Delete(msg);
    if (!json) return;
    sb_hal_net_send(json);
    snprintf(S.wifi_report, sizeof(S.wifi_report), "%s", json);
    cJSON_free(json);
    S.wifi_report_due = false;
}

/* The hotspot runs only while its screen is open, at most SB_PHONE_MAX_MS. */
static void phone_stop(void) {
    if (S.phone == SB_PHONE_OFF) return;
    sb_hal_wifi_phone_stop();
    S.phone = SB_PHONE_OFF;
}

static void wifi_note(sb_text_id_t id);

static void run_phone(uint64_t now_ms) {
    if (S.phone == SB_PHONE_OFF) return;
    if (S.ui != UI_WIFI || S.wifi_screen != SB_WIFI_PHONE) {
        phone_stop();
        return;
    }
    if (S.phone == SB_PHONE_SAVED) {
        if (now_ms - S.phone_saved_at > 3000) { /* the phone got its answer; back to the list */
            phone_stop();
            S.wifi_screen = SB_WIFI_LIST;
        }
        return;
    }
    char saved[SB_WIFI_NAME_LEN] = "";
    const sb_phone_t state = sb_hal_wifi_phone_poll(saved);
    if (state == SB_PHONE_SAVED) {
        snprintf(S.wifi_name, sizeof(S.wifi_name), "%s", saved);
        S.phone_saved_at = now_ms;
        S.wifi_report_due = true;
        S.last_touch = now_ms;
    }
    S.phone = state == SB_PHONE_OFF ? SB_PHONE_FAILED : state;
    if (S.phone != SB_PHONE_SAVED && now_ms - S.phone_since > SB_PHONE_MAX_MS) {
        phone_stop();
        S.wifi_screen = SB_WIFI_LIST;
        wifi_note(SB_TXT_PHONE_TIMEOUT);
    }
}

/* ---- Incoming messages */

void sb_core_net_state(bool connected) {
    S.online = connected;
    if (connected) {
        S.online_since = sb_hal_millis();
        send_hello();
        S.battery_due = true; /* report the battery again after hello */
        S.plugin_status_due = true;
    }
}

static void apply_config(const cJSON *config) {
    char *json = cJSON_PrintUnformatted(config);
    if (!json) return;
    sb_config_t next;
    if (sb_config_parse(json, &next)) {
        for (int i = 0; i < S.config.app_count; i++) {
            bool kept = false;
            for (int j = 0; j < next.app_count; j++) kept |= strcmp(S.config.apps[i].id, next.apps[j].id) == 0;
            if (!kept) {
                char key[16];
                app_key(key, sizeof(key), "a_", S.config.apps[i].id);
                sb_hal_storage_erase(key);
            }
        }
        if (S.ui != UI_CLOCK && next.app_count != S.config.app_count) sb_core_close_app();
        if (S.ui == UI_TALK && !next.ai_enabled) sb_core_close_app();
        if (S.ui == UI_PLUGIN) sb_core_close_app();
        const bool zone_changed = strcmp(S.config.time_zone, next.time_zone) != 0;
        S.config = next;
        if (zone_changed) use_time_zone();
        sb_plugins_config(S.config.plugins, S.config.plugin_count, false);
        S.pairing_code[0] = '\0';
        save_config();
    }
    cJSON_free(json);
    /* The server sends Wi-Fi changes before the config, so this list includes them. */
    S.wifi_report_due = true;
}

static void unpair(void) {
    sb_core_dismiss();
    sb_core_close_app();
    sb_hal_storage_erase(KEY_CONFIG);
    load_config();
    use_time_zone();
    sb_plugins_config(S.config.plugins, S.config.plugin_count, false);
    send_hello(); /* asks for a new pairing code */
}

void sb_core_net_message(const char *json) {
    cJSON *msg = cJSON_Parse(json);
    const cJSON *type = cJSON_GetObjectItemCaseSensitive(msg, "type");
    if (!cJSON_IsString(type)) {
        cJSON_Delete(msg);
        return;
    }
    if (strcmp(type->valuestring, "config") == 0) {
        apply_config(cJSON_GetObjectItemCaseSensitive(msg, "config"));
    } else if (strcmp(type->valuestring, "pairing") == 0) {
        const cJSON *code = cJSON_GetObjectItemCaseSensitive(msg, "code");
        if (cJSON_IsString(code) && !S.config.paired) {
            strncpy(S.pairing_code, code->valuestring, sizeof(S.pairing_code) - 1);
            S.pairing_code[sizeof(S.pairing_code) - 1] = '\0';
        }
    } else if (strcmp(type->valuestring, "unpaired") == 0) {
        unpair();
    } else if (strcmp(type->valuestring, "update") == 0) {
        const cJSON *fw = cJSON_GetObjectItemCaseSensitive(msg, "firmware");
        const cJSON *version = cJSON_GetObjectItemCaseSensitive(fw, "version");
        const cJSON *url = cJSON_GetObjectItemCaseSensitive(fw, "url");
        if (cJSON_IsString(version) && cJSON_IsString(url) && strlen(version->valuestring) < sizeof(S.config.firmware_version) &&
            strlen(url->valuestring) < sizeof(S.config.firmware_url) && strncmp(url->valuestring, "https://", 8) == 0) {
            snprintf(S.config.firmware_version, sizeof(S.config.firmware_version), "%s", version->valuestring);
            snprintf(S.config.firmware_url, sizeof(S.config.firmware_url), "%s", url->valuestring);
            if (S.update == SB_UPDATE_CHECKING) S.update = SB_UPDATE_FOUND;
        } else if (S.update == SB_UPDATE_CHECKING) {
            S.update = SB_UPDATE_CURRENT;
        }
    } else if (strcmp(type->valuestring, "wifi_add") == 0) {
        const cJSON *ssid = cJSON_GetObjectItemCaseSensitive(msg, "ssid");
        const cJSON *pass = cJSON_GetObjectItemCaseSensitive(msg, "password");
        if (cJSON_IsString(ssid) && cJSON_IsString(pass) && wifi_valid(ssid->valuestring, pass->valuestring)) {
            sb_wifi_list_t list;
            sb_hal_wifi_list(&list);
            if (sb_hal_wifi_save(ssid->valuestring, pass->valuestring) && list.active < 0) {
                sb_hal_wifi_use(ssid->valuestring); /* nothing chosen yet: use the first one */
            }
        }
        S.wifi_report_due = true;
    } else if (strcmp(type->valuestring, "wifi_remove") == 0) {
        const cJSON *ssid = cJSON_GetObjectItemCaseSensitive(msg, "ssid");
        if (cJSON_IsString(ssid)) sb_hal_wifi_remove(ssid->valuestring);
        S.wifi_report_due = true;
    } else if (strcmp(type->valuestring, "app") == 0) {
        const cJSON *id = cJSON_GetObjectItemCaseSensitive(msg, "id");
        const cJSON *code = cJSON_GetObjectItemCaseSensitive(msg, "code");
        for (int i = 0; cJSON_IsString(id) && cJSON_IsString(code) && i < S.config.app_count; i++) {
            if (strcmp(S.config.apps[i].id, id->valuestring) == 0 && strlen(code->valuestring) <= SB_APP_CODE_MAX) {
                char key[16];
                app_key(key, sizeof(key), "a_", id->valuestring);
                sb_hal_storage_write(key, code->valuestring);
            }
        }
    }
    cJSON_Delete(msg);
}

/* ---- View */

static void format_hhmm(char *out, size_t len, int hour, int minute) {
    snprintf(out, len, "%02d:%02d", (hour % 24 + 24) % 24, (minute % 60 + 60) % 60);
}

static void build_view(const sb_time_t *now, bool time_known) {
    sb_view_t *v = &S.view;
    const sb_locale_t loc = S.config.locale;
    v->locale = loc;
    v->online = S.online;
    v->time_known = time_known;
    v->second = time_known ? now->second : 0;
    v->theme = S.config.theme;
    strncpy(v->owner, S.config.owner, sizeof(v->owner));
    strncpy(v->code, S.pairing_code, sizeof(v->code));

    if (time_known) {
        format_hhmm(v->time, sizeof(v->time), now->hour, now->minute);
        if (loc == SB_LOCALE_EN) {
            snprintf(v->date, sizeof(v->date), "%s, %s %d", sb_weekday_name(loc, now->wday),
                     sb_month_name(loc, now->month), now->day);
        } else {
            snprintf(v->date, sizeof(v->date), "%s, %d. %s", sb_weekday_name(loc, now->wday), now->day,
                     sb_month_name(loc, now->month));
        }
    } else {
        strcpy(v->time, "--:--");
        v->date[0] = '\0';
    }

    v->next[0] = '\0';
    if (time_known) {
        int minutes;
        const int i = sb_alarm_next(S.config.alarms, S.config.alarm_count, now, &minutes);
        if (i < 0) {
            snprintf(v->next, sizeof(v->next), "%s", sb_text(loc, SB_TXT_NO_ALARM));
        } else {
            char t[8];
            format_hhmm(t, sizeof(t), S.config.alarms[i].hour, S.config.alarms[i].minute);
            const int now_min = now->hour * 60 + now->minute;
            const int days_ahead = (now_min + minutes) / 1440;
            if (days_ahead == 0) {
                snprintf(v->next, sizeof(v->next), sb_text(loc, SB_TXT_ALARM_TODAY), t);
            } else if (days_ahead == 1) {
                snprintf(v->next, sizeof(v->next), sb_text(loc, SB_TXT_ALARM_TOMORROW), t);
            } else {
                const int wday = (now->wday - 1 + days_ahead) % 7 + 1;
                snprintf(v->next, sizeof(v->next), sb_text(loc, SB_TXT_ALARM_DAY), sb_weekday_name(loc, wday), t);
            }
        }
    }

    v->snooze[0] = '\0';
    if (S.ringer.state == SB_RINGER_SNOOZED) {
        const uint64_t left_ms = S.ringer.snooze_until_ms - sb_hal_millis();
        const int left_min = (int)((left_ms + 59999) / 60000);
        if (time_known) {
            const int at = (now->hour * 60 + now->minute + left_min) % 1440;
            char t[8];
            format_hhmm(t, sizeof(t), at / 60, at % 60);
            snprintf(v->snooze, sizeof(v->snooze), sb_text(loc, SB_TXT_SNOOZING), t);
        }
    }

    if (S.ringer.alarm.label[0]) {
        snprintf(v->ring_title, sizeof(v->ring_title), "%s", S.ringer.alarm.label);
    } else {
        snprintf(v->ring_title, sizeof(v->ring_title), "%s", sb_text(loc, SB_TXT_WAKE_UP));
    }

    v->app_count = S.config.app_count;
    for (int i = 0; i < S.config.app_count; i++) {
        snprintf(v->app_names[i], sizeof(v->app_names[i]), "%s", S.config.apps[i].name);
    }
    /* Plugins with a screen come after the apps, as long as there is room. */
    v->app_count += sb_plugins_screens(&v->app_names[v->app_count], S.launcher_slots, SB_MAX_APPS - v->app_count);
    snprintf(v->app_error, sizeof(v->app_error), "%s", S.app_error);
    v->app_locked = apps_locked();
    if (S.config.app_minutes > 0 && !v->app_locked) {
        const uint64_t left_ms = (uint64_t)S.config.app_minutes * 60000u - S.app_used_ms;
        snprintf(v->apps_title, sizeof(v->apps_title), sb_text(loc, SB_TXT_APPS_LEFT), (int)((left_ms + 59999u) / 60000u));
    } else {
        snprintf(v->apps_title, sizeof(v->apps_title), "%s", sb_text(loc, SB_TXT_APPS));
    }

    v->ai = S.config.ai_enabled && S.config.paired;
    v->talk = S.talk;
    snprintf(v->talk_heard, sizeof(v->talk_heard), "%s", S.talk_heard);
    snprintf(v->talk_text, sizeof(v->talk_text), "%s", S.talk_text);
    if (S.talk_note[0]) {
        snprintf(v->talk_status, sizeof(v->talk_status), "%s", S.talk_note);
    } else {
        static const sb_text_id_t STATUS[] = {SB_TXT_TALK_HOLD, SB_TXT_TALK_LISTENING, SB_TXT_TALK_THINKING,
                                              SB_TXT_TALK_AGAIN, SB_TXT_TALK_ERROR};
        snprintf(v->talk_status, sizeof(v->talk_status), "%s", sb_text(loc, STATUS[S.talk]));
    }
    v->night = S.dim;
    v->screen_off = S.screen_off;
    v->update = S.update;
    v->power_mode = S.power_mode;
    v->power_now = S.power_now;
    v->on_power = S.on_power;
    v->saver = S.power_now == SB_POWER_SAVER || S.power_now == SB_POWER_SLEEP;
    v->runtime_min = S.runtime_min;
    snprintf(v->update_version, sizeof(v->update_version), "%s", S.config.firmware_version);
    v->day_brightness = S.day_brightness;
    v->mem_internal_kb = v->mem_psram_kb = -1;
    if (S.ui == UI_INFO && !sb_hal_memory(&v->mem_internal_kb, &v->mem_psram_kb)) {
        v->mem_internal_kb = v->mem_psram_kb = -1;
    }
    v->brightness = S.brightness;
    v->battery = S.battery;
    v->charging = S.charging;
    if (S.battery >= 0 && S.battery <= SB_BATTERY_LOW && !S.charging) {
        snprintf(v->status, sizeof(v->status), "%s", sb_text(loc, SB_TXT_BATTERY_LOW));
    } else if (!S.online && S.wifi_radio) { /* Wi-Fi switched off to save power is not a problem */
        snprintf(v->status, sizeof(v->status), "%s", sb_text(loc, SB_TXT_OFFLINE));
    } else {
        v->status[0] = '\0';
    }

    v->wifi_screen = S.wifi_screen;
    snprintf(v->wifi_name, sizeof(v->wifi_name), "%s", S.wifi_name);
    snprintf(v->wifi_note, sizeof(v->wifi_note), "%s", S.wifi_note);
    v->phone = S.phone;
    snprintf(v->phone_name, sizeof(v->phone_name), "%s", S.phone_name);
    snprintf(v->phone_code, sizeof(v->phone_code), "%s", S.phone_code);
    if (S.ui == UI_WIFI || S.ui == UI_INFO) {
        sb_hal_wifi_list(&v->wifi);
        v->net_count = S.wifi_screen == SB_WIFI_SCAN ? sb_hal_wifi_scan_results(v->nets, SB_MAX_NETS) : 0;
    }

    if (S.ringer.state == SB_RINGER_RINGING) {
        v->mode = SB_MODE_RINGING;
    } else if (S.power_ask) {
        v->mode = SB_MODE_POWER_OFF;
    } else if (S.ui == UI_TALK) {
        v->mode = SB_MODE_TALK;
    } else if (S.ui == UI_APP || S.ui == UI_PLUGIN) {
        v->mode = SB_MODE_APP;
    } else if (S.ui == UI_LAUNCHER) {
        v->mode = SB_MODE_LAUNCHER;
    } else if (S.ui == UI_WIFI) {
        v->mode = SB_MODE_WIFI;
    } else if (S.ui == UI_APPS) {
        v->mode = SB_MODE_APPS;
    } else if (S.ui == UI_BRIGHTNESS) {
        v->mode = SB_MODE_BRIGHTNESS;
    } else if (S.ui == UI_INFO) {
        v->mode = SB_MODE_INFO;
    } else if (S.ui == UI_BATTERY) {
        v->mode = SB_MODE_BATTERY;
    } else if (S.config.paired) {
        v->mode = SB_MODE_CLOCK;
    } else {
        v->mode = S.pairing_code[0] ? SB_MODE_PAIRING : SB_MODE_CONNECTING;
    }
}

/* ---- App time: a daily budget for all apps together, set by a parent. Works without network. */

static void save_app_time(void) {
    if (S.app_saved_ms == S.app_used_ms) return;
    char value[48];
    snprintf(value, sizeof(value), "%lld %llu", (long long)S.app_day, (unsigned long long)S.app_used_ms);
    sb_hal_storage_write(KEY_APP_TIME, value);
    S.app_saved_ms = S.app_used_ms;
}

static void load_app_time(void) {
    char value[48];
    long long day;
    unsigned long long used;
    if (sb_hal_storage_read(KEY_APP_TIME, value, sizeof(value)) && sscanf(value, "%lld %llu", &day, &used) == 2) {
        S.app_day = day;
        S.app_used_ms = S.app_saved_ms = used;
    }
}

static void run_app_time(uint64_t now_ms) {
    const uint64_t passed = now_ms - S.app_counted;
    S.app_counted = now_ms;
    if (S.time_known) {
        const int64_t today = sb_minute_key(&S.now) / 1440;
        /* One day back is a changed time zone, not a new day: otherwise switching zones refills the budget. */
        if (today > S.app_day || today < S.app_day - 1) {
            S.app_day = today;
            S.app_used_ms = S.app_saved_ms = 0;
        }
    }
    const bool in_use = (S.ui == UI_APP || S.ui == UI_PLUGIN) && !S.screen_off && !S.app_error[0] &&
                        S.ringer.state != SB_RINGER_RINGING;
    if (in_use && S.config.app_minutes > 0) S.app_used_ms += passed;
    const bool locked = apps_locked();
    if (!in_use || locked || S.app_used_ms - S.app_saved_ms >= SB_APP_TIME_SAVE_MS) save_app_time();
    if (in_use && locked) { /* shows why the app closed */
        sb_core_close_app();
        sb_core_open_apps();
    }
}

/* ---- Lifecycle */

void sb_core_init(void) {
    const sb_draw_t *draw = S.draw;
    sb_app_stop();
    memset(&S, 0, sizeof(S));
    S.draw = draw;
    sb_ringer_init(&S.ringer);
    S.battery = -1;
    S.battery_sent = -100;
    S.brightness = -1;
    S.day_brightness = 100;
    S.power_mode = SB_POWER_AUTO;
    S.power_now = SB_POWER_ON;
    S.on_power = true;
    S.wifi_radio = true; /* the board starts with Wi-Fi on */
    S.runtime_min = -1;
    S.rt_start_pct = -1;
    S.open_plugin = -1;
    sb_plugins_init(&PLUGIN_HOST);
    sb_plugins_set_drawer(draw);
    load_identity();
    load_config();
    use_time_zone();
    char stored[8];
    if (sb_hal_storage_read(KEY_BRIGHTNESS, stored, sizeof(stored))) {
        const int b = atoi(stored);
        if (b >= SB_DAY_BRIGHTNESS_MIN && b <= 100) S.day_brightness = b;
    }
    if (sb_hal_storage_read(KEY_POWER, stored, sizeof(stored))) {
        const int m = atoi(stored);
        if (m >= 0 && m < SB_POWER_COUNT) S.power_mode = (sb_power_t)m;
    }
    load_app_time();
    sb_plugins_config(S.config.plugins, S.config.plugin_count, true);
    sb_core_tick();
}

static const sb_app_env_t *app_env(void) {
    int minutes = -1;
    if (S.time_known && sb_alarm_next(S.config.alarms, S.config.alarm_count, &S.now, &minutes) < 0) minutes = -1;
    S.app_env = (sb_app_env_t){S.now, S.time_known, minutes, S.config.locale, S.config.owner};
    return &S.app_env;
}

static void app_failed(const char *err) {
    snprintf(S.app_error, sizeof(S.app_error), "%.40s %.110s", sb_text(S.config.locale, SB_TXT_APP_ERROR), err);
}

static void plugin_failed(void) {
    snprintf(S.app_error, sizeof(S.app_error), "%s", sb_text(S.config.locale, SB_TXT_PLUGIN_BROKE));
}

/** A newer firmware is installed when nothing is ringing and no alarm is due soon. */
static void maybe_update(void) {
    if (S.ota_started || !S.online || S.config.firmware_url[0] == '\0') return;
    if (strcmp(S.config.firmware_version, SB_FIRMWARE_VERSION) == 0) return;
    if (S.ringer.state != SB_RINGER_IDLE || S.ui != UI_CLOCK) return;
    int minutes = 0;
    if (S.time_known && sb_alarm_next(S.config.alarms, S.config.alarm_count, &S.now, &minutes) >= 0 &&
        minutes < SB_OTA_ALARM_GAP_MIN) {
        return;
    }
    S.ota_started = true;
    sb_hal_log("starting firmware update");
    sb_hal_ota_start(S.config.firmware_url);
}

/** True between night.from and night.to, also across midnight. */
static bool is_night(void) {
    if (!S.config.night.enabled || !S.time_known || S.config.night.from == S.config.night.to) return false;
    const int m = S.now.hour * 60 + S.now.minute;
    const int from = S.config.night.from, to = S.config.night.to;
    return from < to ? (m >= from && m < to) : (m >= from || m < to);
}

/** Day brightness (full unless set lower on the clock), full while ringing, dim at night. */
static void update_brightness(uint64_t now_ms) {
    const bool ringing = S.ringer.state == SB_RINGER_RINGING;
    if (ringing) S.screen_off = false; /* an alarm always shows itself */
    S.dim = is_night() && !ringing && now_ms >= S.wake_until;
    int b = ringing ? 100 : S.day_brightness;
    const bool saving = S.power_now == SB_POWER_SAVER || S.power_now == SB_POWER_SLEEP;
    if (saving && !ringing && b > SB_POWER_DIM) b = SB_POWER_DIM;
    if (S.dim) b = S.config.night.brightness;
    if (ringing) S.dark = false;
    if (S.screen_off || S.dark) b = 0;
    if (b != S.brightness) {
        S.brightness = b;
        sb_hal_display_brightness(b);
    }
}

bool sb_core_touch(void) {
    if (S.screen_off) return false;
    if (S.dark) { /* the first touch only wakes the display */
        S.dark = false;
        S.last_touch = sb_hal_millis();
        update_brightness(S.last_touch);
        return false;
    }
    S.last_touch = sb_hal_millis(); /* screens stay open while someone uses them, also typing */
    S.wake_until = S.last_touch + SB_WAKE_MS;
    return true;
}

static void open_ui(ui_mode_t ui);

/* ---- Power modes */

static sb_power_t resolve_power(void) {
    if (S.power_mode != SB_POWER_AUTO) return S.power_mode;
    if (S.on_power) return SB_POWER_ON;
    if (S.battery >= 0 && S.battery < SB_POWER_AUTO_SLEEP_PERCENT) return SB_POWER_SLEEP;
    return SB_POWER_SAVER;
}

/** Restarts the runtime measurement (new mode, cable in or out). */
static void runtime_reset(uint64_t now_ms) {
    S.rt_start_ms = now_ms;
    S.rt_start_pct = S.battery;
    S.runtime_min = -1;
}

/** Time left from how fast the battery really goes down in this mode: at least 30 min and 2 %. */
static void runtime_update(uint64_t now_ms) {
    if (S.on_power || S.battery < 0 || S.rt_start_pct < 0) {
        S.runtime_min = -1;
        return;
    }
    const int used = S.rt_start_pct - S.battery;
    const uint64_t ms = now_ms - S.rt_start_ms;
    if (used < 0) runtime_reset(now_ms); /* went up: charged meanwhile */
    if (used < 2 || ms < 30u * 60u * 1000u) return;
    S.runtime_min = (int)((uint64_t)S.battery * ms / ((uint64_t)used * 60000u));
}

/** Does the clock need Wi-Fi right now? Always in ON; otherwise for a short sync every 15 minutes,
 *  and while someone uses something that needs the network. */
static bool wifi_needed(uint64_t now_ms) {
    if (S.power_now == SB_POWER_ON) return true;
    if (S.ui == UI_WIFI || S.ui == UI_TALK || S.phone != SB_PHONE_OFF || S.ota_started) return true;
    if (S.update == SB_UPDATE_CHECKING) return true;
    if (now_ms >= S.next_sync) {
        S.sync_start = now_ms;
        S.next_sync = now_ms + SB_POWER_SYNC_MS;
    }
    if (S.online && now_ms - S.online_since > SB_POWER_SYNC_ONLINE_MS && S.online_since >= S.sync_start) {
        S.synced_window = S.sync_start + 1; /* this window is done (+1: a window can start at 0) */
    }
    return now_ms - S.sync_start < SB_POWER_SYNC_MAX_MS && S.synced_window != S.sync_start + 1;
}

static void run_power(uint64_t now_ms) {
    const bool on_power = sb_hal_on_power();
    const sb_power_t now_mode = resolve_power();
    if (on_power != S.on_power || now_mode != S.power_now) {
        S.on_power = on_power;
        S.power_now = resolve_power();
        runtime_reset(now_ms);
        S.next_sync = now_ms; /* a sync right after a change */
    }
    runtime_update(now_ms);
    const bool wifi = wifi_needed(now_ms);
    if (wifi != S.wifi_radio) {
        S.wifi_radio = wifi;
        sb_hal_wifi_power(wifi);
    }
    /* SLEEP: the display goes dark after a while without touch; never while ringing or asking. */
    if (S.power_now == SB_POWER_SLEEP && !S.dark && S.ringer.state == SB_RINGER_IDLE && !S.power_ask &&
        S.phone == SB_PHONE_OFF && now_ms - S.last_touch > SB_POWER_DARK_AFTER_MS) {
        S.dark = true;
        if (S.ui != UI_CLOCK) sb_core_close_app();
    }
    if (S.power_now != SB_POWER_SLEEP) S.dark = false;
}

bool sb_core_can_sleep(void) {
    return (S.dark || S.screen_off) && !S.wifi_radio && S.ringer.state == SB_RINGER_IDLE && !S.ota_started &&
           S.ui == UI_CLOCK && S.phone == SB_PHONE_OFF;
}

void sb_core_open_battery(void) { open_ui(UI_BATTERY); }

void sb_core_set_power_mode(sb_power_t mode) {
    if (mode < 0 || mode >= SB_POWER_COUNT) return;
    S.last_touch = sb_hal_millis();
    if (mode == S.power_mode) return;
    S.power_mode = mode;
    char value[4];
    snprintf(value, sizeof(value), "%d", (int)mode);
    sb_hal_storage_write(KEY_POWER, value);
}

/* ---- Power button */

static void run_button(uint64_t now_ms) {
    const sb_button_t press = sb_hal_power_button();
    if (S.ringer.state == SB_RINGER_RINGING) { /* the alarm has the screen; the button does not stop it */
        S.power_ask = false;
        return;
    }
    if (press == SB_BUTTON_SHORT) {
        if (S.power_ask) {
            S.power_ask = false;
        } else if (S.dark) {
            S.dark = false;
            S.last_touch = now_ms;
        } else {
            S.screen_off = !S.screen_off;
            if (!S.screen_off) S.wake_until = now_ms + SB_WAKE_MS; /* also bright at night, for a moment */
        }
    } else if (press == SB_BUTTON_LONG) {
        S.screen_off = false;
        S.power_ask = true;
        S.power_ask_until = now_ms + SB_POWER_ASK_MS;
    }
    if (S.power_ask && now_ms > S.power_ask_until) S.power_ask = false;
}

void sb_core_power_off_confirm(void) {
    if (!S.power_ask || S.ringer.state == SB_RINGER_RINGING) return;
    S.power_ask = false;
    if (S.ui == UI_TALK) stop_voice();
    sb_app_stop();
    save_app_time();
    sb_hal_power_off(); /* does not come back on boards that can switch off */
}

void sb_core_power_off_cancel(void) { S.power_ask = false; }

static void check_battery(uint64_t now_ms) {
    const bool report_now = S.battery_due && S.online && S.config.paired;
    if (!report_now && S.battery_checked_once && now_ms - S.battery_checked < SB_BATTERY_CHECK_MS) return;
    S.battery_checked = now_ms;
    S.battery_checked_once = true;
    int percent = -1;
    bool charging = false;
    if (!sb_hal_battery(&percent, &charging)) return;
    S.battery = percent < 0 ? 0 : percent > 100 ? 100 : percent;
    S.charging = charging;
    const int diff = S.battery > S.battery_sent ? S.battery - S.battery_sent : S.battery_sent - S.battery;
    if (S.online && S.config.paired && (report_now || diff >= 5 || S.charging != S.charging_sent)) {
        char msg[80];
        snprintf(msg, sizeof(msg), "{\"type\":\"status\",\"battery\":%d,\"charging\":%s}", S.battery,
                 S.charging ? "true" : "false");
        sb_hal_net_send(msg);
        S.battery_sent = S.battery;
        S.charging_sent = S.charging;
        S.battery_due = false;
    }
}

static void run_voice(uint64_t now_ms) {
    if (S.ui != UI_TALK) return;
    if (S.talk == SB_TALK_LISTENING && now_ms - S.voice_since >= SB_VOICE_MAX_MS) sb_core_talk_release();
    if (S.talk == SB_TALK_THINKING && now_ms - S.voice_since >= SB_VOICE_TIMEOUT_MS) {
        sb_hal_voice_cancel();
        S.voice_id++;
        S.talk = SB_TALK_ERROR;
    }
    if (S.talk == SB_TALK_LISTENING || S.talk == SB_TALK_THINKING) S.last_touch = now_ms; /* no idle close meanwhile */
}

static void run_apps(uint64_t now_ms) {
    /* Ringing always wins: the app closes so nothing covers the alarm. */
    if (S.ringer.state == SB_RINGER_RINGING && S.ui != UI_CLOCK) sb_core_close_app();
    const bool phone_busy = S.phone == SB_PHONE_WAITING || S.phone == SB_PHONE_JOINED || S.phone == SB_PHONE_SAVED;
    if (S.ui != UI_CLOCK && !phone_busy && now_ms - S.last_touch > SB_APP_IDLE_MS) sb_core_close_app();
    if (S.ui == UI_PLUGIN && !sb_plugins_loaded(S.open_plugin) && !S.app_error[0]) {
        plugin_failed();
    }
    if (S.ui == UI_APP && sb_app_running() && now_ms - S.last_app_tick >= SB_APP_TICK_MS) {
        S.last_app_tick = now_ms;
        char err[160];
        if (!sb_app_tick(app_env(), err, sizeof(err))) app_failed(err);
    }
}

/** Plugins never load close to an alarm and pause while one rings or snoozes. */
static void run_plugins(uint64_t now_ms) {
    const bool paused = S.ringer.state != SB_RINGER_IDLE;
    int minutes = 0;
    const bool alarm_soon = S.time_known &&
                            sb_alarm_next(S.config.alarms, S.config.alarm_count, &S.now, &minutes) >= 0 &&
                            minutes < SB_PLUGIN_ALARM_GAP_MIN;
    const bool may_load = S.config.paired && now_ms >= SB_PLUGIN_LOAD_DELAY_MS && !alarm_soon;
    sb_plugins_tick(now_ms, may_load, paused);

    if (!S.online || !S.config.paired) return;
    if (S.config.plugin_count == 0 && !sb_plugins_safe_mode() && S.plugin_status[0] == '\0') return;
    char status[sizeof(S.plugin_status)];
    sb_plugins_status_json(status, sizeof(status));
    if (S.plugin_status_due || strcmp(status, S.plugin_status) != 0) {
        sb_hal_net_send(status);
        snprintf(S.plugin_status, sizeof(S.plugin_status), "%s", status);
        S.plugin_status_due = false;
    }
}

void sb_core_tick(void) {
    S.time_known = sb_hal_local_time(&S.now);
    if (!S.time_known) memset(&S.now, 0, sizeof(S.now));
    const uint64_t now_ms = sb_hal_millis();
    handle_ring_event(sb_ringer_tick(&S.ringer, S.config.alarms, S.config.alarm_count, &S.now, S.time_known, now_ms));
    run_apps(now_ms);
    run_app_time(now_ms);
    maybe_update();
    run_button(now_ms);
    run_power(now_ms);
    if (S.update == SB_UPDATE_CHECKING && now_ms - S.update_asked > SB_UPDATE_WAIT_MS) S.update = SB_UPDATE_NO_ANSWER;
    run_phone(now_ms);
    report_wifi();
    run_voice(now_ms);
    run_plugins(now_ms);
    update_brightness(now_ms);
    check_battery(now_ms);
    build_view(&S.now, S.time_known);
}

/* ---- Apps */

void sb_core_set_drawer(const sb_draw_t *draw) {
    S.draw = draw;
    sb_plugins_set_drawer(draw);
}

void sb_core_open_talk(void) {
    if (S.ringer.state == SB_RINGER_RINGING || !S.config.ai_enabled || !S.config.paired) return;
    sb_app_stop();
    S.ui = UI_TALK;
    S.talk = SB_TALK_READY;
    S.talk_note[0] = S.talk_heard[0] = S.talk_text[0] = '\0';
    S.last_touch = sb_hal_millis();
}

void sb_core_talk_press(void) {
    if (S.ui != UI_TALK || S.ringer.state == SB_RINGER_RINGING) return;
    if (S.talk == SB_TALK_LISTENING || S.talk == SB_TALK_THINKING) return;
    if (S.talk == SB_TALK_ANSWER) sb_hal_voice_cancel(); /* stop the spoken answer */
    S.last_touch = sb_hal_millis();
    S.talk_note[0] = '\0';
    if (!S.online) {
        S.talk = SB_TALK_ERROR;
        snprintf(S.talk_note, sizeof(S.talk_note), "%s", sb_text(S.config.locale, SB_TXT_TALK_OFFLINE));
        return;
    }
    if (!sb_hal_voice_start()) {
        S.talk = SB_TALK_ERROR;
        snprintf(S.talk_note, sizeof(S.talk_note), "%s", sb_text(S.config.locale, SB_TXT_TALK_NO_MIC));
        return;
    }
    S.talk = SB_TALK_LISTENING;
    S.voice_since = sb_hal_millis();
}

void sb_core_talk_release(void) {
    if (S.ui != UI_TALK || S.talk != SB_TALK_LISTENING) return;
    sb_voice_request_t req = {.id = ++S.voice_id, .device_id = S.device_id, .secret = S.secret, .locale = S.config.locale};
    if (S.time_known) {
        const unsigned h = (unsigned)S.now.hour % 24u, m = (unsigned)S.now.minute % 60u;
        req.local_time[0] = (char)('0' + h / 10);
        req.local_time[1] = (char)('0' + h % 10);
        req.local_time[2] = ':';
        req.local_time[3] = (char)('0' + m / 10);
        req.local_time[4] = (char)('0' + m % 10);
        req.local_time[5] = '\0';
    }
    S.talk = SB_TALK_THINKING;
    S.voice_since = sb_hal_millis();
    S.last_touch = S.voice_since;
    sb_hal_voice_stop(&req);
}

void sb_core_voice_result(uint32_t id, bool ok, const char *heard, const char *reply) {
    if (S.ui != UI_TALK || S.talk != SB_TALK_THINKING || id != S.voice_id) return; /* too late or cancelled */
    S.last_touch = sb_hal_millis();
    if (!ok) {
        S.talk = SB_TALK_ERROR;
        return;
    }
    snprintf(S.talk_heard, sizeof(S.talk_heard), "%s", heard ? heard : "");
    snprintf(S.talk_text, sizeof(S.talk_text), "%s", reply ? reply : "");
    S.talk = SB_TALK_ANSWER;
}

void sb_core_open_launcher(void) {
    if (S.ringer.state == SB_RINGER_RINGING) return;
    sb_app_stop();
    S.ui = UI_LAUNCHER;
    S.last_touch = sb_hal_millis();
}

static void start_app(const char *id, const char *code) {
    S.ui = UI_APP;
    S.app_error[0] = '\0';
    S.last_touch = S.last_app_tick = sb_hal_millis();
    char err[160];
    if (S.draw) { /* a clean screen, so nothing of the last app shows */
        S.draw->begin();
        S.draw->clear(S.config.theme.colors[SB_COLOR_BACKGROUND]);
        S.draw->end();
    }
    if (!S.draw) {
        app_failed("no screen");
    } else if (!sb_app_start(id, code, S.draw, app_env(), err, sizeof(err))) {
        app_failed(err);
    }
}

static void open_plugin(int slot) {
    S.ui = UI_PLUGIN;
    S.open_plugin = slot;
    S.app_error[0] = '\0';
    S.last_touch = sb_hal_millis();
    if (S.draw) {
        S.draw->begin();
        S.draw->clear(S.config.theme.colors[SB_COLOR_BACKGROUND]);
        S.draw->end();
    }
    if (!sb_plugins_open(slot)) plugin_failed();
}

void sb_core_open_app(int index) {
    if (index < 0 || S.ringer.state == SB_RINGER_RINGING) return;
    if (apps_locked()) {
        sb_core_open_apps();
        return;
    }
    if (index >= S.config.app_count) {
        if (index < S.view.app_count) open_plugin(S.launcher_slots[index - S.config.app_count]);
        return;
    }
    static char code[SB_APP_CODE_MAX + 1];
    char key[16];
    app_key(key, sizeof(key), "a_", S.config.apps[index].id);
    if (!sb_hal_storage_read(key, code, sizeof(code))) {
        S.ui = UI_APP;
        S.last_touch = sb_hal_millis();
        snprintf(S.app_error, sizeof(S.app_error), "%s", sb_text(S.config.locale, SB_TXT_APP_MISSING));
        return;
    }
    start_app(S.config.apps[index].id, code);
}

void sb_core_preview_app(const char *code) {
    start_app("preview0", code);
}

static void stop_voice(void) {
    if (S.talk == SB_TALK_LISTENING || S.talk == SB_TALK_THINKING || S.talk == SB_TALK_ANSWER) sb_hal_voice_cancel();
    S.voice_id++; /* a late answer is ignored */
    S.talk = SB_TALK_READY;
}

void sb_core_close_app(void) {
    if (S.ui == UI_TALK) stop_voice();
    if (S.ui == UI_PLUGIN) sb_plugins_close(S.open_plugin);
    S.open_plugin = -1;
    sb_app_stop();
    S.ui = UI_CLOCK;
    S.app_error[0] = '\0';
    S.wifi_note[0] = '\0';
}

void sb_core_app_tap(int x, int y) {
    S.last_touch = sb_hal_millis();
    if (S.ui == UI_PLUGIN) {
        if (!S.app_error[0] && !sb_plugins_tap(S.open_plugin, x, y)) {
            plugin_failed();
        }
        return;
    }
    if (S.ui != UI_APP || !sb_app_running()) return;
    char err[160];
    if (!sb_app_tap(x, y, app_env(), err, sizeof(err))) app_failed(err);
}

/* ---- Menu and its submenus */

static void open_ui(ui_mode_t ui) {
    if (S.ringer.state == SB_RINGER_RINGING) return;
    sb_app_stop();
    S.ui = ui;
    S.last_touch = sb_hal_millis();
}

void sb_core_open_apps(void) { open_ui(UI_APPS); }

void sb_core_check_update(void) {
    if (S.update == SB_UPDATE_CHECKING || S.update == SB_UPDATE_RUNNING) return;
    S.last_touch = sb_hal_millis();
    if (!S.online || !S.config.paired) {
        S.update = SB_UPDATE_OFFLINE;
        return;
    }
    S.update = SB_UPDATE_CHECKING;
    S.update_asked = sb_hal_millis();
    sb_hal_net_send("{\"type\":\"update_check\"}");
}

/** Installs what the check found, unless an alarm rings or is due soon. */
void sb_core_install_update(void) {
    if (S.update != SB_UPDATE_FOUND || S.ota_started || !S.config.firmware_url[0]) return;
    int minutes = 0;
    if (S.ringer.state != SB_RINGER_IDLE ||
        (S.time_known && sb_alarm_next(S.config.alarms, S.config.alarm_count, &S.now, &minutes) >= 0 &&
         minutes < SB_OTA_ALARM_GAP_MIN)) {
        S.update = SB_UPDATE_LATER;
        return;
    }
    S.ota_started = true;
    S.update = SB_UPDATE_RUNNING;
    sb_hal_log("starting firmware update (asked on the clock)");
    sb_hal_ota_start(S.config.firmware_url);
}
void sb_core_open_brightness(void) { open_ui(UI_BRIGHTNESS); }
void sb_core_open_info(void) {
    open_ui(UI_INFO);
    if (S.update != SB_UPDATE_RUNNING) S.update = SB_UPDATE_IDLE;
}

/** Back to the circle, or to the clock where there is no menu (before pairing). */
void sb_core_back_to_menu(void) {
    if (S.config.paired) {
        sb_core_open_launcher();
    } else {
        sb_core_close_app();
    }
}

void sb_core_set_day_brightness(int percent) {
    if (percent < SB_DAY_BRIGHTNESS_MIN) percent = SB_DAY_BRIGHTNESS_MIN;
    if (percent > 100) percent = 100;
    S.last_touch = sb_hal_millis();
    if (percent == S.day_brightness) return;
    S.day_brightness = percent;
    char value[8];
    snprintf(value, sizeof(value), "%d", percent);
    sb_hal_storage_write(KEY_BRIGHTNESS, value);
    update_brightness(sb_hal_millis()); /* right away, while the finger is on the slider */
}

/* ---- Wi-Fi screens */

static void wifi_screen(sb_wifi_screen_t screen) {
    S.wifi_screen = screen;
    S.wifi_note[0] = '\0';
    S.last_touch = sb_hal_millis();
}

static void wifi_note(sb_text_id_t id) {
    snprintf(S.wifi_note, sizeof(S.wifi_note), "%s", sb_text(S.config.locale, id));
}

void sb_core_open_wifi(void) {
    if (S.ringer.state == SB_RINGER_RINGING) return;
    if (S.ui == UI_TALK) stop_voice();
    if (S.ui == UI_PLUGIN) sb_plugins_close(S.open_plugin);
    S.open_plugin = -1;
    sb_app_stop();
    S.ui = UI_WIFI;
    wifi_screen(SB_WIFI_LIST);
}

void sb_core_wifi_back(void) {
    if (S.ui != UI_WIFI) return;
    switch (S.wifi_screen) {
    case SB_WIFI_LIST: sb_core_back_to_menu(); break;
    case SB_WIFI_PASSWORD: wifi_screen(SB_WIFI_SCAN); break;
    case SB_WIFI_PHONE:
        phone_stop();
        wifi_screen(SB_WIFI_LIST);
        break;
    default: wifi_screen(SB_WIFI_LIST); break;
    }
}

void sb_core_wifi_open_profile(int index) {
    if (S.ui != UI_WIFI) return;
    sb_wifi_list_t list;
    sb_hal_wifi_list(&list);
    if (index < 0 || index >= list.count) return;
    snprintf(S.wifi_name, sizeof(S.wifi_name), "%s", list.names[index]);
    wifi_screen(SB_WIFI_PROFILE);
}

void sb_core_wifi_use(void) {
    if (S.ui != UI_WIFI || S.wifi_screen != SB_WIFI_PROFILE) return;
    if (!sb_hal_wifi_use(S.wifi_name)) {
        wifi_note(SB_TXT_WIFI_FAILED);
        return;
    }
    S.wifi_report_due = true;
    wifi_screen(SB_WIFI_LIST);
}

void sb_core_wifi_forget(void) {
    if (S.ui != UI_WIFI || S.wifi_screen != SB_WIFI_PROFILE) return;
    sb_hal_wifi_remove(S.wifi_name);
    S.wifi_report_due = true;
    wifi_screen(SB_WIFI_LIST);
}

void sb_core_wifi_scan(void) {
    if (S.ui != UI_WIFI) return;
    sb_wifi_list_t list;
    sb_hal_wifi_list(&list);
    if (list.count >= SB_MAX_WIFI) {
        wifi_note(SB_TXT_WIFI_FULL);
        return;
    }
    sb_hal_wifi_scan();
    wifi_screen(SB_WIFI_SCAN);
}

void sb_core_wifi_pick(int index) {
    if (S.ui != UI_WIFI || S.wifi_screen != SB_WIFI_SCAN) return;
    sb_wifi_net_t nets[SB_MAX_NETS];
    const int n = sb_hal_wifi_scan_results(nets, SB_MAX_NETS);
    if (index < 0 || index >= n) return;
    snprintf(S.wifi_name, sizeof(S.wifi_name), "%s", nets[index].name);
    if (nets[index].locked) {
        wifi_screen(SB_WIFI_PASSWORD);
    } else {
        sb_core_wifi_join(""); /* an open network needs no password */
    }
}

void sb_core_wifi_phone(void) {
    if (S.ui != UI_WIFI || S.phone != SB_PHONE_OFF) return;
    wifi_screen(SB_WIFI_PHONE);
    S.phone_since = sb_hal_millis();
    S.phone_name[0] = S.phone_code[0] = '\0';
    if (sb_hal_wifi_phone_start(S.config.locale, S.phone_name, S.phone_code)) {
        S.phone = SB_PHONE_WAITING;
    } else {
        S.phone = SB_PHONE_FAILED;
        sb_hal_wifi_phone_stop();
    }
}

void sb_core_wifi_join(const char *password) {
    if (S.ui != UI_WIFI || !S.wifi_name[0]) return;
    if (!wifi_valid(S.wifi_name, password)) {
        wifi_note(SB_TXT_WIFI_SHORT);
        return;
    }
    if (!sb_hal_wifi_save(S.wifi_name, password)) {
        wifi_note(SB_TXT_WIFI_FULL);
        return;
    }
    sb_hal_wifi_use(S.wifi_name);
    S.wifi_report_due = true;
    wifi_screen(SB_WIFI_LIST);
}

const sb_view_t *sb_core_view(void) {
    return &S.view;
}

const char *sb_core_device_id(void) {
    return S.device_id;
}
