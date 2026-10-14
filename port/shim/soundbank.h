/* soundbank.h - stub replacing the mmutil-generated header (audio removed). */
#ifndef SOUNDBANK_STUB_H
#define SOUNDBANK_STUB_H
enum { SFX_PLACEHOLDER = 0 };
/* IDs are only compared/stored by the game; their values no longer index real audio. */
enum {
    MOD_BACKOT = 0,
    MOD_BASEAB = 1,
    MOD_BLASTP = 2,
    MOD_CANTLG = 3,
    MOD_CLOWNPARTY = 4,
    MOD_CLTRFNK = 5,
    MOD_CLUBSTEP = 6,
    MOD_CYCLES = 7,
    MOD_DEATHMOON = 8,
    MOD_DRY = 9,
    MOD_DYNAMIX = 10,
    MOD_ELECTRO = 11,
    MOD_EVERYEND = 12,
    MOD_FINALBATTLE = 13,
    MOD_GROUND = 14,
    MOD_HEXAGON = 15,
    MOD_JUMPER = 16,
    MOD_MENU = 17,
    MOD_POLAR = 18,
    MOD_PRACTICE = 19,
    MOD_PROBLEM = 20,
    MOD_PYRO = 21,
    MOD_ROSE = 22,
    MOD_RTAY = 23,
    MOD_SELECTPAYMENT = 24,
    MOD_STEREOMA = 25,
    MOD_TIME = 26,
    MOD_TOE = 27,
    MOD_ULTIMATE = 28,
    MOD_XSTEP = 29,
    MOD_COUNT_STUB
};
enum {
    SFX_EXPLOSION = 0,
    SFX_LEVEL_COMPLETE = 1,
    SFX_LEVEL_ENTER = 2,
    SFX_LEVEL_EXIT = 3,
    SFX_COUNT_STUB
};
/* number of songs in the (removed) soundbank; the game only range-checks against it */
#define MSL_NSONGS MOD_COUNT_STUB
#endif
