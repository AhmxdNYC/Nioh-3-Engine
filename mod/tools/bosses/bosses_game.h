// bosses_game.h - the Bosses tool's game side (game thread unless noted): the slot state machine (resources, owner, CreateDynamic,
// death, fade, delete, resource release), the native HUD rows, the tool's own HP bar and the FindWrapper 135B78 hook with its
// resolvers. Pure rules: bosses_calc.h. Building blocks: common/boss_spawn.h (spawn / delete / fade / team fix), common/boss_gauge.h
// (HUD calls), common/boss_hud_read.h (native gauge rows), common/dlc_read.h (DLC lock).
#include "bosses_calc.h"

static BsTable g_bs; static SRWLOCK g_bsLock = SRWLOCK_INIT;   // API threads and the tick share it (short holds)
static BsCat g_cat; static volatile LONG g_catOk;
static volatile LONG g_ready;          // worker: code decrypted, addresses resolved, caps set
static volatile LONG g_spawnOk, g_barOk, g_fadeOk, g_lifeOk, g_hpSetOk;
static char g_why[160]; static SRWLOCK g_whyLock = SRWLOCK_INIT;
static void BsWhySet(const char* fmt, ...) {
    char t[160]; va_list a; va_start(a, fmt); vsnprintf(t, sizeof t, fmt, a); va_end(a);
    AcquireSRWLockExclusive(&g_whyLock); snprintf(g_why, sizeof g_why, "%s", t); ReleaseSRWLockExclusive(&g_whyLock);
}

// ---- events: subscribers (game thread callbacks) ----
typedef struct { N3BossEventFn fn; void* ctx; char tag[16]; } BsSub;
static BsSub g_sub[8]; static volatile LONG g_nsub;
typedef struct { int kind, slot; } BsEv;
static BsEv g_evq[64]; static int g_nevq;  // collected under g_bsLock during the tick, delivered after it
static void BsEmit(int kind, int slot) { if (kind && g_nevq < 64) { g_evq[g_nevq].kind = kind; g_evq[g_nevq].slot = slot; ++g_nevq; } }
static void BsDeliver(void) {
    BsEv q[64]; int n = g_nevq; memcpy(q, g_evq, (size_t)n * sizeof q[0]); g_nevq = 0;
    for (int i = 0; i < n; ++i) for (int k = 0; k < (int)g_nsub; ++k) if (g_sub[k].fn) g_sub[k].fn(g_sub[k].ctx, q[i].kind, q[i].slot);
}
static void BsState(BsSlot* s, int st, const char* why) {
    const int was = s->state, ev = BsSetState(&g_bs, s, st);
    if (was != st) Log("BOSSES slot %d (%s, chr %u, handle 0x%X): %s -> %s%s%s", s->id, s->tag, s->chr, s->handle,
                       was == N3_BS_LOADING ? "loading" : was == N3_BS_ALIVE ? "alive" : was == N3_BS_DEAD ? "dead" : was == N3_BS_GONE ? "gone" : "failed",
                       st == N3_BS_ALIVE ? "alive" : st == N3_BS_DEAD ? "dead" : st == N3_BS_GONE ? "gone" : st == N3_BS_FAILED ? "failed" : "loading",
                       why ? ": " : "", why ? why : "");
    if (st == N3_BS_GONE || st == N3_BS_FAILED) s->goneAt = GetTickCount64();
    if (st == N3_BS_FAILED && why) BsWhySet("%s", why);
    BsEmit(ev, s->id);
}

