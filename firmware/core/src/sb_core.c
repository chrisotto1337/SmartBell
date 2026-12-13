#include "sb_core.h"

#include <stdio.h>
#include <string.h>

#include "cJSON.h"
#include "sb_alarm.h"
#include "sb_config.h"
#include "sb_hal.h"
#include "sb_text.h"

#define KEY_ID "dev_id"
#define KEY_SECRET "dev_secret"
#define KEY_CONFIG "config"
#define CONFIG_JSON_MAX 8192

static struct {
    char device_id[40];
    char secret[72];
    sb_config_t config;
    sb_ringer_t ringer;
    bool online;
    char pairing_code[12];
    sb_view_t view;
} S;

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
    if (sb_hal_storage_read(KEY_CONFIG, json, sizeof(json)) && !sb_config_parse(json, &S.config)) {
        sb_hal_log("stored config is broken, ignoring it");
        memset(&S.config, 0, sizeof(S.config));
        S.config.locale = sb_hal_default_locale();
        sb_theme_default(&S.config.theme);
    }
}

/* ---- Messages to the server */

static void send_hello(void) {
    char msg[512];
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

static void handle_ring_event(sb_ring_event_t event) {
    switch (event) {
    case SB_RING_STARTED:
    case SB_RING_RESUMED:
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

/* ---- Incoming messages */

void sb_core_net_state(bool connected) {
    S.online = connected;
    if (connected) send_hello();
}

static void apply_config(const cJSON *config) {
    char *json = cJSON_PrintUnformatted(config);
    if (!json) return;
    sb_config_t next;
    if (sb_config_parse(json, &next)) {
        S.config = next;
        S.pairing_code[0] = '\0';
        save_config();
    }
    cJSON_free(json);
}

static void unpair(void) {
    sb_core_dismiss();
    sb_hal_storage_erase(KEY_CONFIG);
    load_config();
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
    }
    cJSON_Delete(msg);
}

/* ---- View */

static void format_hhmm(char *out, size_t len, int hour, int minute) {
    snprintf(out, len, "%02d:%02d", hour, minute);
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

    if (S.ringer.state == SB_RINGER_RINGING) {
        v->mode = SB_MODE_RINGING;
    } else if (S.config.paired) {
        v->mode = SB_MODE_CLOCK;
    } else {
        v->mode = S.pairing_code[0] ? SB_MODE_PAIRING : SB_MODE_CONNECTING;
    }
}

/* ---- Lifecycle */

void sb_core_init(void) {
    memset(&S, 0, sizeof(S));
    sb_ringer_init(&S.ringer);
    load_identity();
    load_config();
    sb_core_tick();
}

void sb_core_tick(void) {
    sb_time_t now;
    const bool known = sb_hal_local_time(&now);
    if (!known) memset(&now, 0, sizeof(now));
    handle_ring_event(sb_ringer_tick(&S.ringer, S.config.alarms, S.config.alarm_count, &now, known, sb_hal_millis()));
    build_view(&now, known);
}

const sb_view_t *sb_core_view(void) {
    return &S.view;
}

const char *sb_core_device_id(void) {
    return S.device_id;
}
