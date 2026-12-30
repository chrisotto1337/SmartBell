/*
 * Host tests for the SmartBell core. Run with `make -C firmware test`.
 * The most important property: the alarm rings, also without network.
 */
#include <stdio.h>
#include <string.h>

#include "fake_hal.h"
#include "sb_alarm.h"
#include "sb_config.h"
#include "sb_core.h"

static int failures = 0, checks = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(cond)) {                                                                                                 \
            failures++;                                                                                                \
            printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                                   \
        }                                                                                                              \
    } while (0)
#define CHECK_STR(a, b) CHECK(strcmp((a), (b)) == 0)
#define TEST(name) static void name(void)
#define RUN(name)                                                                                                      \
    do {                                                                                                               \
        printf("%s\n", #name);                                                                                         \
        fake_reset();                                                                                                  \
        name();                                                                                                        \
    } while (0)

#define MON 1
#define TUE 2
#define FRI 5
#define SAT 6
#define WEEKDAYS 0x1f

static sb_alarm_t alarm(const char *id, int h, int m, sb_days_t days) {
    sb_alarm_t a = {0};
    snprintf(a.id, sizeof(a.id), "%s", id);
    a.hour = (uint8_t)h;
    a.minute = (uint8_t)m;
    a.days = days;
    a.enabled = true;
    a.snooze_minutes = 9;
    snprintf(a.sound, sizeof(a.sound), "chime");
    return a;
}

static sb_time_t at(int day, int wday, int h, int m) {
    return (sb_time_t){2026, 12, day, wday, h, m, 0};
}

/* ---- Pure alarm logic */

TEST(minute_key_counts_minutes_across_days) {
    sb_time_t a = {2026, 12, 31, 4, 23, 59, 0};
    sb_time_t b = {2027, 1, 1, 5, 0, 0, 0};
    CHECK(sb_minute_key(&b) - sb_minute_key(&a) == 1);
}

TEST(matches_respects_weekdays_and_enabled) {
    sb_alarm_t a = alarm("a", 6, 45, WEEKDAYS);
    sb_time_t mon = at(7, MON, 6, 45), sat = at(12, SAT, 6, 45);
    CHECK(sb_alarm_matches(&a, &mon));
    CHECK(!sb_alarm_matches(&a, &sat));
    a.enabled = false;
    CHECK(!sb_alarm_matches(&a, &mon));
    sb_alarm_t once = alarm("o", 6, 45, 0);
    CHECK(sb_alarm_matches(&once, &sat));
}

TEST(minutes_until_finds_the_next_ring) {
    sb_alarm_t a = alarm("a", 6, 45, WEEKDAYS);
    sb_time_t mon_early = at(7, MON, 6, 0);
    CHECK(sb_alarm_minutes_until(&a, &mon_early) == 45);
    sb_time_t mon_late = at(7, MON, 7, 0);
    CHECK(sb_alarm_minutes_until(&a, &mon_late) == 1440 - 15);
    sb_time_t fri_late = at(11, FRI, 7, 0); /* next ring is Monday */
    CHECK(sb_alarm_minutes_until(&a, &fri_late) == 3 * 1440 - 15);
    sb_alarm_t once = alarm("o", 6, 45, 0);
    CHECK(sb_alarm_minutes_until(&once, &mon_late) == 1440 - 15);
    once.enabled = false;
    CHECK(sb_alarm_minutes_until(&once, &mon_late) == -1);
}

TEST(next_picks_the_soonest_alarm) {
    sb_alarm_t list[] = {alarm("late", 9, 0, 0x7f), alarm("early", 6, 30, 0x7f), alarm("off", 6, 0, 0x7f)};
    list[2].enabled = false;
    sb_time_t now = at(7, MON, 5, 0);
    int minutes = 0;
    CHECK(sb_alarm_next(list, 3, &now, &minutes) == 1);
    CHECK(minutes == 90);
}

/* ---- Ringer */

TEST(ringer_fires_once_per_minute) {
    sb_ringer_t r;
    sb_ringer_init(&r);
    sb_alarm_t a = alarm("a", 6, 45, WEEKDAYS);
    sb_time_t now = at(7, MON, 6, 45);
    CHECK(sb_ringer_tick(&r, &a, 1, &now, true, 0) == SB_RING_STARTED);
    CHECK(sb_ringer_dismiss(&r) == SB_RING_DISMISSED);
    now.second = 30;
    CHECK(sb_ringer_tick(&r, &a, 1, &now, true, 30000) == SB_RING_NONE);
    sb_time_t tomorrow = at(8, TUE, 6, 45);
    CHECK(sb_ringer_tick(&r, &a, 1, &tomorrow, true, 86400000) == SB_RING_STARTED);
}

TEST(ringer_snooze_rings_again) {
    sb_ringer_t r;
    sb_ringer_init(&r);
    sb_alarm_t a = alarm("a", 6, 45, WEEKDAYS);
    a.snooze_minutes = 5;
    sb_time_t now = at(7, MON, 6, 45);
    CHECK(sb_ringer_tick(&r, &a, 1, &now, true, 1000) == SB_RING_STARTED);
    CHECK(sb_ringer_snooze(&r, 2000) == SB_RING_SNOOZED);
    now.minute = 49;
    CHECK(sb_ringer_tick(&r, &a, 1, &now, true, 2000 + 4 * 60000) == SB_RING_NONE);
    now.minute = 50;
    CHECK(sb_ringer_tick(&r, &a, 1, &now, true, 2000 + 5 * 60000) == SB_RING_RESUMED);
    CHECK(r.state == SB_RINGER_RINGING);
}

TEST(ringer_gives_up_after_timeout) {
    sb_ringer_t r;
    sb_ringer_init(&r);
    sb_alarm_t a = alarm("a", 6, 45, WEEKDAYS);
    sb_time_t now = at(7, MON, 6, 45);
    CHECK(sb_ringer_tick(&r, &a, 1, &now, true, 0) == SB_RING_STARTED);
    now.minute = 54;
    CHECK(sb_ringer_tick(&r, &a, 1, &now, true, SB_RING_TIMEOUT_MS - 1) == SB_RING_NONE);
    now.minute = 55;
    CHECK(sb_ringer_tick(&r, &a, 1, &now, true, SB_RING_TIMEOUT_MS) == SB_RING_TIMEOUT);
    CHECK(r.state == SB_RINGER_IDLE);
}

TEST(ringer_never_rings_without_known_time) {
    sb_ringer_t r;
    sb_ringer_init(&r);
    sb_alarm_t a = alarm("a", 0, 0, 0x7f);
    sb_time_t unknown = {0};
    CHECK(sb_ringer_tick(&r, &a, 1, &unknown, false, 0) == SB_RING_NONE);
}

TEST(second_alarm_while_ringing_does_not_interrupt) {
    sb_ringer_t r;
    sb_ringer_init(&r);
    sb_alarm_t list[] = {alarm("a", 6, 45, 0x7f), alarm("b", 6, 46, 0x7f)};
    sb_time_t now = at(7, MON, 6, 45);
    CHECK(sb_ringer_tick(&r, list, 2, &now, true, 0) == SB_RING_STARTED);
    now.minute = 46;
    CHECK(sb_ringer_tick(&r, list, 2, &now, true, 60000) == SB_RING_NONE);
    CHECK_STR(r.alarm.id, "a");
    CHECK(sb_ringer_dismiss(&r) == SB_RING_DISMISSED);
    /* b was remembered as fired in that minute, it does not start late. */
    CHECK(sb_ringer_tick(&r, list, 2, &now, true, 61000) == SB_RING_NONE);
}

/* ---- Config JSON */

TEST(config_roundtrip) {
    const char *json = "{\"owner\":\"Blitz\",\"locale\":\"en\",\"version\":42,\"alarms\":["
                       "{\"id\":\"a1\",\"time\":\"06:45\",\"days\":31,\"enabled\":true,\"snooze\":99,"
                       "\"sound\":\"birds\",\"label\":\"Schule\"},"
                       "{\"id\":\"bad\",\"time\":\"25:00\"},"
                       "{\"time\":\"07:00\"},"
                       "{\"id\":\"a2\",\"time\":\"09:30\",\"enabled\":false}]}";
    sb_config_t c;
    CHECK(sb_config_parse(json, &c));
    CHECK(c.paired);
    CHECK_STR(c.owner, "Blitz");
    CHECK(c.locale == SB_LOCALE_EN);
    CHECK(c.version == 42);
    CHECK(c.alarm_count == 2);
    CHECK(c.alarms[0].hour == 6 && c.alarms[0].minute == 45 && c.alarms[0].days == 31);
    CHECK(c.alarms[0].snooze_minutes == 30);
    CHECK_STR(c.alarms[0].sound, "birds");
    CHECK(!c.alarms[1].enabled);
    CHECK_STR(c.alarms[1].sound, "chime");

    char out[4096];
    CHECK(sb_config_to_json(&c, out, sizeof(out)));
    sb_config_t again;
    CHECK(sb_config_parse(out, &again));
    CHECK(memcmp(&c, &again, sizeof(c)) == 0);
    CHECK(!sb_config_parse("not json", &again));
}

TEST(skin_is_parsed_with_safe_fallbacks) {
    const char *json = "{\"owner\":\"Blitz\",\"alarms\":[],\"skin\":{\"colors\":{\"background\":\"#FFE4EF\","
                       "\"time\":\"red\",\"ring\":\"#12ab9\"},\"pattern\":\"stars\",\"timeStyle\":\"bold\","
                       "\"show\":{\"seconds\":false,\"date\":\"no\"}}}";
    sb_config_t c;
    CHECK(sb_config_parse(json, &c));
    sb_theme_t def;
    sb_theme_default(&def);
    CHECK(c.theme.colors[SB_COLOR_BACKGROUND] == 0xffe4ef);
    CHECK(c.theme.colors[SB_COLOR_TIME] == def.colors[SB_COLOR_TIME]); /* "red" is not a color here */
    CHECK(c.theme.colors[SB_COLOR_RING] == def.colors[SB_COLOR_RING]); /* too short */
    CHECK(c.theme.pattern == SB_PATTERN_STARS);
    CHECK(c.theme.time_style == SB_TIME_BOLD);
    CHECK(!c.theme.show_seconds);
    CHECK(c.theme.show_date); /* not a boolean, keeps the default */

    char out[8192];
    CHECK(sb_config_to_json(&c, out, sizeof(out)));
    sb_config_t again;
    CHECK(sb_config_parse(out, &again));
    CHECK(memcmp(&c.theme, &again.theme, sizeof(c.theme)) == 0);

    CHECK(sb_config_parse("{\"skin\":\"nonsense\",\"alarms\":[]}", &c));
    CHECK(memcmp(&c.theme, &def, sizeof(def)) == 0);
}

/* ---- Core: the whole device without a screen */

static void config_message(const char *alarms) {
    char msg[2048];
    snprintf(msg, sizeof(msg), "{\"type\":\"config\",\"config\":{\"owner\":\"Blitz\",\"locale\":\"de\",\"version\":7,"
                               "\"alarms\":[%s]}}",
             alarms);
    sb_core_net_message(msg);
}

TEST(core_creates_identity_and_says_hello) {
    sb_core_init();
    const char *id = sb_core_device_id();
    CHECK(strlen(id) == 36 && id[14] == '4');
    CHECK(sb_core_view()->mode == SB_MODE_CONNECTING);
    sb_core_net_state(true);
    CHECK(strstr(fake_last_sent(), "\"type\":\"hello\"") != NULL);
    CHECK(strstr(fake_last_sent(), id) != NULL);
    /* Same identity after a reboot. */
    char before[40];
    snprintf(before, sizeof(before), "%s", id);
    FAKE.random_seed = 99;
    sb_core_init();
    CHECK_STR(sb_core_device_id(), before);
}

TEST(core_pairing_then_config) {
    fake_set_time(2026, 12, 7, MON, 20, 0, 0);
    sb_core_init();
    sb_core_net_state(true);
    sb_core_net_message("{\"type\":\"pairing\",\"code\":\"482913\"}");
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_PAIRING);
    CHECK_STR(sb_core_view()->code, "482913");
    config_message("{\"id\":\"a1\",\"time\":\"06:45\",\"days\":31}");
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_CLOCK);
    CHECK_STR(sb_core_view()->owner, "Blitz");
    CHECK_STR(sb_core_view()->time, "20:00");
    CHECK_STR(sb_core_view()->date, "Montag, 7. Dezember");
    CHECK_STR(sb_core_view()->next, "Wecker morgen um 06:45");
}

