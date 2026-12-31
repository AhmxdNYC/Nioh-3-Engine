// assetlog_test.cpp - LOADTIME / ASSETS core (assetlog_core.h): event ring, rate limiter, slowest list, load book, the two
// report sections, the game error-line printf / classifier and the Mod Forge state parsing. No game.
#include "../assetlog_core.h"
#include "../assetlog_row_calc.h"
#include "../assetlog_world_calc.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

using namespace assetlog;

static int g_fail = 0;
#define CHECK(c)                                                    \
    do {                                                            \
        if (!(c)) {                                                 \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
            ++g_fail;                                               \
        }                                                           \
    } while (0)

static Event Ev(uint8_t kind, uint32_t hash, uint32_t ms = 0) {
    Event e;
    e.kind = kind;
    e.hash = hash;
    e.ms = ms;
    e.type = 0x1F;
    return e;
}

static void TestRing() {
    static Ring<8> r;
    Event out[16];
    CHECK(r.Read(out, 16) == 0);
    for (uint32_t i = 1; i <= 5; ++i) r.Push(Ev(kFail, i));
    CHECK(r.Read(out, 16) == 5 && out[0].hash == 1 && out[4].hash == 5);
    for (uint32_t i = 6; i <= 20; ++i) r.Push(Ev(kFail, i));
    const int n = r.Read(out, 16);
    CHECK(n == 8 && out[0].hash == 13 && out[7].hash == 20);  // oldest first, the last 8
    CHECK(r.Total() == 20);
    CHECK(r.Read(out, 3) == 3 && out[0].hash == 13);
    // concurrent pushes: every slot read back is whole (hash == ms marker) and the total adds up
    static Ring<kRing> big;
    std::vector<std::thread> th;
    for (int t = 0; t < 4; ++t)
        th.emplace_back([t] {
            for (uint32_t i = 0; i < 5000; ++i) big.Push(Ev(kSlow, (uint32_t)t * 100000u + i, (uint32_t)t * 100000u + i));
        });
    for (auto& x : th) x.join();
    static Event all[kRing];
    const int m = big.Read(all, kRing);
    CHECK(m == kRing && big.Total() == 20000);
    bool whole = true;
    for (int i = 0; i < m; ++i) whole = whole && all[i].hash == all[i].ms;
    CHECK(whole);
}

static void TestRate() {
    Rate r;
    int d = 0, allowed = 0;
    for (int i = 0; i < 25; ++i) allowed += r.Allow(1000, 10, 10000, &d) ? 1 : 0;
    CHECK(allowed == 10 && r.suppressed == 15);
    CHECK(!r.Allow(10999, 10, 10000, &d) && r.suppressed == 16);
    CHECK(r.Allow(11000, 10, 10000, &d) && d == 16 && r.suppressed == 0);  // new window: the first line carries the count
    CHECK(r.Allow(11001, 10, 10000, &d) && d == 0);
    Rate w;  // wrap of the ms-of-day clock (midnight) opens a new window
    CHECK(w.Allow(86399000, 1, 10000, &d) && !w.Allow(86399500, 1, 10000, &d) && w.Allow(5, 1, 10000, &d) && d == 1);
}

static void TestSlowest() {
    Slowest s;
    for (uint32_t i = 1; i <= 25; ++i) s.Offer(Ev(kSlow, i, (i * 37) % 101));
    CHECK(s.n == Slowest::N);
    bool sorted = true;
    for (int i = 1; i < s.n; ++i) sorted = sorted && s.e[i - 1].ms >= s.e[i].ms;
    CHECK(sorted && s.e[0].ms == 97);
    CHECK(!s.Offer(Ev(kSlow, 99, s.e[Slowest::N - 1].ms)));
    CHECK(s.Offer(Ev(kSlow, 77, 5000)) && s.e[0].hash == 77);
}

