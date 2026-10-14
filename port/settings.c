/* settings.c - see settings.h */
#include <stdio.h>
#include <string.h>
#include "settings.h"
#include "overlay.h"
#include "render.h"

gd_settings_t gd_settings;

/* ------------------------------------------------------------------ defaults */
static const char *const btn_label[GBA_BTN_COUNT] = {
    "A (JUMP / OK)", "B (BACK)", "SELECT (PRACTICE)", "START (PAUSE)", "RIGHT", "LEFT", "UP", "DOWN",
    "R (DELETE CHECKPOINT)", "L (PLACE CHECKPOINT)"
};

static const char *const def_keys[GBA_BTN_COUNT][BIND_SLOTS] = {
    { "CTRL", "SPACE", "CLICK" },   /* A      */
    { "SHIFT", "DEL", 0 },          /* B      */
    { "TAB", 0, 0 },                /* SELECT */
    { "ENTER", 0, 0 },              /* START  */
    { "RIGHT", "6", 0 },            /* RIGHT  */
    { "LEFT", "4", 0 },             /* LEFT   */
    { "UP", "8", 0 },               /* UP     */
    { "DOWN", "2", 0 },             /* DOWN   */
    { "X", 0, 0 },                  /* R      */
    { "Z", 0, 0 }                   /* L      */
};

static void default_binds(void)
{
    for (int b = 0; b < GBA_BTN_COUNT; b++)
        for (int s = 0; s < BIND_SLOTS; s++) {
            const char *name = def_keys[b][s];
            const int idx = name ? platform_key_find(name) : -1;
            gd_settings.binds[b][s] = (idx >= 0) ? (uint8_t)idx : KEY_NONE;
        }
}

void settings_defaults(void)
{
    memset(&gd_settings, 0, sizeof gd_settings);
    gd_settings.magic = SETTINGS_MAGIC;
    gd_settings.show_fps = 0;
    gd_settings.full_screen = 1;
    default_binds();
}

void settings_load(void)
{
    gd_settings_t tmp;
    settings_defaults();
    if (!platform_cfg_load(&tmp, sizeof tmp) || tmp.magic != SETTINGS_MAGIC) return;

    const int nkeys = platform_key_count();
    for (int b = 0; b < GBA_BTN_COUNT; b++)
        for (int s = 0; s < BIND_SLOTS; s++)
            if (tmp.binds[b][s] != KEY_NONE && tmp.binds[b][s] >= nkeys) tmp.binds[b][s] = KEY_NONE;
    tmp.show_fps &= 1;
    tmp.full_screen &= 1;
    gd_settings = tmp;
}

void settings_save(void)
{
    platform_cfg_store(&gd_settings, sizeof gd_settings);
}

uint16_t settings_gba_mask(void)
{
    uint16_t m = 0;
    for (int b = 0; b < GBA_BTN_COUNT; b++)
        for (int s = 0; s < BIND_SLOTS; s++) {
            const uint8_t k = gd_settings.binds[b][s];
            if (k != KEY_NONE && platform_key_down(k)) { m |= (uint16_t)(1u << b); break; }
        }
    /* a GBA D-pad can't press opposite directions at once (RIGHT 0x10 LEFT 0x20 UP 0x40 DOWN 0x80) */
    if ((m & 0x30u) == 0x30u) m &= (uint16_t)~0x30u;
    if ((m & 0xC0u) == 0xC0u) m &= (uint16_t)~0xC0u;
    return m;
}

/* ------------------------------------------------------------------ menu state */
enum { P_MAIN, P_KEYS, P_SLOTS, P_CAPTURE, P_DIAG };
enum { M_RESUME, M_KEYS, M_FPS, M_SCREEN, M_DIAG, M_RESET, M_QUIT, MAIN_N };
#define KEYS_N   (GBA_BTN_COUNT + 2)     /* buttons, RESET KEYS, BACK            */
#define SLOTS_N  (BIND_SLOTS + 2)        /* slots, CLEAR ALL, BACK               */

static int page, main_sel, keys_sel, slot_sel, armed, prev_nav, dirty;

void settings_menu_open(void)
{
    page = P_MAIN; main_sel = 0; keys_sel = 0; slot_sel = 0; armed = 0; dirty = 0;
    prev_nav = 0x7F;                      /* whatever is held while opening must be released first */
}

int settings_menu_wants_raw_key(void) { return page == P_CAPTURE; }

static int finish(int result)
{
    if (dirty) settings_save();
    dirty = 0;
    return result;
}

static void bind_key(int btn, int slot, int key)
{
    for (int b = 0; b < GBA_BTN_COUNT; b++)
        for (int s = 0; s < BIND_SLOTS; s++)
            if (gd_settings.binds[b][s] == key) gd_settings.binds[b][s] = KEY_NONE;   /* a key does one job */
    gd_settings.binds[btn][slot] = (uint8_t)key;
}

