// openfiles_test.cpp - the replacement of the game's open-file cap check, run as real code beside the game's own 44 bytes, and the
// room test for a higher limit (openfiles_calc.h). No game.
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <thread>
#include <vector>
#include "../openfiles_calc.h"

using namespace openfiles;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

struct Owner {
    uint8_t head[0x84];
    volatile long cap, open;
};
static_assert(offsetof(Owner, open) == 0x88);
using Check = uint8_t (*)(Owner*);

static Tables Tab(int size, int used) {
    Tables t;
    t.ok = true;
    t.files = t.handles = size;
    t.filesUsed = t.handlesUsed = used;
    return t;
}

int main() {
    uint8_t* page = (uint8_t*)VirtualAlloc(nullptr, 8192, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    if (!page) return 1;
    Shared* s = (Shared*)(page + 4096);
    s->limit = kStockCap;
    const size_t n = EmitCapCheck(page, 1024, (uint64_t)page, (uint64_t)s);
    CHECK(n > 0 && n < 96);
    memcpy(page + 1024, kCapCheck, sizeof kCapCheck);
    CHECK(EmitCapCheck(page + 2048, 1024, (uint64_t)page, (uint64_t)page + 0x100000000ull) == 0);  // out of rel32 reach
    CHECK(EmitCapCheck(page + 2048, 50, (uint64_t)page, (uint64_t)s) == 0);
    FlushInstructionCache(GetCurrentProcess(), page, 8192);
    const Check ours = (Check)page, game = (Check)(page + 1024);

    // limit 64: the same answer and the same count as the game's own code, for every cap and count
    for (long cap : {0L, 1L, 63L, 64L, 65L, 200L})
        for (long open = 0; open < 210; ++open) {
            Owner a = {}, b = {};
            a.cap = b.cap = cap;
            a.open = b.open = open;
            const bool ra = game(&a) != 0, rb = ours(&b) != 0;
            CHECK(ra == rb && a.open == b.open && b.cap == cap);
        }
    // a higher limit takes the place of 64 only
    s->limit = 128;
    s->opens = s->refused = 0;
    Owner o = {};
    o.cap = 64;
    for (int i = 0; i < 200; ++i) ours(&o);
    CHECK(o.open == 128 && s->opens == 128 && s->refused == 72 && s->owner == (uint64_t)&o);
    Owner other = {};
    other.cap = 10;
    for (int i = 0; i < 20; ++i) ours(&other);
    CHECK(other.open == 10);
    // back to 64 with more than 64 open: refused until enough are closed
    s->limit = 64;
    CHECK(!ours(&o) && o.open == 128);
    o.open = 63;
    CHECK(ours(&o) && o.open == 64 && !ours(&o));
    // many threads: every open is counted once and undone when it is refused
    s->limit = 96;
    s->opens = s->refused = 0;
    Owner m = {};
    m.cap = 64;
    std::vector<std::thread> th;
    for (int t = 0; t < 4; ++t)
        th.emplace_back([&] {
            for (int i = 0; i < 50000; ++i) {
                int got = 0;
                for (int k = 0; k < 40; ++k) got += ours(&m) != 0;
                for (; got; --got) InterlockedDecrement(&m.open);
            }
        });
    for (auto& t : th) t.join();
    CHECK(m.open == 0 && s->opens + s->refused == 4ll * 50000 * 40);

    // the setting
    CHECK(WantedLimit(0) == 0 && WantedLimit(-1) == 0 && WantedLimit(64) == 0 && WantedLimit(65) == 65 && WantedLimit(128) == 128 && WantedLimit(9999) == 256);
    CHECK(!SizesSane(0, 64) && !SizesSane(64, -1) && !SizesSane(100000, 64) && SizesSane(256, 256));

    const auto run = [](Gate& g, const Tables& t, int open, int ticks) {
        Verdict v = Verdict::kWait;
        for (int i = 0; i < ticks && v == Verdict::kWait; ++i) v = g.Tick(t, open);
        return v;
    };
    {  // off: never
        Gate g;
        CHECK(run(g, Tab(4096, 10), 10, 1000) == Verdict::kStay && !g.on);
    }
    {  // room: waits first, then on, stays on; full tables take it back for good
        Gate g;
        g.want = 128;
        CHECK(run(g, Tab(256, 80), 64, kSettleTicks - 1) == Verdict::kWait);
        CHECK(g.Tick(Tab(256, 80), 64) == Verdict::kOn && g.othersPeak == 16);
        CHECK(g.Tick(Tab(256, 200), 128) == Verdict::kKeep);
        CHECK(g.Tick(Tab(256, 250), 64) == Verdict::kBack);
        CHECK(g.Tick(Tab(256, 20), 10) == Verdict::kStay && !g.on);
    }
    {  // exactly enough / one short: then one less, never more than fits
        Gate g, h;
        g.want = h.want = 128;
        CHECK(run(g, Tab(128 + 16 + kMargin, 80), 64, 1000) == Verdict::kOn);
        CHECK(g.limit == 128);
        CHECK(run(h, Tab(128 + 16 + kMargin - 1, 80), 64, 1000) == Verdict::kOn && h.limit == 127);
    }
    {  // the player's numbers: 57 others, 256 places. 192 and 256 do not fit, 167 does
        for (const uint32_t want : {192u, 256u}) {
            Gate g;
            g.want = want;
            CHECK(run(g, Tab(256, 57), 0, 1000) == Verdict::kOn && g.limit == 167);
            CHECK(g.Tick(Tab(256, 224), 167) == Verdict::kKeep);
            CHECK(g.Tick(Tab(256, 245), 167) == Verdict::kLower && g.limit == 256u - 78 - kMargin);  // 78 others now
            CHECK(g.Tick(Tab(256, 245), 100) == Verdict::kLower && g.limit == 79);
            CHECK(g.Tick(Tab(256, 250), 64) == Verdict::kBack);
        }
        CHECK(Fit(128, Tab(160, 60), 64) == 0 && Fit(128, Tab(161, 60), 64) == 65 && Fit(128, Tables(), 0) == 0);
    }
    {  // the most the others ever used counts, not the last value; the smaller of the two tables counts
        Gate g;
        g.want = 128;
        g.Tick(Tab(256, 200), 64);
        CHECK(run(g, Tab(256, 70), 64, 1000) == Verdict::kOn && g.othersPeak == 136 && g.limit == 256u - 136 - kMargin);
        Gate h;
        h.want = 128;
        Tables t = Tab(1024, 70);
        t.handles = 100;
        CHECK(run(h, t, 64, 1000) == Verdict::kStay);
    }
    {  // unreadable: never on; unreadable later: back
        Gate g, h;
        g.want = h.want = 128;
        CHECK(run(g, Tables(), 64, 100000) == Verdict::kStay && !g.on);
        CHECK(run(h, Tab(1024, 70), 64, 1000) == Verdict::kOn && h.Tick(Tables(), 64) == Verdict::kBack);
    }
    Window w;
    for (int i = 0; i < 10; ++i) w.Sample(i < 4 ? 64 : 30, 64, 50);
    CHECK(w.ms == 500 && w.atCapMs == 200 && w.peakOpen == 64 && PerSecond(100, w.ms) == 200.0 && PerSecond(5, 0) == 0.0);

    std::printf(g_fail ? "openfiles_test: %d FAILED\n" : "openfiles_test: OK\n", g_fail);
    return g_fail ? 1 : 0;
}
