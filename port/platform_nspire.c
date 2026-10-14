/*
 * platform_nspire.c - TI-Nspire CX II (Ndless r2022, OS 6.2.0.333) back end.
 *
 *   display : lcd_init(SCR_320x240_565) + lcd_blit() of the double-buffered
 *             320x240 RGB565 frame buffers owned by frame.c, stretched to the
 *             full screen by scale.c (240x160 -> 320x240)
 *   input   : keys via Ndless (touchpad read ONCE per poll) -> GBA-style key mask (bindings in settings.c)
 *   timing  : validated 32 kHz hardware timer (nspire_timer.c) + 60 Hz pacer
 *             (pacer.c); falls back to a closed-loop wall-clock pacer if no
 *             hardware timer can be validated
 *   saves   : small file next to the program (gd_advance.sav.tns)
 *
 * This file deliberately does NOT include tonc.h (shim): Ndless's <os.h> brings
 * its own typedefs/macros and the two must not meet.
 *
 * Default controls (GBA button -> Nspire keys); every one can be rebound in the settings menu
 *   A      jump / confirm      CTRL, SPACE, touchpad click
 *   B      back / exit level   SHIFT, DEL
 *   START  pause               ENTER
 *   SELECT practice toggle     TAB
 *   L / R  checkpoint, tabs    Z / X
 *   D-pad  menus               touchpad arrows (also 8 / 2 / 4 / 6)
 *   MENU   settings menu (key bindings, FPS counter, screen mode, diagnostics, quit)
 *   QUIT   hold ESC for about 0.4 s (progress bar along the bottom edge)
 */
#include <os.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "platform.h"
#include "pacer.h"
#include "nspire_timer.h"
#include "render.h"
#include "scale.h"
#include "overlay.h"
#include "hud.h"
#include "settings.h"

#define QUIT_HOLD_FRAMES  24          /* 0.4 s at 60 fps; a red bar fills at the bottom meanwhile */
#define SAVE_FILE         "gd_advance.sav.tns"

static int g_quit = 0;
static int g_esc_frames = 0;
static int g_lcd_ready = 0;
static int g_hw_timer = 0;
static int g_menu_prev = 0;
static int g_prev_skip = 0;             /* the previous frame's drawing was skipped */
static uint32_t g_t_after_wait = 0;     /* timer ticks when the last frame wait ended */

/* 320x240 scratch frame: the stretched game picture, and the settings menu screen */
static uint16_t g_scaled[LCD_W * LCD_H] __attribute__((aligned(32)));

/* ------------------------------------------------------------------- keys */
/* The keys that can be bound.  t_key and the KEY_NSPIRE_* names come from Ndless's keys.h; they are
 * used unguarded on purpose: a wrong name fails the build loudly instead of silently losing a key.
 * The ORDER is part of the settings file format (see SETTINGS_MAGIC).  ESC and MENU are reserved. */
/* Touchpad keys (the arrows and CLICK) each cost one slow I2C transaction when asked through
 * isKeyPressed(): the default bindings alone would read the pad 5 times per frame.  Here the pad is
 * read at most once per poll (keys_new_poll() starts a new poll) and every touchpad key is answered
 * from that one report, exactly the way Ndless's touchpad_arrow_pressed() would. */
static int g_tp_valid = 0;
static int g_tp_arrow = TPAD_ARROW_NONE;

static void keys_new_poll(void) { g_tp_valid = 0; }

static int key_down(const t_key *k)
{
    if (k->tpad_arrow != TPAD_ARROW_NONE && is_touchpad) {
        if (!g_tp_valid) {
            touchpad_report_t rep;
            g_tp_arrow = TPAD_ARROW_NONE;
            if (touchpad_scan(&rep) == 0 && rep.pressed) g_tp_arrow = (int)rep.arrow;
            g_tp_valid = 1;
        }
        return g_tp_arrow == (int)k->tpad_arrow;
    }
    return isKeyPressed(*k) ? 1 : 0;
}
#define KDOWN(k) key_down(&(k))

typedef struct { t_key key; const char *name; } key_entry;
static key_entry g_keys[64];
static int g_nkeys = 0;

#define ADDKEY(k, n) do { g_keys[g_nkeys].key = (k); g_keys[g_nkeys].name = (n); g_nkeys++; } while (0)

