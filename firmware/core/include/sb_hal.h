#pragma once
/*
 * Hardware abstraction layer. Every board (and the browser simulator)
 * implements these functions. The core never touches hardware directly.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "sb_types.h"

/** Monotonic milliseconds since boot. Never jumps. */
uint64_t sb_hal_millis(void);

/** Local time in the device's time zone. Returns false while the time is unknown. */
bool sb_hal_local_time(sb_time_t *out);

/** Fills buf with random bytes from a good source. */
void sb_hal_random(uint8_t *buf, size_t len);

/** Starts the alarm sound (looping) / stops it. Sound names: "chime", "birds", "beep". */
void sb_hal_audio_start(const char *sound);
void sb_hal_audio_stop(void);

/** Small key/value storage that survives power loss. Returns false if the key is missing. */
bool sb_hal_storage_read(const char *key, char *buf, size_t len);
bool sb_hal_storage_write(const char *key, const char *value);
void sb_hal_storage_erase(const char *key);

/** Sends one text message to the server. Dropped silently while offline. */
void sb_hal_net_send(const char *json);

/** Language to show before the device is paired. */
sb_locale_t sb_hal_default_locale(void);

/** Capability profile as a JSON object, see docs/ARCHITECTURE.md section 7. */
const char *sb_hal_capabilities_json(void);

void sb_hal_log(const char *message);

/** Display brightness in percent (5..100). The core calls it only when the value changes. */
void sb_hal_display_brightness(int percent);

/** Battery level in percent. Returns false on boards without a battery. */
bool sb_hal_battery(int *percent, bool *charging);

/** Downloads and installs firmware from an https URL, then restarts. The core
 *  only calls this when no alarm is due soon. Boards without updates ignore it. */
void sb_hal_ota_start(const char *url);