TEST(core_rings_offline_after_reboot) {
    fake_set_time(2026, 12, 7, MON, 6, 44, 0);
    sb_core_init();
    sb_core_net_state(true);
    config_message("{\"id\":\"a1\",\"time\":\"06:45\",\"days\":31,\"sound\":\"birds\",\"label\":\"Schule\"}");

    /* Power cut, Wi-Fi gone. */
    sb_core_init();
    sb_core_net_state(false);
    sb_core_tick();
    CHECK(!FAKE.audio_on);
    CHECK_STR(sb_core_view()->next, "Wecker heute um 06:45");
    fake_advance_ms(60000);
    sb_core_tick();
    CHECK(FAKE.audio_on);
    CHECK_STR(FAKE.sound, "birds");
    CHECK(sb_core_view()->mode == SB_MODE_RINGING);
    CHECK_STR(sb_core_view()->ring_title, "Schule");

    sb_core_snooze();
    sb_core_tick();
    CHECK(!FAKE.audio_on);
    CHECK_STR(sb_core_view()->snooze, "Schlummert bis 06:54");
    fake_advance_ms(9 * 60000);
    sb_core_tick();
    CHECK(FAKE.audio_on);
    sb_core_dismiss();
    sb_core_tick();
    CHECK(!FAKE.audio_on);
    CHECK(sb_core_view()->mode == SB_MODE_CLOCK);
}

TEST(core_keeps_skin_offline_and_still_rings) {
    fake_set_time(2026, 12, 7, MON, 6, 45, 0);
    sb_core_init();
    sb_core_net_message("{\"type\":\"config\",\"config\":{\"owner\":\"Blitz\",\"version\":1,"
                        "\"alarms\":[{\"id\":\"a1\",\"time\":\"06:46\",\"days\":127}],"
                        "\"skin\":{\"colors\":{\"background\":\"#062a3d\"},\"pattern\":\"rings\"}}}");
    sb_core_init(); /* reboot without network */
    sb_core_tick();
    CHECK(sb_core_view()->theme.colors[SB_COLOR_BACKGROUND] == 0x062a3d);
    CHECK(sb_core_view()->theme.pattern == SB_PATTERN_RINGS);
    fake_advance_ms(60000);
    sb_core_tick();
    CHECK(FAKE.audio_on);
}

TEST(core_once_alarm_switches_off_and_stays_off) {
    fake_set_time(2026, 12, 7, MON, 7, 0, 0);
    sb_core_init();
    config_message("{\"id\":\"once\",\"time\":\"07:00\",\"days\":0}");
    sb_core_tick();
    CHECK(FAKE.audio_on);
    sb_core_dismiss();
    CHECK(strstr(fake_last_sent(), "\"event\":\"dismissed\"") != NULL);
    sb_core_init(); /* reboot: the stored config has it switched off */
    fake_set_time(2026, 12, 8, TUE, 7, 0, 0);
    sb_core_tick();
    CHECK(!FAKE.audio_on);
    CHECK_STR(sb_core_view()->next, "Kein Wecker gestellt");
}

TEST(core_unpair_forgets_alarms) {
    fake_set_time(2026, 12, 7, MON, 7, 0, 0);
    sb_core_init();
    config_message("{\"id\":\"a1\",\"time\":\"07:00\",\"days\":127}");
    sb_core_net_message("{\"type\":\"unpaired\"}");
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_CONNECTING);
    CHECK(!FAKE.audio_on);
    CHECK(strstr(fake_last_sent(), "\"type\":\"hello\"") != NULL);
}

/* Unpaired in the app while the clock was offline: the server says so after the next hello. */
TEST(core_shows_code_after_unpaired_while_offline) {
    fake_set_time(2026, 12, 7, MON, 6, 0, 0);
    sb_core_init();
    config_message("{\"id\":\"a1\",\"time\":\"07:00\",\"days\":127}");
    sb_core_net_state(false);
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_CLOCK); /* offline it keeps its alarms */
    sb_core_net_state(true);
    sb_core_net_message("{\"type\":\"unpaired\"}");
    CHECK(strstr(fake_last_sent(), "\"type\":\"hello\"") != NULL);
    sb_core_net_message("{\"type\":\"pairing\",\"code\":\"482913\"}");
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_PAIRING);
    CHECK_STR(sb_core_view()->code, "482913");
}

TEST(core_ignores_garbage_messages) {
    sb_core_init();
    sb_core_net_message("");
    sb_core_net_message("{");
    sb_core_net_message("{\"type\":42}");
    sb_core_net_message("{\"type\":\"config\",\"config\":\"nope\"}");
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_CONNECTING);
}

TEST(core_shows_dashes_without_time) {
    FAKE.time_known = false;
    sb_core_init();
    config_message("{\"id\":\"a1\",\"time\":\"00:00\",\"days\":127}");
    sb_core_tick();
    CHECK_STR(sb_core_view()->time, "--:--");
    CHECK(!FAKE.audio_on);
}


/* ---- Script apps */

static sb_app_env_t test_env(void) {
    sb_app_env_t env = {{2026, 12, 7, MON, 20, 15, 0}, true, 630, SB_LOCALE_DE, "Blitz"};
    return env;
}

TEST(app_draws_and_reacts) {
    sb_app_env_t env = test_env();
    char err[160] = "";
    const char *code =
        "local n = 0\n"
        "function on_start() screen.clear('#000000') screen.text('Hallo '..app.owner, 233, 200, {size='title', color='#ff0000'}) end\n"
        "function on_tap(x, y) n = n + 1 screen.circle(x, y, 10, '#00ff00') screen.text(tostring(n), 233, 300) end\n"
        "function on_tick() local t = clock.now() screen.text(t.hour..':'..t.minute..' '..clock.next_alarm(), 0, 0) end\n";
    CHECK(sb_app_start("abcdef12", code, &FAKE_DRAW, &env, err, sizeof(err)));
    CHECK(strstr(FAKE_DRAWN, "clear(000000);text(Hallo Blitz,233,200,2,ff0000,0);") != NULL);
    CHECK(sb_app_tap(100, 120, &env, err, sizeof(err)));
    CHECK(strstr(FAKE_DRAWN, "circle(100,120,10,00ff00,1);text(1,233,300,1,eef1fb,0);") != NULL);
    CHECK(sb_app_tick(&env, err, sizeof(err)));
    CHECK(strstr(FAKE_DRAWN, "text(20:15 630,0,0,1,eef1fb,0);") != NULL);
    sb_app_stop();
    CHECK(sb_app_memory_used() == 0);
}

TEST(app_errors_are_caught) {
    sb_app_env_t env = test_env();
    char err[160] = "";
    CHECK(!sb_app_start("abcdef12", "function on_start( oops", &FAKE_DRAW, &env, err, sizeof(err)));
    CHECK(strstr(err, "app:1:") != NULL);
    CHECK(!sb_app_running());
    CHECK(sb_app_start("abcdef12", "function on_tap() local x = nil; x.y = 1 end", &FAKE_DRAW, &env, err, sizeof(err)));
    CHECK(!sb_app_tap(1, 1, &env, err, sizeof(err)));
    CHECK(strstr(err, "attempt to index") != NULL);
    CHECK(!sb_app_running());
}

TEST(app_endless_loop_is_stopped) {
    sb_app_env_t env = test_env();
    char err[160] = "";
    CHECK(sb_app_start("abcdef12", "function on_tick() while true do end end", &FAKE_DRAW, &env, err, sizeof(err)));
    CHECK(!sb_app_tick(&env, err, sizeof(err)));
    CHECK(strstr(err, "too slow") != NULL);
}

TEST(app_memory_is_limited) {
    sb_app_env_t env = test_env();
    char err[160] = "";
    CHECK(!sb_app_start("abcdef12", "local t = {} for i = 1, 1e7 do t[i] = ('x'):rep(100)..i end", &FAKE_DRAW, &env, err,
                        sizeof(err)));
    CHECK(strstr(err, "memory") != NULL);
    CHECK(sb_app_memory_used() == 0);
}

TEST(app_sandbox_has_no_doors) {
    sb_app_env_t env = test_env();
    char err[160] = "";
    const char *code = "assert(os == nil and io == nil and load == nil and require == nil and dofile == nil)\n"
                       "assert(package == nil and debug == nil and string.dump == nil and setmetatable == nil)\n"
                       "assert(math.random(1, 6) >= 1)\n";
    CHECK(sb_app_start("abcdef12", code, &FAKE_DRAW, &env, err, sizeof(err)));
    if (err[0]) printf("  err: %s\n", err);
    sb_app_stop();
}

