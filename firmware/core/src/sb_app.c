#include "sb_app.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"
#include "sb_hal.h"

static struct {
    lua_State *L;
    size_t used;
    unsigned steps;
    const sb_draw_t *draw;
    const sb_app_env_t *env;
    char store_key[16];
} A;

/* ---- Limits */

static void *limited_alloc(void *ud, void *ptr, size_t osize, size_t nsize) {
    (void)ud;
    if (ptr == NULL) osize = 0;
    if (nsize == 0) {
        free(ptr);
        A.used -= osize;
        return NULL;
    }
    if (nsize > osize && A.used + (nsize - osize) > SB_APP_MEMORY_LIMIT) return NULL;
    void *p = realloc(ptr, nsize);
    if (p) A.used = A.used - osize + nsize;
    return p;
}

#define HOOK_EVERY 1000

static void step_hook(lua_State *L, lua_Debug *ar) {
    (void)ar;
    A.steps += HOOK_EVERY;
    if (A.steps > SB_APP_STEPS_PER_CALL) luaL_error(L, "too slow (endless loop?)");
}

/* ---- Helpers */

static uint32_t opt_color(lua_State *L, int idx, uint32_t fallback) {
    const char *s = lua_isstring(L, idx) ? lua_tostring(L, idx) : NULL;
    if (!s || strlen(s) != 7 || s[0] != '#') return fallback;
    char *end = NULL;
    const unsigned long v = strtoul(s + 1, &end, 16);
    return end && *end == '\0' ? (uint32_t)v : fallback;
}

static int to_int(lua_State *L, int idx) {
    return (int)luaL_checknumber(L, idx);
}

static const char *field_string(lua_State *L, int table, const char *key) {
    if (!lua_istable(L, table)) return NULL;
    lua_getfield(L, table, key);
    const char *v = lua_isstring(L, -1) ? lua_tostring(L, -1) : NULL;
    lua_pop(L, 1); /* the string stays alive in the table */
    return v;
}

/* ---- screen.* */

static int l_clear(lua_State *L) {
    A.draw->clear(opt_color(L, 1, 0x141a3a));
    return 0;
}

static int l_text(lua_State *L) {
    const char *text = luaL_tolstring(L, 1, NULL);
    const int x = to_int(L, 2), y = to_int(L, 3);
    sb_text_size_t size = SB_TEXT_NORMAL;
    sb_align_t align = SB_ALIGN_CENTER;
    uint32_t color = 0xeef1fb;
    if (lua_istable(L, 4)) {
        const char *s = field_string(L, 4, "size");
        if (s) size = strcmp(s, "small") == 0 ? SB_TEXT_SMALL : strcmp(s, "title") == 0 ? SB_TEXT_TITLE
                      : strcmp(s, "big") == 0 ? SB_TEXT_BIG : SB_TEXT_NORMAL;
        const char *a = field_string(L, 4, "align");
        if (a) align = strcmp(a, "left") == 0 ? SB_ALIGN_LEFT : strcmp(a, "right") == 0 ? SB_ALIGN_RIGHT : SB_ALIGN_CENTER;
        lua_getfield(L, 4, "color");
        color = opt_color(L, -1, color);
        lua_pop(L, 1);
    }
    A.draw->text(text, x, y, size, color, align);
    return 0;
}

static int l_circle(lua_State *L) {
    const bool filled = lua_isnoneornil(L, 5) ? true : lua_toboolean(L, 5);
    A.draw->circle(to_int(L, 1), to_int(L, 2), to_int(L, 3), opt_color(L, 4, 0xeef1fb), filled);
    return 0;
}

static int l_rect(lua_State *L) {
    A.draw->rect(to_int(L, 1), to_int(L, 2), to_int(L, 3), to_int(L, 4), opt_color(L, 5, 0xeef1fb),
                 (int)luaL_optinteger(L, 6, 0));
    return 0;
}

static int l_line(lua_State *L) {
    A.draw->line(to_int(L, 1), to_int(L, 2), to_int(L, 3), to_int(L, 4), opt_color(L, 5, 0xeef1fb),
                 (int)luaL_optinteger(L, 6, 4));
    return 0;
}

/* ---- clock.* */

