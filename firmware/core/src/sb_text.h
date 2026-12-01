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
    SB_TXT_COUNT
} sb_text_id_t;

const char *sb_text(sb_locale_t locale, sb_text_id_t id);
const char *sb_weekday_name(sb_locale_t locale, int wday); /* 1 = Monday */
const char *sb_month_name(sb_locale_t locale, int month);  /* 1 = January */
