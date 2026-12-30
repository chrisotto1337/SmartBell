#pragma once
/*
 * SmartBell core: the part that must never break. It keeps time, stores the
 * alarms, rings, and talks to the server. The board glue calls these
 * functions; the UI reads sb_core_view() and calls the actions.
 */
#include <stdbool.h>

#include "sb_hal.h"
#include "sb_types.h"

/* Raise this to publish an update: once it is on main, CI makes the release and clocks install it. */
#ifndef SB_FIRMWARE_VERSION
#define SB_FIRMWARE_VERSION "0.9.3"
#endif

/** Updates only start when the next alarm is at least this far away. */
#define SB_OTA_ALARM_GAP_MIN 60

typedef enum {
    SB_MODE_CONNECTING, /* not paired yet, waiting for the server */
    SB_MODE_PAIRING,    /* showing the pairing code */
    SB_MODE_CLOCK,      /* normal clock face */
    SB_MODE_RINGING,    /* an alarm is ringing */
    SB_MODE_LAUNCHER,   /* list of installed apps */
    SB_MODE_APP,        /* an app is on screen (or its error) */
    SB_MODE_TALK,       /* talking to Claude */
    SB_MODE_WIFI,       /* Wi-Fi profiles */
    SB_MODE_APPS,       /* list of apps, from the menu */
    SB_MODE_BRIGHTNESS, /* brightness by day */
    SB_MODE_INFO,       /* version, battery, Wi-Fi, memory */
    SB_MODE_POWER_OFF,  /* asks before switching off */
    SB_MODE_BATTERY,    /* battery and power modes */
} sb_mode_t;

/** Power modes on the battery screen. */
typedef enum {
    SB_POWER_AUTO,  /* on a cable ALWAYS_ON, on battery SAVER, below 20 % SLEEP */
    SB_POWER_ON,    /* bright, animations, Wi-Fi always on */
    SB_POWER_SAVER, /* black face, dimmed, no animations, Wi-Fi only to sync */
    SB_POWER_SLEEP, /* like SAVER, and the display goes off after 15 s */
    SB_POWER_COUNT
} sb_power_t;
#define SB_POWER_SYNC_MS (15u * 60u * 1000u) /* Wi-Fi sync in the saving modes */
#define SB_POWER_SYNC_MAX_MS 120000u
#define SB_POWER_SYNC_ONLINE_MS 20000u /* online this long: the sync is done */
#define SB_POWER_DARK_AFTER_MS 15000u
#define SB_POWER_AUTO_SLEEP_PERCENT 20
#define SB_POWER_DIM 40 /* brightness cap in the saving modes */

/** "Check for update" on the info screen. */
typedef enum {
    SB_UPDATE_IDLE,
    SB_UPDATE_CHECKING,
    SB_UPDATE_CURRENT, /* nothing newer */
    SB_UPDATE_FOUND,   /* a newer version, ready to install */
    SB_UPDATE_RUNNING, /* downloading; the clock restarts when done */
    SB_UPDATE_OFFLINE, /* no server connection */
    SB_UPDATE_NO_ANSWER,
    SB_UPDATE_LATER, /* an alarm is due soon */
} sb_update_t;

typedef enum {
    SB_WIFI_LIST,     /* saved profiles */
    SB_WIFI_PROFILE,  /* one profile: connect or delete */
    SB_WIFI_SCAN,     /* networks nearby */
    SB_WIFI_PASSWORD, /* typing the password for a network */
    SB_WIFI_PHONE,    /* set up with a phone through the clock's own hotspot */
} sb_wifi_screen_t;

#define SB_TALK_TEXT_LEN 400
/** Recording stops by itself after this long. */
#define SB_VOICE_MAX_MS 10000u
/** No answer after this long counts as an error. */
#define SB_VOICE_TIMEOUT_MS 30000u

typedef enum {
    SB_TALK_READY,     /* waiting for the button */
    SB_TALK_LISTENING, /* button held, recording */
    SB_TALK_THINKING,  /* sent, waiting for the answer */
    SB_TALK_ANSWER,    /* answer on screen (and spoken by the board) */
    SB_TALK_ERROR,
} sb_talk_t;

