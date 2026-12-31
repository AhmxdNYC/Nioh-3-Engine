static void SetFlag(uint32_t id, uint8_t val) {
    uint64_t mm = 0; GrRd64(Grva(0x47514D0), &mm);
    ((void (*)(uint64_t, uint32_t, uint8_t, uint8_t))GrFn(0x70275C))(mm, id, val, 0);
    Log("FLAG SetMissionFlag(%u, %u) called (mgr %p)", id, val, (void*)mm);
}
// ---- gadget door/fog control (bridge 4718). Gadget::SetDoorControl{Normal=0,AbsoluteClose=3,AbsoluteOpen=4,...} (VM wrappers 60C7E4 / 60A45C / A52C0C, same template): build a message {vtbl 38F5468, placement id +8, mode +0x10}
// with 60C924(out, &id, &mode) -> shared pair, post it to the placement registry [c0+0x48] with 60BE48(reg, &pair), then release the pair. The registry routes it to the gadget with that placement id (no live actor wrapper needed on our side).
static int DoorCtl(uint32_t id, uint32_t mode) {
    uint64_t cm = CharMgr(), c0 = 0; if (!cm || !Rd64(cm, &c0) || !c0) { Log("DOOR: no character manager"); return 0; }
    uint64_t reg = 0; Rd64(c0 + 0x48, &reg); if (!reg) { Log("DOOR: no registry"); return 0; }
    uint64_t out[2] = {0, 0}; uint32_t m = mode;
    uint64_t* r = ((uint64_t* (*)(uint64_t*, uint32_t*, uint32_t*))GrFn(0x60C924))(out, &id, &m);
    uint64_t tmp[2] = {r[0], r[1]}; r[0] = r[1] = 0;
    ((void (*)(uint64_t, uint64_t*))GrFn(0x60BE48))(reg, tmp);
    uint64_t obj = tmp[1];
    if (obj && InterlockedDecrement((volatile LONG*)(obj + 8)) == 0) {
        void** vt = *(void***)obj; ((void (*)(uint64_t))vt[0])(obj);
        if (InterlockedDecrement((volatile LONG*)(obj + 0xC)) == 0) ((void (*)(uint64_t))vt[1])(obj);
    }
    Log("DOOR SetDoorControl(%u, mode %u) posted to registry %p", id, mode, (void*)reg);
    return 1;
}
// The arena place state and engine (g_ar, XArenaClear, OwnerActivateOne, ArenaNativeDuplicateOf, ArenaLoadEnd, ArenaTick, StartArenaEx)
// moved to the Arena Trip tool (mod/tools/trips/trips_place.h, Nioh3Trips.dll, batch C). Training reaches them through trips_access.h.
static int AreaObjPending(int* blocking, int* pending); static const uint8_t* GameState(void);
// user #9133: with CoverReleaseMs 0 the player had control 0.5 s after the click but the screen stayed black ~30-40 s (pc 19:54/19:57: black ends exactly when
// the mission sequencer leaves its load states, seq 15 -> 16/17, 19:55:30.2 / 19:57:47.2), and the boss (spawned at +0.3 s) attacked in the black.
// [ArenaSwap] BossGraceAfterCoverMs (default 1500, -1 = off): every arena-swap boss spawns with its AI off (668D74) and gets it back (66982C) only
// BossGraceAfterCoverMs after the screen is really visible = GAMESTATE[2] 0, mission seq state not 1..15 (the native load cover) and our fade overlay clear.
// BossHoldMaxMs (default 60000) caps the hold.
static int g_cfg_bossgrace = 1500, g_cfg_bosshold_max = 60000;
static void FadeWant(int on, const char* why);
static void EntryLs(int on, const char* why);
static void EntryCoverEnd(const char* why);
static void EntryCoverFight(void);
static int EntryCoverProtect(void);
static void BhStart(uint32_t handle);
static inline __attribute__((always_inline)) void ArenaSpawn(float* b, const uint32_t owner, const DWORD now, const DWORD dt) {
    SnapTake();
    uint32_t r = CreateBoss(g_ar.chr, b, g_ar.byaw, owner, "ARENA");
    g_watch = r != 0; g_watch_id = r; g_watch_t0 = now; g_ar.spawned = 1; g_ar.tSpawn = now;
    g_watch_chr = g_ar.chr; g_watch_slot = -1; g_watch_session = r && g_tr.active;  // ally #89: arena boss = Boss A (WatchTick); g_watch_chr was stale here
    Log("ARENA +%lu ms CreateDynamic(%u owner %u) at %.0f %.0f %.0f yaw %.1f -> 0x%X", dt, g_ar.chr, owner, b[0], b[1], b[2], g_ar.byaw, r);
    { float pp[4] = {0}; PlayerPos(pp); const float dx = b[0] - pp[0], dy = b[1] - pp[1], dz = b[2] - pp[2];
      RushTrace(RT_SPAWNED, "boss chr %u -> 0x%X at %.0f %.0f %.0f yaw %.1f, player at %.0f %.0f %.0f, distance %.1f m", g_ar.chr, r, b[0], b[1], b[2], g_ar.byaw, pp[0], pp[1], pp[2], sqrtf(dx * dx + dy * dy + dz * dz) / 100.0f); }
    if (r && g_autogauge) FakeGaugeRequest(r, owner);
    if (r && g_cfg_bossmode) BossModeBegin(r, g_cfg_notify);
    if (r && g_cfg_bgm && g_ar_bgm) BgmStart(g_ar_bgm);
    if (r) BhStart(r);  // #9133 boss AI held until the screen is visible + BossGraceAfterCoverMs
}

