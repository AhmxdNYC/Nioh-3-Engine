// jumpscare_game.h - Jumpscare's game side: the per-frame tick (game thread, Common's 56529C pump chain), the gate reads, boss
// resources, the ring spawn and the cleanup. Pure decisions: jumpscare_calc.h. Building blocks shared with Training:
//   common/boss_spawn.h   ResEntry / ResReady / ResRequest / ResRelease, CreateBossTeam (team fix), PickOwnerWith, ActorDelete,
//                         ActorFadeStart, ActorDeadNow, ActorInTable
//   common/scene_read.h   N3OnlineRead (85930 online / co-op), N3EventScene (DA7C0 cutscene)
//   common/game_readers.h PlayerChar / PlayerPos / Actors / ActorByHandle / GameState / SeqState / StageState / CurWorld
//   jumpscare_roster_gen.h the boss roster, built in (made from the arena table by tools/gen_roster.py; no file from Training)
//   common/game_menu.h    "a game menu is open" from the GameState tool
//   js_menu_sig.h         the game's own "a menu is open" getters, found by pattern: used while that tool is missing
// Never touches Training state: no session, no practice mode, no arena teleport, no NoDeath, no HP bar, no reset.
#include "jumpscare_calc.h"

static SRWLOCK g_js_lock = SRWLOCK_INIT;
static JsCfg g_js_cfg;                         // worker writes under g_js_lock, the tick copies it
static uint32_t g_js_roster[JS_ROSTER_MAX]; static volatile LONG g_js_nroster;  // worker fills once per ini change (under g_js_lock)
static volatile LONG g_js_ok;                  // 1 = every core address found and the pump hook is in
static JsWave g_js_w; static JsEpoch g_js_ep;  // game thread only
typedef struct {
    uint32_t chr, h, owner;
    int reqd;          // 1 = we called ResRequest for it (one ResRelease owed)
    int spawned;       // 1 = CreateDynamic returned a handle
    int delState;      // 0 nothing, 1 fading (delete at delAt), 2 done (deleted or gone)
    uint64_t actor; uint32_t h0; uint64_t delAt;
} JsBoss;
static JsBoss g_js_b[JS_MAX]; static int g_js_nb;
static float g_js_center[3];
static uint64_t g_js_relAt;                    // CLEANUP: when the resources may be released (after every boss is gone)
static uint64_t g_js_flashEnd, g_js_flashBackAt, g_js_noteClearAt;
static int g_js_lastGate = -1; static uint64_t g_js_gateLog;

// ---- own menu signal (js_menu_sig.h), used while the GameState tool has no answer: resolved once the code is decrypted (JsMenuSigInit from JsInstall) ----
#include "js_menu_sig.h"
typedef uint8_t (*JsMenuFn)(void);
static JsMenuFn g_js_menuA, g_js_menuB;
static void JsMenuSigInit(void) {
    g_js_menuA = (JsMenuFn)JsMenuSigFind(kJsMenuAPat);
    g_js_menuB = (JsMenuFn)JsMenuSigFind(kJsMenuBPat);
    Log("JUMPSCARE own menu signal: getter A %s, getter B %s%s", g_js_menuA ? "found" : "NOT FOUND", g_js_menuB ? "found" : "NOT FOUND",
        g_js_menuA || g_js_menuB ? "" : " (game menus seen only through the GameState tool; pause still is)");
    if (!g_js_menuA) PSkip_Off("Jumpscare", "own menu signal getter A", "Enabled");
    if (!g_js_menuB) PSkip_Off("Jumpscare", "own menu signal getter B", "Enabled");
}
static __attribute__((noinline)) int JsMenuOwn(void) {
    int open = 0;
    __try { open = (g_js_menuA && g_js_menuA()) || (g_js_menuB && g_js_menuB()); }
    __except (EXCEPTION_EXECUTE_HANDLER) {
        g_js_menuA = g_js_menuB = 0;
        Log("JUMPSCARE own menu signal faulted: off for this session");
    }
    return open;
}