static int l_now(lua_State *L) {
    if (!A.env || !A.env->time_known) {
        lua_pushnil(L);
        return 1;
    }
    const sb_time_t *t = &A.env->now;
    lua_createtable(L, 0, 7);
    const struct {
        const char *k;
        int v;
    } f[] = {{"year", t->year},     {"month", t->month},   {"day", t->day},      {"weekday", t->wday},
             {"hour", t->hour},     {"minute", t->minute}, {"second", t->second}};
    for (size_t i = 0; i < sizeof(f) / sizeof(*f); i++) {
        lua_pushinteger(L, f[i].v);
        lua_setfield(L, -2, f[i].k);
    }
    return 1;
}

static int l_next_alarm(lua_State *L) {
    if (!A.env || A.env->minutes_to_alarm < 0) {
        lua_pushnil(L);
    } else {
        lua_pushinteger(L, A.env->minutes_to_alarm);
    }
    return 1;
}

/* ---- store.* : a few strings that survive a restart. */

static cJSON *store_load(void) {
    static char buf[SB_APP_STORE_MAX + 1];
    cJSON *obj = sb_hal_storage_read(A.store_key, buf, sizeof(buf)) ? cJSON_Parse(buf) : NULL;
    if (!cJSON_IsObject(obj)) {
        cJSON_Delete(obj);
        obj = cJSON_CreateObject();
    }
    return obj;
}

static int l_store_get(lua_State *L) {
    const char *key = luaL_checkstring(L, 1);
    cJSON *obj = store_load();
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (cJSON_IsString(v)) {
        lua_pushstring(L, v->valuestring);
    } else {
        lua_pushnil(L);
    }
    cJSON_Delete(obj);
    return 1;
}

static int l_store_set(lua_State *L) {
    const char *key = luaL_checkstring(L, 1);
    if (strlen(key) > 32) return luaL_error(L, "store key too long");
    const char *value = lua_isnoneornil(L, 2) ? NULL : luaL_tolstring(L, 2, NULL);
    cJSON *obj = store_load();
    cJSON_DeleteItemFromObjectCaseSensitive(obj, key);
    if (value) cJSON_AddStringToObject(obj, key, value);
    char *json = cJSON_PrintUnformatted(obj);
    cJSON_Delete(obj);
    if (!json) return luaL_error(L, "out of memory");
    const bool fits = strlen(json) <= SB_APP_STORE_MAX;
    if (fits) sb_hal_storage_write(A.store_key, json);
    cJSON_free(json);
    if (!fits) return luaL_error(L, "store is full");
    return 0;
}

static int l_print(lua_State *L) {
    char line[256] = "app: ";
    const int n = lua_gettop(L);
    for (int i = 1; i <= n; i++) {
        strncat(line, luaL_tolstring(L, i, NULL), sizeof(line) - strlen(line) - 2);
        lua_pop(L, 1);
        if (i < n) strncat(line, " ", sizeof(line) - strlen(line) - 1);
    }
    sb_hal_log(line);
    return 0;
}

/* ---- Sandbox */

static void open_sandbox(lua_State *L) {
    static const luaL_Reg libs[] = {
        {LUA_GNAME, luaopen_base},       {LUA_TABLIBNAME, luaopen_table}, {LUA_STRLIBNAME, luaopen_string},
        {LUA_MATHLIBNAME, luaopen_math}, {LUA_UTF8LIBNAME, luaopen_utf8},
    };
    for (size_t i = 0; i < sizeof(libs) / sizeof(*libs); i++) {
        luaL_requiref(L, libs[i].name, libs[i].func, 1);
        lua_pop(L, 1);
    }
    /* Nothing that loads code or reaches outside. */
    static const char *const removed[] = {"dofile", "loadfile", "load", "collectgarbage", "rawequal",
                                          "rawget", "rawset", "rawlen", "setmetatable", "getmetatable"};
    for (size_t i = 0; i < sizeof(removed) / sizeof(*removed); i++) {
        lua_pushnil(L);
        lua_setglobal(L, removed[i]);
    }
    lua_getglobal(L, "string");
    lua_pushnil(L);
    lua_setfield(L, -2, "dump");
    lua_pop(L, 1);
    lua_register(L, "print", l_print);

    static const luaL_Reg screen[] = {{"clear", l_clear}, {"text", l_text}, {"circle", l_circle},
                                      {"rect", l_rect},   {"line", l_line}, {NULL, NULL}};
    luaL_newlib(L, screen);
    lua_pushinteger(L, 466);
    lua_setfield(L, -2, "width");
    lua_pushinteger(L, 466);
    lua_setfield(L, -2, "height");
    lua_setglobal(L, "screen");

    static const luaL_Reg clock[] = {{"now", l_now}, {"next_alarm", l_next_alarm}, {NULL, NULL}};
    luaL_newlib(L, clock);
    lua_setglobal(L, "clock");

    static const luaL_Reg store[] = {{"get", l_store_get}, {"set", l_store_set}, {NULL, NULL}};
    luaL_newlib(L, store);
    lua_setglobal(L, "store");
}

