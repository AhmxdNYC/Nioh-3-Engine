// reports_core_test.cpp - the pure rules behind reports: consent, the filter that is armed twice, mail addresses, and
// which files of a module may be read. Build and run: tests/run_reports_core_tests.py.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>
#include "../src/consent_calc.h"
#include "../src/crash_budget_calc.h"
#include "../src/filter_chain_calc.h"
#include "../src/mail_scrub_calc.h"
#include "../src/module_logs_calc.h"
#include "../src/scrub_calc.h"
#include "../src/text_word_calc.h"
#include "fake_modules.h"

static int fails = 0;
#define CHECK(c) do { if (!(c)) { ++fails; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static void Consent() {
    for (const wchar_t* yes : {L"1", L" 1", L"1 ", L"\t1\t"}) CHECK(consent::On(yes));
    for (const wchar_t* no : {L"", L" ", L"0", L"2", L"-1", L"11", L"1x", L"1 1", L"yes", L"true", L"on"}) CHECK(!consent::On(no));
    CHECK(!consent::On(nullptr));  // a missing value is off
    CHECK(!consent::Asked(nullptr, nullptr) && !consent::Asked(L"0", L"0") && !consent::Asked(L"", L"yes"));  // never asked: ask
    CHECK(consent::Asked(L"1", L"0") && consent::Asked(L"1", nullptr) && consent::Asked(L"0", L"1") && consent::Asked(nullptr, L"1"));  // asked, or a yes from before
    constexpr consent::May off = consent::For(false), on = consent::For(true);
    CHECK(!off.installId && !off.record && !off.send && off.dropPending);
    CHECK(on.installId && on.record && on.send && !on.dropPending);
    CHECK(!consent::Set(false, false, true).on && consent::Set(false, false, true).keepsOldYes);  // off counts now, but would come back
    CHECK(!consent::Set(false, false, false).keepsOldYes && !consent::Set(false, true, false).keepsOldYes);
    CHECK(consent::Set(true, false, false).on && !consent::Set(true, false, false).saved && !consent::Set(true, false, false).keepsOldYes);
}

// A fake process: one slot for the unhandled-exception filter. Filters are numbers; body[f] = what filter f does.
struct Fake {
    using Fn = const int*;
    Fn slot = nullptr;
    Fn Set(Fn f) { const Fn old = slot; slot = f; return old; }
};
static void Filters() {
    static const int kOurs = 0, kGame = 1, kBefore = 2, kOther = 3;
    using Chain = filter_chain::Chain<Fake::Fn>;
    struct World {
        Fake os;
        Chain chain;
        std::vector<std::string> ran;
        Fake::Fn gamePrev = nullptr;
        bool gameChains = true;
        int steps = 0;
        bool Arm() { return chain.Arm(&kOurs, [&](Fake::Fn f) { return os.Set(f); }); }
        void GameSets() { gamePrev = os.Set(&kGame); }
        long Call(Fake::Fn f, uint32_t tid = 1) {
            if (++steps > 50) { ran.push_back("LOOP"); return 0; }
            if (f == &kOurs) return chain.Run(tid, [&] { ran.push_back("report"); }, [&](Fake::Fn g) { return Call(g, tid); });
            ran.push_back(f == &kGame ? "game" : f == &kBefore ? "before" : "other");
            if (f == &kGame && gameChains && gamePrev) return Call(gamePrev, tid);
            return f == &kBefore ? 1 : 0;
        }
        std::string Crash() {
            ran.clear(); steps = 0;
            const long r = Call(os.slot);
            std::string s;
            for (auto& x : ran) s += x + " ";
            return s + std::to_string(r);
        }
    };
    { World w; CHECK(!w.Arm()); CHECK(w.Crash() == "report 0"); CHECK(!w.Arm() && w.Crash() == "report 0"); }
    {   // the game replaces ours and calls the one it replaced (ours): the case that would never end
        World w; w.os.Set(&kBefore);
        CHECK(w.Arm() && w.Crash() == "report before 1");
        w.GameSets();
        CHECK(w.Arm() && !w.Arm());
        CHECK(w.Crash() == "report game before 1");
        CHECK(w.Crash() == "report game before 1");  // the count is back at zero: a second crash is reported too
        w.GameSets(); CHECK(w.Arm() && w.chain.Older() == 2 && w.Crash() == "report game before 1");  // the game sets it again
    }
    { World w; w.Arm(); w.gameChains = false; w.GameSets(); w.Arm(); CHECK(w.Crash() == "report game 0"); }
    { World w; w.Arm(); w.GameSets(); CHECK(w.Crash() == "game report 0"); }  // crash before the second Arm
    {   // two threads crash at once: each writes its own report and walks the whole chain
        World w; w.os.Set(&kBefore); w.Arm(); w.GameSets(); w.Arm();
        int reports = 0, before = 0;
        const long r = w.chain.Run(1, [&] { ++reports; w.chain.Run(2, [&] { ++reports; }, [&](Fake::Fn) { return 0L; }); }, [&](Fake::Fn f) { before += f == &kGame; return 5L; });
        CHECK(reports == 2 && before == 1 && r == 5);
    }
    {   // the list is full: the oldest stays
        World w; w.os.Set(&kBefore); w.Arm();
        static const int many[6] = {};
        for (const int& f : many) { w.os.Set(&f); CHECK(w.Arm()); }
        CHECK(w.chain.Older() == filter_chain::kMaxOlder);
        Fake::Fn last = nullptr;
        std::function<long(Fake::Fn)> down = [&](Fake::Fn f) { last = f; return w.chain.Run(1, [] {}, down); };
        w.chain.Run(1, [] {}, down);
        CHECK(last == &kBefore);
    }
    (void)kOther;
}