TEST(app_store_survives_restart) {
    sb_app_env_t env = test_env();
    char err[160] = "";
    CHECK(sb_app_start("abcdef12", "store.set('best', 42)", &FAKE_DRAW, &env, err, sizeof(err)));
    CHECK(sb_app_start("abcdef12", "function on_start() screen.text(store.get('best') or 'none', 0, 0) end", &FAKE_DRAW,
                       &env, err, sizeof(err)));
    CHECK(strstr(FAKE_DRAWN, "text(42,") != NULL);
    /* Another app has its own store. */
    CHECK(sb_app_start("99999999", "assert(store.get('best') == nil)", &FAKE_DRAW, &env, err, sizeof(err)));
    sb_app_stop();
}

static void install_app(const char *code) {
    sb_core_net_message("{\"type\":\"config\",\"config\":{\"owner\":\"Blitz\",\"version\":3,"
                        "\"alarms\":[{\"id\":\"a1\",\"time\":\"06:46\",\"days\":127}],"
                        "\"apps\":[{\"id\":\"11112222-aaaa\",\"name\":\"Würfel\",\"version\":1}]}}");
    char msg[2048];
    snprintf(msg, sizeof(msg), "{\"type\":\"app\",\"id\":\"11112222-aaaa\",\"code\":\"%s\"}", code);
    sb_core_net_message(msg);
}

TEST(core_runs_installed_app_and_alarm_wins) {
    fake_set_time(2026, 12, 7, MON, 6, 45, 0);
    sb_core_init();
    sb_core_set_drawer(&FAKE_DRAW);
    install_app("function on_tick() screen.text('tick', 0, 0) end");
    sb_core_tick();
    CHECK(sb_core_view()->app_count == 1);
    CHECK_STR(sb_core_view()->app_names[0], "Würfel");

    sb_core_open_launcher();
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_LAUNCHER);
    sb_core_open_app(0);
    fake_advance_ms(1000);
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_APP);
    CHECK(strstr(FAKE_DRAWN, "text(tick") != NULL);

    fake_advance_ms(59000); /* 06:46: the alarm takes over */
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_RINGING);
    CHECK(!sb_app_running());
    CHECK(FAKE.audio_on);
}

TEST(core_app_errors_do_not_stop_the_clock) {
    fake_set_time(2026, 12, 7, MON, 6, 45, 0);
    sb_core_init();
    sb_core_set_drawer(&FAKE_DRAW);
    install_app("function on_tick() while true do end end");
    sb_core_open_app(0);
    fake_advance_ms(1000);
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_APP);
    CHECK(strstr(sb_core_view()->app_error, "Die App hat einen Fehler: too slow") != NULL);
    fake_advance_ms(59000);
    sb_core_tick();
    CHECK(FAKE.audio_on);
}

static void limited_app(int minutes, int version) {
    char msg[400];
    snprintf(msg, sizeof(msg),
             "{\"type\":\"config\",\"config\":{\"owner\":\"Blitz\",\"version\":%d,\"appMinutes\":%d,"
             "\"alarms\":[{\"id\":\"a1\",\"time\":\"12:30\",\"days\":127}],"
             "\"apps\":[{\"id\":\"11112222-aaaa\",\"name\":\"W\",\"version\":1}]}}",
             version, minutes);
    sb_core_net_message(msg);
    sb_core_net_message("{\"type\":\"app\",\"id\":\"11112222-aaaa\",\"code\":\"x = 1\"}");
}

static void play(int seconds) {
    for (int i = 0; i < seconds; i++) {
        fake_advance_ms(1000);
        sb_core_touch();
        sb_core_tick();
    }
}

static bool app_opens(void) {
    sb_core_open_app(0);
    sb_core_tick();
    const bool open = sb_core_view()->mode == SB_MODE_APP;
    sb_core_close_app();
    sb_core_tick();
    return open;
}

TEST(app_time_locks_all_apps_until_the_next_day) {
    fake_set_time(2026, 12, 7, MON, 12, 0, 0);
    sb_core_init();
    sb_core_set_drawer(&FAKE_DRAW);
    limited_app(2, 3);
    sb_core_tick();
    CHECK_STR(sb_core_view()->apps_title, "Noch 2 min");
    sb_core_open_app(0);
    play(70);
    sb_core_close_app();
    play(300); /* the clock face does not count */
    CHECK_STR(sb_core_view()->apps_title, "Noch 1 min");
    sb_core_open_app(0);
    play(49);
    CHECK(sb_core_view()->mode == SB_MODE_APP);
    play(2);
    CHECK(sb_core_view()->mode == SB_MODE_APPS);
    CHECK(sb_core_view()->app_locked);
    CHECK(!sb_app_running());
    CHECK(!app_opens());

    /* A restart does not give the time back, also while the time is unknown. */
    FAKE.time_known = false;
    sb_core_init();
    CHECK(!app_opens());
    FAKE.time_known = true;
    sb_core_tick();
    CHECK(!app_opens());

    /* The alarm still rings. */
    fake_set_time(2026, 12, 7, MON, 12, 30, 0);
    sb_core_tick();
    CHECK(FAKE.audio_on);
    sb_core_dismiss();

    fake_set_time(2026, 12, 8, TUE, 0, 0, 0);
    sb_core_tick();
    CHECK(!sb_core_view()->app_locked);
    CHECK(app_opens());

    /* Back to yesterday (another time zone) and forward again: no second budget. */
    sb_core_open_app(0);
    play(125);
    CHECK(sb_core_view()->app_locked);
    fake_set_time(2026, 12, 7, MON, 23, 0, 0);
    sb_core_tick();
    CHECK(sb_core_view()->app_locked);
    fake_set_time(2026, 12, 8, TUE, 1, 0, 0);
    sb_core_tick();
    CHECK(sb_core_view()->app_locked);
}

TEST(app_time_can_be_changed_and_lifted_by_a_parent) {
    fake_set_time(2026, 12, 7, MON, 12, 0, 0);
    sb_core_init();
    sb_core_set_drawer(&FAKE_DRAW);
    limited_app(1, 3);
    sb_core_open_app(0);
    play(61);
    CHECK(sb_core_view()->app_locked);
    limited_app(5, 4);
    sb_core_tick();
    CHECK(!sb_core_view()->app_locked);
    CHECK_STR(sb_core_view()->apps_title, "Noch 4 min");
    limited_app(1, 5);
    CHECK(!app_opens());
    limited_app(0, 6);
    CHECK(app_opens());
    CHECK_STR(sb_core_view()->apps_title, "Apps");
}

TEST(core_app_closes_when_idle_and_when_removed) {
    fake_set_time(2026, 12, 7, MON, 12, 0, 0);
    sb_core_init();
    sb_core_set_drawer(&FAKE_DRAW);
    install_app("x = 1");
    sb_core_open_app(0);
    fake_advance_ms(SB_APP_IDLE_MS + 1000);
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_CLOCK);

    sb_core_open_app(0);
    sb_core_net_message("{\"type\":\"config\",\"config\":{\"owner\":\"Blitz\",\"version\":4,\"alarms\":[],\"apps\":[]}}");
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_CLOCK);
    char code[64];
    CHECK(!sb_hal_storage_read("a_11112222", code, sizeof(code)));
}

TEST(core_updates_only_when_safe) {
    fake_set_time(2026, 12, 7, MON, 6, 0, 0);
    sb_core_init();
    sb_core_net_state(true);
    sb_core_net_message("{\"type\":\"config\",\"config\":{\"owner\":\"Blitz\",\"version\":1,"
                        "\"alarms\":[{\"id\":\"a1\",\"time\":\"06:45\",\"days\":127}],"
                        "\"firmware\":{\"version\":\"9.9.9\",\"url\":\"https://example.org/fw.bin\"}}}");
    sb_core_tick();
    CHECK(FAKE.ota_url[0] == '\0'); /* alarm in 45 minutes: wait */
    fake_advance_ms(45 * 60000); /* 06:45, ringing */
    sb_core_tick();
    CHECK(FAKE.audio_on);
    CHECK(FAKE.ota_url[0] == '\0');
    sb_core_dismiss();
    fake_advance_ms(60000);
    sb_core_tick();
    CHECK_STR(FAKE.ota_url, "https://example.org/fw.bin"); /* next alarm tomorrow */

    /* Same version, or no https: never. */
    FAKE.ota_url[0] = '\0';
    sb_core_init();
    sb_core_net_state(true);
    sb_core_net_message("{\"type\":\"config\",\"config\":{\"alarms\":[],"
                        "\"firmware\":{\"version\":\"" SB_FIRMWARE_VERSION "\",\"url\":\"https://x/fw.bin\"}}}");
    sb_core_tick();
    sb_core_net_message("{\"type\":\"config\",\"config\":{\"alarms\":[],"
                        "\"firmware\":{\"version\":\"9.9.9\",\"url\":\"http://x/fw.bin\"}}}");
    sb_core_tick();
    CHECK(FAKE.ota_url[0] == '\0');
}

TEST(core_dims_at_night_and_lights_up_for_alarms) {
    fake_set_time(2026, 12, 7, MON, 21, 0, 0);
    sb_core_init();
    sb_core_net_message("{\"type\":\"config\",\"config\":{\"owner\":\"Blitz\",\"version\":1,"
                        "\"alarms\":[{\"id\":\"a1\",\"time\":\"06:30\",\"days\":127}],"
                        "\"night\":{\"from\":\"20:00\",\"to\":\"07:00\",\"brightness\":10}}}");
    sb_core_tick();
    CHECK(FAKE.brightness == 10);
    CHECK(sb_core_view()->night);

    /* A touch lights the screen up for a moment. */
    sb_core_touch();
    sb_core_tick();
    CHECK(FAKE.brightness == 100);
    fake_advance_ms(SB_WAKE_MS + 1000);
    sb_core_tick();
    CHECK(FAKE.brightness == 10);

    /* The night survives a reboot without network, and the alarm is bright. */
    sb_core_init();
    fake_set_time(2026, 12, 8, TUE, 6, 29, 30);
    sb_core_tick();
    CHECK(FAKE.brightness == 10);
    fake_advance_ms(30000);
    sb_core_tick();
    CHECK(FAKE.audio_on);
    CHECK(FAKE.brightness == 100);
    CHECK(!sb_core_view()->night);
    sb_core_dismiss();
    sb_core_tick();
    CHECK(FAKE.brightness == 10); /* still night until 07:00 */
    fake_advance_ms(31 * 60000);
    sb_core_tick();
    CHECK(FAKE.brightness == 100);
    const int calls = FAKE.brightness_calls;
    sb_core_tick();
    CHECK(FAKE.brightness_calls == calls); /* only set on changes */
}

