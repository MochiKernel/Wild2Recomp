/* Zelda Notes ("porter" in the game's code) = a Nintendo online service. libPorterDll does not exist in the recomp, so every
   porter function is an empty stub. The isAuthenticated stub answers 0, which the game reads as "no answer yet", and the
   menu waits forever at "Connecting..." (soft-lock).

   f_809b0e14 = the game's tryConnect(). Returns: 0 not available, 1 connected, 2/3 waiting. We answer 0 at once: the menu
   takes its own normal error path and closes properly. Connected by scripts/splice.py. */
#include "hos.h"

void pero_menu_open_notes(void); /* menu_hle.c */

/* lr when called from the Zelda Notes button dialog (state machine f_809b7f80) */
enum { NOTES_BUTTON_LR = 0x809b8024 };

int pero_zelda_notes(Ctx *c) {
    static int told;
    if (told < 8) told++, hos_log("wild2: Zelda Notes: offline, connection refused (lr %#llx)", (unsigned long long)c->x[30]);
    if (c->x[30] == NOTES_BUTTON_LR) pero_menu_open_notes(); /* replace it with our own screen */
    c->x[0] = 0;
    return 1; /* 1 = do not run the original function */
}

/* f_809b0fc8 asks for a flag in the porter Environment object. That object does not exist (the stub returns 0), so left
   alone it reads address 0xd0 and crashes. The "not connected" path above calls it, so we answer "no" at once. */
int pero_zelda_no(Ctx *c) {
    c->x[0] = 0;
    return 1;
}