// ---- overlay / menustate services (mod menu open, fade, note): optional extras; absent = that input is skipped with one log line ----
static int (*p_js_modMenu)(void); static int (*p_js_fade)(int, int); static int (*p_js_fadeAlpha)(void); static int (*p_js_note)(const char*);
static void JsResolveEf(void) {  // the overlay / menustate services (common/ef_svc.h); re-read each call
    static int said;
    const N3EfFns* ef = N3Ef();
    p_js_modMenu = ef->game_menu_gate; p_js_fade = ef->fade; p_js_fadeAlpha = ef->fade_alpha; p_js_note = ef->note;
    if (said) return;
    said = 1;
    Log("JUMPSCARE menu and overlay: %s; mod menu %s, fade %s, note %s", ef->from_services ? "services" : "not there",
        p_js_modMenu ? "on" : "none", p_js_fade && p_js_fadeAlpha ? "on" : "missing (no flash)",
        p_js_note ? "on" : "missing (no text)");
}

// ---- world ray 19BB08(world [45B9E50], from, to, hit, normal, mask, flag, ignore) -> != 0 on a hit (CamKi GH #242 / BossRematch
// FormSteerWall). Mask 0x6000 = CamKi's camera collision mask (world geometry). -1 = not available (bytes differ, no world, fault).
static int g_js_ray = -2;  // -2 not checked, -1 off, 1 on
typedef uint64_t (*JsRayFn)(uint64_t, const float*, const float*, float*, float*, uint64_t, uint8_t, uint64_t);
static __attribute__((noinline)) int JsRay(const float* from3, const float* to3, float* hitOut) {
    if (g_js_ray == -2) {
        static const uint8_t head[16] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x70, 0x10, 0x48, 0x89, 0x78, 0x18, 0x4C};
        const uint32_t r = Grva(0x19BB08); int ok = 0;
        __try { ok = r && Grva(0x45B9E50) && !memcmp((const void*)(B + r), head, sizeof head); } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
        g_js_ray = ok ? 1 : -1;
        Log("JUMPSCARE world ray 19BB08 + world 45B9E50: %s", ok ? "found (spawn spots are checked for walls and ground)" : "not found on this build (spawn spots use the player's height)");
        if (!ok) PSkip_Off("Jumpscare", "world ray 19BB08 (spawn spots unchecked)", "Enabled");
    }
    if (g_js_ray != 1) return -1;
    uint64_t world = 0;
    if (!GrRd64(Grva(0x45B9E50), &world) || world < 0x10000) return -1;
    __attribute__((aligned(16))) float f[4] = {from3[0], from3[1], from3[2], 1.0f}, t[4] = {to3[0], to3[1], to3[2], 1.0f}, hit[4] = {0}, nrm[4] = {0};
    uint64_t rec = 0;
    __try { rec = ((JsRayFn)GrFn(0x19BB08))(world, f, t, hit, nrm, 0x6000, 1, 0); }
    __except (EXCEPTION_EXECUTE_HANDLER) { g_js_ray = -1; Log("JUMPSCARE world ray faulted: off for this session (spawn spots use the player's height)"); return -1; }
    if (!rec) return 0;
    if (hitOut) memcpy(hitOut, hit, 12);
    return 1;
}
static JsProbe JsProbeAt(const float* center, const float* cand) {
    JsProbe p; float hit[3] = {0};
    const float a[3] = {center[0], center[1] + 100.0f, center[2]}, b[3] = {cand[0], center[1] + 100.0f, cand[2]};
    p.wallRay = JsRay(a, b, 0);
    const float up[3] = {cand[0], center[1] + 200.0f, cand[2]}, dn[3] = {cand[0], center[1] - 600.0f, cand[2]};
    p.groundRay = p.wallRay < 0 ? -1 : JsRay(up, dn, hit);
    p.groundY = hit[1];
    return p;
}

