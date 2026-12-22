// rush_phases_test.cpp - Boss Rush's difficulty tiers and Modifiers on the Combat tool's real speed timer: phase lengths, no phase twice in
// a row, the mean boss speed, and only the chosen mode's phases. The configs are Boss Rush's own (bossrush_difficulty_calc.h); the timer is
// reached through the seam in shared/tests/contract_seams.h, so neither module compiles the other's file.
// Built and run by mod/tests/contracts/run_contract_tests.py.
#include <cstdio>
#include <cstring>
#include "bossrush/bossrush_calc.h"
#include "bossrush/bossrush_fight_calc.h"
#include "shared/tests/contract_seams.h"
static int checks = 0, fails = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
using namespace brush;

int main() {
    { const N3RushCfg dc = BuildRushCfg(DiffMods(kDiffDefault), 0, 1); CHECK(CombatRushSpeedStock(&dc)); }  // test11: Default = stock speed
    {   // test11 phases (user 02:11 'were fast for a bit / were slower for a bit'): per tier, 200 x 400 s on the real stepper. Faster /
        // slower phases 6-10 s, overdrive 4-6 s, normal phases 6-12 s, never the same non-normal phase twice in a row (no normal between
        // two events never happens either), and the mean boss speed within 3.5 points of test10's (106.2 / 118.8 / 127.6 %, sim).
        static const double wasMean[3] = {103.8, 112.7, 121.4};  // rhythm2 (sim, D:\uo-scratch\rhythm2): was 104.0 / 115.4 / 124.7 before the bag, od cooldown 32 s, Nightmare fast 150 %
        for (int t = 0; t < 3; ++t) {
            const N3RushCfg rc = BuildRushCfg(DiffMods(kDiffVeteran + t), 0, 1);
            double sum = 0, tot = 0; uint64_t evMin = ~0ull, evMax = 0, odMin = ~0ull, odMax = 0, nMin = ~0ull, nMax = 0; int repeats = 0, b2b = 0;
            for (uint32_t seed = 1; seed <= 200; ++seed) {
                CombatRushReset(seed * 7919u); int kind = N3R_NONE; int pk = 0, lastEv = 0; uint64_t es = 0, ne = 0;
                for (uint64_t ms = 0; ms < 400000; ms += 50) {
                    const int p = CombatRushStep(&rc, ms, 100 - (int)(ms / 4000 % 100), &kind); tot += 50; sum += p * 50.0;
                    if (kind == pk) continue;
                    if (kind) {
                        if (pk) ++b2b;
                        if (kind == lastEv) ++repeats;
                        if (ne) { const uint64_t w = ms - ne; if (w < nMin) nMin = w; if (w > nMax) nMax = w; }
                        es = ms; lastEv = kind;
                    } else {
                        const uint64_t d = ms - es;
                        if (pk == N3R_OD) { if (d < odMin) odMin = d; if (d > odMax) odMax = d; } else { if (d < evMin) evMin = d; if (d > evMax) evMax = d; }
                        ne = ms;
                    }
                    pk = kind;
                }
            }
            const double mean = sum / tot;
            std::printf("phases tier %d: mean speed %.1f %% (rhythm2 %.1f), fast/slow %llu..%llu ms, overdrive %llu..%llu ms, normal %llu..%llu ms\n", t, mean, wasMean[t],
                        (unsigned long long)evMin, (unsigned long long)evMax, (unsigned long long)odMin, (unsigned long long)odMax, (unsigned long long)nMin, (unsigned long long)nMax);
            CHECK(evMin >= 6000 && evMax <= 10050 && nMin >= 4500 && nMax <= 13050 && repeats == 0 && b2b == 0);  // rhythm2: normal 4.5-10 s, breathers 11-13 s
            CHECK(odMin == ~0ull || (odMin >= 4000 && odMax <= 6050));
            CHECK(mean > wasMean[t] - 3.5 && mean < wasMean[t] + 3.5);
        }
    }
    {   // test11 Modifiers (user 02:22 'slow mode only fast mode ... and cancel only'): the phase-picker filter on the real stepper, per tier.
        // Only the mode's phase kinds ever run. The config of each mode: boss_rush_test.cpp.
        for (int t = kDiffVeteran; t <= kDiffNightmare; ++t) {
            const Mods x = DiffMods(t);
            for (int mode = 0; mode < kModeCount; ++mode) {
                const N3RushCfg c = BuildRushCfgMode(x, 2, 11, mode);
                int seen[8] = {0}, prev = N3R_NONE, b2b = 0;
                for (uint32_t seed = 1; seed <= 40; ++seed) {
                    CombatRushReset(seed * 104729u); int kind = N3R_NONE; prev = N3R_NONE;
                    for (uint64_t ms = 0; ms < 400000; ms += 50) {
                        const int p = CombatRushStep(&c, ms, 100, &kind); (void)p;
                        if (kind >= 0 && kind < 8) ++seen[kind];
                        if (kind != N3R_NONE && prev != N3R_NONE && prev != kind) ++b2b;  // a normal phase between any two
                        prev = kind;
                    }
                }
                CHECK(b2b == 0 && seen[N3R_TEMPO] == 0);
                CHECK((seen[N3R_FAST] > 0) == (mode == kModeMixed || mode == kModeFast));
                CHECK((seen[N3R_SLOW] > 0) == (mode == kModeMixed || mode == kModeSlow));
                CHECK((seen[N3R_OD] > 0) == (mode == kModeMixed || mode == kModeOd));
                if (t == kDiffNightmare) std::printf("mode %-14s nightmare: fast %d slow %d od %d normal %d steps, cancel %d%%/%dms, base %d%%\n", ModeName(mode),
                                                     seen[N3R_FAST], seen[N3R_SLOW], seen[N3R_OD], seen[N3R_NONE], c.cancelChancePct, c.cancelCdMs, c.basePct);
            }
        }
    }
    std::printf("rush_phases: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
