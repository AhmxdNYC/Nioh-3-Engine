#include "../shared/n3modules.h"  // N3ModA/W: module .dll first, then the layout-1 root .asi (TASK #197037)
// #106631 (pc/1 #101326, R3513: pause > Return from Mission in the Training FALLBACK fight opened the stock 'abandon the mission' box, not our
// Return / Fight again page): EnterTick's 'one in-mission arena fallback' runs FightNowImpl with g_native_fallback, which clears g_np, so
// NativePhaseMatches() was 0 and every Proceed hook let the end-mission action through. The fallback is still the same Boss Match mission trip
// (entry confirmed, warped, fellBack, same mission and world as the row), so it owns Proceed exactly like the native boss. No per-boss data.
static int NativeFallbackOwns(void) {
    uint32_t mission = 0, mode = 0; uint8_t journey = 0;
    return g_en.confirmed && g_en.fellBack && g_en.row && MsRead(&mission, &journey, &mode) &&
        mission == g_en.row->mission && CurWorld() == g_en.row->world;
}
// Native Proceed is owned without a dynamic actor or synthetic Return gadget.
// #107683: a 'Train in this arena' trip (route 6) has no native phase and no fallback, but is the same Boss Match trip: pause >
// Return from Mission opens our Return page, not the stock abandon box. Only in that row's mission and world.
static int NativeArenaOnlyOwns(void) {
    uint32_t mission = 0, mode = 0; uint8_t journey = 0;
    return g_en.confirmed && g_en.arenaOnly && g_en.route == 6 && g_en.row && MsRead(&mission, &journey, &mode) &&
        mission == g_en.row->mission && CurWorld() == g_en.row->world;
}
static uint32_t TrNativeGateMission(void) {
    const uint8_t* st = GameState();
    if (!st || st[2] || g_rh.active || g_rh.want || !g_en.warped || !(NativePhaseMatches() || NativeFallbackOwns() || NativeArenaOnlyOwns())) return 0;
    return g_en.row->mission;
}
// The Return object itself (the game's clear gadget in the arena, its place and floor, the button at it, the game's own "This will end the mission" boxes)
// is the Trips tool's since 2.0.28 (tools/trips/trips_gate.h, trips_gate_box.h). Training holds it while one of its sessions is in an arena, says
// when it may appear (GateTick) and owns the page: menu/tr_pages.h uReturn. The settings stay in Training's ini ([Return] ReturnGate*), written into the
// tool through trips_access.h.
static int GateBossAlive(void) { int f = Nioh3Training_ReturnInfo(); return !(f & 2) && !(f & 4); }
N3T_API int Nioh3Training_GetIdleHold(void);  // idle_hold.h (included further down)
static volatile LONG g_gate_again;  // 'Fight again' on the Return page (tr_pages_bridge.h)
// The pads come from the Input tool (common/input_link.h: raw, so the menu's mask does not hide them from us).
#include "../common/pad_poll.h"
#include "../common/tmtm.h"
#include "../common/input_link.h"
static int GateMenuOpen(void) {
    int (*mo)(void) = N3Ef()->menu_open;  // menustate service
    return mo ? mo() : 0;
}
// 'Fight again' from the gate page: queued, the pump runs TrainRetry (same boss, round reset, player back to the round-1 spot). 1 = queued, 0 = no session.
// bridge 12666: Training menu (Boss Rematch UI) -> game thread. op 1 summon into slot A/B (replaces that slot's boss), 2 despawn all, 3 despawn one slot.
static volatile LONG g_rq_op, g_rq_slot; static volatile uint32_t g_rq_mission, g_rq_chr;
#define N3_SLOT_ALIVE_HERE
#include "../common/slot_read.h"
#undef N3_SLOT_ALIVE_HERE
// user #14309: slot 0..N3T_SLOTS-1 (Boss A, B, C ...); -1 = the first free letter ('Summon another boss'). A taken slot is replaced.
N3T_API int Nioh3Training_SummonSlot(int slot, uint32_t mission) {
    if (TrDlcBlockMission(mission)) { Log("MENU summon slot mission 0x%X refused (%s)", mission, N3BlockWhy(TrDlcBlockMission(mission))); return 0; }
    if (slot == -1) slot = SlotFree();
    if (slot < 0 || slot >= N3T_SLOTS || !mission || g_rq_op || g_sp.active) return 0;
    if (g_slot_native[slot] && SlotAlive(slot)) return 0;
    if (!SlotAlive(slot) && SpLive() >= MAXSP) { Log("MENU summon slot %c refused: %d spawned actors tracked (remove all summoned bosses first)", 'A' + slot, SpLive()); return 0; }
    g_rq_slot = slot; g_rq_mission = mission; g_rq_chr = 0; InterlockedExchange(&g_rq_op, 1); return 1;
}
// user #22984: summon a roster boss (character id from Nioh3Training_RosterEntry) as the given letter, -1 = the first free one
N3T_API int Nioh3Training_SummonSlotChr(int slot, uint32_t chr) {
    if (TrDlcBlockChr(chr)) { Log("MENU summon slot chr %u refused (%s)", chr, N3BlockWhy(TrDlcBlockChr(chr))); return 0; }
    if (slot == -1) slot = SlotFree();
    if (slot < 0 || slot >= N3T_SLOTS || !chr || g_rq_op || g_sp.active) return 0;
    if (g_slot_native[slot] && SlotAlive(slot)) return 0;
    if (!SlotAlive(slot) && SpLive() >= MAXSP) { Log("MENU summon slot %c refused: %d spawned actors tracked (remove all summoned bosses first)", 'A' + slot, SpLive()); return 0; }
    g_rq_slot = slot; g_rq_mission = 0; g_rq_chr = chr; InterlockedExchange(&g_rq_op, 1); return 1;
}
N3T_API int Nioh3Training_TrainHere(uint32_t mission) {
    if (!mission) return 0;
    if (TrDlcBlockMission(mission)) { Log("TRAINHERE mission 0x%X: refused (%s)", mission, N3BlockWhy(TrDlcBlockMission(mission))); return 0; }
    if (g_rq_op || g_sp.active) return 0;
    g_rq_mission = mission; InterlockedExchange(&g_rq_op, 4); return 1;
}  // user #13223
N3T_API void Nioh3Training_SetPracticeNext(int on) { g_practice_next = on != 0; }  // user #13223: 1 = the next session (arena Fight now) is a Practice session
N3T_API int Nioh3Training_DespawnAll(void) { if (g_rq_op) return 0; InterlockedExchange(&g_rq_op, 2); return 1; }
N3T_API int Nioh3Training_SlotCount(void) { return N3T_SLOTS; }  // user #14309: how many boss letters the menu may offer
N3T_API int Nioh3Training_DespawnSlot(int slot) { if (slot < 0 || slot >= N3T_SLOTS || g_slot_native[slot] || g_rq_op) return 0; g_rq_slot = slot; InterlockedExchange(&g_rq_op, 3); return 1; }
N3T_API uint32_t Nioh3Training_SlotChr(int slot) { return SlotAlive(slot) ? g_slot_chr[slot] : 0; }  // 0 = empty
static void SlotDespawn(int s, int deferDead) { if (s < 0 || s >= N3T_SLOTS || g_slot_native[s]) return; for (int i = 0; i < g_nsp; ++i) if (g_sp_actor[i] && g_sp_actor[i] == g_slot_act[s]) { Despawn2(i, deferDead); break; } g_slot_act[s] = 0; g_slot_chr[s] = 0; g_slot_ih[s] = 0; g_sph[s].phase = 0; }
// human #121923 (live 23:03: 'Despawn all' removed the Practice boss, the menu kept reopening on the Practice page): removing the session's
// last boss by the user (Despawn all / the last slot's Remove) ends the Training session. g_tr.active stayed 1, so SessionMode kept
// reporting Practice / Boss Match to EngineFix's #13529 current-mode page and the Return gate. Any boss (no row ids); a pending summon or a
// native boss still alive keeps the session.
static int AnySlotAlive(void);
// regression #122030: the session boss gets a slot only when one is free at spawn (WatchTick). With all 4 slots taken by earlier summons
// it has none, so Remove on the last slot boss must not end a session whose own boss (last spawn, body not gone) is still in the world.
static int SessionBossAlive(void) {
    if (!g_tr.active || g_tr.bodyGone || g_nsp <= 0 || !g_sp_actor[g_nsp - 1]) return 0;
    uint64_t cur[1024]; const int n = Actors(cur, 1024);
    for (int i = 0; i < n; ++i) if (cur[i] == g_sp_actor[g_nsp - 1]) return 1;
    return 0;
}
// Every summon starts the game's boss mode (SummonFinish -> BossModeBegin: fog, no map travel). Outside a Training session nothing ended it when the
// player removed the boss, except the slow 'boss gone' watch in BossTick, which gives up without ending it when the boss went away before its first
// look. So end it here once no summoned boss is left. Never during a native Boss Match attempt (g_np.armed): that boss mode is the game's own fight.
static void SumBossModeEndIfEmpty(const char* why) {
    if (!g_bm.active || g_sp.active || g_np.armed || AnySlotAlive() || SpLive() > 0) return;
    BgmStop(why); BossModeEnd(why); g_bm.active = 0; FakeGaugeHide(why);
    Log("BBM ended (%s): no summoned boss left", why);
}
static void TrainStopIfNoBoss(const char* why) {
    if (g_tr.active && !g_sp.active && !AnySlotAlive() && !SessionBossAlive()) TrainStop(why);
}
int TrPagesStuckArena(void);  // menu/tr_pages_bridge.h
static void TpHostArenaEnd(const char* why);
static void EndStuckArena(void) {
    if (!TrPagesStuckArena()) return;
    TpHostArenaEnd("new Training pick");  // trips_fill.h: what Leave arena ends, without the trip back
}
static void RqTick(void) {
    LONG op = InterlockedExchange(&g_rq_op, 0); if (!op) return;
    int s = (int)g_rq_slot;
    if (op == 1) {
        if (s < 0 || s >= N3T_SLOTS || (g_slot_native[s] && SlotAlive(s))) return;
        if (GameState() && GameState()[2]) { Log("MENU summon slot %c: a load is running, refused", 'A' + s); return; }
        SlotDespawn(s, 0);  // replaced at once: the new summon may need the old actor gone
        char tok[32]; const char* t = SummonTok(g_rq_mission);  // user #22984: the row's own id (R04DF, D084F ...) / a roster character
        if (g_rq_chr) snprintf(tok, sizeof tok, "%u", g_rq_chr); else if (t) snprintf(tok, sizeof tok, "%s", t); else snprintf(tok, sizeof tok, "R%04X", g_rq_mission);
        g_sp_slot_next = s; int ok = SummonStart(tok, 400.0f + 150.0f * (float)(s % 5));  // #14309: letters spread 4 / 5.5 / 7 / 8.5 / 10 m
        if (!ok) g_sp_slot_next = -1;  // refused: the letter must not stick to the next summon (the session boss would take it)
        Log("MENU summon slot %c %s -> %d", 'A' + s, tok, ok);
    } else if (op == 2) { DespawnAll("menu"); for (int k = 0; k < N3T_SLOTS; ++k) { if (g_slot_native[k]) continue; g_slot_native[k] = 0; g_slot_act[k] = 0; g_slot_chr[k] = 0; g_slot_ih[k] = 0; g_sph[k].phase = 0; } SumNoDeathRelease("despawn all"); TrainStopIfNoBoss("despawn all"); SumBossModeEndIfEmpty("despawn all"); }
    else if (op == 3) { const int had = SlotAlive(s); SlotDespawn(s, 1); Log("MENU despawn slot %c", 'A' + s); if (had) { TrainStopIfNoBoss("last boss removed"); SumBossModeEndIfEmpty("last boss removed"); } }
    else if (op == 4) {  // user #13223: Practice > Training here (no load, no teleport: boss summoned where the player stands, Idle stance, retry in place)
        if (GameState() && GameState()[2]) { Log("MENU training here: a load is running, refused"); return; }
        EndStuckArena();
        g_practice_next = 1; int ok = Nioh3Training_Summon(g_rq_mission); if (!ok) g_practice_next = 0;
        Log("MENU training here mission 0x%X -> %d", g_rq_mission, ok);
    } else if (op == 5) EndStuckArena();
}
// user #13197: player NoDeath switched on by a summon (SummonNoDeath 1) must not outlive the summoned bosses: off on despawn-all, when the last
// summoned boss is dead or gone, and on session stop (TrainStop). Kept while a Training session runs with PlayerNoDeath 1 (that session owns it).
// crash 2026-10-18 (notes/crash-20261018.md): a killed summon was never despawned; the shrine rest reload freed it and MvBossChr walked the stale
// g_sp_actor entry (AV at +E15E). Game thread (pump): on every load start and every ~500 ms drop each tracked actor that is no longer in the actor
// table, exactly as Despawn's 'already gone' branch does (SlotForget + null), so no hook ever dereferences a freed actor.
static void SpPruneTick(void) {
    static int wasLoad; static DWORD tLast;
    const int load = GameState() && GameState()[2];
    const DWORD now = GetTickCount();
    const int edge = load && !wasLoad; wasLoad = load;
    if (!edge && now - tLast < 500) return;
    tLast = now;
    if (g_nsp <= 0) return;
    int any = 0; for (int i = 0; i < g_nsp; ++i) if (g_sp_actor[i]) { any = 1; break; }
    if (!any) return;
    static uint64_t cur[1024]; const int n = Actors(cur, 1024);
    if (n <= 0 && !load) return;  // table unreadable outside a load: keep tracking (Despawn re-checks anyway)
    for (int i = 0; i < g_nsp; ++i) {
        const uint64_t a = g_sp_actor[i]; if (!a) continue;
        int found = 0; for (int k = 0; k < n; ++k) if (cur[k] == a) { found = 1; break; }
        if (found) continue;
        // GitHub #94: Nuribotoke's dark-realm form is a new actor on the same owner
        // handle (actor+4). A load still forgets the pointer. Outside a load, keep
        // the slot on that handle instead of dropping the summon.
        if (!edge && !load && g_sp_handle[i]) {
            uint64_t neu = 0; uint32_t nchr = 0;
            for (int k = 0; k < n && !neu; ++k) {
                uint64_t c = cur[k]; uint32_t nh = 0; int tracked = 0;
                if (!c || c == PlayerChar()) continue;
                for (int j = 0; j < g_nsp; ++j) if (g_sp_actor[j] == c) tracked = 1;
                if (tracked) continue;
                __try { nh = *(uint32_t*)(c + 4); } __except (EXCEPTION_EXECUTE_HANDLER) { nh = 0; }
                if (nh != g_sp_handle[i]) continue;
                neu = c;
                uint64_t w = FindWrapper(nh), rec = 0;
                __try {
                    if (w && Rd64(w + 0x18, &rec) && rec && *(uint32_t*)rec == nh) nchr = *(uint32_t*)(rec + 4);
                } __except (EXCEPTION_EXECUTE_HANDLER) { nchr = 0; }
            }
            if (neu) {
                Log("PRUNE #%d %p: handle %08X is now actor %p chr %u -> %u (form kept)", i, (void*)a, g_sp_handle[i], (void*)neu, g_sp_chr[i], nchr ? nchr : g_sp_chr[i]);
                g_sp_actor[i] = neu;
                if (nchr && nchr != g_sp_chr[i]) g_sp_chr[i] = nchr;
                for (int s = 0; s < N3T_SLOTS; ++s) if (g_slot_act[s] == a) {
                    g_slot_act[s] = neu; if (nchr) g_slot_chr[s] = g_sp_chr[i];
                    if (g_sph[s].a == a) g_sph[s].a = neu;
                }
                if (g_mon.a == a) g_mon.a = neu;
                if (g_aw.a == a) g_aw.a = neu;
                if (g_newActor == a) g_newActor = neu;
                if (g_bm.actor == a) g_bm.actor = neu;
                if (g_gg.actor == a) g_gg.actor = neu;
                if (g_fwbuf[0] == a) { uint64_t comp = 0; g_fwbuf[0] = neu; if (Rd64(neu + 0x3B0, &comp) && comp) g_fw_comp = comp; }
                if (g_b2.buf[0] == a) { uint64_t comp = 0; g_b2.buf[0] = neu; if (Rd64(neu + 0x3B0, &comp) && comp) g_b2.comp = comp; }  // #154174
                continue;
            }
        }
        Log("PRUNE #%d %p: not in actor table any more (%s), forgotten", i, (void*)a, edge ? "load started" : load ? "loading" : "periodic");
        SlotForget(a); g_sp_actor[i] = 0; g_sp_handle[i] = 0;
        if (g_mon.a == a) g_mon.a = 0;
        if (g_aw.a == a) g_aw.a = 0;
        if (g_newActor == a) g_newActor = 0;
    }
}
static void SumNoDeathRelease(const char* why) {
    if (!g_sum_nodeath) return;
    g_sum_nodeath = 0;
    if (g_tr.active && TrNoDeath()) { Log("SUMNODEATH (%s): Training session keeps player NoDeath (PlayerNoDeath / SessionNoDeath 1)", why); return; }
    if (g_tr_nodeath_now) PlayerSetNoDeath(0);
    Log("SUMNODEATH (%s): player NoDeath off", why);
}
static void SumNoDeathTick(void) {  // game thread (pump)
    if (!g_sum_nodeath || g_sp.active || g_watch) return;
    if (GameState() && GameState()[2]) return;  // never call SetNoDeath during a load
    if (!PlayerChar()) return;
    for (int i = 0; i < g_nsp; ++i) {
        uint64_t a = g_sp_actor[i]; if (!a) continue;
        int dead = 0; uint64_t c = 1, m = 0;
        if (!ActorDeadNow(a, &dead, &c, &m) && !dead) return;  // a summoned boss is still alive
    }
    SumNoDeathRelease(g_nsp ? "every summoned boss is dead" : "no summoned boss left");
}
static int AnySlotAlive(void) { for (int s = 0; s < N3T_SLOTS; ++s) if (SlotAlive(s)) return 1; return 0; }
N3T_API int Nioh3Training_SessionActive(void) { return (g_tr.active ? 1 : 0) | (AnySlotAlive() ? 2 : 0); }  // user #13197: menu 'Practice tools' root row
// user #13262: mode of the running session for the Return gate page. 0 = no session, 1 = Boss Rematch Fight now, 2 = Training (Practice: Training here / arena)
N3T_API int Nioh3Training_SessionMode(void) { return g_tr.active ? (g_tr.practice ? 2 : 1) : NativeSlotsActive() ? 1 : 0; }
// user #13164: game thread (pump). Holds a freshly summoned slot boss passive for g_sph[s].ms, then gives its AI back (only if we switched it off).
static __attribute__((noinline)) void SphTick(void) {
    DWORD now = GetTickCount();
    for (int s = 0; s < N3T_SLOTS; ++s) {
        // user #14309: 'Boss X: Stand still' on a boss that was fighting (or whose repeat stopped): hold its AI again (not the session boss
        // still owned by the Idle hold, which SetSlotStance routes to Nioh3Training_SetIdleHold)
        if (InterlockedExchange(&g_slot_rehold[s], 0) && !g_sph[s].phase && !g_slot_ih[s] && SlotAlive(s) && !g_slot_fight[s]) {
            int dead = 0; uint64_t hc = 0, hm = 0;
            if (!(ActorDeadNow(g_slot_act[s], &dead, &hc, &hm) && dead)) {
                memset(&g_sph[s], 0, sizeof g_sph[0]); g_sph[s].a = g_slot_act[s]; g_sph[s].t0 = now; g_sph[s].ms = SPH_TRAINING; g_sph[s].phase = 1; g_sph[s].sess = g_tr.active;
                Log("SUMPASSIVE slot %c actor %p: Stand still again (menu / timer), AI held", 'A' + s, (void*)g_slot_act[s]);
            }
        }
        if (!g_sph[s].phase) continue;
        uint64_t a = g_sph[s].a;
        if (!a || g_slot_act[s] != a || !SlotAlive(s)) { Log("SUMPASSIVE slot %c: boss gone / replaced, hold ends", 'A' + s); g_sph[s].phase = 0; continue; }
        { int dead = 0; uint64_t hc = 0, hm = 0; if (ActorDeadNow(a, &dead, &hc, &hm) && dead) { g_sph[s].phase = 0; continue; } }
        // #14304 / #14309 per boss; #14462: a repeat no longer releases the hold (slot_hold.h), the repeat plays with the AI held
        const char* rel = SphReleaseWhy(g_sph[s].ms, now - g_sph[s].t0, g_sph[s].sess, g_tr.active, g_slot_fight[s] != 0);
        if (rel) {
            g_sph[s].chase = 0;
            if (g_sph[s].nOff && BhAiOn(a) == 0) { __try { ((void (*)(uint64_t))GrFn(0x66982C))(a); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("SUMPASSIVE: 66982C faulted"); } }
            Log("SUMPASSIVE slot %c actor %p: AI on +%lu ms (%s, passive %d ms, held %d times)", 'A' + s, (void*)a, now - g_sph[s].t0, rel, g_sph[s].ms, g_sph[s].nOff);
            g_sph[s].phase = 0; continue;
        }
        if (now - g_sph[s].tRe < 100) continue;
        const int act = SphAiAction(g_sph[s].ms == SPH_TRAINING && g_sph[s].chase, BhAiOn(a));  // #14462: AI on only for the aggro walk-up
        if (act == 1) {
            g_sph[s].tRe = now;
            __try { ((void (*)(uint64_t))GrFn(0x66982C))(a); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("SUMPASSIVE: 66982C faulted, hold ends"); g_sph[s].phase = 0; continue; }
            Log("SUMPASSIVE slot %c actor %p: AI on for the aggro walk-up (locomotion only, held again in range)", 'A' + s, (void*)a);
        } else if (act == 0) {
            g_sph[s].tRe = now;
            __try { ((void (*)(uint64_t))GrFn(0x668D74))(a); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("SUMPASSIVE: 668D74 faulted, hold ends"); g_sph[s].phase = 0; continue; }
            if (++g_sph[s].nOff <= 10) Log("SUMPASSIVE slot %c actor %p: AI off (#%d, +%lu ms)", 'A' + s, (void*)a, g_sph[s].nOff, now - g_sph[s].t0);
        }
    }
}
// user #13164: Summon Boss menu slider. Clamped 0..60000 ms, applies to the next summon, persist 1 = saved as [Summon] SummonPassiveMs.
N3T_API int Nioh3Training_GetSummonPassive(void) { return g_cfg_sum_passive; }
N3T_API int Nioh3Training_SetSummonPassive(int ms, int persist) {
    if (ms < 0) ms = 0; if (ms > SUM_PASSIVE_MAX) ms = SUM_PASSIVE_MAX;
    g_cfg_sum_passive = ms;
    Log("API summon passive %d ms%s", ms, persist ? " (saved to ini)" : "");
    if (persist) SUMMON_SAVE1("SummonPassiveMs", g_cfg_sum_passive);
    return ms;
}
// ---- the Return object, every tick: who has it now, and whether it may appear
#define TR_GATE "Training"
static int GateBusy(void) { return g_tr.tRespawn || g_sp.active || g_vf.respawnAt || g_tr.beaten || (g_ar.active && !g_ar.spawned); }
static int GateIdle(void) { return !GateBossAlive() && !GateBusy() && !(g_tr.tWin && g_cfg_tr_win > 0); }
static void GateHold(uint32_t flags, uint32_t mission) {
    N3GateReq r; memset(&r, 0, sizeof r);
    r.size = sizeof r; r.flags = flags; r.mission = mission; snprintf(r.owner, sizeof r.owner, TR_GATE); snprintf(r.page, sizeof r.page, "page.Training");
    if (flags & N3GATE_F_AT) { memcpy(r.at, g_tr.pp, 3 * sizeof(float)); memcpy(r.from, g_tr.bp, 3 * sizeof(float)); }
    TripsGateHold(&r);
}
static void GateTick(void) {
    static int held;
    if (!p_osdMask) p_osdMask = N3Ef()->mask_buttons;  // the menu & overlay tool came later than Training's worker (the entry cover uses it)
    if (g_en.confirmed) {  // a native mission trip of Training's, fallback fights too: no object, the end of that mission opens the page
        const uint32_t m = g_cfg_gate && g_tp_gate->block ? TrNativeGateMission() : 0;
        if (m) { GateHold(N3GATE_F_MISSION | (g_tp_gate->script ? 0 : N3GATE_F_KEEP_SCRIPT), m); held = 1; } else if (held) { held = 0; TripsGateDrop(TR_GATE); }
        return;
    }
    if (InterlockedExchange(&g_gate_again, 0) && g_tr.active && !g_rh.active) { Log("GATE: Fight again (Return page)"); TrainRetry("gate: fight again"); }
    if (!g_cfg_gate || !g_tr.active || g_rf.session) {  // a Boss Rush fight has no Return object (the run moves on or ends)
        if (held) { held = 0; TripsGateDrop(TR_GATE); }
        return;
    }
    const DWORD now = GetTickCount();
    // #7138: idle = no boss, no respawn pending, and never before the round-1 arena boss exists: a boss spawned right after the gadget stays passive.
    // Never while a boss or another enemy is there (the user, 12-24): the tool looks for itself (trips_gate_foe.h), this says what we know.
    const int alive = GateBossAlive(), rushOver = g_rf.over != 0;
    const int idle = GateIdle();
    held = 1;
    GateHold(N3GATE_F_OBJECT | (g_tr.hasStart ? N3GATE_F_AT : 0) | (rushOver || idle ? N3GATE_F_PLACE : 0) | (rushOver ? N3GATE_F_CLOSE : 0) | (alive ? N3GATE_F_FIGHT : 0) |
             (g_gate_maskUntil && (LONG)(g_gate_maskUntil - now) > 0 ? N3GATE_F_PUT_BACK : 0), 0);
}
// ---- what the tool asks Training (trips_host_abi.h version 9)
// The game's own mission return, called by the page's row, the pause menu or the game: Training's native fight ends with its mission.
static int TpHostMissionExit(void) {
    if (!g_en.confirmed) return 0;
    Log("ENTER native exit: mission=0x%X route=%d; clean Training session and pass through MissionRequestReturn", g_en.row ? g_en.row->mission : 0, g_en.route);
    g_en.active = 0; g_en.confirmed = 0; g_en.route = 0;
    g_sp.active = 0; g_vf.active = 0; g_vf.respawnAt = 0;
    if (g_tr.active) TrainStop("native mission exit");
    else FightFinish(PlayerDeadNow() ? FL_LOSS : FL_QUIT);
    TripsGateDrop(TR_GATE);
    g_gate_again = 0; g_rh.want = 0; g_home.valid = 0;
    if (p_osdMask) p_osdMask(0, 0);
    return 1;
}
// over: set at the clear's and the defeat's end (training_rush_flow.h). A run that ended another way (from the menu, a failed summon) has neither: then as soon
// as nothing fights any more, as Training's own object appears
static int TpHostEndReady(void) { return g_tr.active && !g_rf.session && (g_rf.over || GateIdle()); }
static int TpHostGateSpot(float* at, float* from) {
    if (!g_tr.active || !g_tr.hasStart) return 0;
    memcpy(at, g_tr.pp, 3 * sizeof(float)); memcpy(from, g_tr.bp, 3 * sizeof(float));
    return 1;
}
