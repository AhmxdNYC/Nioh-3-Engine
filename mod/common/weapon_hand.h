// weapon_hand.h - the weapon in hand, read at any moment. The game keeps the character's moves in sets, one of them for each of the two weapons of each style; which of
// those is in use it works out from the style and the hand (the code of kCtHandPat). The moves of that set are rows of the weapon's own move table, which names it.
// Reads only, every read is guarded, any thread. The places come out of the game's code: the patterns match once on every version (mod/combotrials/tests/ct_patterns_test.py).
// Needs mod_base.h, common/move_names/an_read.h, and N3PlayerNow (common/player_put.h) or another CT_HAND_PLAYER.
#pragma once
#include "weapon_hand_calc.h"
#ifndef CT_HAND_PLAYER
#define CT_HAND_PLAYER N3PlayerNow  // who the player is
#endif
static CtHandOffs g_ctHand; static int g_ctHandOk;  // 0 not looked for, 1 yes, -1 no
static __attribute__((noinline)) void CtHandFind() {
    static const char* const pat[3] = {kCtHandPat, kCtSetPat, kCtSetsPat};
    const uint8_t *m[3] = {}, *st = nullptr;
    int n[3];
    for (int i = 0; i < 3; ++i) { GrPat p; n[i] = GrParse(pat[i], &p) ? GrScan(&p, &m[i]) : -1; if (n[i] != 1) m[i] = nullptr; }
    __try { if (m[0]) { int32_t to; memcpy(&to, m[0] + 47, 4); st = m[0] + 51 + to; } g_ctHandOk = CtHandOffsOf(m[0], st, m[1], m[2], &g_ctHand) ? 1 : -1; } __except (EXCEPTION_EXECUTE_HANDLER) { g_ctHandOk = -1; }
    if (g_ctHandOk < 0) Log("the weapon in hand cannot be read before the first attack on this game version (%d / %d / %d matches)", n[0], n[1], n[2]);
}
static __attribute__((noinline)) int CtSetRow(const AoOffs* a, int place, int nth, uintptr_t* row) {  // the nth move of a carried weapon: style + 2 * second, -1 = the one in hand; 0 = no more, or not readable
    const CtHandOffs& o = g_ctHand;
    __try {
        const uint64_t me = CT_HAND_PLAYER();
        if (!me) return 0;
        const uint64_t comp = *(const volatile uint64_t*)(me + 0x3B0), st = *(const volatile uint64_t*)(me + o.status);
        const uint64_t ctrl = comp ? *(const volatile uint64_t*)(comp + 8) : 0;
        if (!ctrl || !st) return 0;
        const int style = *(const volatile int32_t*)(st + o.style);
        if (style < 0 || style > 1) return 0;
        const int set = CT_HAND_SET + (place >= 0 ? place & 3 : (*(const volatile int32_t*)(st + o.now) != 0) + (*(const volatile uint8_t*)(st + (uint64_t)style * o.stride + o.second) ? 0 : 2));
        const uint64_t s = *(const volatile uint64_t*)(ctrl + o.sets + (uint64_t)set * 8);
        const uint32_t n = s ? *(const volatile uint32_t*)(s + o.count) : 0;
        const uint64_t list = n && n < 0x10000 ? *(const volatile uint64_t*)(s + o.list) : 0;
        for (uint32_t i = 0; list && i < n; ++i) {
            const uint64_t e = *(const volatile uint64_t*)(list + (uint64_t)i * 8);
            if (!e || !*(const volatile uint8_t*)(e + o.valid)) continue;
            const uint64_t r = *(const volatile uint64_t*)(e + a->row);
            if (r < 0x10000 || nth--) continue;
            *row = (uintptr_t)r;
            return 1;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return 0;
}
static int CtSetWeapon(const AoOffs* a, AoTables* tabs, int place) {  // -1 = not known
    if (!g_ctHandOk) CtHandFind();
    uintptr_t row;
    for (int i = 0; g_ctHandOk > 0 && i < 8 && CtSetRow(a, place, i, &row); ++i) {
        const AoTable* fresh; int own;
        const int w = AoWeaponOfRow(tabs, row, &own, &fresh);
        if (own) return w;
    }
    return -1;
}
static int CtHandWeapon(const AoOffs* a, AoTables* tabs) { return CtSetWeapon(a, tabs, -1); }
