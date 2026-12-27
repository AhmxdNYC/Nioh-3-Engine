// trips_keepgear.h - the arena trip state other mods wait on (Core ctx key N3CTX_TRIP_KEEPGEAR, shared/abi/trips_abi.h) and the sandbox
// style switch. MOVED from Training (training_entry_cover.h g_kg / Nioh3Training_KeepGear / SandboxStyleTick, training_pump.h
// TrTripCtxTick, training_pipes.h FightNowEntry's start): the tool is the key's only writer, for every trip whoever asked for it, so gear
// protection (trips_guard.h) and Extra Weapons' wait work with Training off. Who starts a trip here:
//   Training's Fight now entry (view KeepGearBegin), the tool's own travel entry and Boss Rush fight (trips_svc.h, trips_rush.h), the
//   tool's own native request, and a user's own native mission request (service trip_began: Boss Matches; from the shrine = N3TRIP_F_SHRINE).
#pragma once
#include "trips_keepgear_calc.h"
static void GdTick(int trip);        // trips_guard.h
static void GdBegin(void);
static const Nioh3CoreApi* g_core;  // set by Nioh3Mod_Init (trips_svc.h)
static int KgBusy(void);            // trips_svc.h
static int GdReserved(void);        // trips_guard.h
static int RnGear(void);            // trips_run_game.h: KG_RUN_*
static void SvReturned(int moved);  // trips_saves.h
static void TcEnd(const char* why); // trips_clear.h
static KgState g_kg;                // under g_kg_mx: Boss Rush starts its native request on its own thread
static SRWLOCK g_kg_mx = SRWLOCK_INIT;  // held for plain copies only (nothing inside can raise or log)
static int g_kg_level = -1;         // the value last published
static KgState KgGet(void) { AcquireSRWLockShared(&g_kg_mx); const KgState s = g_kg; ReleaseSRWLockShared(&g_kg_mx); return s; }
static int KgLoading(void) { const uint8_t* gs = GameState(); return !gs || gs[2]; }
// the player is in a mission of their own now (a real lesson, a real mission): the trip's rules no longer apply
static int KgAway(const KgState* s) {
    uint32_t mis = 0, mode = 0; uint8_t jr = 0;
    if (!s->cur.mission) return 0;
    const int ok = MsRead(&mis, &jr, &mode), loading = KgLoading(), busy = KgBusy();
    if (loading && (!s->cur.sawLoad || (!busy && !s->cur.leftLoad))) {  // a load the tick may not see
        AcquireSRWLockExclusive(&g_kg_mx);
        if (g_kg.cur.mission == s->cur.mission && g_kg.cur.t == s->cur.t) { g_kg.cur.sawLoad = 1; if (!busy) g_kg.cur.leftLoad = 1; }
        ReleaseSRWLockExclusive(&g_kg_mx);
    }
    return KgForeign(&s->cur, loading, busy, ok, mis);
}
static int KgLevelOf(const KgState* s) {
    if (KgAway(s)) return 0;
    if (s->cur.mission && s->cur.world < 0 && KgStripsWorld(CurWorld(), as_kg_worlds)) return 2;  // no table row: the world the script runs in
    return KgLevel(s, as_kg_worlds, as_kg_known);
}
static int KeepGearLevel(void) { const KgState s = KgGet(); return KgLevelOf(&s); }
static int KeepGearTripOn(void) { const KgState s = KgGet(); return s.cur.mission && !s.cur.shrine && !KgAway(&s); }
static int g_kg_run, g_kg_away;     // KgSays' run and away, as last looked at
static void KgPublish(void) {
    const int v = KgSays(KeepGearLevel(), g_kg_run, g_kg_away);
    if (v == g_kg_level || !NIOH3_CORE_HAS_V4(g_core) || !g_core->ctx_set) return;
    g_kg_level = v;
    g_core->ctx_set(N3CTX_TRIP_KEEPGEAR, v);
}
static int KgRowWorld(uint32_t mission) {  // the table as it is now: a trip start never waits for the table load
    if (mission == TP_BOSS) { const ArenaRow* t = FindRow(TP_BOSS); return t ? t->world : -1; }
    for (int i = 0; i < g_nrows; ++i) if (g_rows[i].mission == mission && g_rows[i].id[0] != 'S') return g_rows[i].world;
    return -1;
}
// world <= 0: the arena table's; native = the arena's own mission is being loaded, else the player is placed there in place
static void KeepGearBeginAt(uint32_t mission, int world, int shrine, int native) {
    if (!mission) return;
    uint32_t from = 0, mode = 0; uint8_t jr = 0;
    const int known = MsRead(&from, &jr, &mode), strips = KgStripsWorld(CurWorld(), as_kg_worlds), w = world > 0 ? world : KgRowWorld(mission);
    AcquireSRWLockExclusive(&g_kg_mx);
    KgBegin(&g_kg, mission, w, GetTickCount(), shrine); KgFrom(&g_kg, native, known, from, strips);
    ReleaseSRWLockExclusive(&g_kg_mx);
    KgPublish();
    if (KeepGearLevel()) GdBegin();
    Log("KEEPGEAR trip 0x%X world 0x%02X%s (level %d): %s", mission, g_kg.cur.world & 0xFF, shrine ? " from its shrine" : "", KeepGearLevel(),
        KeepGearLevel() ? "script item/gear changes are skipped until Return" : "the plain mission, nothing is skipped");
}
static void KeepGearBegin(uint32_t mission, int world) { KeepGearBeginAt(mission, world, 0, 0); }
static void KeepGearRefused(void) {
    if (!g_kg.cur.mission) return;
    Log("KEEPGEAR trip 0x%X refused: %s", g_kg.cur.mission, g_kg.prev.mission ? "still on the trip before it" : "no trip");
    AcquireSRWLockExclusive(&g_kg_mx); KgRefused(&g_kg); ReleaseSRWLockExclusive(&g_kg_mx);
    KgPublish();
}
static void KeepGearEnd(const char* why) {
    if (g_kg.cur.mission) Log("KEEPGEAR trip 0x%X ended (%s)", g_kg.cur.mission, why);
    AcquireSRWLockExclusive(&g_kg_mx); KgEnd(&g_kg); ReleaseSRWLockExclusive(&g_kg_mx);
    KgPublish();
}
// Return is over (trips_return.h). moved = the player really is back where they were. Not moved in an arena that takes gear (or one nobody
// knows yet): the protection stays until the tick sees the player leave; anywhere else the trip is over, as before.
static void KeepGearReturned(int moved, const char* why) {
    const KgState s = KgGet();
    if (!moved && s.cur.mission && (KgLevel(&s, as_kg_worlds, as_kg_known) >= 2 || s.cur.stripped || s.cur.world < 0 || KgStripsWorld(CurWorld(), as_kg_worlds))) {
        Log("KEEPGEAR trip 0x%X goes on: Return did not move the player (%s); items and gear stay protected until the arena is left", s.cur.mission, why); return;
    }
    KeepGearEnd(moved ? "returned" : why);
    SvReturned(moved);
    if (moved) TcEnd("back where the trip began");  // also when that is the same mission: it is the player's own again
}
// Human #95193: in a sandbox (dojo) trip the player lost the Samurai/Ninja style switch. The style seal is the byte the script
// native Player::SetSealStyleChange (23AB934) writes: GetPlayer(0) [+0x3B0] [+8] +0xA6C (1 = sealed). Generic: any trip into a
// world whose scripts change the player's kit (level 2) keeps the switch open; normal boss missions are not touched.
static void SandboxStyleTick(void) {
    static uint32_t loggedTrip; static int forced;
    if (!g_kg.cur.arrived || KeepGearLevel() != 2) { forced = 0; return; }
    uint64_t ch = PlayerChar(), comp = 0, st = 0;
    if (!ch || !Rd64(ch + 0x3B0, &comp) || !comp || !Rd64(comp + 8, &st) || !st) return;
    uint8_t seal = 0;
    __try { seal = *(volatile uint8_t*)(st + 0xA6C); } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
    if (loggedTrip != g_kg.cur.mission) { loggedTrip = g_kg.cur.mission; Log("SANDBOX trip 0x%X: style seal byte %u on arrival", loggedTrip, seal); }
    if (!seal) return;
    __try { *(volatile uint8_t*)(st + 0xA6C) = 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
    if (forced++ < 3) Log("SANDBOX trip 0x%X: style switch was sealed by the mission script; unsealed (your normal controls)", g_kg.cur.mission);
}
static void KeepGearTick(void) {  // 4 times a second, Training attached or not
    static DWORD last;
    // every frame: a run's kit comes right after the player's own things went, and nobody may take the one for the other
    const int run = RnGear(), away = GdReserved() == 1;
    if (run != g_kg_run || away != g_kg_away) {
        g_kg_run = run; g_kg_away = away; KgPublish();
        Log("KEEPGEAR: the player's own things: %s", away ? "put away by the game" : run == KG_RUN_HOLD ? "nobody changes them now (a run)" : run == KG_RUN_OWN ? "his, in a run" : "his");
    }
    const DWORD now = GetTickCount();
    if (now - last < 250) return;
    last = now;
    if (g_kg.cur.mission) {
        uint32_t mis = 0, mode = 0; uint8_t jr = 0;
        KgIn in = {now, KgLoading() ? -1 : CurWorld(), KgBusy(), 0, 0, StageState() == 5, !PlayerChar()};
        in.missionOk = MsRead(&mis, &jr, &mode); in.mission = mis;
        AcquireSRWLockExclusive(&g_kg_mx);
        const uint32_t mission = g_kg.cur.mission;
        if (mission && g_kg.cur.world < 0) g_kg.cur.world = KgRowWorld(mission);  // started before the table was loaded
        const int ev = KgStep(&g_kg, &in);
        ReleaseSRWLockExclusive(&g_kg_mx);
        switch (ev) {
        case KG_ARRIVED: Log("KEEPGEAR trip 0x%X: arrived in world 0x%02X (level %d)", mission, in.world, KeepGearLevel()); break;
        case KG_LEFT_WORLD: Log("KEEPGEAR trip 0x%X ended: left the arena (player in world 0x%02X)", mission, in.world); break;
        case KG_NEVER_ARRIVED: Log("KEEPGEAR trip 0x%X ended: never arrived (player in world 0x%02X)", mission, in.world); break;
        case KG_LEFT_MISSION: Log("KEEPGEAR trip 0x%X ended: its mission is over (now 0x%X)", mission, mis); break;
        case KG_TITLE: Log("KEEPGEAR trip 0x%X ended: title screen", mission); break;
        default: break;
        }
    }
    KgPublish();  // also when the game-data scan finished meanwhile (level 1 -> 2)
    GdTick(KeepGearLevel() != 0);
    SandboxStyleTick();
}
