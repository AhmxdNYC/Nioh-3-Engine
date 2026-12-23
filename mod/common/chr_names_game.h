// chr_names_game.h - live side of chr_names.h: the guarded reader and the game's own text lookup. Moved out of soul_core_swap_game.h unchanged.
// Needs B, Grva (common/gamerva.h) and GameRead (common/game_read.h) before it is included. Read-only, any thread.
#pragma once
#include "chr_names.h"
// The reader chr_names.h takes (context unused in the game): GameRead below the first 64 KB.
static int ScnGameRead(void* c, uint64_t a, void* out, unsigned n) { (void)c; return a >= 0x10000ull && GameRead(a, out, n); }
static __attribute__((noinline)) int ScnGameText(uint32_t nid, uint16_t* w, int cap) {
    const uintptr_t f = Grva(0x5A4B04); if (!f || cap < 2) return 0;
    __try {
        const uint16_t* t = (const uint16_t*)((const wchar_t* (*)(uint32_t))(B + f))(nid);
        if (!t) return 0;
        int i = 0; for (; i < cap - 1 && t[i]; ++i) w[i] = t[i];
        w[i] = 0; return i;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
