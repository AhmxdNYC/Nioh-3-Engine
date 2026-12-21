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
static int FightNowImpl(uint32_t mission);
#endif
#if defined(N3_FN_BODY)
// C1 slice 2: RushTravelPlace and RushSwapImpl (Boss Rush's arena travel and in-place swap) moved to the Trips tool (tools/trips/trips_rush.h).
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
            DrPublish();  // last try: the ASI loader can run Training before the engine loads the Trips tool
            if (!g_dr_p || !g_dr_p->Start || !g_dr_p->Enabled) {
                if (!g_dr_miss_logged) { g_dr_miss_logged = 1; Log("cross-world Fight now refused: the Trips tool (Nioh3Trips.dll, its cross-world path) is not loaded"); }
                return 0;
            }
            if (DrOn()) {
                if (DrStart(xr, 1)) return 1;
                Log("XWORLD %s: request refused (load running / stage not ready), native load", xr->id);
                return 0;
            }
        }
    }
    { const int a = TpTravelArrival(mission); if (a >= 0) return a; }  // Boss Rush arena travel landing here: the Trips tool (trips_rush.h TpTravelArrival)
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
#endif
