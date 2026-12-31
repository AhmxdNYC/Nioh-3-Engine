// combat_level.h - the endless run in the game (Combat ABI v6 run_*): gives the enemies of a room their level and plays the elite rules. Numbers:
// combat_level_calc.h, rules: combat_elite_calc.h. Included once by combat.c after combat_rush.h, whose found functions it uses (RlInit / RlInitWrite /
// RlApply: the game's own re-level; RushTimerOff: the attack countdown). Its only hook is combat_turns_hook.h; hits and speed go through the
// tool's user table, entered with the first run_set and gated off outside a run. No run = one compare per tick, nothing read, nothing written.
// A boss: his level is set here BEFORE Boss Rush's health step sees him, and entered there as done (g_rhp), so he does not get his own mission's level.
// His speed and damage stay Boss Rush's while its modifiers are live.
#include "combat_level_calc.h"
#include "combat_curse.h"
#include "combat_turns.h"
typedef struct {
    N3RunFoe f; uint64_t a, st; uint64_t seenMax; int state, looks, was, tries, kept, want; uint64_t mx, cur; uint32_t lvl;
    N3ElState r; uint32_t now; int take, msFight, hit;
} RnFoe;
static struct { N3RunRoom in; char owner[24]; int fresh; } g_rn;             // under g_rn_lock: the last list asked for
static SRWLOCK g_rn_lock = SRWLOCK_INIT;
static RnFoe g_rf[N3RN_FOES]; static int g_rfN;                              // under g_rn_lock too (game thread writes)
static N3RunInfo g_rnInfo; static int64_t g_rnMs[3];
static volatile LONG64 g_rn_lease; static volatile LONG g_rn_on, g_rn_users, g_rn_acq;  // g_rn_on = the gate of the hit and speed users
typedef struct { volatile LONG64 a, hp; volatile LONG speed, deal, take, boss; } RnPub;  // what the hooks read, without a lock
static RnPub g_rp[N3RN_FOES];
static const char kRnSrc[] = "the run's level";

static int CbHpAdd(int stage, int order, N3CbHpFn fn, void* ctx, volatile long* gate, const char* owner);
static int CbSpeedAdd(int order, N3CbSpeedFn fn, void* ctx, volatile long* gate, const char* owner);
static const RnPub* RnOfActor(uint64_t a) { for (int i = 0; a && i < N3RN_FOES; ++i) if ((uint64_t)g_rp[i].a == a) return &g_rp[i]; return 0; }
static void RnHit(void* ctx, N3CbHpHit* h) {
    const RnPub *v = 0, *k; (void)ctx;
    if (h->raw <= 0) return;
    if (h->flags & N3CB_HIT_VIC_PLAYER) { k = RnOfActor(h->attacker); if (k) h->pct = N3RnMul(h->pct, (int)k->deal); return; }
    for (int i = 0; h->hp && i < N3RN_FOES && !v; ++i) if ((uint64_t)g_rp[i].hp == h->hp) v = &g_rp[i];
    if (v && !RnOfActor(h->attacker)) h->pct = N3RnMul(h->pct, (int)v->take);  // the player's side only: enemies that hit each other stay stock
}
static int RnSpeed(void* ctx, uint64_t a, int isPlayer) { const RnPub* k = isPlayer ? 0 : RnOfActor(a); (void)ctx; return k ? (int)k->speed : 100; }
static int RnLive(LONG64 lease, uint64_t now) { return lease && (now < (uint64_t)lease || now - (uint64_t)lease < N3RUN_LEASE_MS); }  // renewed a moment after `now` was read is live too
static int RnReady(void) { if (!g_cb_ready || !RlInit() || !RlInitWrite()) return 0; InterlockedOr(&g_cb_caps, N3CB_CAP_RUN); return 1; }

