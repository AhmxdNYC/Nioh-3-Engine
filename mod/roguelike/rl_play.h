// rl_play.h - Roguelike: one tab, two ways to play. "page.Roguelike" is the page of the full run (rl_page.h, a page kit) or of the boss run (common/boss_run/bossrush_provider.h);
// the first row of both, "How to play", changes between them. While a run is on, its page is the one that shows. The menu sees one provider: one session, and generations that
// carry which side they belong to, so a press for one page never lands on the other.
// The menu's thread only; the boss side runs its actions on the worker, so the change waits for it with the old page still up.
// Included inside the mod's namespace after rl_page.h; the boss side is asked through RlSide, so tests/rl_play_test.cpp drives it alone.
#pragma once

struct RlSide {
    int (*attach)(uint64_t host, uint64_t* session);
    int (*detach)(uint64_t session);
    int (*post)(uint64_t session, uint64_t generation, uint32_t action);
    int (*copy)(uint64_t session, N3PageSnapshot* out, uint32_t bytes);
    int (*lines)(uint64_t session, uint64_t generation, uint32_t first, uint32_t count, N3PageLine* out, uint32_t bytes, uint32_t* total);
    void (*flipped)();                 // the page opens because "How to play" was changed: the cursor stays on that row
};
RlSide g_plBoss{};                     // set before the page is published
std::atomic<int> g_plForce{0};         // the worker: 1 = the full run's page, 2 = the boss run's, 0 = what the player chose
std::atomic<bool> g_plScene{false};    // the worker: the end of a boss run is still on (Return, Fight again): the tab opens on its page
std::atomic<bool> g_plShare{false};    // the boss run's page asked for the page of the codes: it is the full run's kit that has it, until the player leaves it
struct { SRWLOCK lock = SRWLOCK_INIT; uint64_t host = 0, session = 0, boss = 0; int side = 0; bool open = false, asked = false, closeBoss = false; uint64_t since = 0; } g_pl;  // side: 0 full, 1 boss

int RlPlWant() { const int f = g_plForce.load(); return f ? f - 1 : !g_plShare.load() && RlCfgGet().play == kPlayBoss; }
bool RlPlBossSnap(N3PageSnapshot* s) {
    if (!g_pl.boss && (!g_plBoss.attach || g_plBoss.attach(g_pl.host, &g_pl.boss) != N3PG_OK)) { g_pl.boss = 0; return false; }
    s->size = sizeof *s; s->version = N3PAGES_SNAPSHOT_VERSION;
    const int r = g_plBoss.copy(g_pl.boss, s, sizeof *s);
    if (r == N3PG_STALE_SESSION) g_pl.boss = 0;
    return r == N3PG_OK && (s->flags & N3PG_F_READY);
}
void RlPlCloseBoss() {
    if (!g_pl.boss) { g_pl.closeBoss = false; return; }
    g_pl.closeBoss = g_plBoss.post(g_pl.boss, 0, N3PG_CLOSE) == N3PG_BUSY;
}
void RlPlKitOpen(bool flip) {  // the full run's first page: the cursor on Start, or where the player just was
    if (n3pk_post(&g_rlPageKit, g_pl.session, g_rlPageKit.gen, N3PG_OPEN) == N3PG_OK && !flip) g_rlPageKit.sel[0] = kRwStart;
    if (g_plShare.load()) { g_rlp.share(kCaOpen); n3pk_push(&g_rlPageKit, kPgShare); }
}
void RlPlFollow() {  // under the lock: the side that should show
    static N3PageSnapshot s;
    if (g_pl.closeBoss) RlPlCloseBoss();
    if (g_plShare.load() && (!g_pl.open || g_plForce.load() || (!g_pl.side && g_rlPageKit.depth < 2))) g_plShare.store(false);
    const int want = RlPlWant();
    if (want == g_pl.side) { g_pl.asked = false; return; }
    if (!want) {
        if (g_pl.open) RlPlKitOpen(true);
        g_pl.side = 0; g_pl.asked = false; RlPlCloseBoss();
        return;
    }
    if (g_pl.closeBoss) return;
    if (!RlPlBossSnap(&s)) { g_pl.asked = false; return; }  // its bosses still load
    if (g_pl.open && !(s.flags & N3PG_F_OPEN)) {
        if (!g_pl.asked) { if (g_plBoss.flipped) g_plBoss.flipped(); g_pl.asked = g_plBoss.post(g_pl.boss, s.generation, N3PG_OPEN) == N3PG_OK; }
        return;
    }
    n3pk_post(&g_rlPageKit, g_pl.session, 0, N3PG_CLOSE);
    g_pl.side = 1; g_pl.asked = false;
}
struct RlPlTry { bool held = TryAcquireSRWLockExclusive(&g_pl.lock) != FALSE; ~RlPlTry() { if (held) ReleaseSRWLockExclusive(&g_pl.lock); } };

