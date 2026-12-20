// report_state_calc_test.cpp - crash_guards/report_state_calc.h: ctx key names, beat freshness and the report section text.
#include <cstdio>
#include <cstring>
#include "../../crash_guards/report_state_calc.h"

static int fails = 0;
#define CHECK(c) do { if (!(c)) { ++fails; fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main() {
    using namespace report_state;
    char k[48];
    CHECK(KeyOf(kTrBeat, k, sizeof k) && !strcmp(k, "report.tr.beat"));
    CHECK(KeyOf(kBrInMatch, k, sizeof k) && !strcmp(k, "report.br.in_match"));
    CHECK(KeyOf(kTrSlot0 + 2 * kSlotFields + kHpMax, k, sizeof k) && !strcmp(k, "report.tr.s2.hpmax"));
    CHECK(KeyOf(kTrSlot0 + (N3_REPORT_TR_SLOT_MAX - 1) * kSlotFields + kCfg, k, sizeof k) && !strcmp(k, "report.tr.s7.cfg"));
    CHECK(!KeyOf(kCount, k, sizeof k));
    for (int i = 0; i < kCount; ++i) { CHECK(KeyOf(i, k, sizeof k)); CHECK(strlen(k) <= 47); }
    CHECK(IndexOf("report.br.version") == kBrVersion && IndexOf("report.tr.version") == kTrVersion && IndexOf("nope") < 0);
    CHECK(BeatOf(kBrVersion) == kBrBeat && BeatOf(kTrVersion) == kTrBeat);
    VersionText(10506, true, k, sizeof k); CHECK(!strcmp(k, "1.5.6"));
    VersionText(4942, false, k, sizeof k); CHECK(!strcmp(k, "4942"));
    VersionText(0, true, k, sizeof k); CHECK(!k[0]);
    CHECK(Fresh(10000, 14000) && !Fresh(10000, 16000) && !Fresh(0, 100) && !Fresh(90000, 100));

    char out[2048];
    Format(nullptr, false, 0, out, sizeof out);
    CHECK(strstr(out, "Nioh3Training: not loaded") && strstr(out, "Nioh3BossRematch: not loaded"));

    int64_t v[kCount] = {};
    Format(v, true, 50000, out, sizeof out);  // Core, no beats: both not running
    CHECK(strstr(out, "Nioh3Training: not loaded (no report beat)") && strstr(out, "Nioh3BossRematch: not loaded (no report beat)"));

    v[kTrBeat] = 49000; v[kTrVersion] = 228; v[kTrMode] = 1; v[kTrActive] = 3; v[kTrSlots] = 2;
    int64_t* s1 = v + kTrSlot0 + 1 * kSlotFields;
    s1[kChr] = 0x1234ABCD; s1[kLive] = 1; s1[kHp] = 500; s1[kHpMax] = 1000; s1[kKi] = 40; s1[kKiMax] = 80;
    s1[kCfg] = 1 | 0 << 1 | 75 << 8 | 100 << 20;
    v[kBrBeat] = 49500; v[kBrInMatch] = 1; v[kBrVersion] = 10506;
    Format(v, true, 50000, out, sizeof out);
    CHECK(strstr(out, "Training version 228, session Boss Match, active bits 3"));
    CHECK(strstr(out, "summoned boss B: chr 0x1234ABCD HP 500/1000 Ki 40/80 live 1, infHP 1 infKi 0 HP% 75 Ki% 100"));
    CHECK(!strstr(out, "summoned boss A"));
    CHECK(strstr(out, "FIGHT lines in Nioh3Training.log"));
    CHECK(strstr(out, "Boss Rematch version 1.5.6, in match 1"));

    s1[kChr] = 0;
    Format(v, true, 50000, out, sizeof out);
    CHECK(strstr(out, "summoned bosses: none (2 slots)"));

    char tiny[16];
    Format(v, true, 50000, tiny, sizeof tiny);  // truncates, stays terminated
    CHECK(strlen(tiny) < sizeof tiny);

    if (fails) { fprintf(stderr, "%d FAILED\n", fails); return 1; }
    puts("report_state_calc_test: ALL PASSED");
    return 0;
}