// ---- the tool's HP bar (one bar; fake id range N3_TOOL_ID0, boss_gauge_calc.h) ----
static struct {
    int slot, pending, shown, elemsHidden, hudHidden;
    uint32_t id, n, h, owner; uint64_t comp, t0, tVis, tHide, forceAt, elemAt;
    volatile uint64_t w; volatile long gone; uint64_t buf[64];
} g_bar;
typedef uint64_t (*BsFwFn)(uint64_t, uint32_t);
static BsFwFn o_fw;  // the hook's original (chained), 0 until the hook is in
static uint64_t BsFwOrig(uint64_t cm, uint32_t id) { return o_fw ? o_fw(cm, id) : ((BsFwFn)GrFn(0x135B78))(cm, id); }
static void BsBarForceHide(const char* why) {
    uint64_t hud = 0; int rowClear = 1; unsigned long code = 0;
    const int r = N3GaugeForceHideHud(&hud, &rowClear, &code);
    if (r > 0) { g_bar.hudHidden = 1; g_bar.elemsHidden = 1; }
    Log("BOSSES bar force hide (%s): %s%s", why, r > 0 ? "done" : r == 0 ? "no HUD" : "faulted", r > 0 && !rowClear ? " (row clear 1CEE8C8 not on this build)" : "");
    (void)code;
}
static void BsBarHide(const char* why) {
    g_bar.pending = 0; g_bar.elemAt = 0;
    if (!g_bar.shown) return;
    N3GaugeHide(g_bar.id);
    g_bar.shown = 0; g_bar.tHide = GetTickCount64() | 1;
    Log("BOSSES bar 0x%X hidden (%s)", g_bar.id, why);
    BsBarForceHide(why); g_bar.forceAt = GetTickCount64() + 700;  // again after the queued native hide ran (as Training's FakeGaugeHide)
}
static void BsBarRequest(BsSlot* s) {
    BsBarHide("new bar request");
    g_bar.slot = s->id; g_bar.pending = 1; g_bar.t0 = GetTickCount64(); g_bar.tVis = 0; g_bar.h = s->handle; g_bar.owner = s->owner;
}
static int BsScreenVisible(void) {
    const uint8_t* gs = GameState();
    int v = 0;
    __try { v = gs && !gs[2] && !gs[3] && StageState() == 5; } __except (EXCEPTION_EXECUTE_HANDLER) { v = 0; }
    return v;
}
static void BsBarTick(uint64_t now) {
    if (!g_barOk) return;
    if (InterlockedExchange(&g_bar.gone, 0)) { Log("BOSSES bar guard (#23): the bar's boss left the actor table; hiding it"); BsBarHide("boss gone (gauge guard)"); }
    if (g_bar.forceAt && now >= g_bar.forceAt) { g_bar.forceAt = 0; BsBarForceHide("delayed"); }
    if (g_bar.tHide && now - g_bar.tHide > 3000) { g_bar.w = 0; g_bar.buf[0] = 0; g_bar.tHide = 0; }
    if (g_bar.elemAt && now >= g_bar.elemAt) {
        unsigned long code = 0; g_bar.elemAt = 0;
        if (g_bar.shown && N3GaugeElemVisHud(1, 0, 1, &code) > 0) g_bar.elemsHidden = 0;
    }
    BsSlot* s = g_bar.slot ? BsFind(&g_bs, g_bar.slot) : 0;
    if (g_bar.shown && (!s || s->state != N3_BS_ALIVE)) { BsBarHide(!s ? "slot gone" : s->state == N3_BS_DEAD ? "boss killed" : "boss gone"); return; }
    if (!g_bar.pending) return;
    if (!s || s->state == N3_BS_GONE || s->state == N3_BS_FAILED || s->state == N3_BS_DEAD) { g_bar.pending = 0; return; }
    if (s->state != N3_BS_ALIVE || !s->actor) { if (now - g_bar.t0 > BS_BAR_MAX_WAIT_MS) g_bar.pending = 0; return; }
    if (!BsBarDue(now, g_bar.t0, BsScreenVisible(), &g_bar.tVis)) return;
    uint64_t cm = 0, tmpl = 0; GrRd64(Grva(0x45B9E40), &cm);
    if (s->owner > 1 && cm) tmpl = BsFwOrig(cm, s->owner);
    g_bar.w = 0;
    N3FakeWrapperFill(g_bar.buf, tmpl, s->actor, &g_bar.comp);
    g_bar.h = s->handle; InterlockedExchange(&g_bar.gone, 0);
    g_bar.id = N3ToolBarId(++g_bar.n);
    g_bar.w = (uint64_t)g_bar.buf;
    if (g_bar.hudHidden) { N3GaugeHudShow(); g_bar.hudHidden = 0; }
    g_bar.forceAt = 0;
    uint32_t s2c = 0; uint8_t s1f = 0; N3GaugeIdleReset(1, &s2c, &s1f);
    N3GaugeShow(g_bar.id, 0, 0);
    g_bar.pending = 0; g_bar.shown = 1;
    if (g_bar.elemsHidden) g_bar.elemAt = now + 250;
    Log("BOSSES bar ShowBossGauge(0x%X) for slot %d actor %p (handle 0x%X, owner %u -> wrapper %p), +%llu ms, hud+2C was %u, rows %lld",
        g_bar.id, s->id, (void*)s->actor, s->handle, s->owner, (void*)tmpl, (unsigned long long)(now - g_bar.t0), s2c, N3GaugeRows());
}

