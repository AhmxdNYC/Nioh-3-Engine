// saved_runs_test.cpp - a run of bosses as a code and in the file of saved runs (saved_runs_calc.h): there and back, how long, what must be refused, a code that must stay
// readable for ever, names, lines nobody can read. The clipboard is a stand-in. Built and run by ../build.bat.
#include <windows.h>
#include "../bossrush_ident.h"
#include "../../common/boss_run/saved_runs_calc.h"
#include "../../common/tests/codes_fake.h"
using namespace saved;
static int g_fail, g_checks;
#define CHECK(c) do { ++g_checks; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)
static uint32_t g_seed = 11;
static uint32_t Rnd(uint32_t n) { g_seed ^= g_seed << 13; g_seed ^= g_seed >> 17; g_seed ^= g_seed << 5; return g_seed % n; }
static const N3CodesApi& A = codesvc::kCodes;
static int K() { static const int k = A.add(&kKind); return k; }
static std::string Code(Run r) { static char b[N3CODE_TEXT]; return A.write(K(), Walk, &r, b, sizeof b) ? b : ""; }
static bool Read(const std::string& s, Run& r) { char why[200]; const std::wstring w(s.begin(), s.end()); return A.read(K(), w.c_str(), Walk, &r, why, sizeof why) == 1; }
static bool Equal(const Run& a, const Run& b) { return Same(a, b) && !strcmp(a.name, b.name) && !memcmp(a.rule, b.rule, sizeof a.rule); }
static Run Sample() {
    Run r;
    strcpy_s(r.name, "Moonlight three"); r.ids = {"R1CBC", "R1CC0", "D084F"}; r.difficulty = brush::kDiffDemon; r.mods = brush::DiffMods(r.difficulty); r.mode = brush::kModeFast; r.arena = "R1CBC";
    const int v[kRuleN] = {1, 0, 1000, 0, 6000, 150, 1}; memcpy(r.rule, v, sizeof v);
    return r;
}
#define GOLDEN "N3BR1-0eBiGWCz8G6ib5si7wOBuY0v3MDaACddXUkIgVmne4"
static Run Any(int n) {
    Run r;
    snprintf(r.name, sizeof r.name, "Run %u", Rnd(1000));
    while ((int)r.ids.size() < n) { char b[8]; snprintf(b, sizeof b, "%c%04X", "RHD"[Rnd(3)], 0x1000 + Rnd(0x2000)); if (brush::IndexOf(r.ids, b) < 0) r.ids.push_back(b); }
    r.difficulty = (int)Rnd(brush::kDiffCount); r.mode = (int)Rnd(brush::kModeCount); r.arena = Rnd(3) ? Rnd(2) ? "" : brush::kArenaFirstBoss : r.ids[0];
    r.mods = brush::DiffMods(r.difficulty);
    if (r.difficulty == brush::kDiffCustom) for (int f = 0; f < brush::kModCount; ++f) { const brush::ModSpec& m = brush::ModInfo(f); r.mods.v[f] = m.lo + (int)Rnd((uint32_t)((m.hi - m.lo) / m.step + 1)) * m.step; }
    for (int i = 0; i < kRuleN; ++i) { const RuleSpec& q = kRules[i]; r.rule[i] = Rnd(5) ? q.lo + (int)Rnd((uint32_t)((q.hi - q.lo) / q.step + 1)) * q.step : -1; }
    return r;
}
int main() {
    Run r;
    const Run s = Sample();
    const std::string c = Code(s);
    printf("three bosses: %d characters\n%s\n", (int)c.size(), c.c_str());
    CHECK(Read(c, r) && Equal(s, r));
    CHECK(c == GOLDEN);  // another code for the same run = codes that are out there cannot be read any more
    r = Run(); CHECK(Read(GOLDEN, r) && Equal(s, r));
    {   // a Custom code from before the numbers of 27 December: it is still read as it was written, and written the same
        #define GOLDEN_CUSTOM "N3BR1-1l49EApwxjjz35si7wOBuY0v3MDaACddiN356lhYanv4IyC0Rrq7br9KhLkYnXD7NfuTIwPsXXTMgZe1zuUopRGoWv2rFi3wIrFJc5Jux5q47oT"
        const int v[brush::kModCount] = {85, 50, 60, 145, 45, 80, 100, 171, 9, 40, 100, 205, 0, 2, 40, 100, 100, 2000, 150, 100, 120, 100, 100, 0, 0};
        r = Run(); CHECK(Read(GOLDEN_CUSTOM, r) && r.difficulty == brush::kDiffCustom && !memcmp(r.mods.v, v, sizeof v) && Code(r) == GOLDEN_CUSTOM);
    }
    for (int n : {1, 3, 5, 10, 20, 40, brush::kMaxEntries}) {
        size_t sum = 0, most = 0;
        for (int i = 0; i < 40; ++i) { const Run q = Any(n); const std::string k = Code(q); CHECK(!k.empty() && Read(k, r) && Equal(q, r)); sum += k.size(); if (k.size() > most) most = k.size(); }
        printf("%2d bosses: %3d characters on average, %3d at most\n", n, (int)(sum / 40), (int)most);
        CHECK(most < N3CODE_MESSAGE);
    }
    { Run q = s; q.ids.push_back("XNinjaYoki"); q.arena = "E03"; CHECK(Read(Code(q), r) && Equal(q, r)); }  // an id of another form
    // what the menu cannot have made
    { Run q = s; q.ids.clear(); CHECK(Code(q).empty()); q = s; q.ids.push_back("R1CBC"); CHECK(Code(q).empty()); q = s; q.ids[0] = "a b"; CHECK(Code(q).empty()); q.ids[0] = "..\\x"; CHECK(Code(q).empty()); q = s; q.arena = "a|b"; CHECK(Code(q).empty());
      q = s; q.mode = 7; CHECK(Code(q).empty()); q = s; q.difficulty = 6; CHECK(Code(q).empty()); q = s; q.rule[5] = 1001; CHECK(!Read(Code(q), r)); q = s; q.rule[0] = 2; CHECK(!Read(Code(q), r)); q = s; q.rule[2] = 100; CHECK(!Read(Code(q), r));
      q = Any(5); q.difficulty = brush::kDiffCustom; q.mods.v[brush::kMDmgPct] = 60000; CHECK(Read(Code(q), r) && r.mods.v[brush::kMDmgPct] == brush::ModInfo(brush::kMDmgPct).hi);  // a value past its end: the most the page has
      q = s; for (int i = 0; i < 100; ++i) { char b[8]; snprintf(b, sizeof b, "H%04X", i); q.ids.push_back(b); } CHECK(Code(q).empty()); }
    // noise with a right checksum: only runs the list could hold come out
    int good = 0;
    for (int i = 0; i < 20000; ++i) {
        static uint8_t d[CC_DATA + 8];
        static char b[N3CODE_TEXT];
        const int len = 5 + (int)Rnd(i % 9 ? 60 : 400);
        for (int j = 4; j < len; ++j) d[j] = (uint8_t)Rnd(256);
        if (i & 1) { const std::string k = Code(Any(1 + (int)Rnd(6))); const int m = CcBytes(k.c_str() + 8, (int)k.size() - 8, d, sizeof d); CHECK(m > 5); d[4 + Rnd((uint32_t)m - 4)] ^= (uint8_t)(1 << Rnd(8)); const uint32_t crc = CcCrc(d + 4, m - 4); for (int j = 0; j < 4; ++j) d[j] = (uint8_t)(crc >> (8 * j)); CcMake(CcKindAt(&codesvc::g_book, K()), 1, d, m, b, sizeof b); }
        else { const uint32_t crc = CcCrc(d + 4, len - 4); for (int j = 0; j < 4; ++j) d[j] = (uint8_t)(crc >> (8 * j)); CcMake(CcKindAt(&codesvc::g_book, K()), 1, d, len, b, sizeof b); }
        if (!Read(b, r)) continue;
        ++good;
        CHECK(!r.ids.empty() && (int)r.ids.size() <= brush::kMaxEntries && r.difficulty >= 0 && r.difficulty < brush::kDiffCount && r.mode >= 0 && r.mode < brush::kModeCount && strlen(r.name) < kName);
        for (const std::string& id : r.ids) CHECK(brush::ValidId(id));
        for (int f = 0; f < brush::kModCount; ++f) CHECK(r.mods.v[f] >= brush::ModInfo(f).lo && r.mods.v[f] <= brush::ModInfo(f).hi);
        for (int j = 0; j < kRuleN; ++j) CHECK(r.rule[j] == -1 || (r.rule[j] >= kRules[j].lo && r.rule[j] <= kRules[j].hi));
        Run two; CHECK(Read(Code(r), two) && Equal(r, two));
    }
    CHECK(good > 100);
    // the file
    Book b;
    CHECK(FreeName(b, "") == "My run" && FreeName(b, "Story  ") == "Story");
    auto put = [&](const Run& x) { Line l; l.run = x; l.ok = true; l.text = Code(x); b.l.push_back(l); };
    put(s); CHECK(FreeName(b, "moonlight THREE") == "moonlight THREE (2)" && FreeName(b, std::string(40, 'x')) == std::string(24, 'x'));
    { Run q = s; strcpy_s(q.name, "xxxxxxxxxxxxxxxxxxxxxxxx"); put(q); CHECK(FreeName(b, std::string(40, 'x')) == std::string(20, 'x') + " (2)"); }
    CHECK(Find(b, s) == 0 && Find(b, Any(4)) == -1);
    { Run q = s; q.rule[5] = -1; strcpy_s(q.name, "other"); CHECK(Find(b, q) == 0); q.rule[5] = 100; CHECK(Find(b, q) == -1); }  // not known is not another
    const std::string text = "# old\r\n" + FileText(b) + "N3BR9-0000 of a newer version\nnonsense\n\n";
    Book t;
    const auto read = [](const std::string& k, Run& x) { return Read(k, x); };
    FileParse(text, t, read);
    CHECK(Count(t) == 2 && t.l.size() == 4 && Equal(At(t, 0)->run, s) && !At(t, 2) && t.l[2].text == "N3BR9-0000 of a newer version" && !HasName(t, "nonsense"));
    Book u; FileParse(FileText(t), u, read); CHECK(FileText(u) == FileText(t));                       // what cannot be read stays
    { Book many; std::string x; for (int i = 0; i < kMax + 5; ++i) x += c + "\n"; FileParse(x, many, read); CHECK(Count(many) == kMax && (int)many.l.size() == kMax + 5); }
    printf("saved_runs_test: %d checks, %d failed (noise: %d were runs)\n", g_checks, g_fail, good);
    return g_fail != 0;
}