static void set_app_info(lua_State *L) {
    lua_createtable(L, 0, 2);
    lua_pushstring(L, A.env && A.env->owner ? A.env->owner : "");
    lua_setfield(L, -2, "owner");
    lua_pushstring(L, A.env && A.env->locale == SB_LOCALE_EN ? "en" : "de");
    lua_setfield(L, -2, "language");
    lua_setglobal(L, "app");
}

/* ---- Calls */

static void copy_error(lua_State *L, char *err, size_t len) {
    const char *msg = lua_tostring(L, -1);
    snprintf(err, len, "%s", msg ? msg : "error");
    lua_pop(L, 1);
}

/** Calls a global function if the app defines it. Returns false on error. */
static bool call(const char *name, int nargs, char *err, size_t err_len) {
    lua_State *L = A.L;
    lua_getglobal(L, name);
    if (!lua_isfunction(L, -1)) {
        lua_pop(L, 1 + nargs);
        return true;
    }
    lua_insert(L, -(nargs + 1));
    A.steps = 0;
    A.draw->begin();
    const int status = lua_pcall(L, nargs, 0, 0);
    A.draw->end();
    if (status != LUA_OK) {
        copy_error(L, err, err_len);
        sb_app_stop();
        return false;
    }
    return true;
}

bool sb_app_start(const char *app_id, const char *code, const sb_draw_t *draw, const sb_app_env_t *env, char *err,
                  size_t err_len) {
    sb_app_stop();
    A.draw = draw;
    A.env = env;
    snprintf(A.store_key, sizeof(A.store_key), "s_%.8s", app_id);
    A.used = 0;
    A.L = lua_newstate(limited_alloc, NULL);
    if (!A.L) {
        snprintf(err, err_len, "out of memory");
        return false;
    }
    lua_sethook(A.L, step_hook, LUA_MASKCOUNT, HOOK_EVERY);
    open_sandbox(A.L);
    set_app_info(A.L);

    A.steps = 0;
    if (strlen(code) > SB_APP_CODE_MAX || luaL_loadbufferx(A.L, code, strlen(code), "=app", "t") != LUA_OK) {
        if (strlen(code) > SB_APP_CODE_MAX) snprintf(err, err_len, "app is too large");
        else copy_error(A.L, err, err_len);
        sb_app_stop();
        return false;
    }
    A.draw->begin();
    const int status = lua_pcall(A.L, 0, 0, 0);
    A.draw->end();
    if (status != LUA_OK) {
        copy_error(A.L, err, err_len);
        sb_app_stop();
        return false;
    }
    return call("on_start", 0, err, err_len);
}

bool sb_app_tick(const sb_app_env_t *env, char *err, size_t err_len) {
    if (!A.L) return true;
    A.env = env;
    return call("on_tick", 0, err, err_len);
}

bool sb_app_tap(int x, int y, const sb_app_env_t *env, char *err, size_t err_len) {
    if (!A.L) return true;
    A.env = env;
    lua_pushinteger(A.L, x);
    lua_pushinteger(A.L, y);
    return call("on_tap", 2, err, err_len);
}

void sb_app_stop(void) {
    if (A.L) lua_close(A.L);
    A.L = NULL;
}

bool sb_app_running(void) {
    return A.L != NULL;
}

size_t sb_app_memory_used(void) {
    return A.used;
}
