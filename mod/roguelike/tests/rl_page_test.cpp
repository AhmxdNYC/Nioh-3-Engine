// rl_page_test.cpp - Roguelike: the page (rl_page.h) through its provider table as the menu calls it, the records (rl_records_calc.h) and the three pictures (the choice with gear
// and doors, the HUD, the end card). With a folder name it writes the pictures there as .bmp, over a stand-in for the game behind them.
#include "rl_scenes.h"
static int checks = 0, fails = 0;
#define CHECK(c) do { ++checks; if (!(c)) { if (++fails < 40) std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

namespace roguelike {
uint64_t g_ses = 0; N3PageSnapshotV4 g_snap; std::string g_all;
void Look() {
    memset(&g_snap, 0, sizeof g_snap); N3PageSnapshot* s = (N3PageSnapshot*)&g_snap; s->size = sizeof g_snap; s->version = N3PAGES_SNAPSHOT_VERSION_TALL;
    CHECK(RlPages_copy(g_ses, s, sizeof g_snap) == N3PG_OK);
    g_all.clear(); for (uint32_t i = 0; i < g_snap.row_count; ++i) { g_all += i < N3PAGES_MAX_ROWS ? s->rows[i].text : g_snap.more_rows[i - N3PAGES_MAX_ROWS].text; g_all += '\n'; }
    CHECK(strlen(s->footer) + 1 < sizeof s->footer);  // no help text is cut
}
bool Has(const char* t) { Look(); return g_all.find(t) != std::string::npos; }
size_t At(const char* t) { Look(); return g_all.find(t); }
void Do(uint32_t a) { Look(); const N3PageSnapshot* s = (const N3PageSnapshot*)&g_snap; CHECK(RlPages_post(g_ses, s->generation, a) == N3PG_OK); }
bool Go(int id) { for (int i = 0; i < 80; ++i) { Look(); if (g_rlPageKit.sel[g_rlPageKit.depth - 1] == id) return true; Do(N3PG_DOWN); } return false; }
void Open(int scene) { SetScene(scene); Do(N3PG_OPEN); }
bool Closed() { Look(); return (((N3PageSnapshot*)&g_snap)->flags & N3PG_F_CLOSE_REQ) != 0; }

void Pages() {
    SceneData(); SetScene(0); CHECK(RlPages_attach(1, &g_ses) == N3PG_OK && !strcmp(RlPages_provider.title, "Roguelike"));
    // before a run: how to play, Start, then the choices, the rare rows last
    Open(kScNone); Look(); CHECK(g_rlPageKit.sel[0] == kRwPlay && Has("How to play\t< Full run >") && At("How to play") < At("Start a run") && At("Start a run") < At("Class\t") && At("Class\t") < At("Difficulty\t") && At("Difficulty\t") < At("Run code\t") && At("Run code\t") < At("Records\t") && At("Records\t") < At("HUD\t"));
    CHECK(Go(kRwStart)); Do(N3PG_ACCEPT); CHECK(g_shot.starts == 1 && Closed());
    Open(kScNone); CHECK(Go(kRwStart)); snprintf(g_shot.v.no, sizeof g_shot.v.no, "load your character first"); CHECK(Has("not now") && Has("Load your character first.")); Do(N3PG_ACCEPT); CHECK(!g_shot.starts && !Closed());
    Open(kScNone); CHECK(Go(kRwClass)); Do(N3PG_RIGHT); CHECK(RlCfgGet().cls == 1 && Has("< Shinobi >")); Do(N3PG_LEFT); Do(N3PG_LEFT); CHECK(RlCfgGet().cls == 2);
    Do(N3PG_ACCEPT); CHECK(Has("chosen") && g_rlPageKit.sel[1] == kRwPick + 2 && Has("Trades blows")); CHECK(Go(kRwPick)); Do(N3PG_ACCEPT); CHECK(RlCfgGet().cls == 0 && g_rlPageKit.depth == 1);
    CHECK(Go(kRwTier)); Do(N3PG_LEFT); CHECK(RlCfgGet().tier == 3 && Has("Nightmare")); Do(N3PG_ACCEPT); CHECK(RlCfgGet().tier == 0);
    CHECK(At("Difficulty\t") < At("Boss rhythm (Beta)\t[OFF]") && At("Boss rhythm (Beta)") < At("Run code") && Go(kRwRhythm)); Do(N3PG_ACCEPT); CHECK(RlCfgGet().rhythm == 1 && Has("Boss rhythm (Beta)\t[ON]")); Do(N3PG_LEFT); CHECK(!RlCfgGet().rhythm && strlen(RlpHelp(&g_rlPageKit, kPgRoot, kRwRhythm)) < 239);
    CHECK(Go(kRwCode) && !Has("Code\t< [")); Do(N3PG_ACCEPT); CHECK(RlCfgGet().code == 12345 && Has("My own")); CHECK(Go(kRwDigits)); Do(N3PG_ACCEPT); Do(N3PG_RIGHT); CHECK(RlCfgGet().code == 13345); CHECK(Go(kRwCode)); Do(N3PG_RIGHT); CHECK(!RlCfgGet().code);
    // who you play: a new character has a class, my build has none; the code says which it is
    Open(kScNone); CHECK(At("How to play") < At("Who you play") && At("Who you play") < At("Start a run") && Has("< New character >")); CHECK(Go(kRwWho)); Do(N3PG_RIGHT); CHECK(RlCfgGet().who == 1 && RlCfgCls(RlCfgGet()) == rl::kMine && Has("< My build >") && !Has("Class\t")); CHECK(Go(kRwStart)); Look();
    Open(kScAgain); CHECK(Has("again: 07315")); CHECK(Go(kRwLast)); Do(N3PG_ACCEPT); CHECK(!RlCfgGet().who && RlCfgGet().code == 7315); g_shot.v.end.cls = rl::kMine; CHECK(Has("again: M07315")); CHECK(Go(kRwLast)); Do(N3PG_ACCEPT); CHECK(RlCfgGet().who == 1 && Has("Code M") && !Has("last run's code")); RlCfgSet(RlCfg{});
    Open(kScAgain); CHECK(Has("Last run: 23 rooms, 4 bosses, 18:32")); CHECK(Go(kRwLast)); Do(N3PG_ACCEPT); CHECK(RlCfgGet().code == 7315 && !Has("last run's code"));
    CHECK(Go(kRwRecords)); Do(N3PG_ACCEPT); CHECK(Has("Best runs") && At("Best runs") < At("With help from Training") && Has("Warrior, Default\t31 rooms in")); Do(N3PG_BACK);
    CHECK(Go(kRwHud)); Do(N3PG_ACCEPT); Do(N3PG_ACCEPT); CHECK(!RlCfgGet().hud && Has("[OFF]")); CHECK(Go(kRwHudX)); Do(N3PG_LEFT); CHECK(RlCfgGet().x == 980); CHECK(Go(kRwHudSize)); Do(N3PG_RIGHT); CHECK(RlCfgGet().scale == 115);
    CHECK(Go(kRwHudBack)); Do(N3PG_ACCEPT); CHECK(RlCfgGet().x == 990 && RlCfgGet().scale == 100); Do(N3PG_BACK); CHECK(g_rlPageKit.depth == 1);
    CHECK(At("HUD\t") < At("Load the next room early\t[ON]") && Go(kRwEarly)); Do(N3PG_ACCEPT); CHECK(!RlCfgGet().early && Has("early\t[OFF]")); Do(N3PG_RIGHT); CHECK(RlCfgGet().early == 1 && strlen(RlpHelp(&g_rlPageKit, kPgRoot, kRwEarly)) < 239);
    // the last run still leaves: the next one can be asked for, and taken back
    Open(kScLeaving); g_shot.v.again = false; CHECK(Has("Start a new run")); Do(N3PG_ACCEPT); CHECK(g_shot.agains == 1 && Has("The next run is coming")); Do(N3PG_ACCEPT); CHECK(!g_shot.v.again && !g_shot.starts);
    // a run: the choice first
    Open(kScDoors); Look(); CHECK(g_rlPageKit.sel[0] == kRwTake && At("Choose a door") < At("Your build") && At("Your build") < At("End the run") && At("End the run") < At("Records") && !Has("Start a run"));
    for (int i = 0; i < 3; ++i) CHECK(Has(g_shot.v.face[i].name));
    CHECK(Go(kRwTake + 1)); Do(N3PG_ACCEPT); CHECK(g_shot.took3 == 1 && Closed());
    Open(kScGear); CHECK(Has("Take: ") && Has("Keep: ")); Do(N3PG_ACCEPT); CHECK(g_shot.took3 == 0 && !Closed());
    Open(kScTwo); CHECK(Has("You already carry two") && Has("Swap out the ") && Has("Leave it") && !Has("Take: ") && !Has("Keep: ")); CHECK(Go(kRwTake + 1)); Do(N3PG_ACCEPT); CHECK(g_shot.took3 == 1);
    for (int i = 0; i < 3; ++i) { const char* h = RlpHelp(&g_rlPageKit, kPgRoot, kRwTake + i); CHECK(strstr(h, i < 2 ? "A: it goes, the find takes its place." : "A: keep yours.") && strlen(h) < 239); }
    CHECK(Go(kRwBuild)); Do(N3PG_ACCEPT); CHECK(Has("Second weapon, level 28") && strstr(RlpHelp(&g_rlPageKit, kPgBuild, kRwSecond), rl::WeaponName(g_shot.r.second[0].weapon)));
    Open(kScSecond); CHECK(Has("Take or keep") && Has("Take: ") && Has("Leave it") && Has("Second weapon") && strstr(RlpHelp(&g_rlPageKit, kPgRoot, kRwTake), "you lose nothing"));
    Open(kScPick); CHECK(Has("Choose a weapon") && Has(g_shot.v.face[2].name));
    Open(kScHold); CHECK(!Has("Your build") && Has("End the run") && Has("The game saves"));
    Open(kScFight); CHECK(Has("3 left")); CHECK(Go(kRwEnd)); Do(N3PG_ACCEPT); CHECK(Has("End the run?") && g_rlPageKit.sel[1] == kRwStay); Do(N3PG_ACCEPT); CHECK(!g_shot.leaves && g_rlPageKit.depth == 1);
    Do(N3PG_ACCEPT); CHECK(Go(kRwReally)); Do(N3PG_ACCEPT); CHECK(g_shot.leaves == 1 && Closed());
    // the doors of many runs: the whole help of each is there
    for (int code = 1; code <= 300; ++code) {
        Open(kScDoors); g_shot.r = Played(code * 31, code % 3, code % 40, false); Faces();
        for (int i = 0; i < 3; ++i) { const char* h = RlpHelp(&g_rlPageKit, kPgRoot, kRwTake + i); const bool fits = strlen(h) < 239; CHECK(fits); if (!fits) printf("  %d: %s\n", (int)strlen(h), h); }
    }
    // the build of many runs: every thing the player has is a row with a help text, and nothing is cut
    for (int code = 1; code <= 60; ++code) for (int cls = 0; cls < rl::kClasses; ++cls) {
        Open(kScFight); g_shot.r = Played(code * 97, cls, code % 40, false); CHECK(Go(kRwBuild)); Do(N3PG_ACCEPT);
        N3PkSink s; static N3PkLine line[N3PK_MAXROWS]; s.line = line; s.n = 0; s.cap = N3PK_MAXROWS; RlpBuild(&s); int things = 0, have = 0;
        for (int i = 0; i < s.n; ++i) { CHECK(strlen(line[i].text) < 100); if (line[i].id < 0) continue; const char* h = RlpHelp(&g_rlPageKit, kPgBuild, line[i].id); CHECK(h[0] && strlen(h) < 240); things += line[i].id < kRwGear; }
        for (int d = 0; d < rl::kDefs; ++d) have += g_shot.r.rank[d] > 0;
        CHECK(things == have && things > 0);
    }
}
void MyBuildPage() {
    n3run::PickOwn w; w.known = 1; w.weapons = 0x0202; w.arts = w.ninjutsu = w.talismans = w.cores = 3; int stat[rl::kStats]; for (int& s : stat) s = 45;
    for (int code = 1; code <= 60; ++code) {
        Open(kScFight); rl::Run r; rl::Orders o; CHECK(rl::RunStartOwn(r, code * 97, w, 120, stat, rl::kLevelCap)); for (int i = 0; i < code; ++i) { rl::RunEnter(r, i % 3); rl::RunClear(r, o); rl::RunGear(r, false, o); }
        g_shot.r = r; g_shot.v.cls = rl::kMine; g_shot.v.state = kRlDoors; g_shot.v.choice = 3; Faces();
        for (int i = 0; i < 3; ++i) { const char* h = RlpHelp(&g_rlPageKit, kPgRoot, kRwTake + i); CHECK(h[0] && strlen(h) < 239); if (strlen(h) >= 239) printf("  %d: %s\n", (int)strlen(h), h); }
        CHECK(Go(kRwBuild)); Do(N3PG_ACCEPT); CHECK(!Has("Weapons") && !Has("Armour") && !Has("Class"));
        N3PkSink s; static N3PkLine line[N3PK_MAXROWS]; s.line = line; s.n = 0; s.cap = N3PK_MAXROWS; RlpBuild(&s); int things = 0, have = 0;
        for (int i = 0; i < s.n; ++i) { if (line[i].id < 0) continue; const char* h = RlpHelp(&g_rlPageKit, kPgBuild, line[i].id); CHECK(h[0] && strlen(h) < 240); if (strlen(h) >= 240) printf("  %s\n", h); things += line[i].id < kRwGear; }
        for (int d = 0; d < rl::kDefs; ++d) have += r.rank[d] > 0; CHECK(things == have);
    }
}
void RecordRules() {
    rl::Records t; rl::Record a; a.cls = 1; a.tier = 2; a.rooms = 5; a.bosses = 1; a.ms = 100000; a.code = 7; snprintf(a.date, sizeof a.date, "2026-12-25");
    CHECK(!t.Count() && rl::RecordRun(t, a) && t.Count() == 1);
    rl::Record b = a; b.ms = 90000; CHECK(rl::RecordRun(t, b)); b.ms = 95000; CHECK(!rl::RecordRun(t, b)); b.rooms = 6; b.ms = 900000; CHECK(rl::RecordRun(t, b));
    b.rooms = 90; b.assisted = 1; CHECK(rl::RecordRun(t, b)); const rl::Record& r = t.r[rl::RecordAt(1, 2, false, false)]; CHECK(r.rooms == 6 && r.runs == 4 && t.Count() == 2);
    b = a; b.cls = 0; b.rooms = 0; CHECK(!rl::RecordRun(t, b) && t.r[rl::RecordAt(0, 2, false, false)].runs == 1); b.cls = 9; CHECK(!rl::RecordRun(t, b));
    rl::Records u; char line[256]; for (const rl::Record& x : t.r) if (x.runs) { rl::RecordLine(x, line, sizeof line); rl::Record y; CHECK(rl::RecordParse(line, &y) && rl::RecordPut(u, y)); }
    for (int i = 0; i < rl::kRecords; ++i) CHECK(u.r[i].rooms == t.r[i].rooms && u.r[i].ms == t.r[i].ms && u.r[i].runs == t.r[i].runs && !strcmp(u.r[i].date, t.r[i].date));
    for (const char* bad : {"", "# x", "L1", "L2\t0\t0\t0\t1\t0\t1\t1\t1\td", "L1\t4\t0\t0\t1\t0\t1\t1\t1\td", "L1\t0\t4\t0\t1\t0\t1\t1\t1\td", "L1\t0\t0\t2\t1\t0\t1\t1\t1\td", "L1\t0\t0\t0\t-1\t0\t1\t1\t1\td", "L1\t0\t0\t0\t1x\t0\t1\t1\t1\td", "L1\t0\t0\t0\t1\t0\t1\t100000\t1\td", "L1\t0\t0\t0\t1\t0\t1\t1\t0\td"})
        { rl::Record y; CHECK(!rl::RecordParse(bad, &y)); }
    rl::Record y; CHECK(rl::RecordParse("L1\t0\t0\t0\t1\t0\t1\t1\t1\td\tlater field\n", &y) && y.rooms == 1 && y.rhythm); CHECK(rl::RecordParse("L1\t0\t0\t0\t1\t0\t1\t1\t1\td\n", &y) && y.rhythm); CHECK(rl::RecordParse("L1\t0\t0\t0\t1\t0\t1\t1\t1\td\t0\n", &y) && !y.rhythm);  // an old one had the rhythm
    b = a; b.rhythm = 1; b.rooms = 50; CHECK(rl::RecordRun(t, b) && t.r[rl::RecordAt(1, 2, false, true)].rooms == 50 && t.r[rl::RecordAt(1, 2, false, false)].rooms == 6);
}
void Bmp(const char* dir, const char* name, const std::vector<uint32_t>& a, int w, int h) {
    if (!dir) return;
    std::vector<uint32_t> o(a);
    for (int i = 0; i < w * h; ++i) { const uint32_t p = a[(size_t)i]; const unsigned al = 255 - (p >> 24); const auto c = [&](int s, unsigned bg) { return ((p >> s & 255) + bg * al / 255) << s; }; o[(size_t)i] = c(0, 74) | c(8, 78) | c(16, 70); }
    BITMAPFILEHEADER f{}; BITMAPINFOHEADER b{}; b.biSize = sizeof b; b.biWidth = w; b.biHeight = -h; b.biPlanes = 1; b.biBitCount = 32;
    f.bfType = 0x4D42; f.bfOffBits = sizeof f + sizeof b; f.bfSize = f.bfOffBits + (DWORD)(o.size() * 4);
    const std::string to = std::string(dir) + "/" + name + ".bmp";
    if (FILE* fp = nullptr; !fopen_s(&fp, to.c_str(), "wb")) { std::fwrite(&f, sizeof f, 1, fp); std::fwrite(&b, sizeof b, 1, fp); std::fwrite(o.data(), 4, o.size(), fp); std::fclose(fp); } else CHECK(!"the picture can be written");
}
template <class Pic, class Paint> std::vector<uint32_t> Painted(const Pic& p, int wide, int tall, int H, Paint paint, bool back = true) {
    const int w = PkPx(wide, H), h = PkPx(tall, H); std::vector<uint32_t> a((size_t)w * h);
    CHECK(paint(a.data(), w, h, H, p));
    size_t bad = 0; for (uint32_t q : a) { const unsigned al = q >> 24; bad += (back && !al) || (q & 255) > al || (q >> 8 & 255) > al || (q >> 16 & 255) > al; }
    CHECK(!bad);  // its back is everywhere; premultiplied
    return a;
}
bool Fits(HDC dc, const char* s, int w) { wchar_t t[200]; MultiByteToWideChar(CP_UTF8, 0, s, -1, t, 200); SIZE z; GetTextExtentPoint32W(dc, t, (int)wcslen(t), &z); return z.cx <= w; }
void Pictures(const char* dir) {
    const auto choice = [](int sel) {  // as RlChoose
        PkView v; memset((void*)&v, 0, sizeof v); const Shot& s = g_shot; const int is = s.v.state;
        v.sel = sel; v.places = is == kRlPick ? 8 : is == kRlGear ? s.v.choice : 3; snprintf(v.next, sizeof v.next, "%s", is == kRlPick ? rl::ClassAt(s.v.cls).name : s.next); snprintf(v.foot, sizeof v.foot, "Run code 42810"); snprintf(v.take, sizeof v.take, "A / Enter");
        snprintf(v.head, sizeof v.head, "%s", is == kRlPick ? "Your Samurai weapon" : is == kRlGear ? rl::GearHead(s.r) : "Choose a door");
        for (int i = 0; i < v.places; ++i) PkSet(v, i, s.v.face[i]);
        if (is == kRlPick) snprintf(v.list, sizeof v.list, "%s: %s", rl::ClassAt(s.v.cls).passive, rl::ClassAt(s.v.cls).text); else if (is == kRlGear) snprintf(v.list, sizeof v.list, "%s", s.list[0] ? s.list : "You got: Shuriken 2"); else rl::DoorLine(s.r, sel, s.v.combos, v.list, sizeof v.list);
        return v;
    };
    const auto fits = [](const PkView& v) { for (int H : {720, 1080, 2160}) { int cut = -1; CHECK(PkPaint(nullptr, PkPx(kPkW, H), PkPx(kPkH, H), H, v, &cut)); CHECK(!cut); if (cut) for (int i = 0; i < v.places; ++i) printf("  %d cut: %s | %s | %s\n", cut, v.face[i].name, v.face[i].text, v.face[i].foot); } };
    const auto pick = [&](const char* name, const PkView& v) { fits(v); for (int H : {720, 1080, 2160}) { const auto a = Painted(v, kPkW, kPkH, H, [](uint32_t* px, int w, int h, int l, const PkView& u) { return PkPaint(px, w, h, l, u); }, false); if (H == 1080) Bmp(dir, name, a, kPkW, kPkH); } };
    SetScene(kScPick); pick("choice-1-weapon", choice(0)); pick("choice-1-weapon-right", choice(6));
    SetScene(kScDoors); pick("choice-2-doors", choice(1));
    SetScene(kScGear); pick("choice-3-take", choice(0)); pick("choice-4-keep", choice(1));
    SetScene(kScTwo); pick("choice-5-two", choice(0)); SetScene(kScSecond); pick("choice-6-second", choice(0)); SetScene(kScGear);
    { PkView v = choice(0); snprintf(v.face[0].name, sizeof v.face[0].name, "Apprentice's Hoko & Shield"); v.face[0].icon = n3run::kIcNinjaHoko; pick("choice-3-long-name", v); }
    RlHudPic p{}; snprintf(p.room, sizeof p.room, "Room 13"); snprintf(p.time, sizeof p.time, "12:14"); snprintf(p.title, sizeof p.title, "Elite: Yamanba"); snprintf(p.left, sizeof p.left, "3 left      Loop 3      2 bosses down");
    const char* cards[] = {"Living Pulse x2", "Blood Arts", "Snowball: +20%", "Glass Cannon"}; for (const char* c : cards) snprintf(p.line[p.n++], sizeof p.line[0], "%s", c);
    for (int H : {540, 720, 1080, 2160}) { const auto a = Painted(p, kRlHudW, RlHudTall(p), H, RlPaintHud); if (H == 1080) Bmp(dir, "hud", a, kRlHudW, RlHudTall(p)); }
    {   // after a death, as RlEndView
        PkView v; memset((void*)&v, 0, sizeof v); v.places = 2; v.face[0].icon = n3run::kIcDice; v.face[1].icon = n3run::kIcGate; v.face[1].kind = n3run::kPkPlain;
        snprintf(v.head, sizeof v.head, "You died"); snprintf(v.next, sizeof v.next, "31 rooms, 6 bosses, 29:44.3. New best!"); snprintf(v.take, sizeof v.take, "A / Enter"); snprintf(v.score, sizeof v.score, "Warrior, Default"); snprintf(v.foot, sizeof v.foot, "Run code 42810");
        snprintf(v.face[0].name, sizeof v.face[0].name, "New run"); snprintf(v.face[0].text, sizeof v.face[0].text, "Starts by itself when you have loaded your character again."); snprintf(v.face[0].tag, sizeof v.face[0].tag, "New");
        snprintf(v.face[1].name, sizeof v.face[1].name, "Back to my character"); snprintf(v.face[1].text, sizeof v.face[1].text, "Your own gear and level, as before."); snprintf(v.face[1].tag, sizeof v.face[1].tag, "Leave");
        pick("end-card", v);
    }
    // every find and every door fits its row
    PkView v; memset((void*)&v, 0, sizeof v); snprintf(v.head, sizeof v.head, "Take or keep");
    for (int code = 1; code <= 400; ++code) {
        const rl::Combos cb = TestCombos(1 + code % 3); const rl::Run r = Played(code, code % 3, code % 30, true); v.places = rl::GearRows(r); for (int i = 0; i < v.places; ++i) PkSet(v, i, rl::GearFace(r, i, cb)); rl::GearLine(r, cb, "You got: Shuriken 2", v.list, sizeof v.list); fits(v);
        const rl::Run q = Played(code, code % 3, code % 30, false); v.places = 3; for (int i = 0; i < 3; ++i) { PkSet(v, i, rl::DoorFace(q, i, cb)); rl::DoorLine(q, i, cb, v.list, sizeof v.list); } fits(v);
    }
    for (int c = 0; c < rl::kClasses; ++c) for (int s = 0; s < 2; ++s) { v.places = 8; for (int show = 1; show <= 3; ++show) { const rl::Combos k = TestCombos(show); for (int i = 0; i < 8; ++i) PkSet(v, i, rl::WeaponFace(c, s, i, k)); fits(v); } }
}
}  // namespace roguelike
int main(int argc, char** argv) {
    roguelike::Pages(); roguelike::MyBuildPage(); roguelike::RecordRules(); roguelike::Pictures(argc > 1 ? argv[1] : nullptr);
    std::printf("rl_page: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
