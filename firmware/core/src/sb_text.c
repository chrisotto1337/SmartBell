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
            [SB_TXT_TALK] = "Frag Claude",
            [SB_TXT_TALK_HOLD] = "Halte den Knopf und sprich",
            [SB_TXT_TALK_LISTENING] = "Ich höre zu …",
            [SB_TXT_TALK_THINKING] = "Ich denke nach …",
            [SB_TXT_TALK_AGAIN] = "Noch eine Frage? Knopf halten",
            [SB_TXT_TALK_ERROR] = "Das hat nicht geklappt. Versuch es noch einmal.",
            [SB_TXT_TALK_OFFLINE] = "Dafür muss der Wecker im WLAN sein.",
            [SB_TXT_TALK_NO_MIC] = "Dieser Wecker hat kein Mikrofon.",
            [SB_TXT_TALK_AI_NOTE] = "Claude ist eine KI, kein Mensch.",
            [SB_TXT_WIFI] = "WLAN",
            [SB_TXT_WIFI_ADD] = "Netz hinzufügen",
            [SB_TXT_WIFI_NEARBY] = "Netz wählen",
            [SB_TXT_WIFI_SEARCHING] = "Suche Netze …",
            [SB_TXT_WIFI_NONE_FOUND] = "Kein Netz gefunden.",
            [SB_TXT_WIFI_SEARCH_AGAIN] = "Neu suchen",
            [SB_TXT_WIFI_CONNECTED] = "Verbunden",
            [SB_TXT_WIFI_CONNECTING] = "Verbindet …",
            [SB_TXT_WIFI_NOT_CONNECTED] = "Gespeichert",
            [SB_TXT_WIFI_USE] = "Verbinden",
            [SB_TXT_WIFI_FORGET] = "Löschen",
            [SB_TXT_WIFI_BACK] = "Zurück",
            [SB_TXT_WIFI_PASSWORD] = "Passwort",
            [SB_TXT_WIFI_FULL] = "Schon 10 Netze gespeichert. Lösche zuerst eins.",
            [SB_TXT_WIFI_EMPTY] = "Noch kein WLAN gespeichert.",
            [SB_TXT_WIFI_SHORT] = "Mindestens 8 Zeichen.",
            [SB_TXT_WIFI_FAILED] = "Das hat nicht geklappt.",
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
            [SB_TXT_TALK] = "Ask Claude",
            [SB_TXT_TALK_HOLD] = "Hold the button and talk",
            [SB_TXT_TALK_LISTENING] = "Listening …",
            [SB_TXT_TALK_THINKING] = "Thinking …",
            [SB_TXT_TALK_AGAIN] = "Another question? Hold the button",
            [SB_TXT_TALK_ERROR] = "That did not work. Please try again.",
            [SB_TXT_TALK_OFFLINE] = "The clock needs Wi-Fi for this.",
            [SB_TXT_TALK_NO_MIC] = "This clock has no microphone.",
            [SB_TXT_TALK_AI_NOTE] = "Claude is an AI, not a person.",
            [SB_TXT_WIFI] = "Wi-Fi",
            [SB_TXT_WIFI_ADD] = "Add network",
            [SB_TXT_WIFI_NEARBY] = "Choose network",
            [SB_TXT_WIFI_SEARCHING] = "Looking for networks …",
            [SB_TXT_WIFI_NONE_FOUND] = "No network found.",
            [SB_TXT_WIFI_SEARCH_AGAIN] = "Look again",
            [SB_TXT_WIFI_CONNECTED] = "Connected",
            [SB_TXT_WIFI_CONNECTING] = "Connecting …",
            [SB_TXT_WIFI_NOT_CONNECTED] = "Saved",
            [SB_TXT_WIFI_USE] = "Connect",
            [SB_TXT_WIFI_FORGET] = "Delete",
            [SB_TXT_WIFI_BACK] = "Back",
            [SB_TXT_WIFI_PASSWORD] = "Password",
            [SB_TXT_WIFI_FULL] = "10 networks saved already. Delete one first.",
            [SB_TXT_WIFI_EMPTY] = "No Wi-Fi saved yet.",
            [SB_TXT_WIFI_SHORT] = "At least 8 characters.",
            [SB_TXT_WIFI_FAILED] = "That did not work.",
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