static int CbRunSet(const char* owner, const N3RunRoom* room) {
    static volatile LONG said; N3RunRoom k; int ok = 0; const char* who = owner && owner[0] ? owner : "?"; const uint64_t now = GetTickCount64();
    if (room) { __try { if (room->size >= sizeof k) { memcpy(&k, room, sizeof k); ok = N3RnRoomOk(&k); } } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; } }
    if (g_cb_ready && g_rl.wtried && !(g_rl.ok && g_rl.wok)) ok = room ? -1 : ok;
    AcquireSRWLockExclusive(&g_rn_lock);
    const LONG64 lease = g_rn_lease;
    const int mine = !RnLive(lease, now) || !strncmp(g_rn.owner, who, sizeof g_rn.owner - 1);
    if (mine && ok == 1) { g_rn.in = k; g_rn.fresh = 1; snprintf(g_rn.owner, sizeof g_rn.owner, "%s", who); InterlockedExchange64(&g_rn_lease, (LONG64)now); }
    else if (mine && !room) InterlockedExchange64(&g_rn_lease, 0);
    ReleaseSRWLockExclusive(&g_rn_lock);
    if (room && (ok != 1 || !mine) && InterlockedIncrement(&said) <= 20)
        Log("RUN LEVEL list from %s refused: %s", who, !mine ? "another run is live" : ok < 0 ? "the game's level functions are not on this version" : "bad list");
    return room ? mine && ok == 1 : mine;
}
static int CbRunFoe(uint32_t handle, N3RunFoeInfo* out) {
    N3RunFoeInfo v; int have = 0; const uint32_t sz = out ? out->size : 0;
    if (sz < 8) return 0;
    memset(&v, 0, sizeof v); v.size = sz < sizeof v ? sz : (uint32_t)sizeof v;
    AcquireSRWLockShared(&g_rn_lock);
    for (int i = 0; i < g_rfN && !have; ++i) if (g_rf[i].f.handle == handle) {
        const RnFoe* f = &g_rf[i]; have = 1;
        v.state = f->state; v.level = (int32_t)f->lvl; v.hpPct = f->mx ? (int)(f->cur * 100 / f->mx) : 0; v.rules = f->f.rules; v.now = f->now;
    }
    ReleaseSRWLockShared(&g_rn_lock);
    if (have) memcpy(out, &v, v.size);
    return have;
}
static int CbRunInfo(N3RunInfo* out) {
    const uint32_t sz = out ? out->size : 0; N3RunInfo v;
    if (sz < 8) return 0;
    AcquireSRWLockShared(&g_rn_lock); v = g_rnInfo; ReleaseSRWLockShared(&g_rn_lock);
    v.size = sz < sizeof v ? sz : (uint32_t)sizeof v; v.live = g_rn_on != 0;
    memcpy(out, &v, v.size);
    return v.live;
}
static const char* CbRunRule(uint32_t rule, int text) { return text ? N3ElText(rule) : N3ElName(rule); }

