// aisteptime_test.cpp - AiStepTime (fps120/aisteptime_calc.h, GH #290): the measured half-rate step length, its guards, the
// class-site parse, and a replay of the #290 pattern (~102 engine ticks/s, uneven frames, one enemy on the half-rate path)
// through the game's approach-rate divide (aistepreal::RealRate) and class pick, old per-frame estimate vs measured length.
// No game. With the two DLC2 dumps present the class site must be unique on both and decode to the known fields.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "../aistepreal_calc.h"
#include "../aisteptime_calc.h"

static int g_fail = 0;
#define CHECK(c, ...)                                  \
    do {                                               \
        if (!(c)) {                                    \
            ++g_fail;                                  \
            printf("FAIL %s:%d ", __FILE__, __LINE__); \
            printf(__VA_ARGS__);                       \
            printf("\n");                              \
        }                                              \
    } while (0)

namespace T = aisteptime;
namespace R = aistepreal;

static T::Ent g_tab[T::kTab];
static R::Ent g_whole[R::kTab];

struct Lcg {
    uint64_t s;
    double U() {  // [0, 1)
        s = s * 6364136223846793005ull + 1442695040888963407ull;
        return (double)(s >> 11) * (1.0 / 9007199254740992.0);
    }
};

// One replay: `ticks` engine ticks at ~tickHz with jittery frame times. One enemy on the half-rate path closes on the player
// at v cm per 1/60 s. The game advances positions by the previous frame's time (VRR dt) and its step estimate is
// 2 x [char+8FCh] = 2 x 60 x dt of the current tick; the AI step runs inside the tick at a jittery offset.
struct Res {
    int flipsOld = 0, flipsNew = 0;            // class changes between consecutive steps
    int leaveOld = 0, leaveNew = 0;            // steps classed "leaving" while the enemy closes
    int steps = 0;
    double maxErrOld = 0, maxErrNew = 0;       // |length used - true length| / true length
};
static Res Replay(uint64_t seed, double tickHz, double jitter, double spikeP, double v, int thrClose, int mode, float alpha,
                  int steps, double callJitter = 0.0006) {
    memset(g_tab, 0, sizeof g_tab);
    memset(g_whole, 0, sizeof g_whole);
    Lcg rng{seed};
    const int64_t freq = 10000000;
    const double base = 1.0 / tickHz;
    double tickStart = 1.0, prevDur = base;
    double dist = 2000.0;               // cm
    int keyOld = 0, keyNew = 0;
    int pd6 = 0;
    bool havePd6 = false;
    uint32_t cOld = 0, cNew = 0;
    double lastCall = 0;
    Res r;
    int tick = 0;
    while (r.steps < steps) {
        double dur = base * (1.0 + jitter * (2.0 * rng.U() - 1.0));
        if (rng.U() < spikeP) dur *= 1.5 + rng.U();  // CPU-bound hitch frame
        const double dt = prevDur;                     // VRR: this tick's dt = the previous frame's time
        dist -= v * 60.0 * dt;
        if (dist < 300.0) dist += 1500.0, havePd6 = false;  // keep it walking in (reset the pair at the wrap)
        if ((tick & 1) == 0) {  // this enemy's half-rate step
            const double call = tickStart + 0.003 + callJitter * (2.0 * rng.U() - 1.0);
            const float perFrame = (float)(60.0 * dt);
            const float est = R::RealStep(1.0f, perFrame, 2);
            const int n = R::Whole(g_whole, &keyOld, est, 1000);
            const T::Out o = T::Step(g_tab, &keyNew, est, 1.0f, 2, (int64_t)(call * freq), freq, 1000, alpha);
            const int v6 = (int)dist + 3000;
            if (havePd6 && lastCall > 0) {
                const int d = pd6 - v6;
                const int rateOld = R::RealRate(d, n, est), rateNew = R::RealRate(d, n, o.len);
                const uint32_t kOld = T::ClassOf(rateOld, thrClose + 20, thrClose, -thrClose, mode),
                               kNew = T::ClassOf(rateNew, thrClose + 20, thrClose, -thrClose, mode);
                if (r.steps > 0) {
                    r.flipsOld += kOld != cOld;
                    r.flipsNew += kNew != cNew;
                }
                r.leaveOld += kOld == 0x798B;
                r.leaveNew += kNew == 0x798B;
                const double truth = 60.0 * (call - lastCall);  // wall time since the previous step = the movement time here
                const double eo = std::fabs(est - truth) / truth, en = std::fabs(o.len - truth) / truth;
                if (eo > r.maxErrOld) r.maxErrOld = eo;
                if (en > r.maxErrNew) r.maxErrNew = en;
                cOld = kOld;
                cNew = kNew;
                ++r.steps;
            }
            pd6 = v6;
            havePd6 = true;
            lastCall = call;
        }
        tickStart += dur;
        prevDur = dur;
        ++tick;
    }
    return r;
}