int RlPlAttach(uint64_t host, uint64_t* session) {
    RlPlTry t; if (!t.held) return N3PG_BUSY;
    const int r = n3pk_attach(&g_rlPageKit, host, session);
    if (r != N3PG_OK) return r;
    if (g_pl.session != *session) { g_pl.host = host; g_pl.session = *session; g_pl.boss = 0; g_pl.open = g_pl.asked = g_pl.closeBoss = false; g_pl.side = 0; g_pl.since = GetTickCount64(); }
    RlPlFollow();
    return r;
}
int RlPlDetach(uint64_t session) {
    RlPlTry t; if (!t.held) return N3PG_BUSY;
    if (!session || session != g_pl.session) return N3PG_STALE_SESSION;
    if (g_pl.boss && g_plBoss.detach(g_pl.boss) == N3PG_BUSY) return N3PG_BUSY;
    n3pk_detach(&g_rlPageKit, session);
    g_pl.host = g_pl.session = g_pl.boss = 0; g_pl.open = g_pl.asked = g_pl.closeBoss = false;
    return N3PG_OK;
}
int RlPlPost(uint64_t session, uint64_t generation, uint32_t action) {
    RlPlTry t; if (!t.held) return N3PG_BUSY;
    if (!session || session != g_pl.session) return N3PG_STALE_SESSION;
    if (action == N3PG_CLOSE) { g_pl.open = false; g_pl.asked = false; RlPlCloseBoss(); return n3pk_post(&g_rlPageKit, session, 0, action); }
    if ((int)(generation & 1) != g_pl.side) return N3PG_STALE_GEN;
    const bool opens = action == N3PG_OPEN || action == N3PG_RESUME;
    if (opens && g_plScene.load() && !g_plForce.load() && RlCfgGet().play != kPlayBoss) { RlCfg c = RlCfgGet(); c.play = kPlayBoss; RlCfgSet(c); }  // the Return object, or the player looks at how it went
    if (g_pl.asked) return N3PG_BUSY;  // the other page is about to come
    const int r = g_pl.side ? g_plBoss.post(g_pl.boss, generation >> 1, action) : n3pk_post(&g_rlPageKit, session, generation >> 1, action);
    if (r == N3PG_OK && opens) { g_pl.open = true; if (!g_pl.side && action == N3PG_OPEN) g_rlPageKit.sel[0] = kRwStart; }
    return r;
}
int RlPlCopy(uint64_t session, N3PageSnapshot* out, uint32_t bytes) {
    RlPlTry t; if (!t.held) return N3PG_BUSY;
    if (!session || session != g_pl.session) return N3PG_STALE_SESSION;
    RlPlFollow();
    if (!g_pl.side) {
        const int r = n3pk_copy(&g_rlPageKit, session, out, bytes);
        if (r == N3PG_OK && g_pl.boss && !g_pl.open && RlPlWant() && GetTickCount64() - g_pl.since < 300) out->flags &= ~N3PG_F_READY;  // the boss page is one pass away: no wrong page first
        if (r == N3PG_OK) { out->generation = out->generation * 2; if (!(out->flags & N3PG_F_OPEN)) g_pl.open = false; }
        return r;
    }
    if (!out || bytes < sizeof *out || out->size != bytes) return N3PG_BAD_VERSION;
    const uint32_t size = out->size, version = out->version;
    if (!(size == sizeof(N3PageSnapshotV4) && version == N3PAGES_SNAPSHOT_VERSION_TALL) && !(size == sizeof(N3PageSnapshotV3) && version == N3PAGES_SNAPSHOT_VERSION_VC) &&
        !(size == sizeof *out && version == N3PAGES_SNAPSHOT_VERSION)) return N3PG_BAD_VERSION;
    static N3PageSnapshot s;  // under the lock
    s.size = sizeof s; s.version = N3PAGES_SNAPSHOT_VERSION;
    const int r = g_plBoss.copy(g_pl.boss, &s, sizeof s);
    if (r == N3PG_STALE_SESSION) { g_pl.boss = 0; g_pl.side = 0; return N3PG_BUSY; }
    if (r != N3PG_OK) return r;
    memset((char*)out + sizeof s, 0, size - sizeof s);  // no value colours, no lines past 24: copy_lines has the rest
    *out = s; out->size = size; out->version = version; out->session = session; out->generation = s.generation * 2 + 1;
    if (version == N3PAGES_SNAPSHOT_VERSION_TALL) ((N3PageSnapshotV4*)out)->row_count = s.row_count;
    if (g_pl.open && !(s.flags & N3PG_F_OPEN) && (s.flags & N3PG_F_CLOSE_REQ)) g_pl.open = false;
    return N3PG_OK;
}
int RlPlLines(uint64_t session, uint64_t generation, uint32_t first, uint32_t count, N3PageLine* out, uint32_t bytes, uint32_t* total) {
    RlPlTry t; if (!t.held) return N3PG_BUSY;
    if (!session || session != g_pl.session) return N3PG_STALE_SESSION;
    if ((int)(generation & 1) != g_pl.side) return N3PG_STALE_GEN;
    return g_pl.side ? g_plBoss.lines(g_pl.boss, generation >> 1, first, count, out, bytes, total) : n3pk_lines(&g_rlPageKit, session, generation >> 1, first, count, out, bytes, total);
}
const N3PageProvider kRlPlay = {N3_SVC_HDR(N3PageProvider, N3PAGES_VERSION), "Roguelike", "Roguelike", N3PAGES_REQUIRED_CAPS | N3PG_CAP_VALUE_COLOR | N3PG_CAP_TALL | N3PG_CAP_LIST, 0,
                                RlPlAttach, RlPlDetach, RlPlPost, RlPlCopy, nullptr, nullptr, RlPlLines};
