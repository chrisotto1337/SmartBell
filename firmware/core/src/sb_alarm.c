#include "sb_alarm.h"

#include <string.h>

static int days_from_civil(int y, int m, int d) {
    /* Howard Hinnant's algorithm, days since 1970-01-01. */
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const int yoe = y - era * 400;
    const int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

int64_t sb_minute_key(const sb_time_t *t) {
    const int64_t days = days_from_civil(t->year, t->month, t->day) - days_from_civil(2000, 1, 1);
    return days * 1440 + t->hour * 60 + t->minute;
}

static bool day_selected(sb_days_t days, int wday) {
    return days == 0 || (days & (1u << (wday - 1))) != 0;
}

bool sb_alarm_matches(const sb_alarm_t *a, const sb_time_t *now) {
    return a->enabled && a->hour == now->hour && a->minute == now->minute && day_selected(a->days, now->wday);
}

int sb_alarm_minutes_until(const sb_alarm_t *a, const sb_time_t *now) {
    if (!a->enabled) return -1;
    const int now_min = now->hour * 60 + now->minute;
    const int alarm_min = a->hour * 60 + a->minute;
    for (int offset = 0; offset <= 7; offset++) {
        const int wday = (now->wday - 1 + offset) % 7 + 1;
        if (offset == 0 && alarm_min < now_min) continue;
        if (!day_selected(a->days, wday)) continue;
        return offset * 1440 + alarm_min - now_min;
    }
    return -1;
}

int sb_alarm_next(const sb_alarm_t *alarms, int count, const sb_time_t *now, int *minutes) {
    int best = -1, best_min = 0;
    for (int i = 0; i < count; i++) {
        const int m = sb_alarm_minutes_until(&alarms[i], now);
        if (m >= 0 && (best < 0 || m < best_min)) {
            best = i;
            best_min = m;
        }
    }
    if (minutes) *minutes = best_min;
    return best;
}

/* ---- Ringer */

void sb_ringer_init(sb_ringer_t *r) {
    memset(r, 0, sizeof(*r));
    r->state = SB_RINGER_IDLE;
}

/** Returns true the first time an alarm is seen in a given minute. */
static bool first_fire(sb_ringer_t *r, const char *id, int64_t minute) {
    int free_slot = -1, oldest = 0;
    for (int i = 0; i < SB_MAX_ALARMS; i++) {
        if (r->fired[i].id[0] == '\0') {
            if (free_slot < 0) free_slot = i;
            continue;
        }
        if (strcmp(r->fired[i].id, id) == 0) {
            if (r->fired[i].minute == minute) return false;
            r->fired[i].minute = minute;
            return true;
        }
        if (r->fired[i].minute < r->fired[oldest].minute) oldest = i;
    }
    const int slot = free_slot >= 0 ? free_slot : oldest;
    strncpy(r->fired[slot].id, id, SB_ID_LEN - 1);
    r->fired[slot].id[SB_ID_LEN - 1] = '\0';
    r->fired[slot].minute = minute;
    return true;
}

sb_ring_event_t sb_ringer_tick(sb_ringer_t *r, const sb_alarm_t *alarms, int count,
                               const sb_time_t *now, bool time_known, uint64_t now_ms) {
    if (r->state == SB_RINGER_RINGING && now_ms - r->since_ms >= SB_RING_TIMEOUT_MS) {
        r->state = SB_RINGER_IDLE;
        return SB_RING_TIMEOUT;
    }
    if (r->state == SB_RINGER_SNOOZED && now_ms >= r->snooze_until_ms) {
        r->state = SB_RINGER_RINGING;
        r->since_ms = now_ms;
        return SB_RING_RESUMED;
    }
    if (!time_known) return SB_RING_NONE;

    const int64_t minute = sb_minute_key(now);
    for (int i = 0; i < count; i++) {
        if (!sb_alarm_matches(&alarms[i], now)) continue;
        if (!first_fire(r, alarms[i].id, minute)) continue;
        /* Already ringing: the new alarm is remembered as fired, the current one keeps going. */
        if (r->state == SB_RINGER_RINGING) continue;
        r->alarm = alarms[i];
        r->state = SB_RINGER_RINGING;
        r->since_ms = now_ms;
        r->snooze_count = 0;
        return SB_RING_STARTED;
    }
    return SB_RING_NONE;
}

sb_ring_event_t sb_ringer_snooze(sb_ringer_t *r, uint64_t now_ms) {
    if (r->state != SB_RINGER_RINGING) return SB_RING_NONE;
    const unsigned minutes = r->alarm.snooze_minutes ? r->alarm.snooze_minutes : 9;
    r->state = SB_RINGER_SNOOZED;
    r->snooze_until_ms = now_ms + (uint64_t)minutes * 60u * 1000u;
    r->snooze_count++;
    return SB_RING_SNOOZED;
}

sb_ring_event_t sb_ringer_dismiss(sb_ringer_t *r) {
    if (r->state == SB_RINGER_IDLE) return SB_RING_NONE;
    r->state = SB_RINGER_IDLE;
    return SB_RING_DISMISSED;
}
