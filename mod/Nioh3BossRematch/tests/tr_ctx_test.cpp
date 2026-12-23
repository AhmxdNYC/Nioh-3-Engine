// tr_ctx_test.cpp - G-br: Boss Rematch reads Training only through Core ctx keys (boss_rematch/tr_ctx_calc.h) and writes its fight
// events through ctx (shared/match_fight_ctx_calc.h). Also a source contract: no non-trip Nioh3Training_* name is left in Boss Rematch.
// Built and run by build.bat (cwd mod/Nioh3BossRematch).
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include "../../boss_rematch/tr_ctx_calc.h"
#include "../../shared/match_fight_ctx_calc.h"
#include "rematch_src.h"

static int g_n, g_bad;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main() {
    std::map<std::string, int64_t> kv;
    auto get = [&](const char* k, int64_t d) { auto it = kv.find(k); return it == kv.end() ? d : it->second; };
    // ---- TrCtxRead ----
    {
        TrCtx t = TrCtxRead(get, 100000);  // Training never published (off / not installed)
        CHECK(!t.fresh && t.mode == 0 && t.active == 0 && t.bosses == 0);
        kv[N3_REPORT_TR_BEAT] = 99000; kv[N3_REPORT_TR_MODE] = 2; kv[N3_REPORT_TR_ACTIVE] = 3; kv[N3_REPORT_TR_SLOTS] = 3;
        kv["report.tr.s0.chr"] = 307259; kv["report.tr.s1.chr"] = 0; kv["report.tr.s2.chr"] = 947280;
        t = TrCtxRead(get, 100000);
        CHECK(t.fresh && t.mode == 2 && t.active == 3 && t.bosses == 2);
        t = TrCtxRead(get, 99000 + N3_REPORT_FRESH_MS + 1);  // Training turned off: its last values are stale, not a session
        CHECK(!t.fresh && t.mode == 0 && t.active == 0 && t.bosses == 0);
        kv[N3_REPORT_TR_MODE] = 7; kv[N3_REPORT_TR_SLOTS] = 99; kv[N3_REPORT_TR_ACTIVE] = 0xFF;
        t = TrCtxRead(get, 100000);
        CHECK(t.fresh && t.mode == 0 && t.active == 3 && t.bosses == 2);  // bad mode = none; slots capped at N3_REPORT_TR_SLOT_MAX
        kv[N3_REPORT_TR_BEAT] = 500000;  // a beat from the future (clock reset): not fresh
        CHECK(!TrCtxRead(get, 100000).fresh);
    }
    // ---- match fight events ----
    {
        N3MfEvent e{N3MF_START, 1, N3MfRowHex("R1CBC"), 0x1CBC, 123456};
        const N3MfEvent u = N3MfUnpack(N3MfPack(&e), e.placement);
        CHECK(u.phase == N3MF_START && u.mode == 1 && u.row == 0x1CBC && u.mission == 0x1CBC && u.placement == 123456);
        CHECK(N3MfRowHex("R15FF") == 0x15FF && N3MfRowHex("r15FF") == 0 && N3MfRowHex("XEnki") == 0 && N3MfRowHex("R") == 0 &&
              N3MfRowHex("R12345") == 0 && N3MfRowHex(nullptr) == 0 && N3MfRowHex("") == 0 && N3MfRowHex("R00a1") == 0xA1);
        char id[8];
        N3MfRowId(0x15FF, id); CHECK(!strcmp(id, "R15FF"));
        N3MfRowId(0xA1, id); CHECK(!strcmp(id, "R00A1"));
        N3MfRowId(0, id); CHECK(!id[0]);
        const N3MfEvent big{N3MF_QUIT, 3, 0, 0xFFFFFFFFu, 0};
        const N3MfEvent b2 = N3MfUnpack(N3MfPack(&big), 0);
        CHECK(b2.phase == N3MF_QUIT && b2.mode == 3 && b2.row == 0 && b2.mission == 0xFFFFFFFFu);
        CHECK(N3MfNext(-1, 5) == 0 && N3MfNext(5, 5) == 0 && N3MfNext(5, 6) == 6 && N3MfNext(5, 4) == 0);
        CHECK(N3MfNext(0, 20) == 20 - N3MF_RING + 1 && N3MfNext(12, 20) == 13);
        char k[32]; N3MfKey(k, N3MF_EV_FMT, 9); CHECK(!strcmp(k, "match.fight.e1"));
    }
    // ---- source contract: Boss Rematch names no non-trip Training export (G-br; the trip ones are the Trips tool's / C's) ----
    {
        auto slurp = [](const char* p) { std::ifstream f(p, std::ios::binary); std::stringstream ss; ss << f.rdbuf(); return ss.str(); };
        const std::string rem = RematchSource("../boss_rematch"), log = slurp("../boss_rematch/bosslog.cpp");
        CHECK(!rem.empty() && !log.empty());
        for (const char* w : {"Nioh3Training_SessionMode", "Nioh3Training_SessionActive", "Nioh3Training_SlotCount", "Nioh3Training_SlotChr",
                              "Nioh3Training_SetIdleHold", "Nioh3Training_SetMoveAllowed", "Nioh3Training_SetRepeatGap", "Nioh3Training_SummonSlot",
                              "Nioh3Training_FightMark", "Nioh3Training_FightToken", "Nioh3Training_FightConfirmWin", "Nioh3Training_SetDeathCfg",
                              "Nioh3Training_GetDeathCfg", "Nioh3Training_SetNoFinisher", "Nioh3Training_GetNoFinisher", "Nioh3Training_SetTuning",
                              "Nioh3Training_GetTuning", "Nioh3Training_GetAutoRetry", "Nioh3Training_SetAutoRetry", "Nioh3Training_PracticeStat",
                              "Nioh3Training_BossHasRealm", "Nioh3Training_DarkRealmEnterNow", "Nioh3Training_SetPlacementHpPct", "Nioh3Training_GetSlotStance",
                              "Nioh3Training_SetSlotStance"})
            CHECK(rem.find(w) == std::string::npos && log.find(w) == std::string::npos);
    }
    printf("tr_ctx_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad ? 1 : 0;
}
