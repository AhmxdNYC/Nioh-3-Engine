// code_ready_body.h - a mod's real wait for unpacked code (WaitDecrypted, cut out of its source by _code_ready.py into
// wait_decrypted.inc) on a made-up game image that is unpacked piece by piece, then the real Verify and the real lookups over the
// mod's own address table. Time is virtual. The including test has the mod's rvas_gen.h and pattern scanner and defines kNeed: the
// addresses that must be found (v2.02 RVAs), and VERIFY: 1 = the mod calls Verify right after the wait, which makes a miss final.
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

static uint32_t g_now = 1000;  // virtual ms
static void Advance(uint32_t ms);
#define GetTickCount() ((DWORD)g_now)
#define Sleep(ms) Advance(ms)
#include "../pattern_skip.h"
#define PSkip_NoteAddr(...) ((void)0)  // no report line
#define GAMERVA_MOD_NAME "test"
#include "../gamerva_impl.h"
#include "../code_ready.h"

static uintptr_t g_base = 0;
#include "wait_decrypted.inc"

enum { kImg = 0x400000, kText = 0x1000, kLen = 0x3F0000, kNeedN = sizeof kNeed / sizeof kNeed[0] };
static uint8_t *g_img, *g_plain;
static uint32_t g_rnd = 12345;
static uint32_t Rnd() { g_rnd ^= g_rnd << 13; g_rnd ^= g_rnd >> 17; g_rnd ^= g_rnd << 5; return g_rnd; }
struct Piece {
    uint32_t at, from, to;  // unpacked at this ms of the case
};
static std::vector<Piece> g_plan;
static uint32_t g_t0 = 0;
static void Advance(uint32_t ms) {
    g_now += ms;
    for (Piece& p : g_plan)
        if (p.to && g_now - g_t0 >= p.at) {
            memcpy(g_img + kText + p.from, g_plain + p.from, p.to - p.from);
            p.to = 0;
        }
}
static void Plant(uint32_t at, const char* pat) {
    gamerva::Pat p;
    gamerva::Parse(pat, p);
    for (size_t i = 0; i < p.n; ++i) g_plain[at + i] = p.m[i] ? p.b[i] : 0;
}
static const char* PatternOf(uint32_t rva) {
    for (const auto& d : gamerva::rvas::kDefs)
        if (d.rva == rva) return d.pattern;
    std::printf("FAIL: %X is not in the table\n", rva);
    std::exit(1);
}

static int g_bad = 0;
#define CHECK(c) do { if (!(c)) { std::printf("  FAIL %s: %s (line %d)\n", what, #c, __LINE__); ++g_bad; } } while (0)