/** Everything the screen shows, as ready-made text. */
typedef struct {
    sb_mode_t mode;
    sb_locale_t locale;
    bool online;
    bool time_known;
    int second;        /* 0..59, for the seconds ring */
    char time[8];      /* "06:45" or "--:--" */
    char date[48];     /* "Montag, 1. Dezember" */
    char next[64];     /* "Wecker morgen um 06:45" */
    char snooze[64];   /* "Schlummert bis 06:54", empty if not snoozed */
    char code[12];     /* pairing code */
    char owner[SB_NICK_LEN];
    char ring_title[SB_LABEL_LEN]; /* label of the ringing alarm, or a default */
    sb_theme_t theme;              /* the owner's skin, or the default look */
    int app_count;
    char app_names[SB_MAX_APPS][SB_APP_NAME_LEN];
    bool app_locked;               /* today's app time is used up */
    char apps_title[32];           /* "Apps", or the time left with a limit */
    char app_error[160];           /* set when the open app broke */
    bool night;                    /* night mode: dim, calm face */
    int brightness;                /* 5..100, what the display is set to */
    int battery;                   /* percent, -1 without battery */
    bool charging;
    char status[64];               /* "Akku fast leer", "Offline" or empty */
    bool ai;                       /* "Ask Claude" is offered in the launcher */
    sb_talk_t talk;
    char talk_status[96];          /* what to do or what is happening */
    char talk_heard[160];          /* what Claude understood */
    char talk_text[SB_TALK_TEXT_LEN]; /* Claude's answer */
    sb_wifi_screen_t wifi_screen;
    sb_wifi_list_t wifi;           /* filled while the Wi-Fi screens are open */
    int net_count;                 /* -1 while looking */
    sb_wifi_net_t nets[SB_MAX_NETS];
    char wifi_name[SB_WIFI_NAME_LEN]; /* the profile or network on screen */
    char wifi_note[96];               /* a hint or an error */
    sb_phone_t phone;                 /* hotspot for setting up with a phone */
    char phone_name[SB_WIFI_NAME_LEN];
    char phone_code[SB_PHONE_CODE_LEN];
    int day_brightness;               /* 20..100, set on the clock */
    bool screen_off;                  /* switched off with the power button */
    sb_update_t update;
    char update_version[16];
    sb_power_t power_mode;  /* chosen */
    sb_power_t power_now;   /* in effect (AUTO resolved) */
    bool on_power;          /* cable connected */
    bool saver;             /* dark face, no animations */
    int runtime_min;        /* measured time left on battery, -1 while unknown */
    int mem_internal_kb, mem_psram_kb; /* -1 if unknown, filled on the info screen */
} sb_view_t;

/** Loads identity and stored alarms. Call once at boot, before anything else. */
void sb_core_init(void);

/** Call every 50 to 250 ms. Checks alarms and updates the view. */
void sb_core_tick(void);

/** Network glue reports the connection state and every received text message. */
void sb_core_net_state(bool connected);
void sb_core_net_message(const char *json);

/** Actions from the UI. */
void sb_core_snooze(void);
void sb_core_dismiss(void);

/* ---- Script apps (see sb_app.h) */
#include "sb_app.h"

/** The UI provides the drawing functions for apps. */
void sb_core_set_drawer(const sb_draw_t *draw);
void sb_core_open_launcher(void);
void sb_core_open_app(int index);
void sb_core_close_app(void); /* back to the clock */
void sb_core_app_tap(int x, int y);

/** Talking to Claude: open the screen, hold the button to speak, let go to send. */
void sb_core_open_talk(void);
void sb_core_talk_press(void);
void sb_core_talk_release(void);
/** The board's answer to sb_hal_voice_stop. ok=false: network or server problem. */
void sb_core_voice_result(uint32_t id, bool ok, const char *heard, const char *reply);
/** The menu: a circle of entries around the time. Each submenu goes back to it. */
void sb_core_open_apps(void);
void sb_core_open_brightness(void);
void sb_core_open_info(void);
void sb_core_back_to_menu(void);
/** Battery screen. */
void sb_core_open_battery(void);
void sb_core_set_power_mode(sb_power_t mode);
/** True when the board may put the chip into light sleep for a moment (display dark, nothing to do). */
bool sb_core_can_sleep(void);

/** Info screen: asks the server for a newer firmware, then installs it. */
void sb_core_check_update(void);
void sb_core_install_update(void);
#define SB_UPDATE_WAIT_MS 20000u

/** Brightness by day, kept on the clock. Night mode and ringing keep their own. */
void sb_core_set_day_brightness(int percent);
#define SB_DAY_BRIGHTNESS_MIN 20

/** Wi-Fi: profiles, networks nearby and the password, all on the clock. */
void sb_core_open_wifi(void);
void sb_core_wifi_back(void);
void sb_core_wifi_open_profile(int index);
void sb_core_wifi_use(void);    /* the profile on screen */
void sb_core_wifi_forget(void); /* the profile on screen */
void sb_core_wifi_scan(void);
void sb_core_wifi_pick(int index); /* a network from the scan */
void sb_core_wifi_join(const char *password); /* saves the picked network and connects */
void sb_core_wifi_phone(void); /* opens the hotspot for a phone */
/** The hotspot closes after this long without success. */
#define SB_PHONE_MAX_MS (10u * 60u * 1000u)
/** WPA needs at least this many characters. */
#define SB_WIFI_PASS_MIN 8

/** Runs code straight away without storing it (skin and app editor preview). */
void sb_core_preview_app(const char *code);

/** Apps close after this much time without a tap: a bedside clock should show the time. */
#define SB_APP_IDLE_MS (3u * 60u * 1000u)
#define SB_APP_TICK_MS 250u
/** Used app time is stored this often, so a restart does not give it back. */
#define SB_APP_TIME_SAVE_MS 60000u

/** At night a touch lights the screen up fully for this long. */
#define SB_WAKE_MS 10000u
/** Below this the clock asks to be charged. */
#define SB_BATTERY_LOW 15
#define SB_BATTERY_CHECK_MS 30000u

/** The board reports every touch (also outside buttons), to light up the screen at night. */
/** A touch. False while the screen is switched off: then the touch does nothing. */
bool sb_core_touch(void);

/** Power button: a short press switches the screen off and on, a long one asks
 *  whether to switch the clock off. An alarm always switches the screen on. */
void sb_core_power_off_confirm(void);
void sb_core_power_off_cancel(void);
#define SB_POWER_ASK_MS 15000u

const sb_view_t *sb_core_view(void);

/** Device identity, for the network glue (the id is part of the connection URL). */
const char *sb_core_device_id(void);