static int g_cfg_enable = 1, g_cfg_preload = 1, g_cfg_preload_max = 3, g_cfg_ambient = 0;

// ---- arena table (Nioh3Training_arenas.tsv, tools/gen_arena_table.py): mission, start, world, char, placement, player x y z yaw, boss x y z, kind, id, name
#include "../shared/abi/darkrealm_abi.h"  // ArenaRow. cells: optional 16th tsv column (comma list) = CrossWorldCellSkip whitelist
// #72056: generated identity roster for native door fights and timeout fallback.
#include "../common/fallback_rosters_gen.h"
#include "native_entry_boxes_gen.h"
#include "native_entry_sequences_gen.h"
#include "native_no_boss_mode_gen.h"
static struct { const FallbackRoster* row; unsigned index; int ended, complete, native; uint32_t handle, killed, owned, seen, woke, hpSeen, struck, barAsked; uint8_t barTries[FALLBACK_ROSTER_MAX], barBusy[FALLBACK_ROSTER_MAX]; DWORD nextAt, barAskAt[FALLBACK_ROSTER_MAX], zeroAt[FALLBACK_ROSTER_MAX]; uint64_t hp0[FALLBACK_ROSTER_MAX]; int pose; float pp[4], bp[3], face; char name[64]; } g_fb;
// Native script phases share a single attempt even when the spawn roster is ambiguous.
static struct { const ArenaRow* row; int armed, started, active, ended, logOpen, releasing; DWORD pendingAt; uint32_t killedAtArm; } g_np;
static void NativePhaseEvent(int phase) {
    if (!g_np.armed || g_np.ended) return;
    if (phase == 1) {
        g_np.started = g_np.active = 1; g_np.pendingAt = 0; g_np.killedAtArm = g_fb.killed;
        if (g_fb.native) g_fb.nextAt = 0; // a new script phase owns the next member
    } else if (phase == 2) {
        g_np.active = 0;
        if (!g_np.pendingAt) g_np.pendingAt = GetTickCount() + 8000;
    }
}
static int FallbackMulti(void) { return g_fb.row && g_fb.row->count > 1; }
static void FallbackTracked(uint32_t handle, uint32_t chr) {
    if (FallbackMulti() && !g_fb.ended && chr == g_fb.row->chr[g_fb.index]) g_fb.handle = handle;
}
static int RosterDefeat(unsigned i, DWORD now) {
    if (!FallbackMulti() || g_fb.ended || i >= g_fb.row->count || (g_fb.killed & (1u << i))) return 0;
    g_fb.killed |= 1u << i;
    g_fb.complete = g_fb.killed == ((1u << g_fb.row->count) - 1u);
    // 2 s, not the 8 s win grace in pendingAt. The next script phase was measured at 1.3 s.
    // Logged multi-boss gaps never had a native member inside the old 8 s. HP 0 still waits its own 4.5 s first.
    g_fb.nextAt = now + 2000;
    Log("ROSTER %s: confirmed chr %u defeated, mask %X/%X%s", g_fb.row->id,
        g_fb.row->chr[i], g_fb.killed, (1u << g_fb.row->count) - 1u, g_fb.complete ? " FINAL" : "; wait for native phase");
    return 1;
}
static int RosterNextIndex(void) {
    for (unsigned i = 0; FallbackMulti() && i < g_fb.row->count; ++i)
        if (!(g_fb.killed & (1u << i))) return (int)i;
    return -1;
}
static int FallbackDedupe(void) {
    if (!FallbackMulti()) return ArenaNativeDuplicate();
    // Reuse all existing world/record/player/tracked/live checks, for this roster only.
    uint32_t placement = g_ar.placement, chr = g_ar.chr; int duplicate = 0;
    for (unsigned i = 0; i < g_fb.row->count; ++i) {
        if (g_fb.native && !(g_fb.owned & (1u << i))) continue; // preserve script-owned future phases
        g_ar.placement = g_fb.row->placement[i]; g_ar.chr = g_fb.row->chr[i];
        duplicate |= ArenaNativeDuplicate();
    }
    g_ar.placement = placement; g_ar.chr = chr;
    return duplicate;
}
// The arena table (g_rows, LoadTable, AsAddRow, FindRowChr) moved to the Arena Trip tool (tools/trips/trips_table.h, batch C);
// Training reads it through trips_access.h. The summon-only roster (g_sum, AddSummonRow) and the Fight now pick (g_pick, FindRow) stay here.
#define MAXROWS N3_ARENA_MAXROWS
// user #22984: kind 'summon' rows (tools/gen_summon_rows.py) = summon-only bosses with no arena data, kept apart from g_rows so the Fight now /
// world / preload scans never see them. mission != 0: a catalogue row (menu token R<mission>); mission 0: the per-boss roster (id S<chr>).
static struct { uint32_t mission, chr; char id[16], name[64]; } g_sum[MAXROWS]; static int g_nsum, g_nroster;
#define AS_LOG(...) Log(__VA_ARGS__)
#include "../common/arena/arena_scan.h"
#include "../common/arena_tsv.h"
static void AddSummonRow(uint32_t mission, uint32_t chr, const char* id, const char* name) {
    // Cache + automatic scan may describe the same roster entry. Deliberate A/B
    // summons remain independent; this deduplicates menu data only.
    for (int i = 0; i < g_nsum; ++i) if (g_sum[i].mission == mission && g_sum[i].chr == chr) return;
    if (!chr || g_nsum >= MAXROWS) return;
    g_sum[g_nsum].mission = mission; g_sum[g_nsum].chr = chr;
    snprintf(g_sum[g_nsum].id, sizeof g_sum[0].id, "%s", id);
    snprintf(g_sum[g_nsum].name, sizeof g_sum[0].name, "%s", name);
    ++g_nsum; g_nroster += !mission;
}
// #23451: S<chr> rows (a further boss of a mission, or an open-field boss) share their mission id with the mission's own row (or are a region
// mission no add-on ever requests), so a mission lookup only sees R/D rows; an S row is reached by its character through Nioh3Training_FightNowChr,
// which pins it in g_pick for the Fight now that follows (FindRow then returns it for its mission until the next external Fight now).
static ArenaRow* g_pick;
static int FightNowEntry(uint32_t mission);
static ArenaRow* FindRow(uint32_t mission) {
    if (g_pick && g_pick->mission == mission) return g_pick;
    for (int i = 0; i < g_nrows; ++i) if (g_rows[i].mission == mission && g_rows[i].id[0] != 'S') return &g_rows[i];
    return 0;
}
// user #22984: summon token of a catalogue mission: the arena row's id, else a summon-only row's id (the menu built 'R%X', which missed
// zero-padded ids like R04DF and every D-route row). 0 = this mission cannot be summoned.
static const char* SummonTok(uint32_t mission) {
    ArenaRow* r = mission ? FindRow(mission) : 0; if (r) return r->id;
    for (int i = 0; mission && i < g_nsum; ++i) if (g_sum[i].mission == mission) return g_sum[i].id;
    return 0;
}
// CurWorld and GameState live in common/game_readers.h (gap 2).