static void TestBookAndLoadText() {
    LoadBook b;
    CHECK(b.Cur() == nullptr);
    for (int i = 0; i < 23; ++i) {
        LoadRec& r = b.Open(1000u * (uint32_t)i);
        r.totalS = 10.0f + (float)i;
        r.readyS = 6.0f;
        r.mbRead = 400;
        r.cpuS = 30;
        r.creates = 1000;
        r.maxMs = 300;
        r.maxHash = 0xABCD0000u + (uint32_t)i;
        r.open = false;
    }
    LoadRec& cur = b.Open(50000);
    CHECK(b.Cur() == &cur && cur.n == 24);
    LoadRec rec[LoadBook::N];
    const int n = b.Read(rec, LoadBook::N);
    CHECK(n == 20 && rec[0].n == 5 && rec[19].n == 24 && rec[19].open);
    Event slow[2] = {Ev(kSlow, 0x11223344, 812), Ev(kSlow, 0x55667788, 300)};
    slow[0].load = 3;
    snprintf(slow[0].text, sizeof slow[0].text, "2B Kaine");
    static char buf[8192];
    const size_t len = LoadTimesText(buf, sizeof buf, rec, n, b.total, "C: SSD (NVMe)", slow, 2, true, 53500);
    CHECK(len == strlen(buf) && len > 0);
    CHECK(strstr(buf, "game drive: C: SSD (NVMe) | loads this session: 24 (oldest not shown)"));
    CHECK(strstr(buf, "#5 ") && strstr(buf, "#24 ") && !strstr(buf, "#4 "));
    CHECK(strstr(buf, "     14.0  ") || strstr(buf, "14.0"));         // load #5 total
    CHECK(strstr(buf, "3.5+"));                                         // open load: time so far, marked
    CHECK(strstr(buf, "(+ = load still running)"));
    CHECK(strstr(buf, "0x11223344 type 0x1F") && strstr(buf, "812 ms  load #3  outfit \"2B Kaine\""));
    CHECK(strstr(buf, "8.0") && strstr(buf, "6.0"));                    // ready->clear split of a 14 s load with ready at 6
    // empty session, hooks off
    const size_t e = LoadTimesText(buf, sizeof buf, rec, 0, 0, "", nullptr, 0, false, 0);
    CHECK(e > 0 && strstr(buf, "game drive: unknown") && strstr(buf, "(no level load seen yet)") && strstr(buf, "asset hooks off"));
    CHECK(!strstr(buf, "more detail:"));  // mode unknown (-1): no hint
    // AssetLog 0: one hint line on how to get the per-asset detail (menu row); 1 / 2: no hint
    LoadTimesText(buf, sizeof buf, rec, 0, 0, "", nullptr, 0, false, 0, 0);
    CHECK(strstr(buf, "  more detail: mod menu > Report tab > \"Asset loading log\" = Basic, play until a slow load, then send a Report right after.\r\n"));
    LoadTimesText(buf, sizeof buf, rec, n, b.total, "C:", slow, 2, true, 0, 1);
    CHECK(!strstr(buf, "more detail:"));
    // small buffer: truncated, terminated, never over cap
    char tiny[64];
    const size_t t = LoadTimesText(tiny, sizeof tiny, rec, n, b.total, "C:", slow, 2, true, 0);
    CHECK(t < sizeof tiny && strlen(tiny) == t);
}

