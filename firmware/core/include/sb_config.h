#pragma once
/*
 * Device configuration as JSON. The server sends it, the device keeps a copy
 * in storage so alarms keep working without Wi-Fi.
 *
 *   {"owner":"Blitz","locale":"de","version":42,
 *    "alarms":[{"id":"…","time":"06:45","days":31,"enabled":true,
 *               "snooze":9,"sound":"chime","label":"School"}]}
 *
 * days: bit 0 = Monday … bit 6 = Sunday, 0 = once.
 * "night" is optional: {"enabled":true,"from":"19:30","to":"06:30","brightness":15}.
 * "timeZone" is optional: a POSIX rule such as "WET0WEST,M3.5.0/1,M10.5.0". Missing or
 * broken, the clock keeps the zone it was built with.
 * "appMinutes" is optional: how long all apps together may be used per day. Missing: no limit.
 * "skin" is optional, see docs/SKINS.md. Missing or broken values fall back
 * to the default look, so a bad skin can never stop the clock.
 */
#include <stddef.h>

#include "sb_types.h"

/** The look SmartBell ships with (same as sdk/skin.js DEFAULT_THEME). */
void sb_theme_default(sb_theme_t *theme);

/** Night mode SmartBell ships with: 19:30 to 06:30 at 15 percent. */
void sb_night_default(sb_config_t *config);

/** Parses a config object. Invalid alarms are skipped. Returns false on broken JSON. */
bool sb_config_parse(const char *json, sb_config_t *out);

/** Writes the config as JSON into buf. Returns false if it does not fit. */
bool sb_config_to_json(const sb_config_t *config, char *buf, size_t len);