// ---- bridge 4942: no-load training session. 'train <R-id|charId> [dist]' summons the boss next to the player in whatever map is loaded (any world: only the
// boss's character resources are loaded, no mission/stage load), keeps the player alive (native Character::SetNoDeath replica on the player's wrapper), and resets the round
// without a load: player beaten (HP at the floor) or 'retry' -> despawn the boss, Player::RecoverFull replica, summon the same boss again (resources stay loaded = instant).
// Boss killed -> victory end state; RespawnOnWinMs > 0 respawns it after that many ms. 'trainstop' ends the session (NoDeath off, boss removed).
// user #14147 (died in a Practice arena with [Summon] PlayerNoDeath 0 in the installed ini: HP 0 = the game's own death -> shrine load, the session
// retry came too late). [Summon] SessionNoDeath 1 (default) = every Training / Boss Match session (g_tr: Practice, Fight now arena, 'train')
// keeps player NoDeath on whatever PlayerNoDeath says, and TrainTick re-applies it when it is off or the player character changed (load);
// a defeat is then always the in-place round reset. 0 = PlayerNoDeath alone decides (old behaviour). Menu summons stay on SummonNoDeath.
static int g_cfg_session_nodeath = 1; static uint64_t g_nd_char; static DWORD g_nd_try;
// user #14150 'Player can't die' ([Summon] PlayerCantDie, default 1, menu toggle Nioh3Training_SetPlayerCantDie): 1 = in a session the player's HP at
// the floor is healed in place (fight goes on); 0 = HP at the floor counts as a death: instant in-arena respawn (the existing round reset: full HP,
// round-1 spot, boss respawned, stance / repeat / aggro kept). Either way native NoDeath stays on (SessionNoDeath), so the game's own death
// flow (game over -> shrine load) never runs inside Training / Boss Match.
static int g_cfg_cantdie = 1; static DWORD g_cd_t; static int g_cfg_beat_ms = 0, g_ph_wfail; static volatile LONG g_ph_logs;  // #14267: [Summon] BeatenRespawnMs (0..5000, was a fixed 2000)
static int g_cfg_tr_dist = 300, g_cfg_tr_win = 0, g_cfg_tr_nodeath = 1, g_cfg_fn_summon = 1, g_cfg_fn_arena = 1, g_cfg_body_fade = 1, g_cfg_body_delay = 25000;
// #6774: native kill = the boss death animation plays out in full. The kill-time fade (DeathBlowRequired=0) was f30 (0.5 s) and hid the death animation:
// KillFadeFrames (default 120 = 2 s at 60 fps) still starts at the kill but lets the collapse be seen while the body fades. Delete waits for the fade end.
static int g_cfg_kill_fade_frames = 120;
// user #8827 (play 16:09, KiBreakNoFinisher kill): 'the boss disappeared mid cutscene' - KillFadeNow started the 2 s fade at the kill itself, so the body was
// gone while its death animation was still playing. Every kill path (NOFIN HP-0 window, CutsceneOnKill, BossLoot, DeathBlowRequired=0, HP-0 fallback) now waits
// KillFadeDelayMs (default 5000, capped by BodyFadeDelayMs; 0 = old 'at once') after the kill before the fade starts; delete 6 s after the fade as before.
static int g_cfg_kill_fade_delay = 5000;
// #9543 (user play on 72cfe63c): after the HP-0 window kill the body faded 5 s later (window, then KillFadeDelayMs 5000 stacked on top) - too slow vs the
// mission / the earlier kifade build. A kill issued by the KiBreakNoFinisher HP-0 window path uses [Summon] KiBreakHp0FadeDelayMs (default 1000) instead.
static int g_cfg_nofin_fade = 1000; static volatile uint64_t g_nf_killact; static volatile DWORD g_nf_killt;
static DWORD FadeDeleteMs(void) { DWORD f = (DWORD)(g_cfg_kill_fade_frames > 30 ? g_cfg_kill_fade_frames : 30) * 1000 / 60 + 1000; return f > 6000 ? f : 6000; }
static void KillFadeNow(uint64_t a) {
    // #6746: DeathBlowRequired=0 -> start the body fade at the kill too (not BodyFadeDelayMs after the 4.5 s "HP 0 stable" win detection). Same fade + 6 s delete as below.
    // #7234: every confirmed kill (CutsceneOnKill / finisher / BossLoot / HP-0 fallback too), so the boss always dies + fades like in the mission; the
    // KillFadeFrames (2 s) fade lets the death animation be seen. BodyFadeDelayMs is only the fallback for kills we never saw.
    if (a && g_cfg_body_fade && g_tr.active && !g_tr.tFade && !g_tr.bodyGone && g_nsp > 0 && g_sp_actor[g_nsp - 1] == a) {
        int hp0 = a == g_nf_killact && GetTickCount() - g_nf_killt < 15000;
        int d = hp0 ? g_cfg_nofin_fade : g_cfg_kill_fade_delay; if (d > g_cfg_body_delay) d = g_cfg_body_delay; if (d < 0) d = 0;
        if (d > 0) { if (!g_tr.tFadeAt) { g_tr.tFadeAt = GetTickCount() + (DWORD)d; if (!g_tr.tFadeAt) g_tr.tFadeAt = 1; g_tr.fadeAct = a;
                Log("TRAIN round %d: kill confirmed, body fade in %d ms (death animation plays first; %s, DeathBlowRequired %d CutsceneOnKill %d KiBreakNoFinisher %d)", g_tr.round, d, hp0 ? "HP-0 window kill: KiBreakHp0FadeDelayMs" : "KillFadeDelayMs", g_cfg_deathblow, g_cfg_cutscene, g_cfg_nofin); }
            return; }
        Log("TRAIN round %d: fading out the dead boss body at once (kill confirmed, DeathBlowRequired %d CutsceneOnKill %d)", g_tr.round, g_cfg_deathblow, g_cfg_cutscene);
        if (FadeOutActor(g_nsp - 1, (float)(g_cfg_kill_fade_frames > 0 ? g_cfg_kill_fade_frames : 30))) g_tr.tFade = GetTickCount();
    }
}
// GH #108 / #44: the menu's 'Despawn all bosses' on a boss that died ~2 s earlier crashed the game ~70 ms after the native delete 2BF7E8
// (Nioh3.exe+0xFA65D, a condition check reading a cleared component of the dying actor). The Training round never deletes a dead boss at once: it
// fades the body and deletes it FadeDeleteMs later. Menu / command despawns of a dead (HP 0) boss now do the same; a live boss is still deleted at once.
// The entry is dropped if the actor left the table or its handle changed (load, reuse); the menu slot is freed immediately.
static struct { uint64_t a; uint32_t h0, h1; DWORD due; } g_dd[16];
static int DespawnDeadDefer(int idx) {
    uint64_t a = g_sp_actor[idx], hc = 1, hm = 0; int k;
    if (!ActorHp(a, &hc, &hm) || !hm || hc) return 0;  // alive or unreadable: delete at once as before
    for (k = 0; k < 16 && g_dd[k].a; ++k) {}
    if (k == 16) return 0;
    int faded = FadeOutActor(idx, 30.0f);
    g_dd[k].h0 = *(uint32_t*)a; g_dd[k].h1 = *(uint32_t*)(a + 4); g_dd[k].due = GetTickCount() + FadeDeleteMs(); g_dd[k].a = a;
    Log("DESPAWN #%d %p: boss is dead (HP 0/%llu), %s; native delete in %lu ms (GH #108)", idx, (void*)a, hm, faded ? "fading out" : "no fade", FadeDeleteMs());
    SlotForget(a); g_sp_actor[idx] = 0;
    return 1;
}
static void DeadDelTick(void) {
    const DWORD now = GetTickCount();
    for (int k = 0; k < 16; ++k) {
        if (!g_dd[k].a || (int)(now - g_dd[k].due) < 0) continue;
        if (GameState() && GameState()[2]) { g_dd[k].due = now + 1000; continue; }  // never delete during a load
        uint64_t a = g_dd[k].a; g_dd[k].a = 0;
        if (!ActorInTable(a) || *(uint32_t*)a != g_dd[k].h0 || *(uint32_t*)(a + 4) != g_dd[k].h1) { Log("DESPAWN deferred %p: already gone, nothing to delete", (void*)a); continue; }
        ActorDelete(a);
        Log("DESPAWN deferred %p: queued for removal (dead boss, GH #108)", (void*)a);
    }
}
static void KillFadeDue(void) {  // TrainTick: start the delayed kill fade (same body only; a retry / new round clears tFadeAt)
    if (!g_tr.tFadeAt || (int)(GetTickCount() - g_tr.tFadeAt) < 0) return;
    g_tr.tFadeAt = 0;
    if (!g_cfg_body_fade || g_tr.tFade || g_tr.bodyGone || g_nsp <= 0 || g_sp_actor[g_nsp - 1] != g_tr.fadeAct) { Log("TRAIN round %d: delayed body fade dropped (body gone / replaced)", g_tr.round); return; }
    Log("TRAIN round %d: fading out the dead boss body (fade delay after the kill elapsed; KillFadeDelayMs %d, KiBreakHp0FadeDelayMs %d)", g_tr.round, g_cfg_kill_fade_delay, g_cfg_nofin_fade);
    if (FadeOutActor(g_nsp - 1, (float)(g_cfg_kill_fade_frames > 0 ? g_cfg_kill_fade_frames : 30))) g_tr.tFade = GetTickCount(); else { g_tr.bodyGone = 1; Despawn(g_nsp - 1); }
}
static uint64_t PlayerWrapper(void) {  // registry row whose live actor is the player
    uint64_t cm = CharMgr(), c0 = 0, me = PlayerChar(); if (!cm || !Rd64(cm, &c0) || !c0 || !me) return 0;
    uint64_t* reg = *(uint64_t**)(c0 + 0x48); uint64_t arr = reg[0], cnt = reg[1];
    for (uint64_t i = 0; i < cnt; ++i) { uint64_t w = *(uint64_t*)(arr + i * 16 + 8), live = 0; if (w && Rd64(w, &live) && live == me) return w; }
    return 0;
}
static int PlayerSetNoDeath(int on) {  // Character::SetNoDeath (VM 239711C): msg = 2386460(&out, &flag), 66BBF4(wrapper, &msg), release
    uint64_t w = PlayerWrapper(); if (!w) { Log("TRAIN NoDeath %d: no player wrapper in the registry", on); return 0; }
    uint8_t flag = on ? 1 : 0; uint64_t out[2] = {0, 0};
    ((uint64_t* (*)(uint64_t*, uint8_t*))GrFn(0x2386460))(out, &flag);
    uint64_t tmp[2] = {out[0], out[1]}; out[0] = out[1] = 0;
    ((void (*)(uint64_t, uint64_t*))GrFn(0x66BBF4))(w, tmp);
    uint64_t obj = tmp[1];
    if (obj && InterlockedDecrement((volatile LONG*)(obj + 8)) == 0) {
        void** vt = *(void***)obj; ((void (*)(uint64_t))vt[0])(obj);
        if (InterlockedDecrement((volatile LONG*)(obj + 0xC)) == 0) ((void (*)(uint64_t))vt[1])(obj);
    }
    g_tr.nodeath = g_tr_nodeath_now = on; g_nd_char = on ? PlayerChar() : 0; Log("TRAIN player NoDeath %d (wrapper %p)", on, (void*)w); return 1;
}
#include "player/death_mode.h"
static int TrNoDeath(void) { return DmNoDeath(g_cfg_tr_nodeath, g_cfg_session_nodeath, g_cfg_normal_death, g_rf.session); }  // user #14147
#include "player/player_hp.h"  // user #14267: Infinite health decision (PhDecide)
// human 2026-12-18 Can't die everywhere (player_hp.h PhEffMode / PhCantDieKeyOk). Online state from the game's own check 85930
// (mov rax,[rip+x]; test rax,rax; jz; cmp dword [rax+34h],1; sete al; ret), same as extra_weapons_game.h EwOnline (1 or 2 = online).
static int g_cfg_cd_all = 1;  // [Practice] CantDieEverywhere
static volatile LONG g_cd_online;  // game thread (InfHpTick) -> damage hooks; 1 online, 0 offline, -1 unknown
// 1 online / co-op, 0 offline, -1 unknown: common/scene_read.h N3OnlineRead (shared with Nioh3Jumpscare); logs the check once.
static int CdOnlineRead(void) {
    static int logged;
    if (!logged) {
        logged = 1; const int found = N3OnlineCheck() == 1;
        Log("CANT DIE EVERYWHERE: online check 85930 %s", found ? "found" : "bytes differ: treated as online, the key works only in a Training / Boss Match session");
        if (!found && g_cfg_cd_all) PSkip_Off("Training", "CANT DIE EVERYWHERE online check 85930", "CantDieEverywhere");
    }
    return N3OnlineRead();
}
static int PhSession(void);  // defined after g_bm / g_ar
static int PhMode(void) { return TrModOn() ? PhEffMode(g_cfg_cantdie, (int)g_cd_online, PhSession()) : 0; }  // the mode the damage hooks use

