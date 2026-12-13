#pragma once
/* Pure alarm logic: no hardware, no clock reads. Fully unit tested. */
#include "sb_types.h"

/** Minutes since 2000-01-01 00:00 local time. Used to remember which minute an alarm fired in. */
int64_t sb_minute_key(const sb_time_t *t);

/** True if the alarm is enabled and set for this weekday, hour and minute. */
bool sb_alarm_matches(const sb_alarm_t *alarm, const sb_time_t *now);

/**
 * Minutes from now until the alarm rings next (0 = this minute), looking up
 * to 7 days ahead. Returns -1 if the alarm is disabled.
 */
int sb_alarm_minutes_until(const sb_alarm_t *alarm, const sb_time_t *now);

/** Index of the alarm that rings next, or -1. *minutes receives the distance. */
int sb_alarm_next(const sb_alarm_t *alarms, int count, const sb_time_t *now, int *minutes);

/* ---- Ringer: what happens when an alarm goes off. */

typedef enum { SB_RINGER_IDLE, SB_RINGER_RINGING, SB_RINGER_SNOOZED } sb_ringer_state_t;

typedef enum {
    SB_RING_NONE,
    SB_RING_STARTED,   /* sound on */
    SB_RING_RESUMED,   /* snooze is over, sound on again */
    SB_RING_SNOOZED,   /* sound off, rings again later */
    SB_RING_DISMISSED, /* sound off, done */
    SB_RING_TIMEOUT,   /* nobody reacted, gave up */
} sb_ring_event_t;

/** Rings stop by themselves after this long, so a forgotten alarm does not ring all day. */
#define SB_RING_TIMEOUT_MS (10u * 60u * 1000u)

typedef struct {
    sb_ringer_state_t state;
    sb_alarm_t alarm;      /* copy of the alarm that rang */
    uint64_t since_ms;     /* when the current ring started */
    uint64_t snooze_until_ms;
    int snooze_count;
    struct {
        char id[SB_ID_LEN];
        int64_t minute;
    } fired[SB_MAX_ALARMS];
} sb_ringer_t;

void sb_ringer_init(sb_ringer_t *r);

/**
 * Call often (at least every second). Checks the alarms against the time and
 * advances snooze and timeout. Returns what changed, if anything.
 */
sb_ring_event_t sb_ringer_tick(sb_ringer_t *r, const sb_alarm_t *alarms, int count,
                               const sb_time_t *now, bool time_known, uint64_t now_ms);

sb_ring_event_t sb_ringer_snooze(sb_ringer_t *r, uint64_t now_ms);
sb_ring_event_t sb_ringer_dismiss(sb_ringer_t *r);
