#include "sb_ui.h"

#include <string.h>

#include "lvgl.h"
#include "sb_text.h"

LV_FONT_DECLARE(sb_font_time)
LV_FONT_DECLARE(sb_font_time_bold)
LV_FONT_DECLARE(sb_font_code)
LV_FONT_DECLARE(sb_font_title)
LV_FONT_DECLARE(sb_font_text)
LV_FONT_DECLARE(sb_font_small)

/* Same palette as the app. */
#define C_NIGHT 0x141a3a
#define C_RAISED 0x1e2652
#define C_LINE 0x2e3870
#define C_PAPER 0xeef1fb
#define C_MIST 0x9aa3c7
#define C_DAWN 0xffb547
#define C_DAWN_LIGHT 0xffd08a
#define C_SKY 0x8ec5ff
#define C_INK 0x2b1a00

static struct {
    lv_obj_t *connecting, *pairing, *clock, *ringing;
    lv_obj_t *connecting_label;
    lv_obj_t *pair_title, *pair_code, *pair_hint;
    lv_obj_t *seconds, *sun, *owner, *time, *date, *next, *offline;
    lv_obj_t *ring_title, *ring_time, *snooze_btn, *snooze_label, *stop_btn, *stop_label;
    lv_obj_t *pattern;
    lv_color_t breathe_from, breathe_to;
    sb_view_t last;
    bool first;
} U;

