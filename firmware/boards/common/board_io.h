#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "driver/i2c_master.h"
#include "lvgl.h"

/* Shared I2C bus: touch, ES8311, ES7210. */
extern i2c_master_bus_handle_t board_i2c;

/** Display over QSPI (CO5300) with LVGL. Returns the LVGL display. */
lv_display_t *display_init(void);

/** Display brightness 1..100 percent. */
void display_brightness(int percent);

/** Battery level and charging, from the board's battery.c. False without a battery. */
bool board_battery(int *percent, bool *charging);
/** Power key (sb_hal.h values: 0 none, 1 short, 2 long) and switching off; boards without return 0 / false. */
int board_power_button(void);
bool board_power_off(void);
/** A cable is connected (true on boards that cannot tell or have no battery). */
bool board_on_power(void);

/** Wi-Fi radio on or off, to save power (wifi.c). */
void wifi_board_power(bool on);

/** CST820 touch as an LVGL pointer device. */
void touch_init(void);

/** ES8311 speaker. Looping alarm sounds are synthesized on the device. */
void audio_init(void);
void audio_start(const char *sound);
void audio_stop(void);
/* Voice (voice.c): 16 kHz mono. Playing stops as soon as an alarm sound starts. */
bool audio_mic_open(void);
int audio_mic_read(int16_t *mono, int samples);
void audio_mic_close(void);
void audio_play_pcm(const int16_t *pcm, size_t samples);
void audio_pcm_cancel(void);
/* Hands finished voice answers to the core, from the main loop. */
void voice_poll(void);

/** Server host: from the build if set there, else as stored on the clock. */
void net_settings_load(void);
const char *net_server(void);

/** Wi-Fi profiles (wifi.c): loads them, encrypted with the eFuse key, and starts the station. */
void wifi_board_start(void);

/** Wi-Fi, time and the WebSocket to the server. Messages are queued for the main loop. */
void net_init(const char *device_id);
void net_send(const char *json);
/** Called from the main loop: hands queued network events to the core. */
void net_poll(void);

/** Firmware update over https, then restart. */
void ota_start(const char *url);
