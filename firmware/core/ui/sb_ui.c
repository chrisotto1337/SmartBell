#include "sb_icons.h"
#include "sb_ui.h"

#include <string.h>

#include "lvgl.h"
#include "sb_text.h"

LV_FONT_DECLARE(sb_font_time)
LV_FONT_DECLARE(sb_font_time_bold)
LV_FONT_DECLARE(sb_font_time_menu)
LV_FONT_DECLARE(sb_font_icons)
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
#define C_ROSE 0xff7a8a

static struct {
    lv_obj_t *connecting, *pairing, *clock, *ringing;
    lv_obj_t *connecting_label;
    lv_obj_t *pair_title, *pair_code, *pair_hint;
    lv_obj_t *seconds, *sun, *owner, *time, *date, *next, *offline;
    lv_obj_t *batt, *batt_bolt, *batt_body, *batt_fill, *batt_nub, *batt_label;
    lv_obj_t *ring_title, *ring_time, *snooze_btn, *snooze_label, *stop_btn, *stop_label;
    lv_obj_t *pattern;
    /* The menu: entries in a circle around the time */
    lv_obj_t *launcher, *menu_center, *menu_time, *menu_hint;
    lv_obj_t *menu_items[6], *menu_dots[6], *menu_labels[6];
    /* Battery and power modes */
    lv_obj_t *batt_scr, *bs_title, *bs_level, *bs_runtime, *bs_rows[SB_POWER_COUNT], *bs_names[SB_POWER_COUNT],
        *bs_descs[SB_POWER_COUNT], *bs_back, *bs_back_label;
    int menu_ai; /* -1 until laid out, then whether Claude is in the circle */
    /* Apps, from the menu */
    lv_obj_t *apps, *apps_title, *apps_empty, *apps_back, *apps_back_label;
    lv_obj_t *launcher_btns[SB_MAX_APPS], *launcher_labels[SB_MAX_APPS];
    /* Brightness */
    lv_obj_t *bright, *bright_title, *bright_arc, *bright_icon, *bright_value, *bright_note, *bright_back,
        *bright_back_label, *bright_minus, *bright_plus;
    /* Info */
    lv_obj_t *info, *info_title, *info_keys[5], *info_values[5], *info_back, *info_back_label, *info_update,
        *info_update_label;
    /* Asks before switching off */
    lv_obj_t *poweroff, *po_title, *po_next, *po_warn, *po_yes, *po_yes_label, *po_no, *po_no_label;
    lv_obj_t *app, *canvas, *app_close, *app_error;
    lv_obj_t *talk, *talk_title, *talk_note, *talk_mic, *talk_mic_label, *talk_dot, *talk_status, *talk_heard, *talk_text,
        *talk_back, *talk_back_label;
    lv_obj_t *connecting_wifi, *connecting_wifi_label;
    /* Wi-Fi: one layer, one panel per step */
    lv_obj_t *wifi, *wifi_title, *wifi_note, *wifi_back, *wifi_back_label;
    lv_obj_t *wl_panel, *wl_list, *wl_rows[SB_MAX_WIFI], *wl_names[SB_MAX_WIFI], *wl_states[SB_MAX_WIFI], *wl_empty,
        *wl_add, *wl_add_label, *wl_phone, *wl_phone_label;
    lv_obj_t *wh_panel, *wh_qr, *wh_hint, *wh_details, *wh_state;
    lv_obj_t *wp_panel, *wp_state, *wp_use, *wp_use_label, *wp_forget, *wp_forget_label;
    lv_obj_t *ws_panel, *ws_spinner, *ws_list, *ws_rows[SB_MAX_NETS], *ws_names[SB_MAX_NETS], *ws_open[SB_MAX_NETS],
        *ws_none, *ws_again, *ws_again_label;
    lv_obj_t *wk_panel, *wk_field, *wk_keys, *wk_join, *wk_join_label;
    char password[SB_WIFI_PASS_LEN];
    lv_layer_t layer;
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

/* Fingers need 7 to 9 mm, and 1 mm is 10 to 13 px here. So the main action of a screen is the whole
 * lower edge of the round display, CAP_H high, and everything else ends above CAP_TOP. */
#define CAP_H 94
#define CAP_TOP (466 - CAP_H)

/* half: 0 = the whole edge, -1 = its left half, 1 = its right half. */
static void cap_place(lv_obj_t *b, lv_obj_t *label, int half) {
    lv_obj_set_size(b, half ? 231 : 466, CAP_H);
    lv_obj_align(b, half < 0 ? LV_ALIGN_BOTTOM_LEFT : half > 0 ? LV_ALIGN_BOTTOM_RIGHT : LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_align(label, LV_ALIGN_CENTER, half * -40, half ? -16 : -8); /* towards the middle, the corners are cut off */
}

static lv_obj_t *cap(lv_obj_t *parent, uint32_t bg, uint32_t fg, lv_event_cb_t cb, lv_obj_t **label) {
    lv_obj_t *b = pill(parent, bg, fg, cb, label);
    lv_obj_remove_style_all(b);
    lv_obj_set_style_bg_color(b, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_opa(b, LV_OPA_70, LV_STATE_PRESSED);
    lv_obj_set_style_text_font(*label, &sb_font_text, 0);
    cap_place(b, *label, 0);
    return b;
}

/* The ringing screen breathes between two warm tones. */
static void breathe(void *obj, int32_t v) {
    lv_obj_set_style_bg_color(obj, lv_color_mix(U.breathe_to, U.breathe_from, (uint8_t)v), 0);
}

/* ---- Script apps: the drawer and the screens around it */

static const lv_font_t *app_font(sb_text_size_t size) {
    switch (size) {
    case SB_TEXT_SMALL: return &sb_font_small;
    case SB_TEXT_TITLE: return &sb_font_title;
    case SB_TEXT_BIG: return &sb_font_code;
    default: return &sb_font_text;
    }
}

static void d_begin(void) { lv_canvas_init_layer(U.canvas, &U.layer); }
static void d_end(void) { lv_canvas_finish_layer(U.canvas, &U.layer); }

static void d_rect(int x, int y, int w, int h, uint32_t color, int radius) {
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = lv_color_hex(color);
    dsc.radius = radius;
    lv_area_t a = {x, y, x + w - 1, y + h - 1};
    lv_draw_rect(&U.layer, &dsc, &a);
}

static void d_clear(uint32_t color) { d_rect(0, 0, 466, 466, color, 0); }

static void d_circle(int x, int y, int r, uint32_t color, bool filled) {
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.radius = LV_RADIUS_CIRCLE;
    if (filled) {
        dsc.bg_color = lv_color_hex(color);
    } else {
        dsc.bg_opa = LV_OPA_TRANSP;
        dsc.border_color = lv_color_hex(color);
        dsc.border_width = 4;
        dsc.border_opa = LV_OPA_COVER;
    }
    lv_area_t a = {x - r, y - r, x + r, y + r};
    lv_draw_rect(&U.layer, &dsc, &a);
}

static void d_line(int x1, int y1, int x2, int y2, uint32_t color, int width) {
    lv_draw_line_dsc_t dsc;
    lv_draw_line_dsc_init(&dsc);
    dsc.color = lv_color_hex(color);
    dsc.width = width;
    dsc.round_start = dsc.round_end = 1;
    dsc.p1.x = x1;
    dsc.p1.y = y1;
    dsc.p2.x = x2;
    dsc.p2.y = y2;
    lv_draw_line(&U.layer, &dsc);
}

/** y is the middle of the line, x depends on the alignment. */
static void d_text(const char *text, int x, int y, sb_text_size_t size, uint32_t color, sb_align_t align) {
    lv_draw_label_dsc_t dsc;
    lv_draw_label_dsc_init(&dsc);
    dsc.font = app_font(size);
    dsc.color = lv_color_hex(color);
    dsc.text = text;
    dsc.text_local = 1;
    const int32_t h = lv_font_get_line_height(dsc.font);
    lv_area_t a = {x - 466, y - h / 2, x + 466, y + h / 2};
    if (align == SB_ALIGN_LEFT) {
        a.x1 = x;
        dsc.align = LV_TEXT_ALIGN_LEFT;
    } else if (align == SB_ALIGN_RIGHT) {
        a.x2 = x;
        dsc.align = LV_TEXT_ALIGN_RIGHT;
    } else {
        dsc.align = LV_TEXT_ALIGN_CENTER;
    }
    lv_draw_label(&U.layer, &dsc, &a);
}

static const sb_draw_t DRAWER = {d_begin, d_end, d_clear, d_text, d_circle, d_rect, d_line};

static void on_clock_tap(lv_event_t *e) {
    (void)e;
    sb_core_open_launcher(); /* apps, Claude and Wi-Fi */
}

/* ---- Wi-Fi screens */

static void on_wifi_open(lv_event_t *e) {
    (void)e;
    sb_core_open_wifi();
}
static void on_wifi_back(lv_event_t *e) {
    (void)e;
    sb_core_wifi_back();
}
static void on_wifi_row(lv_event_t *e) {
    sb_core_wifi_open_profile((int)(intptr_t)lv_event_get_user_data(e));
}
static void on_wifi_use(lv_event_t *e) {
    (void)e;
    sb_core_wifi_use();
}
static void on_wifi_forget(lv_event_t *e) {
    (void)e;
    sb_core_wifi_forget();
}
static void on_wifi_scan(lv_event_t *e) {
    (void)e;
    sb_core_wifi_scan();
}
static void on_wifi_net(lv_event_t *e) {
    sb_core_wifi_pick((int)(intptr_t)lv_event_get_user_data(e));
}
static void on_wifi_phone(lv_event_t *e) {
    (void)e;
    sb_core_wifi_phone();
}
static void on_wifi_join(lv_event_t *e) {
    (void)e;
    sb_core_wifi_join(U.password);
}

/* Keyboard: five big keys per row, the characters spread over pages. Labels use
 * only characters the device fonts have. Keys 0..14 type, 15..18 are controls. */
enum { K_DELETE = 15, K_SHIFT, K_MODE, K_PAGE, K_COUNT };
enum { KM_LETTERS, KM_DIGITS, KM_SIGNS, KM_COUNT };
static const char *const PAGES_LOWER[2][15] = {
    {"a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k", "l", "m", "n", "o"},
    {"p", "q", "r", "s", "t", "u", "v", "w", "x", "y", "z", "-", "_", ".", "@"},
};
static const char *const PAGES_UPPER[2][15] = {
    {"A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M", "N", "O"},
    {"P", "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z", "-", "_", ".", "@"},
};
static const char *const PAGES_DIGITS[1][15] = {
    {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "!", "?", "#", "$", "%"},
};
static const char *const PAGES_SIGNS[2][15] = {
    {"&", "*", "+", "=", "/", "(", ")", "[", "]", "{", "}", "<", ">", ";", ":"},
    {",", "\"", "'", "\\", "|", "~", "^", "`", " ", "-", "_", ".", "@", "#", "!"},
};
static const int PAGE_COUNT[KM_COUNT] = {2, 1, 2};
static const char *const MODE_NEXT[KM_COUNT] = {"123", "#+=", "abc"}; /* label: where the key leads */
static const char *const PAGE_LABEL[2][2] = {{"1/1", ""}, {"1/2", "2/2"}};

static struct {
    int mode, page;
    bool upper;
    const char *map[K_COUNT + 5]; /* 19 keys, 3 line breaks, the end */
} K;

static const char *key_char(int i) {
    switch (K.mode) {
    case KM_DIGITS: return PAGES_DIGITS[0][i];
    case KM_SIGNS: return PAGES_SIGNS[K.page][i];
    default: return K.upper ? PAGES_UPPER[K.page][i] : PAGES_LOWER[K.page][i];
    }
}

static void keys_build(void) {
    int n = 0;
    for (int i = 0; i < 15; i++) {
        K.map[n++] = key_char(i);
        if (i % 5 == 4) K.map[n++] = "\n";
    }
    K.map[n++] = "<-";
    K.map[n++] = K.mode == KM_LETTERS ? (K.upper ? "abc" : "ABC") : "";
    K.map[n++] = MODE_NEXT[K.mode];
    K.map[n++] = PAGE_LABEL[PAGE_COUNT[K.mode] - 1][K.page];
    K.map[n] = "";
    lv_buttonmatrix_set_map(U.wk_keys, K.map);
    lv_buttonmatrix_clear_button_ctrl(U.wk_keys, K_SHIFT, LV_BUTTONMATRIX_CTRL_HIDDEN);
    lv_buttonmatrix_clear_button_ctrl(U.wk_keys, K_PAGE, LV_BUTTONMATRIX_CTRL_HIDDEN);
    if (K.mode != KM_LETTERS) lv_buttonmatrix_set_button_ctrl(U.wk_keys, K_SHIFT, LV_BUTTONMATRIX_CTRL_HIDDEN);
    if (PAGE_COUNT[K.mode] == 1) lv_buttonmatrix_set_button_ctrl(U.wk_keys, K_PAGE, LV_BUTTONMATRIX_CTRL_HIDDEN);
}

static void keys_reset(void) {
    K.mode = KM_LETTERS;
    K.page = 0;
    K.upper = false;
    keys_build();
}

static void show_password(void) {
    char shown[SB_WIFI_PASS_LEN + 4];
    lv_snprintf(shown, sizeof(shown), "%s|", U.password);
    lv_label_set_text(U.wk_field, shown);
}

static void on_key(lv_event_t *e) {
    (void)e;
    const uint32_t id = lv_buttonmatrix_get_selected_button(U.wk_keys);
    if (id == LV_BUTTONMATRIX_BUTTON_NONE || id >= K_COUNT) return;
    const size_t len = strlen(U.password);
    switch (id) {
    case K_DELETE:
        if (len > 0) U.password[len - 1] = '\0';
        break;
    case K_SHIFT:
        K.upper = !K.upper;
        keys_build();
        break;
    case K_MODE:
        K.mode = (K.mode + 1) % KM_COUNT;
        K.page = 0;
        keys_build();
        break;
    case K_PAGE:
        K.page = (K.page + 1) % PAGE_COUNT[K.mode];
        keys_build();
        break;
    default: {
        const char *c = key_char((int)id);
        if (len + strlen(c) < sizeof(U.password)) strcat(U.password, c);
        break;
    }
    }
    show_password();
}

static lv_obj_t *wifi_list(lv_obj_t *parent, int32_t y, int32_t h) {
    lv_obj_t *l = lv_obj_create(parent);
    lv_obj_remove_style_all(l);
    lv_obj_set_size(l, 344, h);
    lv_obj_align(l, LV_ALIGN_TOP_MID, 0, y);
    lv_obj_set_flex_flow(l, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(l, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(l, 10, 0);
    lv_obj_set_style_pad_bottom(l, 10, 0);
    lv_obj_set_scroll_dir(l, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(l, LV_SCROLLBAR_MODE_OFF);
    return l;
}

/* A row: name on top, a quieter line below. */
static lv_obj_t *wifi_row(lv_obj_t *list, lv_event_cb_t cb, int index, lv_obj_t **name, lv_obj_t **sub) {
    lv_obj_t *b = lv_button_create(list);
    lv_obj_remove_style_all(b);
    lv_obj_set_size(b, 330, 76);
    lv_obj_set_style_radius(b, 22, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(C_RAISED), 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(b, lv_color_hex(C_DAWN), 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(C_LINE), LV_STATE_PRESSED);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, (void *)(intptr_t)index);
    *name = lv_label_create(b);
    lv_obj_set_style_text_font(*name, &sb_font_text, 0);
    lv_obj_set_style_text_color(*name, lv_color_hex(C_PAPER), 0);
    lv_label_set_long_mode(*name, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(*name, 290);
    lv_obj_align(*name, LV_ALIGN_TOP_LEFT, 20, sub ? 12 : 22);
    if (sub) {
        *sub = lv_label_create(b);
        lv_obj_set_style_text_font(*sub, &sb_font_small, 0);
        lv_obj_set_style_text_color(*sub, lv_color_hex(C_MIST), 0);
        lv_obj_align(*sub, LV_ALIGN_TOP_LEFT, 20, 42);
    }
    return b;
}

static lv_obj_t *panel(lv_obj_t *parent) {
    lv_obj_t *p = lv_obj_create(parent);
    lv_obj_remove_style_all(p);
    lv_obj_set_size(p, LV_PCT(100), LV_PCT(100));
    lv_obj_set_scrollable(p, false);
    return p;
}

static void build_wifi_screens(lv_obj_t *scr) {
    U.wifi = layer(scr, C_NIGHT);
    U.wifi_title = text(U.wifi, &sb_font_title, C_PAPER, LV_ALIGN_TOP_MID, 34);
    lv_label_set_long_mode(U.wifi_title, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(U.wifi_title, 300);

    /* Saved profiles */
    U.wl_panel = panel(U.wifi);
    U.wl_list = wifi_list(U.wl_panel, 94, CAP_TOP - 94);
    U.wl_empty = text(U.wl_list, &sb_font_small, C_MIST, LV_ALIGN_TOP_MID, 0);
    wrap(U.wl_empty, 300);
    lv_obj_set_style_pad_ver(U.wl_empty, 24, 0);
    for (int i = 0; i < SB_MAX_WIFI; i++) {
        U.wl_rows[i] = wifi_row(U.wl_list, on_wifi_row, i, &U.wl_names[i], &U.wl_states[i]);
    }
    /* Add a network: type it here, or with a phone through the clock's hotspot. Last in the list. */
    lv_obj_t *add = lv_obj_create(U.wl_list);
    lv_obj_remove_style_all(add);
    lv_obj_set_size(add, 340, 80);
    lv_obj_set_scrollable(add, false);
    U.wl_add = pill(add, C_RAISED, C_PAPER, on_wifi_scan, &U.wl_add_label);
    lv_obj_set_size(U.wl_add, 165, 80);
    lv_obj_set_style_text_font(U.wl_add_label, &sb_font_small, 0);
    lv_obj_align(U.wl_add, LV_ALIGN_LEFT_MID, 0, 0);
    U.wl_phone = pill(add, C_DAWN, C_NIGHT, on_wifi_phone, &U.wl_phone_label);
    lv_obj_set_size(U.wl_phone, 165, 80);
    lv_obj_set_style_text_font(U.wl_phone_label, &sb_font_small, 0);
    lv_obj_align(U.wl_phone, LV_ALIGN_RIGHT_MID, 0, 0);

    /* With a phone: a QR code to join the hotspot, the same as text below. */
    U.wh_panel = panel(U.wifi);
    U.wh_qr = lv_qrcode_create(U.wh_panel);
    lv_qrcode_set_size(U.wh_qr, 168);
    lv_qrcode_set_dark_color(U.wh_qr, lv_color_hex(C_NIGHT));
    lv_qrcode_set_light_color(U.wh_qr, lv_color_hex(0xffffff));
    lv_obj_set_style_border_color(U.wh_qr, lv_color_hex(0xffffff), 0);
    lv_obj_set_style_border_width(U.wh_qr, 8, 0);
    lv_obj_align(U.wh_qr, LV_ALIGN_TOP_MID, 0, 80);
    U.wh_hint = text(U.wh_panel, &sb_font_small, C_PAPER, LV_ALIGN_TOP_MID, 272);
    U.wh_details = text(U.wh_panel, &sb_font_small, C_MIST, LV_ALIGN_TOP_MID, 300);
    wrap(U.wh_details, 330);
    U.wh_state = text(U.wh_panel, &sb_font_text, C_DAWN, LV_ALIGN_CENTER, 0);
    wrap(U.wh_state, 320);

    /* One profile */
    U.wp_panel = panel(U.wifi);
    U.wp_state = text(U.wp_panel, &sb_font_small, C_MIST, LV_ALIGN_TOP_MID, 84);
    U.wp_use = pill(U.wp_panel, C_DAWN, C_NIGHT, on_wifi_use, &U.wp_use_label);
    lv_obj_set_size(U.wp_use, 300, 84);
    lv_obj_align(U.wp_use, LV_ALIGN_TOP_MID, 0, 126);
    U.wp_forget = pill(U.wp_panel, C_NIGHT, C_ROSE, on_wifi_forget, &U.wp_forget_label);
    lv_obj_set_size(U.wp_forget, 300, 84);
    lv_obj_set_style_border_width(U.wp_forget, 2, 0);
    lv_obj_set_style_border_color(U.wp_forget, lv_color_hex(C_ROSE), 0);
    lv_obj_align(U.wp_forget, LV_ALIGN_TOP_MID, 0, 226);

    /* Networks nearby */
    U.ws_panel = panel(U.wifi);
    U.ws_spinner = lv_spinner_create(U.ws_panel);
    lv_obj_set_size(U.ws_spinner, 56, 56);
    lv_obj_align(U.ws_spinner, LV_ALIGN_TOP_MID, 0, 150);
    lv_obj_set_style_arc_color(U.ws_spinner, lv_color_hex(C_LINE), LV_PART_MAIN);
    lv_obj_set_style_arc_color(U.ws_spinner, lv_color_hex(C_SKY), LV_PART_INDICATOR);
    lv_obj_set_style_arc_width(U.ws_spinner, 5, LV_PART_MAIN);
    lv_obj_set_style_arc_width(U.ws_spinner, 5, LV_PART_INDICATOR);
    U.ws_list = wifi_list(U.ws_panel, 94, CAP_TOP - 94);
    U.ws_none = text(U.ws_list, &sb_font_small, C_MIST, LV_ALIGN_TOP_MID, 0);
    lv_obj_set_style_pad_ver(U.ws_none, 24, 0);
    for (int i = 0; i < SB_MAX_NETS; i++) {
        U.ws_rows[i] = wifi_row(U.ws_list, on_wifi_net, i, &U.ws_names[i], &U.ws_open[i]);
    }
    U.ws_again = pill(U.ws_list, C_RAISED, C_PAPER, on_wifi_scan, &U.ws_again_label);
    lv_obj_set_size(U.ws_again, 300, 80);
    lv_obj_set_style_text_font(U.ws_again_label, &sb_font_text, 0);

    /* Password with an on-screen keyboard */
    U.wk_panel = panel(U.wifi);
    U.wk_field = lv_label_create(U.wk_panel);
    lv_obj_set_style_text_font(U.wk_field, &sb_font_text, 0);
    lv_obj_set_style_text_color(U.wk_field, lv_color_hex(C_PAPER), 0);
    lv_obj_set_style_bg_color(U.wk_field, lv_color_hex(C_RAISED), 0);
    lv_obj_set_style_bg_opa(U.wk_field, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(U.wk_field, 14, 0);
    lv_obj_set_style_pad_hor(U.wk_field, 16, 0);
    lv_obj_set_style_pad_ver(U.wk_field, 8, 0);
    lv_obj_set_size(U.wk_field, 300, 46);
    lv_label_set_long_mode(U.wk_field, LV_LABEL_LONG_MODE_CLIP);
    lv_obj_align(U.wk_field, LV_ALIGN_TOP_MID, 0, 78);
    U.wk_keys = lv_buttonmatrix_create(U.wk_panel);
    lv_obj_set_size(U.wk_keys, 420, CAP_TOP - 152 - 6);
    lv_obj_align(U.wk_keys, LV_ALIGN_TOP_MID, 0, 152);
    lv_obj_set_style_bg_opa(U.wk_keys, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(U.wk_keys, 0, 0);
    lv_obj_set_style_pad_all(U.wk_keys, 0, 0);
    lv_obj_set_style_pad_gap(U.wk_keys, 4, 0);
    lv_obj_set_style_bg_color(U.wk_keys, lv_color_hex(C_RAISED), LV_PART_ITEMS);
    lv_obj_set_style_bg_color(U.wk_keys, lv_color_hex(C_LINE), LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_obj_set_style_text_color(U.wk_keys, lv_color_hex(C_PAPER), LV_PART_ITEMS);
    lv_obj_set_style_radius(U.wk_keys, 8, LV_PART_ITEMS);
    lv_obj_set_style_border_width(U.wk_keys, 0, LV_PART_ITEMS);
    lv_obj_set_style_shadow_width(U.wk_keys, 0, LV_PART_ITEMS);
    lv_obj_set_style_text_font(U.wk_keys, &sb_font_text, LV_PART_ITEMS);
    keys_reset();
    lv_obj_add_event_cb(U.wk_keys, on_key, LV_EVENT_VALUE_CHANGED, NULL);
    U.wk_join = cap(U.wk_panel, C_DAWN, C_NIGHT, on_wifi_join, &U.wk_join_label);
    cap_place(U.wk_join, U.wk_join_label, 1);

    U.wifi_note = text(U.wifi, &sb_font_small, C_ROSE, LV_ALIGN_TOP_MID, 126);
    wrap(U.wifi_note, 320);
    U.wifi_back = cap(U.wifi, C_RAISED, C_PAPER, on_wifi_back, &U.wifi_back_label);
}

/* Push to talk: hold to speak, let go to send. */
static void on_mic(lv_event_t *e) {
    const lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED) sb_core_talk_press();
    if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) sb_core_talk_release();
}

static void on_launch(lv_event_t *e) {
    sb_core_open_app((int)(intptr_t)lv_event_get_user_data(e));
}

static void on_back(lv_event_t *e) {
    (void)e;
    sb_core_close_app();
}

static void on_app_press(lv_event_t *e) {
    (void)e;
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(), &p);
    sb_core_app_tap(p.x, p.y);
}

#define LCD_HALF 233 /* half of the 466 px screen */

/* ---- The menu */

enum { M_APPS, M_TALK, M_WIFI, M_BRIGHTNESS, M_BATTERY, M_INFO, M_COUNT };

static const struct {
    const char *icon;
    uint32_t color;
} MENU[M_COUNT] = {
    [M_APPS] = {SB_ICON_APPS, 0xe0773d},
    [M_TALK] = {SB_ICON_TALK, 0x7a68e0},
    [M_WIFI] = {SB_ICON_WIFI, 0x2f86d8},
    [M_BRIGHTNESS] = {SB_ICON_BRIGHTNESS, 0xc98a12},
    [M_BATTERY] = {SB_ICON_BATTERY, 0x3f9a4f},
    [M_INFO] = {SB_ICON_INFO, 0x2f9c7f},
};

static void on_menu(lv_event_t *e) {
    switch ((int)(intptr_t)lv_event_get_user_data(e)) {
    case M_APPS: sb_core_open_apps(); break;
    case M_TALK: sb_core_open_talk(); break;
    case M_WIFI: sb_core_open_wifi(); break;
    case M_BRIGHTNESS: sb_core_open_brightness(); break;
    case M_BATTERY: sb_core_open_battery(); break;
    case M_INFO: sb_core_open_info(); break;
    default: break;
    }
}

static void on_menu_back(lv_event_t *e) {
    (void)e;
    sb_core_back_to_menu();
}

/* Places the entries evenly on a circle, the first at the top. */
static void layout_menu(bool ai) {
    int n = 0;
    for (int i = 0; i < M_COUNT; i++) n += (i != M_TALK || ai);
    int k = 0;
    for (int i = 0; i < M_COUNT; i++) {
        const bool on = i != M_TALK || ai;
        lv_obj_set_hidden(U.menu_items[i], !on);
        if (!on) continue;
        const int32_t angle = -900 + k * 3600 / n; /* tenths of a degree */
        const int32_t r = 148;
        const int32_t x = r * lv_trigo_cos((int16_t)(angle / 10)) / LV_TRIGO_SIN_MAX;
        const int32_t y = r * lv_trigo_sin((int16_t)(angle / 10)) / LV_TRIGO_SIN_MAX;
        lv_obj_align(U.menu_items[i], LV_ALIGN_CENTER, x, y + 14); /* + half the label below the dot */
        k++;
    }
}

static lv_obj_t *back_cap(lv_obj_t *parent, lv_event_cb_t cb, lv_obj_t **label) {
    return cap(parent, C_RAISED, C_PAPER, cb, label);
}

static void on_bright_arc(lv_event_t *e) {
    sb_core_set_day_brightness((int)lv_arc_get_value(lv_event_get_target_obj(e)));
}
static void on_bright_step(lv_event_t *e) {
    sb_core_set_day_brightness(sb_core_view()->day_brightness + (int)(intptr_t)lv_event_get_user_data(e));
}

static lv_obj_t *round_button(lv_obj_t *parent, const char *icon, int step) {
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_remove_style_all(b);
    lv_obj_set_size(b, 90, 90);
    lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(C_RAISED), 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_transform_scale(b, 230, LV_STATE_PRESSED);
    lv_obj_set_style_transform_pivot_x(b, 45, 0);
    lv_obj_set_style_transform_pivot_y(b, 45, 0);
    lv_obj_add_event_cb(b, on_bright_step, LV_EVENT_CLICKED, (void *)(intptr_t)step);
    lv_obj_t *l = lv_label_create(b);
    lv_obj_set_style_text_font(l, &sb_font_icons, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(C_PAPER), 0);
    lv_obj_set_style_transform_scale(l, 180, 0);
    lv_obj_set_style_transform_pivot_x(l, LV_PCT(50), 0);
    lv_obj_set_style_transform_pivot_y(l, LV_PCT(50), 0);
    lv_label_set_text(l, icon);
    lv_obj_center(l);
    return b;
}

static void on_update(lv_event_t *e) {
    (void)e;
    if (sb_core_view()->update == SB_UPDATE_FOUND) {
        sb_core_install_update();
    } else {
        sb_core_check_update();
    }
}

static void on_power_mode(lv_event_t *e) {
    sb_core_set_power_mode((sb_power_t)(intptr_t)lv_event_get_user_data(e));
}

static void build_menu(lv_obj_t *scr) {
    U.launcher = layer(scr, C_NIGHT);
    U.menu_ai = -1;
    /* The time in the middle; a tap there goes back to the clock. */
    U.menu_center = lv_button_create(U.launcher);
    lv_obj_remove_style_all(U.menu_center);
    lv_obj_set_size(U.menu_center, 176, 176);
    lv_obj_set_style_radius(U.menu_center, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(U.menu_center, lv_color_hex(C_RAISED), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(U.menu_center, LV_OPA_50, LV_STATE_PRESSED);
    lv_obj_center(U.menu_center);
    lv_obj_add_event_cb(U.menu_center, on_back, LV_EVENT_CLICKED, NULL);
    U.menu_time = text(U.menu_center, &sb_font_time_menu, C_PAPER, LV_ALIGN_CENTER, -10);
    U.menu_hint = text(U.menu_center, &sb_font_small, C_MIST, LV_ALIGN_CENTER, 40);

    for (int i = 0; i < M_COUNT; i++) {
        lv_obj_t *item = lv_button_create(U.launcher);
        lv_obj_remove_style_all(item);
        lv_obj_set_size(item, 128, 116);
        lv_obj_set_style_transform_scale(item, 232, LV_STATE_PRESSED);
        lv_obj_set_style_transform_pivot_x(item, 64, 0);
        lv_obj_set_style_transform_pivot_y(item, 42, 0);
        lv_obj_add_event_cb(item, on_menu, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        lv_obj_t *dot = lv_obj_create(item);
        lv_obj_remove_style_all(dot);
        lv_obj_set_size(dot, 84, 84);
        lv_obj_align(dot, LV_ALIGN_TOP_MID, 0, 0);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(dot, lv_color_hex(MENU[i].color), 0);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
        lv_obj_set_clickable(dot, false);
        lv_obj_t *icon = lv_label_create(dot);
        lv_obj_set_style_text_font(icon, &sb_font_icons, 0);
        lv_obj_set_style_text_color(icon, lv_color_hex(0xffffff), 0);
        lv_label_set_text(icon, MENU[i].icon);
        lv_obj_center(icon);
        lv_obj_t *label = text(item, &sb_font_small, C_PAPER, LV_ALIGN_BOTTOM_MID, 0);
        U.menu_items[i] = item;
        U.menu_dots[i] = dot;
        U.menu_labels[i] = label;
    }

    /* Apps */
    U.apps = layer(scr, C_NIGHT);
    U.apps_title = text(U.apps, &sb_font_title, C_PAPER, LV_ALIGN_TOP_MID, 40);
    lv_obj_t *app_list = wifi_list(U.apps, 84, CAP_TOP - 84);
    for (int i = 0; i < SB_MAX_APPS; i++) {
        U.launcher_btns[i] = pill(app_list, C_RAISED, C_PAPER, on_launch, &U.launcher_labels[i]);
        lv_obj_set_size(U.launcher_btns[i], 330, 80);
        lv_obj_set_style_text_font(U.launcher_labels[i], &sb_font_text, 0);
        lv_obj_remove_event_cb(U.launcher_btns[i], on_launch);
        lv_obj_add_event_cb(U.launcher_btns[i], on_launch, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
    U.apps_empty = text(U.apps, &sb_font_text, C_MIST, LV_ALIGN_CENTER, -10);
    wrap(U.apps_empty, 300);
    U.apps_back = back_cap(U.apps, on_menu_back, &U.apps_back_label);

    /* Brightness: a ring to drag, minus and plus for small steps */
    U.bright = layer(scr, C_NIGHT);
    U.bright_title = text(U.bright, &sb_font_title, C_PAPER, LV_ALIGN_TOP_MID, 40);
    U.bright_arc = lv_arc_create(U.bright);
    lv_obj_set_size(U.bright_arc, 300, 300);
    lv_obj_center(U.bright_arc);
    lv_arc_set_bg_angles(U.bright_arc, 160, 20);
    lv_arc_set_range(U.bright_arc, SB_DAY_BRIGHTNESS_MIN, 100);
    lv_obj_set_style_arc_width(U.bright_arc, 26, LV_PART_MAIN);
    lv_obj_set_style_arc_width(U.bright_arc, 26, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(U.bright_arc, lv_color_hex(C_LINE), LV_PART_MAIN);
    lv_obj_set_style_arc_color(U.bright_arc, lv_color_hex(MENU[M_BRIGHTNESS].color), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(U.bright_arc, lv_color_hex(C_PAPER), LV_PART_KNOB);
    lv_obj_set_style_pad_all(U.bright_arc, 8, LV_PART_KNOB);
    lv_obj_add_event_cb(U.bright_arc, on_bright_arc, LV_EVENT_VALUE_CHANGED, NULL);
    U.bright_icon = lv_label_create(U.bright);
    lv_obj_set_style_text_font(U.bright_icon, &sb_font_icons, 0);
    lv_obj_set_style_text_color(U.bright_icon, lv_color_hex(MENU[M_BRIGHTNESS].color), 0);
    lv_label_set_text(U.bright_icon, SB_ICON_BRIGHTNESS);
    lv_obj_align(U.bright_icon, LV_ALIGN_CENTER, 0, -54);
    U.bright_value = text(U.bright, &sb_font_time_menu, C_PAPER, LV_ALIGN_CENTER, 2);
    U.bright_minus = round_button(U.bright, SB_ICON_MINUS, -10);
    lv_obj_align(U.bright_minus, LV_ALIGN_CENTER, -56, 88);
    U.bright_plus = round_button(U.bright, SB_ICON_PLUS, 10);
    lv_obj_align(U.bright_plus, LV_ALIGN_CENTER, 56, 88);
    U.bright_note = text(U.bright, &sb_font_small, C_MIST, LV_ALIGN_CENTER, -62);
    wrap(U.bright_note, 220);
    U.bright_back = back_cap(U.bright, on_menu_back, &U.bright_back_label);

    /* Info: a few lines, label left, value right */
    U.info = layer(scr, C_NIGHT);
    U.info_title = text(U.info, &sb_font_title, C_PAPER, LV_ALIGN_TOP_MID, 40);
    /* Two columns: the label right-aligned up to the middle, the value after it. */
    for (int i = 0; i < 5; i++) {
        U.info_keys[i] = text(U.info, &sb_font_small, C_MIST, LV_ALIGN_TOP_RIGHT, 0);
        lv_obj_set_width(U.info_keys[i], 150);
        lv_obj_set_style_text_align(U.info_keys[i], LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_align(U.info_keys[i], LV_ALIGN_TOP_RIGHT, -(LCD_HALF + 8), 86 + i * 36);
        U.info_values[i] = text(U.info, &sb_font_text, C_PAPER, LV_ALIGN_TOP_LEFT, 0);
        lv_label_set_long_mode(U.info_values[i], LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_size(U.info_values[i], 200, 34); /* one line, long names end in dots */
        lv_obj_set_style_text_align(U.info_values[i], LV_TEXT_ALIGN_LEFT, 0);
        lv_obj_align(U.info_values[i], LV_ALIGN_TOP_LEFT, LCD_HALF + 8, 82 + i * 36);
    }
    /* One button for the whole update: its label says where it stands. */
    U.info_update = pill(U.info, C_RAISED, C_PAPER, on_update, &U.info_update_label);
    lv_obj_set_size(U.info_update, 330, 84);
    lv_obj_set_style_text_font(U.info_update_label, &sb_font_text, 0);
    lv_obj_align(U.info_update, LV_ALIGN_TOP_MID, 0, 274);
    U.info_back = back_cap(U.info, on_menu_back, &U.info_back_label);

    /* Battery: level, measured time left, and the four power modes as 2 x 2 tiles */
    U.batt_scr = layer(scr, C_NIGHT);
    U.bs_title = text(U.batt_scr, &sb_font_title, C_PAPER, LV_ALIGN_TOP_MID, 36);
    U.bs_level = text(U.batt_scr, &sb_font_text, C_PAPER, LV_ALIGN_TOP_MID, 82);
    U.bs_runtime = text(U.batt_scr, &sb_font_small, C_MIST, LV_ALIGN_TOP_MID, 112);
    for (int i = 0; i < SB_POWER_COUNT; i++) {
        lv_obj_t *b = lv_button_create(U.batt_scr);
        lv_obj_remove_style_all(b);
        lv_obj_set_size(b, 182, 108);
        lv_obj_align(b, LV_ALIGN_TOP_MID, i % 2 ? 96 : -96, 140 + i / 2 * 116);
        lv_obj_set_style_radius(b, 18, 0);
        lv_obj_set_style_bg_color(b, lv_color_hex(C_RAISED), 0);
        lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(b, lv_color_hex(C_LINE), LV_STATE_PRESSED);
        lv_obj_set_style_border_color(b, lv_color_hex(MENU[M_BATTERY].color), 0);
        lv_obj_add_event_cb(b, on_power_mode, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        U.bs_names[i] = text(b, &sb_font_small, C_PAPER, LV_ALIGN_TOP_LEFT, 0);
        lv_obj_align(U.bs_names[i], LV_ALIGN_TOP_LEFT, 18, 12);
        U.bs_descs[i] = text(b, &sb_font_small, C_MIST, LV_ALIGN_TOP_LEFT, 0);
        lv_obj_set_style_text_opa(U.bs_descs[i], LV_OPA_80, 0);
        lv_obj_align(U.bs_descs[i], LV_ALIGN_TOP_LEFT, 18, 42);
        wrap(U.bs_descs[i], 150);
        lv_obj_set_style_text_align(U.bs_descs[i], LV_TEXT_ALIGN_LEFT, 0);
        U.bs_rows[i] = b;
    }
    U.bs_back = back_cap(U.batt_scr, on_menu_back, &U.bs_back_label);
}

static void on_power_yes(lv_event_t *e) {
    (void)e;
    sb_core_power_off_confirm();
}
static void on_power_no(lv_event_t *e) {
    (void)e;
    sb_core_power_off_cancel();
}

static void build_power_off(lv_obj_t *scr) {
    U.poweroff = layer(scr, C_NIGHT);
    U.po_title = text(U.poweroff, &sb_font_title, C_PAPER, LV_ALIGN_TOP_MID, 90);
    U.po_next = text(U.poweroff, &sb_font_text, C_DAWN, LV_ALIGN_TOP_MID, 134);
    wrap(U.po_next, 320);
    U.po_warn = text(U.poweroff, &sb_font_small, C_MIST, LV_ALIGN_TOP_MID, 174);
    wrap(U.po_warn, 310);
    U.po_yes = pill(U.poweroff, C_NIGHT, C_ROSE, on_power_yes, &U.po_yes_label);
    lv_obj_set_size(U.po_yes, 300, 86);
    lv_obj_set_style_border_width(U.po_yes, 2, 0);
    lv_obj_set_style_border_color(U.po_yes, lv_color_hex(C_ROSE), 0);
    lv_obj_set_style_text_font(U.po_yes_label, &sb_font_text, 0);
    lv_obj_align(U.po_yes, LV_ALIGN_TOP_MID, 0, 272);
    U.po_no = cap(U.poweroff, C_DAWN, C_NIGHT, on_power_no, &U.po_no_label);
}

static void build_app_screens(lv_obj_t *scr) {
    build_menu(scr);
    U.app = layer(scr, C_NIGHT);
    U.canvas = lv_canvas_create(U.app);
    lv_draw_buf_t *buf = lv_draw_buf_create(466, 466, LV_COLOR_FORMAT_NATIVE, LV_STRIDE_AUTO);
    lv_canvas_set_draw_buf(U.canvas, buf);
    lv_canvas_fill_bg(U.canvas, lv_color_hex(C_NIGHT), LV_OPA_COVER);
    lv_obj_center(U.canvas);
    lv_obj_set_clickable(U.canvas, true);
    lv_obj_add_event_cb(U.canvas, on_app_press, LV_EVENT_PRESSED, NULL);
    U.app_error = text(U.app, &sb_font_small, C_PAPER, LV_ALIGN_CENTER, 0);
    wrap(U.app_error, 330);
    lv_obj_set_style_bg_color(U.app_error, lv_color_hex(C_RAISED), 0);
    lv_obj_set_style_bg_opa(U.app_error, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(U.app_error, 18, 0);
    lv_obj_set_style_radius(U.app_error, 18, 0);
    lv_obj_t *close_label;
    U.app_close = pill(U.app, C_RAISED, C_PAPER, on_back, &close_label);
    lv_obj_set_size(U.app_close, 68, 68);
    lv_obj_set_ext_click_area(U.app_close, 14);
    lv_label_set_text(close_label, "\xC3\x97"); /* × */
    lv_obj_align(U.app_close, LV_ALIGN_TOP_MID, 0, 6);
    lv_obj_set_style_bg_opa(U.app_close, LV_OPA_70, 0);

    U.talk = layer(scr, C_NIGHT);
    U.talk_title = text(U.talk, &sb_font_title, C_PAPER, LV_ALIGN_TOP_MID, 34);
    lv_label_set_text(U.talk_title, "Claude");
    U.talk_note = text(U.talk, &sb_font_small, C_MIST, LV_ALIGN_TOP_MID, 74);
    U.talk_mic = pill(U.talk, C_DAWN, C_NIGHT, on_mic, &U.talk_mic_label);
    lv_obj_remove_event_cb(U.talk_mic, on_mic);
    lv_obj_add_event_cb(U.talk_mic, on_mic, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(U.talk_mic, on_mic, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(U.talk_mic, on_mic, LV_EVENT_PRESS_LOST, NULL);
    lv_obj_set_size(U.talk_mic, 96, 96);
    lv_label_set_text(U.talk_mic_label, "\xE2\x80\xA6"); /* … while thinking */
    lv_obj_align(U.talk_mic, LV_ALIGN_TOP_MID, 0, 108);
    /* Like a record button: a dot to start, a square while recording. */
    U.talk_dot = lv_obj_create(U.talk_mic);
    lv_obj_remove_style_all(U.talk_dot);
    lv_obj_set_size(U.talk_dot, 34, 34);
    lv_obj_set_style_bg_color(U.talk_dot, lv_color_hex(C_NIGHT), 0);
    lv_obj_set_style_bg_opa(U.talk_dot, LV_OPA_COVER, 0);
    lv_obj_set_clickable(U.talk_dot, false);
    lv_obj_center(U.talk_dot);
    U.talk_status = text(U.talk, &sb_font_small, C_PAPER, LV_ALIGN_TOP_MID, 212);
    wrap(U.talk_status, 360);
    U.talk_heard = text(U.talk, &sb_font_small, C_MIST, LV_ALIGN_TOP_MID, 244);
    wrap(U.talk_heard, 380);
    lv_label_set_long_mode(U.talk_heard, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_height(U.talk_heard, 26);
    U.talk_text = text(U.talk, &sb_font_small, C_PAPER, LV_ALIGN_TOP_MID, 274);
    wrap(U.talk_text, 380);
    lv_obj_set_height(U.talk_text, CAP_TOP - 274 - 6);
    lv_obj_set_scrollable(U.talk_text, true); /* long answers scroll */
    U.talk_back = back_cap(U.talk, on_back, &U.talk_back_label);

    build_wifi_screens(scr);
    build_power_off(scr);
    sb_core_set_drawer(&DRAWER);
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
    U.connecting_wifi = pill(U.connecting, C_RAISED, C_PAPER, on_wifi_open, &U.connecting_wifi_label);
    lv_obj_set_size(U.connecting_wifi, 240, 84);
    lv_obj_set_style_text_font(U.connecting_wifi_label, &sb_font_text, 0);
    lv_obj_align(U.connecting_wifi, LV_ALIGN_BOTTOM_MID, 0, -36);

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

    /* Battery at the top: bolt while charging, outline with fill, percent. Hidden on boards without one. */
    U.batt = lv_obj_create(U.clock);
    lv_obj_remove_style_all(U.batt);
    lv_obj_set_size(U.batt, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(U.batt, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(U.batt, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(U.batt, 6, 0);
    lv_obj_align(U.batt, LV_ALIGN_TOP_MID, 0, 56);
    lv_obj_set_hidden(U.batt, true);

    static const lv_point_precise_t bolt[] = {{7, 0}, {1, 9}, {8, 8}, {2, 17}};
    U.batt_bolt = lv_line_create(U.batt);
    lv_line_set_points(U.batt_bolt, bolt, 4);
    lv_obj_set_style_line_width(U.batt_bolt, 2, 0);
    lv_obj_set_style_line_rounded(U.batt_bolt, true, 0);

    lv_obj_t *cell = lv_obj_create(U.batt);
    lv_obj_remove_style_all(cell);
    lv_obj_set_size(cell, 34, 16);
    U.batt_body = lv_obj_create(cell);
    lv_obj_remove_style_all(U.batt_body);
    lv_obj_set_size(U.batt_body, 31, 16);
    lv_obj_align(U.batt_body, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_set_style_border_width(U.batt_body, 2, 0);
    lv_obj_set_style_border_opa(U.batt_body, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(U.batt_body, 4, 0);
    U.batt_fill = lv_obj_create(U.batt_body);
    lv_obj_remove_style_all(U.batt_fill);
    lv_obj_set_size(U.batt_fill, 0, 8);
    lv_obj_align(U.batt_fill, LV_ALIGN_LEFT_MID, 4, 0);
    lv_obj_set_style_radius(U.batt_fill, 1, 0);
    lv_obj_set_style_bg_opa(U.batt_fill, LV_OPA_COVER, 0);
    U.batt_nub = lv_obj_create(cell);
    lv_obj_remove_style_all(U.batt_nub);
    lv_obj_set_size(U.batt_nub, 3, 6);
    lv_obj_align(U.batt_nub, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_set_style_radius(U.batt_nub, 1, 0);
    lv_obj_set_style_bg_opa(U.batt_nub, LV_OPA_COVER, 0);

    U.batt_label = lv_label_create(U.batt);
    lv_obj_set_style_text_font(U.batt_label, &sb_font_small, 0);

    /* Ringing */
    U.ringing = layer(scr, C_DAWN);
    U.breathe_from = lv_color_hex(C_DAWN);
    U.breathe_to = lv_color_hex(C_DAWN_LIGHT);
    U.ring_title = text(U.ringing, &sb_font_title, C_INK, LV_ALIGN_CENTER, -140);
    wrap(U.ring_title, 320);
    U.ring_time = text(U.ringing, &sb_font_time, C_INK, LV_ALIGN_CENTER, -50);
    U.snooze_btn = pill(U.ringing, C_NIGHT, C_PAPER, on_snooze, &U.snooze_label);
    lv_obj_set_size(U.snooze_btn, 320, 90);
    lv_obj_align(U.snooze_btn, LV_ALIGN_CENTER, 0, 62);
    U.stop_btn = pill(U.ringing, C_DAWN, C_INK, on_stop, &U.stop_label);
    lv_obj_set_size(U.stop_btn, 240, 80);
    lv_obj_set_style_border_width(U.stop_btn, 3, 0);
    lv_obj_set_style_border_color(U.stop_btn, lv_color_hex(C_INK), 0);
    lv_obj_set_style_bg_opa(U.stop_btn, LV_OPA_TRANSP, 0);
    lv_obj_align(U.stop_btn, LV_ALIGN_CENTER, 0, 157);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, U.ringing);
    lv_anim_set_exec_cb(&a, breathe);
    lv_anim_set_values(&a, 0, 255);
    lv_anim_set_duration(&a, 900);
    lv_anim_set_playback_duration(&a, 900);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_start(&a);

    lv_obj_set_clickable(U.clock, true);
    lv_obj_add_event_cb(U.clock, on_clock_tap, LV_EVENT_CLICKED, NULL);
    build_app_screens(scr);

    /* A finger always wobbles a little; only a real swipe scrolls a list, the rest is a tap. */
    for (lv_indev_t *i = lv_indev_get_next(NULL); i; i = lv_indev_get_next(i)) lv_indev_set_scroll_limit(i, 24);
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
    lv_obj_set_clickable(d, false); /* the tap belongs to the clock below, it opens the menu */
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
    lv_obj_set_style_bg_color(U.launcher, col(t, SB_COLOR_BACKGROUND), 0);
    lv_obj_set_style_text_color(U.menu_time, col(t, SB_COLOR_TIME), 0);
    lv_obj_set_style_text_color(U.menu_hint, col(t, SB_COLOR_TEXT), 0);
    for (int i = 0; i < M_COUNT; i++) lv_obj_set_style_text_color(U.menu_labels[i], col(t, SB_COLOR_TEXT), 0);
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

/* Low battery turns red; otherwise the skin's text color, bolt in its accent. */
static void update_battery(const sb_view_t *v) {
    lv_obj_set_hidden(U.batt, v->battery < 0);
    if (v->battery < 0) return;
    const bool low = v->battery <= SB_BATTERY_LOW && !v->charging;
    const lv_color_t c = low ? lv_color_hex(C_ROSE) : col(&v->theme, SB_COLOR_TEXT);
    lv_obj_set_style_border_color(U.batt_body, c, 0);
    lv_obj_set_style_bg_color(U.batt_fill, c, 0);
    lv_obj_set_style_bg_color(U.batt_nub, c, 0);
    lv_obj_set_style_text_color(U.batt_label, c, 0);
    lv_obj_set_width(U.batt_fill, v->battery * 23 / 100); /* inner width of the outline */
    lv_obj_set_style_line_color(U.batt_bolt, col(&v->theme, SB_COLOR_ACCENT), 0);
    lv_obj_set_hidden(U.batt_bolt, !v->charging);
    char percent[8];
    lv_snprintf(percent, sizeof(percent), "%d %%", v->battery);
    lv_label_set_text(U.batt_label, percent);
}

/* The QR code joins the hotspot: WIFI:T:WPA;S:<name>;P:<code>;; (name and code need no escaping). */
static void render_phone(const sb_view_t *v, const sb_view_t *o, bool entered) {
    const bool codes = v->phone == SB_PHONE_WAITING || v->phone == SB_PHONE_JOINED;
    if (entered || strcmp(v->phone_code, o->phone_code) != 0 || strcmp(v->phone_name, o->phone_name) != 0) {
        char qr[96];
        lv_snprintf(qr, sizeof(qr), "WIFI:T:WPA;S:%s;P:%s;;", v->phone_name, v->phone_code);
        if (v->phone_code[0]) lv_qrcode_update(U.wh_qr, qr, (uint32_t)strlen(qr));
        char details[128];
        lv_snprintf(details, sizeof(details), sb_text(v->locale, SB_TXT_PHONE_OR), v->phone_name, v->phone_code);
        lv_label_set_text(U.wh_details, details);
    }
    if (entered || v->phone != o->phone || strcmp(v->wifi_name, o->wifi_name) != 0) {
        lv_obj_set_hidden(U.wh_qr, !codes);
        lv_obj_set_hidden(U.wh_hint, !codes);
        lv_obj_set_hidden(U.wh_details, !codes);
        char state[96] = "";
        if (v->phone == SB_PHONE_JOINED) lv_snprintf(state, sizeof(state), "%s", sb_text(v->locale, SB_TXT_PHONE_JOINED));
        if (v->phone == SB_PHONE_SAVED) lv_snprintf(state, sizeof(state), sb_text(v->locale, SB_TXT_PHONE_SAVED), v->wifi_name);
        if (v->phone == SB_PHONE_FAILED) lv_snprintf(state, sizeof(state), "%s", sb_text(v->locale, SB_TXT_PHONE_FAILED));
        lv_label_set_text(U.wh_state, state);
        /* While the phone is connected the code stays visible, the state goes on top of the hint. */
        lv_obj_align(U.wh_state, LV_ALIGN_TOP_MID, 0, codes ? 268 : 190);
        lv_obj_set_hidden(U.wh_hint, !codes || v->phone == SB_PHONE_JOINED);
    }
}

static const char *wifi_state(const sb_view_t *v, int i) {
    if (i != v->wifi.active) return sb_text(v->locale, SB_TXT_WIFI_NOT_CONNECTED);
    return sb_text(v->locale, v->wifi.link == SB_WIFI_CONNECTED ? SB_TXT_WIFI_CONNECTED : SB_TXT_WIFI_CONNECTING);
}

static void render_wifi(const sb_view_t *v, const sb_view_t *o, bool f) {
    const sb_wifi_screen_t w = v->wifi_screen;
    const bool entered = f || o->mode != SB_MODE_WIFI || o->wifi_screen != w;
    show(U.wl_panel, w == SB_WIFI_LIST);
    show(U.wp_panel, w == SB_WIFI_PROFILE);
    show(U.ws_panel, w == SB_WIFI_SCAN);
    show(U.wk_panel, w == SB_WIFI_PASSWORD);
    show(U.wh_panel, w == SB_WIFI_PHONE);
    if (f || o->mode != SB_MODE_WIFI) {
        lv_label_set_text(U.wl_empty, sb_text(v->locale, SB_TXT_WIFI_EMPTY));
        lv_label_set_text(U.wl_add_label, sb_text(v->locale, SB_TXT_WIFI_HERE));
        lv_label_set_text(U.wl_phone_label, sb_text(v->locale, SB_TXT_WIFI_WITH_PHONE));
        lv_label_set_text(U.wh_hint, sb_text(v->locale, SB_TXT_PHONE_SCAN));
        lv_label_set_text(U.wp_use_label, sb_text(v->locale, SB_TXT_WIFI_USE));
        lv_label_set_text(U.wp_forget_label, sb_text(v->locale, SB_TXT_WIFI_FORGET));
        lv_label_set_text(U.ws_none, sb_text(v->locale, SB_TXT_WIFI_NONE_FOUND));
        lv_label_set_text(U.ws_again_label, sb_text(v->locale, SB_TXT_WIFI_SEARCH_AGAIN));
        lv_label_set_text(U.wk_join_label, sb_text(v->locale, SB_TXT_WIFI_USE));
        lv_label_set_text(U.wifi_back_label, sb_text(v->locale, SB_TXT_WIFI_BACK));
    }
    if (entered) {
        const char *title = w == SB_WIFI_LIST    ? sb_text(v->locale, SB_TXT_WIFI)
                            : w == SB_WIFI_SCAN  ? sb_text(v->locale, SB_TXT_WIFI_NEARBY)
                            : w == SB_WIFI_PHONE ? sb_text(v->locale, SB_TXT_WIFI_WITH_PHONE)
                                                 : v->wifi_name;
        lv_label_set_text(U.wifi_title, title);
        /* The round edge leaves less room at the top; one profile has space to sit lower. */
        lv_obj_set_width(U.wifi_title, w == SB_WIFI_PROFILE ? 290 : 244);
        lv_obj_align(U.wifi_title, LV_ALIGN_TOP_MID, 0, w == SB_WIFI_PROFILE ? 50 : 34);
        /* Back is the lower edge, under the keyboard its left half next to "Connect". */
        cap_place(U.wifi_back, U.wifi_back_label, w == SB_WIFI_PASSWORD ? -1 : 0);
        lv_obj_set_style_text_color(U.wifi_note, lv_color_hex(w == SB_WIFI_PASSWORD ? C_ROSE : C_DAWN), 0);
        lv_obj_align(U.wifi_note, LV_ALIGN_TOP_MID, 0,
                     w == SB_WIFI_PASSWORD ? 128 : w == SB_WIFI_PROFILE ? 320 : 68);
        if (w == SB_WIFI_PASSWORD) {
            U.password[0] = '\0';
            keys_reset();
            show_password();
        }
        if (w == SB_WIFI_LIST) lv_obj_scroll_to_y(U.wl_list, 0, LV_ANIM_OFF);
        if (w == SB_WIFI_SCAN) lv_obj_scroll_to_y(U.ws_list, 0, LV_ANIM_OFF);
    }
    set_text(U.wifi_note, v->wifi_note, o->wifi_note, f || entered);
    if (w == SB_WIFI_LIST && (entered || memcmp(&v->wifi, &o->wifi, sizeof(v->wifi)) != 0)) {
        for (int i = 0; i < SB_MAX_WIFI; i++) {
            lv_obj_set_hidden(U.wl_rows[i], i >= v->wifi.count);
            if (i >= v->wifi.count) continue;
            lv_label_set_text(U.wl_names[i], v->wifi.names[i]);
            lv_label_set_text(U.wl_states[i], wifi_state(v, i));
            lv_obj_set_style_border_width(U.wl_rows[i], i == v->wifi.active ? 2 : 0, 0);
        }
        lv_obj_set_hidden(U.wl_empty, v->wifi.count > 0);
    }
    if (w == SB_WIFI_PHONE) render_phone(v, o, entered);
    if (w == SB_WIFI_PROFILE) {
        int i = -1;
        for (int j = 0; j < v->wifi.count; j++) if (strcmp(v->wifi.names[j], v->wifi_name) == 0) i = j;
        lv_label_set_text(U.wp_state, i >= 0 ? wifi_state(v, i) : "");
    }
    if (w == SB_WIFI_SCAN &&
        (entered || v->net_count != o->net_count || memcmp(v->nets, o->nets, sizeof(v->nets)) != 0)) {
        lv_obj_set_hidden(U.ws_spinner, v->net_count >= 0);
        lv_obj_set_hidden(U.ws_none, v->net_count != 0);
        lv_obj_set_hidden(U.ws_again, v->net_count < 0);
        for (int i = 0; i < SB_MAX_NETS; i++) {
            const bool on = i < v->net_count;
            lv_obj_set_hidden(U.ws_rows[i], !on);
            if (!on) continue;
            lv_label_set_text(U.ws_names[i], v->nets[i].name);
            lv_label_set_text(U.ws_open[i], v->nets[i].locked ? sb_text(v->locale, SB_TXT_WIFI_PASSWORD) : "");
        }
    }
}

static void render_brightness(const sb_view_t *v, const sb_view_t *o, bool f) {
    if (f || o->mode != SB_MODE_BRIGHTNESS || v->day_brightness != o->day_brightness) {
        if (!lv_obj_has_state(U.bright_arc, LV_STATE_PRESSED)) lv_arc_set_value(U.bright_arc, v->day_brightness);
        char value[8];
        lv_snprintf(value, sizeof(value), "%d%%", v->day_brightness);
        lv_label_set_text(U.bright_value, value);
    }
    lv_obj_set_hidden(U.bright_note, !v->night); /* takes the place of the sun */
    lv_obj_set_hidden(U.bright_icon, v->night);
}

static void render_battery(const sb_view_t *v, bool f) {
    const sb_locale_t l = v->locale;
    static const sb_text_id_t NAMES[SB_POWER_COUNT] = {SB_TXT_POWER_AUTO, SB_TXT_POWER_ON, SB_TXT_POWER_SAVER,
                                                       SB_TXT_POWER_SLEEP};
    static const sb_text_id_t DESCS[SB_POWER_COUNT] = {SB_TXT_POWER_AUTO, SB_TXT_POWER_ON_DESC,
                                                       SB_TXT_POWER_SAVER_DESC, SB_TXT_POWER_SLEEP_DESC};
    char level[48], runtime[48], now[48];
    if (v->battery < 0) {
        lv_snprintf(level, sizeof(level), "%s", sb_text(l, SB_TXT_NO_BATTERY));
    } else if (v->on_power) {
        lv_snprintf(level, sizeof(level), "%d %%, %s", v->battery,
                    sb_text(l, v->charging ? SB_TXT_INFO_CHARGING : SB_TXT_ON_CABLE));
    } else {
        lv_snprintf(level, sizeof(level), "%d %%", v->battery);
    }
    runtime[0] = '\0';
    if (v->battery >= 0 && !v->on_power) {
        if (v->runtime_min >= 0) {
            lv_snprintf(runtime, sizeof(runtime), sb_text(l, SB_TXT_RUNTIME), v->runtime_min / 60, v->runtime_min % 60);
        } else {
            lv_snprintf(runtime, sizeof(runtime), "%s", sb_text(l, SB_TXT_RUNTIME_MEASURING));
        }
    }
    if (f || strcmp(lv_label_get_text(U.bs_level), level) != 0) lv_label_set_text(U.bs_level, level);
    if (f || strcmp(lv_label_get_text(U.bs_runtime), runtime) != 0) lv_label_set_text(U.bs_runtime, runtime);
    lv_snprintf(now, sizeof(now), sb_text(l, SB_TXT_POWER_AUTO_NOW), sb_text(l, NAMES[v->power_now]));
    for (int i = 0; i < SB_POWER_COUNT; i++) {
        const char *name = sb_text(l, NAMES[i]);
        const char *desc = i == SB_POWER_AUTO ? now : sb_text(l, DESCS[i]);
        if (f || strcmp(lv_label_get_text(U.bs_names[i]), name) != 0) lv_label_set_text(U.bs_names[i], name);
        if (f || strcmp(lv_label_get_text(U.bs_descs[i]), desc) != 0) lv_label_set_text(U.bs_descs[i], desc);
        lv_obj_set_style_border_width(U.bs_rows[i], i == (int)v->power_mode ? 3 : 0, 0);
    }
}

static void render_update(const sb_view_t *v) {
    static const sb_text_id_t LABEL[] = {
        [SB_UPDATE_IDLE] = SB_TXT_UPDATE_CHECK,         [SB_UPDATE_CHECKING] = SB_TXT_UPDATE_CHECKING,
        [SB_UPDATE_CURRENT] = SB_TXT_UPDATE_CURRENT,    [SB_UPDATE_FOUND] = SB_TXT_UPDATE_INSTALL,
        [SB_UPDATE_RUNNING] = SB_TXT_UPDATE_RUNNING,    [SB_UPDATE_OFFLINE] = SB_TXT_UPDATE_OFFLINE,
        [SB_UPDATE_NO_ANSWER] = SB_TXT_UPDATE_NO_ANSWER, [SB_UPDATE_LATER] = SB_TXT_UPDATE_LATER,
    };
    char label[48];
    lv_snprintf(label, sizeof(label), sb_text(v->locale, LABEL[v->update]), v->update_version);
    if (strcmp(lv_label_get_text(U.info_update_label), label) != 0) lv_label_set_text(U.info_update_label, label);
    const bool found = v->update == SB_UPDATE_FOUND;
    lv_obj_set_style_bg_color(U.info_update, lv_color_hex(found ? C_DAWN : C_RAISED), 0);
    lv_obj_set_style_text_color(U.info_update_label, lv_color_hex(found ? C_NIGHT : C_PAPER), 0);
    const bool busy = v->update == SB_UPDATE_CHECKING || v->update == SB_UPDATE_RUNNING;
    if (busy) {
        lv_obj_add_state(U.info_update, LV_STATE_DISABLED);
    } else {
        lv_obj_remove_state(U.info_update, LV_STATE_DISABLED);
    }
}

static void render_info(const sb_view_t *v) {
    render_update(v);
    const sb_locale_t l = v->locale;
    char battery[48], wifi[64], memory[48];
    if (v->battery < 0) {
        lv_snprintf(battery, sizeof(battery), "%s", sb_text(l, SB_TXT_INFO_NO_BATTERY));
    } else {
        lv_snprintf(battery, sizeof(battery), v->charging ? "%d %%, %s" : "%d %%", v->battery,
                    sb_text(l, SB_TXT_INFO_CHARGING));
    }
    if (v->wifi.active >= 0 && v->wifi.active < v->wifi.count) {
        lv_snprintf(wifi, sizeof(wifi), "%s", v->wifi.names[v->wifi.active]);
    } else {
        lv_snprintf(wifi, sizeof(wifi), "%s", sb_text(l, SB_TXT_INFO_NONE));
    }
    if (v->mem_internal_kb >= 0) {
        lv_snprintf(memory, sizeof(memory), "%d KB + %d KB", v->mem_internal_kb, v->mem_psram_kb);
    } else {
        lv_snprintf(memory, sizeof(memory), "-");
    }
    const char *keys[5] = {sb_text(l, SB_TXT_INFO_VERSION), sb_text(l, SB_TXT_INFO_BATTERY), sb_text(l, SB_TXT_WIFI),
                           sb_text(l, SB_TXT_INFO_SERVER), sb_text(l, SB_TXT_INFO_MEMORY)};
    const char *values[5] = {SB_FIRMWARE_VERSION, battery, wifi,
                             sb_text(l, v->online ? SB_TXT_INFO_ONLINE : SB_TXT_INFO_OFFLINE), memory};
    for (int i = 0; i < 5; i++) {
        if (strcmp(lv_label_get_text(U.info_keys[i]), keys[i]) != 0) lv_label_set_text(U.info_keys[i], keys[i]);
        if (strcmp(lv_label_get_text(U.info_values[i]), values[i]) != 0) lv_label_set_text(U.info_values[i], values[i]);
    }
}

void sb_ui_render(const sb_view_t *v) {
    const sb_view_t *o = &U.last;
    const bool f = U.first || v->locale != o->locale;

    show(U.connecting, v->mode == SB_MODE_CONNECTING);
    show(U.pairing, v->mode == SB_MODE_PAIRING);
    show(U.clock, v->mode == SB_MODE_CLOCK);
    show(U.ringing, v->mode == SB_MODE_RINGING);
    show(U.launcher, v->mode == SB_MODE_LAUNCHER);
    show(U.app, v->mode == SB_MODE_APP);
    show(U.talk, v->mode == SB_MODE_TALK);
    show(U.wifi, v->mode == SB_MODE_WIFI);
    show(U.apps, v->mode == SB_MODE_APPS);
    show(U.bright, v->mode == SB_MODE_BRIGHTNESS);
    show(U.info, v->mode == SB_MODE_INFO);
    show(U.batt_scr, v->mode == SB_MODE_BATTERY);
    if (v->mode == SB_MODE_BATTERY) render_battery(v, f || o->mode != SB_MODE_BATTERY);
    show(U.poweroff, v->mode == SB_MODE_POWER_OFF);
    if (v->mode == SB_MODE_POWER_OFF) set_text(U.po_next, v->next, o->next, f || o->mode != SB_MODE_POWER_OFF);
    if (v->mode == SB_MODE_WIFI) render_wifi(v, o, f);
    if (U.menu_ai != (int)v->ai) {
        U.menu_ai = v->ai;
        layout_menu(v->ai);
    }
    if (v->mode == SB_MODE_LAUNCHER) set_text(U.menu_time, v->time, o->time, f || o->mode != SB_MODE_LAUNCHER);
    if (v->mode == SB_MODE_BRIGHTNESS) render_brightness(v, o, f);
    if (v->mode == SB_MODE_INFO) render_info(v);
    if (f || v->talk != o->talk) {
        const bool thinking = v->talk == SB_TALK_THINKING;
        lv_obj_set_hidden(U.talk_mic_label, !thinking);
        lv_obj_set_hidden(U.talk_dot, thinking);
        lv_obj_set_style_radius(U.talk_dot, v->talk == SB_TALK_LISTENING ? 6 : LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(U.talk_mic, lv_color_hex(v->talk == SB_TALK_LISTENING ? C_ROSE : C_DAWN), 0);
    }
    set_text(U.talk_status, v->talk_status, o->talk_status, f);
    set_text(U.talk_heard, v->talk_heard, o->talk_heard, f);
    set_text(U.talk_text, v->talk_text, o->talk_text, f);
    if (f || v->app_count != o->app_count || v->app_locked != o->app_locked || memcmp(v->app_names, o->app_names, sizeof(v->app_names)) != 0) {
        for (int i = 0; i < SB_MAX_APPS; i++) {
            lv_obj_set_hidden(U.launcher_btns[i], v->app_locked || i >= v->app_count);
            if (i < v->app_count) lv_label_set_text(U.launcher_labels[i], v->app_names[i]);
        }
        lv_obj_set_hidden(U.apps_empty, v->app_count > 0 && !v->app_locked);
        lv_label_set_text(U.apps_empty, sb_text(v->locale, v->app_locked ? SB_TXT_APPS_LOCKED : SB_TXT_APPS_NONE));
    }
    set_text(U.apps_title, v->apps_title, o->apps_title, f);
    if (f) {
        static const sb_text_id_t NAMES[M_COUNT] = {SB_TXT_APPS,       SB_TXT_MENU_TALK, SB_TXT_WIFI,
                                                     SB_TXT_BRIGHTNESS, SB_TXT_BATTERY,   SB_TXT_INFO};
        for (int i = 0; i < M_COUNT; i++) lv_label_set_text(U.menu_labels[i], sb_text(v->locale, NAMES[i]));
        lv_label_set_text(U.menu_hint, sb_text(v->locale, SB_TXT_MENU_CLOSE));
        lv_label_set_text(U.bright_title, sb_text(v->locale, SB_TXT_BRIGHTNESS));
        lv_label_set_text(U.bright_note, sb_text(v->locale, SB_TXT_BRIGHTNESS_NIGHT));
        lv_label_set_text(U.info_title, sb_text(v->locale, SB_TXT_INFO));
        lv_label_set_text(U.po_title, sb_text(v->locale, SB_TXT_POWER_TITLE));
        lv_label_set_text(U.po_warn, sb_text(v->locale, SB_TXT_POWER_WARN));
        lv_label_set_text(U.po_yes_label, sb_text(v->locale, SB_TXT_POWER_OFF));
        lv_label_set_text(U.po_no_label, sb_text(v->locale, SB_TXT_POWER_CANCEL));
        lv_label_set_text(U.apps_back_label, sb_text(v->locale, SB_TXT_WIFI_BACK));
        lv_label_set_text(U.bright_back_label, sb_text(v->locale, SB_TXT_WIFI_BACK));
        lv_label_set_text(U.info_back_label, sb_text(v->locale, SB_TXT_WIFI_BACK));
        lv_label_set_text(U.bs_title, sb_text(v->locale, SB_TXT_BATTERY));
        lv_label_set_text(U.bs_back_label, sb_text(v->locale, SB_TXT_WIFI_BACK));
        lv_label_set_text(U.talk_note, sb_text(v->locale, SB_TXT_TALK_AI_NOTE));
        lv_label_set_text(U.talk_back_label, sb_text(v->locale, SB_TXT_CLOCK));
        lv_label_set_text(U.connecting_wifi_label, sb_text(v->locale, SB_TXT_WIFI));
    }
    if (f || strcmp(v->app_error, o->app_error) != 0) {
        lv_label_set_text(U.app_error, v->app_error);
        lv_obj_set_hidden(U.app_error, v->app_error[0] == '\0');
        lv_obj_set_hidden(U.canvas, v->app_error[0] != '\0');
    }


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
    set_text(U.offline, v->status, o->status, f);
    const bool theme_changed = U.first || memcmp(&v->theme, &o->theme, sizeof(v->theme)) != 0;
    if (theme_changed) apply_theme(&v->theme);
    if (theme_changed || v->battery != o->battery || v->charging != o->charging) update_battery(v);
    /* At night and when saving power the face is calm: no running seconds ring, no pattern.
     * Saving power also turns the background black: an AMOLED pixel that is off uses nothing. */
    if (theme_changed || v->night != o->night || v->saver != o->saver) {
        const bool calm = v->night || v->saver;
        lv_obj_set_hidden(U.seconds, !v->theme.show_seconds || calm);
        lv_obj_set_hidden(U.pattern, calm);
        lv_obj_set_hidden(U.sun, v->saver);
        lv_obj_set_style_bg_color(U.clock, v->saver ? lv_color_black() : col(&v->theme, SB_COLOR_BACKGROUND), 0);
        lv_obj_set_style_bg_color(U.launcher, v->saver ? lv_color_black() : col(&v->theme, SB_COLOR_BACKGROUND), 0);
    }
    if (f || strcmp(v->time, o->time) != 0) place_sun(v->time);
    if (f || v->second != o->second) lv_arc_set_value(U.seconds, v->time_known ? v->second + 1 : 0);

    U.last = *v;
    U.first = false;
}