static void TestAssetText2() {
    HookState h;
    h.mode = 1;
    h.create = 5;
    h.lookup = 24;
    h.errlog = 19;
    h.modHashes = 15;
    h.outfits = 1;
    Counters c;
    c.creates = 4;
    c.createUs = 10000;
    c.fails = 1;
    c.errs = 2;
    c.inflErrs = 1;
    Event ev[4] = {Ev(kFail, 0xDEADBEEF, 3), Ev(kGameErr, 0x01020304), Ev(kModded, 0x0BBE0070, 12), Ev(kInflateErr, 0)};
    ev[0].tMs = ((13 * 60 + 5) * 60 + 9) * 1000 + 42;
    ev[0].load = 2;
    snprintf(ev[1].text, sizeof ev[1].text, "can't create resource Name[] Hash[0x01020304]");
    snprintf(ev[2].text, sizeof ev[2].text, "Moutan Peony");
    snprintf(ev[3].text, sizeof ev[3].text, "Error at CInflateTask::Execute InflateFunc , -3 / 0");
    static char buf[24 * 1024];
    const size_t n = AssetText(buf, sizeof buf, h, c, ev, 4, 9);
    CHECK(n == strlen(buf));
    CHECK(strstr(buf, "AssetLog 1 | hooks: create 5/5, lookup 24/24, game error lines 19/19 | Mod Forge: 15 assets of 1 outfits"));
    CHECK(strstr(buf, "session: 4 creates (avg 2.50 ms), 1 failed, 0 lookup misses, 2 game error lines (1 inflate)"));
    CHECK(strstr(buf, "last 4 of 9 events (oldest first):"));
    CHECK(strstr(buf, "13:05:09.042 FAIL    0xDEADBEEF type 0x1F 3 ms load #2"));
    CHECK(strstr(buf, "GAMEERR 0x01020304 | can't create resource"));
    CHECK(strstr(buf, "MODDED  0x0BBE0070 type 0x1F 12 ms outfit \"Moutan Peony\""));
    CHECK(strstr(buf, "INFLATE | Error at CInflateTask::Execute InflateFunc , -3 / 0"));
    h.why = "signatures not found on this game build";
    h.create = h.lookup = h.errlog = 0;
    Counters z;
    AssetText(buf, sizeof buf, h, z, ev, 0, 0);
    CHECK(strstr(buf, "game error lines 0/19 - signatures not found on this game build") && strstr(buf, "(no asset events)"));
}

static bool FakeStr(const char* p, char* dst, size_t cap) {
    if ((uintptr_t)p == 1) return false;  // "unreadable"
    snprintf(dst, cap, "%s", p);
    return true;
}

static void TestGameFmt() {
    char out[33];
    uint64_t a[3] = {(uint64_t)(uintptr_t) "chr/pl0001.g1m", 0x1234ABCDu, 0};
    GameFmt(out, sizeof out, "can't create resource Name[%s] Hash[0x%08x]\n", a, 3, &FakeStr);
    char big[200];
    GameFmt(big, sizeof big, "can't create resource Name[%s] Hash[0x%08x]\n", a, 3, &FakeStr);
    CHECK(!strcmp(big, "can't create resource Name[chr/pl0001.g1m] Hash[0x1234abcd]"));  // newline dropped
    CHECK(strlen(out) == 32 && !strncmp(out, big, 32));  // cut at the buffer, terminated
    uint64_t b[3] = {(uint64_t)(uint32_t)-3, 16384, 0};
    GameFmt(big, sizeof big, "Error at CInflateTask::Execute InflateFunc , %d / %d \n", b, 3, &FakeStr);
    CHECK(!strcmp(big, "Error at CInflateTask::Execute InflateFunc , -3 / 16384 "));
    uint64_t c[3] = {1, 0, 0};
    GameFmt(big, sizeof big, "x %s %ld %lX %% %d %d %d %d", c, 3, &FakeStr);
    CHECK(!strcmp(big, "x ? 0 0 % ? ? ? ?"));
    GameFmt(big, sizeof big, "{objectNameHash:0x%08x}", a + 1, 1, nullptr);
    CHECK(!strcmp(big, "{objectNameHash:0x1234abcd}"));
    GameFmt(big, sizeof big, "trailing %", a, 3, &FakeStr);
    CHECK(!strcmp(big, "trailing "));
    CHECK(ClassifyErr("can't create resource Name[%s] Hash[0x%08x]\n").hashArg == 2);
    CHECK(ClassifyErr("Error at CInflateTask::Execute InflateFunc , %d / %d \n").kind == kInflateErr);
    CHECK(ClassifyErr("failed to create an Object Header {objectNameHash:0x%08x}\n").hashArg == 1);
    const ErrClass o = ClassifyErr("PushSceneDatabase - failed -");
    CHECK(o.kind == kGameErr && o.hashArg == 0);
    CHECK(ClassifyErr(nullptr).kind == kGameErr);
}

