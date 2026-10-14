/*
 * platform_host.c - PC test harness for the port (not part of the calculator build).
 *
 * Runs the real game code + software PPU headless, feeds it a scripted sequence of
 * key presses, and writes selected frames as PPM images so the output can be
 * inspected and regression-tested without a calculator.
 *
 *   ./gd_host <total_frames> <script> <dump_frame>[,<dump_frame>...] <outprefix>
 *   script = comma-separated "frame:keymask:duration" triples (GBA key bits, hex ok)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include "platform.h"
#include "render.h"
#include "shim/tonc.h"
#include "memory.h"
#include "main.h"
#include "menus/level_select.h"
#include "player.h"

static long g_frame = 0, g_total = 600;
static struct { long start, dur; unsigned mask; } g_keys[256];
static int g_nkeys = 0;
static long g_dump[256]; static int g_ndump = 0;
static const char *g_prefix = "frame";
static int g_quit = 0;
static unsigned long g_checksum = 0;
static uint64_t g_fullhash = 1469598103934665603ull;   /* FNV-1a over every pixel of every frame */
static int g_bench = 0;
static double g_bench_us[8]; static long g_bench_n[8];
static double now_us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e6 + t.tv_nsec / 1e3; }


/* ------------------------------------------------------------------ test bot */
/* GD_BOT=<first>-<last>: plays levels first..last start to finish with noclip (needs a
 * -DGD_KEEP_DEBUG build), holding A. Used to exercise every level's data, object streaming,
 * game modes and the end cutscene under the sanitizers. */
#ifdef GD_KEEP_DEBUG
static int  g_bot = 0, g_bot_target = 0, g_bot_last = 0, g_bot_cool = 0, g_bot_cur = -1;
static long g_bot_start = 0; static int g_bot_maxprog = 0, g_bot_saw_end = 0, g_bot_exit_phase = 0;
static int  g_bot_entered_select = 0;
static int  g_bot_prev_state = -1, g_bot_done_levels = 0, g_bot_incomplete = 0, g_bot_sel = 0;
static long bot_timeout(void) { const char *e = getenv("GD_BOT_TIMEOUT"); return e ? atol(e) : 14000; }

static unsigned bot_pulse(unsigned mask, int cool) { g_bot_cool = cool; return mask; }

static unsigned bot_keys(void)
{
    if (g_bot_prev_state == STATE_PLAYING && game_state != STATE_PLAYING && g_bot_cur >= 0) {
        long frames = g_frame - g_bot_start;
        int done = g_bot_saw_end;
        fprintf(stderr, "bot: level %2d  %6ld frames  max progress %3d%%  %s\n", g_bot_cur, frames, g_bot_maxprog, done ? "COMPLETED" : "timeout/left early");
        if (!done) g_bot_incomplete++;
        g_bot_done_levels++;
        g_bot_target = g_bot_cur + 1; g_bot_cur = -1; g_bot_exit_phase = 0;
        if (g_bot_target > g_bot_last) g_quit = 1;
    }
    if (game_state == STATE_LEVEL_SELECT && g_bot_prev_state != STATE_LEVEL_SELECT) g_bot_entered_select = 1;
    g_bot_prev_state = game_state;

    if (getenv("GD_BOT_TRACE") && g_frame % 300 == 0)
        fprintf(stderr, "  t=%6ld state=%d sel=%d target=%d prog=%d%% noclip=%d attempt=%d end=%d cut=%d px=%.0f/%u\n", g_frame, (int)game_state, (int)loaded_level_id, g_bot_target,
                (int)get_level_progress(), (int)noclip, (int)attempt_count, (int)complete_cutscene, (int)cutscene_frame, (double)player_1.player_x / 65536.0, (unsigned)curr_level_width * 16);

    if (g_bot_cool > 0) { g_bot_cool--; return 0; }

    switch (game_state) {
    case STATE_TITLE_SCREEN:  return bot_pulse(g_bot_target >= NUM_ROBTOP_LEVELS ? 0x100 : 0x1, 60);   /* R = custom levels, A = main levels */
    case STATE_LEVEL_SELECT:
        if (g_bot_entered_select) { g_bot_entered_select = 0; g_bot_sel = loaded_level_id; }
        if (g_bot_sel < g_bot_target) { g_bot_sel++; return bot_pulse(0x10, 50); }   /* RIGHT */
        if (g_bot_sel > g_bot_target) { g_bot_sel--; return bot_pulse(0x20, 50); }   /* LEFT  */
        return bot_pulse(0x1, 150);                                                   /* A: play */
    case STATE_PLAYING:
        if (g_bot_cur != g_bot_target) { g_bot_cur = g_bot_target; g_bot_start = g_frame; g_bot_maxprog = 0; g_bot_saw_end = 0; g_bot_exit_phase = 0; }
        { int pr = get_level_progress(); if (pr > g_bot_maxprog) g_bot_maxprog = pr; }
        if (complete_cutscene) g_bot_saw_end = 1;
        if (g_bot_maxprog >= 94 || g_frame - g_bot_start > bot_timeout()) {   /* done (or give up): pause, then B = exit level */
            if (g_bot_exit_phase == 0) { g_bot_exit_phase = 1; return bot_pulse(0x8, 40); }
            return bot_pulse(0x2, 300);
        }
        if (!noclip && g_frame - g_bot_start > 90 && !complete_cutscene) return bot_pulse(0x20, 20);   /* LEFT toggles noclip */
        return 0x1;                                                          /* hold A */
    }
    return 0;
}
#endif

