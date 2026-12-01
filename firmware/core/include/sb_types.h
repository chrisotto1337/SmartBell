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

/** Everything the server tells the device. Stored on the device so alarms work offline. */
typedef struct {
    bool paired;
    char owner[SB_NICK_LEN];
    sb_locale_t locale;
    int64_t version;
    int alarm_count;
    sb_alarm_t alarms[SB_MAX_ALARMS];
} sb_config_t;