static void TestModForge() {
    const std::string st =
        "{\"schema\":1,\"origRdbSha256\":\"3E\",\"managedFdatas\":[\"0x98989898.fdata\",\"0xf03dbfb5.fdata\",\"bad.fdata\"]}";
    const std::vector<uint32_t> m = ParseManaged(st);
    CHECK(m.size() == 2 && m[0] == 0x98989898u && m[1] == 0xF03DBFB5u);
    CHECK(ParseManaged("{\"managedFdatas\":[]}").empty() && ParseManaged("{}").empty());
    const std::vector<uint32_t> o = ParseOverlayFdatas("N3OVERLAY\t1\ngroup\tpackage\nfile\tpackage\\root.rdb\t5\nfile\tpackage\\0x98989898.fdata\t7\nend\n");
    CHECK(o.size() == 1 && o[0] == 0x98989898u && ParseOverlayFdatas("file\tpackage\\0x1").empty());
    const std::string sk =
        "{\"schema\":1,\"slug\":\"2b-kaine\",\"displayName\":\"2B \\\"Kaine\\\" \xC3\xA9\",\"kind\":\"loose\",\"enabled\":true,"
        "\"fdataHash\":4233351925,\"assetCount\":3,\"assetHashes\":[197012443,406245696,4294967295],\"bodyPartMasks\":[1,2]}";
    Skin s;
    CHECK(ParseSkin(sk, s));
    CHECK(s.name == "2B \"Kaine\" ??" && s.enabled && s.fdataHash == 4233351925u);
    CHECK(s.hashes.size() == 3 && s.hashes[0] == 197012443u && s.hashes[2] == 0xFFFFFFFFu);
    Skin off;
    CHECK(ParseSkin("{\"slug\":\"x\",\"enabled\" : false,\"assetHashes\":[5]}", off) && !off.enabled && off.name == "x");
    CHECK(!ParseSkin("{\"enabled\":true}", off));
    ModMap mm;
    mm.Add(s);
    mm.Add(off);  // disabled: ignored
    Skin two;
    ParseSkin("{\"displayName\":\"Moutan\",\"enabled\":true,\"assetHashes\":[406245696, 77]}", two);
    mm.Add(two);
    mm.Finish();
    CHECK(mm.names.size() == 2 && mm.h.size() == 4);  // 406245696 shared: one entry (first outfit wins after sort)
    CHECK(mm.Find(197012443u) == 0 && mm.Find(77) == 1 && mm.Find(5) == -1 && mm.Find(406245696u) >= 0);
    ModMap empty;
    empty.Finish();
    CHECK(empty.Find(1) == -1);
}

// GH #297: the stage-ready latch. Report #297 had "set->ready 0.0" on loads #2..#9: the state was still 3 from the last stage.
static void TestReadyLatch() {
    ReadyLatch a;  // boot load: not ready, then ready
    CHECK(!ReadyStep(a, true, 0) && !ReadyStep(a, false, 3) && !ReadyStep(a, true, 1));
    CHECK(ReadyStep(a, true, 3) && a.done);
    CHECK(!ReadyStep(a, true, 0) && !ReadyStep(a, true, 3));  // latches once
    ReadyLatch b;  // a later load that starts while the old stage still says 3: no split until it leaves 3
    for (int i = 0; i < 50; ++i) CHECK(!ReadyStep(b, true, 3));
    CHECK(!b.done && !b.sawNotReady);
    CHECK(!ReadyStep(b, true, 2) && ReadyStep(b, true, 3));
    ReadyLatch c;  // unreadable polls never count as "not ready"
    CHECK(!ReadyStep(c, false, 0) && !ReadyStep(c, true, 3) && !c.done);
    // the footnote under the table when a closed load has no split
    LoadBook book;
    LoadRec& r = book.Open(1000);
    r.totalS = 9.5f;
    r.readyS = -1.0f;
    r.open = false;
    LoadRec recs[LoadBook::N];
    const int n = book.Read(recs, LoadBook::N);
    char buf[4096];
    LoadTimesText(buf, sizeof buf, recs, n, book.total, "D: SSD", nullptr, 0, true, 2000, 2);
    CHECK(std::strstr(buf, "stage stayed in its ready state") != nullptr);
    CHECK(std::strstr(buf, "   -  ") != nullptr || std::strstr(buf, " - ") != nullptr);
    r.readyS = 0.4f;
    LoadRec recs2[LoadBook::N];
    book.Read(recs2, LoadBook::N);
    LoadTimesText(buf, sizeof buf, recs2, 1, book.total, "D: SSD", nullptr, 0, true, 2000, 2);
    CHECK(std::strstr(buf, "stage stayed in its ready state") == nullptr);
}