static int wrap(int v, int n) { return (v % n + n) % n; }

int settings_menu_step(int nav, int raw)
{
    const int e = nav & ~prev_nav;
    prev_nav = nav;

    switch (page) {
    case P_MAIN:
        if (e & NAV_UP)   main_sel = wrap(main_sel - 1, MAIN_N);
        if (e & NAV_DOWN) main_sel = wrap(main_sel + 1, MAIN_N);
        if (e & NAV_BACK) return finish(MENU_CLOSE);
        if (e & (NAV_OK | NAV_LEFT | NAV_RIGHT)) {
            const int ok = (e & NAV_OK) != 0;
            switch (main_sel) {
            case M_RESUME: if (ok) return finish(MENU_CLOSE); break;
            case M_KEYS:   if (ok) { page = P_KEYS; } break;
            case M_FPS:    gd_settings.show_fps ^= 1; dirty = 1; break;
            case M_SCREEN: gd_settings.full_screen ^= 1; dirty = 1; break;
            case M_DIAG:   if (ok) page = P_DIAG; break;
            case M_RESET:  if (ok) { settings_defaults(); dirty = 1; } break;
            case M_QUIT:   if (ok) return finish(MENU_QUIT); break;
            }
        }
        break;

    case P_KEYS:
        if (e & NAV_UP)   keys_sel = wrap(keys_sel - 1, KEYS_N);
        if (e & NAV_DOWN) keys_sel = wrap(keys_sel + 1, KEYS_N);
        if (e & NAV_BACK) page = P_MAIN;
        if (e & NAV_OK) {
            if (keys_sel < GBA_BTN_COUNT)       { page = P_SLOTS; slot_sel = 0; }
            else if (keys_sel == GBA_BTN_COUNT) { default_binds(); dirty = 1; }
            else                                page = P_MAIN;
        }
        break;

    case P_SLOTS:
        if (e & NAV_UP)   slot_sel = wrap(slot_sel - 1, SLOTS_N);
        if (e & NAV_DOWN) slot_sel = wrap(slot_sel + 1, SLOTS_N);
        if (e & NAV_BACK) page = P_KEYS;
        if ((e & (NAV_LEFT | NAV_CLEAR)) && slot_sel < BIND_SLOTS) { gd_settings.binds[keys_sel][slot_sel] = KEY_NONE; dirty = 1; }
        if (e & NAV_OK) {
            if (slot_sel < BIND_SLOTS)            { page = P_CAPTURE; armed = 0; }
            else if (slot_sel == BIND_SLOTS)      { for (int s = 0; s < BIND_SLOTS; s++) gd_settings.binds[keys_sel][s] = KEY_NONE; dirty = 1; }
            else                                  page = P_KEYS;
        }
        break;

    case P_CAPTURE:
        if (e & NAV_BACK) { page = P_SLOTS; break; }              /* cancel */
        if (!armed) { if (raw < 0 && nav == 0) armed = 1; break; } /* wait until every key was let go */
        if (raw >= 0) { bind_key(keys_sel, slot_sel, raw); dirty = 1; page = P_SLOTS; }
        break;

    case P_DIAG:
        if (e & (NAV_BACK | NAV_OK)) page = P_MAIN;
        break;
    }
    return MENU_CONTINUE;
}

/* ------------------------------------------------------------------ drawing */
#define COL_BG    0x0000u
#define COL_SEL   0x2965u
#define COL_TEXT  0xFFFFu
#define COL_HI    0xFFE0u
#define COL_DIM   0x8410u
#define COL_TITLE 0x07FFu

static void row(uint16_t *buf, int y, int h, const char *text, const char *value, int sel, int scale, int vx)
{
    if (sel) overlay_fill_rect(buf, 6, y - 3, LCD_W - 12, h, COL_SEL);
    overlay_text(buf, 14, y, text, sel ? COL_HI : COL_TEXT, -1, scale);
    if (value) overlay_text(buf, vx, y, value, sel ? COL_HI : COL_TEXT, -1, scale);
}

static void frame(uint16_t *buf, const char *title, const char *hint)
{
    overlay_fill_rect(buf, 0, 0, LCD_W, LCD_H, COL_BG);
    overlay_text(buf, 14, 10, title, COL_TITLE, -1, 2);
    overlay_fill_rect(buf, 6, 30, LCD_W - 12, 1, COL_DIM);
    overlay_text(buf, 8, LCD_H - 14, hint, COL_DIM, -1, 1);
}

static void key_list(char *out, int n, int btn)
{
    out[0] = 0;
    for (int s = 0; s < BIND_SLOTS; s++) {
        const uint8_t k = gd_settings.binds[btn][s];
        if (k == KEY_NONE) continue;
        if (out[0]) strncat(out, " ", n - strlen(out) - 1);
        strncat(out, platform_key_name(k), n - strlen(out) - 1);
    }
    if (!out[0]) snprintf(out, n, "-");
}

