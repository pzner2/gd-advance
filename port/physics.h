/*
 * physics.h - the player physics / collision API of the port.
 *
 * Nothing here is re-implemented: the physics, gravity curves, hitboxes, portals,
 * pads, orbs and death checks are the ORIGINAL C routines of Geometry Dash
 * Advance (src/player.c, src/collision.c, include/physics_defines.h), kept
 * byte-for-byte so jump arcs and collisions stay identical to the GBA game.
 * This header gives them a single, stable entry point for the port's frame loop
 * and documents which original function implements what.
 *
 * Original function map
 *   player_code()              src/level_routines.c   per-frame player update (both players when dual)
 *   player_main()              src/player.c           runs one player: input -> gamemode physics -> collision -> draw
 *   collision_cube()           src/collision.c        cube vs. level blocks / slopes / hitboxes
 *   collision_ship_ball_ufo()  src/collision.c        ship, ball and ufo gamemodes
 *   collision_wave()           src/collision.c        wave gamemode
 *   do_collision_with_objects()src/collision.c        orbs, pads, portals, coins, spikes, saws
 *   obtain_block()             src/collision.c        level-buffer lookup (see level_loader.h)
 */
#ifndef PHYSICS_H
#define PHYSICS_H

#include "shim/tonc.h"
#include "defines.h"
#include "physics_defines.h"
#include "memory.h"
#include "player.h"
#include "collision.h"
#include "level_routines.h"

/* All gameplay constants in physics_defines.h are tuned for the GBA refresh rate. */
#define PHYSICS_REFERENCE_FPS   GBA_FRAMERATE      /* 59.73 Hz, see physics_defines.h */

/* One physics frame == one game frame (the game has no variable timestep). The
 * frame loop in port/frame.c calls the game once per 1/60 s, so the simulation
 * advances exactly one step per displayed frame, like on the GBA. */
static inline void physics_tick(void)
{
    player_code();
}

/* Checks the arithmetic the physics relies on (see physics.c). Returns 0 when everything
 * behaves as on the GBA, otherwise a bit mask of the failed checks. Touches no game state. */
int physics_selftest(void);

/* True when the active level attempt has ended in a crash this frame. */
static inline int physics_player_dead(void)
{
    return player_death != 0;
}

/* Player position in whole pixels relative to the level origin / the screen. */
static inline s32 physics_player_level_x(const struct Player *p)
{
    return (s32)(p->player_x >> SUBPIXEL_BITS);
}

static inline s32 physics_player_screen_x(const struct Player *p)
{
    return (s32)p->relative_player_x;
}

static inline s32 physics_player_screen_y(const struct Player *p)
{
    return (s32)p->relative_player_y;
}

#endif /* PHYSICS_H */