static void keys_build(void)
{
    if (g_nkeys) return;
    ADDKEY(KEY_NSPIRE_CTRL, "CTRL");   ADDKEY(KEY_NSPIRE_SHIFT, "SHIFT"); ADDKEY(KEY_NSPIRE_SPACE, "SPACE");
    ADDKEY(KEY_NSPIRE_ENTER, "ENTER"); ADDKEY(KEY_NSPIRE_DEL, "DEL");     ADDKEY(KEY_NSPIRE_TAB, "TAB");
    ADDKEY(KEY_NSPIRE_CLICK, "CLICK"); ADDKEY(KEY_NSPIRE_UP, "UP");       ADDKEY(KEY_NSPIRE_DOWN, "DOWN");
    ADDKEY(KEY_NSPIRE_LEFT, "LEFT");   ADDKEY(KEY_NSPIRE_RIGHT, "RIGHT"); ADDKEY(KEY_NSPIRE_COMMA, "COMMA");
    ADDKEY(KEY_NSPIRE_PERIOD, "PERIOD"); ADDKEY(KEY_NSPIRE_NEGATIVE, "(-)");
    ADDKEY(KEY_NSPIRE_0, "0"); ADDKEY(KEY_NSPIRE_1, "1"); ADDKEY(KEY_NSPIRE_2, "2"); ADDKEY(KEY_NSPIRE_3, "3");
    ADDKEY(KEY_NSPIRE_4, "4"); ADDKEY(KEY_NSPIRE_5, "5"); ADDKEY(KEY_NSPIRE_6, "6"); ADDKEY(KEY_NSPIRE_7, "7");
    ADDKEY(KEY_NSPIRE_8, "8"); ADDKEY(KEY_NSPIRE_9, "9");
    ADDKEY(KEY_NSPIRE_A, "A"); ADDKEY(KEY_NSPIRE_B, "B"); ADDKEY(KEY_NSPIRE_C, "C"); ADDKEY(KEY_NSPIRE_D, "D");
    ADDKEY(KEY_NSPIRE_E, "E"); ADDKEY(KEY_NSPIRE_F, "F"); ADDKEY(KEY_NSPIRE_G, "G"); ADDKEY(KEY_NSPIRE_H, "H");
    ADDKEY(KEY_NSPIRE_I, "I"); ADDKEY(KEY_NSPIRE_J, "J"); ADDKEY(KEY_NSPIRE_K, "K"); ADDKEY(KEY_NSPIRE_L, "L");
    ADDKEY(KEY_NSPIRE_M, "M"); ADDKEY(KEY_NSPIRE_N, "N"); ADDKEY(KEY_NSPIRE_O, "O"); ADDKEY(KEY_NSPIRE_P, "P");
    ADDKEY(KEY_NSPIRE_Q, "Q"); ADDKEY(KEY_NSPIRE_R, "R"); ADDKEY(KEY_NSPIRE_S, "S"); ADDKEY(KEY_NSPIRE_T, "T");
    ADDKEY(KEY_NSPIRE_U, "U"); ADDKEY(KEY_NSPIRE_V, "V"); ADDKEY(KEY_NSPIRE_W, "W"); ADDKEY(KEY_NSPIRE_X, "X");
    ADDKEY(KEY_NSPIRE_Y, "Y"); ADDKEY(KEY_NSPIRE_Z, "Z");
}

int         platform_key_count(void)    { return g_nkeys; }
const char *platform_key_name(int i)    { return (i >= 0 && i < g_nkeys) ? g_keys[i].name : "?"; }
int         platform_key_down(int i)    { return KDOWN(g_keys[i].key); }

int platform_key_find(const char *name)
{
    for (int i = 0; i < g_nkeys; i++)
        if (strcmp(g_keys[i].name, name) == 0) return i;
    return -1;
}

/* first pressed bindable key, or -1 */
static int platform_any_key(void)
{
    for (int i = 0; i < g_nkeys; i++)
        if (KDOWN(g_keys[i].key)) return i;
    return -1;
}

/* fixed menu navigation: it can't be rebound, so the menu can never lock you out */
static int platform_nav_keys(void)
{
    keys_new_poll();                                  /* one touchpad read for this whole menu step */
    int n = 0;
    if (KDOWN(KEY_NSPIRE_UP)    || KDOWN(KEY_NSPIRE_8)) n |= NAV_UP;
    if (KDOWN(KEY_NSPIRE_DOWN)  || KDOWN(KEY_NSPIRE_2)) n |= NAV_DOWN;
    if (KDOWN(KEY_NSPIRE_LEFT)  || KDOWN(KEY_NSPIRE_4)) n |= NAV_LEFT;
    if (KDOWN(KEY_NSPIRE_RIGHT) || KDOWN(KEY_NSPIRE_6)) n |= NAV_RIGHT;
    if (KDOWN(KEY_NSPIRE_ENTER) || KDOWN(KEY_NSPIRE_CLICK)) n |= NAV_OK;
    if (KDOWN(KEY_NSPIRE_ESC)   || KDOWN(KEY_NSPIRE_MENU)) n |= NAV_BACK;
    if (KDOWN(KEY_NSPIRE_DEL)) n |= NAV_CLEAR;
    return n;
}

