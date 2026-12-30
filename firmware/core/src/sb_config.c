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

static const char *const COLOR_KEYS[SB_COLOR_COUNT] = {
    [SB_COLOR_BACKGROUND] = "background", [SB_COLOR_TIME] = "time",           [SB_COLOR_TEXT] = "text",
    [SB_COLOR_ACCENT] = "accent",         [SB_COLOR_RING] = "ring",           [SB_COLOR_RING_TRACK] = "ringTrack",
    [SB_COLOR_SUN] = "sun",               [SB_COLOR_PATTERN] = "pattern",     [SB_COLOR_ALARM] = "alarm",
    [SB_COLOR_ALARM_TEXT] = "alarmText",  [SB_COLOR_BUTTON] = "button",       [SB_COLOR_BUTTON_TEXT] = "buttonText",
};
static const char *const PATTERN_NAMES[] = {"none", "stars", "dots", "rings", "rays"};
static const char *const SHOW_KEYS[] = {"seconds", "sun", "date", "owner"};

void sb_theme_default(sb_theme_t *t) {
    static const uint32_t DEFAULT_COLORS[SB_COLOR_COUNT] = {
        0x141a3a, 0xeef1fb, 0x9aa3c7, 0xffb547, 0x8ec5ff, 0x1e2652,
        0xffb547, 0x2e3870, 0xffb547, 0x2b1a00, 0x141a3a, 0xeef1fb,
    };
    memcpy(t->colors, DEFAULT_COLORS, sizeof(DEFAULT_COLORS));
    t->pattern = SB_PATTERN_NONE;
    t->time_style = SB_TIME_LIGHT;
    t->show_seconds = t->show_sun = t->show_date = t->show_owner = true;
}

static bool parse_hex(const cJSON *item, uint32_t *out) {
    if (!cJSON_IsString(item)) return false;
    const char *s = item->valuestring;
    if (strlen(s) != 7 || s[0] != '#') return false;
    uint32_t v = 0;
    for (int i = 1; i < 7; i++) {
        const char c = s[i];
        const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0) return false;
        v = (v << 4) | (uint32_t)d;
    }
    *out = v;
    return true;
}

static bool *show_flag(sb_theme_t *t, int i) {
    bool *flags[] = {&t->show_seconds, &t->show_sun, &t->show_date, &t->show_owner};
    return flags[i];
}

static void parse_theme(const cJSON *skin, sb_theme_t *t) {
    sb_theme_default(t);
    if (!cJSON_IsObject(skin)) return;
    const cJSON *colors = cJSON_GetObjectItemCaseSensitive(skin, "colors");
    for (int i = 0; i < SB_COLOR_COUNT; i++) {
        parse_hex(cJSON_GetObjectItemCaseSensitive(colors, COLOR_KEYS[i]), &t->colors[i]);
    }
    const cJSON *pattern = cJSON_GetObjectItemCaseSensitive(skin, "pattern");
    for (int i = 0; cJSON_IsString(pattern) && i < (int)(sizeof(PATTERN_NAMES) / sizeof(*PATTERN_NAMES)); i++) {
        if (strcmp(pattern->valuestring, PATTERN_NAMES[i]) == 0) t->pattern = (sb_pattern_t)i;
    }
    const cJSON *style = cJSON_GetObjectItemCaseSensitive(skin, "timeStyle");
    if (cJSON_IsString(style) && strcmp(style->valuestring, "bold") == 0) t->time_style = SB_TIME_BOLD;
    const cJSON *show = cJSON_GetObjectItemCaseSensitive(skin, "show");
    for (int i = 0; i < 4; i++) {
        const cJSON *flag = cJSON_GetObjectItemCaseSensitive(show, SHOW_KEYS[i]);
        if (cJSON_IsBool(flag)) *show_flag(t, i) = cJSON_IsTrue(flag);
    }
}

static void add_theme(cJSON *root, sb_theme_t *t) {
    cJSON *skin = cJSON_AddObjectToObject(root, "skin");
    cJSON *colors = cJSON_AddObjectToObject(skin, "colors");
    for (int i = 0; i < SB_COLOR_COUNT; i++) {
        char hex[8];
        snprintf(hex, sizeof(hex), "#%06x", (unsigned)(t->colors[i] & 0xffffff));
        cJSON_AddStringToObject(colors, COLOR_KEYS[i], hex);
    }
    cJSON_AddStringToObject(skin, "pattern", PATTERN_NAMES[t->pattern]);
    cJSON_AddStringToObject(skin, "timeStyle", t->time_style == SB_TIME_BOLD ? "bold" : "light");
    cJSON *show = cJSON_AddObjectToObject(skin, "show");
    for (int i = 0; i < 4; i++) cJSON_AddBoolToObject(show, SHOW_KEYS[i], *show_flag(t, i));
}