// GH #297: create wall vs on-CPU split, the world bucket, the window and the text.
static void TestWorldSplit() {
    CHECK(CyclesToUs(3600, 3600.0) == 1 && CyclesToUs(5, 0.0) == 0 && CyclesToUs(5, -1.0) == 0);
    // 3.6 GHz TSC over 250 ms of a 10 MHz QPC
    const double c = CalibrateCyclesPerUs(1000, 1000 + 900000000ull, 0, 2500000, 10000000);
    CHECK(c > 3599.0 && c < 3601.0);
    CHECK(CalibrateCyclesPerUs(0, 100, 0, 1000, 10000000) == 0.0);           // 0.1 ms: too short
    CHECK(CalibrateCyclesPerUs(5, 4, 0, 2500000, 10000000) == 0.0);          // TSC went back
    CHECK(CalibrateCyclesPerUs(0, 1000, 0, 2500000, 10000000) == 0.0);       // 0.004 cycles/us: nonsense
    CHECK(CalibrateCyclesPerUs(0, 900000000ull, 0, 2500000, 0) == 0.0);       // no QPC frequency
    CHECK(ClampRun(100, 150) == 100 && ClampRun(100, 40) == 40);
    CHECK(IsWaited(30000, 10000) && !IsWaited(30000, 20000) && !IsWaited(19000, 0) && IsWaited(20000, 10000));
    CreateAcc w;
    CHECK(OffPct(w) == -1);
    AddCreate(w, 2000, 1900);    // 2 ms, on the CPU
    AddCreate(w, 40000, 8000);   // 40 ms, 80 % waiting
    AddCreate(w, 25000, 30000);  // on-CPU above wall: clamped, 0 % waiting
    CHECK(w.n == 3 && w.wallUs == 67000 && w.runUs == 1900 + 8000 + 25000 && w.ge20 == 2 && w.waited == 1 && w.maxWallMs == 40);
    CHECK(OffPct(w) == 48);  // 32100 / 67000
    CreateAcc w2 = w;
    AddCreate(w2, 60000, 0);
    const CreateAcc d = Minus(w2, w);
    CHECK(d.n == 1 && d.wallUs == 60000 && d.runUs == 0 && d.ge20 == 1 && d.waited == 1 && d.maxWallMs == 60);
    // verdicts
    CreateAcc few;
    AddCreate(few, 50000, 0);
    CHECK(std::strstr(WorldVerdict(few), "too few") != nullptr);
    CreateAcc waiting, working, mixed;
    for (int i = 0; i < 300; ++i) {
        AddCreate(waiting, 3000, 1000);
        AddCreate(working, 3000, 2900);
        AddCreate(mixed, 3000, 2000);
    }
    CHECK(std::strstr(WorldVerdict(waiting), "OFF the CPU") != nullptr);
    CHECK(std::strstr(WorldVerdict(working), "ON the CPU") != nullptr);
    CHECK(std::strstr(WorldVerdict(mixed), "partly") != nullptr);
    // the rolling window: 6 pushes back
    SnapRing<int, 6> ring;
    CHECK(!ring.Ready());
    ring.Push(10);
    CHECK(!ring.Ready());
    ring.Push(20);
    CHECK(ring.Ready() && ring.Newest() == 20 && ring.Base() == 10 && ring.Span() == 1);
    for (int v = 30; v <= 100; v += 10) ring.Push(v);  // pushes 10..100 (10 of them)
    CHECK(ring.Newest() == 100 && ring.Base() == 40 && ring.Span() == 6);
    // the text
    WorldInput in;
    char buf[2048];
    WorldSectionText(buf, sizeof buf, in);
    CHECK(std::strstr(buf, "TSC calibration failed") != nullptr);
    in.cyclesPerUs = 3600.0;
    in.load = working;
    in.world = waiting;
    in.haveProc = true;
    in.procWorld = ProcAcc{100.0, 6250.0, 865.0};
    in.procLoad = ProcAcc{30.0, 6000.0, 240.0};
    in.haveWin = true;
    in.winC = waiting;
    in.winP = ProcAcc{60.0, 3750.0, 519.0};
    const size_t k = WorldSectionText(buf, sizeof buf, in);
    CHECK(k == std::strlen(buf));
    CHECK(std::strstr(buf, "in the world      : 300 creates, wall 0.9 s, on-CPU 0.3 s (67% off-CPU)") != nullptr);
    CHECK(std::strstr(buf, "in loading screens: 300 creates") != nullptr);
    CHECK(std::strstr(buf, "world time        : 100 s, read 62.5 MB/s, process CPU 8.65 cores") != nullptr);
    CHECK(std::strstr(buf, "world, last 60 s  : 60 s, read 62.5 MB/s") != nullptr);
    CHECK(std::strstr(buf, "-> world creates spent most of their time OFF the CPU") != nullptr);
    // a short buffer stays terminated and in bounds
    char small[40];
    const size_t ks = WorldSectionText(small, sizeof small, in);
    CHECK(ks < sizeof small && small[ks] == 0);
    in.haveProc = false;
    in.haveWin = false;
    WorldSectionText(buf, sizeof buf, in);
    CHECK(std::strstr(buf, "world time") == nullptr && std::strstr(buf, "last 60 s") == nullptr);
}

