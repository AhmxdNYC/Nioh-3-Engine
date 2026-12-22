// boss_gauge.h - the boss HP bar game calls (no state of its own). Moved out of Training (training/training_spawn.h: FakeActorLive,
// ActorSameHandle, the bodies of GaugeForceHide / GaugeElemVis / the bridge 5479 HUD idle reset / the fake wrapper fill), so the
// Bosses tool (tools/bosses, the boss HP bar tool) and Training draw a dynamic boss's bar with the same code. Pure rules:
// boss_gauge_calc.h. RE notes: training_spawn.h comments (bridge 4768 / 4801 / 4942 / 5437 / 5479 / 12666, GitHub #23 / #94).
// Needs B, Grva / GrFn / GrRd64 / Rd64 (common/gamerva.h, common/mod_base.h), Actors (common/game_readers.h).
// Every address goes through Grva (any build): 45C84A8 HUD root, 4745348 actor manager, 300F44 element lookup, 5D1D8C element show,
// 1CEC2E0 HUD show, 1CEE8C8 row clear (no unique pattern: skipped where it is not found), 1D115D4 ShowBossGauge, 1C208BC HideBossGauge.
#pragma once
#include <stdint.h>
#include <string.h>
#include "boss_gauge_calc.h"

// The boss gauge HUD (root 45C84A8 + TrBossHudOff()), 0 = none.
static uint64_t N3BossHud(void) {
    uint64_t root = 0, hud = 0;
    if (!GrRd64(Grva(0x45C84A8), &root) || !root || !Rd64(root + TrBossHudOff(), &hud)) return 0;
    return hud;
}
// GitHub #23: is `a` still a live actor (in the actor manager's table, same handle, same +0x3B0 component)? 1 when no table is
// readable (keep the old behaviour). #154174: identity passed in (fight bar / insert bar / tool bar).
static __attribute__((noinline, unused)) int N3FakeActorLive(uint64_t a, uint32_t want_h, uint64_t want_comp) {
    uint64_t mgr = 0, bk = 0, comp = 0; int found = 0;
    if (!GrRd64(Grva(0x4745348), &mgr) || !mgr || !Rd64(mgr + 0xB98 + 8, &bk) || !bk) return 1;
    __try {
        for (int i = 0; i < 16 && !found; ++i) {
            uint64_t node = *(uint64_t*)(bk + i * 16);
            for (int guard = 0; node && guard < 4096; ++guard, node = *(uint64_t*)node) if (node - 0xE0 == a) { found = 1; break; }
        }
        if (!found) return 0;
        if (want_h && *(volatile uint32_t*)(a + 4) != want_h) return 0;  // pooled address reused by another actor
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    if (want_comp && (!Rd64(a + 0x3B0, &comp) || comp != want_comp)) return 0;
    return 1;
}
// GitHub #94: a dark-realm form is a new actor on the same handle.
static __attribute__((noinline, unused)) uint64_t N3ActorSameHandle(uint32_t h) {
    if (!h) return 0;
    uint64_t cur[1024]; int n = Actors(cur, 1024);
    for (int i = 0; i < n; ++i) {
        __try { if (cur[i] && *(uint32_t*)(cur[i] + 4) == h) return cur[i]; }
        __except (EXCEPTION_EXECUTE_HANDLER) { }
    }
    return 0;
}
// The HUD-side guard of a fake wrapper (in the HUD's own FindWrapper call): buf[0] still the same live actor -> keep; replaced on the
// same handle -> retarget (*moved = 1); gone -> buf[0] = 0 and *gone = 1 (the row loop skips a null actor; the owner hides the bar).
static __attribute__((unused)) void N3FakeWrapperGuard(uint64_t* buf, uint32_t h, uint64_t* comp, volatile long* gone, int* moved) {
    uint64_t a = buf[0];
    if (moved) *moved = 0;
    if (!a || N3FakeActorLive(a, h, *comp)) return;
    uint64_t neu = h ? N3ActorSameHandle(h) : 0, c = 0;
    if (neu && neu != a) { buf[0] = neu; if (Rd64(neu + 0x3B0, &c) && c) *comp = c; if (moved) *moved = 1; }
    else { buf[0] = 0; InterlockedExchange(gone, 1); }
}
// bridge 4768: fill a fake wrapper (64 qwords): a copy of the owner placement's wrapper (tmpl, 0 = none), live actor = a, +0xD4 = 0.
// *comp = the actor's +0x3B0 component (the #23 identity).
static __attribute__((unused)) void N3FakeWrapperFill(uint64_t* buf, uint64_t tmpl, uint64_t a, uint64_t* comp) {
    memset(buf, 0, 64 * sizeof(uint64_t));
    if (tmpl) { __try { memcpy(buf, (void*)tmpl, 64 * sizeof(uint64_t)); } __except (EXCEPTION_EXECUTE_HANDLER) { memset(buf, 0, 64 * sizeof(uint64_t)); } }
    buf[0] = a; *(uint32_t*)((uint8_t*)buf + 0xD4) = 0;
    *comp = 0; Rd64(a + 0x3B0, comp);
}
// bridge 4801: hide the gauge by hand (clear the row vector, hide the 3 rows 0xF5 and 42 details 0xF6, hide the HUD).
// 1 = done, 0 = no HUD, -1 = faulted (*code = exception). *rowClear = 0 when 1CEE8C8 is not on this build (rows / HUD still hidden).
static __attribute__((noinline, unused)) int N3GaugeForceHideHud(uint64_t* hudOut, int* rowClear, unsigned long* code) {
    uint64_t hud = N3BossHud(); *hudOut = hud; *rowClear = 1; *code = 0;
    if (!hud) return 0;
    __try {
        if (Grva(0x1CEE8C8)) ((void (*)(uint64_t))GrFn(0x1CEE8C8))(hud + 0x3C0); else *rowClear = 0;
        typedef uint64_t (*ElemFn)(uint64_t, void*, uint32_t, uint64_t);
        for (int pass = 0; pass < 2; pass++) {
            uint32_t type = pass ? 0xF6 : 0xF5, cnt = pass ? 0x2A : 3;
            for (uint32_t i = 0; i < cnt; i++) {
                uint8_t tmp[256] = {0};
                uint64_t e = ((ElemFn)GrFn(0x300F44))(hud + 0x140, tmp, type, i);
                ((void (*)(void*, uint8_t))GrFn(0x5D1D8C))(e ? (void*)e : (void*)tmp, 0);
            }
        }
        ((void (*)(uint64_t, uint8_t))GrFn(0x1CEC2E0))(hud, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) { *code = GetExceptionCode(); return -1; }
    return 1;
}
// bridge 12666: rows (0xF5 x3) / details (0xF6 x42) visible again, and the HUD. 1 = done, 0 = no HUD, -1 = faulted.
static __attribute__((noinline, unused)) int N3GaugeElemVisHud(int rows, int details, uint8_t on, unsigned long* code) {
    uint64_t hud = N3BossHud(); *code = 0;
    if (!hud) return 0;
    __try {
        typedef uint64_t (*ElemFn)(uint64_t, void*, uint32_t, uint64_t);
        for (int pass = 0; pass < 2; pass++) {
            if (!(pass ? details : rows)) continue;
            uint32_t type = pass ? 0xF6 : 0xF5, cnt = pass ? 0x2A : 3;
            for (uint32_t i = 0; i < cnt; i++) { uint8_t tmp[256] = {0}; uint64_t e = ((ElemFn)GrFn(0x300F44))(hud + 0x140, tmp, type, i); ((void (*)(void*, uint8_t))GrFn(0x5D1D8C))(e ? (void*)e : (void*)tmp, on); }
        }
        ((void (*)(uint64_t, uint8_t))GrFn(0x1CEC2E0))(hud, on);
    } __except (EXCEPTION_EXECUTE_HANDLER) { *code = GetExceptionCode(); return -1; }
    return 1;
}
// bridge 4942: the HUD hidden by a force hide is shown again before a new bar (1CEC2E0(hud, 1)). 1 = done.
static __attribute__((noinline, unused)) int N3GaugeHudShow(void) {
    uint64_t hud = N3BossHud(); if (!hud) return 0;
    __try { ((void (*)(uint64_t, uint8_t))GrFn(0x1CEC2E0))(hud, 1); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return 1;
}
// bridge 5479: BossGaugeSetup refuses while hud+0x2C (opening) or hud+0x1F is set; a force hide bypasses the native close that
// clears them. Reads both (for the log) and, with reset, clears them. 1 = HUD read.
static __attribute__((noinline, unused)) int N3GaugeIdleReset(int reset, uint32_t* s2c, uint8_t* s1f) {
    uint64_t hud = N3BossHud(); *s2c = 0; *s1f = 0;
    if (!hud) return 0;
    __try { *s2c = *(uint32_t*)(hud + 0x2C); *s1f = *(uint8_t*)(hud + 0x1F); if (reset) { *(uint32_t*)(hud + 0x2C) = 0; *(uint8_t*)(hud + 0x1F) = 0; } }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return 1;
}
// ShowBossGauge 1D115D4 (rebuilds every row) / HideBossGauge 1C208BC (a queued message: keep the wrapper valid ~3 s after it).
static __attribute__((unused)) void N3GaugeShow(uint32_t id0, uint32_t id1, uint32_t id2) { ((void (*)(uint32_t, uint32_t, uint32_t))GrFn(0x1D115D4))(id0, id1, id2); }
static __attribute__((unused)) void N3GaugeHide(uint32_t id) { ((void (*)(uint32_t, uint32_t, uint32_t))GrFn(0x1C208BC))(id, 0, 0); }
// Rows the HUD holds now (row 0x60 bytes), -1 = unreadable.
static __attribute__((noinline, unused)) long long N3GaugeRows(void) {
    uint64_t hud = N3BossHud(), r0 = 0, r1 = 0;
    if (!hud || !Rd64(hud + 0x3C0, &r0) || !Rd64(hud + 0x3C8, &r1) || !r0) return -1;
    return (long long)((r1 - r0) / 0x60);
}