uint16_t platform_read_keys(void)
{
    unsigned m = 0;
#ifdef GD_KEEP_DEBUG
    if (g_bot) return (uint16_t)bot_keys();
#endif
    for (int i = 0; i < g_nkeys; i++)
        if (g_frame >= g_keys[i].start && g_frame < g_keys[i].start + g_keys[i].dur) m |= g_keys[i].mask;
    return (uint16_t)m;
}

void platform_init(int argc, char **argv)
{
    if (argc > 1) g_total = atol(argv[1]);
    if (argc > 2) {
        char *s = strdup(argv[2]), *tok = strtok(s, ",");
        while (tok && g_nkeys < 256) {
            long f, d; unsigned m;
            if (sscanf(tok, "%ld:%x:%ld", &f, &m, &d) == 3) { g_keys[g_nkeys].start = f; g_keys[g_nkeys].mask = m; g_keys[g_nkeys].dur = d; g_nkeys++; }
            tok = strtok(NULL, ",");
        }
    }
    if (argc > 3) {
        char *s = strdup(argv[3]), *tok = strtok(s, ",");
        while (tok && g_ndump < 256) { g_dump[g_ndump++] = atol(tok); tok = strtok(NULL, ","); }
    }
    if (argc > 4) g_prefix = argv[4];
    g_bench = getenv("GD_BENCH") != NULL;
#ifdef GD_KEEP_DEBUG
    if (getenv("GD_BOT")) { int a = 0, b = 0; if (sscanf(getenv("GD_BOT"), "%d-%d", &a, &b) == 2) { g_bot = 1; g_bot_target = a; g_bot_last = b; } }
#endif
}
void platform_fatal(const char *message) { fprintf(stderr, "FATAL: %s\n", message); }

void platform_shutdown(void)
{
#ifdef GD_KEEP_DEBUG
    if (g_bot) fprintf(stderr, "bot: %d levels visited, %d did not reach the end cutscene\n", g_bot_done_levels, g_bot_incomplete);
#endif
    fprintf(stderr, "host: stopped after %ld frames, checksum %08lx fullhash %016llx\n", g_frame, g_checksum, (unsigned long long)g_fullhash);
    if (g_bench) for (int i = 0; i < 8; i++) if (g_bench_n[i])
        fprintf(stderr, "bench: game_state %d: %ld frames, render_frame avg %.1f us\n", i, g_bench_n[i], g_bench_us[i] / g_bench_n[i]);
}

