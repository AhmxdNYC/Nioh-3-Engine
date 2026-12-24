// native_field.h - human 2026-12-23 native field-boss routes for the Boss tab's open-field rows.
// Boss Rematch [Rematch] NativeBossRoutes = 1 calls Nioh3Training_SetNativeFieldNext(1) right before Nioh3Training_FightNowChr for a
// 'field' row. The trip then lands the player at the row's start pose near the boss's own open-field placement WITHOUT spawning a boss
// and WITHOUT deleting the game's own placement (StartArenaEx noBoss 2). The game's own encounter (dormant shadow, proximity trigger,
// entrance, boss bar, BGM) runs exactly as when you walk there. Only when the game has no live boss at that placement
// [ArenaSwap] NativeFieldWaitMs (default 10000) after control is released (beaten field boss, or not created by its script yet) does the
// trip fall back to the mod's arena spawn (FightNowPlace, as with NativeBossRoutes = 0). Writes no flag, no save byte, no boss stat.
// Included from training_fightnow.h (N3_FN_BODY), after FightNowPlace.
#pragma once
#include "native_field_calc.h"

static int g_nfr_next;  // consumed by the next FightNowPlace of a 'field' row
static DWORD g_nfr_nextAt;  // a stale request (the trip never placed) expires after 120 s
static struct { int armed; ArenaRow* row; uint32_t placement, chr; int world; DWORD tArm, tRel, wait, lastLog; } g_nfr;
N3T_API void Nioh3Training_SetNativeFieldNext(int on) { g_nfr_next = on != 0; g_nfr_nextAt = GetTickCount(); }
// The game's own placement wrapper for (placement, chr) is live in `world` (the same identity check as ArenaNativeDuplicateOf, read only).
static uint64_t NativeFieldLive(uint32_t placement, uint32_t chr, int world) {
    if (!placement || CurWorld() != world) return 0;
    uint64_t w = FindWrapper(placement), actor = 0, rec = 0;
    if (!w || !Rd64(w, &actor) || !actor || actor == PlayerChar() || InSp(actor) ||
        !Rd64(w + 0x18, &rec) || !rec || *(uint32_t*)rec != placement || *(uint32_t*)(rec + 4) != chr) return 0;
    uint64_t cur[1024]; int n = Actors(cur, 1024);
    for (int i = 0; i < n; ++i) if (cur[i] == actor) return actor;
    return 0;
}
// FightNowPlace hook: 1 = this placement is the native field route (player only, no boss), 0 = the normal arena swap.
static int NativeFieldPlace(ArenaRow* r) {
    const int want = g_nfr_next && GetTickCount() - g_nfr_nextAt < 120000 && !g_rf.sessionNext; g_nfr_next = 0;  // never a Boss Rush placement
    if (!NativeFieldWanted(want, r->kind, r->placement, r->chr, g_native_fallback)) { g_nfr.armed = 0; return 0; }
    char ini[MAX_PATH]; TrIniPath(ini);
    const int wait = GetPrivateProfileIntA("ArenaSwap", "NativeFieldWaitMs", 10000, ini);
    memset(&g_nfr, 0, sizeof g_nfr);
    g_nfr.row = r; g_nfr.placement = r->placement; g_nfr.chr = r->chr; g_nfr.world = r->world; g_nfr.tArm = GetTickCount();
    g_nfr.wait = NativeFieldWaitClamp(wait);
    g_ar_bgm = 0;
    Log("NATIVEFIELD %s (%s): player to %.0f %.0f %.0f near the game's own placement %u chr %u at %.0f %.0f %.0f, no mod boss; "
        "fallback spawn if the game has no live boss there %lu ms after control (NativeFieldWaitMs)", r->id, r->name, r->p[0], r->p[1], r->p[2],
        r->placement, r->chr, r->b[0], r->b[1], r->b[2], (unsigned long)g_nfr.wait);
    const int ok = StartArenaEx(r->chr, r->p, r->b, r->p[3] + 180.0f, r->placement, 2);
    g_nfr.armed = ok;
    return ok ? 1 : -1;
}
// Pump (ArenaTick, every frame): native boss there -> done; none after the wait -> the mod's arena spawn at the same spot.
static void NativeFieldTick(void) {
    if (!g_nfr.armed) return;
    const DWORD now = GetTickCount();
    const int w = CurWorld();
    if (w < 0) return;  // loading
    const int released = g_ar.released && g_ar.noBoss == 2 && g_ar.placement == g_nfr.placement;
    if (released && !g_nfr.tRel) g_nfr.tRel = now;
    const uint64_t actor = NativeFieldLive(g_nfr.placement, g_nfr.chr, g_nfr.world);
    const int step = NativeFieldStep(w == g_nfr.world, actor != 0, g_nfr.tRel != 0, g_nfr.tRel ? now - g_nfr.tRel : 0, now - g_nfr.tArm, g_nfr.wait);
    if (step == NF_WAIT) {
        if (now - g_nfr.lastLog >= 2000) { g_nfr.lastLog = now; Log("NATIVEFIELD %s: waiting for the game's own boss (released %d, +%lu ms)", g_nfr.row->id, g_nfr.tRel != 0, now - g_nfr.tArm); }
        return;
    }
    g_nfr.armed = 0;
    if (step == NF_NATIVE) {
        Log("NATIVEFIELD %s: the game's own %s is at its spot (placement %u, actor %p): native encounter, the mod spawns nothing", g_nfr.row->id, g_nfr.row->name, g_nfr.placement, (void*)actor);
        return;
    }
    if (step == NF_LEFT) { Log("NATIVEFIELD %s: you left world 0x%02X before the boss showed; nothing spawned", g_nfr.row->id, g_nfr.world); return; }
    if (step == NF_STUCK) { Log("NATIVEFIELD %s: the trip never released control in 60 s; nothing spawned", g_nfr.row->id); return; }
    Log("NATIVEFIELD %s: no live native boss at placement %u %lu ms after control (beaten on this save, or its script has not made it): "
        "fallback = the mod's arena spawn at the same spot", g_nfr.row->id, g_nfr.placement, now - g_nfr.tRel);
    FightNowPlace(g_nfr.row);
}
