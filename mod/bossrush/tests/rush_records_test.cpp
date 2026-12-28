// Boss Rush records (bossrush/bossrush_records_calc.h) and the shared record-file helpers (shared/tsv_store.h, tsv_file.h), offline:
// keys, assists, record compare / merge, parse / serialize, bad and old files, the atomic save. Build: cl /EHsc /std:c++17 /I.. tests\rush_records_test.cpp
#include <windows.h>
#include <cstdio>
#include <string>
#include "bossrush/bossrush_ident.h"
#include "common/boss_run/bossrush_calc.h"
#include "shared/tsv_file.h"
static int checks = 0, fails = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
using namespace brush;

static RushResult Res(const char* key, bool cleared, int beaten, int total, uint32_t runMs, uint32_t reachMs, bool assisted = false, const char* date = "2026-12-19 10:00") {
    RushResult x;
    x.key = key; x.name = "Main story, Demon, Arena"; x.date = date; x.assisted = assisted;
    x.cleared = cleared; x.beaten = beaten; x.total = total; x.runMs = runMs; x.reachMs = reachMs;
    return x;
}
static int g_lines = 0;
static int CountLine(const char* line, void*) { if (line[0] == 'x') { ++g_lines; return 1; } return 0; }
static int WriteHello(FILE* f, void*) { fputs("hello\n", f); return 1; }
static int WriteFail(FILE* f, void*) { fputs("half", f); return 0; }

