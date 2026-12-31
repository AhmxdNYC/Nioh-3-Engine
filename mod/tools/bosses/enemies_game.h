// enemies_game.h - the summon service's regular enemies, game side (game thread, from BsTickWork under g_bsLock): resources, owner pick,
// CreateDynamic, floor check, end, resource release. Pure rules: enemies_calc.h, enemies_group_calc.h. Building blocks: common/boss_spawn.h.
// One placement of the game takes one summoned character, and an arena has few or none. So with no placement free an enemy is asked for
// without an owner: the request CreateDynamic itself fills and queues (docs/engineer/ghost-body.md: the player's double comes the same way),
// with a number of ours. Whether such an ENEMY fights was not seen in the game yet (12-24): "owners" and "way=" of enemies_cmd.h show it.
#include "enemies_group_calc.h"
#include "enemies_ready.h"
static EnTable g_en;
static EnGroups g_eg;
static struct { void* (*init)(void*); uint32_t (*queue)(const void*); uint32_t last; } g_er;  // the request without an owner; queue 0 = not found
static volatile LONG g_erOk;
typedef struct __attribute__((aligned(16))) { uint8_t b[ER_SIZE]; } ErRequest;
static __attribute__((noinline)) void ErFind(void) {  // worker, once
    uint8_t b[0x200]; ErSites s; int32_t d; const uint32_t r = Grva(0x1C0C5E0);
    if (!r) return;
    const uint8_t* f = (const uint8_t*)(B + r);
    __try { memcpy(b, f, sizeof b); } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
    if (!ErParse(b, sizeof b, &s)) { Log("BOSSES enemies: CreateDynamic is not as known here: no enemy without an owner"); return; }
    memcpy(&d, b + s.init + 1, 4); g_er.init = (void* (*)(void*))(f + s.init + 5 + d);
    memcpy(&d, b + s.queue + 1, 4); g_er.queue = (uint32_t (*)(const void*))(f + s.queue + 5 + d);
    Log("BOSSES enemies: the request without an owner is known (init +%llX, queue +%llX)", (unsigned long long)((uintptr_t)g_er.init - B), (unsigned long long)((uintptr_t)g_er.queue - B));
    InterlockedExchange(&g_erOk, 1);
}
static int EnOwnerUsed(uint32_t id) { return EnOwnerTaken(&g_en, id); }

// the actor table, read once per tick (a lookup per enemy and per owner candidate would walk it each time)
static struct { uint64_t a[1024]; uint32_t h[1024]; int n; } g_enSnap;
static __attribute__((noinline)) void EnSnap(void) {
    g_enSnap.n = Actors(g_enSnap.a, 1024);
    for (int i = 0; i < g_enSnap.n; ++i) { __try { g_enSnap.h[i] = *(volatile uint32_t*)(g_enSnap.a[i] + 4); } __except (EXCEPTION_EXECUTE_HANDLER) { g_enSnap.h[i] = 0; } }
}
static uint64_t EnActor(uint32_t h) { for (int i = 0; h && i < g_enSnap.n; ++i) if (g_enSnap.h[i] == h) return g_enSnap.a[i]; return 0; }
static int ErUsed(uint32_t n, void* ctx) {  // an actor has this number, or one of ours is about to, or a placement
    uint64_t cm = 0, c0 = 0, reg = 0, arr = 0, cnt = 0; (void)ctx;
    if (EnActor(n)) return 1;
    for (int i = 0; i < EN_MAX; ++i) if (EnLive(&g_en.s[i]) && g_en.s[i].handle == n) return 1;
    if (GrRd64(Grva(0x45B9E40), &cm) && cm && Rd64(cm, &c0) && c0 && Rd64(c0 + 0x48, &reg) && reg && Rd64(reg, &arr) && Rd64(reg + 8, &cnt) && arr) {
        __try { for (uint64_t i = 0; i < cnt && i < 65536; ++i) if (*(volatile uint32_t*)(arr + i * 16) == n) return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 1; }
    }
    return 0;
}
// 0 = refused. The game makes the character itself early in the next frame.
static __attribute__((noinline)) uint32_t ErCreate(uint32_t chr, const float* p, float yawDeg, int team, uint32_t* ticket) {
    static ErRequest r; const uint32_t num = ErNumber(g_er.last, ErUsed, 0); float m[16]; int32_t player;
    if (!num || team < 0) return 0;
    __try {
        memset(&r, 0, sizeof r); g_er.init(r.b);
        memcpy(&player, r.b + 0x64, 4);
        if (player != -1) { Log("BOSSES enemies: the game's empty request is not as known (+64 = %d)", player); return 0; }  // it would be a player
        ErMatrix(yawDeg * 0.01745329252f, m);
        memcpy(r.b + ER_CHR, &chr, 4); memcpy(r.b + ER_NUMBER, &num, 4); memcpy(r.b + ER_POS, p, 16); memcpy(r.b + ER_MATRIX, m, sizeof m); memcpy(r.b + ER_TEAM, &team, 4);
        r.b[ER_DYNAMIC] = 1;
        *ticket = g_er.queue(r.b);
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log("BOSSES enemies: the request without an owner raised an exception"); InterlockedExchange(&g_erOk, 0); return 0; }
    g_er.last = num;
    return num;
}
static void EnDelete(uint64_t a) { for (int i = 0; i < g_enSnap.n; ++i) if (g_enSnap.a[i] == a) g_enSnap.h[i] = 0; ActorDelete(a); }