// ---- FindWrapper 135B78: this tool's hook; resolvers of other mods first, then the tool's bar id, then the game ----
static N3FwResolveFn g_fwr[4]; static char g_fwrTag[4][16]; static volatile LONG g_nfwr;
static uint64_t h_bs_fw(uint64_t cm, uint32_t id) {
    const int n = (int)g_nfwr;
    for (int i = 0; i < n; ++i) { const uint64_t r = g_fwr[i](id); if (r) return r; }
    if (N3IsToolBarId(id) && g_bar.w && id == g_bar.id) {
        int moved = 0;
        N3FakeWrapperGuard(g_bar.buf, g_bar.h, &g_bar.comp, &g_bar.gone, &moved);
        if (moved) Log("BOSSES bar form kept: handle %08X -> actor %p", g_bar.h, (void*)g_bar.buf[0]);
        return g_bar.w;
    }
    return o_fw(cm, id);
}
static volatile LONG g_fwState;  // 0 not tried, 1 hooked, -1 refused / not on this build
static const Nioh3CoreApi* g_core;  // v4 Core (NULL = older Core: no ledger, own refcount)
static int BsFwInstall(void) {
    static SRWLOCK lk = SRWLOCK_INIT;
    if (g_fwState) return g_fwState == 1;
    if (!g_ready) return 0;  // the worker has not resolved the addresses yet: never wait here (a caller may be on the game thread); ask again later
    AcquireSRWLockExclusive(&lk);
    if (!g_fwState) {
        static const uint8_t fwp[12] = {0x48, 0x8B, 0x09, 0x45, 0x33, 0xC0, 0x44, 0x8B, 0xDA, 0x48, 0x85, 0xC9};
        const uint32_t r = g_ready ? Grva(0x135B78) : 0;
        int chained = 0, rc = 0, ok = 0;
        if (!r) Log("BOSSES FindWrapper 135B78 not found on this build: no boss HP bar from this tool");
        else if (g_core && !g_core->hook_claim(B + r, 12, "Bosses")) Log("BOSSES FindWrapper 135B78 is claimed by %s: not hooked here", g_core->hook_owner(B + r) ? g_core->hook_owner(B + r) : "?");
        else if (!(ok = HookChainIf((void**)&o_fw, 0x135B78, fwp, 12, 12, (void*)h_bs_fw, &chained, &rc))) Log("BOSSES FindWrapper 135B78: head differs (rc %d): not hooked", rc);
        else Log("BOSSES FindWrapper 135B78 hooked%s (the boss HP bar for dynamic bosses; other mods add resolvers)", chained ? " (chained onto an earlier hook)" : "");
        if (!ok) PSkip_Off("Bosses", "boss HP bar (FindWrapper 135B78)", NULL);
        InterlockedExchange(&g_barOk, ok && g_barOk);
        InterlockedExchange(&g_fwState, ok ? 1 : -1);
    }
    ReleaseSRWLockExclusive(&lk);
    return g_fwState == 1;
}