static void CheckDump(const char* path, size_t rate = 0x5F41E5, uint32_t mode = 0x1AEC) {
    FILE* f = nullptr;
    if (fopen_s(&f, path, "rb") != 0 || !f) {
        printf("aisteptime_test: %s not found - class-site dump check skipped\n", path);
        return;
    }
    std::vector<uint8_t> img;
    uint8_t buf[1 << 16];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) img.insert(img.end(), buf, buf + n);
    fclose(f);
    int hits = 0;
    size_t at = 0;
    T::ClassSite cs;
    for (size_t i = 0; i + sizeof T::kClassBytes <= img.size(); ++i) {
        if (img[i] != 0x8B || img[i + 1] != 0x8F) continue;
        const T::ClassSite s = T::ParseClass(&img[i]);
        if (s.ok) {
            ++hits;
            at = i;
            cs = s;
        }
    }
    // the pattern starts 8 bytes before the Rate site (DLC2 +5F41E5 test r15d,r15d; aistepreal_sites_test.cpp)
    CHECK(hits == 1 && at == rate - T::kClassBack, "class site in %s: %d hits, at %zX", path, hits, at);
    CHECK(cs.pd6 == 0x1018 && cs.thrFast == 0x194 && cs.thrClose == 0x198 && cs.thrLeave == 0x19C && cs.mode == mode &&
              cs.cls == 0x1014,
          "class fields in %s: pd6 %X thr %X/%X/%X mode %X cls %X", path, cs.pd6, cs.thrFast, cs.thrClose, cs.thrLeave, cs.mode,
          cs.cls);
    // patched divide (call Rate ; nop3) still parses
    if (hits == 1) {
        std::vector<uint8_t> p(img.begin() + at, img.begin() + at + sizeof T::kClassBytes);
        const uint8_t call[8] = {0xE8, 0x11, 0x22, 0x33, 0x44, 0x0F, 0x1F, 0x00};
        memcpy(&p[13], call, 8);
        CHECK(T::ParseClass(p.data()).ok, "patched class site no longer parses");
        p[0x60] ^= 0xFF;  // a checked byte (7C 08 tail)
        CHECK(!T::ParseClass(p.data()).ok, "a changed checked byte still parses");
    }
    printf("aisteptime_test: class site in %s at +%zX: pd6 C+%X thr C+%X/%X/%X mode C+%X cls C+%X\n", path, at, cs.pd6,
           cs.thrFast, cs.thrClose, cs.thrLeave, cs.mode, cs.cls);
}