void sb_night_default(sb_config_t *c) {
    c->night.enabled = true;
    c->night.from = 19 * 60 + 30;
    c->night.to = 6 * 60 + 30;
    c->night.brightness = 15;
}

static void parse_night(const cJSON *night, sb_config_t *c) {
    sb_night_default(c);
    if (!cJSON_IsObject(night)) return;
    c->night.enabled = !cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(night, "enabled"));
    uint8_t h, m;
    const cJSON *from = cJSON_GetObjectItemCaseSensitive(night, "from");
    const cJSON *to = cJSON_GetObjectItemCaseSensitive(night, "to");
    if (cJSON_IsString(from) && parse_time(from->valuestring, &h, &m)) c->night.from = (uint16_t)(h * 60 + m);
    if (cJSON_IsString(to) && parse_time(to->valuestring, &h, &m)) c->night.to = (uint16_t)(h * 60 + m);
    const cJSON *b = cJSON_GetObjectItemCaseSensitive(night, "brightness");
    if (cJSON_IsNumber(b)) c->night.brightness = (uint8_t)(b->valueint < 5 ? 5 : b->valueint > 100 ? 100 : b->valueint);
}

/** Letters, then an offset and optional changeover dates. Anything else would silently mean UTC. */
static bool is_time_zone(const char *s) {
    const size_t len = strlen(s);
    size_t name = 0;
    while ((s[name] >= 'A' && s[name] <= 'Z') || (s[name] >= 'a' && s[name] <= 'z')) name++;
    if (len >= SB_TIME_ZONE_LEN || name < 3) return false;
    const char *offset = s + name + (s[name] == '-' || s[name] == '+');
    if (*offset < '0' || *offset > '9') return false;
    return strspn(offset, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789,./:+-") == strlen(offset);
}

static bool is_hex(const char *s, size_t len) {
    if (strlen(s) != len) return false;
    for (size_t i = 0; i < len; i++) {
        const char c = s[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    }
    return true;
}

static bool is_plugin_name(const char *s) {
    const size_t n = strlen(s);
    if (n < 2 || n >= SB_PLUGIN_NAME_LEN) return false;
    for (size_t i = 0; i < n; i++) {
        const char c = s[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')) return false;
    }
    return true;
}

/** Only well-formed entries; the board checks the signature before anything runs. */
static bool parse_plugin(const cJSON *item, sb_plugin_ref_t *p) {
    memset(p, 0, sizeof(*p));
    const cJSON *name = cJSON_GetObjectItemCaseSensitive(item, "name");
    const cJSON *version = cJSON_GetObjectItemCaseSensitive(item, "version");
    const cJSON *url = cJSON_GetObjectItemCaseSensitive(item, "url");
    const cJSON *sha = cJSON_GetObjectItemCaseSensitive(item, "sha256");
    const cJSON *sig = cJSON_GetObjectItemCaseSensitive(item, "signature");
    if (!cJSON_IsString(name) || !is_plugin_name(name->valuestring)) return false;
    if (!cJSON_IsString(version) || strlen(version->valuestring) == 0 ||
        strlen(version->valuestring) >= SB_PLUGIN_VERSION_LEN) {
        return false;
    }
    if (!cJSON_IsString(url) || strncmp(url->valuestring, "https://", 8) != 0 ||
        strlen(url->valuestring) >= SB_PLUGIN_URL_LEN) {
        return false;
    }
    if (!cJSON_IsString(sha) || !is_hex(sha->valuestring, 64)) return false;
    if (!cJSON_IsString(sig) || !is_hex(sig->valuestring, 128)) return false;
    copy_str(p->name, sizeof(p->name), name, "");
    copy_str(p->version, sizeof(p->version), version, "");
    copy_str(p->title, sizeof(p->title), cJSON_GetObjectItemCaseSensitive(item, "title"), p->name);
    copy_str(p->url, sizeof(p->url), url, "");
    copy_str(p->sha256, sizeof(p->sha256), sha, "");
    copy_str(p->signature, sizeof(p->signature), sig, "");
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
    parse_theme(cJSON_GetObjectItemCaseSensitive(root, "skin"), &out->theme);
    parse_night(cJSON_GetObjectItemCaseSensitive(root, "night"), out);
    const cJSON *zone = cJSON_GetObjectItemCaseSensitive(root, "timeZone");
    if (cJSON_IsString(zone) && is_time_zone(zone->valuestring)) {
        copy_str(out->time_zone, sizeof(out->time_zone), zone, "");
    }
    out->ai_enabled = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(root, "ai"), "enabled"));
    const cJSON *fw = cJSON_GetObjectItemCaseSensitive(root, "firmware");
    const cJSON *fw_version = cJSON_GetObjectItemCaseSensitive(fw, "version");
    const cJSON *fw_url = cJSON_GetObjectItemCaseSensitive(fw, "url");
    if (cJSON_IsString(fw_version) && cJSON_IsString(fw_url) && strncmp(fw_url->valuestring, "https://", 8) == 0 &&
        strlen(fw_url->valuestring) < sizeof(out->firmware_url)) {
        copy_str(out->firmware_version, sizeof(out->firmware_version), fw_version, "");
        copy_str(out->firmware_url, sizeof(out->firmware_url), fw_url, "");
    }

    const cJSON *minutes = cJSON_GetObjectItemCaseSensitive(root, "appMinutes");
    if (cJSON_IsNumber(minutes) && minutes->valueint > 0) {
        out->app_minutes = minutes->valueint < 1440 ? minutes->valueint : 1440;
    }

    const cJSON *app;
    cJSON_ArrayForEach(app, cJSON_GetObjectItemCaseSensitive(root, "apps")) {
        if (out->app_count >= SB_MAX_APPS) break;
        const cJSON *id = cJSON_GetObjectItemCaseSensitive(app, "id");
        const cJSON *version = cJSON_GetObjectItemCaseSensitive(app, "version");
        if (!cJSON_IsString(id) || strlen(id->valuestring) < 8) continue;
        copy_str(out->apps[out->app_count].id, SB_ID_LEN, id, "");
        copy_str(out->apps[out->app_count].name, SB_APP_NAME_LEN, cJSON_GetObjectItemCaseSensitive(app, "name"), "App");
        out->apps[out->app_count].version = cJSON_IsNumber(version) ? (int64_t)version->valuedouble : 0;
        out->app_count++;
    }
    const cJSON *plugin;
    cJSON_ArrayForEach(plugin, cJSON_GetObjectItemCaseSensitive(root, "plugins")) {
        if (out->plugin_count >= SB_MAX_PLUGINS) break;
        if (parse_plugin(plugin, &out->plugins[out->plugin_count])) out->plugin_count++;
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
    sb_theme_t theme = c->theme;
    add_theme(root, &theme);
    cJSON *night = cJSON_AddObjectToObject(root, "night");
    char from[8], to[8];
    snprintf(from, sizeof(from), "%02u:%02u", (c->night.from / 60u) % 24u, c->night.from % 60u);
    snprintf(to, sizeof(to), "%02u:%02u", (c->night.to / 60u) % 24u, c->night.to % 60u);
    cJSON_AddBoolToObject(night, "enabled", c->night.enabled);
    cJSON_AddStringToObject(night, "from", from);
    cJSON_AddStringToObject(night, "to", to);
    cJSON_AddNumberToObject(night, "brightness", c->night.brightness);
    if (c->time_zone[0]) cJSON_AddStringToObject(root, "timeZone", c->time_zone);
    cJSON_AddBoolToObject(cJSON_AddObjectToObject(root, "ai"), "enabled", c->ai_enabled);
    if (c->app_minutes > 0) cJSON_AddNumberToObject(root, "appMinutes", c->app_minutes);
    cJSON *apps = cJSON_AddArrayToObject(root, "apps");
    for (int i = 0; i < c->app_count; i++) {
        cJSON *item = cJSON_CreateObject();
        cJSON_AddStringToObject(item, "id", c->apps[i].id);
        cJSON_AddStringToObject(item, "name", c->apps[i].name);
        cJSON_AddNumberToObject(item, "version", (double)c->apps[i].version);
        cJSON_AddItemToArray(apps, item);
    }
    cJSON *plugins = cJSON_AddArrayToObject(root, "plugins");
    for (int i = 0; i < c->plugin_count; i++) {
        const sb_plugin_ref_t *p = &c->plugins[i];
        cJSON *item = cJSON_CreateObject();
        cJSON_AddStringToObject(item, "name", p->name);
        cJSON_AddStringToObject(item, "version", p->version);
        cJSON_AddStringToObject(item, "title", p->title);
        cJSON_AddStringToObject(item, "url", p->url);
        cJSON_AddStringToObject(item, "sha256", p->sha256);
        cJSON_AddStringToObject(item, "signature", p->signature);
        cJSON_AddItemToArray(plugins, item);
    }
    const bool ok = cJSON_PrintPreallocated(root, buf, (int)len, false);
    cJSON_Delete(root);
    return ok;
}