// ---- gate inputs ----
static __attribute__((noinline)) int JsPlayerDead(void) {
    const uint64_t me = PlayerChar(); int dead = 0; uint64_t cur = 1, mx = 0;
    return me ? ActorDeadNow(me, &dead, &cur, &mx) : 0;
}
static void JsGateRead(JsGateIn* g, uint64_t now) {
    memset(g, 0, sizeof *g);
    uint64_t gm = 0; g->gameMain = GrRd64(Grva(0x4759910), &gm) && gm;
    const uint8_t* gs = g->gameMain ? GameState() : 0;
    if (gs) { __try { g->gs2 = gs[2]; g->gs3 = gs[3]; g->gs4 = gs[4]; g->gsOk = 1; } __except (EXCEPTION_EXECUTE_HANDLER) { g->gsOk = 0; } }
    g->seq = SeqState(); g->stage = StageState(); g->player = PlayerChar() != 0;
    g->playerDead = g->player ? JsPlayerDead() : 0;
    // the calls below only matter once the cheap checks pass (cutscene / menu / online / fade)
    if (!g->gameMain || !g->gsOk || g->gs2 || !g->player) { g->eventScene = 0; g->online = 0; return; }
    g->eventScene = N3EventScene();
    {
        const N3GameStateApi* st = N3GameStateGet("Jumpscare");
        const int live = st ? st->menu_now() : -1;
        const char* why;
        const int gate = N3GameMenu("Jumpscare", N3GS_GATE_PAD, &why);
        if (why) Log("JUMPSCARE: %s: menus are seen through the mod's own signal and the pause flags", why);
        g->menu = N3MenuUp(live, live < 0 ? JsMenuOwn() : 0, gate, p_js_modMenu && (p_js_modMenu() & N3MS_GATE_MOD_MENU));
    }
    g->online = N3OnlineRead();
    g->fadeAlpha = p_js_fadeAlpha && now >= g_js_flashEnd ? p_js_fadeAlpha() : 0;  // our own flash is not a fade
}

// ---- boss resources ----
static void JsReleaseAll(const char* why) {
    int n = 0;
    for (int i = 0; i < g_js_nb; ++i) if (g_js_b[i].reqd) { ResRelease(g_js_b[i].chr); g_js_b[i].reqd = 0; ++n; }
    if (n) Log("JUMPSCARE resources: released %d boss character ref(s) via 1C1DF80 (%s)", n, why);
    g_js_nb = 0;
}
static int JsPickAndLoad(uint32_t* rng, int count) {
    uint32_t ids[JS_MAX], roster[JS_ROSTER_MAX]; int nr;
    AcquireSRWLockShared(&g_js_lock); nr = (int)g_js_nroster; memcpy(roster, g_js_roster, (size_t)nr * sizeof roster[0]); ReleaseSRWLockShared(&g_js_lock);
    { int m = 0; for (int i = 0; i < nr; ++i) if (!N3ChrDlcBlock(roster[i])) roster[m++] = roster[i]; nr = m; }  // nobody of a DLC the player does not own
    const int k = JsPick(roster, nr, count, rng, ids);
    char list[16 * 12] = ""; int at = 0;
    memset(g_js_b, 0, sizeof g_js_b); g_js_nb = 0;
    for (int i = 0; i < k; ++i) {
        JsBoss* b = &g_js_b[g_js_nb++]; b->chr = ids[i];
        if (!ResReady(b->chr)) { ResRequest(b->chr); b->reqd = 1; }
        at += snprintf(list + at, sizeof list - (size_t)at, "%s%u%s", i ? " " : "", b->chr, b->reqd ? "" : "*");
    }
    Log("JUMPSCARE trigger: %d of %d bosses picked from a roster of %d: %s (* = already loaded; Load::Character requested for the rest)", k, count, nr, k ? list : "none");
    return k;
}
static void JsReadyCount(int* all, int* any) {
    int r = 0;
    for (int i = 0; i < g_js_nb; ++i) r += ResReady(g_js_b[i].chr);
    *all = g_js_nb && r == g_js_nb; *any = r > 0;
}

