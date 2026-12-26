// rl_share_test.cpp - Roguelike's setup as a code (rl_share_calc.h): there and back, how long, what must be refused, codes that must stay readable for ever. The clipboard is a
// stand-in. The rows, "Use this setup" and the way back: rl_boss_page_test.cpp. Built and run by ../build.bat.
#include <windows.h>
#include <cstdio>
#include "../../common/tests/codes_fake.h"
#define BR_ID "Roguelike"
#define BR_NAME "Boss run"
#define BR_CARDS 1
#include "../rl_run_calc.h"
#include "../../common/boss_run/bossrush_calc.h"
#include "../../common/boss_run/saved_runs_calc.h"
#include "../rl_share_calc.h"
using namespace rlshare;
static int g_fail, g_checks;
#define CHECK(c) do { ++g_checks; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)
static uint32_t g_seed = 5;
static uint32_t Rnd(uint32_t n) { g_seed ^= g_seed << 13; g_seed ^= g_seed >> 17; g_seed ^= g_seed << 5; return g_seed % n; }
static const N3CodesApi& A = codesvc::kCodes;
static int K() { static const int k = A.add(&kKind); return k; }
static std::string Code(Setup s) { static char b[N3CODE_TEXT]; return A.write(K(), SetupWalk, &s, b, sizeof b) ? b : ""; }
static bool Read(const std::string& t, Setup& s, char* why = nullptr) { char w8[200]; const std::wstring w(t.begin(), t.end()); return A.read(K(), w.c_str(), SetupWalk, &s, why ? why : w8, 200) == 1; }
static bool Equal(const Setup& a, const Setup& b) {
    if (a.play != b.play || a.code != b.code || a.rhythm != b.rhythm) return false;
    if (a.play) return saved::Same(a.boss, b.boss) && !memcmp(a.boss.rule, b.boss.rule, sizeof a.boss.rule);
    return a.who == b.who && a.tier == b.tier && a.own == b.own && (a.who || (a.cls == b.cls && a.sam == b.sam && a.nin == b.nin && a.spirit == b.spirit));
}
static Setup Any() {
    Setup s; s.play = (int)Rnd(2); s.code = Rnd(3) ? (int)Rnd(rl::kCodeMax + 1) : 0; s.rhythm = (int)Rnd(2);
    if (!s.play) { s.who = (int)Rnd(2); if (!s.who) { s.cls = (int)Rnd(rl::kClasses); s.sam = (int)Rnd(rl::kStartPicks + 1); s.nin = (int)Rnd(rl::kStartPicks + 1); s.spirit = (int)Rnd(rl::kSpirits); } s.tier = (int)Rnd(4); s.own = (int)Rnd(4); return s; }
    const int n = 1 + (int)Rnd(12);
    while ((int)s.boss.ids.size() < n) { char b[8]; snprintf(b, sizeof b, "%c%04X", "RHD"[Rnd(3)], 0x1000 + Rnd(0x2000)); if (brush::IndexOf(s.boss.ids, b) < 0) s.boss.ids.push_back(b); }
    s.boss.difficulty = (int)Rnd(brush::kDiffCustom); s.boss.mods = brush::DiffMods(s.boss.difficulty); s.boss.mode = (int)Rnd(brush::kModeCount);
    for (int i = 0; i < saved::kRuleN; ++i) s.boss.rule[i] = Rnd(2) ? saved::kRules[i].usual : -1;
    return s;
}
#define GOLD_FULL "N3RL1-0DA1Ez3twkFZF1t"
#define GOLD2_FULL "N3RL2-0DHUw4Enl5bhl26"
#define GOLD_BOSS "N3RL1-0O5RrtNK4qgkwBxrxhBeoF2h2k"
int main() {
    Setup f, b, r; f.code = 7315; f.cls = 1; f.sam = 3; f.nin = 1; f.tier = 2; f.own = 3; f.rhythm = 1;
    b.play = 1; b.code = 42810; b.boss.ids = {"R1CBC", "R1CC0", "D084F"}; b.boss.difficulty = brush::kDiffDemon; b.boss.mods = brush::DiffMods(b.boss.difficulty);
    for (int i = 0; i < saved::kRuleN; ++i) b.boss.rule[i] = saved::kRules[i].usual;
    printf("full run %d characters %s\nboss run of 3 %d characters %s\n", (int)Code(f).size(), Code(f).c_str(), (int)Code(b).size(), Code(b).c_str());
    CHECK(Read(GOLD_FULL, r) && Equal(r, f) && r.old); CHECK(Read(GOLD_BOSS, r) && Equal(r, b));  // version 1: read as before, and known as such
    f.spirit = 4; printf("with spirits: %s\n", Code(f).c_str()); CHECK(Read(Code(f), r) && Equal(r, f) && !r.old && !Code(f).compare(0, 6, "N3RL3-"));
    CHECK(Read(GOLD2_FULL, r) && Equal(r, f) && r.old);  // version 2: other rooms since
    CHECK(Read("Roguelike, Shinobi, Demon: 23 rooms, 4 bosses, 18:32.00. Try the same run:\r\n" + Code(f), r) && Equal(r, f));
    size_t most[2] = {0, 0};
    for (int i = 0; i < 20000; ++i) { const Setup s = Any(); const std::string c = Code(s); CHECK(!c.empty() && Read(c, r) && Equal(r, s)); most[s.play] = c.size() > most[s.play] ? c.size() : most[s.play]; }
    printf("longest: full run %d, boss run of up to 12 bosses %d\n", (int)most[0], (int)most[1]);
    for (int bad = 0; bad < 7; ++bad) { Setup s = f; if (bad == 0) s.code = rl::kCodeMax + 1; if (bad == 1) s.cls = rl::kClasses; if (bad == 2) s.sam = rl::kStartPicks + 1; if (bad == 3) s.tier = 4; if (bad == 4) s.play = 2; if (bad == 5) s.nin = 15; if (bad == 6) s.spirit = rl::kSpirits; CHECK(Code(s).empty()); }
    // broken ones never come through as something else than a setup that is allowed
    for (int i = 0; i < 60000; ++i) {
        std::string c = Code(Any());
        if (i % 3 == 0) c.resize(Rnd((uint32_t)c.size())); else for (int k = 1 + (int)Rnd(3); k; --k) c[Rnd((uint32_t)c.size())] = (char)(1 + Rnd(126));
        if (Read(c, r)) CHECK(r.play >= 0 && r.play < 2 && r.code >= 0 && r.code <= rl::kCodeMax && r.cls >= 0 && r.cls < rl::kClasses && r.tier >= 0 && r.tier < 4 && r.sam <= rl::kStartPicks && r.nin <= rl::kStartPicks && r.spirit >= 0 && r.spirit < rl::kSpirits);
    }
    // the data itself, any bits: the walk alone keeps the limits
    codesvc::kCodes.add(&saved::kKind); char why[200];
    { saved::Run one; strcpy_s(one.name, "x"); one.ids = {"R1CBC"}; char t[N3CODE_TEXT]; CHECK(A.write(A.add(&saved::kKind), saved::Walk, &one, t, sizeof t)); CHECK(!Read(t, r, why) && strstr(why, "Boss Rush")); }
    printf(g_fail ? "rl_share_test: %d FAILED\n" : "rl_share_test: %d checks\n", g_fail ? g_fail : g_checks);
    return g_fail != 0;
}
