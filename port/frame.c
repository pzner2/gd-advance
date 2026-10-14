/*
 * frame.c - replaces the GBA's "VBlankIntrWait()".
 *
 * On the GBA the game ran its main loop while the VBlank *interrupt* applied the
 * buffered VRAM/OAM/palette updates once per frame.  Here the same VBlank
 * routine (vblank_handler in main.c, unchanged except for the removed audio
 * calls) is simply called from the frame boundary, which is exactly when the
 * CPU was halted waiting for it on the GBA.  Because the handler also bumps
 * global_timer and the RNG, the game's whole notion of time is "one call to
 * VBlankIntrWait() == one 60 Hz frame", and the 60 Hz pacing in platform_pace()
 * is what fixes game speed (audio no longer takes part in it).
 */
#include <setjmp.h>
#include "shim/tonc.h"
#include "render.h"
#include "platform.h"

extern void vblank_handler(void);

jmp_buf port_quit_jmp;

/* Double buffered: render into one while the other has just been blitted. */
static uint16_t screen_buffer[2][LCD_W * LCD_H] __attribute__((aligned(32)));
static int back_buf = 0;
static int skip_render = 0;

static uint32_t t_exit = 0;          /* tick counter when the previous call returned */

void VBlankIntrWait(void)
{
    const uint32_t t_enter = platform_ticks();
    platform_phase(PH_LOGIC, t_enter - t_exit);              /* the game's own main loop since last time */

    vblank_handler();
    const uint32_t t_vb = platform_ticks();
    platform_phase(PH_VBLANK, t_vb - t_enter);

    if (!skip_render) {
        render_frame(screen_buffer[back_buf]);
        platform_phase(PH_RENDER, platform_ticks() - t_vb);
        /* keep pacing deterministic: present exactly on the frame boundary */
        skip_render = platform_pace();
        platform_present(screen_buffer[back_buf]);
        back_buf ^= 1;
    } else {
        skip_render = platform_pace();
    }

    if (platform_quit_requested())
        longjmp(port_quit_jmp, 1);
    t_exit = platform_ticks();
}
