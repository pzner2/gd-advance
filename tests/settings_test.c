/* settings_test.c - mock platform, checks bindings, menu flow, persistence; dumps menu pages as PPM.
 *   gcc -O2 -Iport -o /tmp/settings_test tests/settings_test.c port/settings.c port/overlay.c && /tmp/settings_test [outdir] */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "settings.h"
#include "render.h"

static const char *names[] = { "CTRL","SPACE","CLICK","SHIFT","DEL","TAB","ENTER","RIGHT","6","LEFT","4","UP","8","DOWN","2","X","Z","A","B" };
#define NK ((int)(sizeof names / sizeof *names))
static int pressed[32];
static uint8_t cfg[256]; static int cfg_valid;

int platform_key_count(void) { return NK; }
const char *platform_key_name(int i) { return names[i]; }
int platform_key_down(int i) { return pressed[i]; }
int platform_key_find(const char *n) { for (int i = 0; i < NK; i++) if (!strcmp(n, names[i])) return i; return -1; }
int platform_cfg_load(void *b, uint32_t n) { if (!cfg_valid) return 0; memcpy(b, cfg, n); return 1; }
void platform_cfg_store(const void *b, uint32_t n) { memcpy(cfg, b, n); cfg_valid = 1; }
void platform_get_diag(settings_diag_t *d) { d->timer_name = "HARDWARE TIMER 1"; d->tick_hz = 32768; d->frames = 123456; d->skipped = 7; d->resyncs = 1; d->recalibrated = 0; }

static int bad;
#define CHECK(c, ...) do { if (!(c)) { bad++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
static int K(const char *n) { return platform_key_find(n); }
static void only(const char *a, const char *b) { memset(pressed, 0, sizeof pressed); if (a) pressed[K(a)] = 1; if (b) pressed[K(b)] = 1; }
static int tap(int nav, int raw) { int r = settings_menu_step(nav, raw); settings_menu_step(0, -1); return r; }

static uint16_t buf[LCD_W * LCD_H];
static const char *outdir;
static void dump(const char *name)
{
    if (!outdir) return;
    settings_menu_draw(buf);
    char p[256]; snprintf(p, sizeof p, "%s/%s.ppm", outdir, name);
    FILE *f = fopen(p, "wb"); fprintf(f, "P6\n%d %d\n255\n", LCD_W, LCD_H);
    for (int i = 0; i < LCD_W * LCD_H; i++) { uint16_t c = buf[i]; unsigned char rgb[3] = { (c >> 11) << 3, ((c >> 5) & 63) << 2, (c & 31) << 3 }; fwrite(rgb, 1, 3, f); }
    fclose(f);
}

int main(int argc, char **argv)
{
    outdir = argc > 1 ? argv[1] : 0;
    settings_load();                                           /* no file: factory settings */
    CHECK(gd_settings.full_screen == 1 && gd_settings.show_fps == 0, "defaults");

    only("CTRL", 0);   CHECK(settings_gba_mask() == 0x001, "CTRL -> A");
    only("SPACE", 0);  CHECK(settings_gba_mask() == 0x001, "SPACE -> A");
    only("CLICK", "6");CHECK(settings_gba_mask() == 0x011, "CLICK+6 -> A+RIGHT, got %x", settings_gba_mask());
    only("LEFT", "RIGHT"); CHECK(settings_gba_mask() == 0, "opposite directions cancel");
    only("Z", "X");    CHECK(settings_gba_mask() == 0x300, "Z/X -> L/R");
    only("A", 0);      CHECK(settings_gba_mask() == 0, "unbound key does nothing");

    /* menu: KEY BINDINGS -> button A -> slot 1 -> bind "A" */
    settings_menu_open(); dump("1_main");
    settings_menu_step(0, -1);                                  /* opening held-key guard released */
    tap(NAV_DOWN, -1);  CHECK(!settings_menu_wants_raw_key(), "main");
    tap(NAV_OK, -1);    dump("2_keys");
    tap(NAV_OK, -1);    dump("3_slots");                        /* button A */
    settings_menu_step(NAV_OK, -1);                             /* OK still held when capture starts */
    CHECK(settings_menu_wants_raw_key(), "capture mode");
    settings_menu_step(NAV_OK, K("ENTER"));                     /* key held from the OK press: must NOT bind */
    CHECK(gd_settings.binds[0][0] == K("CTRL"), "bound too early");
    settings_menu_step(0, -1);                                  /* all released -> armed */
    dump("4_capture");
    settings_menu_step(0, K("SPACE"));                          /* steal SPACE from slot 2 */
    CHECK(gd_settings.binds[0][0] == K("SPACE") && gd_settings.binds[0][1] == KEY_NONE, "rebind + steal: %d %d", gd_settings.binds[0][0], gd_settings.binds[0][1]);
    CHECK(!settings_menu_wants_raw_key(), "back on slots page");
    only("CTRL", 0);   CHECK(settings_gba_mask() == 0, "CTRL no longer A");
    only("SPACE", 0);  CHECK(settings_gba_mask() == 0x001, "SPACE is A");
    tap(NAV_DOWN, -1); tap(NAV_LEFT, -1);                       /* clear slot 2 (already empty) */
    tap(NAV_BACK, -1); tap(NAV_BACK, -1);                       /* slots -> keys -> main */

    /* cancel a capture with ESC leaves the binding alone */
    tap(NAV_DOWN, -1); tap(NAV_OK, -1);                         /* main_sel is FPS now? (was KEYS) */
    /* toggle: main selection currently on FPS COUNTER after one DOWN from KEYS */
    CHECK(gd_settings.show_fps == 1, "FPS toggled by OK, got %d", gd_settings.show_fps);
    tap(NAV_DOWN, -1); tap(NAV_RIGHT, -1);
    CHECK(gd_settings.full_screen == 0, "screen toggled");
    dump("5_main_changed");
    tap(NAV_DOWN, -1); tap(NAV_OK, -1); dump("6_diag"); tap(NAV_BACK, -1);
    CHECK(tap(NAV_BACK, -1) == MENU_CLOSE, "ESC closes");
    CHECK(cfg_valid, "saved on close");

    /* persistence */
    gd_settings_t keep = gd_settings;
    settings_load();
    CHECK(!memcmp(&keep, &gd_settings, sizeof keep), "round trip");

    /* damaged file: out-of-range key index and wrong magic */
    gd_settings_t t = keep; t.binds[3][0] = 200; memcpy(cfg, &t, sizeof t);
    settings_load(); CHECK(gd_settings.binds[3][0] == KEY_NONE && gd_settings.show_fps == 1, "bad index sanitised");
    t.magic = 0; memcpy(cfg, &t, sizeof t);
    settings_load(); CHECK(gd_settings.show_fps == 0 && gd_settings.binds[0][0] == K("CTRL"), "bad magic -> defaults");

    /* reset all + quit item */
    settings_load(); settings_menu_open(); settings_menu_step(0, -1);
    for (int i = 0; i < 5; i++) tap(NAV_DOWN, -1);              /* RESET ALL */
    tap(NAV_OK, -1); CHECK(gd_settings.binds[0][0] == K("CTRL"), "reset");
    tap(NAV_DOWN, -1); CHECK(tap(NAV_OK, -1) == MENU_QUIT, "quit item");

    printf("settings_test: %d problems (sizeof settings = %u)\n", bad, (unsigned)sizeof(gd_settings_t));
    return bad != 0;
}
