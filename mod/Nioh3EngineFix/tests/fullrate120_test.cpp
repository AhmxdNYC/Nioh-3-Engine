// fullrate120_test.cpp - FullRate120 byte patch (no game).
#include <cstdio>
#include <cstring>
#include "../../fps120/fullrate120.h"
#include "../../fps120/fullrate120_cadence.h"

#include <cmath>
#include <vector>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

// Run the patched function's semantics: returns the word written to +1Dh for a tier, or -1 for no write.
static int Run(const uint8_t* f, int tier) {
    // decode the fixed shape: three cmp/jcc then three word stores
    const int t30 = 0x1D, t60 = 0x16, t120 = 0x0F;
    int at;
    if (tier == f[2]) at = t30; else if (tier == f[7]) at = t60; else if (tier == f[12]) at = t120; else return -1;
    return f[at + 4] | (f[at + 5] << 8);
}


using namespace fullrate120::cadence;
static Ent g_tab[kTab];

// One character, `passes` AI passes at a steady fps (step = 60/fps * ts). Returns {steps run, whole units summed, skips,
// max consecutive skips, any run step below 1 after the first run}.
struct Sim { int runs = 0, skips = 0, maxSkip = 0; double units = 0; bool fracStep = false; int frames2 = 0; double real = 0; bool realOk = true; };
static Sim Simulate(void* key, int fps, float ts, int passes, uint32_t now = 1000) {
    Sim r;
    int skipRun = 0;
    const float step = 60.0f / fps * ts;
    for (int i = 0; i < passes; ++i) {
        const Out o = Decide(g_tab, key, step, now + i * 8);
        if (o.act == Act::Run) {
            ++r.runs;
            r.units += o.step;
            if (o.step != std::floor(o.step)) r.fracStep = true;
            if (o.frames == 2) ++r.frames2;
            r.real += o.real;  // GH #219: the run's real length = the passes it covers (1 the first time, then 2)
            if (std::fabs(o.real - (float)o.frames * step) > 1e-4f) r.realOk = false;
            skipRun = 0;
        } else if (o.act == Act::Skip) {
            ++r.skips;
            if (++skipRun > r.maxSkip) r.maxSkip = skipRun;
        }
    }
    return r;
}

static void CadenceTests() {
    // active only for full rate at the 120 cap above 60 fps
    CHECK(Active(true, false, 120));
    CHECK(Active(true, false, 61));
    CHECK(!Active(true, false, 60));   // 60 cap / VRR floor: the game's own step (>= 1)
    CHECK(!Active(true, true, 120));   // stock 120 mode: the game's own half-rate gate
    CHECK(!Active(false, false, 120)); // FullRate120 off
    // 120 fps, 1 s: the stock 120-mode cadence - 60 steps of exactly 1 unit, one off pass between
    int k1;
    Sim a = Simulate(&k1, 120, 1.0f, 120);
    CHECK(a.runs == 60 && a.skips == 60 && a.maxSkip == 1);
    CHECK(std::fabs(a.units - 60.0) <= 1.0);
    CHECK(!a.fracStep);
    // the bug: the game's step at 120 fps truncates to 0 every pass
    CHECK((int)(60.0f / 120) == 0);
    // 90 fps / 100 fps / 144 fps, 10 s: AI integer time = real time (60 units/s, within 1), whole steps, >= 1 unit per run
    int k2, k3, k4;
    Sim b = Simulate(&k2, 90, 1.0f, 900);
    CHECK(std::fabs(b.units - 600.0) <= 1.0 && b.maxSkip == 1 && b.runs == 450);
    CHECK(b.realOk && std::fabs(b.real - 600.0) <= 0.7);  // GH #219: run lengths 2 x 0.667 (first 1 x), sum = real time (last pass may be a skip)
    Sim c = Simulate(&k3, 100, 1.0f, 1000);
    CHECK(std::fabs(c.units - 600.0) <= 1.0 && !c.fracStep);
    Sim d = Simulate(&k4, 144, 1.0f, 1440);
    CHECK(std::fabs(d.units - 600.0) <= 1.0);
    // character time scale 0.5 (slowed) at 120 fps: 30 units/s, still advancing
    int k5;
    Sim e = Simulate(&k5, 120, 0.5f, 1200);
    CHECK(std::fabs(e.units - 300.0) <= 1.0);
    // hit stop (step 0): runs with 0, never negative
    int k6;
    Sim f = Simulate(&k6, 120, 0.0f, 10);
    CHECK(f.units == 0.0 && f.runs == 5);
    // NaN / negative: the game's own value
    int k7;
    CHECK(Decide(g_tab, &k7, NAN, 0).act == Act::Pass);
    CHECK(Decide(g_tab, &k7, -1.0f, 0).act == Act::Pass);
    CHECK(Decide(g_tab, nullptr, 0.5f, 0).act == Act::Pass);
    // many characters: phases spread over the two frames (both phases used), every one runs every 2nd pass
    std::vector<int> chars(200);
    int runFirst = 0;
    for (auto& ch : chars) runFirst += Decide(g_tab, &ch, 0.5f, 5000).act == Act::Run;
    CHECK(runFirst > 50 && runFirst < 150);
    for (auto& ch : chars) {
        const Act x = Decide(g_tab, &ch, 0.5f, 5008).act, y = Decide(g_tab, &ch, 0.5f, 5016).act;
        CHECK(x != y && x != Act::Pass && y != Act::Pass);
    }
    // a stale entry (no pass for > 10 s) is reused with a fresh carry
    int k8;
    Decide(g_tab, &k8, 0.9f, 100);
    Decide(g_tab, &k8, 0.9f, 108);
    const Out o = Decide(g_tab, &k8, 0.5f, 100 + kStaleMs + 50);
    CHECK(o.act != Act::Pass);
    // a long hitch counts at most kMaxWhole units
    int k9;
    Out big{};
    for (int i = 0; i < 2 && big.act != Act::Run; ++i) big = Decide(g_tab, &k9, 400.0f, 20000 + i);
    CHECK(big.act == Act::Run && big.step == (float)kMaxWhole);
}

int main() {
    CadenceTests();
    uint8_t buf[36];
    std::memcpy(buf, fullrate120::kSetFrameModeBytes, 36);
    CHECK(Run(buf, 120) == 0x0001);  // stock: 120 mode
    CHECK(Run(buf, 60) == 0x0000);
    CHECK(Run(buf, 30) == 0x0100);
    CHECK(fullrate120::Apply(buf));
    CHECK(Run(buf, 120) == 0x0000);  // patched: 120 tier = 60-tier flags
    CHECK(Run(buf, 60) == 0x0000);
    CHECK(Run(buf, 30) == 0x0100);   // 30 cap unchanged
    CHECK(Run(buf, 90) == -1);
    CHECK(std::memcmp(buf, fullrate120::kSetFrameModeBytes, 36) != 0);
    CHECK(!fullrate120::Apply(buf));  // already patched = mismatch, no second write
    uint8_t other[36];
    std::memcpy(other, fullrate120::kSetFrameModeBytes, 36);
    other[0x10] = 0x90;
    uint8_t keep[36];
    std::memcpy(keep, other, 36);
    CHECK(!fullrate120::Apply(other));
    CHECK(std::memcmp(other, keep, 36) == 0);
    std::printf(g_fail ? "fullrate120_test: %d FAIL\n" : "fullrate120_test: PASS\n", g_fail);
    return g_fail ? 1 : 0;
}
