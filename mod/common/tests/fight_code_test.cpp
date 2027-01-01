// fight_code_test.cpp - copy and paste the Fight options (common/fight_code.h) on the shared page, with the Menu tool's real codes, a stand-in clipboard and Bosses tool: there and
// back, the golden code, what the page shows, use, undo, what is skipped, untrusted codes. No game, never the real clipboard. Built and run by mod/Nioh3Training/build.bat.
#include "codes_fake.h"
#include <string>
#include <vector>
static ULONGLONG g_clock = 100000;
#define FO_NOW() g_clock
#include "../fight_options.h"
using namespace fightopt;
static int g_n, g_bad;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static int g_v[64], g_sets, g_refuse = -1;
static uint64_t g_ready = ~(uint64_t)0;
static int TRule(int r) { return r < N3_BR_OWN || (g_ready & N3_BR_BIT(r)) ? g_v[r] : -1; }
static int TSet(int r, int v, int) { ++g_sets; if (r == g_refuse) return -1; return g_v[r] = v; }
static uint64_t TReady() { return g_ready; }
static void THost(const N3BossRulesHost*, uint64_t) {}
static int TCarry(const int*, int) { return 0; }
static void TFix(const char*, int) {}
static const char* const kGolden = "N3FO1-0OK0aN44PKkBQ6Px7TecyKOg3K";  // out there: must be read for ever
static const char* const kGolden15 = "N3FO1-0O2LPcqXuKePn67S3IesG0Fy25";  // the same with "Normal death in boss fights" (15 rules)
static std::vector<int> RowsOf(const Set& s) { std::vector<int> v; Rows(s, [&](int i) { v.push_back(i); }); return v; }
static bool In(const std::vector<int>& v, int item) { for (int i : v) if (i == item) return true; return false; }
static std::string TextOf(const Set& s, int item, bool* dim) { char b[200] = ""; Text(s, item, ">", b, sizeof b, dim); return b; }
static std::string Clip() { std::string s; for (const wchar_t* p = fakeclip::Code(); *p; ++p) s += (char)*p; return s; }
static void Put(const std::string& s) { fakeclip::Put(s.c_str()); }
static std::string CodeOf(code::Values x) { char b[600] = ""; return codesvc::kCodes.write(code::g.codes.kind, code::Walk, &x, b, sizeof b) > 0 ? b : ""; }
static bool ReadBack(const std::string& s, code::Values* x) { std::wstring w(s.begin(), s.end()); char why[200]; return codesvc::kCodes.read(code::g.codes.kind, w.c_str(), code::Walk, x, why, sizeof why) != 0; }
static std::string g_kept; static bool g_noFile;
static int TBefore(char* out, int cap) { if (out && cap > 0) snprintf(out, (size_t)cap, "%s", g_kept.c_str()); return (int)g_kept.size(); }
static int TBeforeSet(const char* s) { if (g_noFile) return 0; g_kept = s ? s : ""; return 1; }
static void Defaults() { for (const Row& r : kRows) g_v[r.rule] = r.def; }

