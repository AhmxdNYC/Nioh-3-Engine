// enemies_game.h - the summon service's regular enemies, game side (game thread, from BsTickWork under g_bsLock): resources, owner pick,
// CreateDynamic, floor check, end, resource release. Pure rules: enemies_calc.h. Building blocks: common/boss_spawn.h.
#include "enemies_calc.h"
static EnTable g_en;
static int EnOwnerUsed(uint32_t id) { return EnOwnerTaken(&g_en, id); }

// the actor table, read once per tick (a lookup per enemy and per owner candidate would walk it each time)
static struct { uint64_t a[1024]; uint32_t h[1024]; int n; } g_enSnap;
static __attribute__((noinline)) void EnSnap(void) {
    g_enSnap.n = Actors(g_enSnap.a, 1024);
    for (int i = 0; i < g_enSnap.n; ++i) { __try { g_enSnap.h[i] = *(volatile uint32_t*)(g_enSnap.a[i] + 4); } __except (EXCEPTION_EXECUTE_HANDLER) { g_enSnap.h[i] = 0; } }
}
static uint64_t EnActor(uint32_t h) { for (int i = 0; h && i < g_enSnap.n; ++i) if (g_enSnap.h[i] == h) return g_enSnap.a[i]; return 0; }
static void EnDelete(uint64_t a) { for (int i = 0; i < g_enSnap.n; ++i) if (g_enSnap.a[i] == a) g_enSnap.h[i] = 0; ActorDelete(a); }

static const char* EnWhy(int w) {
    return w == N3_EW_RESOURCES ? "resources not ready after 30 s" : w == N3_EW_NO_OWNER ? "no free owner placement here" : w == N3_EW_REFUSED ? "the game refused CreateDynamic"
         : w == N3_EW_NOT_SEEN ? "never appeared after CreateDynamic" : w == N3_EW_FELL ? "fell through the floor" : w == N3_EW_CANCELLED ? "cancelled" : "";
}
static void EnFail(EnSlot* s, int why, uint64_t now) {
    EnEnd(s, N3_BS_FAILED, why, now); BsWhySet("%s", EnWhy(why));
    Log("BOSSES enemy %d (%s, chr %u, handle 0x%X) failed: %s", s->id, s->tag, s->chr, s->handle, EnWhy(why));
}
// a live actor on this owner, whatever the top digit of its handle (1..4 seen live)
static int EnOwnerActor(uint32_t id) { for (uint32_t d = 1; d <= 4; ++d) if (EnActor(d << 28 | id)) return 1; return 0; }
static int EnOwnerSkip(uint32_t id, void* ctx) {
    (void)ctx;
    return EnOwnerFixed(id) || EnOwnerTaken(&g_en, id) || BsOwnerReserved(&g_bs, id) || N3OwnerBusy(id, 0, 1, EnOwnerActor(id));
}
static int EnActorY(uint64_t a, float* y) { __try { *y = *(volatile float*)(a + 0x114); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
static void EnBuild(EnSlot* s, uint64_t now) {
    float pp[4];
    if (!s->tStart) s->tStart = now;
    if (s->handle) {  // built: wait for the actor
        const uint64_t a = EnActor(s->handle);
        if (a) { s->actor = a; s->state = N3_BS_ALIVE; s->tAlive = now; EnActorY(a, &s->y); }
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
    const int d = EnOwnerDecide(&g_en, s, picked, BsOwnerReserved(&g_bs, 1), now);
    if (!d) return;
    if (d < 0) { EnFail(s, N3_EW_NO_OWNER, now); return; }
    __attribute__((aligned(16))) float p[4] = {s->pos[0], s->pos[1], s->pos[2], 1.0f};
    s->owner = picked > 1 ? picked : 1;
    s->handle = CreateBossTeam(s->chr, p, s->yaw, s->owner, "BOSSES enemy", 1, -1);
    s->tCreated = now;
    Log("BOSSES enemy %d (%s): CreateDynamic(chr %u, owner %u) at %.0f %.0f %.0f yaw %.1f -> 0x%X", s->id, s->tag, s->chr, s->owner, p[0], p[1], p[2], s->yaw, s->handle);
    if (!s->handle) EnFail(s, N3_EW_REFUSED, now);
}
static void EnTrack(EnSlot* s, uint64_t now) {
    const uint64_t a = EnActor(s->handle);
    int dead = 0; uint64_t c = 1, m = 0;
    if (!a) { EnEnd(s, N3_BS_GONE, 0, now); return; }
    s->actor = a;
    if (now - s->tAlive < EN_TEAM_MS) TeamEnforce(a, "BOSSES enemy", s->handle, -1);  // only at first: later the player may turn him on purpose
    if (EnRemoveNow(s, now)) { EnDelete(a); EnEnd(s, N3_BS_GONE, 0, now); return; }
    if (s->state == N3_BS_ALIVE && EnActorY(a, &s->y) && EnFloor(s, s->y, now) == 2) { EnDelete(a); EnFail(s, N3_EW_FELL, now); return; }
    if (!ActorDeadNow(a, &dead, &c, &m)) s->state = N3_BS_ALIVE;
    else if (s->state != N3_BS_DEAD) { s->state = N3_BS_DEAD; s->tDead = now; }
}
static void EnTick(uint64_t now, int loading) {
    int used = 0;
    for (int i = 0; i < EN_MAX && !used; ++i) used = g_en.s[i].id && (EnLive(&g_en.s[i]) || g_en.s[i].reqd);
    if (!used) return;
    if (!loading) EnSnap();
    for (int i = 0; i < EN_MAX; ++i) {
        EnSlot* s = &g_en.s[i];
        if (!s->id) continue;
        if (EnLive(s) && loading) { if (s->handle) EnEnd(s, N3_BS_GONE, 0, now); else EnEnd(s, N3_BS_FAILED, N3_EW_CANCELLED, now); continue; }  // the load frees every dynamic actor
        if (s->remove && s->state == N3_BS_LOADING && !s->handle) { EnEnd(s, N3_BS_FAILED, N3_EW_CANCELLED, now); continue; }
        if (s->state == N3_BS_ALIVE || s->state == N3_BS_DEAD) EnTrack(s, now);
        if (EnRefDue(s, now, loading)) {
            const int h = EnRefHeir(&g_en, i);
            if (h >= 0) g_en.s[h].reqd = 1; else ResRelease(s->chr);
            s->reqd = 0;
        }
    }
    if (loading || !PlayerChar()) return;
    EnSlot* s = EnNext(&g_en);
    if (s) EnBuild(s, now);
}
