#pragma once
/* Device texts in German and English. */
#include "sb_types.h"

typedef enum {
    SB_TXT_CONNECTING,
    SB_TXT_PAIR_TITLE,
    SB_TXT_PAIR_HINT,
    SB_TXT_NO_ALARM,
    SB_TXT_ALARM_TODAY,    /* %s = time */
    SB_TXT_ALARM_TOMORROW, /* %s = time */
    SB_TXT_ALARM_DAY,      /* %s = weekday, %s = time */
    SB_TXT_SNOOZING,       /* %s = time */
    SB_TXT_SNOOZE,
    SB_TXT_STOP,
    SB_TXT_WAKE_UP,
    SB_TXT_OFFLINE,
    SB_TXT_APPS,
    SB_TXT_CLOCK,
    SB_TXT_APP_ERROR,
    SB_TXT_APP_MISSING,
    SB_TXT_BATTERY_LOW,
    SB_TXT_PLUGIN_BROKE,
    SB_TXT_TALK,
    SB_TXT_TALK_HOLD,
    SB_TXT_TALK_LISTENING,
    SB_TXT_TALK_THINKING,
    SB_TXT_TALK_AGAIN,
    SB_TXT_TALK_ERROR,
    SB_TXT_TALK_OFFLINE,
    SB_TXT_TALK_NO_MIC,
    SB_TXT_TALK_AI_NOTE,
    SB_TXT_WIFI,
    SB_TXT_WIFI_ADD,
    SB_TXT_WIFI_NEARBY,
    SB_TXT_WIFI_SEARCHING,
    SB_TXT_WIFI_NONE_FOUND,
    SB_TXT_WIFI_SEARCH_AGAIN,
    SB_TXT_WIFI_CONNECTED,
    SB_TXT_WIFI_CONNECTING,
    SB_TXT_WIFI_NOT_CONNECTED,
    SB_TXT_WIFI_USE,
    SB_TXT_WIFI_FORGET,
    SB_TXT_WIFI_BACK,
    SB_TXT_WIFI_PASSWORD,
    SB_TXT_WIFI_FULL,
    SB_TXT_WIFI_EMPTY,
    SB_TXT_WIFI_SHORT,
    SB_TXT_WIFI_FAILED,
    SB_TXT_MENU_TALK,
    SB_TXT_MENU_CLOSE,
    SB_TXT_APPS_NONE,
    SB_TXT_BRIGHTNESS,
    SB_TXT_BRIGHTNESS_NIGHT,
    SB_TXT_INFO,
    SB_TXT_INFO_VERSION,
    SB_TXT_INFO_BATTERY,
    SB_TXT_INFO_NO_BATTERY,
    SB_TXT_INFO_CHARGING,
    SB_TXT_INFO_SERVER,
    SB_TXT_INFO_ONLINE,
    SB_TXT_INFO_OFFLINE,
    SB_TXT_INFO_MEMORY,
    SB_TXT_INFO_NONE,
    SB_TXT_WIFI_HERE,
    SB_TXT_WIFI_WITH_PHONE,
    SB_TXT_PHONE_SCAN,
    SB_TXT_PHONE_OR,
    SB_TXT_PHONE_JOINED,
    SB_TXT_PHONE_SAVED,
    SB_TXT_PHONE_FAILED,
    SB_TXT_PHONE_TIMEOUT,
    SB_TXT_COUNT
} sb_text_id_t;

const char *sb_text(sb_locale_t locale, sb_text_id_t id);
const char *sb_weekday_name(sb_locale_t locale, int wday); /* 1 = Monday */
const char *sb_month_name(sb_locale_t locale, int month);  /* 1 = January */
