// ---- bridge 6519: arena switch transition. Own topmost click-through layered window (like Boss Rematch's menu, no graphics hook): fades to black around the swap and holds
// until the new arena has settled (boss spawned, stage state 5, no placeable loads in flight, quiet for FadeStableMs) instead of showing the 20-35 s streaming pop-in.
// Same-world Fight now: black first (FadeOutMs), then the in-place swap, then hold, then FadeInMs. Cross-world: black from the call, hold through the world switch + swap + settle.
// C1 slice 2: the [Fade] / [ArenaSwap] EntryLoadScreen settings, the fade state g_fd / g_fd_want, the GDI fallback fade window, FdAlpha,
// FadeWant, FadeBaseReady, FadeSettled, FadeTick, the entry loading screen (g_el, EntryLs, EntryLsBegin, EntryLsTick) and the trip label
// moved to the Trips tool (tools/trips/trips_cover.h); training/trips_access.h points these names at it. Stays here: the native-entry cover,
// the Picture Scroll cover, the lesson note, the boss hold, bystanders, the roster bar, FadeInPlaceOk, PsFarTick, Return's loading screen.
static HWND g_fd_wnd;  // the Trips tool's GDI fade window (it writes the handle here when it makes one): the meters' window searches skip it
static volatile LONG g_bif_on, g_kpt_on;  /* human 2026-12-15 g_bif_on: Beyond Infinity timing overlay (beyond_inf_game.h); the Frames tool feed gates (meter_link.h). S25: the crouch cancel trainer is Soul Cores' (binds the Frames tool itself) */
// #8902/#9133 Return to where I was shows the Boss Rematch loading screen look (EngineFix export Nioh3EngineFix_LoadScreen) with the title 'Return'
// instead of a plain black screen. [Return] LoadScreen = 1 (default), 0 = black only. Missing export (older EngineFix) = black only.
static int (*p_osdMask)(int, int); static int (*p_entryTip)(int); static int g_cfg_gate_mask_r = 400, g_cfg_gate_mask_btn = 0xF000;  // #9324 [Return] ReturnGateMaskRadius / ReturnGateMaskButtons
static int (*p_osdLoad)(int, const char*, const char*); static int (*p_osdNote)(const char*);
// C1b: g_cfg_rh_ls / g_rh_ls_on / g_rh_quiet and RhLoadScreen (the Return loading screen) moved to the Trips tool (tools/trips/trips_return.h).
// #64994: the entry loading screen ([ArenaSwap] EntryLoadScreen, g_el) moved to the Trips tool (trips_cover.h).
#include "entry_cover.h"
// user 2026-12-19: the screen names the mode being loaded. The label (TripOwnSet, TripLines, trip_label_calc.h) moved to the Trips tool
// (tools/trips/trips_cover.h); this export is kept one release as a thin forwarder for an older Boss Rematch.
// Boss Rematch (any thread): what the next trip is. null = forget the last one. 1 = kept.
N3T_API int Nioh3Training_TripLabel(const N3TripLabel* l) { return g_tv ? g_tv->TripLabel(l) : 0; }
#include "../shared/n3modules.h"  // N3ModA/W: module .dll first, then the layout-1 root .asi (TASK #197037)
static EntryCover g_entryCover;
static int g_entryPlayerHit; // a real hit on the player while this cover is up
static int g_entry_scroll; static char g_entry_scroll_name[120]; // #78735: Boss Rematch's Picture Scroll trip, no g_en session behind it
static DWORD g_entryProtectUntil;
static int EntryCoverProtect(void) {
    return g_entryProtectUntil && (int32_t)(g_entryProtectUntil-GetTickCount()) > 0;
}
// 1 = the current fight row is a lesson row (fight.lesson, published by whoever started the fight row; 0 without one)
static int LessonNote(void) {
    const Nioh3CoreApi* c = N3ToolCore();
    return NIOH3_CORE_HAS_V4(c) && c->ctx_get && c->ctx_get(N3CTX_FIGHT_LESSON, 0) != 0;
}
// One on-screen line through EngineFix. The Boss Rematch toast only fills the menu text, so a lesson
// line has to use this same path as the floorless-stand note. No boss-row list: the caller already decided.
static void EntryScreenNote(const char* msg) {
    if (!msg || !msg[0]) return;
    if (!p_osdNote) {
        p_osdNote = N3Ef()->note;  // EngineFix overlay service (export fallback)
    }
    int r = p_osdNote ? p_osdNote(msg) : 0;
    Log("ENTRY COVER note: %s (%s)", msg, r ? "on screen" : "EngineFix note missing");
}
static void EntryCoverEnd(const char* why) {
    g_entryPlayerHit = 0;
    if (p_entryTip) p_entryTip(0); // the post-load tip confirm is only for this cover
    if (!g_entryCover.active) return;
    g_entryCover.active = g_entryCover.covered = 0;
    EntryLs(0, why);
    g_entry_scroll = 0;
    if (p_osdMask) p_osdMask(0, 0);
    // Brief finite grace lets the next Present reveal gameplay before damage resumes.
    g_entryProtectUntil = GetTickCount()+500;
    Log("ENTRY COVER end: %s (+%lu ms); damage grace 500 ms", why, GetTickCount()-g_entryCover.started);
    // A replaced cover and a screen that never came up are not "the cover ended on this row".
    // Same sentence as Boss Rematch kLessonLine (its own toast only fills the menu text).
    if (why && strcmp(why, "replaced entry") != 0 && strcmp(why, "screen not acquired") != 0 && LessonNote()) {
        EntryScreenNote("Lesson: defeat the waves, then follow the white dot and hold RB");
        Log("ENTRY lesson note shown");
    }
}
static void EntryCoverFight(void) {
    // Fallback TrainAttachArena opens a history row before CreateDynamic runs.
    // That bookkeeping event is not a live fight; wait for its live actor instead.
    if (g_en.fellBack && g_en.route != 4) return;
    EntryCoverEnd("FIGHT start");
}
static void EntryCoverBegin(ArenaRow* r) {
    EntryCoverEnd("replaced entry");
    if (!g_cfg_entry_ls || !p_osdLoad || !PhDamageEntryInstall()) {
        Log("ENTRY COVER unavailable: screen disabled/export missing or damage guard unavailable; no hidden gameplay");
        return;
    }
    EcBegin(&g_entryCover, GetTickCount());
    g_entryCover.covered=1;
    g_entryProtectUntil=GetTickCount()+500;
    EntryLsBegin(r);
    if (!g_el.on) { EntryCoverEnd("screen not acquired"); return; }
    if (p_osdMask) p_osdMask(0xFFFF, 300);
    const int tip = p_entryTip ? p_entryTip(1) : 0; // answer the press-to-continue tip; 0 if the menu overlay is off
    Log("ENTRY COVER begin: mission 0x%X, native/fallback wait, hard limit 90000 ms, tip confirm %s", r ? r->mission : 0, tip ? "armed" : "NOT armed");
}
// #78735: Boss Rematch calls this on the game thread, like Nioh3Training_NativeEntryResult.
N3T_API int Nioh3Training_ScrollCover(const char* name, int on) {
    if (!on) { if (g_entry_scroll) EntryCoverEnd("scroll trip ready"); return 1; }
    EntryCoverEnd("replaced entry");
    // #107683: a scroll trip is a new trip: a finished native entry of the previous trip closes now, not later as a stale 'mission changed' line
    if (g_en.confirmed && !g_en.active) { Log("ENTER %s: closed by a new Picture Scroll trip (entry ended, route %d)", g_en.row ? g_en.row->id : "-", g_en.route); g_en.route = 0; g_en.confirmed = 0; }
    snprintf(g_entry_scroll_name, sizeof g_entry_scroll_name, "%s", name ? name : "");
    g_entry_scroll = 1;
    EntryCoverBegin(0);
    if (!g_entryCover.active) { g_entry_scroll = 0; return 0; }
    return 1;
}
static void EntryFloorNote(void) {
    EntryScreenNote("Fight from where the mission put you, or leave.");
}
static inline __attribute__((always_inline)) int EntryCoverGiveup(void) {
    if (g_ph_giveup) {
        g_ph_giveup = 0;
        if (g_entryCover.active) {
            EntryFloorNote();
            EntryCoverEnd("recovery exhausted"); // never leave the black loading cover up for the 90 s cap
            return 1;
        }
    }
    return 0;
}
static inline __attribute__((always_inline)) void EntryCoverShow(int action) {
    if(action==EC_HIDE) { EntryLs(0,"native intro visible"); if(p_osdMask) p_osdMask(0,0); }
    if(action==EC_SHOW) EntryLs(1,"waiting for FIGHT start");
    if(g_entryCover.covered) { g_entryProtectUntil=GetTickCount()+500; if(p_osdMask) p_osdMask(0xFFFF,300); }
}
static void EntryCoverTick(void) {
    if (EntryCoverGiveup()) return;
    if (!g_entryCover.active) return;
    // Event-scene IDs include mission/door scripts, not only visible cinematics.
    // #72442: the old heuristic exposed the door walk-up for 3782 ms.
    // Normal rows stay covered until FIGHT, a live fallback actor, or the 90 s deadline.
    // A lesson teacher is script-dormant and never starts FIGHT: drop once the player is in the mission.
    // A wave row's named-boss FIGHT start can be a later wave. Once any script-requested wave body is
    // live, the player is already in that fight, so the cover does not keep the 90 s black screen.
    // A real hit on the player drops it too, if that happens first. The tip confirm stays armed until then.
    const int cancel=g_entry_scroll ? (g_rh.active || g_rh_ls_on) : (!g_en.confirmed || g_en.route==0 || g_en.route==5 || g_rh.active || g_rh_ls_on);
    const int ready=g_en.fellBack && g_en.route==4;
    const uint8_t* st = GameState();
    const int inMission = g_en.confirmed && g_en.warped && PlayerChar() && st && !st[2];
    const int lesson = g_en.dormant && g_en.route==2 && inMission;
    const int wave = g_en.waveOwned && inMission;
    const int hit = g_entryPlayerHit;
    // The placement is already live and its script path does not reach boss mode. A door (gate still
    // open, or a row that does reach WaitWarpStart / BossBattleMode) stays covered until FIGHT start.
    const int openPlacement = g_en.noBossMode && !g_en.gated && g_en.route==2 && inMission;
    // #107683: 'Train in this arena' (route 6) has no boss to wait for: arrival in the arena is the end of the entry
    const int arenaOnly = g_en.arenaOnly && g_en.route==6 && inMission;
    EntryCover prior=g_entryCover;
    int action=EcStep(&g_entryCover,GetTickCount(),cancel,g_entry_scroll ? hit : (ready || lesson || wave || hit || openPlacement || arenaOnly),0);
    if(action==EC_END || action==EC_TIMEOUT) {
        g_entryCover=prior;
        EntryCoverEnd(action==EC_TIMEOUT ? "hard timeout (fight unproven)" : ready ? "fallback actor live" : wave ? "wave member live" : lesson ? "script-dormant teacher, player in the mission" : openPlacement ? "native placement live, no boss mode" : arenaOnly ? "Train in this arena: in the arena" : hit ? "player hit" : "cancel/return/failed");
        return;
    }
    EntryCoverShow(action);
}
static int FadeInPlaceOk(uint32_t mission, ArenaRow* r) {  // same logic as FightNowImpl: will it swap here without a native load?
    if (!r) return 0;
    if (NativeFirst(r)) return 0;
    if (g_cfg_fn_summon) return 1;
    return !SwapGate(r);
}
// C2: PsFarTick (the NearArenaOnly window end) moved to the Trips tool (tools/trips/trips_xworld.h).
// #9133 boss hold (see g_cfg_bossgrace)
static struct { uint32_t h; uint64_t a; DWORD t0, tVis, tReapply; int phase, nOff, logged; } g_bh;  // phase 1 = waiting for the actor, 2 = AI held, 0 = idle
static void BhStart(uint32_t handle) {
    if (g_cfg_bossgrace < 0) return;
    memset(&g_bh, 0, sizeof g_bh); g_bh.h = handle; g_bh.t0 = GetTickCount(); g_bh.phase = 1;
    Log("BOSSHOLD boss 0x%X: AI held until the screen is visible + %d ms (BossGraceAfterCoverMs, max %d ms)", handle, g_cfg_bossgrace, g_cfg_bosshold_max);
}
static __attribute__((noinline)) int BhAiOn(uint64_t a) { uint64_t c = 0, ai = 0; uint32_t f = 0; if (!Rd64(a + 0x3B0, &c) || !c || !Rd64(c + 0x50, &ai) || !ai) return -1; __try { f = *(volatile uint32_t*)(ai + (TrIsDlc2() ? 0x15A4u : 0x1574u)); } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; } return f != 0; }
// Number of boss bar rows on screen (-1 unknown).
static long long RosterBarRows(void) {
    uint64_t root = 0, hud = 0, r0 = 0, r1 = 0;
    if (!GrRd64(Grva(0x45C84A8), &root) || !root || !Rd64(root + TrBossHudOff(), &hud) || !hud || !Rd64(hud + 0x3C0, &r0) || !Rd64(hud + 0x3C8, &r1)) return -1;
    return r0 && r1 > r0 ? (long long)((r1 - r0) / 0x60) : 0;
}
// Boss gauge rows, same walk NfTick uses. A shown bar is proof this body is the current fight.
static int RosterBarOn(uint64_t actor) {
    if (!actor) return 0;
    uint64_t root = 0, hud = 0, r0 = 0, r1 = 0;
    if (!GrRd64(Grva(0x45C84A8), &root) || !root || !Rd64(root + TrBossHudOff(), &hud) || !hud ||
        !Rd64(hud + 0x3C0, &r0) || !Rd64(hud + 0x3C8, &r1) || !r0 || r1 <= r0 || (r1 - r0) / 0x60 > 8) return 0;
    for (uint64_t r = r0; r < r1; r += 0x60) {
        uint32_t slot = 0, id = 0;
        __try { slot = *(uint32_t*)r; id = *(uint32_t*)(r + 4); } __except (EXCEPTION_EXECUTE_HANDLER) { continue; }
        if (slot >= 3 || !id) continue;
        uint64_t w = FindWrapper(id), a = 0;
        if (w && Rd64(w, &a) && a == actor) return 1;
    }
    return 0;
}
// UI::ShowBossGauge for this roster placement. The actor was already matched to that placement.
// The native show (1D05824) is refused while the gauge HUD is still in its opening/open state (hud+0x2C or hud+0x1F nonzero, bridge 5479) and when it
// is asked while another boss's bar is up. With no bar row on screen that state is stale: clear it first, the same as the summoned-boss path. The diag line
// names every refusal input so a live run settles the cause: hud state, rows before/after, wrapper hit, blocked flag.
static void RosterRequestBar(unsigned i) {
    if (!g_fb.row || i >= g_fb.row->count) return;
    uint32_t id = g_fb.row->placement[i];
    uint64_t root = 0, hud = 0, r0 = 0, r1 = 0; uint32_t s2c = 0; uint8_t s1f = 0; long long rows = -1;
    GrRd64(Grva(0x45C84A8), &root); if (root) Rd64(root + TrBossHudOff(), &hud);
    __try { if (hud) { s2c = *(uint32_t*)(hud + 0x2C); s1f = *(uint8_t*)(hud + 0x1F); r0 = *(uint64_t*)(hud + 0x3C0); r1 = *(uint64_t*)(hud + 0x3C8); rows = r0 ? (long long)((r1 - r0) / 0x60) : 0; } } __except (EXCEPTION_EXECUTE_HANDLER) { }
    int reset = rows == 0 && (s2c || s1f);
    if (reset) { __try { *(uint32_t*)(hud + 0x2C) = 0; *(uint8_t*)(hud + 0x1F) = 0; } __except (EXCEPTION_EXECUTE_HANDLER) { reset = 0; } }
    __try { ((void (*)(uint32_t, uint32_t, uint32_t))GrFn(0x1D115D4))(id, 0, 0); }
    __except (EXCEPTION_EXECUTE_HANDLER) { Log("ROSTER %s: boss bar faulted for chr %u", g_fb.row->id, g_fb.row->chr[i]); return; }
    long long rows2 = -1; uint64_t w = FindWrapper(id);
    __try { if (hud) { r0 = *(uint64_t*)(hud + 0x3C0); r1 = *(uint64_t*)(hud + 0x3C8); rows2 = r0 ? (long long)((r1 - r0) / 0x60) : 0; } } __except (EXCEPTION_EXECUTE_HANDLER) { }
    Log("ROSTER %s: chr %u is in the fight with no bar; boss bar requested (try %u, hud+2C=%u hud+1F=%u%s, rows %lld -> %lld, wrapper %p)", g_fb.row->id, g_fb.row->chr[i], (unsigned)g_fb.barTries[i], s2c, s1f, reset ? " reset" : "", rows, rows2, (void*)w);
}
// There is no boss-move call (Warp is the player only). Turn AI and the bar on where the script already put the body.
static void RosterWakeMember(unsigned i, uint64_t a) {
    if (!g_fb.row || i >= g_fb.row->count || !a) return;
    if (BhAiOn(a) == 0) { __try { ((void (*)(uint64_t))GrFn(0x66982C))(a); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("ROSTER %s: AI on faulted for chr %u", g_fb.row->id, g_fb.row->chr[i]); } }
    __try { ((void (*)(uint32_t, uint32_t, uint32_t))GrFn(0x1D115D4))(g_fb.row->placement[i], 0, 0); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("ROSTER %s: boss bar faulted for chr %u", g_fb.row->id, g_fb.row->chr[i]); }
    Log("ROSTER %s: chr %u had no bar, no HP change and no hit; AI and bar requested, body left in place, no second spawn", g_fb.row->id, g_fb.row->chr[i]);
}
static int BhScreenVisible(int* why) {  // 1 = no load cover (GAMESTATE[2]), no native mission-load sequencer state, our fade overlay clear
    if (g_entryCover.active && g_entryCover.covered) { *why=4; return 0; }
    const uint8_t* gs = GameState(); uint32_t q = SeqState();
    if (!gs || gs[2]) { *why = 1; return 0; }
    if (q >= 1 && q <= 15) { *why = 2; return 0; }
    if (g_fd_ok && (g_fd_want || g_fd.pend || g_fd.phase == 2 || FdAlpha() > 24)) { *why = 3; return 0; }
    *why = 0; return 1;
}
// human #122020 (live 23:47 Dojo RE18C, Practice arena session by the legacy arena route): the arena world's own characters (11 in the actor
// table, two within 10 m of the boss spot) attacked the Training dummy and killed it while it stood idle. A Practice arena session is only the
// player and the Training boss: every other actor within ByRadius of the boss's round-1 spot has its AI held off (the BOSSHOLD switch,
// 668D74, re-applied each second) and back on (66982C) when the session ends. Any arena, no row ids. Load = the table is rebuilt: list dropped.
enum { BY_MAX = 64 };
static struct { uint64_t a[BY_MAX]; int n, on; DWORD tNext; } g_by;
static int g_cfg_by_radius = 4000;  // [ArenaSwap] PracticeBystanderRadius (units, 0 = off)
static int ByWanted(int active, int arena, int practice, int radius) { return active && arena && practice && radius > 0; }
static int ByNear(const float* pos, const float* bp, int radius) { float dx = pos[0] - bp[0], dz = pos[2] - bp[2]; return dx * dx + dz * dz <= (float)radius * (float)radius; }
// human #122041: the Dojo's weapon-choice character stayed in view during the session. Held bystanders are also faded to alpha 0 (the native
// Character::FadeOut lerp 2BC5DC on [actor+0x20]+0x240, see FadeOutActor) and faded back to 1 on release. [ArenaSwap] PracticeBystanderHide (default 1).
static int g_cfg_by_hide = 1;
// human #122065 (live 00:04:51, 5 held + faded): the weapon-choice character still offered his talk prompt. [ArenaSwap] PracticeBystanderRemove (default 1):
// each bystander is deleted with the native Character::Delete path 2BF7E8 (the same call Despawn uses) instead of held; the world brings them back on the next load.
static int g_cfg_by_remove = 1; static int g_by_removed; static uint64_t g_by_del[BY_MAX]; static int g_by_ndel;  // removed pointers: never deleted twice (the table may keep a deleted actor a few frames)
static int ByFade(uint64_t a, float target) {
    uint64_t c = 0; if (!Rd64(a + 0x20, &c) || !c) return 0;
    __try { ((void (*)(uint64_t, float, float))GrFn(0x2BC5DC))(c + 0x240, target, 15.0f); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return 1;
}
static void ByRelease(const char* why, int callAi) {
    int back = 0;
    if (callAi && g_by.n) {
        uint64_t cur[1024]; const int n = Actors(cur, 1024);
        for (int i = 0; i < g_by.n; ++i) for (int j = 0; j < n; ++j) if (cur[j] == g_by.a[i]) { ((void (*)(uint64_t))GrFn(0x66982C))(g_by.a[i]); if (g_cfg_by_hide) ByFade(g_by.a[i], 1.0f); back++; break; }
    }
    if (g_by.on) Log("BYSTANDER release (%s): %d held, %d AI back on", why, g_by.n, back);
    g_by.n = 0; g_by.on = 0; g_by.tNext = 0; g_by_ndel = 0;
}
static void ByTick(void) {
    const uint8_t* gs = GameState();
    if (gs && gs[2]) { if (g_by.on) ByRelease("load", 0); return; }
    if (!ByWanted(g_tr.active, g_tr.arena, g_tr.practice, g_cfg_by_radius)) { if (g_by.on) ByRelease("Practice arena session ended", 1); return; }
    const DWORD now = GetTickCount();
    if (g_by.on && (int)(now - g_by.tNext) < 0) return;
    g_by.tNext = now + 1000; g_by.on = 1;
    uint64_t cur[1024]; const int n = Actors(cur, 1024); const uint64_t me = PlayerChar();
    for (int j = 0; j < n; ++j) {
        const uint64_t a = cur[j];
        if (!a || a == me || InSp(a)) continue;
        float pos[4]; memcpy(pos, (void*)(a + 0x110), sizeof pos);
        if (!ByNear(pos, g_tr.bp, g_cfg_by_radius)) continue;
        { int d = 0; while (d < g_by_ndel && g_by_del[d] != a) ++d; if (d < g_by_ndel) continue; }
        if (g_cfg_by_remove && g_by_ndel < BY_MAX) {
            int ok = 1; __try { ActorDelete(a); } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; g_cfg_by_remove = 0; }
            if (ok) { g_by_removed++; g_by_del[g_by_ndel++] = a; Log("BYSTANDER removed actor %p handle %08X pos %.0f %.0f %.0f: native delete 2BF7E8 for the Practice arena session", (void*)a, *(uint32_t*)a, pos[0], pos[1], pos[2]); continue; }
            Log("BYSTANDER delete faulted, PracticeBystanderRemove off: holding instead");
        }
        int k = 0; while (k < g_by.n && g_by.a[k] != a) ++k;
        if (k == g_by.n) { if (g_by.n >= BY_MAX) continue; g_by.a[g_by.n++] = a; const int hid = g_cfg_by_hide ? ByFade(a, 0.0f) : 0; Log("BYSTANDER hold actor %p handle %08X pos %.0f %.0f %.0f: AI off%s for the Practice arena session", (void*)a, *(uint32_t*)a, pos[0], pos[1], pos[2], hid ? ", hidden" : ""); }
        ((void (*)(uint64_t))GrFn(0x668D74))(a);
    }
}
static void BhTick(void) {
    if (!g_bh.phase) return;
    DWORD now = GetTickCount();
    if (g_cfg_bossgrace < 0) { if (g_bh.phase == 2 && g_bh.a) ((void (*)(uint64_t))GrFn(0x66982C))(g_bh.a); Log("BOSSHOLD off (BossGraceAfterCoverMs < 0): boss AI back on"); g_bh.phase = 0; return; }
    if (g_bh.phase == 1) {
        uint64_t a = ActorByHandle(g_bh.h);
        if (!a) { if (now - g_bh.t0 > 5000) { Log("BOSSHOLD boss 0x%X: no actor after 5 s, nothing held", g_bh.h); g_bh.phase = 0; } return; }
        g_bh.a = a; g_bh.phase = 2; ((void (*)(uint64_t))GrFn(0x668D74))(a); g_bh.nOff = 1; g_bh.tReapply = now;
        Log("BOSSHOLD boss 0x%X actor %p: AI off (+%lu ms after spawn)", g_bh.h, (void*)a, now - g_bh.t0);
        return;
    }
    uint64_t a = ActorByHandle(g_bh.h);
    if (!a || a != g_bh.a) { Log("BOSSHOLD boss 0x%X: actor gone / replaced, hold ends", g_bh.h); g_bh.phase = 0; return; }
    { int dead = 0; uint64_t hc = 0, hm = 0; if (ActorDeadNow(a, &dead, &hc, &hm) && dead) { g_bh.phase = 0; return; } }
    int why = 0, vis = BhScreenVisible(&why);
    if (!vis) g_bh.tVis = 0; else if (!g_bh.tVis) { g_bh.tVis = now; Log("BOSSHOLD boss 0x%X: screen visible +%lu ms after spawn (GAMESTATE[2] 0, seq %d, fade clear): AI on in %d ms", g_bh.h, now - g_bh.t0, (int)SeqState(), g_cfg_bossgrace); }
    int timeout = now - g_bh.t0 >= (DWORD)g_cfg_bosshold_max;
    if ((g_bh.tVis && now - g_bh.tVis >= (DWORD)g_cfg_bossgrace) || timeout) {
        g_bh.phase = 0;  // IhAdoptBossHold sees no foreign hold
        if (IhAdoptBossHold(g_bh.h, a)) { Log("BOSSHOLD boss 0x%X: +%lu ms grace over, AI stays off: Training Idle stance took the hold (#13167)", g_bh.h, now - g_bh.t0); return; }
        ((void (*)(uint64_t))GrFn(0x66982C))(a);
        Log("BOSSHOLD boss 0x%X: AI on +%lu ms after spawn (%s; AI re-held %d times)", g_bh.h, now - g_bh.t0, timeout ? "BossHoldMaxMs TIMEOUT" : "grace over", g_bh.nOff - 1);
        return;
    }
    { static DWORD tl; if (now - tl >= 2000) { tl = now; Log("BOSSHOLD boss 0x%X: +%lu ms, waiting (%s), seq %d", g_bh.h, now - g_bh.t0, why == 1 ? "GAMESTATE[2] load cover" : why == 2 ? "mission load sequencer" : why == 3 ? "fade overlay" : "grace", (int)SeqState()); } }
    if (now - g_bh.tReapply >= 100 && BhAiOn(a) == 1) { g_bh.tReapply = now; ((void (*)(uint64_t))GrFn(0x668D74))(a); if (++g_bh.nOff <= 10) Log("BOSSHOLD boss 0x%X: AI was switched back on by the game, off again (#%d)", g_bh.h, g_bh.nOff - 1); }
}
// human #121835: the menu names the page and the row that started this Fight now. EngineFix keeps the accepted action; Training
// takes it once through the menustate service (shared/abi/menustate_abi.h take_action; 2.0.28 layers audit: was
// Nioh3Training_SetMenuAction, an EngineFix call into Training). No EngineFix / Core v4 = no line.
static void FightNowMenuLine(void) {
    const N3MenuStateApi* ms = (const N3MenuStateApi*)N3ToolGet(N3_MENUSTATE_SVC, N3_MENUSTATE_VERSION, NULL);
    char page[96], row[112];
    if (!N3_SVC_HAS(ms, N3MenuStateApi, take_action) || !ms->take_action) return;
    if (!ms->take_action(page, (int)sizeof page, row, (int)sizeof row)) return;
    Log("FIGHTNOW menu page \"%s\" row \"%s\"", page, row);
}