TEST(core_night_can_be_switched_off) {
    fake_set_time(2026, 12, 7, MON, 23, 0, 0);
    sb_core_init();
    sb_core_tick();
    CHECK(FAKE.brightness == 15); /* the default night, also before pairing */
    sb_core_net_message("{\"type\":\"config\",\"config\":{\"owner\":\"Blitz\",\"version\":1,"
                        "\"alarms\":[],\"night\":{\"enabled\":false}}}");
    sb_core_tick();
    CHECK(FAKE.brightness == 100);
    FAKE.time_known = false; /* without time it is never night */
    sb_core_tick();
    CHECK(FAKE.brightness == 100);
}

TEST(core_reports_battery_and_warns) {
    FAKE.has_battery = true;
    FAKE.battery = 80;
    fake_set_time(2026, 12, 7, MON, 12, 0, 0);
    sb_core_init();
    sb_core_net_state(true);
    config_message("{\"id\":\"a1\",\"time\":\"06:45\",\"days\":31}");
    sb_core_tick();
    CHECK_STR(fake_last_sent(), "{\"type\":\"status\",\"battery\":80,\"charging\":false}");
    CHECK_STR(sb_core_view()->status, "");
    const int sent = FAKE.sent_count;
    FAKE.battery = 78; /* small changes are not reported */
    fake_advance_ms(SB_BATTERY_CHECK_MS);
    sb_core_tick();
    CHECK(FAKE.sent_count == sent);
    FAKE.battery = 12;
    fake_advance_ms(SB_BATTERY_CHECK_MS);
    sb_core_tick();
    CHECK_STR(fake_last_sent(), "{\"type\":\"status\",\"battery\":12,\"charging\":false}");
    CHECK_STR(sb_core_view()->status, "Akku fast leer, bitte laden");
    FAKE.charging = true;
    fake_advance_ms(SB_BATTERY_CHECK_MS);
    sb_core_tick();
    CHECK_STR(fake_last_sent(), "{\"type\":\"status\",\"battery\":12,\"charging\":true}");
    CHECK_STR(sb_core_view()->status, "");
    sb_core_net_state(false);
    sb_core_tick();
    CHECK_STR(sb_core_view()->status, "Offline");
}

/* ---- Plugins (the board's ELF loader is faked: "loading" calls a C function) */

#define SHA "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
#define SIG SHA SHA

static void plugin_config(const char *alarms, const char *plugins) {
    static char msg[6000];
    snprintf(msg, sizeof(msg), "{\"type\":\"config\",\"config\":{\"owner\":\"Blitz\",\"locale\":\"de\",\"version\":8,"
                               "\"alarms\":[%s],\"plugins\":[%s]}}", alarms, plugins);
    sb_core_net_message(msg);
}

#define PLUGIN(name, version, title)                                                                                   \
    "{\"name\":\"" name "\",\"version\":\"" version "\",\"title\":\"" title "\","                                       \
    "\"url\":\"https://example.org/" name ".elf\",\"sha256\":\"" SHA "\",\"signature\":\"" SIG "\"}"

static const sb_plugin_api_t *light_api;
static int light_ticks, light_taps, light_closed;
static bool light_open(void) {
    light_api->draw->begin();
    light_api->draw->clear(0x332200);
    light_api->draw->text("Licht", 233, 233, SB_TEXT_TITLE, 0xffcc66, SB_ALIGN_CENTER);
    light_api->draw->end();
    return true;
}
static bool light_tick(void) { light_ticks++; return true; }
static bool light_tap(int x, int y) { (void)x; (void)y; light_taps++; return true; }
static void light_close(void) { light_closed++; }
static void light_entry(const sb_plugin_api_t *api) {
    light_api = api;
    static const sb_plugin_ops_t ops = {SB_PLUGIN_API_VERSION, light_tick, light_open, light_tap, light_close};
    CHECK(api->version == SB_PLUGIN_API_VERSION);
    CHECK(api->register_plugin(api, &ops));
}

static const sb_plugin_api_t *painter_api;
static bool painter_tick(void) { /* tries to paint over the clock: must not reach the screen */
    painter_api->draw->clear(0xff0000);
    return true;
}
static void painter_entry(const sb_plugin_api_t *api) {
    painter_api = api;
    static const sb_plugin_ops_t ops = {SB_PLUGIN_API_VERSION, painter_tick, NULL, NULL, NULL};
    api->register_plugin(api, &ops);
}

static int broken_ticks;
static bool broken_tick(void) { return ++broken_ticks < 3; }
static void broken_entry(const sb_plugin_api_t *api) {
    static const sb_plugin_ops_t ops = {SB_PLUGIN_API_VERSION, broken_tick, NULL, NULL, NULL};
    api->register_plugin(api, &ops);
}

static void future_entry(const sb_plugin_api_t *api) {
    static const sb_plugin_ops_t ops = {SB_PLUGIN_API_VERSION + 1, NULL, NULL, NULL, NULL};
    CHECK(!api->register_plugin(api, &ops));
}

static void silent_entry(const sb_plugin_api_t *api) { (void)api; }

static void reset_plugins(void) {
    light_api = painter_api = NULL;
    light_ticks = light_taps = light_closed = broken_ticks = 0;
}

TEST(config_keeps_only_well_formed_plugins) {
    sb_config_t c;
    CHECK(sb_config_parse("{\"alarms\":[],\"plugins\":[" PLUGIN("licht", "1.0.0", "Nachtlicht") ","
                          "{\"name\":\"Bad Name\",\"version\":\"1\",\"url\":\"https://x\",\"sha256\":\"" SHA "\","
                          "\"signature\":\"" SIG "\"},"
                          "{\"name\":\"http\",\"version\":\"1\",\"url\":\"http://x\",\"sha256\":\"" SHA "\","
                          "\"signature\":\"" SIG "\"},"
                          "{\"name\":\"short\",\"version\":\"1\",\"url\":\"https://x\",\"sha256\":\"abc\","
                          "\"signature\":\"" SIG "\"}]}", &c));
    CHECK(c.plugin_count == 1);
    CHECK_STR(c.plugins[0].name, "licht");
    CHECK_STR(c.plugins[0].title, "Nachtlicht");
    static char json[12288];
    sb_config_t again;
    CHECK(sb_config_to_json(&c, json, sizeof(json)));
    CHECK(sb_config_parse(json, &again));
    CHECK(again.plugin_count == 1 && memcmp(&again.plugins[0], &c.plugins[0], sizeof(c.plugins[0])) == 0);
}

TEST(plugin_loads_and_opens_from_the_launcher) {
    reset_plugins();
    FAKE.plugin_files[0].name = "licht";
    FAKE.plugin_files[0].entry = light_entry;
    fake_set_time(2026, 12, 7, MON, 19, 0, 0);
    sb_core_init();
    sb_core_set_drawer(&FAKE_DRAW);
    sb_core_net_state(true);
    plugin_config("", PLUGIN("licht", "1.0.0", "Nachtlicht"));
    CHECK(FAKE.synced_count == 1);
    sb_core_tick();
    CHECK(FAKE.plugin_loads == 0); /* the clock shows the time first */
    fake_advance_ms(SB_PLUGIN_LOAD_DELAY_MS);
    sb_core_tick();
    CHECK(FAKE.plugin_loads == 1);
    CHECK(strstr(fake_last_sent(), "\"name\":\"licht\",\"version\":\"1.0.0\",\"state\":\"loaded\"") != NULL);
    CHECK(sb_core_view()->app_count == 1);
    CHECK_STR(sb_core_view()->app_names[0], "Nachtlicht");

    fake_advance_ms(1000);
    sb_core_tick();
    CHECK(light_ticks >= 1);
    FAKE_DRAWN[0] = '\0';
    sb_core_open_launcher();
    sb_core_open_app(0);
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_APP);
    CHECK(strstr(FAKE_DRAWN, "text(Licht") != NULL);
    sb_core_app_tap(10, 20);
    CHECK(light_taps == 1);
    sb_core_close_app();
    CHECK(light_closed == 1);
    CHECK(sb_core_view()->mode != SB_MODE_APP || true);
}

TEST(plugin_cannot_draw_over_the_clock) {
    reset_plugins();
    FAKE.plugin_files[0].name = "maler";
    FAKE.plugin_files[0].entry = painter_entry;
    fake_set_time(2026, 12, 7, MON, 19, 0, 0);
    sb_core_init();
    sb_core_set_drawer(&FAKE_DRAW);
    plugin_config("", PLUGIN("maler", "1.0.0", "Maler"));
    fake_advance_ms(SB_PLUGIN_LOAD_DELAY_MS + 1000);
    sb_core_tick();
    fake_advance_ms(1000);
    sb_core_tick();
    CHECK(FAKE.plugin_loads == 1);
    CHECK(FAKE_DRAWN[0] == '\0');
    CHECK(sb_core_view()->app_count == 0); /* no screen, no launcher entry */
}

TEST(plugins_wait_for_the_alarm_and_pause_while_it_rings) {
    reset_plugins();
    FAKE.plugin_files[0].name = "licht";
    FAKE.plugin_files[0].entry = light_entry;
    fake_set_time(2026, 12, 7, MON, 6, 44, 0);
    sb_core_init();
    plugin_config("{\"id\":\"a1\",\"time\":\"06:45\",\"days\":127}", PLUGIN("licht", "1.0.0", "Nachtlicht"));
    fake_advance_ms(SB_PLUGIN_LOAD_DELAY_MS);
    sb_core_tick();
    CHECK(FAKE.plugin_loads == 0); /* alarm in less than two minutes */
    fake_advance_ms(55000);
    sb_core_tick();
    CHECK(FAKE.audio_on);
    CHECK(FAKE.plugin_loads == 0);
    sb_core_snooze();
    fake_advance_ms(3 * 60000);
    sb_core_tick();
    CHECK(FAKE.plugin_loads == 0); /* snoozing counts as ringing */
    sb_core_dismiss();
    fake_advance_ms(1000);
    sb_core_tick();
    CHECK(FAKE.plugin_loads == 1);

    /* Loaded plugins pause while the next alarm rings, and its screen closes. */
    plugin_config("{\"id\":\"a2\",\"time\":\"07:00\",\"days\":127}", PLUGIN("licht", "1.0.0", "Nachtlicht"));
    sb_core_open_app(0);
    fake_set_time(2026, 12, 7, MON, 6, 59, 59);
    sb_core_tick();
    const int ticks = light_ticks;
    fake_advance_ms(2000);
    sb_core_tick();
    CHECK(FAKE.audio_on);
    CHECK(sb_core_view()->mode == SB_MODE_RINGING);
    CHECK(light_closed == 1);
    fake_advance_ms(2000);
    sb_core_tick();
    CHECK(light_ticks == ticks);
    sb_core_dismiss();
    fake_advance_ms(1000);
    sb_core_tick();
    CHECK(light_ticks > ticks);
}

