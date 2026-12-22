// js_menu_sig.h - Jumpscare's own "a game menu is open" signal, for when the GameState tool is missing (audit M16 / B11).
// The two getters the game ORs into its frame-generation pause flag (EngineFix menu/engine_stopflags.h kRvaMenuA / kRvaMenuB, 1.7.13):
//   A: [screen global]+0x1?? screen object, vfunc 0x100 && vfunc 0x48 -> bool   (40 53 48 83 EC 20 48 8B 05 rel32 ...)
//   B: [global] tail-jumps to vfunc 8                                          (48 8B 0D rel32 48 85 C9 74 07 48 8B 01 48 FF 60 08 ...)
// Found by byte pattern in the running image (any game build, no build gate): each pattern must match exactly once, or that getter
// is not used. Both missing = no own menu signal (the GameState tool still answers when it is there; the game's pause flags
// gs3 / gs4 are always read). Needs common/gamerva.h (GrParse / GrScan over the executable sections) included first.
// Proof on both game dumps: tests/jumpscare_dump_test.c.
#pragma once
#include <stdint.h>

static const char kJsMenuAPat[] =
    "40 53 48 83 EC 20 48 8B 05 ?? ?? ?? ?? 48 8B 98 ?? ?? 00 00 48 85 DB 74 1D 48 8B 03 48 8B CB FF 90 00 01 00 00 84 C0 74 0D "
    "48 8B 03 48 8B CB FF 50 48 84 C0 75 08 32 C0 48 83 C4 20 5B C3 B0 01 EB F6";
static const char kJsMenuBPat[] = "48 8B 0D ?? ?? ?? ?? 48 85 C9 74 07 48 8B 01 48 FF 60 08 32 C0 C3 CC CC 48 8B 0D ??";  // = EngineFix rvas.json D63C0

// Address of the unique match of `pat` in the executable sections, 0 when missing or not unique.
static uintptr_t JsMenuSigFind(const char* pat) {
    GrPat p; const uint8_t* hit = 0;
    if (!GrParse(pat, &p) || GrScan(&p, &hit) != 1) return 0;
    return (uintptr_t)hit;
}