// ---- native HUD rows (CAP_NATIVE): the game's boss gauge rows, minus our own bosses and every fake id ----
static int InSp(uint64_t a) { for (int i = 0; i < BS_MAX; ++i) if (g_bs.s[i].id && g_bs.s[i].actor == a) return 1; return 0; }
static struct { int id; uint64_t actor; uint32_t gid; int state; uint64_t hp, hpMax; } g_nat[BS_NATIVE_MAX]; static int g_nnat;
static void BsNativeTick(void) {
    uint64_t a[BS_NATIVE_MAX]; uint32_t who[BS_NATIVE_MAX]; int n = KbCollectHud(a, BS_NATIVE_MAX, who), k = 0;
    static struct { int id; uint64_t actor; uint32_t gid; int state; uint64_t hp, hpMax; } nn[BS_NATIVE_MAX];
    for (int i = 0; i < n; ++i) {
        if ((who[i] & 0xFFFF0000u) == 0x7FFF0000u || N3IsToolBarId(who[i]) || InSp(a[i])) continue;
        int id = 0;
        for (int j = 0; j < g_nnat; ++j) if (g_nat[j].actor == a[i] && g_nat[j].gid == who[i]) id = g_nat[j].id;
        if (!id) id = ++g_bs.nextId;
        int dead = 0; uint64_t c = 1, m = 0;
        nn[k].id = id; nn[k].actor = a[i]; nn[k].gid = who[i]; nn[k].state = ActorDeadNow(a[i], &dead, &c, &m) ? N3_BS_DEAD : N3_BS_ALIVE; nn[k].hp = c; nn[k].hpMax = m; ++k;
    }
    for (int j = 0; j < g_nnat; ++j) {  // a native row that left the HUD: one DIED (if it was alive and now reads dead) is already counted; count GONE
        int still = 0; for (int i = 0; i < k; ++i) still |= nn[i].id == g_nat[j].id;
        if (!still) { g_bs.ev[N3_BEV_GONE]++; BsEmit(N3_BEV_GONE, g_nat[j].id); }
    }
    for (int i = 0; i < k; ++i) for (int j = 0; j < g_nnat; ++j)
        if (nn[i].id == g_nat[j].id && nn[i].state == N3_BS_DEAD && g_nat[j].state != N3_BS_DEAD) { g_bs.ev[N3_BEV_DIED]++; BsEmit(N3_BEV_DIED, nn[i].id); }
    {   // native boss fight start / win (bosses_calc.h BsModeStep)
        static BsMode mode; int dead = 0;
        for (int i = 0; i < k; ++i) dead += nn[i].state == N3_BS_DEAD;
        const int ev = BsModeStep(&mode, k, dead);
        if (ev) { g_bs.ev[ev]++; BsEmit(ev, 0); Log("BOSSES native boss fight %s (%d boss row(s))", ev == N3_BEV_BOSSMODE_START ? "started" : "WON", ev == N3_BEV_BOSSMODE_START ? k : g_nnat); }
    }
    for (int i = 0; i < k; ++i) { g_nat[i].id = nn[i].id; g_nat[i].actor = nn[i].actor; g_nat[i].gid = nn[i].gid; g_nat[i].state = nn[i].state; g_nat[i].hp = nn[i].hp; g_nat[i].hpMax = nn[i].hpMax; }
    g_nnat = k;
}