int main() {
    N3BossesApi t{};
    t.hdr.size = sizeof t; t.hdr.version = N3_BOSSES_VERSION;
    t.rule = TRule; t.rule_set = TSet; t.rules_ready = TReady; t.rules_host = THost; t.rules_carry = TCarry; t.rules_fix = TFix; t.rules_before = TBefore; t.rules_before_set = TBeforeSet;
    code::g.asked = true;
    const Set rush{&t, -1, nullptr, true, false}, practice{&t, -1, nullptr, false, true};
    char msg[240]; bool dim;
    Defaults();
    CHECK(!In(RowsOf(rush), code::kCopy));   // no Menu tool: no such rows
    code::g.codes.api = &codesvc::kCodes; code::g.codes.kind = codesvc::kCodes.add(&code::kKind);
    CHECK(code::g.codes.kind > 0);
    { const Set none{nullptr, -1, nullptr, true, false}; CHECK(!In(RowsOf(none), code::kCopy)); }
    t.hdr.size = (uint32_t)offsetof(N3BossesApi, rules_before); CHECK(!In(RowsOf(rush), code::kCopy) && In(RowsOf(rush), kItem + N3_BR_LOOT)); t.hdr.size = sizeof t;  // an older Bosses tool: no way back, so no codes
    auto v = RowsOf(rush);
    CHECK(v.size() > 4 && v[v.size() - 2] == code::kCopy && v.back() == code::kPaste);  // the last ones, no Undo yet

    // the lengths, and every value there and back
    Change(rush, code::kCopy, 0, msg, sizeof msg);
    CHECK(!wcsncmp(fakeclip::g_clip, L"Nioh 3 Fight options\r\nTo use it, copy this whole message, then in the game's mod menu open Fight options in Boss Practice or Boss Rush and choose Paste.\r\n\r\nN3FO1-", 150)); printf("%ls\n", fakeclip::g_clip);
    const std::string usual = Clip(); CHECK(!strncmp(usual.c_str(), "N3FO1-", 6) && usual.size() < 40);
    printf("usual: %s (%d characters)\n%s\n", usual.c_str(), (int)usual.size(), msg);
    g_v[N3_BR_FINAL_BLOW] = 0; g_v[N3_BR_LOOT] = 1; g_v[N3_BR_INF_HEALTH] = 2; g_v[N3_BR_DAMAGE] = 150; g_v[N3_BR_BOSS_DAMAGE] = 75; g_v[N3_BR_BOSS_SPEED] = 120; g_v[N3_BR_NUMBERS] = 1;
    Change(practice, code::kCopy, 0, msg, sizeof msg);
    const std::string some = Clip(); printf("seven changed: %s (%d characters)\n", some.c_str(), (int)some.size());
    { code::Values x; CHECK(ReadBack(some, &x)); for (int i = 0; i < code::kN; ++i) CHECK(x.v[i] == g_v[code::kSpec[i].rule]); }
    { code::Values x; CHECK(ReadBack(kGolden, &x)); for (int i = 0; i < 14; ++i) CHECK(x.v[i] == g_v[code::kSpec[i].rule]);  // from 14 rules
      for (int i = 14; i < code::kN; ++i) CHECK(x.v[i] == -1); }
    CHECK(some == kGolden15);
    { code::Values lo, hi, x; for (int i = 0; i < code::kN; ++i) { lo.v[i] = code::kSpec[i].lo; hi.v[i] = code::kSpec[i].hi; }
      CHECK(ReadBack(CodeOf(lo), &x) && !memcmp(&x, &lo, sizeof x)); CHECK(ReadBack(CodeOf(hi), &x) && !memcmp(&x, &hi, sizeof x)); printf("all at their highest: %d characters\n", (int)CodeOf(hi).size());
      for (int i = 0; i < code::kN; ++i) { code::Values q = lo; q.v[i] = -1; CHECK(ReadBack(CodeOf(q), &x) && x.v[i] == -1);
          for (const int off : {code::kSpec[i].hi + code::kSpec[i].step, code::kSpec[i].lo - code::kSpec[i].step}) { if (off < 0) continue; q = lo; q.v[i] = off; CHECK(!ReadBack(CodeOf(q), &x)); } } }  // outside: refused

    // paste: what changes, nothing is set yet
    Defaults(); g_sets = 0; Put("look: `" + some + "` have fun");
    Change(rush, code::kPaste, 0, msg, sizeof msg);
    CHECK(!msg[0] && CursorWish() == 0 && CursorWish() == -1 && !g_sets);
    v = RowsOf(rush);
    CHECK(v.size() == 9 && v[0] == code::kUse && v[1] == code::kCancel && !In(v, code::kCopy) && !In(v, kItem + N3_BR_LOOT));  // six change, the speed is Practice's
    int skip = 0, change = 0;
    for (const int i : v) {
        const std::string s = TextOf(rush, i, &dim); const char* h = Help(i); printf("  [%s] %s\n", Group(rush, i), s.c_str());
        CHECK(!s.empty() && s.size() < 100 && h && strlen(h) < 239 && Is(i));
        skip += i >= code::kSkip; change += i >= code::kChange && i < code::kSkip;
        if (i >= code::kSkip) CHECK(dim && s == "> Boss speed: 120%   (only in Boss Practice)");
    }
    CHECK(skip == 1 && change == 6 && In(v, code::kChange + 3) && TextOf(rush, code::kChange + 3, &dim) == "> Boss loot: OFF -> ON" && TextOf(rush, code::kChange + 8, &dim) == "> Your damage: 100% -> 150%");
    CHECK(Change(rush, code::kChange + 3, 0, msg, sizeof msg) && Change(rush, code::kUse, 1, msg, sizeof msg) && !g_sets);  // only to read; no step uses it
    Change(rush, code::kCancel, 0, msg, sizeof msg); CHECK(In(RowsOf(rush), code::kPaste) && !g_sets && !In(RowsOf(rush), code::kUndo));

    // use it, in one mode; undo in another
    Change(rush, code::kPaste, 0, msg, sizeof msg); RowsOf(rush); Change(rush, code::kUse, 0, msg, sizeof msg);
    CHECK(g_v[N3_BR_LOOT] == 1 && g_v[N3_BR_INF_HEALTH] == 2 && g_v[N3_BR_DAMAGE] == 150 && g_v[N3_BR_BOSS_SPEED] == 100 && g_sets == 6 && strstr(msg, "used now"));
    CHECK(In(RowsOf(rush), code::kUndo) && In(RowsOf(practice), code::kUndo));
    g_v[N3_BR_INF_KI] = 1;                 // changed by hand since: stays
    Change(practice, code::kUndo, 0, msg, sizeof msg);
    CHECK(g_v[N3_BR_LOOT] == 0 && g_v[N3_BR_FINAL_BLOW] == 1 && g_v[N3_BR_INF_HEALTH] == 0 && g_v[N3_BR_DAMAGE] == 100 && g_v[N3_BR_INF_KI] == 1 && strstr(msg, "are back") && !In(RowsOf(practice), code::kUndo));
    // the same again: nothing to change, no way back written
    Put(usual); g_v[N3_BR_INF_KI] = 0; Change(rush, code::kPaste, 0, msg, sizeof msg); v = RowsOf(rush); CHECK(v.size() == 3 && v[2] == code::kSame);
    Change(rush, code::kUse, 0, msg, sizeof msg); CHECK(!In(RowsOf(rush), code::kUndo) && strstr(msg, "already"));

    // Training is off: all is skipped, and says so; a rule that refuses is named, and an undo waits for what cannot go back
    Put(some); g_sets = 0; const uint64_t all = g_ready; g_ready = 0; Change(rush, code::kPaste, 0, msg, sizeof msg); v = RowsOf(rush);
    CHECK(In(v, code::kSame) && In(v, code::kSkip + 3) && TextOf(rush, code::kSkip + 3, &dim) == "> Boss loot: ON   (turn on Training)" && dim);
    Change(rush, code::kUse, 0, msg, sizeof msg); CHECK(!g_sets); g_ready = all;
    g_refuse = N3_BR_LOOT; Change(rush, code::kPaste, 0, msg, sizeof msg); Change(rush, code::kUse, 0, msg, sizeof msg); CHECK(strstr(msg, "Boss loot") && g_v[N3_BR_DAMAGE] == 150);
    g_refuse = N3_BR_DAMAGE; Change(rush, code::kUndo, 0, msg, sizeof msg); CHECK(strstr(msg, "Your damage") && g_v[N3_BR_DAMAGE] == 150 && In(RowsOf(rush), code::kUndo));
    g_refuse = -1; g_sets = 0; Change(rush, code::kUndo, 0, msg, sizeof msg); CHECK(g_v[N3_BR_DAMAGE] == 100 && g_sets == 1 && !In(RowsOf(rush), code::kUndo));
    // the way back cannot be kept: nothing is changed
    g_noFile = true; g_sets = 0; Change(rush, code::kPaste, 0, msg, sizeof msg); Change(rush, code::kUse, 0, msg, sizeof msg); CHECK(!g_sets && strstr(msg, "Not used")); g_noFile = false;

    // the page was closed: it opens without the pasted one; Reset closes it too
    CHECK(In(RowsOf(rush), code::kUse)); g_clock += 3000; CHECK(!In(RowsOf(rush), code::kUse));
    Change(rush, code::kPaste, 0, msg, sizeof msg); CHECK(In(RowsOf(rush), code::kUse)); Reset(rush); CHECK(!In(RowsOf(rush), code::kUse));

    // not one of ours
    static const N3CodeKind other = {sizeof other, 1, "BR", "Boss Rush", "Bosses > Boss Rush", nullptr, nullptr}; codesvc::kCodes.add(&other);
    for (const std::string& s : {std::string(""), std::string("hello"), some.substr(0, some.size() - 3), std::string("N3FO9-0C12345678"), std::string("N3BR1-0C12345678")}) {
        Put(s); msg[0] = 0; Change(rush, code::kPaste, 0, msg, sizeof msg); CHECK(msg[0] && !In(RowsOf(rush), code::kUse)); printf("  '%s': %s\n", s.c_str(), msg); }
    // anything that gets past the checksum has allowed values only
    unsigned rnd = 12345; int ok = 0; code::Values x;
    for (int i = 0; i < 4000; ++i) {
        uint8_t b[24]; rnd = rnd * 1103515245u + 12345u; const int n = 1 + (int)(rnd >> 16) % 20;
        for (int k = 0; k < n; ++k) { rnd = rnd * 1103515245u + 12345u; b[4 + k] = (uint8_t)(rnd >> 16); }
        const uint32_t c = CcCrc(b + 4, n); for (int k = 0; k < 4; ++k) b[k] = (uint8_t)(c >> (8 * k));
        CcKind kind{}; strcpy(kind.id, "FO"); char out[100]; CcMake(&kind, 1, b, n + 4, out, sizeof out);
        if (!ReadBack(out, &x)) continue;
        ++ok; for (int k = 0; k < code::kN; ++k) CHECK(x.v[k] == -1 || (x.v[k] >= code::kSpec[k].lo && x.v[k] <= code::kSpec[k].hi));
    }
    for (int i = 0; i < 4000; ++i) { std::string s = some; rnd = rnd * 1103515245u + 12345u; s[(rnd >> 16) % s.size()] = (char)(32 + (rnd >> 8) % 95); if (s != some && ReadBack(s, &x)) CHECK(CodeOf(x) == some); }
    printf("fuzz: %d of 4000 random ones are readable\n", ok);
    for (const code::Spec& s : code::kSpec) for (const Row& r : kRows) if (r.rule == s.rule) CHECK(s.usual >= s.lo && s.usual <= s.hi && r.def >= s.lo && r.def <= s.hi);
    printf("fight_code_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
