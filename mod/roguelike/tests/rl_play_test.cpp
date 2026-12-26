// rl_play_test.cpp - one tab, two ways to play (rl_play.h), asked as the menu asks: which page shows, where the cursor stands, that a press never lands on the other page,
// that a run's own page always wins, and what happens while the boss run's side is not there, busy or slow. The boss run's side is a stand-in here; its real page is
// driven by bossrush/tests/rush_page_test.cpp. Built and run by build.bat.
#include "rl_scenes.h"
using namespace roguelike;
static int checks = 0, fails = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

struct Boss {  // as bossrush_provider.h: actions wait for the worker (Work)
    bool there = true, busy = false, ready = false, open = false, close = false; uint64_t session = 0, gen = 1; std::vector<uint32_t> q; int flips = 0, sel = 0, detached = 0; uint32_t last = 99;
} b;
static int BAttach(uint64_t, uint64_t* s) { if (!b.there) return N3PG_UNAVAILABLE; if (b.busy) return N3PG_BUSY; if (!b.session) { b.session = 700; b.ready = false; b.open = false; } *s = b.session; return N3PG_OK; }
static int BDetach(uint64_t s) { if (b.busy) return N3PG_BUSY; if (s != b.session) return N3PG_STALE_SESSION; b.session = 0; b.open = false; ++b.detached; return N3PG_OK; }
static int BPost(uint64_t s, uint64_t g, uint32_t a) {
    if (b.busy) return N3PG_BUSY; if (s != b.session) return N3PG_STALE_SESSION;
    if (a == N3PG_CLOSE) { b.close = true; b.q.clear(); return N3PG_OK; }
    if (g != b.gen) return N3PG_STALE_GEN;
    b.q.push_back(a); return N3PG_OK;
}
static int BCopy(uint64_t s, N3PageSnapshot* o, uint32_t n) {
    if (n != sizeof *o || o->size != sizeof *o || o->version != 2) return N3PG_BAD_VERSION;
    if (b.busy) return N3PG_BUSY; if (s != b.session) return N3PG_STALE_SESSION;
    memset(o, 0, sizeof *o); o->size = sizeof *o; o->version = 2; o->session = s; o->generation = b.gen; o->flags = (b.ready ? N3PG_F_READY : 0u) | (b.open ? N3PG_F_OPEN : 0u);
    if (b.open) { o->row_count = 24; for (int i = 0; i < 24; ++i) snprintf(o->rows[i].text, sizeof o->rows[i].text, "boss row %d", i); o->rows[1 + b.sel].selected = 1; }
    return N3PG_OK;
}
static int BLines(uint64_t, uint64_t g, uint32_t, uint32_t, N3PageLine*, uint32_t, uint32_t* t) { if (g != b.gen) return N3PG_STALE_GEN; *t = 77; return N3PG_OK; }
static void Work() { if (b.close) { b.open = b.close = false; ++b.gen; } for (uint32_t a : b.q) { b.last = a; if (a == N3PG_OPEN || a == N3PG_RESUME) b.open = true; ++b.gen; } b.q.clear(); if (b.session) b.ready = true; }

static uint64_t ses; static N3PageSnapshotV4 v4; static N3PageSnapshot& snap = v4.v3.v2;
static int Copy() { memset(&v4, 0, sizeof v4); snap.size = sizeof v4; snap.version = N3PAGES_SNAPSHOT_VERSION_TALL; return kRlPlay.copy_snapshot(ses, &snap, sizeof v4); }
static int Post(uint32_t a) { return kRlPlay.post(ses, snap.generation, a); }
static bool BossShows() { return snap.generation % 2 == 1 && !strncmp(snap.rows[0].text, "boss row", 8); }
static bool FullShows() { return snap.generation % 2 == 0 && !strcmp(snap.rows[0].text, "Roguelike"); }
static std::string Sel() { for (uint32_t i = 0; i < snap.row_count; ++i) if (snap.rows[i].selected) { std::string t = snap.rows[i].text; return t.substr(0, t.find('\t')); } return "-"; }
static void Press(uint32_t a) { CHECK(Post(a) == N3PG_OK); CHECK(Copy() == N3PG_OK); }
static void Fresh(int play) {  // the menu is opened on the tab
    if (ses) { kRlPlay.post(ses, 0, N3PG_CLOSE); Work(); b.busy = false; CHECK(kRlPlay.detach(ses) == N3PG_OK); ses = 0; }
    b = Boss{}; SetScene(kScNone); RlCfg c = RlCfgGet(); c.play = play; RlCfgSet(c); g_plForce = 0; g_plScene = false;
    CHECK(kRlPlay.attach(5, &ses) == N3PG_OK && ses);
}
static void Settle() { for (int i = 0; i < 3; ++i) { Work(); CHECK(Copy() == N3PG_OK); } }