// ---- spawn ----
typedef struct { uint32_t used[JS_MAX]; int n; } JsOwners;
static int JsOwnerSkip(uint32_t id, void* ctx) {
    const JsOwners* o = (const JsOwners*)ctx;
    for (int i = 0; i < o->n; ++i) if (o->used[i] == id) return 1;
    return ActorByHandle(DYN_HANDLE(id)) != 0;  // one dynamic actor per owner: an owner already in use (Training, BossInsert, us) is skipped
}
static void JsSpawnWave(uint32_t* rng) {
    float pp[4];
    if (!PlayerPos(pp)) { Log("JUMPSCARE spawn: no player position, wave dropped"); return; }
    g_js_center[0] = pp[0]; g_js_center[1] = pp[1]; g_js_center[2] = pp[2];
    const float a0 = (float)(JsRand(rng) % 360u), rCm = (float)g_js_cfg.ringM * 100.0f;
    JsOwners own; memset(&own, 0, sizeof own);
    int playerOwnerUsed = 0, made = 0, n = 0;
    for (int i = 0; i < g_js_nb; ++i) n += ResReady(g_js_b[i].chr);
    for (int i = 0, k = 0; i < g_js_nb; ++i) {
        JsBoss* b = &g_js_b[i];
        if (!ResReady(b->chr)) { Log("JUMPSCARE spawn: chr %u resources not ready after %d ms, skipped", b->chr, g_js_cfg.loadTimeoutMs); continue; }
        uint32_t owner = PickOwnerWith(JsOwnerSkip, &own);
        if (owner <= 1) {
            if (playerOwnerUsed) { Log("JUMPSCARE spawn: chr %u skipped: no free owner placement left in this area (one dynamic actor per owner)", b->chr); continue; }
            playerOwnerUsed = 1; owner = 1;
        } else own.used[own.n++] = owner;
        float cand[3], spot[3]; int res = -1, att = 0;
        for (att = 0; att < JS_RING_ATTEMPTS; ++att) {
            JsRingPoint(g_js_center, a0, n, k, att, rCm, cand);
            const JsProbe pr = JsProbeAt(g_js_center, cand);
            res = JsPlace(g_js_center, cand, &pr, spot);
            if (res == JS_P_OK || res == JS_P_NORAY) break;
            Log("JUMPSCARE spot %d attempt %d at %.0f %.0f %.0f: %s", k, att, cand[0], cand[1], cand[2], JsPlaceName(res));
        }
        if (res != JS_P_OK && res != JS_P_NORAY) {  // every ring spot refused: close to the player (who stands on the floor), player height
            JsRingPoint(g_js_center, a0, n, k, 3, rCm * 0.5f, spot); spot[1] = g_js_center[1];
        }
        ++k;
        __attribute__((aligned(16))) float p[4] = {spot[0], spot[1], spot[2], 1.0f};
        const float yaw = JsFaceYaw(spot, g_js_center);
        const uint32_t h = CreateBossTeam(b->chr, p, yaw, owner, "JUMPSCARE", 1, -1);
        b->h = h; b->owner = owner; b->spawned = h != 0;
        if (h) ++made;
        Log("JUMPSCARE SPAWN %d/%d: CreateDynamic(chr %u, owner %u) at %.0f %.0f %.0f yaw %.1f (%s%s) -> 0x%X%s", k, n, b->chr, owner, p[0], p[1], p[2], yaw,
            res == JS_P_OK || res == JS_P_NORAY ? JsPlaceName(res) : "fallback near the player", att ? ", moved" : "", h, h ? "" : " (refused)");
    }
    Log("JUMPSCARE wave up: %d boss(es) around the player at %.0f %.0f %.0f (ring %d m, despawn after %d s or when the player dies / leaves %d m / loads)",
        made, g_js_center[0], g_js_center[1], g_js_center[2], g_js_cfg.ringM, g_js_cfg.despawnSec, g_js_cfg.leaveM);
}
static void JsActiveRead(int* tracked, int* alive, int* farAway) {
    int t = 0, a = 0; float pp[4];
    for (int i = 0; i < g_js_nb; ++i) {
        if (!g_js_b[i].spawned) continue;
        ++t;
        const uint64_t act = ActorByHandle(g_js_b[i].h);
        if (act) { g_js_b[i].actor = act; int dead = 0; uint64_t c = 1, m = 0; if (!ActorDeadNow(act, &dead, &c, &m)) ++a; }
    }
    *tracked = t; *alive = a; *farAway = 0;
    if (PlayerPos(pp)) {
        const float dx = pp[0] - g_js_center[0], dz = pp[2] - g_js_center[2], lim = (float)g_js_cfg.leaveM * 100.0f;
        *farAway = dx * dx + dz * dz > lim * lim;
    }
}