void settings_menu_draw(uint16_t *buf)
{
    char a[64], b[64];

    switch (page) {
    case P_MAIN: {
        static const char *const names[MAIN_N] = { "RESUME GAME", "KEY BINDINGS", "FPS COUNTER", "SCREEN", "DIAGNOSTICS", "RESET ALL SETTINGS", "QUIT TO OS" };
        frame(buf, "GD ADVANCE SETTINGS", "UP/DOWN MOVE  ENTER OK  LEFT/RIGHT CHANGE  ESC BACK");
        for (int i = 0; i < MAIN_N; i++) {
            const char *v = 0;
            if (i == M_FPS)    v = gd_settings.show_fps ? "ON" : "OFF";
            if (i == M_SCREEN) v = gd_settings.full_screen ? "FULL" : "CENTRED";
            row(buf, 44 + i * 24, 22, names[i], v, i == main_sel, 2, 200);
        }
        break; }

    case P_KEYS:
        frame(buf, "KEY BINDINGS", "ENTER EDIT BUTTON   ESC BACK");
        for (int i = 0; i < GBA_BTN_COUNT; i++) {
            key_list(b, sizeof b, i);
            row(buf, 40 + i * 15, 14, btn_label[i], b, i == keys_sel, 1, 190);
        }
        row(buf, 40 + GBA_BTN_COUNT * 15 + 4, 14, "RESET KEYS TO DEFAULT", 0, keys_sel == GBA_BTN_COUNT, 1, 0);
        row(buf, 40 + (GBA_BTN_COUNT + 1) * 15 + 4, 14, "BACK", 0, keys_sel == GBA_BTN_COUNT + 1, 1, 0);
        break;

    case P_SLOTS:
    case P_CAPTURE:
        frame(buf, "EDIT KEYS", page == P_CAPTURE ? "PRESS THE NEW KEY   ESC CANCEL" : "ENTER REBIND   LEFT/DEL CLEAR   ESC BACK");
        overlay_text(buf, 14, 38, btn_label[keys_sel], COL_HI, -1, 2);
        for (int s = 0; s < BIND_SLOTS; s++) {
            const uint8_t k = gd_settings.binds[keys_sel][s];
            snprintf(a, sizeof a, "KEY %d", s + 1);
            if (page == P_CAPTURE && s == slot_sel) snprintf(b, sizeof b, "PRESS A KEY...");
            else snprintf(b, sizeof b, "%s", k == KEY_NONE ? "-" : platform_key_name(k));
            row(buf, 70 + s * 24, 22, a, b, s == slot_sel, 2, 130);
        }
        row(buf, 70 + BIND_SLOTS * 24, 22, "CLEAR ALL", 0, slot_sel == BIND_SLOTS, 2, 0);
        row(buf, 70 + (BIND_SLOTS + 1) * 24, 22, "BACK", 0, slot_sel == BIND_SLOTS + 1, 2, 0);
        if (page == P_CAPTURE)
            overlay_text(buf, 14, 70 + (BIND_SLOTS + 2) * 24 + 8, armed ? "WAITING FOR A KEY" : "RELEASE ALL KEYS FIRST", COL_DIM, -1, 1);
        break;

    case P_DIAG: {
        settings_diag_t d;
        platform_get_diag(&d);
        frame(buf, "DIAGNOSTICS", "ENTER OR ESC: BACK");
        snprintf(a, sizeof a, "TIMER: %s", d.timer_name);              overlay_text(buf, 14, 44,  a, COL_TEXT, -1, 1);
        snprintf(a, sizeof a, "TICK RATE: %u HZ", (unsigned)d.tick_hz); overlay_text(buf, 14, 58,  a, COL_TEXT, -1, 1);
        snprintf(a, sizeof a, "GAME FRAMES: %u", (unsigned)d.frames);  overlay_text(buf, 14, 72,  a, COL_TEXT, -1, 1);
        snprintf(a, sizeof a, "DRAWS SKIPPED: %u", (unsigned)d.skipped); overlay_text(buf, 14, 86, a, COL_TEXT, -1, 1);
        snprintf(a, sizeof a, "RESYNCS: %u", (unsigned)d.resyncs);     overlay_text(buf, 14, 100, a, COL_TEXT, -1, 1);
        snprintf(a, sizeof a, "TIMER RECALIBRATED: %s", d.recalibrated ? "YES" : "NO"); overlay_text(buf, 14, 114, a, COL_TEXT, -1, 1);
        snprintf(a, sizeof a, "BUILD: %s %s", __DATE__, __TIME__);     overlay_text(buf, 14, 140, a, COL_DIM, -1, 1);
        snprintf(a, sizeof a, "SETTINGS FILE: %u BYTES", (unsigned)sizeof gd_settings); overlay_text(buf, 14, 154, a, COL_DIM, -1, 1);
        break; }
    }
}
