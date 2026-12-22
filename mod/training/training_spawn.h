// ResEntry, ActorDeadNow, TeamPtr / ActorTeam / CreateBossTeam and PickOwnerWith live in common/boss_spawn.h (shared with Nioh3Jumpscare).
// g_arena_placement (never use the arena native duplicate as a dynamic-spawn owner) lives in the Trips tool (trips_access.h)
static uint32_t g_force_owner;  // debug (bridge 4878): ForceOwner / 'forceowner N' makes PickOwner return N (1 = reproduce the no-live-owner case on any save)
static uint64_t ActorByHandle(uint32_t h);
static float g_sp_ang;  // degrees added to the camera yaw for a plain (non-boss) spawn; set by spawnq, 0 for 'spawn'
static int g_sp_nogauge;  // spawnq: no fake boss bar (autogauge would make every test enemy a boss-bar instance); 'spawn' keeps the old behaviour
static int g_sp_freeowner;  // spawnq / adds (2026-12-03 20:45): pick an owner WITHOUT a live dynamic actor (PickOwnerEx(1)); CreateDynamic keeps one actor per owner (#153920),
                            // so a second queued spawn with the first one's owner would return the first enemy and spawn nothing. 'spawn' / summon keep PickOwner().
static float g_sp_at[4]; static int g_sp_abs; static float g_sp_abs_yaw;  // adds.h: absolute spawn position (cm) + facing instead of "dist in front of the camera"
static int g_sp_hp, g_sp_row = -1;  // elite.h: HP percent (0 = stock) and roster row of the plain spawn being made
static void ElSpawned(uint32_t h, int hpPct, int row);  // elite.h
static void (*g_sp_done)(uint32_t handle, uint32_t owner);  // adds.h: told the CreateDynamic result of an absolute spawn (handle 0 = refused)
static uint32_t g_owner_resv;  // #153920: owner of the inserted boss; skipped while its dynamic actor lives
// needFree (#153920, boss insert): also skip any owner that already has a live dynamic actor (one CreateDynamic actor per owner, see N3OwnerBusy)
static int TrOwnerTakenByTool(uint32_t id);  // below (the Bosses tool's slots)
// 2026-12-05 owner reservation: CreateDynamic builds its actor asynchronously, so a second spawn started within the same few hundred ms still sees the first
// owner as "free" (no live dynamic actor yet) and gets the SAME owner -> CreateDynamic returns / replaces the first enemy (TF3 2026-12-04: 3 queued, 2 alive,
// no warning). Every owner handed out to a free-owner spawn is reserved for OWN_RESV_MS; PickOwnerEx(1) skips reserved owners.
#define OWN_RESV_N 24
#define OWN_RESV_MS 4000
static struct { uint32_t id; DWORD t; } g_own_resv[OWN_RESV_N];
static int OwnerReserved(uint32_t id, DWORD now) {
    for (int i = 0; i < OWN_RESV_N; ++i) if (g_own_resv[i].id == id && now - g_own_resv[i].t < OWN_RESV_MS) return 1;
    return 0;
}
static void OwnerReserve(uint32_t id) {
    if (id <= 1) return;
    const DWORD now = GetTickCount(); int slot = 0; DWORD best = 0;  // reuse this id's slot, else the oldest (an empty slot has age 0xFFFFFFFF)
    for (int i = 0; i < OWN_RESV_N; ++i) {
        if (g_own_resv[i].id == id) { slot = i; break; }
        const DWORD age = g_own_resv[i].id ? now - g_own_resv[i].t : 0xFFFFFFFFu;
        if (age >= best) { best = age; slot = i; }
    }
    g_own_resv[slot].id = id; g_own_resv[slot].t = now;
}
// 2026-12-22: the handle's top digit is not always 1 (seen live: 0x1000...., 0x2000...., 0x3000CC15). Testing only N3_DYN_HANDLE called such an owner free while its
// actor lived, and two enemies got one handle (log 08:21:14: Saito Fuku and a ninja, both 0x3000CC15).
static int OwnerDynAlive(uint32_t id) { for (uint32_t d = 1; d <= 4; ++d) if (ActorByHandle(d << 28 | id)) return 1; return 0; }
struct TrOwnerSkip { int needFree; };
static int TrOwnerSkipFn(uint32_t id, void* ctx) {
    const int needFree = ((const struct TrOwnerSkip*)ctx)->needFree;
    if (id == g_arena_placement) return 1;
    if (id >= 0x3A && id <= 0x3D) return 1;  // AI overhaul 2026-12-22: the fixed ids of raised revenants / helpers / Mujina (a ninja was built on a living revenant's id)
    if (TrOwnerTakenByTool(id)) return 1;  // 2.0.28: a boss another module registered with the Bosses tool holds this owner
    if (needFree && OwnerReserved(id, GetTickCount())) return 1;  // AI overhaul: an owner handed to a plain spawn a moment ago (see OwnerReserved)
    return (needFree || (g_owner_resv && id == g_owner_resv)) && N3OwnerBusy(id, g_owner_resv, needFree, OwnerDynAlive(id));
}
static uint32_t PickOwnerEx(int needFree) {  // a registered placement with a live actor (not the player): enemy records first, then any live registered actor; 1 = the player (team fix below keeps the boss hostile)
    if (g_force_owner) return g_force_owner;
    struct TrOwnerSkip k = {needFree};
    return PickOwnerWith(TrOwnerSkipFn, &k);
}
static uint32_t PickOwner(void) { return PickOwnerEx(0); }
// ---- bridge 4878: team of a CreateDynamic boss (common/boss_spawn.h CreateBossTeam). [Summon] TeamFix / EnemyTeam.
static int g_cfg_teamfix = 1, g_cfg_enemyteam = -1;
// 2.0.28: every boss Training creates is registered with the Bosses tool (slot_add, owner "Training"): the Combat tool's boss list (the one
// source for boss-scoped features, e.g. boss-scoped AI settings) and the Summon tool's owner pick then know it. No tool = no list entry.
static void TrBossRegister(uint32_t handle, uint32_t chr) {
    const N3BossesApi* b = handle ? (const N3BossesApi*)N3ToolGet(N3_BOSSES_SVC, 1, N3_BOSSES_DLL) : NULL;
    if (b && b->slot_add) b->slot_add(handle, chr, "Training");
}
// the Bosses tool knows another mod's live boss on this owner placement (a summoned or inserted boss): never reuse that owner
static int TrOwnerTakenByTool(uint32_t id) {
    const N3BossesApi* b = (const N3BossesApi*)N3ToolGet(N3_BOSSES_SVC, 1, N3_BOSSES_DLL);
    if (!b || !b->slots || id <= 1) return 0;
    N3BossInfo l[24]; memset(l, 0, sizeof l);
    for (int i = 0; i < 24; ++i) l[i].size = sizeof l[i];
    const int n = b->slots(l, 24);
    for (int i = 0; i < n; ++i)
        if (l[i].owner_placement == id && (l[i].state == N3_BS_LOADING || l[i].state == N3_BS_ALIVE) && strcmp(l[i].owner, "Training")) return 1;
    return 0;
}
static uint32_t CreateBoss(uint32_t chr, const float* p, float yaw, uint32_t owner, const char* tag) {
    const uint32_t h = CreateBossTeam(chr, p, yaw, owner, tag, g_cfg_teamfix, g_cfg_enemyteam);
    TrBossRegister(h, chr);
    return h;
}
// ---- boss HP bar for a CreateDynamic boss (bridge 4768). The gauge natives look the boss up by PLACEMENT id: AddBossGaugeRow 1CE7C6C -> FindWrapper 135B78 (sorted registry [c0+0x48], row = {id, wrapper*}) -> wrapper[0] = live actor.
// A dynamic boss has no registry row (its handle 0x1000xxxx is not an id there), so the gauge finds nothing or the owner placement's own actor. We hook FindWrapper: a private id FAKE_GAUGE_ID returns a copy of the owner's wrapper whose live-actor field points at the spawned boss.
#define FAKE_GAUGE_ID 0x7FFF0001u
typedef uint64_t (*FwFn)(uint64_t, uint32_t);
static FwFn o_fw; static uint64_t g_fwbuf[64]; static volatile uint64_t g_fakew;
// bridge 5437: every show uses a fresh fake id (FAKE_GAUGE_ID + n) so no HUD state left by an earlier bar can match it; hide uses the id that was shown
static volatile uint32_t g_fakeid = FAKE_GAUGE_ID, g_fakeid_shown = FAKE_GAUGE_ID;
// GitHub #23 (crash Nioh3.exe+0x4893FB, 2026-11-04): BossGaugeRowsUpdate 1D21EF8 calls FindWrapper every frame and dereferences wrapper[0]
// (actor+0x3B0 -> +8 -> vfunc +0xC0, condition 0x23). A native wrapper's [0] is cleared when its actor dies; our fake wrapper kept the raw actor
// pointer, and the boss-mode tick only hides the bar 1.5 s after the actor leaves the table (player death / shrine rest / area reset). In that
// window the HUD read a freed, reused actor (R14 = the Training boss, ctrl = an image address, vfunc slot garbage). Validate here, in the HUD's
// own call: the actor must still be in the actor table with the same handle and the same +0x3B0 component; else clear wrapper[0] (the row loop
// skips a null actor, as for a dead native boss) and let GaugeTick hide the bar outside the HUD loop.
static uint32_t g_fw_h; static uint64_t g_fw_comp; static volatile LONG g_fw_gone;
// FakeActorLive / ActorSameHandle moved to common/boss_gauge.h (shared with the Bosses tool's HP bar; batch A2).
static int FakeActorLive(uint64_t a, uint32_t want_h, uint64_t want_comp) { return N3FakeActorLive(a, want_h, want_comp); }
static uint64_t ActorSameHandle(uint32_t h) { return N3ActorSameHandle(h); }
static uint64_t Bar2Fw(uint32_t id);  // #154174 insert bar (TwoBars), 0 = not its id
// TrFwResolve: Training's fake ids -> its wrapper copies, 0 = not ours. With the Bosses tool (tools/bosses) it is a resolver on the
// tool's FindWrapper hook (bosses_abi.h fw_add; o_fw = the tool's fw_orig); without it Training hooks 135B78 itself (h_fw).
static uint64_t TrFwResolve(uint32_t id) {
    { uint64_t w2 = Bar2Fw(id); if (w2) return w2; }
    if ((id == g_fakeid || id == g_fakeid_shown) && (id & 0xFFFF0000u) == 0x7FFF0000u && g_fakew) {
        uint64_t a = g_fwbuf[0];
        if (a && !FakeActorLive(a, g_fw_h, g_fw_comp)) {
            // GitHub #94: a dark-realm form is a new actor on the same handle.
            // Clearing wrapper[0] here hid the bar (live 06:12:25) before the
            // slot retarget. Point the bar at the new actor instead.
            uint64_t neu = g_fw_h ? ActorSameHandle(g_fw_h) : 0; uint64_t comp = 0;
            if (neu && neu != a) {
                g_fwbuf[0] = neu; if (Rd64(neu + 0x3B0, &comp) && comp) g_fw_comp = comp;
                Log("GAUGE form kept: handle %08X actor %p -> %p", g_fw_h, (void*)a, (void*)neu);
            } else { g_fwbuf[0] = 0; InterlockedExchange(&g_fw_gone, 1); }
        }
        return g_fakew;
    }
    return 0;
}
static uint64_t h_fw(uint64_t cm, uint32_t id) {
    const uint64_t w = TrFwResolve(id);
    return w ? w : o_fw(cm, id);
}
static uint64_t ActorByHandle(uint32_t h);
static struct { int pending, shown; uint32_t handle, owner, seq; int bindNew; uint64_t actor; DWORD t0, tHide, tVis; int waitLog; } g_gg;
// user #9685: the boss bar showed at spawn +16 ms while the Fight now screen was still black (fade overlay / load cover; log 01:29:29.67 vs screen
// visible ~01:29:30.7). [Summon] BossBarAfterVisibleMs (default 600, -1 = old: at once): the bar waits until the screen is visible (BhScreenVisible:
// GAMESTATE[2] 0, no mission-load sequencer state, our fade clear) + this many ms, max 60 s.
static int g_cfg_bar_vis = 600; static int BhScreenVisible(int* why);
// bridge 4801: the native HideBossGauge (queued event) leaves the empty frame on screen. Do what BossGaugeSetup does for unused rows by hand: clear the row vector (hud+0x3C0, 1CEE8C8),
// hide the 3 row elements (type 0xF5) and the 42 detail elements (type 0xF6) with 5D1D8C(elem,0), then hide the HUD (1CEC2E0).
static int g_hudHidden; static int g_cfg_freshid = 1, g_cfg_gaugereset = 1; static uint32_t g_gaugeN; static int g_elemsHidden; static DWORD g_elemShowAt;
// the HUD calls moved to common/boss_gauge.h (N3GaugeForceHideHud / N3GaugeElemVisHud); Training keeps its state and log lines.
static void GaugeForceHide(const char* why) {
    uint64_t hud = 0; int rowClear = 1; unsigned long code = 0;
    const int r = N3GaugeForceHideHud(&hud, &rowClear, &code);
    if (!r) { Log("GAUGE force hide (%s): no HUD", why); return; }
    // TASK #194914: 1CEE8C8 has no unique pattern (rvas.json "none": v2.02 only). Elsewhere only the row-vector clear is skipped.
    if (!rowClear) { static volatile LONG once; if (!InterlockedExchange(&once, 1)) { Log("GAUGE force hide: row clear 1CEE8C8 is v2.02 only, skipped on this build (elements / HUD still hidden)"); PSkip_NoteAddr("Training", 0x1CEE8C8, NULL); } }
    if (r < 0) { Log("GAUGE force hide exception %08lX (%s)", code, why); return; }
    g_hudHidden = 1; g_elemsHidden = 1;
    Log("GAUGE force hide done (%s), hud %p", why, (void*)hud);
}
// bridge 12666: after a force hide the rows/details stay hidden (a summon after despawn shows no bar): set their visibility back on. rows: type 0xF5 x3, details: type 0xF6 x42
static void GaugeElemVis(int rows, int details, uint8_t on) {
    unsigned long code = 0;
    const int r = N3GaugeElemVisHud(rows, details, on, &code);
    if (!r) { Log("GAUGE elem vis: no HUD"); return; }
    if (r < 0) { Log("GAUGE elem vis exception %08lX", code); return; }
    if (on) g_hudHidden = 0;
    Log("GAUGE elem vis rows %d details %d -> %d", rows, details, on);
}
static DWORD g_forceHideAt;
// TASK #154174: TwoBars (retired 2.0.28, always 0). 1 = the inserted boss gets its own bar slot next to the fight bar: own fake id range
// (N3Bar2Id), own wrapper copy and #23 identity, and every show passes both ids to ShowBossGauge (it rebuilds all rows, max 3).
static int g_cfg_bi_two;
static struct { int pending, shown; uint32_t handle, owner, id, h, n; uint64_t comp; DWORD t0, tVis, tHide; int waitLog; volatile uint64_t w; volatile LONG gone; uint64_t buf[64]; } g_b2;
static int Bar2Up(void) { return g_cfg_bi_two && g_b2.shown; }
static void GaugeShowIds(const char* why);
static void FakeGaugeDrop(void) { g_fwbuf[0] = 0; g_fakew = 0; g_gg.tHide = 0; }
static void FakeGaugeHide(const char* why) {  // the native hide is a queued message that looks the id up again later: keep the fake wrapper valid for 3 s (GaugeTick drops it)
    g_gg.pending = 0; g_elemShowAt = 0; if (!g_gg.shown) return;
    if (N3BarHideKind(1, Bar2Up()) == BH_REBUILD) {  // #154174: the insert bar stays; rebuild the rows without the fight bar (no HUD-wide hide)
        g_gg.shown = 0; g_gg.tHide = GetTickCount() | 1; Log("GAUGE fight bar 0x%X hidden (%s), insert bar 0x%X kept", g_fakeid_shown, why, g_b2.id); GaugeShowIds(why); return;
    }
    ((void (*)(uint32_t, uint32_t, uint32_t))GrFn(0x1C208BC))(g_fakeid_shown, 0, 0);
    g_gg.shown = 0; g_gg.tHide = GetTickCount() | 1; Log("GAUGE HideBossGauge(fake id) (%s)", why);
    GaugeForceHide(why); g_forceHideAt = GetTickCount() + 700; if (!g_forceHideAt) g_forceHideAt = 1;  // again after the queued native hide ran
}
static void FakeGaugeRequest(uint32_t handle, uint32_t owner) {  // the actor enters the table a few ms after CreateDynamic: GaugeTick finishes the job
    if (!o_fw) { ((void (*)(uint32_t, uint32_t, uint32_t))GrFn(0x1D115D4))(handle, 0, 0); Log("GAUGE FindWrapper hook missing: legacy ShowBossGauge(0x%X)", handle); return; }
    FakeGaugeHide("new request"); FakeGaugeDrop(); g_gg.pending = 1; g_gg.handle = handle; g_gg.owner = owner; g_gg.t0 = GetTickCount(); g_gg.tVis = 0; g_gg.waitLog = 0; g_gg.seq = g_newSeq; g_gg.actor = 0; g_gg.bindNew = g_watch && g_watch_id == handle;
}
// #6711: hide the boss bar the instant its boss is killed (h_cond skip or ForceKillActor), not at boss-mode end (4.5 s later). Only the actor the shown
// bar points at (g_fwbuf[0]) and only if it is really dead (hp+0x48 == 1 or HP 0). FakeGaugeHide sets shown = 0, so the later "boss mode end" hide is a no-op;
// the next FakeGaugeRequest shows the HUD again through the g_hudHidden path. No game-state change, only the HUD.
static void GaugeHideOnKill(uint64_t a, const char* why) {
    if (!a) return;
    uint64_t cur = 1, mx = 0; int dead = 0;
    if (!ActorDeadNow(a, &dead, &cur, &mx)) { Log("GAUGE kill-hide (%s): actor %p not dead (hp+48 %d, HP %llu / %llu), bar kept", why, (void*)a, dead, cur, mx); return; }
    if (g_gg.shown && g_fakew && g_fwbuf[0] == a) { Log("GAUGE kill-hide (%s): boss %p dead, hiding the bar now", why, (void*)a); FakeGaugeHide("boss killed"); }
    KillFadeNow(a);  // only our summoned boss with DeathBlowRequired=0 (checked inside)
}
static void Bar2Tick(void);
static __attribute__((noinline)) void GaugeTick(void) {
    Bar2Tick();  // #154174 (a no-op: the second bar is never requested since 2.0.28)
    { uint64_t ka = g_killHideAct; if (ka) { g_killHideAct = 0; BossKilledNow(ka, "lethal hit, death-blow revive skipped"); } }
    if (InterlockedExchange(&g_fw_gone, 0)) { Log("GAUGE guard (#23): the bar's boss left the actor table or was replaced, row actor cleared; hiding the bar now"); FakeGaugeHide("boss gone (gauge guard)"); }
    if (g_forceHideAt && (int)(GetTickCount() - g_forceHideAt) >= 0) { g_forceHideAt = 0; GaugeForceHide("delayed"); }
    if (g_gg.tHide && GetTickCount() - g_gg.tHide > 3000) FakeGaugeDrop();
    if (g_elemShowAt && (int)(GetTickCount() - g_elemShowAt) >= 0) { g_elemShowAt = 0; if (g_gg.shown || Bar2Up()) { GaugeElemVis(1, 0, 1); g_elemsHidden = 0; } }
    if (!g_gg.pending) return;
    if (g_gg.bindNew && !g_gg.actor && g_newSeq != g_gg.seq && g_newH == g_gg.handle) g_gg.actor = g_newActor;
    uint64_t a = g_gg.bindNew ? g_gg.actor : ActorByHandle(g_gg.handle);
    if (!a) { if (GetTickCount() - g_gg.t0 > 4000) { Log("GAUGE actor 0x%X never appeared, no bar", g_gg.handle); g_gg.pending = 0; } return; }
    if (g_cfg_bar_vis >= 0) {  // #9685
        DWORD nowg = GetTickCount(); int why = 0;
        if (!BhScreenVisible(&why) && nowg - g_gg.t0 < 60000) { g_gg.tVis = 0; if (!g_gg.waitLog) { g_gg.waitLog = 1; Log("GAUGE bar held until the boss is on a visible screen (%s, BossBarAfterVisibleMs %d, #9685)", why == 1 ? "GAMESTATE[2] load cover" : why == 2 ? "mission load sequencer" : "fade overlay", g_cfg_bar_vis); } return; }
        if (!g_gg.tVis) g_gg.tVis = nowg;
        if (nowg - g_gg.tVis < (DWORD)g_cfg_bar_vis && nowg - g_gg.t0 < 60000) return;
        Log("GAUGE bar shown +%lu ms after the boss request (screen visible %lu ms, #9685)", nowg - g_gg.t0, nowg - g_gg.tVis);
    }
    uint64_t cm = 0, tmpl = 0; GrRd64(Grva(0x45B9E40), &cm);
    if (g_gg.owner > 1 && cm) tmpl = o_fw(cm, g_gg.owner);
    memset(g_fwbuf, 0, sizeof g_fwbuf);
    if (tmpl) { __try { memcpy(g_fwbuf, (void*)tmpl, sizeof g_fwbuf); } __except (EXCEPTION_EXECUTE_HANDLER) { memset(g_fwbuf, 0, sizeof g_fwbuf); } }
    g_fwbuf[0] = a; *(uint32_t*)((uint8_t*)g_fwbuf + 0xD4) = 0;
    g_fw_h = g_gg.handle; g_fw_comp = 0; Rd64(a + 0x3B0, &g_fw_comp); InterlockedExchange(&g_fw_gone, 0);  // #23 guard identity  // name text id from the actor's charParam
    g_fakew = (uint64_t)g_fwbuf;
    if (g_hudHidden) {  // bridge 4942: GaugeForceHide hid the gauge HUD (1CEC2E0(hud,0)): show it again before the new bar, else rounds 2+ have no boss bar
        uint64_t root = 0, hud = 0; GrRd64(Grva(0x45C84A8), &root);
        if (root && Rd64(root + TrBossHudOff(), &hud) && hud) { __try { ((void (*)(uint64_t, uint8_t))GrFn(0x1CEC2E0))(hud, 1); } __except (EXCEPTION_EXECUTE_HANDLER) { } }
        g_hudHidden = 0;
    }
    g_forceHideAt = 0;  // bridge 4942: a retry hides the old bar and shows the new one 300 ms later: the delayed force-hide of the old bar must not hit the new one
    if (g_cfg_freshid) g_fakeid = FAKE_GAUGE_ID + (++g_gaugeN & 0xFFF);
    g_fakeid_shown = g_fakeid;
    {   // bridge 5479: BossGaugeSetup 1D05824 starts with hud vf50 (1CFD6D4 -> 563754) = (hud+0x2C == 0 && hud+0x1F == 0). Show runs 70781C(hud) which sets hud+0x2C = 1 (opening);
        // only the native hide/close state machine puts it back to 0, and GaugeForceHide bypasses that, so every bar after the first was refused (rows stayed 0). Reset the idle state first.
        uint64_t root = 0, hud = 0; GrRd64(Grva(0x45C84A8), &root); if (root) Rd64(root + TrBossHudOff(), &hud);
        __try { if (hud) {
            uint32_t s2c = *(uint32_t*)(hud + 0x2C); uint8_t s1f = *(uint8_t*)(hud + 0x1F);
            Log("GAUGE pre-show #%u: hud+2C=%u hud+1F=%u%s", g_gaugeN, s2c, s1f, (s2c || s1f) && g_cfg_gaugereset ? " -> reset to 0" : "");
            if (g_cfg_gaugereset) { *(uint32_t*)(hud + 0x2C) = 0; *(uint8_t*)(hud + 0x1F) = 0; }
        } } __except (EXCEPTION_EXECUTE_HANDLER) { }
    }
    ((void (*)(uint32_t, uint32_t, uint32_t))GrFn(0x1D115D4))(g_fakeid, Bar2Up() ? g_b2.id : 0, 0);  // #154174: insert bar kept in row 2
    g_gg.pending = 0; g_gg.shown = 1;
    if (g_elemsHidden) { g_elemShowAt = GetTickCount() + 250; if (!g_elemShowAt) g_elemShowAt = 1; }  // bridge 12666: force hide left the row elements hidden: show them again after the native row exists
    {   // bridge 5437 diag: ShowBossGauge (1D05824) is synchronous; it needs hud vfunc +0x50 true, a FindWrapper hit and 4892A8(actor) false. rows = bars added.
        uint64_t root = 0, hud = 0, r0 = 0, r1 = 0; int v50 = -1, blk = -1; GrRd64(Grva(0x45C84A8), &root); if (root) Rd64(root + TrBossHudOff(), &hud);
        __try { if (hud) { v50 = ((uint8_t (*)(uint64_t))(*(uint64_t*)(*(uint64_t*)hud + 0x50)))(hud); r0 = *(uint64_t*)(hud + 0x3C0); r1 = *(uint64_t*)(hud + 0x3C8); } blk = ((uint8_t (*)(uint64_t))GrFn(0x4892A8))(a); } __except (EXCEPTION_EXECUTE_HANDLER) { }
        Log("GAUGE diag #%u: hud %p vf50=%d rows=%lld actorBlocked(4892A8)=%d", g_gaugeN, (void*)hud, v50, r0 ? (long long)((r1 - r0) / 0x60) : -1LL, blk);
    }
    Log("GAUGE ShowBossGauge(fake id 0x%X, row 2 0x%X) for actor %p (handle 0x%X, wrapper template owner %u -> %p)", g_fakeid, Bar2Up() ? g_b2.id : 0, (void*)a, g_gg.handle, g_gg.owner, (void*)tmpl);
}
// ---- TASK #154174 insert bar (TwoBars). Same recipe as GaugeTick for the fight bar, own state; see common/boss_gauge_calc.h N3GaugeIds / N3BarHideKind.
static uint64_t Bar2Fw(uint32_t id) {  // in the HUD's FindWrapper call: our id -> our wrapper copy, with the #23 / #94 identity checks
    if (!g_cfg_bi_two || !g_b2.w || id != g_b2.id || (id & 0xFFFF0000u) != 0x7FFF0000u) return 0;
    uint64_t a = g_b2.buf[0];
    if (a && !FakeActorLive(a, g_b2.h, g_b2.comp)) {
        uint64_t neu = g_b2.h ? ActorSameHandle(g_b2.h) : 0, comp = 0;
        if (neu && neu != a) { g_b2.buf[0] = neu; if (Rd64(neu + 0x3B0, &comp) && comp) g_b2.comp = comp; Log("GAUGE2 form kept: handle %08X actor %p -> %p", g_b2.h, (void*)a, (void*)neu); }
        else { g_b2.buf[0] = 0; InterlockedExchange(&g_b2.gone, 1); }
    }
    return g_b2.w;
}
static __attribute__((noinline)) void GaugeShowIds(const char* why) {  // one ShowBossGauge with every live fake id (it rebuilds all rows)
    uint32_t ids[3]; N3GaugeIds(g_gg.shown, g_fakeid_shown, Bar2Up(), g_b2.id, ids);
    if (!ids[0]) return;
    uint64_t root = 0, hud = 0, r0 = 0, r1 = 0; GrRd64(Grva(0x45C84A8), &root); if (root) Rd64(root + TrBossHudOff(), &hud);
    __try {
        if (hud && g_hudHidden) { ((void (*)(uint64_t, uint8_t))GrFn(0x1CEC2E0))(hud, 1); g_hudHidden = 0; }
        if (hud && g_cfg_gaugereset) { *(uint32_t*)(hud + 0x2C) = 0; *(uint8_t*)(hud + 0x1F) = 0; }  // bridge 5479 idle state, as GaugeTick
    } __except (EXCEPTION_EXECUTE_HANDLER) { }
    g_forceHideAt = 0;
    ((void (*)(uint32_t, uint32_t, uint32_t))GrFn(0x1D115D4))(ids[0], ids[1], ids[2]);
    if (g_elemsHidden) { g_elemShowAt = GetTickCount() + 250; if (!g_elemShowAt) g_elemShowAt = 1; }
    __try { if (hud) { r0 = *(uint64_t*)(hud + 0x3C0); r1 = *(uint64_t*)(hud + 0x3C8); } } __except (EXCEPTION_EXECUTE_HANDLER) { }
    Log("GAUGE2 show (%s): ShowBossGauge(0x%X, 0x%X, 0x%X) rows=%lld", why, ids[0], ids[1], ids[2], r0 ? (long long)((r1 - r0) / 0x60) : -1LL);
}
static void Bar2Hide(const char* why) {
    g_b2.pending = 0; if (!g_b2.shown) return;
    int k = N3BarHideKind(1, g_gg.shown);
    g_b2.shown = 0; g_b2.tHide = GetTickCount() | 1;
    if (k == BH_REBUILD) { Log("GAUGE2 insert bar 0x%X hidden (%s), fight bar 0x%X kept", g_b2.id, why, g_fakeid_shown); GaugeShowIds(why); return; }
    ((void (*)(uint32_t, uint32_t, uint32_t))GrFn(0x1C208BC))(g_b2.id, 0, 0);
    Log("GAUGE2 HideBossGauge(0x%X) (%s), last bar", g_b2.id, why);
    GaugeForceHide(why); g_forceHideAt = GetTickCount() + 700; if (!g_forceHideAt) g_forceHideAt = 1;
}
// Bar2Request / the BiHostBar* host functions went with 2.0.28: an inserted boss's bar is the Bosses tool's (g_cfg_bi_two stays 0,
// so the insert-bar slot below is dormant).
static __attribute__((noinline)) void Bar2Tick(void) {
    if (!g_cfg_bi_two) return;
    if (InterlockedExchange(&g_b2.gone, 0)) { Log("GAUGE2 guard (#23): the insert bar's boss left the actor table or was replaced; hiding it"); Bar2Hide("insert boss gone (gauge guard)"); }
    if (g_b2.tHide && GetTickCount() - g_b2.tHide > 3000) { g_b2.w = 0; g_b2.buf[0] = 0; g_b2.tHide = 0; }
    if (!g_b2.pending) return;
    uint64_t a = ActorByHandle(g_b2.handle);
    if (!a) { if (GetTickCount() - g_b2.t0 > 4000) { Log("GAUGE2 actor 0x%X never appeared, no insert bar", g_b2.handle); g_b2.pending = 0; } return; }
    if (g_cfg_bar_vis >= 0) {  // #9685, as GaugeTick
        DWORD nowg = GetTickCount(); int why = 0;
        if (!BhScreenVisible(&why) && nowg - g_b2.t0 < 60000) { g_b2.tVis = 0; if (!g_b2.waitLog) { g_b2.waitLog = 1; Log("GAUGE2 insert bar held until the screen is visible (%d)", why); } return; }
        if (!g_b2.tVis) g_b2.tVis = nowg;
        if (nowg - g_b2.tVis < (DWORD)g_cfg_bar_vis && nowg - g_b2.t0 < 60000) return;
    }
    uint64_t cm = 0, tmpl = 0; GrRd64(Grva(0x45B9E40), &cm);
    if (g_b2.owner > 1 && cm) tmpl = o_fw(cm, g_b2.owner);
    memset(g_b2.buf, 0, sizeof g_b2.buf);
    if (tmpl) { __try { memcpy(g_b2.buf, (void*)tmpl, sizeof g_b2.buf); } __except (EXCEPTION_EXECUTE_HANDLER) { memset(g_b2.buf, 0, sizeof g_b2.buf); } }
    g_b2.buf[0] = a; *(uint32_t*)((uint8_t*)g_b2.buf + 0xD4) = 0;
    g_b2.h = g_b2.handle; g_b2.comp = 0; Rd64(a + 0x3B0, &g_b2.comp); InterlockedExchange(&g_b2.gone, 0);
    g_b2.id = N3Bar2Id(++g_b2.n); g_b2.w = (uint64_t)g_b2.buf;
    g_b2.pending = 0; g_b2.shown = 1;
    Log("GAUGE2 insert bar for actor %p (handle 0x%X, owner %u -> %p), fake id 0x%X, fight bar %s", (void*)a, g_b2.handle, g_b2.owner, (void*)tmpl, g_b2.id, g_gg.shown ? "kept" : "none");
    GaugeShowIds("insert bar");
}
static int g_cfg_gate;  // [Return] ReturnGate (defined with the gate code)
static int g_cfg_autoretry = 1;  // [Summon] AutoRetryOnDeath (merged with jumpfix InstantRespawn #7118). user #13229/#13230: ALWAYS 1 in Training/Rematch (ini and API cannot turn it off); see TrainTick / TrainLost
static uint32_t g_practice_arena_mission;  // human #121995, see NativeFirst
// Boss Rush flow (Boss Rematch, training_rush_flow.h): sessionNext = the next session is a rush fight (no Practice, no retry, no round-1
// warp, no Return gate: a beaten player ends it and counts in losses); travel = the arena row (mission) the pending Boss Rush trip goes to
// (no boss: StartArenaEx noBoss); travelBoss = the boss mission placed in that arena on arrival under the travel's own cover (one load,
// RushTravelArrive); sessions = rush sessions started (Boss Rematch: the boss started); the run's arena keeps its own native boss deleted
// (suppress*). trace* = the RUSHTRACE timeline of the current trip / fight (training_rush_flow.h RushTrace).
#include "rush_flow_calc.h"
// C1 slice 2: travel / travelBoss / travelRefused / suppress* moved to the Trips tool (tools/trips/trips_rush.h; TpTravel() reads travel).
static struct { int sessionNext, session; volatile LONG losses, sessions;
                int traceOn, tracePhase, traceN; DWORD traceT0, traceHitAt, traceNextPoll; uint64_t traceHp; RushCoverCount traceCovers; RushDefeat defeat; uint64_t defeatBoss; DWORD defeatAiAt; DWORD clearAt; int gateWorld; float gatePos[3]; } g_rf;