static void TestRow() {
    N3SectionRow r{};
    auto shows = [&](const char* raw, uint32_t flags, bool live, const char* want) {
        r.flags = flags;
        assetrow::Fill(raw, live, &r);
        return !strcmp(r.value, want) && !strcmp(r.effect, assetrow::kEffect);
    };
    CHECK(shows("0", 0, true, "Off") && shows("1", 0, true, "Basic") && shows("2", 0, false, "Verbose"));
    CHECK(shows("1", N3SEC_ROW_CHANGED, true, "Basic  * changed"));
    CHECK(shows("2", N3SEC_ROW_CHANGED, false, "Verbose  (takes effect after restart)"));
    CHECK(shows("7", 0, true, "7") && shows("", 0, true, "(empty)"));
    CHECK(assetrow::Is("Debug", "AssetLog") && !assetrow::Is("Debug", "HitchLog"));
}

static void TestLateLookup() {
    int asked = 0, from = 0;
    auto find = [&] { return ++asked >= from ? 0x1234u : 0u; };
    LateLookup a;  // there at once: one lookup, told once
    CHECK(a.Tick(find) && a.at == 0x1234 && a.tries == 1);
    for (int i = 0; i < 5000; ++i) CHECK(!a.Tick(find));
    CHECK(asked == 1);
    LateLookup b;  // missing at first, there at the third try, 2 s later
    asked = 0, from = 3;
    int ticks = 1;
    while (!b.Tick(find) && ticks < 5000) ++ticks;
    CHECK(b.at == 0x1234 && b.tries == 3 && ticks == 1 + 2 * LateLookup::kTicks);
    LateLookup c;  // never there: told once, then not asked for again
    asked = 0, from = 1 << 30;
    int told = 0;
    for (int i = 0; i < 5000; ++i) told += c.Tick(find);
    CHECK(told == 1 && !c.at && asked == LateLookup::kTries);
}

int main() {
    TestLateLookup();
    TestRow();
    TestRing();
    TestRate();
    TestSlowest();
    TestBookAndLoadText();
    TestAssetText2();
    TestGameFmt();
    TestModForge();
    TestReadyLatch();
    TestWorldSplit();
    if (g_fail) {
        std::printf("assetlog_test: %d FAILED\n", g_fail);
        return 1;
    }
    std::printf("assetlog_test: ALL PASSED\n");
    return 0;
}