// The start of the mod. gone = this check spot is not in the game (-1: all are). wantWhy: gamerva::g_missWhy afterwards.
static void Case(const char* what, std::vector<Piece> plan, int gone, uint32_t minMs, uint32_t maxMs, bool found, const char* wantWhy) {
    // code-like filler, no pattern can be in it (every second byte is 05)
    for (uint32_t i = 0; i < kLen; ++i) g_plain[i] = (i & 1) ? 0x05 : (Rnd() & 0x300) ? 0x00 : (uint8_t)(Rnd() >> 9);
    // the order of the real code: first spot, the old spots and what the mod needs, last spot
    static const char* const kOld[] = {
        "48 83 CB FF 44 8B CB FF 15 ?? ?? ?? ?? 48 8B 8F 80 05 00 00 48 8D 54 24 30",
        "83 FA 1E 74 18 83 FA 3C 74 0C 83 FA 78 75 14 66 C7 41 1D 01 00 C3",
        "48 83 EC 28 E8 ?? ?? ?? ?? 45 33 C0 84 C0 75 10 85 D2 B0 01 41 0F 48 D0 89 91 4C 42 00 00",
    };
    const uint32_t spot[] = {0x20123, 0x260123, 0x3C0123};
    for (int i = 0; i < codeready::kSpotN; ++i)
        if (i != gone) Plant(spot[i], codeready::kSpots[i]);
    Plant(0x40123, kOld[0]);
    Plant(0x60123, kOld[1]);  // = the table's 1334980
    Plant(0x2A0123, kOld[2]);
    for (int i = 0; i < kNeedN; ++i) {
        const uint32_t r = kNeed[i];
        if (r == 0x1334980) continue;
        const bool gt = r >= 0x23D8178 && r <= 0x23D81A3;  // Group Think's three patterns overlap in the game too
        Plant(gt ? 0x210123 + (r - 0x23D8178) : 0x228123 + 0x10000 * i, PatternOf(r));
    }

    for (uint32_t i = 0; i < kLen; ++i) g_img[kText + i] = (uint8_t)(Rnd() >> 11);
    auto* d = (IMAGE_DOS_HEADER*)g_img;
    auto* nt = (IMAGE_NT_HEADERS64*)(g_img + 0x80);
    d->e_magic = IMAGE_DOS_SIGNATURE;
    d->e_lfanew = 0x80;
    nt->Signature = IMAGE_NT_SIGNATURE;
    nt->FileHeader.NumberOfSections = 1;
    nt->FileHeader.SizeOfOptionalHeader = sizeof(IMAGE_OPTIONAL_HEADER64);
    nt->FileHeader.TimeDateStamp = 0x7F000000;  // no build anyone knows
    nt->OptionalHeader.SizeOfImage = kImg;
    auto* s = IMAGE_FIRST_SECTION(nt);
    s->VirtualAddress = kText;
    s->Misc.VirtualSize = kLen;
    s->Characteristics = IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_READ;

    namespace g = gamerva;
    g::g_exec.clear();
    for (auto& c : g::g_cache) c = 0;
    for (auto& c : g::g_miss) c = 0;
    g::g_settled = false;
    g::g_sampleId = 0;
    g::g_missWhy = nullptr;
    g_base = (uintptr_t)g_img;
    g_now += 100000;
    g_t0 = g_now;
    g_plan = plan;
    Advance(0);
    g::Init(g_base, false, nullptr);
    WaitDecrypted();
    const uint32_t ms = g_now - g_t0;
#if VERIFY
    g::Verify();  // from here on a miss is final
    Advance(5000);
#endif
    int have = 0;
    for (uint32_t r : kNeed) have += Grva(r) != 0;
    std::printf("%s: started after %u ms, %d of %d addresses, reason: %s\n", what, ms, have, (int)kNeedN, g::g_missWhy ? g::g_missWhy : "-");
    CHECK(ms >= minMs && ms <= maxMs);
    CHECK(found ? have == kNeedN : have == 0);
    CHECK(wantWhy ? g::g_missWhy && !strcmp(g::g_missWhy, wantWhy) : !g::g_missWhy);
    // what the features log: their own reason only when the code was unpacked
    CHECK(!strcmp(g::MissWhy("another patch or build"), wantWhy ? wantWhy : "another patch or build"));
    const char* line = g::SitesWhy(true, 0x1234, 2);
    CHECK(wantWhy ? strstr(line, wantWhy) != nullptr : line[strlen(line) - 1] == ')');
}

int main() {
    g_img = (uint8_t*)VirtualAlloc(nullptr, kImg, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    g_plain = (uint8_t*)std::malloc(kLen);
    if (!g_img || !g_plain) return 2;
    const char* const some = "another game version, or code not unpacked yet";
    Case("unpacked before the mod starts", {{0, 0, kLen}}, -1, 200, 200, true, nullptr);
    Case("first part early, the rest 1.5 s later", {{500, 0, 0x200000}, {2000, 0x200000, kLen}}, -1, 2200, 2450, true, nullptr);
    Case("last part early, the rest 1.5 s later", {{500, 0x290000, kLen}, {2000, 0, 0x290000}}, -1, 2200, 2450, true, nullptr);
    Case("first spot gone on this game version", {{0, 0, kLen}}, 0, 3200, 3450, true, some);
    Case("middle spot gone on this game version", {{0, 0, kLen}}, 1, 3200, 3450, true, some);
    Case("last spot gone on this game version", {{0, 0, kLen}}, 2, 3200, 3450, true, some);
    Case("never unpacked", {}, -1, 60000, 60500, false, "code not unpacked yet");
    std::printf("%s\n", g_bad ? "FAILED" : "ALL PASSED");
    return g_bad != 0;
}
