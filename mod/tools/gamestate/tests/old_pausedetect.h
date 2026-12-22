// old_pausedetect.h - a copy of the mod menu's detection, for the replay tests (gamestate_calc_test.c, game_menu_test.c).
#pragma once
#include <stdint.h>
// ---- the old rule (PauseDetect, Debounce, PauseReasonOf), as shipped before the tool ----
typedef struct {
    uint32_t lastFrame; uint64_t frameAdvAt, candSince, menuSince, menuLastOpen, ctlSince, ctlLastOn;
    int stopPaused, menuShown, ctlShown;
    int reason, gameMenuOpen, ovMenuGate, ctlOff;
} Old;
static void OldStep(Old* o, int haveFlags, uint8_t flags, uint32_t fc, int menuSigOk, int menuRaw, int ctlOkay, uint32_t agg, uint8_t mask, uint64_t t) {
    if (haveFlags && fc != o->lastFrame) { o->lastFrame = fc; o->frameAdvAt = t; }
    const uint8_t kHard = 0x23;
    const int cand = haveFlags && (flags & mask) && !(flags & kHard & ~mask) && t - o->frameAdvAt < 300;
    if (!cand) { o->candSince = 0; o->stopPaused = 0; }
    else { if (!o->candSince) o->candSince = t; if (!o->stopPaused && t - o->candSince >= 250) o->stopPaused = 1; }
    const int menuNow = menuSigOk && menuRaw;
    if (menuNow) { if (!o->menuSince) o->menuSince = t; o->menuLastOpen = t; } else o->menuSince = 0;
    o->menuShown = (o->menuSince && t - o->menuSince >= 120) || (o->menuShown && t - o->menuLastOpen < 150);
    o->reason = (haveFlags && (flags & 0x04)) ? 3 : o->menuShown ? 1 : o->stopPaused ? 2 : 0;
    const int ctlNow = ctlOkay && (agg & 1u);
    if (ctlNow) { if (!o->ctlSince) o->ctlSince = t; o->ctlLastOn = t; } else o->ctlSince = 0;
    o->ctlShown = (o->ctlSince && t - o->ctlSince >= 120) || (o->ctlShown && t - o->ctlLastOn < 150);
    o->ctlOff = o->ctlShown;
    o->gameMenuOpen = o->menuShown || o->stopPaused || o->ctlShown;
    o->ovMenuGate = o->menuShown || o->ctlShown;
}
