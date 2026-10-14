/* port_main.c - program entry: self-test, platform start-up, run the game, clean shutdown. */
#include <stdio.h>
#include <setjmp.h>
#include "platform.h"
#include "physics.h"
#include "level_loader.h"

extern int game_main(void);       /* renamed main() of the original game (src/main.c) */

int main(int argc, char **argv)
{
    /* The physics code was written for the GBA's integer semantics; make sure this build has them. */
    const int bad = physics_selftest();
    if (bad) {
        char msg[96];
        snprintf(msg, sizeof msg, "Arithmetic self-test failed (code %d).\nThe physics would not match the original game.", bad);
        platform_fatal(msg);
        return 1;
    }

    /* The level data is ~1 MB of absolute-address tables and RLE streams: make sure it was linked
     * and relocated intact before anything tries to play it. */
    const int bad_level = level_loader_verify();
    if (bad_level) {
        char msg[96];
        snprintf(msg, sizeof msg, "Level data check failed (level %d).\nThe program file looks damaged: copy it again.", bad_level - 1);
        platform_fatal(msg);
        return 1;
    }

    platform_init(argc, argv);
    if (setjmp(port_quit_jmp) == 0)
        game_main();              /* never returns normally: leaves through the longjmp */
    platform_shutdown();
    return 0;
}
