// deflect_ai_test.c - pure logic of the enemy deflect hook (deflect_ai.h). Fixtures from the 2026-12-05 TD8 log:
// player katana file C36664C0, attack 0x6248 (motion 4100) hits on frame 14; raise 0x639A..0x639E = motions 2080..2084;
// deflects landed 15-150 ms into the raise (window ~190-200 ms = ~12 frames).
#include <stdio.h>
#include <stdint.h>
#define RX_PURE_ONLY
#include "../../ai/deflect_ai.h"
static int fails;
#define EQ(a, b) do { long long _a = (long long)(a), _b = (long long)(b); if (_a != _b) { printf("FAIL %s:%d %s = %lld, want %lld\n", __FILE__, __LINE__, #a, _a, _b); ++fails; } } while (0)
int main(void) {
    // raise acts (same ids as the player's own raise in the TD8 log)
    EQ(DaRaiseAct(0xC36664C0u, 0), 0x639A); EQ(DaRaiseAct(0xC36664C0u, 4), 0x639E);
    EQ(DaRaiseAct(0x656A530Bu, 0), 0);           // field katana soldier: no raise acts, fake deflect dropped (readpunish answers with dodge -> poke)
    EQ(DaRaiseAct(0x18F31CD3u, 0), 0);            // CP_HUMAN_COMMON file with no guard data: cannot deflect
    EQ(DaRaiseAct(0x7922CF24u, 4), 0x61D3);       // nagigama has no 2084 -> falls back to its first raise
    EQ(DaRaiseAct(0xC36664C0u, 9), 0x639A);       // out-of-range variant -> first
    // first hit frames (player attacks seen in the log)
    EQ(DaFirstHit(0xC36664C0u, 0x6248), 14); EQ(DaFirstHit(0xC36664C0u, 0x6249), 13); EQ(DaFirstHit(0xC36664C0u, 0x61CC), 17);
    EQ(DaFirstHit(0xC36664C0u, 0x639A), -1);      // the raise itself is not an attack
    EQ(DaFirstHit(0xC36664C0u, 0x6224), -1);      // stance idle
    EQ(DaFirstHit(0x12345678u, 0x6248), -1);      // unknown file
    // table sorted (binary search precondition)
    {   // 2026-12-22: every ninja weapon has first hit frames too (his 2xxx attacks and 5xxx skills)
        static const uint32_t nw[8] = {0x5AB52298, 0x3EDA8694, 0x9D2DF011, 0xC6DA99EB, 0xC0FC7705, 0x3684288C, 0xB6BEDC40, 0x238B2A24};
        for (int k = 0; k < 8; ++k) { int st = 0, sk = 0; for (int i = 0; i < DA_NATK; ++i) if (kDaAtk[i].file == nw[k]) { st += kDaAtk[i].mo / 1000 == 2; sk += kDaAtk[i].mo / 1000 == 5; if (DaFirstHitM(nw[k], kDaAtk[i].act, kDaAtk[i].mo) != kDaAtk[i].fh) st = -9999; } EQ(st >= 20 && sk >= 25, 1); } }
    for (int i = 1; i < DA_NATK; ++i) if (kDaAtk[i - 1].file > kDaAtk[i].file || (kDaAtk[i - 1].file == kDaAtk[i].file && kDaAtk[i - 1].act >= kDaAtk[i].act)) { printf("FAIL table not sorted at %d\n", i); ++fails; break; }
    // timing: frame 14, lead 4 -> force at frame 10 = 167 ms; the hit then lands 4 frames (~67 ms) into the raise, inside the ~12-frame window
    EQ(DaDueMs(14, 4), 167); EQ(DaDueMs(14, 0), 234); EQ(DaDueMs(3, 4), 0); EQ(DaDueMs(4, 4), 0); EQ(DaDueMs(60, 4), 934);
    EQ(DaTooLate(233, 14), 0); EQ(DaTooLate(250, 14), 0); EQ(DaTooLate(283, 14), 1); EQ(DaTooLate(0, 0), 0);   // 283 ms: the hit of a frame 14 swing is over (log 2026-12-21 21:39:32)
    // guard eligibility
    EQ(DaCanGuard(2000, 0), 1);                  // stance idle
    EQ(DaCanGuard(4000, 0), 1);
    EQ(DaCanGuard(30002, 0), 0);                 // in hit reaction
    EQ(DaCanGuard(2064, 0), 0);                  // already blocking
    EQ(DaCanGuard(2081, 0), 0);                  // already raising
    EQ(DaCanGuard(2093, 0), 0);                  // deflecting
    EQ(DaCanGuard(4100, 1), 0);                  // mid attack
    EQ(DaIsDeflectMotion(2090), 1); EQ(DaIsDeflectMotion(2094), 1); EQ(DaIsDeflectMotion(2064), 0); EQ(DaIsRaiseMotion(2084), 1); EQ(DaIsRaiseMotion(2061), 0);
    // crash 2026-12-05 13:53: martial art 0x6309 (motion 5110) must never be answered; plain stance attacks are
    EQ(DaPlayerMoveAllowed(5110, 2000, 4999), 0); EQ(DaPlayerMoveAllowed(4100, 2000, 4999), 1); EQ(DaPlayerMoveAllowed(2100, 2000, 4999), 1); EQ(DaPlayerMoveAllowed(3100, 2000, 4999), 1);
    EQ(DaPlayerSwing(4100), 1); EQ(DaPlayerSwing(2110), 1); EQ(DaPlayerSwing(3300), 1); EQ(DaPlayerSwing(4020), 0); EQ(DaPlayerSwing(4000), 0); EQ(DaPlayerSwing(4040), 0); EQ(DaPlayerSwing(3021), 0); EQ(DaPlayerSwing(2061), 0); EQ(DaPlayerSwing(5110), 0);   // a dash or a stance idle is not an attack
    EQ(DaPlayerMoveAllowed(1076, 2000, 4999), 0); EQ(DaPlayerMoveAllowed(14000, 2000, 4999), 0);
    // native window (TDS1 diff: player raise ctrl+0xEC0 = 1.0, +0xEC4 = 19.0; TDP1 poke 0x419800003F800000 gave 5/5 real deflects)
    { float e, l; union { float f; uint32_t u; } a, b; DaWindowValues(19, &e, &l); a.f = e; b.f = l; EQ(a.u, 0x3F800000u); EQ(b.u, 0x41980000u); DaWindowValues(0, &e, &l); EQ((int)l, 1); }
    EQ(DA_WIN_ELAPSED, 0xEC0); EQ(DA_WIN_LEFT, 0xEC4);
    EQ(DaWhyName(DA_WHY_HIT)[0], 's'); EQ(DaWhyName(DA_WHY_RANGE)[0], 'o');
    // motion-checked lookup (replay 2026-12-05: player act 0x62AA = dodge motion 2020, enemy file 0x62AA = attack motion 1110)
    EQ(DaFirstHitM(0xC36664C0u, 0x6248, 4100), 14); EQ(DaFirstHitM(0xC36664C0u, 0x62AA, 2020), -1); EQ(DaFirstHitM(0xC36664C0u, 0x62AA, 1110), 24);
    EQ(DaFirstHitM(0xC36664C0u, 0x6309, 5110), 13);   // martial art IS an attack (evidence) but DaPlayerMoveAllowed refuses to answer it
    // roll
    EQ(DaRoll(49, 50), 1); EQ(DaRoll(50, 50), 0); EQ(DaRoll(0, 0), 0); EQ(DaRoll(99, 100), 1);
    printf(fails ? "deflect_ai_test: %d FAILED\n" : "deflect_ai_test: all passed\n", fails);
    return fails != 0;
}
