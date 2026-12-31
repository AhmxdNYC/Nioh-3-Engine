// player_style.h - the player's style and ninjutsu uses in the game: read the style, ask for a style change (what Player::RequestStyleChange does), hold the
// game's own "no style change" flag, fill the ninjutsu uses (what Player::FullNinjutsuGauge does). Only the character that is there now: nothing goes into
// the save, no item is touched, and the next load starts from the game's own values. Where things are: player_style_calc.h.
// N3PsFind: any thread, searches once. The rest: the game's own thread. Needs mod_base.h (B, Log, Rd64) before it. One copy per DLL.
#ifndef N3_PLAYER_STYLE_H
#define N3_PLAYER_STYLE_H
#include <windows.h>
#include "player_style_calc.h"
#include "script_fn_find.h"
static N3PsOffs g_n3ps;
static volatile LONG g_n3ps_can = -1;  // N3PsDecode's answer; -1 = not looked yet
static int N3PsFind(void) {
    if (g_n3ps_can < 0) {
        const uint8_t* at[N3PS_N] = {0};
        N3ScriptFns(kN3PsFn, N3PS_N, at);
        const int can = N3PsDecode(at, &g_n3ps);
        Log("player style: %s, ninjutsu uses: %s (places %d%d%d%d)", can & 1 ? "found" : "not found on this game version", can & 2 ? "found" : "not found on this game version", at[0] != 0, at[1] != 0, at[2] != 0, at[3] != 0);
        InterlockedExchange(&g_n3ps_can, can);
    }
    return (int)g_n3ps_can;
}
static __attribute__((noinline)) int N3PsStyle(uint64_t me) {  // 0 = Samurai, 1 = Ninja, -1 = not known
    uint64_t st = 0;
    if (g_n3ps_can < 1 || !me || !Rd64(me + g_n3ps.status, &st) || !st) return -1;
    __try { const uint32_t v = *(const volatile uint32_t*)(st + g_n3ps.style); return v <= 1 ? (int)v : -1; } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
static __attribute__((noinline)) int N3PsAsk(uint64_t me) {  // one request for the other style; the game may refuse it in the middle of a move
    uint64_t comp = 0, ctrl = 0;
    if (g_n3ps_can < 0 || !(g_n3ps_can & 1) || !me || !Rd64(me + g_n3ps.comp, &comp) || !comp || !Rd64(comp + g_n3ps.ctrl, &ctrl) || !ctrl) return 0;
    __try {
        ((void (*)(uint64_t, uint8_t))g_n3ps.allow)(comp, 1);
        ((void (*)(uint64_t, uint32_t))g_n3ps.act)(me, g_n3ps.change);
        if (Rd64(me + g_n3ps.comp, &comp) && comp) ((void (*)(uint64_t, uint8_t))g_n3ps.allow)(comp, 0);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedExchange(&g_n3ps_can, g_n3ps_can & 2); Log("player style: the request faulted, not asked again"); return 0; }
}
static __attribute__((noinline)) int N3PsSeal(uint64_t me, int set) {  // set < 0: read only. Returns what was there, -1 = not known
    uint64_t comp = 0, ctrl = 0;
    if (g_n3ps_can < 0 || !g_n3ps.seal || !me || !Rd64(me + g_n3ps.comp, &comp) || !comp || !Rd64(comp + g_n3ps.ctrl, &ctrl) || !ctrl) return -1;
    __try {
        volatile uint8_t* const p = (volatile uint8_t*)(ctrl + g_n3ps.seal);
        const int was = *p;
        if (was > 1) return -1;  // not the switch we know
        if (set >= 0) *p = (uint8_t)(set != 0);
        return was;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
static __attribute__((noinline)) int N3PsNinjutsu(uint64_t me, int fill) {  // how many slots are not full (fill: and are made full), -1 = cannot
    uint64_t st = 0;
    if (g_n3ps_can < 0 || !(g_n3ps_can & 2) || !me || !Rd64(me + g_n3ps.status, &st) || !st) return -1;
    __try {
        int n = 0;
        for (int k = 0; k < g_n3ps.ninN; ++k) {
            const uint64_t s = ((uint64_t (*)(uint64_t, uint8_t))g_n3ps.ninAt)(st + g_n3ps.nin, (uint8_t)k);
            if (!s) continue;
            const int32_t most = *(const volatile int32_t*)(s + g_n3ps.ninMax);
            volatile int32_t* const now = (volatile int32_t*)(s + g_n3ps.ninCur);
            if (most > 0 && most < 0x7F800000 && *now >= 0 && *now < most)  // whole or broken numbers: positive ones compare the same way
                { if (fill) *now = most; ++n; }
        }
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedExchange(&g_n3ps_can, g_n3ps_can & 1); Log("ninjutsu uses: faulted, not touched again"); return -1; }
}
static inline int N3PsNinjutsuFull(uint64_t me) { return N3PsNinjutsu(me, 1); }
#endif
