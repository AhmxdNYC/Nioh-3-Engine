// Fight now helpers. Included at the old sites in training_crossworld.h so the
// Training translation unit stays in the same order (section 3.5 step 2).
#if defined(N3_FN_HEAD)
static inline __attribute__((always_inline)) int FightNowNative(ArenaRow* nativeRow) {
    if (g_np.armed || FallbackMulti()) TrainStop("new native attempt");
    memset(&g_np, 0, sizeof g_np); g_np.armed = 1; g_np.row = nativeRow;
    memset(&g_fb, 0, sizeof g_fb);
    const FallbackRoster* roster = FallbackRosterFind(nativeRow->id);
    if (roster && roster->count > 1) {
        g_fb.row = roster; g_fb.native = 1;
        snprintf(g_fb.name, sizeof g_fb.name, "%s", nativeRow->name);
    }
    memset(&g_en, 0, sizeof g_en); g_en.row = nativeRow; g_en_doorMission = 0; // BR re-arms the door after this call
    g_ph_giveup = 0; g_ph_anchor_dead = 0; // a new mission may stand somewhere that does have a floor
    g_en.t0 = GetTickCount(); g_en.active = 1; g_en.route = 1;
    g_en.arenaOnly = g_arena_only_next; g_arena_only_next = 0;
    if (g_en.arenaOnly) {  // #107514: no native attempt and no roster: nothing is fought on this trip
        memset(&g_np, 0, sizeof g_np); memset(&g_fb, 0, sizeof g_fb);
        Log("FIGHTNOW %s: Train in this arena: native mission load, arena warp, no boss (no attempt, no fallback)", nativeRow->id);
        return 0;
    }
    Log("FIGHTNOW %s: native-first mission load (all mission rows; legacy route keys ignored)", nativeRow->id);
    return 0; // BossRematch owns admission, clear guard and the actual native request.
}
static inline __attribute__((always_inline)) int FightNowFellPlace(ArenaRow* r, float* b) {
    // #71861: this row has a warp target with no floor. Fight from the last spot the player stood on; keep the boss on its own floor only if it is within reach of that spot.
    float pp[4]; memcpy(pp, g_en.safe, sizeof pp);
    float sx = b[0] - pp[0], sz = b[2] - pp[2], sd = sqrtf(sx * sx + sz * sz);
    if (sd > 0.0f) pp[3] = atan2f(sx, sz) * 57.2957795f;
    int reach = g_cfg_bossdist > 0 && sd <= g_cfg_bossdist * 3.0f && fabsf(b[1] - pp[1]) < 300.0f;
    if (!reach && g_cfg_bossdist > 0) {
        float yr = pp[3] / 57.2957795f;
        b[0] = pp[0] + sinf(yr) * g_cfg_bossdist; b[1] = pp[1] + 20.0f; b[2] = pp[2] + cosf(yr) * g_cfg_bossdist;
    }
    Log("FIGHTNOW %s: floor-safe placement after a fall: player %.0f %.0f %.0f, boss %.0f %.0f %.0f (%s)", r->id, pp[0], pp[1], pp[2], b[0], b[1], b[2], reach ? "boss's own spot" : "boss brought to the player");
    g_ar_bgm = r->bgm;
    int ok = StartArena(r->chr, pp, b, pp[3] + 180.0f, r->placement);
    if (ok && g_cfg_fn_arena) TrainAttachArena(r, pp, b, pp[3] + 180.0f);
    return ok;
}
static inline __attribute__((always_inline)) int FightNowArenaAt(ArenaRow* r, const float* pp, const float* b) {
    g_ar_bgm = r->bgm;
    int ok = StartArena(r->chr, pp, b, pp[3] + 180.0f, r->placement);
    if (ok && g_cfg_fn_arena) TrainAttachArena(r, pp, b, pp[3] + 180.0f);
    return ok;
}
static int FightNowImpl(uint32_t mission);
#endif
#if defined(N3_FN_BODY)
static int FightNowPlace(ArenaRow* r);
static int NativeFieldPlace(ArenaRow* r);
static int RushSwapImpl(uint32_t bossMission, uint32_t arenaMission);
// Boss Rush arena travel: Fight now's arena warp + hold + settle (StartArenaEx), with no boss: no boss resources, no CreateDynamic, no
// arena session (no Practice, NoDeath, retry or Return gate). The arena's own native placement is deleted if its trigger makes it.
static int RushTravelPlace(ArenaRow* ra) {
    if (g_tr.active) TrainStop("Boss Rush: travel to the run's arena");
    memset(&g_fb, 0, sizeof g_fb);
    memset(&g_np, 0, sizeof g_np);
    g_ar_bgm = 0;
    Log("RUSH travel %s (%s): player to the arena start %.0f %.0f %.0f, no boss (Boss Rush)", ra->id, ra->name, ra->p[0], ra->p[1], ra->p[2]);
    return StartArenaEx(ra->chr, ra->p, ra->b, ra->p[3] + 180.0f, ra->placement, 1);
}
static int FightNowImpl(uint32_t mission) {
    WavesFightReset();
    ArenaRow* nativeRow = FindRow(mission);
    if (NativeFirst(nativeRow)) {
        return FightNowNative(nativeRow);
    }
    if (!g_native_fallback && g_cfg_enable && DrOn() && !g_xw_busy && g_xw.active && !g_xw.claimed) {  // a prewarm request is running: claim it when the boss is in that world
        ArenaRow* xr = FindRow(mission);
        if (xr && xr->world == g_xw.row->world) { g_xw.row = xr; g_xw.claimed = 1; g_xw.cancel = 0; g_xw.tClaim = GetTickCount(); Log("XWORLD %s: Fight now claimed the prewarm request (running %lu ms already)", xr->id, g_xw.tClaim - g_xw.t0); return 1; }
        if (xr) { Log("XWORLD %s: boss is in another world than the prewarm, prewarm cancelled", xr->id); DrCancel("other world picked"); return 0; }
    }
    if (!g_native_fallback && g_cfg_enable && !g_xw_busy && !g_xw.active) {
        ArenaRow* xr = FindRow(mission);
        if (xr && CurWorld() != xr->world && CurWorld() >= 0) {
            DrPublish();  // last try: the ASI loader can run Training before the engine loads DarkRealm
            if (!g_dr_p || !g_dr_p->Start || !g_dr_p->Enabled) {
                if (!g_dr_miss_logged) { g_dr_miss_logged = 1; Log("cross-world Fight now refused: DarkRealm.dll is not loaded"); }
                return 0;
            }
            if (DrOn()) {
                if (DrStart(xr, 1)) return 1;
                Log("XWORLD %s: request refused (load running / stage not ready), native load", xr->id);
                return 0;
            }
        }
    }
    {   // Boss Rush arena travel, in the arena's world now (directly, at black, or on the cross-world arrival): the player only, no boss
        ArenaRow* tr = FindRow(mission);
        const int arrive = tr ? RushTravelArrive(g_rf.travel, g_rf.travelBoss, tr->mission, CurWorld(), tr->world) : RUSH_ARRIVE_NONE;
        if (arrive != RUSH_ARRIVE_NONE) {
            const uint32_t boss = g_rf.travelBoss;
            float pp[4] = {0}; PlayerPos(pp);
            g_rf.travel = 0; g_rf.travelBoss = 0;
            RushTrace(RT_ARRIVED, "in %s's world 0x%02X, player at %.0f %.0f %.0f: %s", tr->id, tr->world, pp[0], pp[1], pp[2],
                      arrive == RUSH_ARRIVE_WITH_BOSS ? "placing the arena + first boss under this cover (one load)" : "placing the arena only");
            // 2.0.16-test2: the travel placed no boss, the first boss came 18 s later with its own loading screen + fade (a second load).
            // Now the first boss is placed here, under the travel's cover, exactly as Boss Matches' cross-world Fight now.
            if (arrive == RUSH_ARRIVE_WITH_BOSS) {
                if (RushSwapImpl(boss, tr->mission)) return 1;
                InterlockedIncrement(&g_rf.travelRefused);  // Boss Rematch: the boss did not start, one failed attempt (it summons in place next)
                RushTrace(RT_ARRIVED, "the first boss 0x%X was refused in %s's arena: arena only, Boss Rematch retries the boss in place", boss, tr->id);
            }
            return RushTravelPlace(tr);
        }
    }
    ArenaRow* r = g_cfg_enable ? FindRow(mission) : 0;
    int arenaFirst = g_cfg_fn_summon && g_cfg_fn_arena && r && !SwapGate(r);  // bridge 5338: the boss's own arena when we stand in its world
    if (g_cfg_fn_summon && !arenaFirst) { Log("FIGHTNOW mission 0x%X: no-load summon here (FightNowSummon=1, bridge 4942)", mission); return Nioh3Training_Summon(mission); }
    if (!r) return 0;
    const char* why = SwapGate(r);
    if (why) { Log("FIGHTNOW %s mission 0x%X: native load (%s)", r->id, mission, why); return 0; }
    ArenaRow sequenceRow;
    memset(&g_fb, 0, sizeof g_fb);
    if (g_native_fallback) {
        memset(&g_np, 0, sizeof g_np);
        const FallbackRoster* roster = FallbackRosterFind(r->id);
        if (roster && roster->count < 2) {
            Log("FIGHTNOW %s: multi-boss fallback refused: generated roster unresolved", r->id); return 0;
        }
        if (roster) {
            g_fb.row = roster; g_dead_at = 0; g_dead_id = 0;
            snprintf(g_fb.name, sizeof g_fb.name, "%s", r->name);
            sequenceRow = *r; sequenceRow.chr = roster->chr[0]; sequenceRow.placement = roster->placement[0]; r = &sequenceRow;
            Log("FALLBACK sequence %s: %u bosses, catalogue order, first chr %u (mission wave ordering unproven)", r->id, roster->count, r->chr);
        }
    }
    Log("FIGHTNOW %s (%s) mission 0x%X: arena swap in place (no mission load), world 0x%02X", r->id, r->name, mission, r->world);
    return FightNowPlace(r);
}
// The in-place arena swap's placement: the player at the row's start pose, the boss at its spot (pulled in to BossDistance), then the
// arena session. Fight now's same-world swap and Boss Rush's fight in the run's arena (RushSwapImpl) both place through here.
static int FightNowPlace(ArenaRow* r) {
    { const int nf = NativeFieldPlace(r); if (nf) return nf > 0; }  // human 2026-12-23 native field route (native_field.h)
    float b[3] = {r->b[0], r->b[1], r->b[2]};
    float dx = b[0] - r->p[0], dz = b[2] - r->p[2], d = sqrtf(dx * dx + dz * dz);
    if (g_native_fallback && g_en.fell && g_en.safeOk) {
        return FightNowFellPlace(r, b);
    }
    if (g_cfg_anchor && g_cfg_bossdist > 0 && d > g_cfg_bossdist && !strcmp(r->kind, "start")) {
        // bridge 4852: a 'start' row's boss is far from the mission start point, usually on another level. Pulling the boss in along the line puts it on the wrong floor or off a ledge (Okita fell 4 m below the player, Nuribotoke stood still: passive).
        // Keep the boss on its own catalogue floor and put the player BossDistance away from it, towards the start point, facing it (verified Ally: Okita and Nuribotoke attack within 10 s).
        float k = g_cfg_bossdist / d, pp[4]; pp[0] = b[0] - dx * k; pp[1] = b[1] + 50.0f; pp[2] = b[2] - dz * k;
        pp[3] = atan2f(dx, dz) * 57.2957795f;
        Log("FIGHTNOW %s: boss anchored at its own position %.0f %.0f %.0f, player placed %d units away at %.0f %.0f %.0f yaw %.1f", r->id, b[0], b[1], b[2], g_cfg_bossdist, pp[0], pp[1], pp[2], pp[3]);
        return FightNowArenaAt(r, pp, b);
    }
    if (g_cfg_bossdist > 0 && d > g_cfg_bossdist) {  // an idle boss only notices the player within ~10 m: pull it in along the same line
        float k = g_cfg_bossdist / d;
        b[0] = r->p[0] + dx * k; b[1] = r->p[1] + (b[1] - r->p[1]) * k; b[2] = r->p[2] + dz * k;
    }
    g_ar_bgm = r->bgm;
    int ok = StartArena(r->chr, r->p, b, r->p[3] + 180.0f, r->placement);
    if (ok && g_cfg_fn_arena) TrainAttachArena(r, r->p, b, r->p[3] + 180.0f);
    return ok;
}
// Boss Rush: the run's next boss in the run's arena, the same in-place arena swap as Fight now (FightNowPlace: player at the arena's
// start pose, the boss at the arena's boss spot, arena session, retry in the arena), with the boss's own character, placement and music.
// A boss Training has no single character for (a multi-boss roster) or no arena row: Training's summon where the player stands (TrainStart),
// which the Boss Rush driver used for every boss before. Called under the same fade / entry loading screen as Fight now (RushFightEntry).
static int RushSwapImpl(uint32_t bossMission, uint32_t arenaMission) {
    WavesFightReset();
    ArenaRow* rb = FindRow(bossMission);
    ArenaRow* ra = FindRow(arenaMission);
    const FallbackRoster* roster = rb ? FallbackRosterFind(rb->id) : 0;
    if (!ra || !rb || !rb->chr || roster) {
        Log("RUSH boss 0x%X in arena 0x%X: %s, Training's summon here", bossMission, arenaMission, !ra ? "no arena row" : !rb ? "no boss row" : "a multi-boss roster");
        g_rf.sessionNext = 1;  // a rush session: no retry / warp / Return gate
        const int ok = Nioh3Training_Summon(bossMission);
        g_rf.sessionNext = 0;
        return ok;
    }
    if (SwapGate(ra)) { Log("RUSH %s in %s's arena: refused (%s)", rb->id, ra->id, SwapGate(ra)); return 0; }
    memset(&g_fb, 0, sizeof g_fb);
    memset(&g_np, 0, sizeof g_np);
    static ArenaRow c;  // the arena's poses, the boss's identity
    c = *ra; c.chr = rb->chr; c.placement = rb->placement; c.bgm = rb->bgm; c.mission = rb->mission;
    snprintf(c.id, sizeof c.id, "%s", rb->id); snprintf(c.name, sizeof c.name, "%s", rb->name);
    Log("RUSH %s (%s) in %s's arena (%s): arena swap in place (no mission load), world 0x%02X; rush session (no Practice, retry, warp or gate)", rb->id, rb->name, ra->id, ra->name, ra->world);
    g_rf.sessionNext = 1;
    const int ok = FightNowPlace(&c);
    g_rf.sessionNext = 0;
    return ok;
}
#include "native_field.h"
#endif