int main() {
    SceneData(); g_plBoss = RlSide{BAttach, BDetach, BPost, BCopy, BLines, [] { ++b.flips; }};
    CHECK((kRlPlay.caps & (N3PG_CAP_TALL | N3PG_CAP_LIST)) == (N3PG_CAP_TALL | N3PG_CAP_LIST) && kRlPlay.copy_lines);
    // the full run: Start under the cursor, how to play above it
    Fresh(kPlayFull); CHECK(Copy() == N3PG_OK && (snap.flags & N3PG_F_READY) && !(snap.flags & N3PG_F_OPEN)); Press(N3PG_OPEN);
    CHECK(FullShows() && Sel() == "Start a run" && !strncmp(snap.rows[1].text, "How to play\t< Full run >", 24) && v4.row_count == snap.row_count);
    Press(N3PG_UP); CHECK(Sel() == "Who you play"); Press(N3PG_UP); CHECK(Sel() == "How to play" && strstr(snap.footer, "Boss run: your own character"));
    // over to the boss run: the old page stays up until the worker has opened the new one, and takes no press meanwhile
    b.session = 0; CHECK(Post(N3PG_RIGHT) == N3PG_OK && RlCfgGet().play == kPlayBoss);
    CHECK(Copy() == N3PG_OK && FullShows()); Work(); CHECK(Copy() == N3PG_OK && FullShows() && b.flips == 1 && b.q.size() == 1 && b.q[0] == N3PG_OPEN);
    CHECK(Post(N3PG_ACCEPT) == N3PG_BUSY && !g_shot.starts); CHECK(Copy() == N3PG_OK && b.q.size() == 1);
    Work(); CHECK(Copy() == N3PG_OK && BossShows() && (snap.flags & N3PG_F_OPEN) && snap.session == ses && v4.row_count == 24 && b.flips == 1);
    CHECK(!n3pk_lines(&g_rlPageKit, ses, g_rlPageKit.gen, 0, 0, (N3PageLine*)&v4, sizeof(N3PageLine), &v4.reserved) && v4.reserved == 0);  // the other page is closed
    CHECK(Copy() == N3PG_OK && Post(N3PG_DOWN) == N3PG_OK && b.q.back() == N3PG_DOWN); Work();
    { const uint64_t old = snap.generation; CHECK(Copy() == N3PG_OK && snap.generation != old && kRlPlay.post(ses, old, N3PG_DOWN) == N3PG_STALE_GEN); }
    { N3PageLine l[2]; uint32_t t = 0; CHECK(kRlPlay.copy_lines(ses, snap.generation, 0, 2, l, sizeof l[0], &t) == N3PG_OK && t == 77 && kRlPlay.copy_lines(ses, snap.generation - 1, 0, 2, l, sizeof l[0], &t) == N3PG_STALE_GEN); }
    // and back: the cursor is on the row that was changed
    const uint64_t bossGen = snap.generation; { RlCfg c = RlCfgGet(); c.play = kPlayFull; RlCfgSet(c); }
    CHECK(Copy() == N3PG_OK && FullShows() && (snap.flags & N3PG_F_OPEN) && Sel() == "How to play" && kRlPlay.post(ses, bossGen, N3PG_ACCEPT) == N3PG_STALE_GEN); Work(); CHECK(!b.open);
    { N3PageLine l[4]; uint32_t t = 0; CHECK(kRlPlay.copy_lines(ses, snap.generation, 0, 4, l, sizeof l[0], &t) == N3PG_OK && t == snap.row_count); }
    for (int i = 0; i < 40; ++i) { RlCfg c = RlCfgGet(); c.play ^= 1; RlCfgSet(c); if (i % 3 == 0) b.busy = !b.busy; const int r = Copy(); CHECK(r == N3PG_OK || r == N3PG_BUSY); if (r == N3PG_OK) CHECK(BossShows() || FullShows()); if (i % 2) Work(); }  // flipped fast, the worker busy now and then
    b.busy = false; { RlCfg c = RlCfgGet(); c.play = kPlayBoss; RlCfgSet(c); } Settle(); CHECK(BossShows() && b.open);
    // the boss run chosen before: no wrong page first
    Fresh(kPlayBoss); CHECK(Copy() == N3PG_OK && !(snap.flags & N3PG_F_READY)); Work(); CHECK(Copy() == N3PG_OK && (snap.flags & N3PG_F_READY) && snap.generation % 2 == 1);
    CHECK(Post(N3PG_OPEN) == N3PG_OK); Work(); CHECK(Copy() == N3PG_OK && BossShows() && !b.flips);  // no flip: its cursor goes to Start
    // its bosses are not loaded yet: the full run's page says so, and gives way when they are
    Fresh(kPlayBoss); b.there = false; b.session = 0; g_pl.boss = 0; CHECK(Copy() == N3PG_OK && (snap.flags & N3PG_F_READY)); Press(N3PG_OPEN);
    CHECK(FullShows() && snap.row_count == 3 && Sel() == "How to play" && !strncmp(snap.rows[2].text, "The boss list", 13)); b.there = true; Settle(); CHECK(BossShows());
    // a run's own page wins, and the choice comes back after it
    Fresh(kPlayBoss); Settle(); CHECK(Post(N3PG_OPEN) == N3PG_OK); Settle(); CHECK(BossShows()); g_plForce = 1; g_shot.v.state = kRlDoors; Settle(); CHECK(FullShows() && Sel() != "How to play");
    g_shot.v.state = kRlOff; g_plForce = 0; Settle(); CHECK(BossShows()); g_plForce = 2; { RlCfg c = RlCfgGet(); c.play = kPlayFull; RlCfgSet(c); } Settle(); CHECK(BossShows()); g_plForce = 0; Settle(); CHECK(FullShows());
    // Return and Fight again are on the boss run's page: while its end is on, the tab opens there
    Fresh(kPlayFull); g_plScene = true; CHECK(Copy() == N3PG_OK && Post(N3PG_OPEN) == N3PG_OK); Settle(); CHECK(BossShows() && RlCfgGet().play == kPlayBoss);
    // B at the root closes, closing and leaving always work
    Fresh(kPlayFull); CHECK(Copy() == N3PG_OK); Press(N3PG_OPEN); Press(N3PG_BACK); CHECK(!(snap.flags & N3PG_F_OPEN) && !g_pl.open);
    Fresh(kPlayBoss); Settle(); CHECK(Post(N3PG_OPEN) == N3PG_OK); Settle(); b.busy = true; CHECK(kRlPlay.post(ses, 0, N3PG_CLOSE) == N3PG_OK && kRlPlay.detach(ses) == N3PG_BUSY); b.busy = false; { RlPlFollow(); } Work(); CHECK(!b.open);
    CHECK(kRlPlay.detach(ses) == N3PG_OK && b.detached == 1 && kRlPlay.detach(ses) == N3PG_STALE_SESSION && kRlPlay.post(ses, 2, N3PG_OPEN) == N3PG_STALE_SESSION && Copy() == N3PG_STALE_SESSION); ses = 0;
    { N3PageSnapshot o{}; uint64_t s = 0; CHECK(kRlPlay.attach(9, &s) == N3PG_OK); o.size = 12; CHECK(kRlPlay.copy_snapshot(s, &o, sizeof o) == N3PG_BAD_VERSION); ses = s; }
    std::printf("how to play: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