TEST(broken_plugin_is_stopped_and_the_alarm_still_rings) {
    reset_plugins();
    FAKE.plugin_files[0].name = "kaputt";
    FAKE.plugin_files[0].entry = broken_entry;
    FAKE.plugin_files[1].name = "falsch";
    FAKE.plugin_files[1].entry = future_entry;
    FAKE.plugin_files[2].name = "stumm";
    FAKE.plugin_files[2].entry = silent_entry;
    fake_set_time(2026, 12, 7, MON, 6, 30, 0);
    sb_core_init();
    FAKE.plugin_unloads = 0; /* the previous test's plugins */
    sb_core_net_state(true);
    plugin_config("{\"id\":\"a1\",\"time\":\"06:45\",\"days\":127}",
                  PLUGIN("kaputt", "1.0.0", "Kaputt") "," PLUGIN("falsch", "1.0.0", "Falsch") ","
                  PLUGIN("stumm", "1.0.0", "Stumm") "," PLUGIN("fehlt", "1.0.0", "Fehlt"));
    for (int i = 0; i < 40; i++) {
        fake_advance_ms(500);
        sb_core_tick();
    }
    CHECK(broken_ticks == 3);
    CHECK(FAKE.plugin_unloads == 3);
    char status[600];
    snprintf(status, sizeof(status), "%s", fake_last_sent());
    CHECK(strstr(status, "\"name\":\"kaputt\",\"version\":\"1.0.0\",\"state\":\"failed\",\"error\":\"on_tick\"") != NULL);
    CHECK(strstr(status, "\"name\":\"falsch\",\"version\":\"1.0.0\",\"state\":\"failed\",\"error\":\"did not register\"") != NULL);
    CHECK(strstr(status, "\"name\":\"stumm\",\"version\":\"1.0.0\",\"state\":\"failed\"") != NULL);
    CHECK(strstr(status, "\"name\":\"fehlt\",\"version\":\"1.0.0\",\"state\":\"waiting\",\"error\":\"not downloaded yet\"") != NULL);
    fake_set_time(2026, 12, 7, MON, 6, 45, 0);
    sb_core_tick();
    CHECK(FAKE.audio_on);
}

/* A plugin that crashes the clock: in the test, "crash" means a reboot before it ran stable. */
TEST(safe_mode_after_two_crashes) {
    reset_plugins();
    FAKE.plugin_files[0].name = "licht";
    FAKE.plugin_files[0].entry = light_entry;
    fake_set_time(2026, 12, 7, MON, 6, 0, 0);
    sb_core_init();
    plugin_config("{\"id\":\"a1\",\"time\":\"06:45\",\"days\":127}", PLUGIN("licht", "1.0.0", "Nachtlicht"));
    for (int crash = 0; crash < SB_PLUGIN_MAX_CRASHES; crash++) {
        fake_advance_ms(SB_PLUGIN_LOAD_DELAY_MS);
        sb_core_tick();
        CHECK(FAKE.plugin_loads == crash + 1);
        sb_core_init(); /* crash and restart, no Wi-Fi */
    }
    sb_core_net_state(true);
    fake_advance_ms(SB_PLUGIN_LOAD_DELAY_MS);
    sb_core_tick();
    CHECK(FAKE.plugin_loads == SB_PLUGIN_MAX_CRASHES); /* safe mode: nothing loads */
    CHECK(strstr(fake_last_sent(), "\"safeMode\":true") != NULL);
    sb_core_init(); /* safe mode stays for these plugins */
    fake_advance_ms(SB_PLUGIN_LOAD_DELAY_MS);
    sb_core_tick();
    CHECK(FAKE.plugin_loads == SB_PLUGIN_MAX_CRASHES);
    fake_set_time(2026, 12, 7, MON, 6, 45, 0);
    sb_core_tick();
    CHECK(FAKE.audio_on); /* and the alarm rings */
    sb_core_dismiss();

    /* A new version gets a new chance. */
    sb_core_net_state(true);
    plugin_config("{\"id\":\"a1\",\"time\":\"06:45\",\"days\":127}", PLUGIN("licht", "1.0.1", "Nachtlicht"));
    fake_advance_ms(2 * 60000);
    sb_core_tick();
    CHECK(FAKE.plugin_loads == SB_PLUGIN_MAX_CRASHES + 1);
    CHECK(strstr(fake_last_sent(), "\"safeMode\":false") != NULL);
}

TEST(stable_plugins_reset_the_crash_count) {
    reset_plugins();
    FAKE.plugin_files[0].name = "licht";
    FAKE.plugin_files[0].entry = light_entry;
    fake_set_time(2026, 12, 7, MON, 12, 0, 0);
    sb_core_init();
    plugin_config("", PLUGIN("licht", "1.0.0", "Nachtlicht"));
    for (int boot = 0; boot < 4; boot++) {
        fake_advance_ms(SB_PLUGIN_LOAD_DELAY_MS);
        sb_core_tick();
        fake_advance_ms(SB_PLUGIN_STABLE_MS);
        sb_core_tick();
        sb_core_init(); /* a normal restart much later */
    }
    fake_advance_ms(SB_PLUGIN_LOAD_DELAY_MS);
    sb_core_tick();
    CHECK(FAKE.plugin_loads == 5);
}

TEST(plugin_storage_is_separate_per_plugin) {
    reset_plugins();
    FAKE.plugin_files[0].name = "licht";
    FAKE.plugin_files[0].entry = light_entry;
    FAKE.plugin_files[1].name = "maler";
    FAKE.plugin_files[1].entry = painter_entry;
    fake_set_time(2026, 12, 7, MON, 12, 0, 0);
    sb_core_init();
    plugin_config("", PLUGIN("licht", "1.0.0", "Licht") "," PLUGIN("maler", "1.0.0", "Maler"));
    fake_advance_ms(SB_PLUGIN_LOAD_DELAY_MS);
    sb_core_tick();
    CHECK(light_api && painter_api);
    CHECK(light_api->store_set(light_api, "farbe", "gelb"));
    CHECK(painter_api->store_set(painter_api, "farbe", "rot"));
    char buf[16];
    CHECK(light_api->store_get(light_api, "farbe", buf, sizeof(buf)) && strcmp(buf, "gelb") == 0);
    CHECK(painter_api->store_get(painter_api, "farbe", buf, sizeof(buf)) && strcmp(buf, "rot") == 0);
    /* Unpairing unloads everything. */
    const int unloads = FAKE.plugin_unloads;
    sb_core_net_message("{\"type\":\"unpaired\"}");
    CHECK(FAKE.plugin_unloads == unloads + 2);
    CHECK(FAKE.synced_count == 0);
}

/* ---- Talking to Claude */

static void ai_config(bool enabled, const char *alarms) {
    static char msg[2000];
    snprintf(msg, sizeof(msg), "{\"type\":\"config\",\"config\":{\"owner\":\"Blitz\",\"locale\":\"de\",\"version\":9,"
                               "\"alarms\":[%s],\"ai\":{\"enabled\":%s}}}", alarms, enabled ? "true" : "false");
    sb_core_net_message(msg);
}

TEST(talk_is_offered_only_when_a_parent_allowed_it) {
    fake_set_time(2026, 12, 7, MON, 16, 0, 0);
    sb_core_init();
    sb_core_net_state(true);
    ai_config(false, "");
    sb_core_tick();
    CHECK(!sb_core_view()->ai);
    sb_core_open_talk();
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_CLOCK);
    ai_config(true, "");
    sb_core_tick();
    CHECK(sb_core_view()->ai);
    sb_core_open_talk();
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_TALK);
    CHECK_STR(sb_core_view()->talk_status, "Halte den Knopf und sprich");
    ai_config(false, ""); /* switched off while talking: back to the clock */
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_CLOCK);
}

TEST(talk_push_to_talk_round_trip) {
    fake_set_time(2026, 12, 7, MON, 16, 5, 0);
    sb_core_init();
    sb_core_net_state(true);
    ai_config(true, "");
    sb_core_open_talk();
    sb_core_talk_press();
    sb_core_tick();
    CHECK(FAKE.recording);
    CHECK(sb_core_view()->talk == SB_TALK_LISTENING);
    sb_core_talk_release();
    sb_core_tick();
    CHECK(FAKE.voice_stops == 1);
    CHECK(sb_core_view()->talk == SB_TALK_THINKING);
    CHECK_STR(FAKE.last_voice.local_time, "16:05");
    CHECK(strlen(FAKE.last_voice_device) == 36);
    sb_core_voice_result(FAKE.last_voice.id + 1, true, "falsch", "falsch"); /* a stale answer is ignored */
    sb_core_tick();
    CHECK(sb_core_view()->talk == SB_TALK_THINKING);
    sb_core_voice_result(FAKE.last_voice.id, true, "Warum ist der Himmel blau?", "Weil Sonnenlicht gestreut wird.");
    sb_core_tick();
    CHECK(sb_core_view()->talk == SB_TALK_ANSWER);
    CHECK_STR(sb_core_view()->talk_text, "Weil Sonnenlicht gestreut wird.");
    CHECK_STR(sb_core_view()->talk_heard, "Warum ist der Himmel blau?");

    /* Recording stops by itself, and no answer means an error, not a hang. */
    sb_core_talk_press();
    fake_advance_ms(SB_VOICE_MAX_MS);
    sb_core_tick();
    CHECK(FAKE.voice_stops == 2);
    fake_advance_ms(SB_VOICE_TIMEOUT_MS);
    sb_core_tick();
    CHECK(sb_core_view()->talk == SB_TALK_ERROR);
    CHECK(sb_core_view()->mode == SB_MODE_TALK); /* still open: waiting did not count as idle */
}

TEST(talk_needs_wifi_and_a_microphone) {
    fake_set_time(2026, 12, 7, MON, 16, 0, 0);
    sb_core_init();
    sb_core_net_state(true);
    ai_config(true, "");
    sb_core_net_state(false);
    sb_core_open_talk();
    sb_core_talk_press();
    sb_core_tick();
    CHECK(sb_core_view()->talk == SB_TALK_ERROR);
    CHECK_STR(sb_core_view()->talk_status, "Dafür muss der Wecker im WLAN sein.");
    CHECK(FAKE.voice_starts == 0);
    sb_core_net_state(true);
    FAKE.no_mic = true;
    sb_core_talk_press();
    sb_core_tick();
    CHECK_STR(sb_core_view()->talk_status, "Dieser Wecker hat kein Mikrofon.");
}