// ---- spawn / track / delete ----
typedef struct { const BsTable* t; } BsSkipCtx;
static int EnOwnerUsed(uint32_t id);  // enemies_game.h: a regular enemy of the summon service lives on this owner
static int BsOwnerSkip(uint32_t id, void* ctx) {
    const BsSkipCtx* c = (const BsSkipCtx*)ctx;
    // one dynamic actor per owner: ours (reserved), or any mod's live dynamic actor (Training, BossInsert, Jumpscare)
    return BsOwnerReserved(c->t, id) || EnOwnerUsed(id) || N3OwnerBusy(id, 0, 1, ActorByHandle(N3_DYN_HANDLE(id)) != 0);
}
static void BsRelease(int idx) {
    BsSlot* s = &g_bs.s[idx];
    const int heir = BsRefHeir(&g_bs, idx);
    if (heir >= 0) { g_bs.s[heir].reqd = 1; Log("BOSSES resources of chr %u handed from slot %d to slot %d (still in use)", s->chr, s->id, g_bs.s[heir].id); }
    else { ResRelease(s->chr); Log("BOSSES resources of chr %u released (1C1DF80), slot %d", s->chr, s->id); }
    s->reqd = 0;
}
static void BsSpawnStep(BsSlot* s, uint64_t now, int loading) {
    if (s->handle) {  // CreateDynamic done: wait for the actor
        const uint64_t a = ActorByHandle(s->handle);
        if (a) {
            s->actor = a; BsState(s, N3_BS_ALIVE, 0);
            Log("BOSSES slot %d: chr %u in the world %llu ms after the request (actor %p)", s->id, s->chr, (unsigned long long)(now - s->t0), (void*)a);
            if (s->flags & N3_SP_BAR) { s->bar = 1; BsBarRequest(s); }
        } else if (now - s->tCreated > BS_APPEAR_MS) BsState(s, N3_BS_FAILED, "the boss never appeared after CreateDynamic");
        return;
    }
    if (loading || !PlayerChar()) { if (now - s->t0 > 2 * BS_RES_TIMEOUT_MS) BsState(s, N3_BS_FAILED, "no player / a load never ended"); return; }
    if (!s->tOwn && !ResReady(s->chr)) {
        if (!s->reqd) { ResRequest(s->chr); s->reqd = 1; Log("BOSSES slot %d: Load::Character(%u) requested", s->id, s->chr); }
        if (now - s->t0 > BS_RES_TIMEOUT_MS) BsState(s, N3_BS_FAILED, "boss resources not ready after 30 s");
        return;
    }
    float pp[4];
    if (!PlayerPos(pp)) return;
    __attribute__((aligned(16))) float p[4] = {s->pos[0], s->pos[1], s->pos[2], 1.0f};
    float yaw = s->yaw;
    if (!(s->flags & N3_SP_AT)) {  // in front of the camera, facing the player (Training's summon placement without its candidate search)
        const float cy = N3CamYawDeg(), y = cy * 0.01745329252f, d = s->dist > 0 ? s->dist : 600.0f;
        p[0] = pp[0] + sinf(y) * d; p[1] = pp[1]; p[2] = pp[2] + cosf(y) * d;
        yaw = cy + 180.0f;
    }
    if (!s->tOwn) s->tOwn = now;
    BsSkipCtx k = {&g_bs};
    const uint32_t picked = PickOwnerWith(BsOwnerSkip, &k);
    const int d = BsOwnerDecide(&g_bs, s, picked, now);
    if (d == 0) return;
    if (d < 0) { BsState(s, N3_BS_FAILED, "no free owner placement here (one boss per owner; the player already owns one)"); return; }
    const uint32_t owner = picked > 1 ? picked : 1;
    s->owner = owner;
    const uint32_t h = CreateBossTeam(s->chr, p, yaw, owner, "BOSSES", !(s->flags & N3_SP_NOTEAMFIX), -1);
    Log("BOSSES slot %d (%s): CreateDynamic(chr %u, owner %u) at %.0f %.0f %.0f yaw %.1f -> 0x%X%s", s->id, s->tag, s->chr, owner, p[0], p[1], p[2], yaw, h, h ? "" : " (refused)");
    if (!h) { BsState(s, N3_BS_FAILED, "the game refused CreateDynamic"); return; }
    s->handle = h; s->tCreated = now;
}
static void BsDespawnStep(BsSlot* s, uint64_t now, int loading) {
    s->despawn = 0;
    if (g_bar.slot == s->id) BsBarHide("despawn");
    if (s->state == N3_BS_GONE || s->state == N3_BS_FAILED) return;
    if (!s->handle) { BsState(s, N3_BS_GONE, "despawned before it stood"); return; }
    if (loading) { BsState(s, N3_BS_GONE, "despawn during a load: left to the engine"); return; }
    const uint64_t a = ActorByHandle(s->handle);
    int dead = 0; uint64_t c = 1, m = 0;
    const int isDead = a && ActorDeadNow(a, &dead, &c, &m);
    const int plan = BsDespawnPlan(a != 0, isDead, s->fade, g_fadeOk);
    if (plan == BS_DP_FORGET) { BsState(s, N3_BS_GONE, "already gone"); return; }
    if (plan == BS_DP_DELETE) { ActorDelete(a); Log("BOSSES slot %d: queued for removal (alive)", s->id); BsState(s, N3_BS_GONE, "despawned"); return; }
    uint64_t comp = 0; const int f = g_fadeOk ? ActorFadeStart(a, 30.0f, &comp) : 0;
    s->actor = a; s->h0 = *(volatile uint32_t*)a; s->del = 1; s->delAt = now + BS_DELETE_AFTER_MS;
    Log("BOSSES slot %d: %s, %s; delete in %u ms", s->id, isDead ? "dead" : "fade requested", f > 0 ? "fading out" : "no fade", BS_DELETE_AFTER_MS);
}
static void BsDelayedDelete(BsSlot* s, uint64_t now, int loading, int worldChanged) {
    if (worldChanged || loading) { s->del = 2; BsState(s, N3_BS_GONE, "area changed / load before the delayed delete: left to the engine"); return; }
    if (now < s->delAt) return;
    s->del = 2;
    if (!ActorInTable(s->actor) || *(volatile uint32_t*)s->actor != s->h0 || *(volatile uint32_t*)(s->actor + 4) != s->handle) { BsState(s, N3_BS_GONE, "already gone at the delayed delete"); return; }
    ActorDelete(s->actor);
    Log("BOSSES slot %d: queued for removal (after the fade)", s->id);
    BsState(s, N3_BS_GONE, "deleted");
}
static void BsTrack(BsSlot* s, uint64_t now, int loading) {
    if (loading) { BsState(s, N3_BS_GONE, "a load freed it (left to the engine)"); s->del = 0; return; }
    const uint64_t a = ActorByHandle(s->handle);
    if (!a) { if (BsMissingIsGone(s, now)) BsState(s, N3_BS_GONE, s->actor ? "left the actor table" : "never appeared in the actor table"); return; }
    s->actor = a;
    int dead = 0; uint64_t c = 1, m = 0;
    const int isDead = ActorDeadNow(a, &dead, &c, &m);
    s->hp = c; s->hpMax = m;
    if (isDead && s->state == N3_BS_ALIVE) { s->deadAt = now; BsState(s, N3_BS_DEAD, 0); }
    if (BsAutoFadeDue(s, now)) { s->fade = 1; BsDespawnStep(s, now, loading); }
}
#include "enemies_game.h"   // summon v2 / v3: regular enemies and their groups
#include "enemies_waves.h"  // summon v3: the Picture Scroll's waves again
#include "enemies_cmd.h"    // the test commands (off for players)
static void BsTickWork(void) {
    static uint64_t last; static int lastWorld = -2;
    const uint64_t now = GetTickCount64();
    if (now - last < 50) return;
    last = now;
    const uint8_t* gs = GameState();
    int loading = 1; __try { loading = !gs || gs[2]; } __except (EXCEPTION_EXECUTE_HANDLER) { loading = 1; }
    const int world = loading ? lastWorld : CurWorld(), worldChanged = world != lastWorld && lastWorld != -2;
    lastWorld = world;
    AcquireSRWLockExclusive(&g_bsLock);
    for (int i = 0; i < BS_MAX; ++i) {
        BsSlot* s = &g_bs.s[i];
        if (!s->id) continue;
        if (s->del == 1) BsDelayedDelete(s, now, loading, worldChanged);
        if (s->despawn && s->kind == N3_BK_SPAWNED) BsDespawnStep(s, now, loading);
        else if (s->state == N3_BS_LOADING && s->kind == N3_BK_SPAWNED) BsSpawnStep(s, now, loading);
        else if ((s->state == N3_BS_ALIVE || s->state == N3_BS_DEAD) && !s->del) BsTrack(s, now, loading);
        if (BsRefDue(s, now, loading)) BsRelease(i);
    }
    if (g_spawnOk) EnTick(now, loading);
    WvTick(now, loading);
    EcTick(now, loading);
    if (!loading && g_barOk) BsNativeTick();
    {   // the player's alive -> dead edge (bosses_calc.h BsLifeStep)
        static BsLife life; int dead = 0; uint64_t c = 0, m = 0;
        const uint64_t pc = loading || !g_lifeOk ? 0 : PlayerChar();
        const int known = pc && ActorDeadNow(pc, &dead, &c, &m);
        if (BsLifeStep(&life, known, dead)) { g_bs.ev[N3_BEV_PLAYER_DIED]++; BsEmit(N3_BEV_PLAYER_DIED, 0); Log("BOSSES the player died"); }
    }
    BsBarTick(now);
    ReleaseSRWLockExclusive(&g_bsLock);
    BsDeliver();
}
static void BsTickCb(void* ctx) {
    (void)ctx;
    if (!g_ready) return;
    BsTickWork();
}

