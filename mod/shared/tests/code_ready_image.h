// code_ready_image.h - the made-up game image of the code_ready tests: it is unpacked piece by piece while a mod's own start code
// (cut out of its source by _code_ready.py) waits for it. Time is virtual: GetTickCount and Sleep are replaced here, so this comes
// before the mod's code. The including test defines the functions declared below, then has the cases and main() from here.
#pragma once
#include <windows.h>
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

static uint32_t g_now = 1000;  // virtual ms
static void Advance(uint32_t ms);
#define GetTickCount() ((DWORD)g_now)
#define Sleep(ms) Advance(ms)
#include "../pattern_skip.h"
#define PSkip_NoteAddr(...) ((void)0)  // no report lines
#define PSkip_NoteGroup(...) ((void)0)
#define PSkip_Off(...) ((void)0)
#include "../code_ready.h"

static void PlantNeeds();  // Plant() the bytes of every address the mod must find (and the spots its older versions waited for)
static void Start();       // forget all lookups, run the mod's own start code on g_img
static int Found();        // how many of Needed() addresses the mod has
static int Needed();
static void CheckMod(const char* what, const char* wantWhy);  // the reason the mod gives; null = none

#ifndef START_MS
#define START_MS 0  // the mod sleeps this long before it looks at the code: the cases are moved by it
#endif

static uintptr_t g_base = 0;
enum { kImg = 0x400000, kText = 0x1000, kLen = 0x3F0000 };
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
    for (; *pat; ++at) {
        g_plain[at] = *pat == '?' ? 0 : (uint8_t)std::strtoul(pat, nullptr, 16);
        for (pat += 2; *pat == ' ';) ++pat;
    }
}
static std::string g_log;  // what the mod wrote since Start()
static void LogV(const char* fmt, va_list a) {
    char b[512];
    std::vsnprintf(b, sizeof b, fmt, a);
    g_log += b;
    g_log += '\n';
}

static int g_bad = 0;
#define CHECK(c) do { if (!(c)) { std::printf("  FAIL %s: %s (line %d)\n", what, #c, __LINE__); ++g_bad; } } while (0)

// The start of the mod. gone = this check spot is not in the game (-1: all are). wantWhy: the reason for a missing address.
static void Case(const char* what, std::vector<Piece> plan, int gone, uint32_t minMs, uint32_t maxMs, bool found, const char* wantWhy) {
    for (Piece& p : plan) p.at += START_MS;
    minMs += START_MS, maxMs += START_MS;
    // code-like filler, no pattern can be in it (every second byte is 05)
    for (uint32_t i = 0; i < kLen; ++i) g_plain[i] = (i & 1) ? 0x05 : (Rnd() & 0x300) ? 0x00 : (uint8_t)(Rnd() >> 9);
    const uint32_t spot[] = {0x20123, 0x260123, 0x3C0123};
    for (int i = 0; i < codeready::kSpotN; ++i)
        if (i != gone) Plant(spot[i], codeready::kSpots[i]);
    PlantNeeds();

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

    g_base = (uintptr_t)g_img;
    g_now += 100000;
    g_t0 = g_now;
    g_plan = plan;
    g_log.clear();
    Advance(0);
    Start();
    const uint32_t ms = g_now - g_t0;
    const int have = Found();
    std::printf("%s: started after %u ms, %d of %d addresses\n%s", what, ms, have, Needed(), g_log.c_str());
    CHECK(ms >= minMs && ms <= maxMs);
    CHECK(found ? have == Needed() : have == 0);
    CheckMod(what, wantWhy);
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
#if START_MS
    Case("half unpacked when the mod looks", {{(uint32_t)-500, 0, 0x200000}, {1000, 0x200000, kLen}}, -1, 1200, 1450, true, nullptr);
#endif
    Case("never unpacked", {}, -1, 60000, 60500, false, "code not unpacked yet");
    std::printf("%s\n", g_bad ? "FAILED" : "ALL PASSED");
    return g_bad != 0;
}