int main() {
    // ---- guards ----
    {
        memset(g_tab, 0, sizeof g_tab);
        int k = 0;
        const int64_t F = 10000000;
        T::Out o = T::Step(g_tab, &k, 1.2f, 1.0f, 2, 1000000, F, 10);
        CHECK(o.src == T::kFirst && o.len == 1.2f, "first step keeps the estimate");
        o = T::Step(g_tab, &k, 1.2f, 1.0f, 2, 1000000 + 200000, F, 30);  // 20 ms = 1.2 units
        CHECK(o.src == T::kMeasured && std::fabs(o.len - 1.2f) < 1e-4f && std::fabs(o.raw - 1.2f) < 1e-4f, "measured %f", o.len);
        o = T::Step(g_tab, &k, 1.2f, 1.0f, 2, 1200000 + 1000000, F, 130);  // 100 ms: 6 units vs est 1.2 -> range
        CHECK(o.src == T::kRange && o.len == 1.2f, "pause / hitch falls back (%d %f)", o.src, o.len);
        o = T::Step(g_tab, &k, 1.2f, 0.0f, 2, 2200000 + 200000, F, 150);
        CHECK(o.src == T::kScale && o.len == 1.2f, "frozen character (scale 0) falls back");
        o = T::Step(g_tab, &k, 1.2f, 0.5f, 2, 2400000 + 400000, F, 170);  // slow-mo 0.5: 40 ms = 2.4 units wall -> 1.2 game
        CHECK(o.src == T::kMeasured && std::fabs(o.len - 1.2f) < 1e-4f, "time scale applied (%f)", o.len);
        // stock cadence: estimate exactly 2 units (120 fps), measured 2.06 -> the estimate stays (RealRate = the game's idiv)
        o = T::Step(g_tab, &k, 2.0f, 1.0f, 2, 2800000 + 343333, F, 190);
        CHECK(o.src == T::kSnapped && o.len == 2.0f, "cadence snap (%d %f)", o.src, o.len);
        CHECK(R::RealRate(57, 2, o.len) == R::StockRate(57, 2), "snapped = stock divide");
        // full-rate / 60 fps path: never measured, value bit for bit the game's
        for (float est : {1.0f, 0.8108f, 1.18f, 2.0f}) {
            o = T::Step(g_tab, &k, est, 1.0f, 1, 4000000, F, 200);
            CHECK(o.src == T::kNotHalf && o.len == est, "interval 1 keeps %f", est);
            o = T::Step(g_tab, &k, est, 1.0f, 0, 4100000, F, 210);
            CHECK(o.src == T::kNotHalf && o.len == est, "interval 0 keeps %f", est);
        }
        // a half-rate step right after a full-rate one measures from that one (any path stamps)
        T::Step(g_tab, &k, 1.0f, 1.0f, 1, 5000000, F, 300);
        o = T::Step(g_tab, &k, 1.1f, 1.0f, 2, 5000000 + 183333, F, 320);
        CHECK(o.src == T::kMeasured && std::fabs(o.raw - 1.1f) < 1e-3f, "stamp after full-rate step (%f)", o.raw);
        // stale entry is reused by another key
        int k2 = 0;
        o = T::Step(g_tab, &k2, 1.1f, 1.0f, 2, 9000000, F, 320 + T::kStaleMs + 1);
        CHECK(o.src == T::kFirst, "new key starts fresh");
        printf("aisteptime_test: guards PASS (first / range / scale / cadence / full-rate / stale)\n");
    }

    // ---- 60 fps / 30 fps / true 120 fps: RealRate gets exactly what it got before ----
    {
        int same = 0, total = 0;
        for (int fps : {60, 30}) {  // full-rate path (interval 1): untouched
            memset(g_tab, 0, sizeof g_tab);
            int k = 0;
            for (int i = 0; i < 2000; ++i) {
                const float est = R::RealStep(fps == 60 ? 1.0f : 2.0f, 60.0f / fps, 1);
                const T::Out o = T::Step(g_tab, &k, est, 1.0f, 1, (int64_t)i * 10000000 / fps, 10000000, 1000);
                for (int d = -40; d <= 40; d += 7) {
                    ++total;
                    same += R::RealRate(d, fps == 60 ? 1 : 2, o.len) == R::RealRate(d, fps == 60 ? 1 : 2, est) &&
                            o.len == est;
                }
            }
        }
        {  // 120 cap at a steady 120 fps (half-rate path: 2 frames of 0.5 unit = 1 unit per step, n = 1): the game's divide
            memset(g_tab, 0, sizeof g_tab);
            Lcg rng{7};
            int k = 0;
            for (int i = 0; i < 2000; ++i) {
                const double t = i * (2.0 / 120.0) + 0.0003 * (2.0 * rng.U() - 1.0);
                const T::Out o = T::Step(g_tab, &k, R::RealStep(1.0f, 0.5f, 2), 1.0f, 2, (int64_t)(t * 1e7), 10000000, 1000);
                for (int d = -40; d <= 40; d += 7) {
                    ++total;
                    same += R::RealRate(d, 1, o.len) == R::StockRate(d, 1) && (i == 0 || o.src == T::kSnapped);
                }
            }
        }
        CHECK(same == total, "60 / 30 / 120 fps stock: %d of %d rates differ", total - same, total);
        printf("aisteptime_test: 60 fps / 30 fps / steady 120 fps: %d of %d approach rates identical to before PASS\n", same,
               total);
    }

    // ---- #290 replay ----
    {
        // ~102 ticks/s, frames +-12 %, 4 % hitch frames (1.5..2.5x), the closing threshold at 6 cm per 1/60 s, approach mode
        // 0x18 (one-threshold closing / leaving branch), the enemy closing at 8.5..12.5 cm per 1/60 s: clearly closing (the
        // truncated rate trunc(d / length) stays above 6 for the true length; at 7.5 and below the integer cm of value 6
        // alone flip it, at 60 fps too - reported separately below, not asserted)
        int fo = 0, fn = 0, lo = 0, ln = 0, st = 0;
        double eo = 0, en = 0;
        for (int vi = 0; vi < 5; ++vi)
            for (uint64_t seed = 1; seed <= 4; ++seed) {
                const Res r = Replay(seed * 7919 + vi, 102.0, 0.12, 0.04, 8.5 + vi, 6, 0x18, T::kAlpha, 3000);
                fo += r.flipsOld, fn += r.flipsNew, lo += r.leaveOld, ln += r.leaveNew, st += r.steps;
                if (r.maxErrOld > eo) eo = r.maxErrOld;
                if (r.maxErrNew > en) en = r.maxErrNew;
            }
        printf("aisteptime_test: #290 replay (102 ticks/s, +-12 %% frames, 4 %% hitches, closing 8.5..12.5 cm/u, thr 6, mode 0x18, "
               "%d steps): class flips old %d -> new %d; 'leaving' while closing old %d -> new %d; worst length error old %.0f %% "
               "-> new %.0f %%\n",
               st, fo, fn, lo, ln, eo * 100.0, en * 100.0);
        CHECK(fo >= 50 && fn * 5 <= fo, "flips old %d new %d (want >= 5x fewer)", fo, fn);
        CHECK(ln * 5 <= lo, "leaving-while-closing old %d new %d", lo, ln);
        CHECK(en < 0.15, "measured length error %.3f", en);
        // smoothing (alpha 0.5) lags behind a hitch step, whose d covers the long frame: worse than none, hence kAlpha = 1
        int fn5 = 0, fo5 = 0;
        for (uint64_t seed = 1; seed <= 4; ++seed) {
            const Res r = Replay(seed * 104729, 102.0, 0.12, 0.04, 9.0, 6, 0x18, 0.5f, 3000);
            fn5 += r.flipsNew, fo5 += r.flipsOld;
        }
        printf("aisteptime_test: same replay with an EMA (alpha 0.5, v 9): flips old %d -> new %d (not used)\n", fo5, fn5);
        // the AI step called up to +-2 ms apart inside its tick (worker scheduling): still far fewer flips
        int fnj = 0, foj = 0;
        for (uint64_t seed = 1; seed <= 4; ++seed) {
            const Res r = Replay(seed * 15485863, 102.0, 0.12, 0.04, 9.0, 6, 0x18, T::kAlpha, 3000, 0.002);
            fnj += r.flipsNew, foj += r.flipsOld;
        }
        printf("aisteptime_test: call-time jitter +-2 ms (v 9): flips old %d -> new %d\n", foj, fnj);
        CHECK(fnj * 2 <= foj, "jittery calls flips old %d new %d", foj, fnj);
        // near the threshold (v 7.5): integer cm noise flips both; reported only
        int fne = 0, foe = 0;
        for (uint64_t seed = 1; seed <= 4; ++seed) {
            const Res r = Replay(seed * 31337, 102.0, 0.12, 0.04, 7.5, 6, 0x18, T::kAlpha, 3000);
            fne += r.flipsNew, foe += r.flipsOld;
        }
        printf("aisteptime_test: at the threshold edge (v 7.5, integer cm noise): flips old %d -> new %d (not asserted)\n", foe, fne);
        // a steady enemy (v 0) at a calm 102 ticks/s: no class noise either way
        const Res calm = Replay(99, 102.0, 0.0, 0.0, 0.0, 6, 0x7B21, T::kAlpha, 2000);
        CHECK(calm.flipsNew == 0, "steady enemy flips %d", calm.flipsNew);
    }

    // ---- class site on the dumps ----
    CheckDump("D:/nioh3-re/exe-dlc2-day1/Nioh3.dump.exe");
    CheckDump("D:/nioh3-re/exe-dlc2-30002/Nioh3.dump.exe");
    CheckDump("D:/nioh3-re/exe-dlc3-30101/Nioh3.dump.exe", 0x5F5035, 0x1AF0);

    printf(g_fail ? "aisteptime_test: %d FAILED\n" : "aisteptime_test: PASS\n", g_fail);
    return g_fail ? 1 : 0;
}
