// boss_rhythm_test.cpp - without the boss rhythm nothing of it is left, and what a difficulty sets besides stays
#include <cstdio>
#include <cstring>
#include "../boss_rhythm.h"
static int bad, n;
#define CHECK(x) do { ++n; if (!(x)) { ++bad; std::printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
static bool Beat(const N3RushCfg& c) { return c.chancePct > 0 && c.fastW + c.slowW + c.odW > 0; }  // the Combat tool's N3BeatOn
int main() {
    for (int t = 0; t < 4; ++t) {
        const N3RushCfg with = rhythm::CfgOf(t, true, 7), c = rhythm::CfgOf(t, false, 7); N3RushCfg s = c;
        CHECK(N3RushSanitize(&s) && !std::memcmp(&s, &c, sizeof s) && c.on);
        CHECK(!Beat(c) && c.basePct == rhythm::SpeedOf(t) && c.recoveryPct == 100 && c.kiPct == 100);
        CHECK(c.dmgPct == with.dmgPct && c.hpPct == with.hpPct && Beat(with) == (t > 0));
        if (t) CHECK(rhythm::SpeedOf(t) > rhythm::SpeedOf(t - 1) && c.dmgPct > rhythm::CfgOf(t - 1, false, 7).dmgPct);
    }
    CHECK(std::strstr(rhythm::kName, rhythm::kShort + 7) && std::strstr(rhythm::kNote, rhythm::kName) && !std::strncmp(rhythm::kHelp, N3_RHYTHM_BETA, std::strlen(N3_RHYTHM_BETA)) && std::strlen(rhythm::kHelp) < 239);
    std::printf("%s: %d of %d failed\n", bad ? "FAILED" : "ok", bad, n);
    return bad != 0;
}