static void CrashBudget() {
    using namespace crash_budget;
    const uint64_t here[] = {0x1000, 0x2000}, there[] = {0x1000, 0x3000};
    const uint64_t a = ExceptionId(0xC0000005, 0x1000, here, 2);
    CHECK(a == ExceptionId(0xC0000005, 0x1000, here, 2) && a != ExceptionId(0xC0000005, 0x1000, there, 2));  // same address, other caller
    CHECK(a != ExceptionId(0xC0000005, 0x1001, here, 2) && a != ExceptionId(0xC000001D, 0x1000, here, 2) && a != ExceptionId(0xC0000005, 0x1000, here, 0));
    CHECK(PopupId("box 1") == PopupId("box 1") && PopupId("box 1") != PopupId("box 2"));
    {
        Budget b;
        CHECK(b.First() && b.Ask(Kind::Exception, a) == Verdict::Write);
        b.Done(Kind::Exception, a, true);
        for (int i = 0; i < 500; ++i) CHECK(b.Ask(Kind::Exception, a) == Verdict::Same);
        CHECK(!b.First() && b.Tried() == 1);
        CHECK(b.Ask(Kind::Popup, a) == Verdict::Write && b.Ask(Kind::Exception, a + 1) == Verdict::Write);
        b.Done(Kind::Other, 0, true);
        CHECK(b.Ask(Kind::Other, 0) == Verdict::Write);  // two aborts: nothing says they are the same
    }
    {   // the first file could not be made: the same crash gets another try, but not for ever
        Budget b;
        for (int i = 0; i < kMaxRecords; ++i) { CHECK(b.Ask(Kind::Exception, a) == Verdict::Write); b.Done(Kind::Exception, a, false); }
        CHECK(b.Ask(Kind::Exception, a) == Verdict::Full);
    }
    {   // a box that changes its text all the time leaves room for a real exception
        Budget b;
        int popups = 0, rest = 0;
        for (uint64_t i = 0; i < 100; ++i) if (b.Ask(Kind::Popup, i) == Verdict::Write) { b.Done(Kind::Popup, i, true); ++popups; }
        for (uint64_t i = 0; i < 100; ++i) if (b.Ask(Kind::Exception, i) == Verdict::Write) { b.Done(Kind::Exception, i, true); ++rest; }
        CHECK(popups == kMaxPopups && rest == kMaxRecords - kMaxPopups);
        CHECK(b.Ask(Kind::Exception, 0) == Verdict::Same && b.Ask(Kind::Other, 0) == Verdict::Full);
    }
}