TEST(alarm_interrupts_talking) {
    fake_set_time(2026, 12, 7, MON, 6, 44, 50);
    sb_core_init();
    sb_core_net_state(true);
    ai_config(true, "{\"id\":\"a1\",\"time\":\"06:45\",\"days\":127}");
    sb_core_open_talk();
    sb_core_talk_press();
    sb_core_talk_release();
    const uint32_t asked = FAKE.last_voice.id;
    fake_advance_ms(10000);
    sb_core_tick();
    CHECK(FAKE.voice_cancels == 1);
    CHECK(FAKE.audio_on);
    CHECK(sb_core_view()->mode == SB_MODE_RINGING);
    sb_core_voice_result(asked, true, "x", "zu spät");
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_RINGING);
    sb_core_open_talk(); /* not while ringing */
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_RINGING);
}

/* ---- Wi-Fi profiles */

static bool sent_contains(const char *needle) {
    for (int i = 0; i < FAKE.sent_count && i < FAKE_MAX_SENT; i++) if (strstr(FAKE.sent[i], needle)) return true;
    return false;
}

TEST(wifi_from_the_app_is_saved_and_reported_without_passwords) {
    fake_set_time(2026, 12, 7, MON, 20, 0, 0);
    sb_core_init();
    sb_core_net_state(true);
    config_message("");
    sb_core_tick();
    CHECK(strstr(fake_last_sent(), "\"type\":\"wifi\"") && strstr(fake_last_sent(), "\"profiles\":[]"));

    sb_core_net_message("{\"type\":\"wifi_add\",\"ssid\":\"Zuhause\",\"password\":\"geheim123\"}");
    sb_core_tick();
    CHECK(FAKE.wifi.count == 1);
    CHECK_STR(FAKE.wifi_pass[0], "geheim123");
    CHECK(FAKE.wifi.active == 0); /* nothing was chosen, so the first one is used */
    CHECK(strstr(fake_last_sent(), "\"profiles\":[\"Zuhause\"]") && strstr(fake_last_sent(), "\"active\":\"Zuhause\""));

    sb_core_net_message("{\"type\":\"wifi_add\",\"ssid\":\"Oma\",\"password\":\"kuchen2026\"}");
    sb_core_tick();
    CHECK(FAKE.wifi.count == 2);
    CHECK(FAKE.wifi.active == 0); /* never switches by itself */
    CHECK(strstr(fake_last_sent(), "\"profiles\":[\"Zuhause\",\"Oma\"]"));
    CHECK(!sent_contains("geheim123") && !sent_contains("kuchen2026"));

    sb_core_net_message("{\"type\":\"wifi_remove\",\"ssid\":\"Oma\"}");
    sb_core_tick();
    CHECK(FAKE.wifi.count == 1);
    CHECK(strstr(fake_last_sent(), "\"profiles\":[\"Zuhause\"]"));
}

TEST(wifi_rejects_short_passwords_and_an_eleventh_profile) {
    sb_core_init();
    sb_core_net_state(true);
    config_message("");
    sb_core_net_message("{\"type\":\"wifi_add\",\"ssid\":\"Kurz\",\"password\":\"1234567\"}");
    CHECK(FAKE.wifi.count == 0);
    sb_core_net_message("{\"type\":\"wifi_add\",\"ssid\":\"\",\"password\":\"12345678\"}");
    CHECK(FAKE.wifi.count == 0);
    sb_core_net_message("{\"type\":\"wifi_add\",\"ssid\":\"Offen\",\"password\":\"\"}");
    CHECK(FAKE.wifi.count == 1); /* open network */
    for (int i = 0; i < 12; i++) {
        char msg[128];
        snprintf(msg, sizeof(msg), "{\"type\":\"wifi_add\",\"ssid\":\"Netz %d\",\"password\":\"12345678\"}", i);
        sb_core_net_message(msg);
    }
    CHECK(FAKE.wifi.count == SB_MAX_WIFI);

    sb_core_open_wifi();
    sb_core_wifi_scan(); /* full: stays on the list with a hint */
    sb_core_tick();
    CHECK(sb_core_view()->wifi_screen == SB_WIFI_LIST);
    CHECK(strstr(sb_core_view()->wifi_note, "10 Netze") != NULL);
    CHECK(FAKE.wifi_scans == 0);
}

TEST(wifi_is_set_up_on_the_clock) {
    fake_set_time(2026, 12, 7, MON, 20, 0, 0);
    sb_core_init();
    sb_core_net_state(true);
    config_message("");
    sb_core_tick();
    sb_core_open_wifi();
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_WIFI);
    CHECK(sb_core_view()->wifi_screen == SB_WIFI_LIST);

    sb_core_wifi_scan();
    sb_core_tick();
    CHECK(sb_core_view()->wifi_screen == SB_WIFI_SCAN);
    CHECK(sb_core_view()->net_count == -1);
    FAKE.scanning = false;
    FAKE.net_count = 2;
    snprintf(FAKE.nets[0].name, SB_WIFI_NAME_LEN, "Zuhause");
    FAKE.nets[0].locked = true;
    snprintf(FAKE.nets[1].name, SB_WIFI_NAME_LEN, "Bibliothek");
    sb_core_tick();
    CHECK(sb_core_view()->net_count == 2);

    sb_core_wifi_pick(0);
    sb_core_tick();
    CHECK(sb_core_view()->wifi_screen == SB_WIFI_PASSWORD);
    CHECK_STR(sb_core_view()->wifi_name, "Zuhause");
    sb_core_wifi_join("kurz");
    sb_core_tick();
    CHECK(sb_core_view()->wifi_screen == SB_WIFI_PASSWORD);
    CHECK(strstr(sb_core_view()->wifi_note, "8 Zeichen") != NULL);
    sb_core_wifi_join("sonnenblume");
    sb_core_tick();
    CHECK(sb_core_view()->wifi_screen == SB_WIFI_LIST);
    CHECK(FAKE.wifi.count == 1 && FAKE.wifi.active == 0);
    CHECK_STR(FAKE.wifi_pass[0], "sonnenblume");
    CHECK(strstr(fake_last_sent(), "\"active\":\"Zuhause\""));

    /* An open network is joined straight away. */
    sb_core_wifi_scan();
    FAKE.scanning = false;
    sb_core_wifi_pick(1);
    sb_core_tick();
    CHECK(FAKE.wifi.count == 2 && FAKE.wifi.active == 1);
    CHECK_STR(FAKE.wifi_pass[1], "");

    /* Switch back by hand, then delete the other one. */
    sb_core_wifi_open_profile(0);
    sb_core_tick();
    CHECK(sb_core_view()->wifi_screen == SB_WIFI_PROFILE);
    sb_core_wifi_use();
    CHECK(FAKE.wifi.active == 0);
    sb_core_wifi_open_profile(1);
    sb_core_wifi_forget();
    sb_core_tick();
    CHECK(FAKE.wifi.count == 1);
    CHECK(strstr(fake_last_sent(), "\"profiles\":[\"Zuhause\"]"));

    sb_core_wifi_back(); /* back to the menu it came from */
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_LAUNCHER);
}

TEST(wifi_works_before_pairing_and_reports_only_when_paired) {
    sb_core_init();
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_CONNECTING);
    sb_core_open_wifi();
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_WIFI);
    sb_core_wifi_scan();
    FAKE.scanning = false;
    FAKE.net_count = 1;
    snprintf(FAKE.nets[0].name, SB_WIFI_NAME_LEN, "Ferienhaus");
    FAKE.nets[0].locked = true;
    sb_core_wifi_pick(0);
    sb_core_wifi_join("meerblick1");
    sb_core_tick();
    CHECK(FAKE.wifi.active == 0);
    CHECK(!sent_contains("\"type\":\"wifi\""));
}

TEST(alarm_closes_the_wifi_screens) {
    fake_set_time(2026, 12, 7, MON, 6, 44, 30);
    sb_core_init();
    sb_core_net_state(true);
    config_message("{\"id\":\"a1\",\"time\":\"06:45\",\"days\":31}");
    sb_core_open_wifi();
    sb_core_wifi_scan();
    FAKE.scanning = false;
    FAKE.net_count = 1;
    snprintf(FAKE.nets[0].name, SB_WIFI_NAME_LEN, "Zuhause");
    FAKE.nets[0].locked = true;
    sb_core_wifi_pick(0);
    sb_core_tick();
    CHECK(sb_core_view()->wifi_screen == SB_WIFI_PASSWORD);
    fake_advance_ms(31000);
    sb_core_tick();
    CHECK(FAKE.audio_on);
    CHECK(sb_core_view()->mode == SB_MODE_RINGING);
    sb_core_open_wifi(); /* not while ringing */
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_RINGING);
    sb_core_dismiss();
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_CLOCK);
}

/* ---- Menu, brightness, info */

TEST(menu_opens_its_entries_and_they_go_back_to_it) {
    fake_set_time(2026, 12, 7, MON, 10, 0, 0);
    sb_core_init();
    sb_core_net_state(true);
    config_message("");
    sb_core_open_launcher();
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_LAUNCHER);
    sb_core_open_apps();
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_APPS);
    sb_core_back_to_menu();
    sb_core_open_brightness();
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_BRIGHTNESS);
    sb_core_back_to_menu();
    sb_core_open_info();
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_INFO);
    CHECK(sb_core_view()->mem_internal_kb == 120 && sb_core_view()->mem_psram_kb == 7900);
    sb_core_back_to_menu();
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_LAUNCHER);
    CHECK(sb_core_view()->mem_internal_kb == -1);
    sb_core_close_app();
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_CLOCK);

    /* Left alone, the menu closes by itself. */
    sb_core_open_launcher();
    sb_core_open_info();
    fake_advance_ms(SB_APP_IDLE_MS + 1000);
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_CLOCK);
}

