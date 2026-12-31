// rush_phases_test.cpp - Boss Rush's difficulty tiers and Modifiers on the Combat tool's real speed timer: phase lengths, no phase twice in
// a row, the mean boss speed, and only the chosen mode's phases. The configs are Boss Rush's own (bossrush_difficulty_calc.h); the timer is
// reached through the seam in shared/tests/contract_seams.h, so neither module compiles the other's file.
// Built and run by mod/tests/contracts/run_contract_tests.py.
#include <cstdio>
#include <cstring>
#include "bossrush/bossrush_ident.h"
#include "common/boss_run/bossrush_calc.h"
#include "common/boss_run/bossrush_fight_calc.h"
#include "shared/tests/contract_seams.h"
static int checks = 0, fails = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
using namespace brush;

int main() {
    {   // the speeds of the events per tier, with either way of kFeelTier: the t13 feel, up from there with the clear steps of the grooves (27 December), never over 185 %
        static const int up[3][3] = {{88, 128, 158}, {83, 133, 165}, {80, 148, 185}}, half[3] = {94, 113, 129};
        for (int feel = kDiffVeteran; feel <= kDiffDemon; ++feel) for (int t = kDiffVeteran; t <= kDiffNightmare; ++t) for (int k = 1; k <= 3; ++k) {
            const N3RushCfg c = BuildRushCfg(DiffModsAt(t, feel), 0, 1); const int want = t < feel ? half[k - 1] : up[t == kDiffNightmare ? 2 : t - feel][k - 1], got = CombatRushEventPct(&c, k);
            if (got != want) std::printf("feel %d tier %d event %d: %d %%, expected %d %%\n", feel, t, k, got, want);
            CHECK(got == want && got <= 185);
            const N3RushCfg last = BuildRushCfg(DiffModsAt(t, feel), 40, 1); const int l = CombatRushEventPct(&last, k); CHECK((l > got || l == 185) && l <= 185); }   // a late boss of a long run
    }
    {   // the menu's speed rows show what he plays, for every value a row can have and every base speed
        static const int row[4] = {0, kMSlowPct, kMFastPct, kMOdPct};
        for (int base = 100; base <= 130; base += 5) for (int k = 1; k <= 3; ++k) for (int v = ModInfo(row[k]).lo; v <= ModInfo(row[k]).hi; ++v) {
            for (int press = 0; press <= 100; press += 5) { Mods m = DiffMods(kDiffNightmare); m.v[kMBaseSpd] = base; m.v[kMChance] = press; m.v[row[k]] = v; const N3RushCfg c = BuildRushCfg(m, 0, 1); CHECK(ModShown(m, row[k]) == CombatRushEventPct(&c, k)); } }
        const Mods n = DiffMods(kDiffNightmare); const Mods d = DiffMods(kDiffDemon), v = DiffMods(kDiffVeteran);
        CHECK(ModShown(n, kMSlowPct) == 80 && ModShown(n, kMFastPct) == 148 && ModShown(n, kMOdPct) == 185 && ModShown(d, kMFastPct) == 133 && ModShown(d, kMOdPct) == 165 && ModShown(v, kMSlowPct) == 88 && ModShown(v, kMFastPct) == 128 && ModShown(v, kMOdPct) == 158);
        for (int f : {(int)kMSlowW, (int)kMSlowPct, (int)kMEnrage}) CHECK(!ModIdle(n, f) == (f != kMEnrage) && ModIdle(d, f) && !ModIdle(v, f)); CHECK(!ModIdle(n, kMFastPct) && !ModIdle(n, kMOdW));
        // the pressure row stops at 0, 60, 65 .. 85; an older value in between shows what it plays as
        Mods m = n; m.v[kMChance] = 0; int stops = 0; for (int last = -1; m.v[kMChance] != last; ++stops) { last = m.v[kMChance]; m.v[kMChance] = ModStep(m, kMChance, 1); } CHECK(stops == 7 && m.v[kMChance] == 85);
        for (int i = 0; i < 6; ++i) m.v[kMChance] = ModStep(m, kMChance, -1); CHECK(m.v[kMChance] == 0 && ModStep(m, kMChance, -1) == 0);
        m.v[kMChance] = 40; CHECK(ModShown(m, kMChance) == 60 && ModStep(m, kMChance, 1) == 65 && ModStep(m, kMChance, -1) == 0); m.v[kMChance] = 100; CHECK(ModShown(m, kMChance) == 85 && ModStep(m, kMChance, 1) == 85);
    }
    { const N3RushCfg dc = BuildRushCfg(DiffMods(kDiffDefault), 0, 1); CHECK(CombatRushSpeedStock(&dc)); }  // test11: Default = stock speed
    {   // test11 phases (user 02:11 'were fast for a bit / were slower for a bit'): per tier, 200 x 400 s on the real stepper. Faster /
        // slower phases 6-10 s, overdrive 4-6 s, normal phases 6-12 s, never the same non-normal phase twice in a row (no normal between
        // two events never happens either), and the mean boss speed within 3.5 points of test10's (106.2 / 118.8 / 127.6 %, sim).
        static const double wasMean[3] = {111.4, 114.1, 116.8};  // 2026-12-25: Veteran is t13's Nightmare, the others go up (this timer is only the fallback, the events above play). Before: 102 / 106 / 112, rhythm2 (sim, D:\uo-scratch\rhythm2): was 104.0 / 115.4 / 124.7 before the bag, od cooldown 32 s, Nightmare fast 150 %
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
            std::printf("phases tier %d: mean speed %.1f %% (expected %.1f), fast/slow %llu..%llu ms, overdrive %llu..%llu ms, normal %llu..%llu ms\n", t, mean, wasMean[t],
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
    {   // the rhythm on the boss's attacks, with Boss Rush's own tiers: a boss that attacks every 0.7 - 2.5 s. Each mode plays its kinds only,
        // Default never changes, the harder tier has the wider swing, and the mean stays close to the timed phases' above.
        double mean[4] = {0, 0, 0, 0}; int lo[4], hi[4];
        for (int t = kDiffDefault; t <= kDiffNightmare; ++t)
            for (int mode = 0; mode < kModeCount; ++mode) {
                const N3RushCfg c = BuildRushCfgMode(DiffMods(t), 0, 11, mode);
                int seen[8] = {0}, l = 999, h = 0; double sum = 0, n = 0;
                for (uint32_t seed = 1; seed <= 20; ++seed) {
                    CombatRushReset(seed * 7919u); int kind = 0; uint64_t row = 1, next = 1500; uint32_t r = seed;
                    for (uint64_t ms = 0; ms < 240000; ms += 50) {
                        if (ms >= next) { ++row; r = r * 1103515245u + 12345u; next = ms + 700 + (r >> 8) % 1800; }
                        const int p = CombatRushBeat(&c, ms, 100 - (int)(ms / 2400), row, 50, &kind);
                        ++seen[kind & 7]; sum += p; ++n; if (p < l && p != 6) l = p; if (p > h) h = p;  // 6 = an attack held for a moment at its start (rush_beat.h N3BT_HELD_PCT)
                    }
                }
                const bool on = t != kDiffDefault;
                CHECK((seen[N3R_FAST] > 0) == (on && (mode == kModeMixed || mode == kModeFast)));
                CHECK((seen[N3R_SLOW] > 0) == (on && (mode == kModeMixed || mode == kModeSlow)));  // Mixed: what follows his heavy attack's last blow
                CHECK((seen[N3R_OD] > 0) == (on && (mode == kModeMixed || mode == kModeOd)) && l >= 40 && h <= 200);
                if (mode == kModeMixed) { mean[t] = sum / n; lo[t] = l; hi[t] = h; }
            }
        for (int t = 0; t < 4; ++t) std::printf("beats tier %d: mean speed %.1f %%, %d .. %d %%\n", t, mean[t], lo[t], hi[t]);
        // 2026-12-24: 130 -> 133 and 145 -> 152 (measured 130.2 and 149.1): the slow heavy attack no longer pulls the mean down and the calm start is one wave only; the top stays 200
        CHECK(lo[0] == 100 && hi[0] == 100 && mean[1] < 153 && mean[2] < 158 && mean[3] < 161 && mean[1] < mean[2] && mean[2] < mean[3]);
        CHECK(lo[1] < lo[2] && lo[2] < lo[3] && hi[3] <= 200);  // 2026-12-25: harder = his slower attacks are less slow (was: a wider swing). The waves are not played any more, rush_event.h is
    }
    std::printf("rush_phases: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