N3T_API int Nioh3Training_FightNow(uint32_t mission) {
    FightNowMenuLine();
    if (!FightResolved()) return 0;  // #194914
    if (TrDlcBlockMission(mission)) { g_arena_only_next = 0; g_practice_next = 0; Log("FIGHTNOW mission 0x%X: refused (Buy DLC support Team Ninja!)", mission); return 0; }
    g_pick = 0;
    // the loading screen's mode (trip_label_calc.h): Train in this arena (no boss) and Training page picks are Training, the rest Boss Matches
    TripOwnSet(g_arena_only_next || g_practice_next ? N3TRIP_TRAINING : N3TRIP_BOSS_MATCH, g_arena_only_next ? 0 : mission, mission, "Fight now");
    // #107514: an arena-only pick never takes the in-place swap (it spawns the boss); Boss Rematch then does the native load and its own warp
    if (g_arena_only_next && !NativeFirst(FindRow(mission))) { g_arena_only_next = 0; Log("FIGHTNOW mission 0x%X: Train in this arena: no native row here, in-place swap refused", mission); return 0; }
    // #121854: a Training page pick (Boss Rematch SetPracticeNext(1)) is a Practice session. Native-first would start a real Boss Match
    // (own mission load, real AI) and drop the Practice flag, so a mission row takes the Training here route instead: boss summoned
    // where the player stands, Idle stance, retry in place. Boss Matches picks send SetPracticeNext(0) and keep native-first.
    // human #121995: the pick still goes to the boss's arena: the legacy arena route (in-place swap / cross-world switch, TrainAttachArena keeps
    // Practice). Only when that route refuses does the boss come to the player (Training here). Never a native Boss Match.
    g_practice_arena_mission = 0;
    if (g_practice_next && !g_arena_only_next && NativeFirst(FindRow(mission))) {
        g_practice_arena_mission = mission;
        int ok = FightNowEntry(mission);
        Log("FIGHTNOW mission 0x%X: Training pick: practice in the boss arena (arena swap / world switch, no native Boss Match) -> %d", mission, ok);
        if (ok) return ok;
        g_practice_arena_mission = 0;
        ok = Nioh3Training_Summon(mission); if (!ok) g_practice_next = 0;
        Log("FIGHTNOW mission 0x%X: Training pick: arena route refused, training here (in-place summon, Practice) -> %d", mission, ok);
        return ok;
    }
    return FightNowEntry(mission);
}
N3T_API void Nioh3Training_SetArenaOnlyNext(int on) { g_arena_only_next = on != 0; }
// #23451: Fight now for a boss character (roster / Boss A-B menus): its mission row, else its S<chr> arena / field row. 1 = handled (in-place swap,
// cross-world switch or summon); 0 = no row / not handled: the caller must NOT issue a native mission request for it (a field row's mission id is
// an open-field region), summon it here instead (Nioh3Training_SummonSlotChr).
N3T_API int Nioh3Training_FightNowChr(uint32_t chr) {
    FightNowMenuLine();
    if (!FightResolved()) return 0;  // #194914
    if (TrDlcBlockChr(chr)) { Log("FIGHTNOW chr %u: refused (Buy DLC support Team Ninja!)", chr); return 0; }
    ArenaRow* r = FindRowChr(chr);
    if (!r) { Log("FIGHTNOW chr %u: no arena row", chr); return 0; }
    if (TrDlcBlockMission(r->mission)) { Log("FIGHTNOW chr %u mission 0x%X: refused (Buy DLC support Team Ninja!)", chr, r->mission); return 0; }
    g_pick = r; Log("FIGHTNOW chr %u -> %s (%s) kind %s, mission 0x%X world 0x%02X", chr, r->id, r->name, r->kind, r->mission, r->world);
    TripOwnSet(N3TRIP_TRAINING, r->mission, r->mission, "Fight now chr");  // roster / Boss A-B pages
    int inside = g_fd.inside; g_fd.inside = 1; // explicit roster API has no native caller; keep its legacy swap synchronous
    g_native_roster = 1; int ok = FightNowEntry(r->mission); g_native_roster = 0; g_fd.inside = inside; return ok;
}
// Site report #7 (human #65467): sandbox missions (tutorial / dojo) run Item::ReserveAllItem* / ClearEquipment / AddEquipment* on load, so a
// Fight now trip there took the player's own items and gear. The trip stays a real arena trip; Nioh3BossRematch skips those script natives
// while Nioh3Training_KeepGear() is non-zero. Set by every Fight now and kept for the whole trip (pc2 #65720: a 60 s timer + mission id check
// dropped it before the arena script ran). It ends on Return (RhDone), or once the player was in the trip's world and is then in another world
// (left by the map / a shrine / death to a hub); never by a timer while in the arena. 2 = the trip's world has item/gear scripts (game data scan).
static struct { uint32_t mission; int world, arrived; DWORD t; } g_kg;
N3T_API int Nioh3Training_KeepGear(void) {
    if (!g_kg.mission) return 0;
    const int lvl = g_kg.world >= 0 && g_kg.world < 256 && as_kg_worlds[g_kg.world] ? 2 : 1;
    if (g_kg.world < 0 || g_xw.active || g_fd.pend || g_rh.active) return lvl;  // no known world / switch or return still running
    const int w = CurWorld();
    if (w == g_kg.world) { if (!g_kg.arrived) { g_kg.arrived = 1; Log("KEEPGEAR trip 0x%X: arrived in world 0x%02X (level %d)", g_kg.mission, w, lvl); } return lvl; }
    if (w < 0) return lvl;  // loading
    if (g_kg.arrived || GetTickCount() - g_kg.t > 180000) {
        Log("KEEPGEAR trip 0x%X ended: player in world 0x%02X, trip world 0x%02X (%s)", g_kg.mission, w, g_kg.world, g_kg.arrived ? "left the arena" : "never arrived");
        g_kg.mission = 0; return 0;
    }
    return lvl;
}
// Human #95193: in a sandbox (dojo) trip the player lost the Samurai/Ninja style switch. The style seal is the byte the script
// native Player::SetSealStyleChange (23AB934) writes: GetPlayer(0) [+0x3B0] [+8] +0xA6C (1 = sealed). Generic: any trip into a
// world whose scripts change the player's kit (KeepGear level 2) keeps the switch open; normal boss missions are not touched.
static void SandboxStyleTick(void) {
    static DWORD last; static uint32_t loggedTrip; static int forced;
    const DWORD now = GetTickCount();
    if (now - last < 500) return;
    last = now;
    if (!g_kg.mission || !g_kg.arrived || Nioh3Training_KeepGear() != 2) { forced = 0; return; }
    uint64_t ch = PlayerChar(), comp = 0, st = 0;
    if (!ch || !Rd64(ch + 0x3B0, &comp) || !comp || !Rd64(comp + 8, &st) || !st) return;
    uint8_t seal = 0;
    __try { seal = *(volatile uint8_t*)(st + 0xA6C); } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
    if (loggedTrip != g_kg.mission) { loggedTrip = g_kg.mission; Log("SANDBOX trip 0x%X: style seal byte %u on arrival", g_kg.mission, seal); }
    if (!seal) return;
    __try { *(volatile uint8_t*)(st + 0xA6C) = 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
    if (forced++ < 3) Log("SANDBOX trip 0x%X: style switch was sealed by the mission script; unsealed (your normal controls)", g_kg.mission);
}
// #65732 bug 3: the Fight-now start point of a mission from this game-data table, for Boss Rematch rows whose catalogue has none.
// p4 = player x y z yaw, b3 = boss x y z; 0 = no usable row.
N3T_API uint32_t Nioh3Training_ArenaStart(uint32_t mission, float* p4, float* b3) {
    for (int i = 0; i < g_nrows; ++i) {
        const ArenaRow* r = &g_rows[i];
        if (r->mission != mission || r->id[0] == 'S' || !r->start || !strcmp(r->kind, "summon")) continue;
        if (p4) memcpy(p4, r->p, sizeof r->p);
        if (b3) memcpy(b3, r->b, sizeof r->b);
        return r->start;
    }
    return 0;
}