static void RushSessionTake(void);  // training_rush_flow.h
static void RushTrace(int phase, const char* fmt, ...);
static void RushTraceBegin(const char* what);
static void RushLost(void);
static int g_practice_next;  // user #13223: set by Boss Rematch's Practice pages before the session starts; consumed into g_tr.practice
static struct { int active, round, nodeath, beaten, hasStart, bodyGone, lost, practice, arena; uint32_t chr, bgm; char tok[32]; DWORD tCmd, tWin, tBeat, tRespawn, tReport, tFade, tFadeAt; uint64_t fadeAct; float pp[4], bp[3], face; } g_tr;  // pp/bp/face: round-1 player and boss spawn pose (bridge 5310)
// bridge 5467: spawn placement. No native raycast/collision query is known (see TECH_DEBT), so walkability is proven two other ways:
// (1) the player's own recent trail (0.5 s samples, 20 s): a point the player stood on is on the floor and connected to the player; (2) a post-spawn progress check
// (VerifyTick): a boss that has not closed in after 5 s is deleted and respawned at the next candidate. Candidate order: trail points 4-9 m away, then a fan around the camera
// front (Distance, 5 m, 8 m; angles 0/+-45/+-90/+-135/180), last the player's own spot offset 1.5 m. Every candidate is logged.
#include "retry_pose.h"  // GH #158: floor proof for the retry pose (grounded trail samples)
static int CurWorld(void); static int RpSampleOk(void);
#define TRAILN 40
#define MAXCAND 40
static struct { float p[3]; DWORD t; } g_trail[TRAILN]; static int g_trN, g_trHead; static DWORD g_trLast; static float g_trPrev[3];
static struct { float p[3]; char kind[12]; } g_cand[MAXCAND]; static int g_ncand, g_candIdx;
static struct { int active, attempt; uint32_t h; DWORD t0, respawnAt; float d0; } g_vf;
static int g_cfg_spawnverify = 1; static DWORD g_candFor;
static void TrailTick(void) {
    DWORD now = GetTickCount(); if (now - g_trLast < 500) return; g_trLast = now;
    float pos[4]; if (!PlayerPos(pos)) return;
    float jx = pos[0] - g_trPrev[0], jz = pos[2] - g_trPrev[2];
    if (g_trN && jx * jx + jz * jz > 2500.0f * 2500.0f) g_trN = 0;  // warp / world change: the old trail is not connected
    g_trPrev[0] = pos[0]; g_trPrev[1] = pos[1]; g_trPrev[2] = pos[2];
    g_trail[g_trHead].p[0] = pos[0]; g_trail[g_trHead].p[1] = pos[1]; g_trail[g_trHead].p[2] = pos[2]; g_trail[g_trHead].t = now;
    g_trHead = (g_trHead + 1) % TRAILN; if (g_trN < TRAILN) g_trN++;
    RpSampleTick(pos, CurWorld(), now, RpSampleOk(), g_tr.hasStart ? g_tr.pp : 0);  // GH #158
}
static void AddCand(const char* kind, float x, float y, float z) { if (g_ncand >= MAXCAND) return; g_cand[g_ncand].p[0] = x; g_cand[g_ncand].p[1] = y; g_cand[g_ncand].p[2] = z; snprintf(g_cand[g_ncand].kind, sizeof g_cand[0].kind, "%s", kind); g_ncand++; }
static void BuildCandidates(const float* pos, float camYaw, float dist) {
    g_ncand = 0; g_candIdx = 0;
    DWORD now = GetTickCount();
    for (int pass = 0; pass < 3; ++pass) {  // trail points nearest to 6 m first (at most 3, at least 1.5 m apart)
        int best = -1; float bd = 1e9f;
        for (int i = 0; i < g_trN; ++i) {
            float dx = g_trail[i].p[0] - pos[0], dz = g_trail[i].p[2] - pos[2], dy = g_trail[i].p[1] - pos[1], h = sqrtf(dx * dx + dz * dz);
            if (h < 400.0f || h > 900.0f || fabsf(dy) > 250.0f || now - g_trail[i].t > 20000) continue;
            int dup = 0; for (int k = 0; k < g_ncand; ++k) { float ex = g_cand[k].p[0] - g_trail[i].p[0], ez = g_cand[k].p[2] - g_trail[i].p[2]; if (ex * ex + ez * ez < 150.0f * 150.0f) dup = 1; }
            if (dup) continue;
            float sc = fabsf(h - 600.0f); if (sc < bd) { bd = sc; best = i; }
        }
        if (best >= 0) AddCand("trail", g_trail[best].p[0], g_trail[best].p[1], g_trail[best].p[2]);
    }
    static const float ang[8] = {0, 45, -45, 90, -90, 135, -135, 180};
    float rings[3] = {dist, 500.0f, 800.0f};
    for (int r = 0; r < 3; ++r) for (int a = 0; a < 8; ++a) {
        float dx, dz; FwdVec(camYaw + ang[a], &dx, &dz); AddCand("fan", pos[0] + dx * rings[r], pos[1], pos[2] + dz * rings[r]);
    }
    float dx, dz; FwdVec(camYaw + 180.0f, &dx, &dz); AddCand("self", pos[0] + dx * 150.0f, pos[1], pos[2] + dz * 150.0f);
    Log("SPAWNPOS %d candidates (trail %d samples, player %.0f %.0f %.0f camyaw %.1f)", g_ncand, g_trN, pos[0], pos[1], pos[2], camYaw);
    for (int i = 0; i < g_ncand && i < 12; ++i) Log("SPAWNPOS cand %d %s %.0f %.0f %.0f", i, g_cand[i].kind, g_cand[i].p[0], g_cand[i].p[1], g_cand[i].p[2]);
}
static void TrainClear(const char* why);
static void VerifyTick(void) {
    DWORD now = GetTickCount();
    if (g_vf.respawnAt && (int)(now - g_vf.respawnAt) >= 0) { g_vf.respawnAt = 0; g_sp.t0 = now; g_sp.active = 1; return; }
    if (!g_vf.active || !g_cfg_spawnverify) return;
    DWORD dt = now - g_vf.t0; if (dt < 5000) return;
    uint64_t a = ActorByHandle(g_vf.h); float pos[4];
    if (!a || !PlayerPos(pos)) { g_vf.active = 0; return; }
    float bx = *(float*)(a + 0x110), bz = *(float*)(a + 0x118), dx = bx - pos[0], dz = bz - pos[2], d = sqrtf(dx * dx + dz * dz);
    g_vf.active = 0;
    if (d > 700.0f && d > g_vf.d0 * 0.8f && g_candIdx + 1 < g_ncand && g_vf.attempt < 3) {
        Log("SPAWNPOS verify: boss 0x%X still %.0f from the player after %lu ms (start %.0f): stuck, respawn at the next candidate", g_vf.h, d, dt, g_vf.d0);
        g_candIdx++; g_vf.attempt++; TrainClear("spawn stuck");
        g_tr.hasStart = 0; g_vf.respawnAt = now + 500; return;
    }
    Log("SPAWNPOS verify: boss 0x%X %.0f from the player after %lu ms (start %.0f), attempt %d: %s", g_vf.h, d, dt, g_vf.d0, g_vf.attempt, d > 700.0f ? "not closing but out of candidates" : "ok");
}
static void SumNoDeathRelease(const char* why); static int PlayerSetNoDeath(int on); static int g_cfg_tr_nodeath_summon = 0, g_tr_nodeath_now, g_sum_nodeath;  // user #13197: SummonNoDeath default 0; g_sum_nodeath = NoDeath was switched on by a summon
static void SpawnTick(void) {
    if (!g_sp.active) return;
    uint64_t e = ResEntry(g_sp.id);
    DWORD dt = GetTickCount() - g_sp.t0;
    if (!e || !*(uint8_t*)(e + 0x2c8)) {
        static DWORD s_lastDiag; if (dt / 5000 != s_lastDiag / 5000 || dt < 100) { s_lastDiag = dt; Log("SPAWN %u: waiting %lu ms, resource entry %p flag2c8 %d", g_sp.id, dt, (void*)e, e ? (int)*(uint8_t*)(e + 0x2c8) : -1); }
        if (dt > 30000) { Log("SPAWN %u: resources not ready after %lu ms, giving up (entry %p)", g_sp.id, dt, (void*)e); g_sp.active = 0; if (g_sp_abs) { g_sp_abs = 0; if (g_sp_done) g_sp_done(0, 0); } }
        return;
    }
    float pos[4]; uint64_t ch = PlayerChar();
    if (!PlayerPos(pos) || !ch) { Log("SPAWN %u: no player", g_sp.id); g_sp.active = 0; if (g_sp_abs) { g_sp_abs = 0; if (g_sp_done) g_sp_done(0, 0); } return; }
    // spawn dist units in front of the player (camera yaw), facing the player
    float cy = CamYawDeg(), dx, dz; if (!g_sp.boss) cy += g_sp_ang;  // spawnq angle (TEST.md): 0 = straight ahead, 90 = right ...
    FwdVec(cy, &dx, &dz);
    __attribute__((aligned(16))) float p[4] = {pos[0] + dx * g_sp.dist, pos[1], pos[2] + dz * g_sp.dist, 1.0f};
    if (g_sp_abs && !g_sp.boss) { p[0] = g_sp_at[0]; p[1] = g_sp_at[1]; p[2] = g_sp_at[2]; cy = g_sp_abs_yaw + 180.0f; }  // adds.h: absolute position; face = cy + 180 below
    if (g_sp.boss && g_cfg_spawnverify) {
        if (!g_vf.attempt && g_candFor != g_sp.t0) { g_candFor = g_sp.t0; BuildCandidates(pos, cy, g_sp.dist); }
        if (g_candIdx < g_ncand) { p[0] = g_cand[g_candIdx].p[0]; p[1] = g_cand[g_candIdx].p[1]; p[2] = g_cand[g_candIdx].p[2]; }
        float ddx = p[0] - pos[0], ddz = p[2] - pos[2];
        Log("SPAWNPOS chosen cand %d/%d (%s) %.0f %.0f %.0f, %.0f from the player; rejected so far: %d", g_candIdx, g_ncand, g_candIdx < g_ncand ? g_cand[g_candIdx].kind : "none", p[0], p[1], p[2], sqrtf(ddx * ddx + ddz * ddz), g_candIdx);
        float fx = pos[0] - p[0], fz = pos[2] - p[2];  // face the player
        cy = atan2f(-fx, -fz) * 57.2957795f;
    }
    uint32_t owner = g_sp.owner ? g_sp.owner : (g_sp_freeowner && !g_sp.boss) ? PickOwnerEx(1) : PickOwner();
    if (g_sp_freeowner && !g_sp.boss && !g_sp.owner) OwnerReserve(owner);  // see OwnerReserved: the next spawn must not get the same owner while this actor is still being built
    if (g_sp_freeowner && !g_sp.boss && owner && OwnerDynAlive(owner))
        Log("SPAWNQ WARNING owner %u already has a live dynamic actor (CreateDynamic keeps one actor per owner, #153920): this spawn returns that enemy instead of a new one", owner);
    if (owner <= 1 && g_sp.boss && g_cfg_ownwait > 0 && !g_sp.tOwn) g_sp.tOwn = GetTickCount();
    if (owner <= 1 && g_sp.boss && g_sp.tOwn && GetTickCount() - g_sp.tOwn < (DWORD)g_cfg_ownwait) return;  // summon: keep retrying the owner pick
    if (owner <= 1) { Log("SPAWN WARNING no live registered actor to own the boss: owner = player"); DumpOwnerState("spawn-no-owner"); g_dump_pending = 1; g_dump_owner = owner; }
    float face = cy + 180.0f;
    if (g_tr.active && g_sp.boss) {  // bridge 5310: after "player beaten" the live player pose is a ragdoll/knock-up (Y 19756, 16260): every later round reuses the round-1 pose, no live height
        if (!g_tr.hasStart) { memcpy(g_tr.pp, pos, 4 * sizeof(float)); g_tr.bp[0] = p[0]; g_tr.bp[1] = p[1]; g_tr.bp[2] = p[2]; g_tr.face = face; g_tr.hasStart = 1; }
        else { p[0] = g_tr.bp[0]; p[1] = g_tr.bp[1]; p[2] = g_tr.bp[2]; face = g_tr.face; Log("SPAWN round %d: round-1 pose %.0f %.0f %.0f (player live %.0f %.0f %.0f)", g_tr.round, p[0], p[1], p[2], pos[0], pos[1], pos[2]); }
    }
    g_nsnap = Actors(g_snap, 1024);
    // AI overhaul: a plain spawn (spawnq / elite / adds) is a regular enemy, never registered with the Bosses tool as a Training boss slot
    uint32_t r = g_sp.boss ? CreateBoss(g_sp.id, p, face, owner, "SPAWN") : CreateBossTeam(g_sp.id, p, face, owner, "SPAWN", g_cfg_teamfix, g_cfg_enemyteam);
    g_watch = r != 0; g_watch_id = r; g_watch_t0 = GetTickCount(); g_watch_chr = g_sp.id; g_watch_slot = r ? g_sp.slot : -1; g_watch_session = r && g_tr.active && g_sp.boss && g_sp.slot < 0;
    Log("SPAWN %u: resources ready after %lu ms; camyaw %.1f fwd %.2f %.2f; CreateDynamic(owner %u) player %.0f %.0f %.0f -> at %.0f %.0f %.0f yaw %.1f -> 0x%X%s", g_sp.id, dt, cy, dx, dz, owner, pos[0], pos[1], pos[2], p[0], p[1], p[2], face, r, r ? "" : " (refused)");
    if (r && g_autogauge && (g_sp.boss || !g_sp_nogauge)) { FakeGaugeRequest(r, owner); Log("SPAWN %u: boss gauge requested for 0x%X", g_sp.id, r); }  // spawnq: never a boss bar (a regular enemy)
    if (r && !g_sp.boss && g_sp_hp) ElSpawned(r, g_sp_hp, g_sp_row);  // elite.h: HP scale once the actor exists (a plain spawn has no boss bar, mode or hold)
    g_sp_hp = 0; g_sp_row = -1;
    if (g_sp_abs && !g_sp.boss) { g_sp_abs = 0; if (g_sp_done) g_sp_done(r, owner); }  // adds.h tracks its own spawns
    // ally #89 / #13167: a Training round boss (retry / Training here) in Idle stance is held from its first frame and handed to Idle stance,
    // as the arena boss is, instead of attacking until its first native idle
    if (r && g_sp.boss && g_sp.slot < 0 && g_tr.active && IhWantIdle()) BhStart(r);
    if (r && g_sp.boss) { SummonFinish(r, g_sp.bgm); float ex = p[0] - pos[0], ez = p[2] - pos[2]; g_vf.active = !g_tr.arena && g_sp.slot < 0; g_vf.h = r; g_vf.t0 = GetTickCount();  /* bridge 6566: an arena session (g_tr.arena; was g_tr.chr, #14546) keeps the boss at its round-1 pose; the 5 s 'stuck' verify despawned it and respawned it at a candidate spot */ g_vf.d0 = sqrtf(ex * ex + ez * ez); }
    if (r && g_sp.boss && g_cfg_tr_nodeath_summon && !g_tr_nodeath_now && PlayerSetNoDeath(1)) g_sum_nodeath = 1;  // bridge 12666 ([Summon] SummonNoDeath, default 0 since #13197); SumNoDeathTick turns it off again
    g_sp.active = 0;
}

// StageMgr and StageState live in common/game_readers.h (gap 2).
