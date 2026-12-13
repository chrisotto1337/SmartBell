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
 */
#include <stddef.h>

#include "sb_types.h"

/** Parses a config object. Invalid alarms are skipped. Returns false on broken JSON. */
bool sb_config_parse(const char *json, sb_config_t *out);

/** Writes the config as JSON into buf. Returns false if it does not fit. */
bool sb_config_to_json(const sb_config_t *config, char *buf, size_t len);
