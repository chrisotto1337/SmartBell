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

/** Battery voltage in millivolts, 0 if no battery is connected. */
int battery_millivolts(void);

/** CST820 touch as an LVGL pointer device. */
void touch_init(void);

/** ES8311 speaker. Looping alarm sounds are synthesized on the device. */
void audio_init(void);
void audio_start(const char *sound);
void audio_stop(void);

/** Wi-Fi, time and the WebSocket to the server. Messages are queued for the main loop. */
void net_init(const char *device_id);
void net_send(const char *json);
/** Called from the main loop: hands queued network events to the core. */
void net_poll(void);

/** Firmware update over https, then restart. */
void ota_start(const char *url);
