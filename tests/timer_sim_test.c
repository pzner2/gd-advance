/*
 * timer_sim_test.c - exercises nspire_timer.c against a simulated SP804-style timer
 * pair: healthy timer, dead timer, jumpy timer, and checks register restoration.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "../port/nspire_timer.h"
#include "../port/hw_access.h"

enum Mode { HEALTHY, DEAD_CONST, COUNTS_UP, NOISY };

typedef struct { uint32_t load, ctrl, speed; uint32_t counter; enum Mode mode; uint32_t noise; } Sim;
static Sim t1, t2;

static Sim *pick(uint32_t addr, uint32_t *off)
{
    if ((addr & ~0xFFFFu) == 0x900C0000u) { *off = addr & 0xFFFFu; return &t1; }
    if ((addr & ~0xFFFFu) == 0x900D0000u) { *off = addr & 0xFFFFu; return &t2; }
    *off = 0; return 0;
}

uint32_t hw_rd32(uint32_t addr)
{
    uint32_t off; Sim *t = pick(addr, &off);
    if (!t) return 0;
    switch (off) {
    case 0x00: return t->load;
    case 0x08: return t->ctrl;
    case 0x80: return t->speed;
    case 0x04:
        if (!(t->ctrl & 0x80)) return t->counter;                 /* stopped */
        switch (t->mode) {
        case HEALTHY:    t->counter -= 1; return t->counter;       /* 1 tick per read */
        case DEAD_CONST: return 0xDEADBEEFu;
        case COUNTS_UP:  t->counter += 1; return t->counter;
        case NOISY:      t->noise = t->noise * 1664525u + 1013904223u; return t->noise;
        }
    }
    return 0;
}

void hw_wr32(uint32_t addr, uint32_t v)
{
    uint32_t off; Sim *t = pick(addr, &off);
    if (!t) return;
    switch (off) {
    case 0x00: t->load = v; t->counter = v; break;
    case 0x08: t->ctrl = v; break;
    case 0x80: t->speed = v; break;
    }
}

static int failures = 0;
#define CHECK(cond, msg) do { if (cond) printf("  ok    %s\n", msg); else { printf("  FAIL  %s\n", msg); failures++; } } while (0)

static void reset(enum Mode m1, enum Mode m2)
{
    memset(&t1, 0, sizeof t1); memset(&t2, 0, sizeof t2);
    t1.mode = m1; t2.mode = m2;
    t1.load = 0x1234u; t1.ctrl = 0xC2u; t1.speed = 0x1u;     /* "OS" values that must be restored */
    t2.load = 0x4321u; t2.ctrl = 0xA2u; t2.speed = 0x2u;
    t1.noise = t2.noise = 7;
}

int main(void)
{
    printf("healthy first timer\n");
    reset(HEALTHY, HEALTHY);
    CHECK(nspire_timer_start() == 1 && nspire_timer_in_use() == 1, "selects the first timer");
    uint32_t a = nspire_timer_ticks(), b = nspire_timer_ticks();
    CHECK((uint32_t)(b - a) == 1, "ticks count UP by one per simulated tick");
    CHECK(t1.speed == 0xA && (t1.ctrl & 0x82) == 0x82 && !(t1.ctrl & 0x20), "32 kHz, free running, 32-bit, interrupts masked");
    nspire_timer_stop();
    CHECK(t1.load == 0x1234u && t1.ctrl == 0xC2u && t1.speed == 0x1u, "first timer registers restored exactly");
    CHECK(t2.load == 0x4321u && t2.ctrl == 0xA2u && t2.speed == 0x2u, "second timer never touched");

    printf("dead first timer, healthy second\n");
    reset(DEAD_CONST, HEALTHY);
    CHECK(nspire_timer_start() == 1 && nspire_timer_in_use() == 2, "falls back to the second timer");
    CHECK(t1.load == 0x1234u && t1.ctrl == 0xC2u && t1.speed == 0x1u, "rejected first timer restored exactly");
    CHECK(t2.speed == 0x2u, "second timer speed register left at its default");
    nspire_timer_stop();
    CHECK(t2.load == 0x4321u && t2.ctrl == 0xA2u && t2.speed == 0x2u, "second timer restored exactly");

    printf("first timer counts the wrong way, second noisy\n");
    reset(COUNTS_UP, NOISY);
    CHECK(nspire_timer_start() == 0 && nspire_timer_in_use() == 0, "no timer validated -> soft pacing");
    CHECK(t1.load == 0x1234u && t1.ctrl == 0xC2u && t1.speed == 0x1u, "first timer restored");
    CHECK(t2.load == 0x4321u && t2.ctrl == 0xA2u && t2.speed == 0x2u, "second timer restored");

    printf("both dead\n");
    reset(DEAD_CONST, DEAD_CONST);
    CHECK(nspire_timer_start() == 0, "no timer validated");

    printf("%s\n", failures ? "SOME TIMER TESTS FAILED" : "ALL TIMER TESTS PASSED");
    return failures != 0;
}