static lv_obj_t *layer(lv_obj_t *parent, uint32_t bg) {
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(o, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_scrollable(o, false);
    return o;
}

static lv_obj_t *text(lv_obj_t *parent, const lv_font_t *font, uint32_t color, lv_align_t align, int32_t y) {
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(l, "");
    lv_obj_align(l, align, 0, y);
    return l;
}

static void wrap(lv_obj_t *label, int32_t width) {
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(label, width);
}

static void on_snooze(lv_event_t *e) {
    (void)e;
    sb_core_snooze();
}

static void on_stop(lv_event_t *e) {
    (void)e;
    sb_core_dismiss();
}

static lv_obj_t *pill(lv_obj_t *parent, uint32_t bg, uint32_t fg, lv_event_cb_t cb, lv_obj_t **label) {
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_remove_style_all(b);
    lv_obj_set_size(b, 260, 76);
    lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_transform_scale(b, 240, LV_STATE_PRESSED);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
    *label = lv_label_create(b);
    lv_obj_set_style_text_font(*label, &sb_font_title, 0);
    lv_obj_set_style_text_color(*label, lv_color_hex(fg), 0);
    lv_obj_center(*label);
    return b;
}

/* The ringing screen breathes between two warm tones. */
static void breathe(void *obj, int32_t v) {
    lv_obj_set_style_bg_color(obj, lv_color_mix(U.breathe_to, U.breathe_from, (uint8_t)v), 0);
}

void sb_ui_init(void) {
    memset(&U, 0, sizeof(U));
    U.first = true;
    lv_obj_t *scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, lv_color_hex(C_NIGHT), 0);
    lv_obj_set_scrollable(scr, false);

    /* Connecting */
    U.connecting = layer(scr, C_NIGHT);
    lv_obj_t *spinner = lv_spinner_create(U.connecting);
    lv_obj_set_size(spinner, 72, 72);
    lv_obj_align(spinner, LV_ALIGN_CENTER, 0, -30);
    lv_obj_set_style_arc_color(spinner, lv_color_hex(C_LINE), LV_PART_MAIN);
    lv_obj_set_style_arc_color(spinner, lv_color_hex(C_SKY), LV_PART_INDICATOR);
    lv_obj_set_style_arc_width(spinner, 6, LV_PART_MAIN);
    lv_obj_set_style_arc_width(spinner, 6, LV_PART_INDICATOR);
    U.connecting_label = text(U.connecting, &sb_font_text, C_MIST, LV_ALIGN_CENTER, 50);

    /* Pairing */
    U.pairing = layer(scr, C_NIGHT);
    U.pair_title = text(U.pairing, &sb_font_title, C_PAPER, LV_ALIGN_CENTER, -100);
    U.pair_code = text(U.pairing, &sb_font_code, C_DAWN, LV_ALIGN_CENTER, -5);
    lv_obj_set_style_text_letter_space(U.pair_code, 6, 0);
    U.pair_hint = text(U.pairing, &sb_font_small, C_MIST, LV_ALIGN_CENTER, 95);
    wrap(U.pair_hint, 300);

    /* Clock */
    U.clock = layer(scr, C_NIGHT);
    U.pattern = lv_obj_create(U.clock);
    lv_obj_remove_style_all(U.pattern);
    lv_obj_set_size(U.pattern, LV_PCT(100), LV_PCT(100));
    lv_obj_set_clickable(U.pattern, false);
    U.seconds = lv_arc_create(U.clock);
    lv_obj_set_size(U.seconds, 446, 446);
    lv_obj_center(U.seconds);
    lv_arc_set_bg_angles(U.seconds, 0, 360);
    lv_arc_set_rotation(U.seconds, 270);
    lv_arc_set_range(U.seconds, 0, 60);
    lv_obj_remove_style(U.seconds, NULL, LV_PART_KNOB);
    lv_obj_set_clickable(U.seconds, false);
    lv_obj_set_style_arc_width(U.seconds, 4, LV_PART_MAIN);
    lv_obj_set_style_arc_width(U.seconds, 4, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(U.seconds, lv_color_hex(C_RAISED), LV_PART_MAIN);
    lv_obj_set_style_arc_color(U.seconds, lv_color_hex(C_SKY), LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(U.seconds, false, LV_PART_INDICATOR);

    U.sun = lv_obj_create(U.clock);
    lv_obj_remove_style_all(U.sun);
    lv_obj_set_size(U.sun, 18, 18);
    lv_obj_set_style_radius(U.sun, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(U.sun, lv_color_hex(C_DAWN), 0);
    lv_obj_set_style_bg_opa(U.sun, LV_OPA_COVER, 0);
    lv_obj_set_style_shadow_color(U.sun, lv_color_hex(C_DAWN), 0);
    lv_obj_set_style_shadow_width(U.sun, 16, 0);
    lv_obj_set_style_shadow_opa(U.sun, LV_OPA_60, 0);

    U.owner = text(U.clock, &sb_font_small, C_MIST, LV_ALIGN_CENTER, -128);
    U.time = text(U.clock, &sb_font_time, C_PAPER, LV_ALIGN_CENTER, -28);
    U.date = text(U.clock, &sb_font_text, C_MIST, LV_ALIGN_CENTER, 62);
    U.next = text(U.clock, &sb_font_small, C_DAWN, LV_ALIGN_CENTER, 118);
    wrap(U.next, 320);
    U.offline = text(U.clock, &sb_font_small, C_MIST, LV_ALIGN_CENTER, 168);

    /* Ringing */
    U.ringing = layer(scr, C_DAWN);
    U.breathe_from = lv_color_hex(C_DAWN);
    U.breathe_to = lv_color_hex(C_DAWN_LIGHT);
    U.ring_title = text(U.ringing, &sb_font_title, C_INK, LV_ALIGN_CENTER, -140);
    wrap(U.ring_title, 320);
    U.ring_time = text(U.ringing, &sb_font_time, C_INK, LV_ALIGN_CENTER, -50);
    U.snooze_btn = pill(U.ringing, C_NIGHT, C_PAPER, on_snooze, &U.snooze_label);
    lv_obj_align(U.snooze_btn, LV_ALIGN_CENTER, 0, 70);
    U.stop_btn = pill(U.ringing, C_DAWN, C_INK, on_stop, &U.stop_label);
    lv_obj_set_size(U.stop_btn, 180, 64);
    lv_obj_set_style_border_width(U.stop_btn, 3, 0);
    lv_obj_set_style_border_color(U.stop_btn, lv_color_hex(C_INK), 0);
    lv_obj_set_style_bg_opa(U.stop_btn, LV_OPA_TRANSP, 0);
    lv_obj_align(U.stop_btn, LV_ALIGN_CENTER, 0, 158);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, U.ringing);
    lv_anim_set_exec_cb(&a, breathe);
    lv_anim_set_values(&a, 0, 255);
    lv_anim_set_duration(&a, 900);
    lv_anim_set_playback_duration(&a, 900);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_start(&a);
}

static void set_text(lv_obj_t *label, const char *now, const char *before, bool force) {
    if (force || strcmp(now, before) != 0) lv_label_set_text(label, now);
}

static void show(lv_obj_t *layer_obj, bool visible) {
    lv_obj_set_hidden(layer_obj, !visible);
}

/** Sun position on the rim: bottom at midnight, top at noon, like the app. */
static void place_sun(const char *hhmm) {
    int h = 0, m = 0;
    if (hhmm[0] == '-') return;
    h = (hhmm[0] - '0') * 10 + (hhmm[1] - '0');
    m = (hhmm[3] - '0') * 10 + (hhmm[4] - '0');
    const int32_t angle = (int32_t)(((h * 60 + m) * 3600L) / 1440L + 1800) % 3600; /* 0.1 degrees, 0 = top */
    const int32_t r = 211;
    const int32_t x = (int32_t)((lv_trigo_sin((int16_t)(angle / 10)) * r) >> LV_TRIGO_SHIFT);
    const int32_t y = (int32_t)(-(lv_trigo_cos((int16_t)(angle / 10)) * r) >> LV_TRIGO_SHIFT);
    lv_obj_align(U.sun, LV_ALIGN_CENTER, x, y);
}

/* ---- Skins */

static lv_color_t col(const sb_theme_t *t, sb_color_id_t id) {
    return lv_color_hex(t->colors[id]);
}

static lv_obj_t *dot(lv_obj_t *parent, int32_t x, int32_t y, int32_t size, lv_color_t color, lv_opa_t opa) {
    lv_obj_t *d = lv_obj_create(parent);
    lv_obj_remove_style_all(d);
    lv_obj_set_size(d, size, size);
    lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(d, color, 0);
    lv_obj_set_style_bg_opa(d, opa, 0);
    lv_obj_align(d, LV_ALIGN_CENTER, x, y);
    return d;
}

/** Background patterns are drawn by the core, so skins need no pictures. */
static void draw_pattern(const sb_theme_t *t) {
    static lv_point_precise_t rays[16][2];
    const lv_color_t c = col(t, SB_COLOR_PATTERN);
    lv_obj_clean(U.pattern);
    switch (t->pattern) {
    case SB_PATTERN_STARS: {
        uint32_t seed = 7;
        for (int i = 0; i < 28; i++) {
            seed = seed * 1103515245u + 12345u;
            const int16_t angle = (int16_t)((seed >> 8) % 360);
            seed = seed * 1103515245u + 12345u;
            const int32_t r = 40 + (int32_t)((seed >> 8) % 170);
            const int32_t x = (lv_trigo_sin(angle) * r) >> LV_TRIGO_SHIFT;
            const int32_t y = (lv_trigo_cos(angle) * r) >> LV_TRIGO_SHIFT;
            dot(U.pattern, x, y, 3 + (int32_t)(seed % 5), c, (lv_opa_t)(140 + (seed >> 4) % 115));
        }
        break;
    }
    case SB_PATTERN_DOTS:
        for (int32_t y = -190; y <= 190; y += 38) {
            for (int32_t x = -190; x <= 190; x += 38) {
                if (x * x + y * y < 205 * 205) dot(U.pattern, x, y, 6, c, LV_OPA_COVER);
            }
        }
        break;
    case SB_PATTERN_RINGS:
        for (int32_t r = 80; r <= 230; r += 50) {
            lv_obj_t *ring = dot(U.pattern, 0, 0, r * 2, c, LV_OPA_TRANSP);
            lv_obj_set_style_border_color(ring, c, 0);
            lv_obj_set_style_border_width(ring, 3, 0);
        }
        break;
    case SB_PATTERN_RAYS:
        for (int i = 0; i < 16; i++) {
            const int16_t angle = (int16_t)(i * 360 / 16);
            rays[i][0].x = 233 + ((lv_trigo_sin(angle) * 150) >> LV_TRIGO_SHIFT);
            rays[i][0].y = 233 - ((lv_trigo_cos(angle) * 150) >> LV_TRIGO_SHIFT);
            rays[i][1].x = 233 + ((lv_trigo_sin(angle) * 222) >> LV_TRIGO_SHIFT);
            rays[i][1].y = 233 - ((lv_trigo_cos(angle) * 222) >> LV_TRIGO_SHIFT);
            lv_obj_t *line = lv_line_create(U.pattern);
            lv_line_set_points(line, rays[i], 2);
            lv_obj_set_style_line_color(line, c, 0);
            lv_obj_set_style_line_width(line, 6, 0);
            lv_obj_set_style_line_rounded(line, true, 0);
        }
        break;
    case SB_PATTERN_NONE:
        break;
    }
}

static void apply_theme(const sb_theme_t *t) {
    const lv_font_t *time_font = t->time_style == SB_TIME_BOLD ? &sb_font_time_bold : &sb_font_time;
    lv_obj_set_style_bg_color(U.clock, col(t, SB_COLOR_BACKGROUND), 0);
    lv_obj_set_style_text_color(U.time, col(t, SB_COLOR_TIME), 0);
    lv_obj_set_style_text_font(U.time, time_font, 0);
    lv_obj_set_style_text_color(U.date, col(t, SB_COLOR_TEXT), 0);
    lv_obj_set_style_text_color(U.owner, col(t, SB_COLOR_TEXT), 0);
    lv_obj_set_style_text_color(U.offline, col(t, SB_COLOR_TEXT), 0);
    lv_obj_set_style_text_color(U.next, col(t, SB_COLOR_ACCENT), 0);
    lv_obj_set_style_arc_color(U.seconds, col(t, SB_COLOR_RING_TRACK), LV_PART_MAIN);
    lv_obj_set_style_arc_color(U.seconds, col(t, SB_COLOR_RING), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(U.sun, col(t, SB_COLOR_SUN), 0);
    lv_obj_set_style_shadow_color(U.sun, col(t, SB_COLOR_SUN), 0);
    lv_obj_set_hidden(U.seconds, !t->show_seconds);
    lv_obj_set_hidden(U.sun, !t->show_sun);
    lv_obj_set_hidden(U.date, !t->show_date);
    lv_obj_set_hidden(U.owner, !t->show_owner);

    U.breathe_from = col(t, SB_COLOR_ALARM);
    U.breathe_to = lv_color_mix(lv_color_white(), U.breathe_from, 90);
    lv_obj_set_style_text_color(U.ring_title, col(t, SB_COLOR_ALARM_TEXT), 0);
    lv_obj_set_style_text_color(U.ring_time, col(t, SB_COLOR_ALARM_TEXT), 0);
    lv_obj_set_style_text_font(U.ring_time, time_font, 0);
    lv_obj_set_style_bg_color(U.snooze_btn, col(t, SB_COLOR_BUTTON), 0);
    lv_obj_set_style_text_color(U.snooze_label, col(t, SB_COLOR_BUTTON_TEXT), 0);
    lv_obj_set_style_border_color(U.stop_btn, col(t, SB_COLOR_ALARM_TEXT), 0);
    lv_obj_set_style_text_color(U.stop_label, col(t, SB_COLOR_ALARM_TEXT), 0);

    draw_pattern(t);
}

void sb_ui_render(const sb_view_t *v) {
    const sb_view_t *o = &U.last;
    const bool f = U.first || v->locale != o->locale;

    show(U.connecting, v->mode == SB_MODE_CONNECTING);
    show(U.pairing, v->mode == SB_MODE_PAIRING);
    show(U.clock, v->mode == SB_MODE_CLOCK);
    show(U.ringing, v->mode == SB_MODE_RINGING);

    if (f) {
        lv_label_set_text(U.connecting_label, sb_text(v->locale, SB_TXT_CONNECTING));
        lv_label_set_text(U.pair_title, sb_text(v->locale, SB_TXT_PAIR_TITLE));
        lv_label_set_text(U.pair_hint, sb_text(v->locale, SB_TXT_PAIR_HINT));
        lv_label_set_text(U.snooze_label, sb_text(v->locale, SB_TXT_SNOOZE));
        lv_label_set_text(U.stop_label, sb_text(v->locale, SB_TXT_STOP));
    }
    set_text(U.pair_code, v->code, o->code, f);
    set_text(U.owner, v->owner, o->owner, f);
    set_text(U.time, v->time, o->time, f);
    set_text(U.ring_time, v->time, o->time, f);
    set_text(U.date, v->date, o->date, f);
    const char *line = v->snooze[0] ? v->snooze : v->next;
    const char *old_line = o->snooze[0] ? o->snooze : o->next;
    set_text(U.next, line, old_line, f);
    set_text(U.ring_title, v->ring_title, o->ring_title, f);
    if (f || v->online != o->online) {
        lv_label_set_text(U.offline, v->online ? "" : sb_text(v->locale, SB_TXT_OFFLINE));
    }
    if (U.first || memcmp(&v->theme, &o->theme, sizeof(v->theme)) != 0) apply_theme(&v->theme);
    if (f || strcmp(v->time, o->time) != 0) place_sun(v->time);
    if (f || v->second != o->second) lv_arc_set_value(U.seconds, v->time_known ? v->second + 1 : 0);

    U.last = *v;
    U.first = false;
}