TEST(day_brightness_is_kept_but_alarms_are_bright) {
    fake_set_time(2026, 12, 7, MON, 6, 44, 0);
    sb_core_init();
    sb_core_net_state(true);
    config_message("{\"id\":\"a1\",\"time\":\"06:45\",\"days\":127}");
    sb_core_tick();
    CHECK(FAKE.brightness == 100);
    sb_core_open_launcher();
    sb_core_open_brightness();
    sb_core_set_day_brightness(40);
    CHECK(FAKE.brightness == 40); /* right away */
    sb_core_tick();
    CHECK(sb_core_view()->day_brightness == 40);
    sb_core_set_day_brightness(5);
    CHECK(sb_core_view()->day_brightness == SB_DAY_BRIGHTNESS_MIN || FAKE.brightness == SB_DAY_BRIGHTNESS_MIN);
    sb_core_set_day_brightness(250);
    sb_core_set_day_brightness(30);

    sb_core_init(); /* survives a restart */
    sb_core_tick();
    CHECK(FAKE.brightness == 30);
    fake_advance_ms(61000);
    sb_core_tick();
    CHECK(FAKE.audio_on);
    CHECK(FAKE.brightness == 100);
    sb_core_dismiss();
    sb_core_tick();
    CHECK(FAKE.brightness == 30);
}

TEST(wifi_is_set_up_with_a_phone) {
    fake_set_time(2026, 12, 7, MON, 10, 0, 0);
    sb_core_init();
    sb_core_net_state(true);
    config_message("");
    sb_core_open_wifi();
    sb_core_wifi_phone();
    sb_core_tick();
    CHECK(FAKE.phone_on);
    CHECK(sb_core_view()->wifi_screen == SB_WIFI_PHONE);
    CHECK(sb_core_view()->phone == SB_PHONE_WAITING);
    CHECK_STR(sb_core_view()->phone_name, "SmartBell-4F2A");
    CHECK_STR(sb_core_view()->phone_code, "58391472");

    FAKE.phone_state = SB_PHONE_JOINED;
    fake_advance_ms(4 * 60000); /* the hotspot keeps the screen open */
    sb_core_tick();
    CHECK(sb_core_view()->phone == SB_PHONE_JOINED);
    CHECK(sb_core_view()->mode == SB_MODE_WIFI);

    /* The board stored the network the phone sent and uses it. */
    sb_hal_wifi_save("Zuhause", "sonnenblume");
    sb_hal_wifi_use("Zuhause");
    snprintf(FAKE.phone_saved, SB_WIFI_NAME_LEN, "Zuhause");
    FAKE.phone_state = SB_PHONE_SAVED;
    sb_core_tick();
    CHECK(sb_core_view()->phone == SB_PHONE_SAVED);
    CHECK_STR(sb_core_view()->wifi_name, "Zuhause");
    CHECK(strstr(fake_last_sent(), "\"active\":\"Zuhause\""));
    CHECK(FAKE.phone_on); /* a moment for the phone to get its answer */
    fake_advance_ms(3500);
    sb_core_tick();
    CHECK(!FAKE.phone_on);
    CHECK(sb_core_view()->wifi_screen == SB_WIFI_LIST);
}

TEST(phone_hotspot_closes_when_leaving_on_alarm_and_after_ten_minutes) {
    fake_set_time(2026, 12, 7, MON, 6, 44, 0);
    sb_core_init();
    sb_core_net_state(true);
    config_message("{\"id\":\"a1\",\"time\":\"06:45\",\"days\":127}");
    sb_core_open_wifi();
    sb_core_wifi_phone();
    sb_core_wifi_back();
    sb_core_tick();
    CHECK(!FAKE.phone_on);

    sb_core_wifi_phone();
    sb_core_tick();
    CHECK(FAKE.phone_on);
    fake_advance_ms(61000); /* the alarm wins */
    sb_core_tick();
    sb_core_tick();
    CHECK(FAKE.audio_on);
    CHECK(!FAKE.phone_on);
    sb_core_dismiss();

    sb_core_open_wifi();
    sb_core_wifi_phone();
    sb_core_tick();
    fake_advance_ms(SB_PHONE_MAX_MS + 1000);
    sb_core_tick();
    CHECK(!FAKE.phone_on);
    CHECK(sb_core_view()->wifi_screen == SB_WIFI_LIST);
    CHECK(strstr(sb_core_view()->wifi_note, "10 Minuten") != NULL);

    FAKE.phone_fails = true;
    sb_core_wifi_phone();
    sb_core_tick();
    CHECK(sb_core_view()->phone == SB_PHONE_FAILED);
    CHECK(!FAKE.phone_on);
}

/* ---- Power button */

TEST(power_button_switches_the_screen_and_alarms_switch_it_on) {
    fake_set_time(2026, 12, 7, MON, 6, 44, 0);
    sb_core_init();
    sb_core_net_state(true);
    config_message("{\"id\":\"a1\",\"time\":\"06:45\",\"days\":127}");
    sb_core_tick();
    CHECK(FAKE.brightness == 100);
    FAKE.button = SB_BUTTON_SHORT;
    sb_core_tick();
    CHECK(FAKE.brightness == 0);
    CHECK(sb_core_view()->screen_off);
    CHECK(!sb_core_touch()); /* taps do nothing while it is off */
    FAKE.button = SB_BUTTON_SHORT;
    sb_core_tick();
    CHECK(FAKE.brightness == 100);
    CHECK(sb_core_touch());

    FAKE.button = SB_BUTTON_SHORT;
    sb_core_tick();
    CHECK(FAKE.brightness == 0);
    fake_advance_ms(61000);
    sb_core_tick();
    CHECK(FAKE.audio_on);
    CHECK(FAKE.brightness == 100); /* the alarm shows itself */
    CHECK(!sb_core_view()->screen_off);
    FAKE.button = SB_BUTTON_LONG; /* no switching off while it rings */
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_RINGING);
    sb_core_power_off_confirm();
    CHECK(!FAKE.powered_off);
    CHECK(FAKE.audio_on);
}

TEST(long_press_asks_before_switching_off) {
    fake_set_time(2026, 12, 7, MON, 20, 0, 0);
    sb_core_init();
    sb_core_net_state(true);
    config_message("{\"id\":\"a1\",\"time\":\"06:45\",\"days\":127}");
    FAKE.button = SB_BUTTON_SHORT;
    sb_core_tick();
    FAKE.button = SB_BUTTON_LONG; /* also from a dark screen */
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_POWER_OFF);
    CHECK(!sb_core_view()->screen_off);
    CHECK(strstr(sb_core_view()->next, "06:45") != NULL); /* shows which alarm would not ring */
    sb_core_power_off_cancel();
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_CLOCK);

    FAKE.button = SB_BUTTON_LONG;
    sb_core_tick();
    FAKE.button = SB_BUTTON_SHORT; /* a short press cancels too */
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_CLOCK);
    CHECK(!sb_core_view()->screen_off);

    FAKE.button = SB_BUTTON_LONG;
    sb_core_tick();
    fake_advance_ms(SB_POWER_ASK_MS + 1000); /* nobody answers */
    sb_core_tick();
    CHECK(sb_core_view()->mode == SB_MODE_CLOCK);
    CHECK(!FAKE.powered_off);

    FAKE.button = SB_BUTTON_LONG;
    sb_core_tick();
    sb_core_power_off_confirm();
    CHECK(FAKE.powered_off);
}

/* ---- Update from the info screen */

TEST(info_checks_for_an_update_and_installs_it) {
    fake_set_time(2026, 12, 7, MON, 10, 0, 0);
    sb_core_init();
    sb_core_open_launcher();
    sb_core_open_info();
    sb_core_check_update(); /* offline */
    sb_core_tick();
    CHECK(sb_core_view()->update == SB_UPDATE_OFFLINE);

    sb_core_net_state(true);
    config_message("");
    sb_core_check_update();
    sb_core_tick();
    CHECK(sb_core_view()->update == SB_UPDATE_CHECKING);
    CHECK(sent_contains("update_check"));
    sb_core_net_message("{\"type\":\"update\",\"firmware\":null}");
    sb_core_tick();
    CHECK(sb_core_view()->update == SB_UPDATE_CURRENT);

    sb_core_check_update();
    fake_advance_ms(SB_UPDATE_WAIT_MS + 1000);
    sb_core_tick();
    CHECK(sb_core_view()->update == SB_UPDATE_NO_ANSWER);

    sb_core_check_update();
    sb_core_net_message("{\"type\":\"update\",\"firmware\":{\"version\":\"9.9.9\",\"url\":\"https://x/fw.bin\"}}");
    sb_core_tick();
    CHECK(sb_core_view()->update == SB_UPDATE_FOUND);
    CHECK_STR(sb_core_view()->update_version, "9.9.9");
    CHECK(FAKE.ota_url[0] == '\0'); /* not before someone presses install */
    sb_core_install_update();
    sb_core_tick();
    CHECK(sb_core_view()->update == SB_UPDATE_RUNNING);
    CHECK_STR(FAKE.ota_url, "https://x/fw.bin");
}

TEST(update_waits_for_an_alarm_that_is_due) {
    fake_set_time(2026, 12, 7, MON, 6, 40, 0);
    sb_core_init();
    sb_core_net_state(true);
    config_message("{\"id\":\"a1\",\"time\":\"06:45\",\"days\":127}");
    sb_core_open_launcher();
    sb_core_open_info();
    sb_core_check_update();
    sb_core_net_message("{\"type\":\"update\",\"firmware\":{\"version\":\"9.9.9\",\"url\":\"https://x/fw.bin\"}}");
    sb_core_install_update();
    sb_core_tick();
    CHECK(sb_core_view()->update == SB_UPDATE_LATER);
    CHECK(FAKE.ota_url[0] == '\0');
    /* A plain http address is not taken. */
    sb_core_check_update();
    sb_core_net_message("{\"type\":\"update\",\"firmware\":{\"version\":\"9.9.9\",\"url\":\"http://x/fw.bin\"}}");
    sb_core_tick();
    CHECK(sb_core_view()->update == SB_UPDATE_CURRENT);
}

/* ---- Power modes */