// ---- test switch: Nioh3Combat.ini next to the DLL (not shipped, so off for every player), [RunTest] On = 1: the living enemies around the player are
// treated as a room of the run. Loop, Room, Rooms, Kind (0 normal, 1 elite, 2 boss), Rules (sum of N3ER_*, -1 = the plan's), Level (0 = the plan's), Radius in m.
static volatile LONG g_rt[8];  // On Loop Room Rooms Kind Rules Level Radius
static void CbRunIni(const char* ini) {
    static const char* const k[8] = {"On", "Loop", "Room", "Rooms", "Kind", "Rules", "Level", "Radius"}; static const int d[8] = {0, 1, 0, 7, 0, -1, 0, 30};
    for (int i = 0; i < 8; ++i) InterlockedExchange(&g_rt[i], (LONG)GetPrivateProfileIntA("RunTest", k[i], d[i], ini));
}
static __attribute__((noinline)) uint32_t RnHandle(uint64_t a) { __try { return *(volatile uint32_t*)(a + 4); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
static void RnTest(const uint64_t* act, int n) {
    static N3RunRoom t; static LONG was[8]; static ULONGLONG at; float me[4], p[4]; int m = 0, any = 0;
    if (!g_rt[0]) { if (was[0]) { was[0] = 0; memset(&t, 0, sizeof t); CbRunSet("RunTest", 0); Log("RUN LEVEL TEST off"); } return; }
    const ULONGLONG now = GetTickCount64(); const uint64_t pl = PlayerChar();
    for (int i = 0; i < 8; ++i) { any |= was[i] != g_rt[i]; was[i] = g_rt[i]; }
    if ((!any && now - at < 200) || !pl || !PlayerPos(me)) return;
    at = now;
    N3RunAsk q = {sizeof q, (int)was[1], (int)was[2], (int)was[3], (int)was[4], (int)was[2], 0, 0, 1}; N3RunPlan pn; memset(&pn, 0, sizeof pn); pn.size = sizeof pn;
    if (!N3RnPlan(&q, &pn)) { if (any) Log("RUN LEVEL TEST: these numbers are no room"); return; }
    if (any) { t.n = 0; Log("RUN LEVEL TEST: loop %d room %d kind %d: level %d, speed %d %%, damage %d %%, rules %02X", (int)was[1], (int)was[2], (int)was[4], was[6] > 0 ? (int)was[6] : pn.level, pn.speedPct, pn.dmgPct, was[5] >= 0 ? (unsigned)was[5] : pn.rules); }
    t.size = sizeof t; t.level = was[6] > 0 ? (int)was[6] : pn.level; t.speedPct = pn.speedPct; t.dmgPct = pn.dmgPct;
    for (int i = 0; i < t.n; ++i) { int in = 0; for (int j = 0; j < n && !in; ++j) in = RnHandle(act[j]) == t.foe[i].handle; if (in) t.foe[m++] = t.foe[i]; }
    t.n = m;
    const int team = ActorTeam(pl); const float r = (float)N3RnClamp((int)was[7], 1, 500) * 100.0f; const uint32_t rules = was[5] >= 0 ? (uint32_t)was[5] : pn.rules;
    for (int j = 0; j < n && t.n < N3RN_FOES; ++j) {
        uint64_t c = 0, x = 0; const uint32_t h = RnHandle(act[j]); const int tm = ActorTeam(act[j]); int have = !h || act[j] == pl || tm < 0 || tm == team;
        for (int i = 0; i < t.n && !have; ++i) have = t.foe[i].handle == h;
        if (have || !ActorHp(act[j], &c, &x) || !c || !N3DlRd(p, act[j] + 0x110, 16)) continue;
        const float dx = p[0] - me[0], dy = p[1] - me[1], dz = p[2] - me[2];
        if (dx * dx + dy * dy + dz * dz > r * r) continue;
        N3RunFoe f = {h, 0, (int)was[4], 0, 0}; t.foe[t.n++] = f;
    }
    for (int i = 0; i < t.n; ++i) { t.foe[i].rules = i == 0 || (i == 1 && (rules & N3ER_PARTNER)) ? rules : 0; t.foe[i].mate = i < 2 && t.n > 1 ? t.foe[1 - i].handle : 0; }
    CbRunSet("RunTest", &t);
}

// ---- the game's thread
static __attribute__((noinline)) int RnKiFill(uint64_t st) { __try { ((void (*)(uint64_t))g_rl.ki)(st + 0x98); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
static __attribute__((noinline)) int RnHpSet(uint64_t st, uint64_t v) { if (!Grva(0x66C188)) return 0; __try { ((void (*)(uint64_t, uint64_t))GrFn(0x66C188))(st + 0x38, v); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
static __attribute__((noinline)) void RnAttackNow(uint64_t a) {  // its pause after an attack is over
    const uint32_t off = RushTimerOff(); uint64_t c = 0, ai = 0;
    if (!off || !Rd64(a + 0x3B0, &c) || !c || !Rd64(c + 0x50, &ai) || !ai) return;
    __try { volatile int* t = (volatile int*)(ai + off); if (*t > 1 && *t < 1000000) *t = 1; } __except (EXCEPTION_EXECUTE_HANDLER) { }
}
static void RnLevel(RnFoe* f, uint32_t want, const RlStat* s) {  // the game's own re-level; put back when it did not take
    RlStat n; memset(&n, 0, sizeof n); uint64_t mx = s->mx; const uint64_t cOld = RlCurve(s->lvl), cNew = RlCurve(want); int why = N3RV_OK;
    ++f->tries; f->was = (int)s->lvl;
    if (s->lvl != want) {
        const int ran = RlApply(s->st, want), rd = RlRead(f->a, &n);
        why = !ran || !rd ? N3RV_LEVEL : N3RnCheck(want, n.lvl, s->mx, cOld, cNew, n.mx, n.cur);
        if (why != N3RV_OK) {
            const int back = RlApply(s->st, s->lvl); if (s->cur < s->mx) RnHpSet(s->st, s->cur);
            f->state = f->tries < 2 && why != N3RV_CURVE ? N3RS_WAIT : N3RS_REFUSED; f->looks = 0; f->lvl = s->lvl; f->mx = s->mx;
            Log("RUN LEVEL enemy 0x%X (chr %u): level %u -> %u NOT kept (%s: level %u, HP %llu / %llu, was %llu, table %llu -> %llu); put back %s", f->f.handle, f->f.chr, s->lvl, want,
                why == N3RV_LEVEL ? "it did not read back" : why == N3RV_HEALTH ? "its health is not full" : "its health is not the table's", n.lvl, (unsigned long long)n.cur, (unsigned long long)n.mx,
                (unsigned long long)s->mx, (unsigned long long)cOld, (unsigned long long)cNew, back ? "ok" : "FAILED");
            f->take = N3RnTake(f->f.kind, f->f.rules, s->mx, cOld); return;
        }
        mx = n.mx; if (s->cur < s->mx) RnHpSet(s->st, N3RnShare(s->cur, s->mx, mx));
    }
    f->state = N3RS_SET; f->lvl = want; f->mx = mx; f->take = N3RnTake(f->f.kind, f->f.rules, mx, cNew); f->kept = 0;
    Log("RUN LEVEL enemy 0x%X (chr %u, kind %d, rules %02X): level %u -> %u, max HP %llu -> %llu (table %llu -> %llu, own base %llu), takes %d %%", f->f.handle, f->f.chr, f->f.kind, f->f.rules, s->lvl, want,
        (unsigned long long)s->mx, (unsigned long long)mx, (unsigned long long)cOld, (unsigned long long)cNew, (unsigned long long)(cNew ? mx * 1000 / cNew : 0), f->take);
}
static void RnBossOwn(const RnFoe* f) {  // Boss Rush's health step finds this boss already done
    uint32_t chr = f->f.chr ? f->f.chr : NativeSlotActorChr(f->a); int pct;
    for (int i = 0; i < (int)g_ntg && i < CB_TG_MAX; ++i) if (g_tg[i].a == f->a && g_tg[i].chr) chr = g_tg[i].chr;
    if (!chr || (g_rhp.act == f->a && g_rhp.chr == chr && g_rhp.src == kRnSrc)) return;
    AcquireSRWLockShared(&g_rush_lock); pct = g_rush_in.hpPct > 0 ? g_rush_in.hpPct : 100; ReleaseSRWLockShared(&g_rush_lock);
    memset(&g_rhp, 0, sizeof g_rhp);
    g_rhp.act = f->a; g_rhp.chr = chr; g_rhp.pct = pct; g_rhp.lvlFrom = f->was; g_rhp.lvlTo = (int)f->lvl; g_rhp.at = GetTickCount();
    g_rhp.spawn = g_rhp.realMax = f->mx; g_rhp.base = f->mx * 100 / (uint64_t)f->take; g_rhp.watchDone = 1; g_rhp.src = kRnSrc;
    g_rhp.comp = N3RushArenaCompPct(g_rhp.spawn, g_rhp.base, pct);
}
static void RnMerge(const N3RunRoom* in) {  // the new list; who is still in it keeps his state
    RnFoe k[N3RN_FOES]; int n = 0;
    memset(k, 0, sizeof k);
    for (int i = 0; i < in->n; ++i) {
        RnFoe* o = &k[n++]; o->take = 100;
        for (int j = 0; j < g_rfN; ++j) if (g_rf[j].f.handle == in->foe[i].handle) { *o = g_rf[j]; break; }
        o->f = in->foe[i]; if (o->f.kind == N3RK_BOSS) o->f.rules = 0;  // his rhythm is Boss Rush's
    }
    memcpy(g_rf, k, sizeof k); g_rfN = n;
}
static void RnPublish(int i, const RnFoe* f, int speed, int deal, int take) {
    RnPub* p = &g_rp[i];
    if (!f || !f->a || f->state == N3RS_DEAD || f->state == N3RS_WAIT) { InterlockedExchange64(&p->a, 0); InterlockedExchange64(&p->hp, 0); return; }
    if ((uint64_t)p->a != f->a) { InterlockedExchange64(&p->a, 0); InterlockedExchange64(&p->hp, 0); }  // another one's numbers never meet this actor
    InterlockedExchange(&p->speed, speed); InterlockedExchange(&p->deal, deal); InterlockedExchange(&p->take, take);
    InterlockedExchange64(&p->a, (LONG64)f->a); InterlockedExchange64(&p->hp, (LONG64)(f->st + 0x38));
}
static void RnStep(int dt, const uint64_t* act, int n) {
    N3RunRoom in; int led = 0, fell = 0;
    AcquireSRWLockExclusive(&g_rn_lock);
    in = g_rn.in; if (g_rn.fresh) { RnMerge(&in); g_rn.fresh = 0; }
    for (int i = 0; i < g_rfN; ++i) {
        RnFoe* f = &g_rf[i]; RlStat s; uint64_t a = 0;
        for (int j = 0; j < n && !a; ++j) if (RnHandle(act[j]) == f->f.handle) a = act[j];
        if (a != f->a) { if (a && f->a) { const N3RunFoe k = f->f; memset(f, 0, sizeof *f); f->f = k; f->take = 100; } f->a = a; }
        if (!a || !RlRead(a, &s)) { if (!a && f->state == N3RS_SET && f->hit) { f->state = N3RS_DEAD; fell |= (f->f.rules & N3ER_LEADER) != 0; } continue; }
        if (f->want != in.level) { f->want = in.level; f->kept = f->tries = 0; if (f->state == N3RS_REFUSED) f->state = N3RS_WAIT; }
        f->st = s.st; f->cur = s.cur; f->lvl = s.lvl; if (s.mx) f->mx = s.mx;
        if (f->state == N3RS_DEAD) { if (s.cur) f->state = N3RS_WAIT, f->looks = 0; else continue; }  // it got up again
        if (s.mx && !s.cur && f->looks) {
            f->state = N3RS_DEAD; fell |= (f->f.rules & N3ER_LEADER) != 0;
            const int k = f->f.kind; ++g_rnInfo.kills[k]; g_rnMs[k] += f->msFight; g_rnInfo.avgMs[k] = (int32_t)(g_rnMs[k] / g_rnInfo.kills[k]);
            Log("RUN LEVEL enemy 0x%X (chr %u, kind %d, level %u, max HP %llu) died %d.%d s after the first hit (average of %d: %d.%d s)", f->f.handle, f->f.chr, k, s.lvl, (unsigned long long)s.mx,
                f->msFight / 1000, f->msFight / 100 % 10, g_rnInfo.kills[k], g_rnInfo.avgMs[k] / 1000, g_rnInfo.avgMs[k] / 100 % 10);
            continue;
        }
        if (f->state == N3RS_WAIT) {  // the same finished numbers twice: the game is done building it
            if (!s.mx || !s.cur || !s.lvl || s.lvl > 9999) { f->looks = 0; continue; }
            if (f->looks && f->seenMax == s.mx) RnLevel(f, (uint32_t)in.level, &s);
            ++f->looks; f->seenMax = s.mx;
            if (f->state == N3RS_WAIT) continue;
        } else if (f->state == N3RS_SET && s.lvl != (uint32_t)in.level && f->kept < 3) {  // the game or somebody else set another one
            const int k = f->kept + 1; Log("RUN LEVEL enemy 0x%X: its level is %u, not %d any more (%d)", f->f.handle, s.lvl, in.level, k); RnLevel(f, (uint32_t)in.level, &s); f->kept = k;
        }
        if (s.cur < s.mx) f->hit = 1;
        if (f->hit) f->msFight += dt;
        led |= (f->f.rules & N3ER_LEADER) != 0;
        if (f->f.kind == N3RK_BOSS && f->state == N3RS_SET) RnBossOwn(f);
    }
    int set = 0, refused = 0, hits = 0, spd = 0;
    for (int i = 0; i < N3RN_FOES; ++i) {
        RnFoe* f = i < g_rfN ? &g_rf[i] : 0;
        if (!f || !f->a || (f->state != N3RS_SET && f->state != N3RS_REFUSED)) { RnPublish(i, 0, 100, 100, 100); if (f) f->now = 0; continue; }
        set += f->state == N3RS_SET; refused += f->state == N3RS_REFUSED;
        if (!dt) continue;  // paused: everything stays as it is
        N3ElIn x; EaAct e; memset(&x, 0, sizeof x); memset(&e, 0, sizeof e);
        const int boss = f->f.kind == N3RK_BOSS;
        if (f->f.rules & (N3ER_TWICE | N3ER_SECOND)) EaActRead(f->a, 100, &e);
        x.dt = dt; x.hpPct = f->mx ? (int)(f->cur * 100 / f->mx) : 100; x.down = RushDown(f->st + 0x98); x.attack = e.attack; x.react = e.react; x.led = led && !boss; x.shaken = fell && !boss;
        for (int j = 0; j < g_rfN && f->f.mate; ++j) if (g_rf[j].f.handle == f->f.mate) x.mateDead = g_rf[j].state == N3RS_DEAD;
        const N3ElOut o = N3ElStep(&f->r, f->f.rules, &x);
        if (o.now & ~f->now & (N3ER_SECOND | N3ER_PARTNER)) Log("RUN LEVEL enemy 0x%X: %s (HP %d %%)", f->f.handle, N3ElName(o.now & ~f->now & N3ER_SECOND ? N3ER_SECOND : N3ER_PARTNER), x.hpPct);
        f->now = o.now;
        if (o.fillHp) { const int ok = RnHpSet(f->st, f->mx); Log("RUN LEVEL enemy 0x%X rises again at %d %%, cursed: health full %s", f->f.handle, x.hpPct, ok ? "ok" : "FAILED"); }
        if (o.cursed) CuSet(f->st);
        if (o.fillKi) RnKiFill(f->st);
        if (o.attackNow) RnAttackNow(f->a);
        const int speed = boss ? 100 : N3ElSpeed(in.speedPct, o.speed), deal = N3RnMul(in.dmgPct, o.deal), take = N3RnMul(f->take, o.take);
        spd |= speed != 100; hits |= deal != 100 || take != 100;
        RnPublish(i, f, speed, deal, take);
    }
    if (dt && g_tn_cap > 0) { for (int i = 0; i < N3RN_FOES; ++i) { const RnFoe* f = i < g_rfN ? &g_rf[i] : 0; TnSet(i, f && f->state != N3RS_DEAD ? f->a : 0, f && f->f.kind == N3RK_BOSS); } TnPlayer(PlayerChar(), GetTickCount64()); }
    g_rnInfo.level = in.level; g_rnInfo.foes = g_rfN; g_rnInfo.set = set; g_rnInfo.refused = refused;
    ReleaseSRWLockExclusive(&g_rn_lock);
    if (spd) CbSpdInstall("the run's enemies");
    if (hits && !g_cb_hp_state) CbHpInstall("the run's enemies");
}
static void RnOff(const char* why) {
    if (!InterlockedExchange(&g_rn_on, 0)) return;
    for (int i = 0; i < N3RN_FOES; ++i) RnPublish(i, 0, 100, 100, 100);
    TnOff();
    AcquireSRWLockExclusive(&g_rn_lock); g_rfN = 0; memset(g_rf, 0, sizeof g_rf); g_rn.fresh = 0; ReleaseSRWLockExclusive(&g_rn_lock);
    if (g_rhp.src == kRnSrc) g_rhp.act = 0;
    if (InterlockedExchange(&g_rn_acq, 0) && NIOH3_CORE_HAS_V4(g_core) && g_core->svc_release) g_core->svc_release(N3_COMBAT_SVC, "Combat.run");
    Log("RUN LEVEL off (%s): normal %d killed, %d ms on average; elite %d, %d ms; boss %d, %d ms", why, g_rnInfo.kills[0], g_rnInfo.avgMs[0], g_rnInfo.kills[1], g_rnInfo.avgMs[1], g_rnInfo.kills[2], g_rnInfo.avgMs[2]);
}
// Core tick, right before CbRushTick (a boss must have his level before Boss Rush looks at him)
static void CbRunTick(void) {
    static ULONGLONG at; static uint64_t act[1024];
    if (!g_cb_ready || (!g_rn_lease && !g_rn_on && !g_rt[0])) return;
    const ULONGLONG now = GetTickCount64();
    if (now - at < 50) return;
    const int gap = (int)(now - at > 250 ? 250 : now - at); at = now;
    const uint8_t* gs = GameState();
    if (gs && gs[2]) { InterlockedExchange64(&g_rn_lease, 0); RnOff("a load"); return; }  // the old handles mean nothing any more: the next list starts anew
    const int n = Actors(act, 1024);
    RnTest(act, n);
    const LONG64 lease = g_rn_lease;
    if (!RnLive(lease, now)) { if (g_rn_on) RnOff(lease ? "its owner is silent" : "over"); InterlockedCompareExchange64(&g_rn_lease, 0, lease); return; }
    if (!RnReady()) { static int once; if (!once++) Log("RUN LEVEL: the game's level functions were not found on this version: enemies keep the level of the place"); InterlockedExchange64(&g_rn_lease, 0); return; }
    if (!InterlockedExchange(&g_rn_users, 1)) {
        CbHpAdd(N3CB_SCALE, 900, RnHit, 0, &g_rn_on, "Combat.run"); CbSpeedAdd(10, RnSpeed, 0, &g_rn_on, "Combat.run");
        Log("RUN LEVEL the game's health table here: level 1 %llu, 10 %llu, 50 %llu, 100 %llu, 200 %llu (decoded: 901, 1090, 1930, 3159, 4998)", (unsigned long long)RlCurve(1), (unsigned long long)RlCurve(10),
            (unsigned long long)RlCurve(50), (unsigned long long)RlCurve(100), (unsigned long long)RlCurve(200));
    }
    if (!g_rn_on) {
        AcquireSRWLockExclusive(&g_rn_lock); memset(&g_rnInfo, 0, sizeof g_rnInfo); g_rn.fresh = 1; ReleaseSRWLockExclusive(&g_rn_lock);
        memset(g_rnMs, 0, sizeof g_rnMs);
        if (!InterlockedExchange(&g_rn_acq, 1) && NIOH3_CORE_HAS_V4(g_core) && g_core->svc_acquire) g_core->svc_acquire(N3_COMBAT_SVC, "Combat.run");
        InterlockedExchange(&g_rn_on, 1); Log("RUN LEVEL on (%s): level %d, speed %d %%, damage %d %%", g_rn.owner, g_rn.in.level, g_rn.in.speedPct, g_rn.in.dmgPct);
    }
    RnStep(RushGamePaused() ? 0 : gap, act, n);
}