void platform_present(const uint16_t *f)
{
    for (int i = 0; i < LCD_W * LCD_H; i += 7) g_checksum = g_checksum * 31 + f[i];
    if (g_bench) {
        static uint16_t scratch[LCD_W * LCD_H];
        double t0 = now_us();
        for (int k = 0; k < 10; k++) render_frame(scratch);
        int st = (int)game_state & 7;
        g_bench_us[st] += (now_us() - t0) / 10.0; g_bench_n[st]++;
    }
    if (getenv("GD_STATE_DUMP") && g_frame == atol(getenv("GD_STATE_DUMP"))) {   /* GBA memory snapshot for the ARM benchmark */
        FILE *sf = fopen(getenv("GD_STATE_FILE") ? getenv("GD_STATE_FILE") : "gba_state.bin", "wb");
        if (sf) { fwrite(gba_vram, 1, GBA_VRAM_SIZE, sf); fwrite(gba_pal, 1, GBA_PAL_SIZE, sf); fwrite(gba_oam, 1, GBA_OAM_SIZE, sf); fwrite(gba_io, 1, GBA_IO_SIZE, sf); fclose(sf); }
    }
    for (int i = 0; i < LCD_W * LCD_H; i++) { g_fullhash ^= f[i]; g_fullhash *= 1099511628211ull; }
    for (int d = 0; d < g_ndump; d++) if (g_dump[d] == g_frame) {
        if (getenv("GD_OAM")) {
            const OBJ_ATTR *o = (const OBJ_ATTR*)gba_oam;
            fprintf(stderr, "--- OAM @frame %ld  DISPCNT=%04x BG0CNT=%04x BG1CNT=%04x BG2CNT=%04x BG3CNT=%04x\n", g_frame, REG_DISPCNT, REG_BG0CNT, REG_BG1CNT, REG_BG2CNT, REG_BG3CNT);
            for (int i = 0; i < 128; i++) if (o[i].attr0 != ATTR0_HIDE && !((o[i].attr0 & 0x300) == 0x200))
                fprintf(stderr, "obj%3d a0=%04x a1=%04x a2=%04x  y=%d x=%d shape=%d size=%d tile=%d pal=%d prio=%d aff=%d\n", i, o[i].attr0, o[i].attr1, o[i].attr2,
                        o[i].attr0 & 255, (o[i].attr1 & 511) >= 256 ? (o[i].attr1 & 511) - 512 : (o[i].attr1 & 511), o[i].attr0 >> 14, o[i].attr1 >> 14, o[i].attr2 & 1023, o[i].attr2 >> 12, (o[i].attr2 >> 10) & 3, (o[i].attr0 >> 8) & 1);
        }
        char name[256]; snprintf(name, sizeof name, "%s_%05ld.ppm", g_prefix, g_frame);
        FILE *fp = fopen(name, "wb");
        if (!fp) return;
        fprintf(fp, "P6\n%d %d\n255\n", LCD_W, LCD_H);
        for (int i = 0; i < LCD_W * LCD_H; i++) {
            unsigned c = f[i];
            unsigned char px[3] = { (unsigned char)(((c >> 11) & 31) * 255 / 31), (unsigned char)(((c >> 5) & 63) * 255 / 63), (unsigned char)((c & 31) * 255 / 31) };
            fwrite(px, 1, 3, fp);
        }
        fclose(fp);
    }
}
static void dump_level_cols(void) {
    extern u8 curr_level_height; extern u32 curr_level_width;
    fprintf(stderr, "level h=%d w=%u scroll_x=%.1f player_y=%.1f\n", curr_level_height, curr_level_width, (double)scroll_x / 65536.0, (double)player_1.player_y / 65536.0);
    for (int layer = 0; layer < LEVEL_LAYERS; layer++) {
        const u16 *lb = (const u16*)level_buffer[layer];
        for (int row = 100; row < MAX_LEVEL_HEIGHT; row++) {
            int any = 0; for (int col = 0; col < 32; col++) if (lb[col + row * LEVEL_BUFFER_WIDTH]) any = 1;
            if (!any) continue;
            fprintf(stderr, "L%d row%3d:", layer, row);
            for (int col = 0; col < 32; col++) fprintf(stderr, " %3x", lb[col + row * LEVEL_BUFFER_WIDTH]);
            fprintf(stderr, "\n");
        }
    }
}
int platform_pace(void) {
    if (getenv("GD_PHYS") && g_frame >= atol(getenv("GD_PHYS")) && g_frame < atol(getenv("GD_PHYS")) + 400)
        fprintf(stderr, "PHYS %ld %d %d %d %d %lld %d\n", g_frame, (int)player_1.player_y, (int)player_1.player_y_speed, (int)player_1.gravity,
                (int)player_1.on_floor, (long long)player_1.player_x, (int)player_death);
    if (getenv("GD_COLS") && g_frame == atol(getenv("GD_COLS"))) dump_level_cols();
    if (getenv("GD_TRACE") && g_frame >= atol(getenv("GD_TRACE")) && g_frame < atol(getenv("GD_TRACE")) + 60)
        fprintf(stderr, "f%ld state=%d px=%lld(%.1f) spd=%d relx=%d py=%d scrollx=%.1f death=%d y_spd=%d\n", g_frame, (int)game_state,
                (long long)player_1.player_x, (double)player_1.player_x / 65536.0, (int)player_1.player_x_speed, (int)player_1.relative_player_x,
                (int)(player_1.player_y >> 16), (double)scroll_x / 65536.0, (int)player_death, (int)player_1.player_y_speed);
    g_frame++; if (g_frame >= g_total) g_quit = 1; return 0; }
int platform_quit_requested(void) { return g_quit; }
void platform_save_load(uint8_t *buf, uint32_t size) { (void)buf; (void)size; }
void platform_save_store(const uint8_t *buf, uint32_t size) { (void)buf; (void)size; }

/* profiling hooks: nothing to measure on the PC */
uint32_t platform_ticks(void) { return 0; }
void platform_phase(int phase, uint32_t ticks) { (void)phase; (void)ticks; }