// ---- cleanup: alive bosses are deleted now; a dead one fades and is deleted 6 s later (GH #108: deleting a boss that died ~2 s
// earlier crashed in a condition check of the dying actor); after a load / title the engine already freed them: forget, never touch.
#define JS_DEAD_DELETE_MS 6000u
static void JsCleanupStart(int why, int engineOwns) {
    int del = 0, fade = 0, gone = 0;
    for (int i = 0; i < g_js_nb; ++i) {
        JsBoss* b = &g_js_b[i];
        if (!b->spawned) { b->delState = 2; continue; }
        if (engineOwns) { b->delState = 2; ++gone; Log("JUMPSCARE DESPAWN chr %u handle 0x%X: left to the engine (%s)", b->chr, b->h, JsWhyName(why)); continue; }
        const uint64_t a = ActorByHandle(b->h);
        if (!a) { b->delState = 2; ++gone; Log("JUMPSCARE DESPAWN chr %u handle 0x%X: already gone", b->chr, b->h); continue; }
        int dead = 0; uint64_t c = 1, m = 0;
        if (ActorDeadNow(a, &dead, &c, &m)) {
            uint64_t comp = 0; const int f = ActorFadeStart(a, 30.0f, &comp);
            b->actor = a; b->h0 = *(volatile uint32_t*)a; b->delAt = GetTickCount64() + JS_DEAD_DELETE_MS; b->delState = 1; ++fade;
            Log("JUMPSCARE DESPAWN chr %u handle 0x%X actor %p: dead (HP %llu / %llu), %s; delete in %u ms", b->chr, b->h, (void*)a, c, m,
                f > 0 ? "fading out" : "no fade", JS_DEAD_DELETE_MS);
        } else {
            ActorDelete(a); b->delState = 2; ++del;
            Log("JUMPSCARE DESPAWN chr %u handle 0x%X actor %p: queued for removal (%s)", b->chr, b->h, (void*)a, JsWhyName(why));
        }
    }
    Log("JUMPSCARE cleanup (%s): %d deleted, %d fading, %d gone / left to the engine", JsWhyName(why), del, fade, gone);
    g_js_relAt = 0;
}
// 1 = every boss is gone and the resources are released
static int JsCleanupTick(uint64_t now, int loading, int areaChanged) {
    int pending = 0;
    for (int i = 0; i < g_js_nb; ++i) {
        JsBoss* b = &g_js_b[i];
        if (b->delState != 1) continue;
        if (areaChanged) { b->delState = 2; Log("JUMPSCARE DESPAWN chr %u handle 0x%X: area changed before the delayed delete, left to the engine", b->chr, b->h); continue; }
        if (loading || now < b->delAt) { ++pending; continue; }
        b->delState = 2;
        if (!ActorInTable(b->actor) || *(volatile uint32_t*)b->actor != b->h0 || *(volatile uint32_t*)(b->actor + 4) != b->h) {
            Log("JUMPSCARE DESPAWN chr %u handle 0x%X: already gone at the delayed delete", b->chr, b->h); continue;
        }
        ActorDelete(b->actor);
        Log("JUMPSCARE DESPAWN chr %u handle 0x%X actor %p: queued for removal (dead boss, after the fade)", b->chr, b->h, (void*)b->actor);
    }
    if (pending) return 0;
    if (!g_js_relAt) g_js_relAt = now + 1500;  // as Training's pool: release a character's refs only after its actor is deleted
    if (now < g_js_relAt || loading) return 0;
    JsReleaseAll("wave over");
    return 1;
}

// ---- sting: a short flash to black (only when nothing else is fading) + one line of text ----
static void JsSting(uint64_t now) {
    if (!g_js_cfg.sting) return;
    JsResolveEf();
    int flash = 0;
    if (p_js_fade && p_js_fadeAlpha && p_js_fadeAlpha() == 0) {
        p_js_fade(1, 60); flash = 1;
        g_js_flashBackAt = now + 110; g_js_flashEnd = now + (uint64_t)g_js_cfg.stingMs + 1200;
    }
    if (p_js_note) { p_js_note("You are not alone..."); g_js_noteClearAt = now + 5000; }
    Log("JUMPSCARE sting: %s%s", flash ? "flash" : "no flash (another fade runs or no overlay)", p_js_note ? " + text" : "");
}
static void JsStingTick(uint64_t now) {
    if (g_js_flashBackAt && now >= g_js_flashBackAt) { g_js_flashBackAt = 0; if (p_js_fade) p_js_fade(0, 450); }
    if (g_js_noteClearAt && now >= g_js_noteClearAt) { g_js_noteClearAt = 0; if (p_js_note) p_js_note(""); }
}

// ---- the test key ([Hotkey] DebugKey in manifest.ini, off by default): the Input tool reads it, only while the game is in front ----
static int JsTestKey(void) {
    static N3Key k;
    const int hit = N3KeyPressed(&k, "Jumpscare", "Jumpscare", "DebugKey") != 0;
    const char* why = N3InputWhy();
    if (why) Log("JUMPSCARE: %s", why);
    return hit;
}