static int PhDamageEntryInstall(void); // #69771: common pre-death entry, defined after image bounds
static int PlayerHp(uint64_t* cur, uint64_t* max) {  // Character::GetHpRate (323BB4): [[actor+0x3A0]+0x58] / [+0x50]
    uint64_t me = PlayerChar(), h = 0; if (!me || !Rd64(me + 0x3A0, &h) || !h) return 0;
    if (!Rd64(h + 0x58, cur) || !Rd64(h + 0x50, max)) return 0;
    return *max && *max <= 100000000ull && *cur <= *max;  // human 2026-12-18: pointers read as HP (wrong layout) = no player HP, never act on them
}
static int TripsRefillParts(const char* why, uint32_t parts);  // trips_bind.h
static void PlayerRecoverFull(void) {  // health, Ki, ailments: the Trips tool's refill. Then the state a fall or a death left behind (204E038)
    const int given = TripsRefillParts("Training", N3REFILL_BODY);
    uint64_t p = ((uint64_t (*)(uint32_t))GrFn(0x20A914))(0);
    if (p) ((void (*)(uint64_t))GrFn(0x204E038))(p);
    uint64_t c = 0, m = 0; PlayerHp(&c, &m); Log("TRAIN player RecoverFull: HP %llu / %llu%s", c, m, given ? "" : " (the Trips tool gave nothing)");
}
static int NativeFightRecoverPos(float p[4]);
static volatile LONG g_field_hold; // #89181: open-world teleport is holding the player on the target
// GH #158: native NoDeath on (PlayerNoDeath / SessionNoDeath) must stop a world kill too, not only Infinite health.
#define PH_NODEATH_PROTECT() (g_tr_nodeath_now != 0)
static void TrSafeStart(const char* why);
#define PH_SAFE_START() TrSafeStart("hazard rescue")
#define PH_RECOVER_MODE() PhMode()
#include "player/player_recovery_game.h"
// GH #158: a grounded trail sample counts only while alive, loaded, not held and not in a native hazard.
static int RpSampleOk(void) { uint64_t c = 0, m = 0; const uint8_t* gs = GameState(); uint64_t a = PlayerChar();
    return a && gs && !gs[2] && !g_field_hold && !PlayerNativeHazard(a) && PlayerHp(&c, &m) && c && m; }
// GH #158: a round-1 pose no grounded sample ever matched (a void: report 158 76403 3557 55897 in world 0x96) is replaced
// by the newest place the player stood in this world, so a retry cannot warp him back into the fall. Yaw stays.
static void TrSafeStart(const char* why) {
    if (!g_tr.hasStart) return;
    float o[4]; if (RpPick(g_tr.pp, CurWorld(), o) != 2) return;
    Log("TRAIN %s: round-1 pose %.0f %.0f %.0f has no floor proof (never stood near it); using last grounded pose %.0f %.0f %.0f", why, g_tr.pp[0], g_tr.pp[1], g_tr.pp[2], o[0], o[1], o[2]);
    g_tr.pp[0] = o[0]; g_tr.pp[1] = o[1]; g_tr.pp[2] = o[2];
}