static std::string Mails(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size();) {
        size_t keep = 0;
        const size_t n = mail_scrub::At(s.c_str(), i, &keep);
        if (!n) { o += s[i++]; continue; }
        o.append(s, i, keep);
        o += "<mail>";
        i += keep + n;
    }
    return o;
}
static void Mail() {
    CHECK(Mails("jane.doe+x@mail.example.com") == "<mail>");
    CHECK(Mails("to <jane_doe@example.co.uk>, a@b.de.") == "to <<mail>>, <mail>.");
    CHECK(Mails("mailto:j-d%1@ex-ample.org?x") == "mailto:<mail>?x");
    CHECK(Mails("j\xc3\xbcrgen@m\xc3\xbcller.de") == "<mail>");
    CHECK(Mails("{\"a\":\"x\\njane@example.com\",\"b\":\"\\u00e9jane@example.com\"}") == "{\"a\":\"x\\n<mail>\",\"b\":\"\\u00e9<mail>\"}");
    CHECK(Mails("C:\\\\jane@example.com\\\\x") == "C:\\\\<mail>\\\\x");
    for (const char* same : {"a @ b.com", "x@y", "@home.com", "a@b.c", "a@.com", "?f@@YAXXZ", "60 fps @ 1.5 ms", "v2.0@1.23.4", "a@", ""}) CHECK(Mails(same) == same);
}

struct ScrubCase { const char *name, *game, *profile, *users[4], *pc, *in, *out; };
#include "scrub_cases.h"  // made of scrub_cases.json by run_reports_core_tests.py; Mod Forge runs the same cases
static void Scrubs() {
    static scrub::Table t;
    for (const ScrubCase& c : kScrubCases) {
        t.n = 0;
        t.Path(c.game, scrub::kGame);
        t.Path(c.profile, scrub::kProfile);
        for (const char* u : c.users) t.Name(u, scrub::kUser);
        t.Name(c.pc, scrub::kPc);
        auto run = [&](const std::string& in) { std::string o; scrub::Text(t, in.c_str(), [&](const char* s, size_t n) { o.append(s, n); return true; }); return o; };
        const std::string once = run(c.in);
        if (once != c.out || run(once) != once) { ++fails; printf("FAILED scrub: %s\n  got  %s\n  want %s\n", c.name, once.c_str(), c.out); }
        for (size_t cap : {1, 7, 40}) {  // a small buffer: the start of the same text, never more
            char b[40];
            scrub::Text(t, c.in, b, cap);
            CHECK(strlen(b) == (std::min)(once.size(), cap - 1) && !once.compare(0, strlen(b), b));
        }
    }
    t.n = 0;  // bytes of a code page (Windows-1252) where the name should be UTF-8
    t.Path("C:\\Users\\Jos\xc3\xa9", scrub::kProfile);
    char b[60];
    scrub::Text(t, "D:\\Jos\xe9\\x", b, sizeof b);
    CHECK(!strcmp(b, "D:\\<user>\\x"));
    // every small letter LowPoint knows is the small one of its pair, and stays
    for (uint32_t c = 0x80; c < 0x2000; ++c) CHECK(scrub::LowPoint(scrub::LowPoint(c)) == scrub::LowPoint(c));
}
static void Words() {
    auto word = [](const char* s) { uint64_t q = 0; memcpy(&q, s, (std::min<size_t>)(8, strlen(s))); return q; };
    auto wide = [](const wchar_t* s) { uint64_t q = 0; memcpy(&q, s, (std::min<size_t>)(8, wcslen(s) * 2)); return q; };
    auto none = [](uint64_t) { return false; };
    auto all = [](uint64_t) { return true; };
    for (uint64_t q : {word("C:\\Users"), word("ane Doe\\"), word("Doe"), wide(L"Jane"), wide(L"ane"), wide(L"\x0418\x0432\x0430\x043d"), wide(L"\x0432\x0430\x043d"),
                       wide(L"\x0430\x043d"), wide(L"\x5c71\x7530\x592a\x90ce"), wide(L"Jos\x00e9"), word("Jos\xc3\xa9\\x"), word("\xd0\x98\xd0\xb2\xd0\xb0\xd0\xbd"),
                       word("\x98\xd0\xb2\xd0\xb0\xd0\xbd\\"), word("\xe5\xb1\xb1\xe7\x94\xb0\xe5\xa4")})
        CHECK(text_word::IsText(q, none));
    CHECK(text_word::IsText(word("C:\\Users"), all));
    for (uint64_t q : {0ull, 1ull, 0x1111ull, 0xc0ffeeull, 0x8888ull, 0x123456789abcdef0ull, 0xffffffffffffffffull, 0xddddddddddddddddull, 0x3ff0000000000000ull,
                       0x000001f2a31b40c0ull, 0x00007ff6a1b2c3d4ull, 0x0000000140001a2bull, 0x00000000887a0005ull})
        CHECK(!text_word::IsText(q, none));
    CHECK(!text_word::IsText(0x00007ff653004e10ull, all));  // reads like three letters, but the process has memory there
}