/* the game's view of the keyboard: the 10 GBA buttons, through the user's bindings */
uint16_t platform_read_keys(void)
{
    keys_new_poll();                                  /* fresh scan, but only one touchpad read */
    return settings_gba_mask();
}

/* ----------------------------------------------------------------- timing */
static uint32_t wall_seconds(void) { return (uint32_t)time(NULL); }

/* Last-resort pacing when no hardware timer validates: busy-wait whose length is
 * steered once per second so that exactly 60 frames fit into one wall-clock second. */
static uint32_t soft_spin = 650000u;
static uint32_t soft_step = 100000u;
static uint32_t soft_frames = 0;
static uint32_t soft_last_sec = 0;
static int      soft_last_dir = 0;

static int soft_pace(void)
{
    for (volatile uint32_t i = 0; i < soft_spin; i++) { }

    soft_frames++;
    const uint32_t s = wall_seconds();
    if (s != soft_last_sec) {
        if (soft_last_sec != 0) {
            int dir = 0;
            if (soft_frames > PACER_TARGET_FPS)      { soft_spin += soft_step; dir = +1; }
            else if (soft_frames < PACER_TARGET_FPS) { soft_spin = (soft_spin > soft_step) ? soft_spin - soft_step : 0; dir = -1; }
            if (dir && soft_last_dir && dir != soft_last_dir && soft_step > 64u) soft_step /= 2u;
            if (dir) soft_last_dir = dir;
        }
        soft_last_sec = s;
        soft_frames = 0;
    }
    return 0;
}

/* ------------------------------------------------------- settings menu */
static void wait_all_released(void)
{
    for (uint32_t guard = 0; guard < 200000u; guard++)
        if (platform_nav_keys() == 0 && platform_any_key() < 0) break;
}

static void menu_delay(void)                         /* about 1/60 s between menu updates */
{
    if (g_hw_timer) {
        const uint32_t t = nspire_timer_ticks();
        const uint32_t d = pacer_ticks_per_second() / 60u;
        while ((uint32_t)(nspire_timer_ticks() - t) < d) { }
    } else {
        for (volatile uint32_t i = 0; i < soft_spin; i++) { }
    }
}

static void run_settings_menu(void)
{
    wait_all_released();
    settings_menu_open();
    for (;;) {
        const int nav = platform_nav_keys();
        const int raw = settings_menu_wants_raw_key() ? platform_any_key() : -1;
        const int r = settings_menu_step(nav, raw);
        settings_menu_draw(g_scaled);
        lcd_blit(g_scaled, SCR_320x240_565);
        if (r == MENU_QUIT)  { g_quit = 1; break; }
        if (r == MENU_CLOSE) break;
        menu_delay();
    }
    scale_full_screen = gd_settings.full_screen;
    wait_all_released();
    g_esc_frames = 0;
    hud_reset();
    if (g_hw_timer) g_t_after_wait = nspire_timer_ticks();   /* don't count the pause as a slow frame */
}

int platform_pace(void)
{
    int skip = 0;

    if (g_hw_timer) {
        const uint32_t before = nspire_timer_ticks();
        const uint32_t busy = before - g_t_after_wait;   /* game logic + drawing + blit of this frame */
        skip = pacer_wait();
        g_t_after_wait = nspire_timer_ticks();
        hud_frame(g_t_after_wait, pacer_ticks_per_second(), 1, busy, !g_prev_skip);
    } else {
        skip = soft_pace();
        hud_frame(wall_seconds(), 1, 0, 0, !g_prev_skip);
    }
    g_prev_skip = skip;

    /* MENU opens the settings menu (the game is paused while it is open) */
    const int menu_now = isKeyPressed(KEY_NSPIRE_MENU) ? 1 : 0;
    if (menu_now && !g_menu_prev) {
        run_settings_menu();
        g_menu_prev = 0;
        return 0;
    }
    g_menu_prev = menu_now;

    /* hold ESC to leave */
    if (isKeyPressed(KEY_NSPIRE_ESC)) {
        if (++g_esc_frames >= QUIT_HOLD_FRAMES) g_quit = 1;
    } else {
        g_esc_frames = 0;
    }
    return skip;
}

int platform_quit_requested(void) { return g_quit; }

