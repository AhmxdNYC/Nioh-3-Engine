// code_ready_body.h - a mod's real wait for unpacked code (WaitDecrypted, cut out of its source by _code_ready.py into
// wait_decrypted.inc) on the made-up image of code_ready_image.h, then the real Verify and the real lookups over the mod's own address
// table. The including test has the mod's rvas_gen.h and pattern scanner and defines kNeed: the addresses that must be found (v2.02
// RVAs), and VERIFY: 1 = the mod calls Verify right after the wait, which makes a miss final.
#include "code_ready_image.h"
#define GAMERVA_MOD_NAME "test"
#include "../gamerva_impl.h"

// Core, as far as a wait uses it: the first place a pattern is at
static uintptr_t CoreScan(const char* pattern) {
    gamerva::Pat p;
    const uint8_t* hit = nullptr;
    return gamerva::Parse(pattern, p) && gamerva::Scan(p, &hit) >= 1 ? (uintptr_t)hit : 0;
}
static const struct { uintptr_t (*sig_scan)(const char*); } kCore = {CoreScan}, *const g_core = &kCore;
#define GetTickCount64() ((ULONGLONG)g_now)
#ifdef WORKER_START  // the lines of the mod's worker up to its Verify, not only its WaitDecrypted
#include "wait_helpers.inc"
static void StartMod() {
#include "wait_decrypted.inc"
}
#else
#include "wait_decrypted.inc"
#endif

static const char* PatternOf(uint32_t rva) {
    for (const auto& d : gamerva::rvas::kDefs)
        if (d.rva == rva) return d.pattern;
    std::printf("FAIL: %X is not in the table\n", rva);
    std::exit(1);
}
static int Needed() { return (int)(sizeof kNeed / sizeof kNeed[0]); }
static void PlantNeeds() {
    // the order of the real code: first spot, the old spots and what the mod needs, last spot
    static const char* const kOld[] = {
        "48 83 CB FF 44 8B CB FF 15 ?? ?? ?? ?? 48 8B 8F 80 05 00 00 48 8D 54 24 30",
        "83 FA 1E 74 18 83 FA 3C 74 0C 83 FA 78 75 14 66 C7 41 1D 01 00 C3",
        "48 83 EC 28 E8 ?? ?? ?? ?? 45 33 C0 84 C0 75 10 85 D2 B0 01 41 0F 48 D0 89 91 4C 42 00 00",
    };
    Plant(0x40123, kOld[0]);
    Plant(0x60123, kOld[1]);  // = the table's 1334980
    Plant(0x2A0123, kOld[2]);
#ifdef OLD_SPOT
    Plant(0x140123, OLD_SPOT);  // the one spot older versions of this mod waited for
#endif
    for (int i = 0; i < Needed(); ++i) {
        const uint32_t r = kNeed[i];
        if (r == 0x1334980) continue;
        const bool gt = r >= 0x23D8178 && r <= 0x23D81A3;  // Group Think's three patterns overlap in the game too
        Plant(gt ? 0x210123 + (r - 0x23D8178) : 0x228123 + 0x10000 * i, PatternOf(r));
    }
}
static void Start() {
    namespace g = gamerva;
    g::g_exec.clear();
    for (auto& c : g::g_cache) c = 0;
    for (auto& c : g::g_miss) c = 0;
    g::g_settled = false;
    g::g_sampleId = 0;
    g::g_missWhy = nullptr;
#ifdef WORKER_START
    StartMod();
#else
    g::Init(g_base, false, nullptr);
    WaitDecrypted();
#endif
#if VERIFY && !defined(WORKER_START)
    g::Verify();  // from here on a miss is final
#endif
}
static int Found() {
#if VERIFY
    Advance(5000);  // a miss is final, however much is unpacked later
#endif
    int have = 0;
    for (uint32_t r : kNeed) have += Grva(r) != 0;
    return have;
}
static void CheckMod(const char* what, const char* wantWhy) {
    namespace g = gamerva;
    CHECK(wantWhy ? g::g_missWhy && !strcmp(g::g_missWhy, wantWhy) : !g::g_missWhy);
    // what the features log: their own reason only when the code was unpacked
    CHECK(!strcmp(g::MissWhy("another patch or build"), wantWhy ? wantWhy : "another patch or build"));
    const char* line = g::SitesWhy(true, 0x1234, 2);
    CHECK(wantWhy ? strstr(line, wantWhy) != nullptr : line[strlen(line) - 1] == ')');
}