static void Files() {
    using namespace module_logs;
    CHECK(BaseOf(L"Nioh3Weather.dll") == L"Nioh3Weather" && BaseOf(L"x") == L"x");
    using module_table::Ours;
    using module_table::OurSkipFile;
    CHECK(!Ours(L"G\\Mods\\Weather\\", L"Nioh3Weather.dll") && !OurSkipFile(L"Nioh3Weather.skipped.txt"));  // no Core: nothing is ours
    fake_modules::Add(L"G\\Mods\\Weather\\Nioh3Weather.dll");
    fake_modules::Add(L"G\\Mods\\Tools\\Combat\\Nioh3Combat.dll");
    fake_modules::Add(L"G\\Mods\\FancyHud\\Nioh3FancyHud.dll", N3MOD_F_MANIFEST | N3MOD_F_REPORT_INI);  // listed, somebody else's
    CHECK(Ours(L"g\\mods\\weather\\", L"nioh3weather.dll") && Ours(L"G\\Mods\\Tools\\Combat\\", L"Nioh3Combat.dll"));
    CHECK(!Ours(L"G\\Mods\\Copy\\", L"Nioh3Weather.dll") && !Ours(L"G\\Mods\\FancyHud\\", L"Nioh3FancyHud.dll") && !Ours(L"G\\", L"Nioh3Weather.asi"));
    std::vector<std::wstring> p = LogPaths(true, L"Nioh3Weather", L"G\\Mods\\Weather\\", L"G\\");
    CHECK(p.size() == 2 && p[0] == L"G\\Mods\\Weather\\Nioh3Weather.log" && p[1] == L"G\\Nioh3Weather.log");
    CHECK(LogPaths(true, L"Nioh3Training", L"G\\", L"G\\").size() == 1);
    CHECK(LogPaths(true, L"Core", L"G\\Common\\", L"G\\")[1] == L"G\\Nioh3Engine.log");
    CHECK(LogPaths(false, L"Nioh3FancyHud", L"G\\Mods\\FancyHud\\", L"G\\").empty());
    CHECK(OurSkipFile(L"Nioh3Weather.skipped.txt") && OurSkipFile(L"NIOH3COMBAT.SKIPPED.TXT"));
    CHECK(!OurSkipFile(L"Nioh3FancyHud.skipped.txt") && !OurSkipFile(L".skipped.txt") && !OurSkipFile(L"Nioh3Weather.log"));
    CHECK(LinesEach({{10, 10, 10}, {10}}, 8, 1000) == 8);
    CHECK(LinesEach({{10, 10, 10}, {10}}, 8, 35) == 2);  // 20 + 10, the third line would make 40
    CHECK(LinesEach({{50}, {50}}, 8, 60) == 0 && LinesEach({}, 8, 0) == 8);
}

int main() {
    Consent();
    Filters();
    CrashBudget();
    Mail();
    Scrubs();
    Words();
    Files();
    printf(fails ? "reports_core_test: %d FAILED\n" : "reports_core_test: ok\n", fails);
    return fails != 0;
}