// ---- the tick (game thread, every frame; work every 100 ms) ----
static void JumpscareTick(void) {
    static uint64_t last;
    if (!g_js_ok) return;
    const uint64_t now = GetTickCount64();
    JsCfg c;
    AcquireSRWLockShared(&g_js_lock); c = g_js_cfg; ReleaseSRWLockShared(&g_js_lock);
    const int key = c.enabled ? JsTestKey() : 0;
    JsStingTick(now);
    if (!key && now - last < 100) return;
    last = now;
    if (!c.enabled && g_js_w.state == JS_IDLE) { g_js_w.nextRoll = 0; return; }
    JsResolveEf();
    JsGateIn gi; JsGateRead(&gi, now);
    const int gate = JsGate(&gi);
    int world = -1; if (gi.gameMain && gi.gsOk && !gi.gs2) world = CurWorld();
    const uint32_t epoch = JsEpochStep(&g_js_ep, gi.gameMain, gi.gsOk ? gi.gs2 : 1, world);
    if (gate != g_js_lastGate && (g_js_w.state != JS_IDLE || now - g_js_gateLog > 30000)) {
        if (g_js_w.state != JS_IDLE) Log("JUMPSCARE gate: %s (wave %s)", JsGateName(gate), JsStateName(g_js_w.state));
        g_js_gateLog = now;
    }
    g_js_lastGate = gate;
    JsIn in; memset(&in, 0, sizeof in);
    in.now = now; in.enabled = c.enabled; in.force = key; in.gate = gate; in.epoch = epoch; in.playerDead = gi.playerDead;
    if (key) Log("JUMPSCARE test key pressed: wave forced (now %s, gate %s)", JsStateName(g_js_w.state), JsGateName(gate));
    if (g_js_w.state == JS_LOADING) JsReadyCount(&in.allReady, &in.anyReady);
    if (g_js_w.state == JS_ACTIVE && gi.gameMain && gi.gsOk && !gi.gs2) JsActiveRead(&in.tracked, &in.alive, &in.farAway);
    else if (g_js_w.state == JS_ACTIVE) { in.tracked = 1; in.alive = 1; }  // no table reads during a load: the epoch / gate end the wave
    if (g_js_w.state == JS_CLEANUP) in.cleanDone = JsCleanupTick(now, !gi.gameMain || !gi.gsOk || gi.gs2, epoch != g_js_w.spawnEpoch);
    const int rollsBefore = g_js_w.rolls;
    const int a = JsWaveStep(&g_js_w, &c, &in);
    switch (a) {
    case JS_A_ROLL_MISS: case JS_A_ROLL_HIT:
        Log("JUMPSCARE roll #%d: %s (chance %d %%, %d hit(s) so far); next roll in %llu s of gameplay", g_js_w.rolls, a == JS_A_ROLL_HIT ? "HIT" : "miss",
            c.chancePct, g_js_w.hits, (unsigned long long)((g_js_w.nextRoll - now) / 1000));
        (void)rollsBefore;
        break;
    case JS_A_FORCE: Log("JUMPSCARE trigger: forced by the debug key; waits for %d ms of safe gameplay", c.settleMs); break;
    case JS_A_LOAD:
        if (!JsPickAndLoad(&g_js_w.rng, c.count)) { Log("JUMPSCARE trigger: no boss roster (every built-in boss excluded by ExcludeChr), wave dropped"); g_js_w.state = JS_IDLE; }
        break;
    case JS_A_STING: JsSting(now); break;
    case JS_A_SPAWN: JsSpawnWave(&g_js_w.rng); break;
    case JS_A_CLEANUP: {
        const int engineOwns = !gi.gameMain || !gi.gsOk || gi.gs2 || epoch != g_js_w.spawnEpoch;
        Log("JUMPSCARE despawn: %s", JsWhyName(g_js_w.why));
        JsCleanupStart(g_js_w.why, engineOwns);
        break; }
    case JS_A_DONE: Log("JUMPSCARE wave over; next roll in %llu s of gameplay", (unsigned long long)((g_js_w.nextRoll - now) / 1000)); break;
    case JS_A_ABORT: Log("JUMPSCARE wave cancelled before the spawn (%s)", !c.enabled ? "mod turned off" : JsGateName(gate)); JsReleaseAll("cancelled"); break;
    case JS_A_GIVEUP: Log("JUMPSCARE wave dropped: no boss resources loaded after %d ms", c.loadTimeoutMs); JsReleaseAll("load timeout"); break;
    default: break;
    }
}