/* ------------------------------------------------------------- profiling */
uint32_t platform_ticks(void) { return g_hw_timer ? nspire_timer_ticks() : 0; }

void platform_phase(int phase, uint32_t ticks)
{
    if (g_hw_timer && gd_settings.show_fps) hud_phase(phase, ticks);   /* only while the counter is visible */
}

/* ---------------------------------------------------------------- display */
void platform_present(const uint16_t *frame)
{
    const uint32_t t_start = platform_ticks();
    uint16_t *out;
    const int overlays = gd_settings.show_fps || g_esc_frames > 0;

    if (scale_full_screen) {
        scale_frame_to_full(frame, g_scaled);
        out = g_scaled;
    } else if (overlays) {
        memcpy(g_scaled, frame, sizeof g_scaled);        /* keep overlays out of the game's own buffer */
        out = g_scaled;
    } else {
        out = (uint16_t *)frame;                         /* centred picture with black borders */
    }

    if (gd_settings.show_fps) hud_draw(out);
    if (g_esc_frames > 0)                                /* ESC is being held: show how close we are */
        overlay_quit_bar(out, g_esc_frames, QUIT_HOLD_FRAMES);

    lcd_blit(out, SCR_320x240_565);
    platform_phase(PH_PRESENT, platform_ticks() - t_start);
}

/* ------------------------------------------------------------------ saves */
void platform_save_load(uint8_t *buf, uint32_t size)
{
    FILE *f = fopen(SAVE_FILE, "rb");
    if (!f) return;                                  /* no save yet: keep the zeroed block */
    uint8_t tmp[4096];
    if (size <= sizeof(tmp)) {
        size_t got = fread(tmp, 1, size, f);
        if (got == size) memcpy(buf, tmp, size);
    }
    fclose(f);
}

void platform_save_store(const uint8_t *buf, uint32_t size)
{
    FILE *f = fopen(SAVE_FILE, "wb");
    if (!f) return;                                  /* read-only / full: play on without saving */
    fwrite(buf, 1, size, f);
    fclose(f);
}

/* ------------------------------------------------------ settings file + diagnostics */
#define CFG_FILE "gd_advance.cfg.tns"

int platform_cfg_load(void *buf, uint32_t size)
{
    FILE *f = fopen(CFG_FILE, "rb");
    if (!f) return 0;
    const size_t got = fread(buf, 1, size, f);
    fclose(f);
    return got == size;
}

void platform_cfg_store(const void *buf, uint32_t size)
{
    FILE *f = fopen(CFG_FILE, "wb");
    if (!f) return;                                  /* read-only / full: settings just won't persist */
    fwrite(buf, 1, size, f);
    fclose(f);
}

void platform_get_diag(settings_diag_t *d)
{
    const int t = g_hw_timer ? nspire_timer_in_use() : 0;
    d->timer_name   = (t == 1) ? "HARDWARE TIMER 1" : (t == 2) ? "HARDWARE TIMER 2" : "NONE (SOFT PACING)";
    d->tick_hz      = g_hw_timer ? pacer_ticks_per_second() : 0;
    d->frames       = g_hw_timer ? pacer_frames() : 0;
    d->skipped      = g_hw_timer ? pacer_skipped_frames() : 0;
    d->resyncs      = g_hw_timer ? pacer_resyncs() : 0;
    d->recalibrated = g_hw_timer ? pacer_was_recalibrated() : 0;
}

/* ------------------------------------------------------------ fatal error */
void platform_fatal(const char *message)
{
    show_msgbox("Geometry Dash Advance", message);
}

/* ------------------------------------------------------- init / shutdown */
void platform_init(int argc, char **argv)
{
    (void)argc;
    if (argv) enable_relative_paths(argv);

    keys_build();
    settings_load();                                 /* bindings, FPS counter, screen mode */
    scale_full_screen = gd_settings.full_screen;

    /* the ENTER press that launched the program must not leak into the game */
    for (uint32_t guard = 0; platform_read_keys() != 0 && guard < 2000000u; guard++) { }

    lcd_init(SCR_320x240_565);
    g_lcd_ready = 1;

    hud_reset();
    if (nspire_timer_start()) {
        pacer_init(nspire_timer_ticks, wall_seconds, nspire_timer_nominal_hz());
        g_hw_timer = 1;
        g_t_after_wait = nspire_timer_ticks();
    } else {
        g_hw_timer = 0;                              /* soft pacing */
    }
}

void platform_shutdown(void)
{
    nspire_timer_stop();
    if (g_lcd_ready) {
        lcd_init(SCR_TYPE_INVALID);                  /* hand the screen back to the OS */
        g_lcd_ready = 0;
    }
}
