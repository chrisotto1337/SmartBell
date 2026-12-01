#include "sb_text.h"

static const char *const TEXT[2][SB_TXT_COUNT] = {
    [SB_LOCALE_DE] =
        {
            [SB_TXT_CONNECTING] = "Verbinde \xE2\x80\xA6",
            [SB_TXT_PAIR_TITLE] = "Wecker verbinden",
            [SB_TXT_PAIR_HINT] = "Gib diesen Code in der SmartBell-App ein.",
            [SB_TXT_NO_ALARM] = "Kein Wecker gestellt",
            [SB_TXT_ALARM_TODAY] = "Wecker heute um %s",
            [SB_TXT_ALARM_TOMORROW] = "Wecker morgen um %s",
            [SB_TXT_ALARM_DAY] = "Wecker am %s um %s",
            [SB_TXT_SNOOZING] = "Schlummert bis %s",
            [SB_TXT_SNOOZE] = "Schlummern",
            [SB_TXT_STOP] = "Aus",
            [SB_TXT_WAKE_UP] = "Aufwachen!",
            [SB_TXT_OFFLINE] = "Offline",
            [SB_TXT_APPS] = "Apps",
            [SB_TXT_CLOCK] = "Uhr",
            [SB_TXT_APP_ERROR] = "Die App hat einen Fehler:",
            [SB_TXT_APP_MISSING] = "Die App ist noch nicht da. Ist der Wecker verbunden?",
            [SB_TXT_BATTERY_LOW] = "Akku fast leer, bitte laden",
            [SB_TXT_PLUGIN_BROKE] = "Die Erweiterung wurde gestoppt.",
        },
    [SB_LOCALE_EN] =
        {
            [SB_TXT_CONNECTING] = "Connecting \xE2\x80\xA6",
            [SB_TXT_PAIR_TITLE] = "Connect your clock",
            [SB_TXT_PAIR_HINT] = "Enter this code in the SmartBell app.",
            [SB_TXT_NO_ALARM] = "No alarm set",
            [SB_TXT_ALARM_TODAY] = "Alarm today at %s",
            [SB_TXT_ALARM_TOMORROW] = "Alarm tomorrow at %s",
            [SB_TXT_ALARM_DAY] = "Alarm on %s at %s",
            [SB_TXT_SNOOZING] = "Snoozing until %s",
            [SB_TXT_SNOOZE] = "Snooze",
            [SB_TXT_STOP] = "Stop",
            [SB_TXT_WAKE_UP] = "Wake up!",
            [SB_TXT_OFFLINE] = "Offline",
            [SB_TXT_APPS] = "Apps",
            [SB_TXT_CLOCK] = "Clock",
            [SB_TXT_APP_ERROR] = "The app has a problem:",
            [SB_TXT_APP_MISSING] = "The app has not arrived yet. Is the clock connected?",
            [SB_TXT_BATTERY_LOW] = "Battery low, please charge",
            [SB_TXT_PLUGIN_BROKE] = "The add-on was stopped.",
        },
};

static const char *const WEEKDAYS[2][7] = {
    [SB_LOCALE_DE] = {"Montag", "Dienstag", "Mittwoch", "Donnerstag", "Freitag", "Samstag", "Sonntag"},
    [SB_LOCALE_EN] = {"Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"},
};

static const char *const MONTHS[2][12] = {
    [SB_LOCALE_DE] = {"Januar", "Februar", "M\xC3\xA4rz", "April", "Mai", "Juni", "Juli", "August", "September",
                      "Oktober", "November", "Dezember"},
    [SB_LOCALE_EN] = {"January", "February", "March", "April", "May", "June", "July", "August", "September",
                      "October", "November", "December"},
};

const char *sb_text(sb_locale_t locale, sb_text_id_t id) {
    return TEXT[locale == SB_LOCALE_EN][id];
}

const char *sb_weekday_name(sb_locale_t locale, int wday) {
    return WEEKDAYS[locale == SB_LOCALE_EN][(wday - 1 + 7) % 7];
}

const char *sb_month_name(sb_locale_t locale, int month) {
    return MONTHS[locale == SB_LOCALE_EN][(month - 1 + 12) % 12];
}