// ---- DLC lock and catalogue (any thread) ----
static int BsDlcLocked(uint32_t id, int byChr) {  // N3_BLOCK_*
    const uint32_t gd = Grva(0x45B9E30);
    if (!gd) return 0;
    if (!byChr) return N3DlcBlockMission(B + gd, id);
    uint32_t mids[32]; int bl[32]; const int n = BsCatChrMissions(&g_cat, id, mids, 32);
    for (int i = 0; i < n; ++i) bl[i] = N3DlcBlockMission(B + gd, mids[i]);
    return N3BlockChr(B + gd, id, bl, n);
}
static void BsCatLoad(void) {
    static char buf[256 * 1024];
    char path[MAX_PATH]; FILE* f = 0;
    // Only the tool's own copy (Mods\\Tools\\Bosses\\Nioh3Bosses.tsv, staged from the same generated source as Training's arena table).
    // A tool never reads a mod's files (audit #26): no fallback to Mods\\Training.
    snprintf(path, sizeof path, "%s\\Nioh3Bosses.tsv", g_dir);
    f = fopen(path, "rb");
    if (!f) { Log("BOSSES catalogue: Nioh3Bosses.tsv not found next to the tool: summon by mission refused, by character still works"); return; }
    const size_t len = fread(buf, 1, sizeof buf - 1, f); fclose(f); buf[len] = 0;
    const int n = BsCatParse(&g_cat, buf);
    InterlockedExchange(&g_catOk, n > 0);
    Log("BOSSES catalogue: %d boss rows from %s", n, path);
}
