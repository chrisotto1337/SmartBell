#pragma once
/*
 * SmartBell core: shared types. Plain C11, no platform headers, so the same
 * code builds for the ESP32-S3, the browser simulator and host tests.
 */
#include <stdbool.h>
#include <stdint.h>

#define SB_MAX_ALARMS 16
#define SB_ID_LEN 40
#define SB_SOUND_LEN 16
#define SB_LABEL_LEN 48
#define SB_MAX_APPS 4
#define SB_APP_NAME_LEN 64
#define SB_TIME_ZONE_LEN 48
#define SB_NICK_LEN 100 /* 24 characters, up to 4 bytes each in UTF-8 */

/** Local wall-clock time, already converted to the device's time zone. */
typedef struct {
    int year;   /* e.g. 2026 */
    int month;  /* 1..12 */
    int day;    /* 1..31 */
    int wday;   /* 1 = Monday .. 7 = Sunday (ISO 8601) */
    int hour;   /* 0..23 */
    int minute; /* 0..59 */
    int second; /* 0..59 */
} sb_time_t;

/** Weekday bits: bit 0 = Monday .. bit 6 = Sunday. 0 means "once". */
typedef uint8_t sb_days_t;

typedef struct {
    char id[SB_ID_LEN];
    uint8_t hour;
    uint8_t minute;
    sb_days_t days;
    bool enabled;
    uint8_t snooze_minutes; /* 1..30 */
    char sound[SB_SOUND_LEN];
    char label[SB_LABEL_LEN];
} sb_alarm_t;

typedef enum { SB_LOCALE_DE = 0, SB_LOCALE_EN = 1 } sb_locale_t;

/* ---- Skins: colors and simple choices only, see docs/SKINS.md. */

typedef enum {
    SB_COLOR_BACKGROUND,
    SB_COLOR_TIME,
    SB_COLOR_TEXT,
    SB_COLOR_ACCENT,
    SB_COLOR_RING,
    SB_COLOR_RING_TRACK,
    SB_COLOR_SUN,
    SB_COLOR_PATTERN,
    SB_COLOR_ALARM,
    SB_COLOR_ALARM_TEXT,
    SB_COLOR_BUTTON,
    SB_COLOR_BUTTON_TEXT,
    SB_COLOR_COUNT
} sb_color_id_t;

typedef enum { SB_PATTERN_NONE, SB_PATTERN_STARS, SB_PATTERN_DOTS, SB_PATTERN_RINGS, SB_PATTERN_RAYS } sb_pattern_t;
typedef enum { SB_TIME_LIGHT, SB_TIME_BOLD } sb_time_style_t;

typedef struct {
    uint32_t colors[SB_COLOR_COUNT]; /* 0xRRGGBB */
    sb_pattern_t pattern;
    sb_time_style_t time_style;
    bool show_seconds;
    bool show_sun;
    bool show_date;
    bool show_owner;
} sb_theme_t;

/* ---- Plugins, see sb_plugin.h */
#define SB_MAX_PLUGINS 4
#define SB_PLUGIN_NAME_LEN 32
#define SB_PLUGIN_VERSION_LEN 16
#define SB_PLUGIN_TITLE_LEN 48
#define SB_PLUGIN_URL_LEN 200
#define SB_PLUGIN_SHA_LEN 65 /* 64 hex characters */
#define SB_PLUGIN_SIG_LEN 129 /* r || s, 128 hex characters */

/** A plugin the server approved for this clock. The board checks the signature. */
typedef struct {
    char name[SB_PLUGIN_NAME_LEN];
    char version[SB_PLUGIN_VERSION_LEN];
    char title[SB_PLUGIN_TITLE_LEN];
    char url[SB_PLUGIN_URL_LEN];
    char sha256[SB_PLUGIN_SHA_LEN];
    char signature[SB_PLUGIN_SIG_LEN];
} sb_plugin_ref_t;

/** Everything the server tells the device. Stored on the device so alarms work offline. */
typedef struct {
    bool paired;
    char owner[SB_NICK_LEN];
    sb_locale_t locale;
    int64_t version;
    int alarm_count;
    sb_alarm_t alarms[SB_MAX_ALARMS];
    sb_theme_t theme;
    int app_count;
    struct {
        char id[SB_ID_LEN];
        char name[SB_APP_NAME_LEN];
        int64_t version;
    } apps[SB_MAX_APPS];
    int app_minutes; /* daily budget for all apps together, set by a parent; 0: no limit */
    struct {
        bool enabled;
        uint16_t from, to;  /* minutes after midnight, the night may cross midnight */
        uint8_t brightness; /* 5..100 percent while it is night */
    } night;
    char time_zone[SB_TIME_ZONE_LEN]; /* POSIX rule such as "WET0WEST,M3.5.0/1,M10.5.0", empty: the board's own */
    bool ai_enabled; /* a parent allowed talking to Claude on this clock */
    int plugin_count;
    sb_plugin_ref_t plugins[SB_MAX_PLUGINS];
    char firmware_version[16]; /* offered by the server, empty if none */
    char firmware_url[200];
} sb_config_t;