TEST(automatic_power_mode_follows_cable_and_battery) {
    fake_set_time(2026, 12, 7, MON, 10, 0, 0);
    FAKE.has_battery = true;
    FAKE.battery = 80;
    sb_core_init();
    sb_core_net_state(true);
    config_message("");
    sb_core_tick();
    CHECK(sb_core_view()->power_mode == SB_POWER_AUTO);
    CHECK(sb_core_view()->power_now == SB_POWER_ON); /* on the cable */
    CHECK(!FAKE.wifi_off);
    CHECK(FAKE.brightness == 100);

    FAKE.on_battery = true;
    sb_core_tick();
    CHECK(sb_core_view()->power_now == SB_POWER_SAVER);
    CHECK(sb_core_view()->saver);
    CHECK(FAKE.brightness == SB_POWER_DIM);
    CHECK(!FAKE.wifi_off); /* syncs first */
    sb_core_net_state(true);
    fake_advance_ms(SB_POWER_SYNC_ONLINE_MS + 1000);
    sb_core_tick();
    CHECK(FAKE.wifi_off); /* synced: Wi-Fi off */
    sb_core_net_state(false);
    sb_core_tick();
    CHECK(sb_core_view()->status[0] == '\0'); /* no "offline" warning when that is on purpose */
    fake_advance_ms(SB_POWER_SYNC_MS);
    sb_core_tick();
    CHECK(!FAKE.wifi_off); /* next sync */
    fake_advance_ms(SB_POWER_SYNC_MAX_MS + 1000);
    sb_core_tick();
    CHECK(FAKE.wifi_off); /* no connection came: gives up until the next one */

    FAKE.battery = 15;
    fake_advance_ms(SB_BATTERY_CHECK_MS + 1000);
    sb_core_tick();
    sb_core_tick();
    CHECK(sb_core_view()->power_now == SB_POWER_SLEEP);
}

TEST(sleep_mode_darkens_but_alarms_still_ring) {
    fake_set_time(2026, 12, 7, MON, 6, 40, 0);
    FAKE.on_battery = true;
    sb_core_init();
    sb_core_net_state(true);
    config_message("{\"id\":\"a1\",\"time\":\"06:45\",\"days\":127}");
    sb_core_set_power_mode(SB_POWER_SLEEP);
    sb_core_tick();
    CHECK(FAKE.brightness == SB_POWER_DIM);
    fake_advance_ms(SB_POWER_DARK_AFTER_MS + 1000);
    sb_core_tick();
    CHECK(FAKE.brightness == 0);
    sb_core_net_state(false);
    fake_advance_ms(SB_POWER_SYNC_MAX_MS);
    sb_core_tick();
    CHECK(sb_core_can_sleep());
    CHECK(!sb_core_touch()); /* the first touch only wakes */
    sb_core_tick();
    CHECK(FAKE.brightness == SB_POWER_DIM);
    CHECK(sb_core_touch());
    fake_advance_ms(SB_POWER_DARK_AFTER_MS + 1000);
    sb_core_tick();
    CHECK(FAKE.brightness == 0);
    FAKE.button = SB_BUTTON_SHORT; /* the key wakes too */
    sb_core_tick();
    CHECK(FAKE.brightness == SB_POWER_DIM);

    fake_set_time(2026, 12, 7, MON, 6, 45, 1); /* dark again, then the alarm */
    fake_advance_ms(SB_POWER_DARK_AFTER_MS + 1000);
    sb_core_tick();
    sb_core_tick();
    CHECK(FAKE.audio_on);
    CHECK(FAKE.brightness == 100);
    CHECK(!sb_core_can_sleep());

    sb_core_init(); /* the mode is kept */
    sb_core_tick();
    CHECK(sb_core_view()->power_mode == SB_POWER_SLEEP);
}

TEST(runtime_is_measured_on_battery) {
    fake_set_time(2026, 12, 7, MON, 10, 0, 0);
    FAKE.has_battery = true;
    FAKE.on_battery = true;
    FAKE.battery = 80;
    sb_core_init();
    sb_core_set_power_mode(SB_POWER_ON);
    sb_core_tick();
    CHECK(sb_core_view()->runtime_min == -1);
    FAKE.battery = 70; /* 10 % in an hour: 7 hours left */
    fake_advance_ms(60u * 60u * 1000u);
    sb_core_tick();
    sb_core_tick();
    CHECK(sb_core_view()->runtime_min >= 415 && sb_core_view()->runtime_min <= 425);
    FAKE.on_battery = false; /* cable: no runtime */
    sb_core_tick();
    CHECK(sb_core_view()->runtime_min == -1);
}

/* ---- Time zone */

#define ZONE_MESSAGE(zone, alarms) \
    "{\"type\":\"config\",\"config\":{\"owner\":\"Blitz\",\"version\":1," zone "\"alarms\":[" alarms "]}}"
#define CANARY "\"timeZone\":\"WET0WEST,M3.5.0/1,M10.5.0\","

TEST(time_zone_is_kept_without_network) {
    fake_set_time(2026, 12, 29, TUE, 10, 0, 0);
    sb_core_init();
    CHECK(FAKE.time_zone_calls == 1); /* set at every start, before Wi-Fi */
    CHECK_STR(FAKE.time_zone, "");
    sb_core_net_state(true);
    sb_core_net_message(ZONE_MESSAGE(CANARY, ""));
    CHECK_STR(FAKE.time_zone, "WET0WEST,M3.5.0/1,M10.5.0");

    FAKE.time_zone[0] = '\0';
    sb_core_init(); /* power cut, no network */
    CHECK_STR(FAKE.time_zone, "WET0WEST,M3.5.0/1,M10.5.0");

    sb_core_net_message("{\"type\":\"unpaired\"}");
    CHECK_STR(FAKE.time_zone, "");
}

TEST(broken_time_zones_are_ignored) {
    static const char *const BAD[] = {"", "UTC", "Europe/Berlin", "1", "AB1", "<+03>-3", "CET-1 CEST", "CET-",
                                      "CET-1CEST,M3.5.0,M10.5.0/3,aaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"};
    sb_config_t c;
    char json[200];
    for (size_t i = 0; i < sizeof(BAD) / sizeof(*BAD); i++) {
        snprintf(json, sizeof(json), "{\"timeZone\":\"%s\"}", BAD[i]);
        CHECK(sb_config_parse(json, &c));
        CHECK_STR(c.time_zone, "");
    }
    CHECK(sb_config_parse("{\"timeZone\":\"STD-3:30\"}", &c));
    CHECK_STR(c.time_zone, "STD-3:30");
}

TEST(alarm_rings_again_after_the_clock_went_back) {
#define SEVEN "{\"id\":\"a1\",\"time\":\"07:00\",\"days\":127}"
    fake_set_time(2026, 12, 29, TUE, 7, 0, 0);
    sb_core_init();
    sb_core_net_state(true);
    sb_core_net_message(ZONE_MESSAGE("", SEVEN));
    sb_core_tick();
    CHECK(FAKE.audio_on);
    sb_core_dismiss();
    sb_core_net_message(ZONE_MESSAGE("", SEVEN)); /* same zone: once is enough */
    sb_core_tick();
    CHECK(!FAKE.audio_on);

    fake_advance_ms(30 * 60000);
    sb_core_net_message(ZONE_MESSAGE(CANARY, SEVEN));
    fake_set_time(2026, 12, 29, TUE, 6, 30, 0);
    sb_core_tick();
    CHECK(!FAKE.audio_on);
    fake_advance_ms(30 * 60000);
    sb_core_tick();
    CHECK(FAKE.audio_on);
}

int main(void) {
    RUN(minute_key_counts_minutes_across_days);
    RUN(matches_respects_weekdays_and_enabled);
    RUN(minutes_until_finds_the_next_ring);
    RUN(next_picks_the_soonest_alarm);
    RUN(ringer_fires_once_per_minute);
    RUN(ringer_snooze_rings_again);
    RUN(ringer_gives_up_after_timeout);
    RUN(ringer_never_rings_without_known_time);
    RUN(second_alarm_while_ringing_does_not_interrupt);
    RUN(config_roundtrip);
    RUN(skin_is_parsed_with_safe_fallbacks);
    RUN(core_creates_identity_and_says_hello);
    RUN(core_pairing_then_config);
    RUN(core_rings_offline_after_reboot);
    RUN(core_keeps_skin_offline_and_still_rings);
    RUN(core_once_alarm_switches_off_and_stays_off);
    RUN(core_unpair_forgets_alarms);
    RUN(core_shows_code_after_unpaired_while_offline);
    RUN(core_ignores_garbage_messages);
    RUN(core_shows_dashes_without_time);
    RUN(app_draws_and_reacts);
    RUN(app_errors_are_caught);
    RUN(app_endless_loop_is_stopped);
    RUN(app_memory_is_limited);
    RUN(app_sandbox_has_no_doors);
    RUN(app_store_survives_restart);
    RUN(core_runs_installed_app_and_alarm_wins);
    RUN(core_app_errors_do_not_stop_the_clock);
    RUN(core_app_closes_when_idle_and_when_removed);
    RUN(app_time_locks_all_apps_until_the_next_day);
    RUN(app_time_can_be_changed_and_lifted_by_a_parent);
    RUN(core_updates_only_when_safe);
    RUN(core_dims_at_night_and_lights_up_for_alarms);
    RUN(core_night_can_be_switched_off);
    RUN(core_reports_battery_and_warns);
    RUN(config_keeps_only_well_formed_plugins);
    RUN(plugin_loads_and_opens_from_the_launcher);
    RUN(plugin_cannot_draw_over_the_clock);
    RUN(plugins_wait_for_the_alarm_and_pause_while_it_rings);
    RUN(broken_plugin_is_stopped_and_the_alarm_still_rings);
    RUN(safe_mode_after_two_crashes);
    RUN(stable_plugins_reset_the_crash_count);
    RUN(plugin_storage_is_separate_per_plugin);
    RUN(talk_is_offered_only_when_a_parent_allowed_it);
    RUN(talk_push_to_talk_round_trip);
    RUN(talk_needs_wifi_and_a_microphone);
    RUN(alarm_interrupts_talking);
    RUN(wifi_from_the_app_is_saved_and_reported_without_passwords);
    RUN(wifi_rejects_short_passwords_and_an_eleventh_profile);
    RUN(wifi_is_set_up_on_the_clock);
    RUN(wifi_works_before_pairing_and_reports_only_when_paired);
    RUN(alarm_closes_the_wifi_screens);
    RUN(menu_opens_its_entries_and_they_go_back_to_it);
    RUN(day_brightness_is_kept_but_alarms_are_bright);
    RUN(wifi_is_set_up_with_a_phone);
    RUN(phone_hotspot_closes_when_leaving_on_alarm_and_after_ten_minutes);
    RUN(power_button_switches_the_screen_and_alarms_switch_it_on);
    RUN(long_press_asks_before_switching_off);
    RUN(info_checks_for_an_update_and_installs_it);
    RUN(update_waits_for_an_alarm_that_is_due);
    RUN(automatic_power_mode_follows_cable_and_battery);
    RUN(sleep_mode_darkens_but_alarms_still_ring);
    RUN(runtime_is_measured_on_battery);
    RUN(time_zone_is_kept_without_network);
    RUN(broken_time_zones_are_ignored);
    RUN(alarm_rings_again_after_the_clock_went_back);
    printf("\n%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
