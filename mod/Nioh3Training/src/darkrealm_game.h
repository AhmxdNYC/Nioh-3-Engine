// darkrealm_game.h - human #156969/#156988 (TASK #157051): [Practice] DarkRealm = 1 keeps every live boss that HAS a Dark Realm (its own action data, AbActorRealm) in it the whole
// fight, in Training and in Boss Matches. Static RE in notes/darkrealm-enter-re.md (re/Nioh3.dump.exe, v2.02):
//   0x9BB02C SetCharacterTokoyami(chr, enable, force) = what the boss's own action event 0xEA (enter) / 0xEB (leave) calls. It builds a realm sphere
//   around the boss, network-syncs it and plays the native transition; the realm flag [mgr+0] is recomputed every frame from "player inside a sphere".
//   0x9BB014 IsCharacterTokoyami(chr) = the boss has a sphere registered.
// So the mod repeats the boss's own enter call (no byte poke, nothing per boss): when the sphere is gone (the boss's leave event, the native 360
// timer) or the player is outside it (the sphere centre stays where the boss stood), the sphere is dropped and re-added on the boss, at most once per
// DR_RETRY_MS. OFF (or the toggle going off) releases only the spheres this file added. Never touches a dead boss or a loading screen.
#pragma once
#include "darkrealm.h"
static DrState g_drk; static volatile LONG g_drk_lines; static uint64_t g_drk_seen[DR_MAX * 4]; static int g_drk_seen_next;
// Only bosses whose own action data has a Dark Realm enter event (AbActorRealm, tools/gen_actionsets.py col 5) are held in it; one line per boss.
static int DrBossHasRealm(uint64_t actor, const char* name, uint32_t chr) {
    const int r = AbActorRealm(actor);
    if (r >= 0) {
        if (DrSeenAdd(g_drk_seen, DR_MAX * 4, &g_drk_seen_next, actor)) {
            Log("DARK REALM boss=%s (chr %X): %s", name, chr, r ? "its action data has a Dark Realm enter event, kept in it while DarkRealm is on" : "no Dark Realm in its action data, left alone"); }
    }
    return r == 1;
}
static void DrFail(void) { if (InterlockedIncrement(&g_drk_lines) <= 20) Log("DARK REALM: exception in the tick (%08lX), skipped this tick", (unsigned long)GetLastError()); }
static __attribute__((noinline)) int DrIsOn(uint64_t chr) { return ((uint8_t (*)(uint64_t))(B + Grva(0x9BB014)))(chr) != 0; }
static __attribute__((noinline)) void DrSet(uint64_t chr, int on) { ((void (*)(uint64_t, uint8_t, uint8_t))(B + Grva(0x9BB02C)))(chr, (uint8_t)(on != 0), 0); }
static __attribute__((noinline)) int DrInRealm(void) {
    uint64_t mgr = 0; int in = 0;
    __try { mgr = *(volatile uint64_t*)(B + Grva(0x45BC1A8)); if (mgr) in = *(volatile uint8_t*)mgr != 0; } __except (EXCEPTION_EXECUTE_HANDLER) { in = 0; }
    return in;
}
// human 2026-12-03: 'Enter Dark Realm now' (Boss page action row). The menu sets the request, the next tick runs the boss's own enter call once
// for every live boss that has a Dark Realm and is not in it. Not tracked as ours: the realm then ends the normal way (the boss's leave event /
// the native timer) unless 'Dark Realm whole fight' is on.
static volatile LONG g_drk_now;
static void DrTick(int on) {
    const int now1 = InterlockedExchange(&g_drk_now, 0) != 0;
    if (DrIdle(&g_drk, on) && !now1) return;  // OFF and nothing of ours to release: no boss scan, no game reads
    AcdBoss l[ACD_BOSS_MAX]; int n = 0;
    __try { n = AcdCollect(l); } __except (EXCEPTION_EXECUTE_HANDLER) { n = 0; }
    const DWORD now = GetTickCount();
    const int inRealm = DrInRealm();
    DrBoss cur[DR_MAX]; int nc = 0;
    for (int i = 0; i < n && nc < DR_MAX; ++i) {
        uint64_t hc = 0, hm = 0;
        if (!l[i].actor || !ActorHp(l[i].actor, &hc, &hm) || !hm) continue;
        if (now1 && hc > 0 && DrBossHasRealm(l[i].actor, l[i].name, l[i].chr)) {
            const int was = DrIsOn(l[i].actor);
            if (!was) DrSet(l[i].actor, 1);
            Log("DARK REALM enter now (menu) boss=%s (chr %X): %s, sphere now %d", l[i].name, l[i].chr, was ? "already in it" : "boss's own enter call", DrIsOn(l[i].actor));
        }
        if (on && !DrBossHasRealm(l[i].actor, l[i].name, l[i].chr) && DrMineIdx(&g_drk, l[i].actor) < 0) continue;  // OFF still sees ours to release them
        cur[nc].actor = l[i].actor; cur[nc].alive = hc > 0; cur[nc].sphere = cur[nc].alive ? DrIsOn(l[i].actor) : 0; ++nc;
    }
    DrAction act[DR_MAX]; const int na = DrPlan(&g_drk, on, inRealm, cur, nc, now, act);
    for (int k = 0; k < na; ++k) {
        const uint64_t a = act[k].actor; const char* name = "?"; uint32_t chr = 0;
        for (int i = 0; i < n; ++i) if (l[i].actor == a) { name = l[i].name; chr = l[i].chr; }
        if (act[k].op == DR_OP_RECENTER) DrSet(a, 0);
        DrSet(a, act[k].op != DR_OP_RELEASE);
        if (InterlockedIncrement(&g_drk_lines) <= 400)
            Log("DARK REALM %s boss=%s (chr %X) sphere now %d, realm flag was %d (DarkRealm %d)", act[k].op == DR_OP_ENTER ? "enter" : act[k].op == DR_OP_RECENTER ? "re-centre" : "release",
                name, chr, DrIsOn(a), inRealm, on);
    }
}
// Boss Rematch menu (Training boss page row, human #156988 'train with a boss who has it available'): 1 = a live boss has a Dark Realm in its
// action data, 0 = live bosses are bound and none has one, -1 = no live boss or not bound yet. Reads autobind state only (no game memory).
// human 2026-12-03: menu 'Enter Dark Realm now'. Returns Nioh3Training_BossHasRealm's answer; 1 = requested (runs on the next game tick).
N3T_API int Nioh3Training_BossHasRealm(void);
N3T_API int Nioh3Training_DarkRealmEnterNow(void) {
    const int r = Nioh3Training_BossHasRealm();
    if (r == 1) InterlockedExchange(&g_drk_now, 1);
    Log("DARK REALM: menu Enter now -> %d (%s)", r, r == 1 ? "requested" : r == 0 ? "no live boss has a Dark Realm" : "no live boss");
    return r;
}
N3T_API int Nioh3Training_BossHasRealm(void) {
    AcdBoss l[ACD_BOSS_MAX]; int n = 0, res = -1;
    __try { n = AcdCollect(l); } __except (EXCEPTION_EXECUTE_HANDLER) { n = 0; }
    for (int i = 0; i < n; ++i) { const int r = AbActorRealm(l[i].actor); if (r == 1) return 1; if (r == 0) res = 0; }
    return res;
}