static const char* EnWhy(int w) {
    return w == N3_EW_RESOURCES ? "resources not ready after 30 s" : w == N3_EW_NO_OWNER ? "no free owner placement here" : w == N3_EW_REFUSED ? "the game refused CreateDynamic"
         : w == N3_EW_NOT_SEEN ? "never appeared after CreateDynamic" : w == N3_EW_FELL ? "fell through the floor" : w == N3_EW_CANCELLED ? "cancelled" : w == N3_EW_LOAD ? "a load took it" : "";
}
static void EnFail(EnSlot* s, int why, uint64_t now) {
    EnEnd(s, N3_BS_FAILED, why, now); BsWhySet("%s", EnWhy(why));
    Log("BOSSES enemy %d (%s, chr %u, handle 0x%X) failed: %s", s->id, s->tag, s->chr, s->handle, EnWhy(why));
}
static __attribute__((noinline)) int EnActs(uint64_t a) {  // its AI: 1 acts, 0 does not, -1 = not read
    static uint32_t on; uint64_t c = 0, ai = 0;
    if (!on) {  // the switch the game's own "this one does not act" (668D74) writes: mov [rcx+15A4],eax
        const uint32_t r = Grva(0x668D74); on = 1;
        __try { const uint8_t* f = (const uint8_t*)(B + r); for (int i = 0x14; r && i < 0x30 && on == 1; ++i) if (f[i] == 0x89 && f[i + 1] == 0x81) memcpy(&on, f + i + 2, 4); } __except (EXCEPTION_EXECUTE_HANDLER) { on = 1; }
    }
    if (on == 1 || on > 0x4000 || !Rd64(a + 0x3B0, &c) || !c || !Rd64(c + 0x50, &ai) || !ai) return -1;
    __try { return *(volatile uint32_t*)(ai + on) != 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
static __attribute__((noinline)) int EnAt(uint64_t a, float* p) { __try { memcpy(p, (const void*)(a + 0x110), 12); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
// a live actor on this owner, whatever the top digit of its handle (1..4 seen live)
static int EnOwnerActor(uint32_t id) { for (uint32_t d = 1; d <= 4; ++d) if (EnActor(d << 28 | id)) return 1; return 0; }
static int EnOwnerSkip(uint32_t id, void* ctx) {
    (void)ctx;
    return EnOwnerFixed(id) || EnOwnerTaken(&g_en, id) || BsOwnerReserved(&g_bs, id) || N3OwnerBusy(id, 0, 1, EnOwnerActor(id));
}
// why the game has not put it anywhere: how far off it is switched (+8B8: 2 = out of range), its own range (+8D8, 0 = the general one), how far the game thinks it is (+AE28), its home (+200)
static __attribute__((noinline)) void EnPlaceLog(const EnSlot* s, uint64_t a, const char* what, uint64_t now) {
    float pp[4] = {0, 0, 0, 0}, at[3] = {0, 0, 0}, hx = 0, hz = 0, far_ = 0; uint32_t off = 9, own = 0; PlayerPos(pp); EnAt(a, at);
    __try { off = *(volatile uint32_t*)(a + 0x8B8); own = *(volatile uint32_t*)(a + 0x8D8); far_ = *(volatile float*)(a + 0xAE28); hx = *(volatile float*)(a + 0x200); hz = *(volatile float*)(a + 0x208); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    Log("BOSSES enemy %d (chr %u): %s after %llu ms, asked for %.0f m from you (he is at %.0f %.0f %.0f, home %.0f %.0f, range state %u, own range %u, the game measures %.0f cm)", s->id, s->chr, what, (unsigned long long)(now - s->tAlive), hypotf(s->pos[0] - pp[0], s->pos[2] - pp[2]) / 100.0f, at[0], at[1], at[2], hx, hz, off, own, far_);
}
static void EnBuild(EnSlot* s, uint64_t now) {
    float pp[4];
    if (!s->tStart) s->tStart = now;
    if (s->handle) {  // built: wait for the actor
        const uint64_t a = EnActor(s->handle);
        if (a) {
            int dead = 0;
            s->actor = a; s->state = N3_BS_ALIVE; s->tAlive = now;
            if (EnAt(a, s->at)) { s->y = s->at[1]; memcpy(s->from, s->at, sizeof s->from); }
            ActorDeadNow(a, &dead, &s->hp, &s->hpMax);
            Log("BOSSES enemy %d (%s, group %u, chr %u, handle 0x%X) stands after %llu ms: team %d (yours %d), AI %d, HP %llu / %llu, at %.0f %.0f %.0f", s->id, s->tag, s->group, s->chr, s->handle,
                (unsigned long long)(now - s->tCreated), ActorTeam(a), ActorTeam(PlayerChar()), EnActs(a), (unsigned long long)s->hp, (unsigned long long)s->hpMax, s->at[0], s->at[1], s->at[2]);
        }
        else if (now - s->tCreated > EN_APPEAR_MS) EnFail(s, N3_EW_NOT_SEEN, now);
        return;
    }
    if (!s->tOwn && !ResReady(s->chr)) {
        if (!s->reqd) { ResRequest(s->chr); s->reqd = 1; }
        if (now - s->tStart > EN_RES_TIMEOUT_MS) EnFail(s, N3_EW_RESOURCES, now);
        return;
    }
    if (!s->reqd) { ResRequest(s->chr); s->reqd = 1; }  // somebody else's copy is loaded: hold our own ref, or it may be freed under this enemy
    if (!PlayerPos(pp)) return;
    if (!s->tOwn) s->tOwn = now;
    const uint32_t picked = PickOwnerWith(EnOwnerSkip, 0);
    const int d = EnOwnerDecide(&g_en, s, picked, g_erOk != 0, BsOwnerReserved(&g_bs, 1), now);
    if (!d) return;
    if (d < 0) { EnFail(s, N3_EW_NO_OWNER, now); return; }
    __attribute__((aligned(16))) float p[4] = {s->pos[0], s->pos[1], s->pos[2], 1.0f};
    s->way = d; s->tCreated = now;
    if (d == EN_WAY_FREE) {
        const char* src = ""; uint32_t ticket = 0; const int team = EnemyTeamOf(-1, &src);
        s->handle = ErCreate(s->chr, p, s->yaw, team, &ticket);
        Log("BOSSES enemy %d (%s): asked for without an owner (chr %u, number %u, team %d from %s, ticket 0x%X) at %.0f %.0f %.0f yaw %.1f", s->id, s->tag, s->chr, s->handle, team, src, ticket, p[0], p[1], p[2], s->yaw);
    } else {
        s->owner = d == EN_WAY_OWNER ? picked : 1;
        s->handle = CreateBossTeam(s->chr, p, s->yaw, s->owner, "BOSSES enemy", 1, -1);
        Log("BOSSES enemy %d (%s): CreateDynamic(chr %u, owner %u) at %.0f %.0f %.0f yaw %.1f -> 0x%X", s->id, s->tag, s->chr, s->owner, p[0], p[1], p[2], s->yaw, s->handle);
    }
    if (!s->handle) EnFail(s, N3_EW_REFUSED, now);
}
static void EnTrack(EnSlot* s, uint64_t now) {
    const uint64_t a = EnActor(s->handle);
    int dead = 0; uint64_t c = 1, m = 0;
    if (!a) {
        if (!EnMissing(s, now)) return;
        Log("BOSSES enemy %d (chr %u) left the world%s", s->id, s->chr, s->state == N3_BS_DEAD ? " (dead)" : " ALIVE");
        EnEnd(s, N3_BS_GONE, 0, now); return;
    }
    s->actor = a; s->tMiss = 0;
    if (now - s->tAlive < EN_TEAM_MS) TeamEnforce(a, "BOSSES enemy", s->handle, -1);  // only at first: later the player may turn him on purpose
    if (EnRemoveNow(s, now)) { EnDelete(a); EnEnd(s, N3_BS_GONE, 0, now); return; }
    if (s->state == N3_BS_ALIVE && EnAt(a, s->at)) {
        const int np = EnPlace(s, s->at, now);
        if (np == 2) { EnPlaceLog(s, a, "still no place in the world", now); s->y = 0; EnDelete(a); EnFail(s, N3_EW_FELL, now); return; }
        if (np) { s->late = 1; return; }
        if (s->late) { s->late = 0; memcpy(s->from, s->at, sizeof s->from); EnPlaceLog(s, a, "has its place now", now); }
        const float x = s->at[0] - s->from[0], z = s->at[2] - s->from[2]; const int w = (int)sqrtf(x * x + z * z);
        s->y = s->at[1]; if (w > s->moved) s->moved = w;
        if (EnFloor(s, s->y, now) == 2) { Log("BOSSES enemy %d (chr %u): %.1f m under the asked height, %llu ms after he appeared", s->id, s->chr, (s->pos[1] - s->y) / 100.0f, (unsigned long long)(now - s->tAlive)); EnDelete(a); EnFail(s, N3_EW_FELL, now); return; }
    }
    if (s->state == N3_BS_ALIVE) KnStep(s, now);
    const int isDead = ActorDeadNow(a, &dead, &c, &m);
    s->hp = c; s->hpMax = m;
    if (!isDead) { if (s->state == N3_BS_DEAD) { s->tFade = 0; Log("BOSSES enemy %d lives again", s->id); } s->state = N3_BS_ALIVE; }
    else if (s->state != N3_BS_DEAD) {
        s->state = N3_BS_DEAD; s->tDead = now;
        Log("BOSSES enemy %d (chr %u) died after %llu ms, moved %d cm", s->id, s->chr, (unsigned long long)(now - s->tAlive), s->moved);
    }
    const int k = EnClean(s, now);
    if (k == 1) { uint64_t comp = 0; s->tFade = now; if (g_fadeOk) ActorFadeStart(a, 30.0f, &comp); }
    else if (k == 2) { EnDelete(a); Log("BOSSES enemy %d: body removed", s->id); EnEnd(s, N3_BS_GONE, 0, now); }
}
static void EnGroupsTick(uint64_t now) {
    EgTally(&g_eg, &g_en, now);
    for (int i = 0; i < EG_MAX; ++i) {
        EnGroup* g = &g_eg.g[i];
        if (!g->group || g->told || !EgCleared(g, now)) continue;
        g->told = 1;
        Log("BOSSES group %u of %s CLEARED: %d asked for, %d stood, %d died, %d left alive, %d failed", g->group, g->tag, g->asked, g->seen, g->dead, g->gone, g->failed);
    }
}
// ---- under g_bsLock: a request and its groups; a whole group away
static int EnAsk(const N3EnemyReq* r, int n, int* ids, uint64_t now) {
    if (!EnQueue(&g_en, r, n, ids, now)) return 0;
    for (int i = 0; i < n; ++i) if (!EgAsked(&g_eg, &g_en, r[i].owner, r[i].group, 1, now)) Log("BOSSES enemies: %d groups are busy, group %u of %.15s is not counted", EG_MAX, r[i].group, r[i].owner);
    return n;
}
static int EnGroupOut(const char* tag, uint32_t group, uint64_t now) {
    int n = EnCancel(&g_en, tag, group, now);
    for (int i = 0; tag && i < EN_MAX; ++i) {
        EnSlot* s = &g_en.s[i];
        if (s->id && EnLive(s) && !s->remove && !strncmp(s->tag, tag, sizeof s->tag - 1) && (!group || s->group == group)) { s->remove = 1; ++n; }
    }
    return n;
}
static void EnTick(uint64_t now, int loading) {
    int used = 0;
    EpTick(loading);
    for (int i = 0; i < EN_MAX && !used; ++i) used = g_en.s[i].id && (EnLive(&g_en.s[i]) || g_en.s[i].reqd);
    if (!used) { EnGroupsTick(now); return; }  // the last ones' end is still to be counted
    if (!loading) EnSnap();
    for (int i = 0; i < EN_MAX; ++i) {
        EnSlot* s = &g_en.s[i];
        if (!s->id) continue;
        if (EnLive(s) && loading) { if (s->handle) EnEnd(s, N3_BS_GONE, N3_EW_LOAD, now); else EnEnd(s, N3_BS_FAILED, N3_EW_CANCELLED, now); continue; }  // the load frees every dynamic actor
        if (s->remove && s->state == N3_BS_LOADING && !s->handle) { EnEnd(s, N3_BS_FAILED, N3_EW_CANCELLED, now); continue; }
        if (s->state == N3_BS_ALIVE || s->state == N3_BS_DEAD) EnTrack(s, now);
        if (EnRefDue(s, now, loading)) {
            const int h = EnRefHeir(&g_en, i);
            if (h >= 0) g_en.s[h].reqd = 1; else ResRelease(s->chr);
            s->reqd = 0;
        }
    }
    if (!loading && PlayerChar()) { EnSlot* s = EnNext(&g_en); if (s) EnBuild(s, now); }
    EnGroupsTick(now);
}
