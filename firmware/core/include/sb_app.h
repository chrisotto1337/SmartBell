#pragma once
/*
 * Script apps: small Lua programs that kids build with Claude.
 *
 * Every app runs in a sandbox: no files, no network, no access to the
 * alarm. It has a memory limit and a time limit per call. If it breaks,
 * it stops and shows an error; the clock keeps working.
 *
 * The runtime draws through sb_draw_t, so it runs on the device (LVGL),
 * in the simulator and in host tests (a recording fake).
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "sb_types.h"

#define SB_APP_MEMORY_LIMIT (256u * 1024u)
#define SB_APP_STEPS_PER_CALL 2000000u /* Lua VM instructions per callback */
#define SB_APP_CODE_MAX (16u * 1024u)
#define SB_APP_STORE_MAX 2048u

typedef enum { SB_TEXT_SMALL, SB_TEXT_NORMAL, SB_TEXT_TITLE, SB_TEXT_BIG } sb_text_size_t;
typedef enum { SB_ALIGN_CENTER, SB_ALIGN_LEFT, SB_ALIGN_RIGHT } sb_align_t;

/** Drawing on the 466 × 466 app screen. Colors are 0xRRGGBB. */
typedef struct {
    void (*begin)(void);
    void (*end)(void);
    void (*clear)(uint32_t color);
    void (*text)(const char *text, int x, int y, sb_text_size_t size, uint32_t color, sb_align_t align);
    void (*circle)(int x, int y, int r, uint32_t color, bool filled);
    void (*rect)(int x, int y, int w, int h, uint32_t color, int radius);
    void (*line)(int x1, int y1, int x2, int y2, uint32_t color, int width);
} sb_draw_t;

/** What an app may know about the clock, refreshed before every call. */
typedef struct {
    sb_time_t now;
    bool time_known;
    int minutes_to_alarm; /* -1 if no alarm */
    sb_locale_t locale;
    const char *owner;
} sb_app_env_t;

/** Starts an app. Returns false and fills err if the code does not load or on_start fails. */
bool sb_app_start(const char *app_id, const char *code, const sb_draw_t *draw, const sb_app_env_t *env, char *err,
                  size_t err_len);

/** Calls on_tick(). Returns false and fills err if the app broke (it is stopped then). */
bool sb_app_tick(const sb_app_env_t *env, char *err, size_t err_len);

/** Calls on_tap(x, y). Returns false and fills err if the app broke. */
bool sb_app_tap(int x, int y, const sb_app_env_t *env, char *err, size_t err_len);

void sb_app_stop(void);
bool sb_app_running(void);

/** Bytes the running app currently uses. For tests. */
size_t sb_app_memory_used(void);