int main() {
    // ---- shared helpers ----
    {
        char d[8];
        N3TsvClean(d, sizeof d, "a\tb\nc\rdefgh");
        CHECK(!strcmp(d, "a b c d"));
        CHECK(N3TsvNameCmp("abc", "ABD") < 0 && N3TsvNameCmp("Main", "main") == 0 && N3TsvNameCmp("b", "A") > 0);
        char buf[64]; char* f[4];
        CHECK(N3TsvSplit("a\tb\tc\r\n", buf, sizeof buf, f, 4) == 3 && !strcmp(f[0], "a") && !strcmp(f[2], "c"));
        CHECK(N3TsvSplit("# comment\tx", buf, sizeof buf, f, 4) == 0 && N3TsvSplit("", buf, sizeof buf, f, 4) == 0 && N3TsvSplit("\n", buf, sizeof buf, f, 4) == 0);
        CHECK(N3TsvSplit("1\t2\t3\t4\t5\t6", buf, sizeof buf, f, 4) == 4 && !strcmp(f[3], "4"));  // later columns ignored
    }
    // ---- assists ----
    {
        AssistIn a;
        CHECK(AssistMask(a) == 0);  // nothing readable = nothing counted
        a.cantDie = 0; a.infKi = 0; a.dmgDealtPct = 100; a.kiDealtPct = 100; a.dmgTakenPct = 100; a.bossSpeedPct = 100; a.playerSpeedPct = 100;
        a.bossKiDrain = 0; a.oneHitKi = 0; a.holdKi = 0; a.kiFloorPct = 100; a.frozen = 0; a.infNin = 0; a.infSoul = 0;
        CHECK(AssistMask(a) == 0);  // stock
        a.cantDie = 1; CHECK(AssistMask(a) == kAsInfHp);
        a.cantDie = 2; CHECK(AssistMask(a) == kAsInfHp);  // can't die counts too
        a.cantDie = 0; a.dmgDealtPct = 200; CHECK(AssistMask(a) == kAsDmgUp);
        a.dmgDealtPct = 50; CHECK(AssistMask(a) == 0);    // harder than stock is not an assist
        a.dmgTakenPct = 0; CHECK(AssistMask(a) == kAsDmgTaken);
        a.dmgTakenPct = 300; a.bossSpeedPct = 80; CHECK(AssistMask(a) == kAsSpeed);
        a.bossSpeedPct = 120; a.playerSpeedPct = 150; CHECK(AssistMask(a) == kAsSpeed);
        a.playerSpeedPct = 100; a.kiFloorPct = 200; CHECK(AssistMask(a) == kAsBossKi);
        a.kiFloorPct = 100; a.frozen = 1; CHECK(AssistMask(a) == kAsFreeze);
        a.frozen = 0; a.bossInf = 1; CHECK(AssistMask(a) == kAsBossInf && AssistText(kAsBossInf) == "infinite boss health"); a.bossInf = 0; CHECK(!AssistMask(a));
        CHECK(AssistText(kAsInfHp | kAsDmgUp) == "infinite health, damage up" && AssistText(0).empty() && AssistText(kAsChanged) == "settings changed mid-run");
    }
    // ---- keys ----
    {
        const std::vector<std::string> ids = {"R1CBC", "R15FF", "R7B35"}, ids2 = {"R15FF", "R1CBC", "R7B35"};
        const std::string a = RecRushPart(kStory, ids), b = RecRushPart(kStory, ids2);
        CHECK(a.rfind("story-", 0) == 0 && a.size() == 14 && a != b);       // the order is part of the rush
        CHECK(a == RecRushPart(kStory, ids));                               // same every time
        CHECK(RecRushPart(kRandom5, ids) == "random5-n3" && RecRushPart(kRandom5, ids2) == "random5-n3");  // a random draw: the preset's record
        CHECK(RecRushPart(kCustom, ids).rfind("custom-", 0) == 0);
        CHECK(RecDiffPart(kDiffDemon, DiffMods(kDiffDemon)) == "demon-" + RecRules() && RecDiffPart(kDiffDefault, DiffMods(kDiffDefault)) == "default-h10");  // Default is what it was: its records go on
        CHECK(RecRules(kDiffVeteran) == "h14" && RecRules(kDiffDemon) == "h14f2");   // the two ways of kFeelTier never share a record
        // the older tiers' records: another key, never deleted, told apart in the list
        for (const char* o : {"s-1|nightmare-h10|R1", "s-1|nightmare-h11|R1", "s-1|nightmare-h13|R1", "s-1|customh13-9E3779B9|R1", "s-1|nightmare-h10-fast|R1", "s-1|veteran-h9|R1", "s-1|customh10-9E3779B9|R1", "s-1|demon|R1", "s-1|default-h8|R1"}) CHECK(RecOld(o) && RecKeyOk(o));
        for (int df = 0; df < kDiffCount; ++df) for (int mo = 0; mo < kModeCount; ++mo) CHECK(!RecOld(RecKey("s-1", RecDiffPart(df, DiffMods(df), mo), "R1")) && !RecOld(RecKey("s-1", RecDiffPart(df, DiffMods(df), mo) + "-picks", "R1")));
        { RecTable t; CHECK(RecApply(t, Res("s-1|nightmare-h10|R1", true, 5, 5, 200000, 200000)) & kRecTime); const std::string nk = RecKey("s-1", RecDiffPart(kDiffNightmare, DiffMods(kDiffNightmare)), "R1");
          CHECK((RecApply(t, Res(nk.c_str(), true, 5, 5, 300000, 300000)) & kRecTime) && t.r.size() == 2); RecTable u; const RecLoad l = RecParse(RecSerialize(t), u); CHECK(l.records == 2 && !l.bad && u.Find("s-1|nightmare-h10|R1", false) >= 0 && u.r[(size_t)u.Find("s-1|nightmare-h10|R1", false)].bestMs == 200000); }
        Mods m = DiffMods(kDiffDemon);
        const std::string c1 = RecDiffPart(kDiffCustom, m);
        m.v[kMDmgPct] += 10;
        CHECK(c1.rfind("customh14-", 0) == 0 && c1 != RecDiffPart(kDiffCustom, m));  // other slider values = another record
        const std::string k = RecKey(a, "demon", "R15FF");
        CHECK(k == a + "|demon|R15FF" && RecKeyOk(k.c_str()));
        CHECK(RecKey(a, "demon", "bad id") == a + "|demon|-" && RecKeyOk(RecKey(a, "demon", "").c_str()));
        CHECK(!RecKeyOk("") && !RecKeyOk("a|b") && !RecKeyOk("a|b|c d") && !RecKeyOk("a\t|b|c") && !RecKeyOk(std::string(130, 'a').c_str()));
        CHECK(RecName(kStory, 12, kDiffDemon, "Arena X") == "Main story, Demon, Arena X" && RecName(kCustom, 1, kDiffDefault, "") == "Custom (1 boss), Default");
        CHECK(RecShown("Main story, Demon, Arena X, run picks") == "Main story, Demon, Arena X, Roguelike" && RecShown("Main story, Demon, Arena X") == "Main story, Demon, Arena X" && std::string(kRecPicksTag) == ", run picks");
    }
    // ---- compare / apply ----
    {
        RecTable t;
        int idx = -2;
        CHECK(RecApply(t, Res("s-1|demon|R1", false, 0, 5, 30000, 0), &idx) == kRecFirst && idx == 0);  // a first attempt, nothing beaten: no "New best!"
        CHECK(t.r[0].attempts == 1 && t.r[0].clears == 0 && t.r[0].reach == 0 && t.r[0].bestMs == 0);
        CHECK(RecApply(t, Res("s-1|demon|R1", false, 2, 5, 90000, 80000)) == kRecReach);
        CHECK(t.r[0].reach == 2 && t.r[0].reachMs == 80000);
        CHECK(RecApply(t, Res("s-1|demon|R1", false, 2, 5, 70000, 60000)) == kRecNone);  // as far, sooner: kept, not announced
        CHECK(t.r[0].reach == 2 && t.r[0].reachMs == 60000);
        CHECK(RecApply(t, Res("s-1|demon|R1", false, 1, 5, 50000, 20000)) == kRecNone && t.r[0].reach == 2);
        CHECK(RecApply(t, Res("s-1|demon|R1", true, 5, 5, 300000, 300000)) == kRecTime);   // first clear
        CHECK(t.r[0].clears == 1 && t.r[0].bestMs == 300000 && t.r[0].reach == 5 && t.r[0].attempts == 5);
        CHECK(RecApply(t, Res("s-1|demon|R1", true, 5, 5, 310000, 310000)) == kRecNone && t.r[0].bestMs == 300000 && t.r[0].clears == 2);
        CHECK(RecApply(t, Res("s-1|demon|R1", true, 5, 5, 250000, 250000, false, "2026-12-20 09:00")) == kRecTime && t.r[0].bestMs == 250000 && t.r[0].bestDate == "2026-12-20 09:00");
        CHECK(RecApply(t, Res("s-1|demon|R1", false, 4, 5, 200000, 190000)) == kRecNone);  // after a clear, progress is not news
        // assisted: its own record, the normal one untouched
        const RushRec before = t.r[0];
        CHECK(RecApply(t, Res("s-1|demon|R1", true, 5, 5, 100000, 100000, true), &idx) == (kRecFirst | kRecTime));
        CHECK(t.r.size() == 2 && t.r[(size_t)idx].assisted && t.Find("s-1|demon|R1", false) == 0 && t.r[0].bestMs == before.bestMs && t.r[0].attempts == before.attempts);
        CHECK(!strcmp(RecNoteText(kRecTime, true), "New best! (assisted)") && !strcmp(RecNoteText(kRecTime | kRecFirst, false), "New best!") && !*RecNoteText(kRecFirst, false));
        // another difficulty / arena: another record
        CHECK(RecApply(t, Res("s-1|veteran|R1", true, 5, 5, 400000, 400000)) == (kRecFirst | kRecTime) && t.r.size() == 3);
        CHECK(RecApply(t, Res("bad key", true, 5, 5, 1, 1)) == kRecNone && RecApply(t, Res("a|b|c", true, 0, 0, 1, 1)) == kRecNone && t.r.size() == 3);
        CHECK(ClearBetter(100, 0, 100, 1) && !ClearBetter(100, 1, 100, 0) && !ClearBetter(0, 0, 0, 0) && ClearBetter(5, 3, 0, 0));
        CHECK(ReachBetter(3, 0, 2, 100) && !ReachBetter(0, 5, 0, 0) && ReachBetter(2, 50, 2, 100) && !ReachBetter(2, 150, 2, 100));
        // full table: a new record is not kept, the old ones still update
        RecTable full;
        for (int i = 0; i < kRecMax; ++i) { char k[40]; snprintf(k, sizeof k, "r-%d|default|R1", i); RecApply(full, Res(k, false, 1, 3, 1000, 500)); }
        CHECK((int)full.r.size() == kRecMax && RecApply(full, Res("new-1|default|R1", true, 3, 3, 9, 9), &idx) == kRecNone && idx == -1);
        CHECK(RecApply(full, Res("r-5|default|R1", true, 3, 3, 9000, 9000)) == kRecTime);
    }
    // ---- parse / serialize ----
    {
        RecTable t;
        RecApply(t, Res("story-ABCDEF01|demon|R15FF", true, 12, 12, 1234567, 1234567));
        RecApply(t, Res("story-ABCDEF01|demon|R15FF", false, 7, 12, 800000, 700000));
        RecApply(t, Res("story-ABCDEF01|demon|R15FF", true, 12, 12, 999999, 999999, true));
        RushResult odd = Res("random5-n5|default|-", false, 2, 5, 1000, 900);
        odd.name = "Name\twith\ttabs\nand lines";
        RecApply(t, odd);
        const std::string text = RecSerialize(t);
        RecTable u;
        const RecLoad L = RecParse(text, u);
        CHECK(L.records == 3 && L.bad == 0 && u.r.size() == 3);
        CHECK(RecSerialize(u) == text);  // round trip
        const int i = u.Find("story-ABCDEF01|demon|R15FF", false), j = u.Find("random5-n5|default|-", false);
        CHECK(i >= 0 && u.r[(size_t)i].bestMs == 1234567 && u.r[(size_t)i].clears == 1 && u.r[(size_t)i].attempts == 2 && u.r[(size_t)i].reach == 12 && u.r[(size_t)i].total == 12);
        CHECK(j >= 0 && u.r[(size_t)j].name == "Name with tabs and lines" && u.r[(size_t)j].bestDate.empty());
        CHECK(u.Find("story-ABCDEF01|demon|R15FF", true) >= 0);
    }
    // ---- bad and old files ----
    {
        RecTable t;
        const std::string good = "R1\ts-1|demon|R1\t0\tMain story\t300000\t0\t2026-12-19 10:00\t5\t5\t300000\t1\t3\t2026-12-19 10:00\n";
        std::string text = "# header\n\n   \r\n" + good;
        text += "garbage line\n";
        text += "R1\ts-1|demon|R1\t0\tMain story\t300000\t0\n";                                                         // too few fields
        text += "R1\ts-2|demon|R1\t0\tX\tabc\t0\t-\t5\t5\t0\t1\t3\t-\n";                                                  // not a number
        text += "R1\ts-3|demon|R1\t0\tX\t0\t0\t-\t9\t5\t0\t0\t3\t-\n";                                                    // reach > total
        text += "R1\ts-4|demon|R1\t0\tX\t100\t0\t-\t5\t5\t0\t0\t3\t-\n";                                                  // a best time with no clear
        text += "R1\ts-5|demon|R1\t0\tX\t0\t0\t-\t1\t5\t0\t5\t3\t-\n";                                                    // clears > attempts
        text += "R1\ts 6|demon|R1\t0\tX\t0\t0\t-\t1\t5\t0\t0\t3\t-\n";                                                    // bad key
        text += "R1\ts-7|demon|R1\t2\tX\t0\t0\t-\t1\t5\t0\t0\t3\t-\n";                                                    // assisted not 0/1
        text += "Q1\ts-8|demon|R1\t0\tX\t0\t0\t-\t1\t5\t0\t0\t3\t-\n";                                                    // unknown tag
        text += "R1\ts-9|demon|R1\t0\tX\t0\t0\t-\t-1\t5\t0\t0\t3\t-\n";                                                   // negative
        text += "R1\ts-1|demon|R1\t0\tMain story\t250000\t0\t2026-12-20 08:00\t5\t5\t250000\t2\t4\t2026-12-20 08:00\n";  // the same record again: merged
        text += "R2\ts-10|demon|R1\t1\tNewer\t0\t0\t-\t2\t5\t1000\t0\t1\t-\tfuture\tfields\n";                         // a later build: extra fields ignored
        text += "R1\ts-11|demon|R1\t0\tno newline at the end\t0\t0\t-\t1\t3\t10\t0\t1\t-";
        const RecLoad L = RecParse(text, t);
        CHECK(L.records == 4 && L.bad == 10 && t.r.size() == 3);
        const int i = t.Find("s-1|demon|R1", false);
        CHECK(i >= 0 && t.r[(size_t)i].bestMs == 250000 && t.r[(size_t)i].clears == 3 && t.r[(size_t)i].attempts == 7 && t.r[(size_t)i].lastDate == "2026-12-20 08:00");
        CHECK(t.Find("s-10|demon|R1", true) >= 0 && t.Find("s-11|demon|R1", false) >= 0);
        RecTable e;
        CHECK(RecParse("", e).records == 0 && e.r.empty());
        CHECK(RecParse(std::string("\x00\x01\xFF\xFE binary", 11), e).records == 0);
        std::string huge(100000, 'A');
        CHECK(RecParse(huge, e).records == 0 && RecParse(huge, e).bad == 1);
        // the old (pre-records) Boss Rush settings file is not a records file: nothing read, nothing crashes
        CHECK(RecParse("# Nioh3BossRematch Boss Rush\npreset=story\nhud=1\n", e).records == 0);
    }
    // ---- menu text ----
    {
        RushRec r; r.total = 5; r.reach = 3; r.reachMs = 61000; r.attempts = 2;
        CHECK(RecSummary(r) == "furthest 3/5 in 1:01.0   2 runs, no clear yet");
        r.reach = 0; r.attempts = 1; CHECK(RecSummary(r) == "furthest 0/5   1 run, no clear yet");
        r.clears = 1; r.bestMs = 754500; r.attempts = 4; CHECK(RecSummary(r) == "best 12:34.5   1 clear of 4 runs");
    }
    // ---- files: read every line, overlong lines skipped whole, the atomic save ----
    {
        wchar_t dir[MAX_PATH]; GetTempPathW(MAX_PATH, dir);
        std::wstring p = std::wstring(dir) + L"n3_rush_records_test_" + std::to_wstring(GetCurrentProcessId()) + L".tsv";
        DeleteFileW(p.c_str());
        char buf[32]; int bad = -1;
        g_lines = 0;
        CHECK(N3TsvReadW(p.c_str(), buf, sizeof buf, CountLine, nullptr, &bad) == -1);  // no file
        CHECK(N3TsvSaveW(p.c_str(), WriteHello, nullptr) == 1);
        {
            FILE* f = N3TsvOpenW(p.c_str(), L"wb");
            fputs("x1\n# c\n\nbad\nx2\n", f);
            fputs(("x" + std::string(100, 'y') + "\n").c_str(), f);  // longer than the buffer: skipped whole, not read as pieces
            fputs("x3", f);
            fclose(f);
        }
        CHECK(N3TsvReadW(p.c_str(), buf, sizeof buf, CountLine, nullptr, &bad) == 3 && g_lines == 3 && bad == 2);
        CHECK(N3TsvSaveW(p.c_str(), WriteFail, nullptr) == 0);  // a failed write keeps the old file
        g_lines = 0;
        CHECK(N3TsvReadW(p.c_str(), buf, sizeof buf, CountLine, nullptr, &bad) == 3);
        CHECK(GetFileAttributesW((p + L".tmp").c_str()) == INVALID_FILE_ATTRIBUTES);  // no temp file left behind
        CHECK(N3TsvSaveW(p.c_str(), WriteHello, nullptr) == 1);
        FILE* f = N3TsvOpenW(p.c_str(), L"rb");
        char got[16] = "";
        if (f) { fgets(got, sizeof got, f); fclose(f); }
        CHECK(!strcmp(got, "hello\n"));
        char pa[MAX_PATH]; WideCharToMultiByte(CP_ACP, 0, p.c_str(), -1, pa, MAX_PATH, nullptr, nullptr);
        CHECK(N3TsvSaveA(pa, WriteHello, nullptr) == 1 && N3TsvReadA(pa, buf, sizeof buf, CountLine, nullptr, &bad) == 0 && bad == 1);
        DeleteFileW(p.c_str());
    }
    std::printf("rush_records_test: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
