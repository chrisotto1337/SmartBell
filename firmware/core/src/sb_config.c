#include "sb_config.h"

#include <stdio.h>
#include <string.h>

#include "cJSON.h"

static void copy_str(char *dst, size_t size, const cJSON *item, const char *fallback) {
    const char *src = cJSON_IsString(item) ? item->valuestring : fallback;
    strncpy(dst, src, size - 1);
    dst[size - 1] = '\0';
}

static bool parse_time(const char *s, uint8_t *hour, uint8_t *minute) {
    int h, m;
    if (!s || sscanf(s, "%2d:%2d", &h, &m) != 2) return false;
    if (h < 0 || h > 23 || m < 0 || m > 59) return false;
    *hour = (uint8_t)h;
    *minute = (uint8_t)m;
    return true;
}

static bool parse_alarm(const cJSON *item, sb_alarm_t *a) {
    memset(a, 0, sizeof(*a));
    const cJSON *id = cJSON_GetObjectItemCaseSensitive(item, "id");
    const cJSON *time = cJSON_GetObjectItemCaseSensitive(item, "time");
    if (!cJSON_IsString(id) || id->valuestring[0] == '\0') return false;
    if (!cJSON_IsString(time) || !parse_time(time->valuestring, &a->hour, &a->minute)) return false;
    copy_str(a->id, sizeof(a->id), id, "");

    const cJSON *days = cJSON_GetObjectItemCaseSensitive(item, "days");
    a->days = cJSON_IsNumber(days) ? (sb_days_t)(days->valueint & 0x7f) : 0;
    a->enabled = !cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(item, "enabled"));

    const cJSON *snooze = cJSON_GetObjectItemCaseSensitive(item, "snooze");
    int s = cJSON_IsNumber(snooze) ? snooze->valueint : 9;
    a->snooze_minutes = (uint8_t)(s < 1 ? 1 : s > 30 ? 30 : s);

    copy_str(a->sound, sizeof(a->sound), cJSON_GetObjectItemCaseSensitive(item, "sound"), "chime");
    copy_str(a->label, sizeof(a->label), cJSON_GetObjectItemCaseSensitive(item, "label"), "");
    return true;
}

bool sb_config_parse(const char *json, sb_config_t *out) {
    cJSON *root = cJSON_Parse(json);
    if (!cJSON_IsObject(root)) {
        cJSON_Delete(root);
        return false;
    }
    memset(out, 0, sizeof(*out));
    out->paired = true;
    copy_str(out->owner, sizeof(out->owner), cJSON_GetObjectItemCaseSensitive(root, "owner"), "");
    const cJSON *locale = cJSON_GetObjectItemCaseSensitive(root, "locale");
    out->locale = cJSON_IsString(locale) && strcmp(locale->valuestring, "en") == 0 ? SB_LOCALE_EN : SB_LOCALE_DE;
    const cJSON *version = cJSON_GetObjectItemCaseSensitive(root, "version");
    out->version = cJSON_IsNumber(version) ? (int64_t)version->valuedouble : 0;

    const cJSON *alarm;
    cJSON_ArrayForEach(alarm, cJSON_GetObjectItemCaseSensitive(root, "alarms")) {
        if (out->alarm_count >= SB_MAX_ALARMS) break;
        if (parse_alarm(alarm, &out->alarms[out->alarm_count])) out->alarm_count++;
    }
    cJSON_Delete(root);
    return true;
}

bool sb_config_to_json(const sb_config_t *c, char *buf, size_t len) {
    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "owner", c->owner);
    cJSON_AddStringToObject(root, "locale", c->locale == SB_LOCALE_EN ? "en" : "de");
    cJSON_AddNumberToObject(root, "version", (double)c->version);
    cJSON *alarms = cJSON_AddArrayToObject(root, "alarms");
    for (int i = 0; i < c->alarm_count; i++) {
        const sb_alarm_t *a = &c->alarms[i];
        char time[8];
        snprintf(time, sizeof(time), "%02u:%02u", a->hour % 24u, a->minute % 60u);
        cJSON *item = cJSON_CreateObject();
        cJSON_AddStringToObject(item, "id", a->id);
        cJSON_AddStringToObject(item, "time", time);
        cJSON_AddNumberToObject(item, "days", a->days);
        cJSON_AddBoolToObject(item, "enabled", a->enabled);
        cJSON_AddNumberToObject(item, "snooze", a->snooze_minutes);
        cJSON_AddStringToObject(item, "sound", a->sound);
        cJSON_AddStringToObject(item, "label", a->label);
        cJSON_AddItemToArray(alarms, item);
    }
    const bool ok = cJSON_PrintPreallocated(root, buf, (int)len, false);
    cJSON_Delete(root);
    return ok;
}
