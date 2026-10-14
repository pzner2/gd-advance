/*
 * settings.h - persistent settings (key bindings, FPS counter, screen mode) and the
 * in-game settings menu.
 *
 * The menu is a modal screen opened with the MENU key: the game is paused while it is
 * open.  This file knows nothing about the calculator; everything machine specific is a
 * "hook" implemented by platform_nspire.c (and by the mock in tests/settings_test.c).
 *
 * Bindings: each of the 10 GBA buttons has BIND_SLOTS calculator keys.  They are stored
 * as indices into the platform's key table, so the table order must not change without
 * changing SETTINGS_MAGIC.
 */
#ifndef SETTINGS_H
#define SETTINGS_H

#include <stdint.h>

#define GBA_BTN_COUNT   10          /* bit i of the GBA key mask: A B SELECT START RIGHT LEFT UP DOWN R L */
#define BIND_SLOTS      3
#define KEY_NONE        0xFFu
#define SETTINGS_MAGIC  0x31534447u /* "GDS1" */

/* menu navigation, level-triggered bits delivered by platform_nav_keys() */
enum { NAV_UP = 1, NAV_DOWN = 2, NAV_LEFT = 4, NAV_RIGHT = 8, NAV_OK = 16, NAV_BACK = 32, NAV_CLEAR = 64 };

/* result of settings_menu_step() */
enum { MENU_CONTINUE = 0, MENU_CLOSE = 1, MENU_QUIT = 2 };

typedef struct {
    uint32_t magic;
    uint8_t  show_fps;                              /* FPS / frame-time counter                 */
    uint8_t  full_screen;                           /* 1 = stretch to 320x240, 0 = centred      */
    uint8_t  reserved[2];
    uint8_t  binds[GBA_BTN_COUNT][BIND_SLOTS];      /* key-table index or KEY_NONE              */
} gd_settings_t;

extern gd_settings_t gd_settings;

/* technical information shown on the DIAGNOSTICS page */
typedef struct {
    const char *timer_name;
    uint32_t    tick_hz, frames, skipped, resyncs;
    int         recalibrated;
} settings_diag_t;

/* ---- hooks implemented by the platform ----------------------------------------------- */
int         platform_key_count(void);               /* number of bindable keys                  */
const char *platform_key_name(int idx);
int         platform_key_down(int idx);             /* 1 while key idx is pressed               */
int         platform_key_find(const char *name);    /* index of the key with that name, or -1   */
int         platform_cfg_load(void *buf, uint32_t size);          /* 1 if size bytes were read  */
void        platform_cfg_store(const void *buf, uint32_t size);
void        platform_get_diag(settings_diag_t *out);

/* ---- settings ------------------------------------------------------------------------ */
void     settings_defaults(void);                   /* factory settings (needs the key table)   */
void     settings_load(void);                       /* defaults, then the saved file if valid   */
void     settings_save(void);
uint16_t settings_gba_mask(void);                   /* GBA key bits for the keys held right now */

/* ---- menu ---------------------------------------------------------------------------- */
void settings_menu_open(void);
int  settings_menu_wants_raw_key(void);             /* 1 while waiting for "press a key"        */
/* nav: NAV_* bits held now; raw_key: key-table index of a pressed bindable key, or -1. */
int  settings_menu_step(int nav, int raw_key);
void settings_menu_draw(uint16_t *buf);             /* full 320x240 frame */

#endif
