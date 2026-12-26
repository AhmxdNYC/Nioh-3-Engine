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
// a live actor on this owner, whatever the top digit of its handle
static uint32_t EnOwnerSlots(uint32_t id) { uint32_t b = 0; for (int i = 0; i < g_enSnap.n; ++i) if ((g_enSnap.h[i] & 0x0FFFFFFFu) == id) b |= 1u << (g_enSnap.h[i] >> 28); return b & ~1u; }  // bit 0 = he himself
static int EnOwnerActor(uint32_t id) { return EnOwnerSlots(id) != 0; }
// the slot for a further enemy on this owner, 0 = none (or this build does not allow it)
static int EnShareSlot(uint32_t id) {
    static uint32_t turn; uint64_t w, r; int nat = 0; uint32_t busy = EnOwnerSlots(id);
    if (!DynOwner(id, &w, &r, &nat)) return 0;
    for (uint32_t d = 1; d <= EN_SLOT_MAX; ++d) if (EnHandleTaken(&g_en, d << 28 | id)) busy |= 1u << d;  // built, not in the world yet
    return EnSlotPick(nat, busy, turn++);
}
static int EnOwnerNative(uint32_t id) { uint64_t w, r; int nat = 0; return DynOwner(id, &w, &r, &nat) ? nat : 0; }
// every living placement carries somebody: the one with the fewest of ours that has a slot left (1 = none)
static int EnShareSkip(uint32_t id, void* ctx) { return EnOwnerFixed(id) || BsOwnerReserved(&g_bs, id) || EnOwnerLoad(&g_en, id) > *(const int*)ctx || !EnShareSlot(id); }
static uint32_t EnSharePick(void) {
    if (DynShareOk()) for (int most = 0; most < EN_SLOT_MAX; ++most) { const uint32_t id = PickOwnerWith(EnShareSkip, &most); if (id > 1) return id; }
    return 1;
}
static int EnOwnerSkip(uint32_t id, void* ctx) {
    (void)ctx;
    return EnOwnerFixed(id) || EnOwnerTaken(&g_en, id) || BsOwnerReserved(&g_bs, id) || N3OwnerBusy(id, 0, 1, EnOwnerActor(id));
}
static int EnActorAt(uint64_t a, float at[3]) { __try { for (int k = 0; k < 3; ++k) at[k] = *(volatile float*)(a + 0x110 + 4 * k); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
static int EnActorY(uint64_t a, float* y) { float at[3]; if (!EnActorAt(a, at)) return 0; *y = at[1]; return 1; }
// why the game has not put it anywhere: how far off it is switched (+8B8: 2 = out of range), its own range (+8D8, 0 = the general one), how far the game thinks it is (+AE28), its home (+200)
static __attribute__((noinline)) void EnPlaceLog(const EnSlot* s, uint64_t a, const char* what, uint64_t now) {
    float pp[4] = {0, 0, 0, 0}, at[3] = {0, 0, 0}, hx = 0, hz = 0, far_ = 0; uint32_t off = 9, own = 0; PlayerPos(pp); EnActorAt(a, at);
    __try { off = *(volatile uint32_t*)(a + 0x8B8); own = *(volatile uint32_t*)(a + 0x8D8); far_ = *(volatile float*)(a + 0xAE28); hx = *(volatile float*)(a + 0x200); hz = *(volatile float*)(a + 0x208); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    Log("BOSSES enemy %d (chr %u): %s after %llu ms, asked for %.0f m from you (he is at %.0f %.0f %.0f, home %.0f %.0f, range state %u, own range %u, the game measures %.0f cm)", s->id, s->chr, what, (unsigned long long)(now - s->tAlive), hypotf(s->pos[0] - pp[0], s->pos[2] - pp[2]) / 100.0f, at[0], at[1], at[2], hx, hz, off, own, far_);
}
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
    uint32_t picked = PickOwnerWith(EnOwnerSkip, 0);
    if (picked <= 1) picked = EnSharePick();
    const int d = EnOwnerDecide(&g_en, s, picked, BsOwnerReserved(&g_bs, 1), picked <= 1 && EnShareSlot(1) > 0, now);
    if (!d) return;
    if (d < 0) { EnFail(s, N3_EW_NO_OWNER, now); return; }
    __attribute__((aligned(16))) float p[4] = {s->pos[0], s->pos[1], s->pos[2], 1.0f};
    s->owner = picked > 1 ? picked : 1;
    const int more = EnOwnerLoad(&g_en, s->owner) > 1 || EnOwnerActor(s->owner), nat = EnOwnerNative(s->owner);  // this one counts itself
    const int slot = more || nat ? EnShareSlot(s->owner) : 0;  // a summoner keeps his own slots for what he calls himself
    s->handle = slot ? CreateBossTeamOn(s->chr, p, s->yaw, s->owner, slot, "BOSSES enemy", 1, -1) : more && EnActor(DYN_HANDLE(s->owner)) ? 0 : CreateBossTeam(s->chr, p, s->yaw, s->owner, "BOSSES enemy", 1, -1);
    s->tCreated = now;
    if (slot) Log("BOSSES enemy %d: slot %d of owner %u (%d of ours on him, the game's own slots there: %d)", s->id, slot, s->owner, EnOwnerLoad(&g_en, s->owner) - 1, nat);
    Log("BOSSES enemy %d (%s): CreateDynamic(chr %u, owner %u) at %.0f %.0f %.0f yaw %.1f -> 0x%X", s->id, s->tag, s->chr, s->owner, p[0], p[1], p[2], s->yaw, s->handle);
    if (!s->handle) EnFail(s, N3_EW_REFUSED, now);
}
static void EnTrack(EnSlot* s, uint64_t now) {
    const uint64_t a = EnActor(s->handle);
    int dead = 0; uint64_t c = 1, m = 0;
    if (!a) {
        static int said;  // taken away while he lived: a rest, or the game unloaded the place (his own or his owner's)
        if (s->state == N3_BS_ALIVE && ++said <= 300) Log("BOSSES enemy %d (chr %u, handle 0x%X) is gone alive after %llu s, his owner %u %s", s->id, s->chr, s->handle, (unsigned long long)((now - s->tAlive) / 1000), s->owner, OwnerActor(s->owner) ? "is still there" : "is gone too");
        EnEnd(s, N3_BS_GONE, 0, now); return;
    }
    s->actor = a;
    if (now - s->tAlive < EN_TEAM_MS) TeamEnforce(a, "BOSSES enemy", s->handle, -1);  // only at first: later the player may turn him on purpose
    if (EnRemoveNow(s, now)) { EnDelete(a); EnEnd(s, N3_BS_GONE, 0, now); return; }
    float at[3];
    if (s->state == N3_BS_ALIVE && EnActorAt(a, at)) {
        const int np = EnPlace(s, at, now);
        if (np == 2) { EnPlaceLog(s, a, "still no place in the world", now); s->y = 0; EnDelete(a); EnFail(s, N3_EW_FELL, now); return; }
        if (np) { s->late = 1; return; }
        if (s->late) { s->late = 0; EnPlaceLog(s, a, "has its place now", now); }
    }
    if (s->state == N3_BS_ALIVE && EnActorY(a, &s->y) && EnFloor(s, s->y, now) == 2) { Log("BOSSES enemy %d (chr %u): %.1f m under the asked height, %llu ms after he appeared", s->id, s->chr, (s->pos[1] - s->y) / 100.0f, (unsigned long long)(now - s->tAlive)); EnDelete(a); EnFail(s, N3_EW_FELL, now); return; }
    if (!ActorDeadNow(a, &dead, &c, &m)) s->state = N3_BS_ALIVE;
    else if (s->state != N3_BS_DEAD) { s->state = N3_BS_DEAD; s->tDead = now; }
}
// characters held ready for somebody (enemy_preload): one Load::Character ref each. New ones are taken before old ones go, so what is on both lists never unloads
static struct { uint32_t want[N3_EN_PRELOAD], have[N3_EN_PRELOAD]; int nWant, nHave, ready; } g_enPre;
static void EnPreload(void) {
    int same = g_enPre.nWant == g_enPre.nHave && !memcmp(g_enPre.want, g_enPre.have, sizeof(uint32_t) * (size_t)g_enPre.nWant), k = 0;
    if (!same) {
        for (int i = 0; i < g_enPre.nWant; ++i) ResRequest(g_enPre.want[i]);
        for (int i = 0; i < g_enPre.nHave; ++i) ResRelease(g_enPre.have[i]);
        memcpy(g_enPre.have, g_enPre.want, sizeof g_enPre.have); g_enPre.nHave = g_enPre.nWant;
    }
    for (int i = 0; i < g_enPre.nHave; ++i) k += ResReady(g_enPre.have[i]) != 0;
    g_enPre.ready = k;
}
static void EnTick(uint64_t now, int loading) {
    int used = 0;
    if (!loading && PlayerChar()) EnPreload();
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
