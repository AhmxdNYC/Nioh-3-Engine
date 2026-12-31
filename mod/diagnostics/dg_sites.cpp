// dg_sites.cpp - see dg_sites.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>
#include <cstdio>
#include <cstring>

#include "../shared/codepatch.h"
#include "../shared/gamerva.h"
#include "../shared/pattern_skip.h"
#include "dg_scan.h"
#include "dg_sites.h"
#include "jt.h"

extern "C" {  // jt.asm
void caveJtJob();
void caveJtWait();
void caveJtWake1();
void caveJtWakeAll();
}

namespace dgsites {
namespace {

struct Check {
    const char* what;
    const char* pattern;
};
constexpr Check kMarkerCode[] = {
    {"GfxBeginMarker 1D3AD8: cmp [rcx+2A62h],bl - record flag (never written by the game)",
     "38 99 62 2A 00 00"},
    {"GfxEndMarker entry: cmp byte [rcx+2A62h],0",
     "80 B9 62 2A 00 00 00"},
    {"SynBeginEvent 113E64: cmp [rcx+542h],r14b - replay flag (SynCtx = g+10h)",
     "44 38 B1 42 05 00 00"},
    {"SynBeginEvent: call [rax+1C8h] = ID3D12GraphicsCommandList::BeginEvent(colour, UTF-16 name, bytes)",
     "FF 90 C8 01 00 00 48 8B 8C"},
    {"SynTokEndEvent 113FC8: cmp byte [rcx+542h],0",
     "80 B9 42 05 00 00 00 74 3D"},
    {"SynTokEndEvent: call [rax+1D0h] = EndEvent",
     "80 B9 42 05 00 00 00 74 3D 83 B9 58 24 00 00 00 74 05 E8 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? 48 85 C9 74 13 48 "
     "8B 01 48 8B 93 80 05 00 00 48 83 C4 20 5B 48 FF 60 08 48 8B 8B 80 05 00 00 48 8B 01 FF 90 D0 01 00 00"},
    {"second EndEvent path 113F70: cmp byte [rcx+542h],0",
     "80 B9 42 05 00 00 00 48"},
    {"113F70: call [rax+1D0h] = EndEvent",
     "48 8B D9 74 3D 83 B9 58 24 00 00 00 74 05 E8 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? 48 85 C9 74 13 48 8B 01 48 8B "
     "93 80 05 00 00 48 83 C4 20 5B 48 FF 60 08 48 8B 8B 80 05 00 00 48 8B 01 FF 90 D0 01 00 00"},
    {"tok 0xA0 handler: the engine's own replay-flag setter (from the stream; nothing emits it)",
     "44 88 81 42 05 00 00"},
    {"SynBeginEvent: name -> UTF-16, list = [SynCtx+580h], Size = 2 x length, Metadata = colour",
     "48 83 CB FF 44 8B CB FF 15 ?? ?? ?? ?? 48 8B 8F 80 05 00 00 48 8D 54 24 30 48 8B 01 48 FF C3 66 44 39 34 5A "
     "75 F6 44 8D 0C 1B 8B D6 4C 8D 44 24 30"},
    {"113F70: EndEvent on [SynCtx+580h]",
     "CC 40 53 48 83 EC 20 80 B9 42 05 00 00 00 48 8B D9 74 3D 83 B9 58 24 00 00 00 74 05 E8 ?? ?? ?? ?? 48 8B 0D "
     "?? ?? ?? ?? 48 85 C9 74 13 48 8B 01 48 8B 93 80 05 00 00 48 83 C4 20 5B 48 FF 60 08 48 8B 8B 80 05 00 00 48 "
     "8B 01"},
    {"SynTokEndEvent: EndEvent on [SynCtx+580h]",
     "00 74 3D 83 B9 58 24 00 00 00 74 05 E8 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? 48 85 C9 74 13 48 8B 01 48 8B 93 80 "
     "05 00 00 48 83 C4 20 5B 48 FF 60 08 48 8B 8B 80 05 00 00 48 8B 01"},
};

// functions jt.cpp reads job fields of (offsets in its comments)
constexpr Check kJobCode[] = {
    {"JT: JobNodeExecute (inner callback = vfunc +8 of [[job+48h]+28h], read by jt.cpp)",
     "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 41 54 41 56 48 83 EC 20 45 33 E4 4C 8D 71 38 33 C0 48 8B D9 "
     "F0 45 0F B1 26 48 8B 51 08 8B E8 8B F0 48 8B BA 40 04 00 00 81 E5 00 00 00 80 75 6D 48 8B 49 48 48 8B 51 28 "
     "48 85 D2 74 0A 4C 8B C3 E8 ?? ?? ?? ?? EB 38 48 3B 5F 18 75 32 48 8B D3 48 8B CF E8 ?? ?? ?? ?? 84 C0 74 12 "
     "BA 00 00 00 80 49 8B CE 44 8B C2 E8 ?? ?? ?? ?? EB 4F 33 C0 F0 45 0F B1 26 8B E8 8B F0 81 E5 00 00 00 80 81 "
     "E6 FF FF FF 00 4C 8B C7 FF C6 8B D5 87 73 34 83 4B 24 01 48 8B CB E8 ?? ?? ?? ?? EB 22 4C 8B C7 8B D5 E8 ?? "
     "?? ?? ?? 48 8B CB E8 ?? ?? ?? ?? 48 8D 4F 48 BA FF FF 0F 00 E8 ?? ?? ?? ?? 33 C0 48 8B 5C 24 40 48 8B 6C 24 "
     "48 48 8B 74 24 50 48 83 C4 20 41 5E 41 5C 5F C3"},
    {"JT: JobInvokeTimed (the callback call cb vfunc +8)",
     "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 41 56 41 57 48 83 EC 20 48 8B 79 38 45 33 F6 49 8B F0 48 8B "
     "DA 48 85 FF 0F 84 ?? ?? ?? ?? E8 ?? ?? ?? ?? 4C 8B 0B 48 8B D6 48 8B CB 48 8B E8 41 FF 51 08 E8 ?? ?? ?? ?? "
     "48 8B F0 45 8D 7E 01 41 8B DE EB 08 33 C9 FF 15 ?? ?? ?? ?? 33 C0 F0 44 0F B1 3F 74 09 41 03 DF 84 DB 75 F0 "
     "EB E6 48 8B 4F 20 48 2B F5 48 B8 CD CC CC CC CC CC CC CC 48 F7 E1 48 C1 EA 03 48 8D 04 92 48 03 C0 48 2B C8 "
     "8B C1 48 89 74 C7 30 48 3B 77 10 77 3E 48 3B 77 18 72 3E 4C 01 7F 20 85 C9 74 21 41 8B C7 F0 44 0F B1 37 48 "
     "8B 5C 24 40 48 8B 6C 24 48 48 8B 74 24 50 48 83 C4 20 41 5F 41 5E 5F C3 48 8B CF E8 ?? ?? ?? ?? F2 0F 11 47 "
     "28 EB D0 48 89 77 10 EB BC 48 89 77 18 EB BC"},
    {"JT: JobParallelForSplit head (fn +50h, range [+70h,+74h), grain +78h, split while grain < range)",
     "48 8B C4 48 89 58 10 48 89 70 18 48 89 78 20 55 41 54 41 55 41 56 41 57 48 8D A8 48 FF FF FF 48 81 EC 90 01 "
     "00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 85 80 00 00 00 44 8B 79 7C BF 01 00 00 00 48 8B F1 44 84 FF 0F 85 "
     "?? ?? ?? ?? 41 8B C7 0B C7 89 41 7C 4C 8B 71 40 48 8B 41 38 4C 8B 51 50 44 8B 61 78 44 8B 6E 74 41 8B DD 4D "
     "8B 0E 4D 8B 46 08 4D 8B 5E 10 49 8B 56 18 48 89 45 A8 8B 41 64 89 44 24 68 8B 41 68 89 44 24 6C 8B 41 6C 8B "
     "49 70 2B D9 4C 89 4C 24 60 4C 89 45 80 4C 89 5D 88 48 89 54 24 50 4C 89 54 24 58 89 44 24 70 89 4C 24 48 89 "
     "5C 24 44 44 3B E3 0F 82 ?? ?? ?? ?? 48 8B 46 08 33 FF 89 7D A0 44 8B F7 4C 8B 68 10 4C 89 6C 24 78 85 DB 0F "
     "84 ?? ?? ?? ?? 8B C3 44 03 F1 4F 8B 3C F0 4C 89 7D 18 4D 85 FF 0F 84 ?? ?? ?? ?? 47 8B 24 B3 45 85 E4 74 3F "
     "4D 85 D2 74 3A 48 85 D2 74 35 4E 8B 04 F2 4D 85 C0 74 2C 4D 85 C9 74 27 48 8D 05 ?? ?? ?? ?? 4C 3B D0 74 1B"},
    {"JT: ObjRangeJobSplitInvoke head (range [+48h,+4Ch), grain +50h)",
     "48 89 5C 24 20 55 56 57 41 54 41 55 41 56 41 57 48 83 EC 60 8B 41 50 48 8B F9 44 8B 71 48 4C 8B 69 38 4C 8B "
     "79 40 8B 49 54 89 8C 24 A0 00 00 00 8B 4F 4C 8B E9 41 2B EE 89 84 24 A8 00 00 00 89 8C 24 B0 00 00 00 3B C5 "
     "0F 82 ?? ?? ?? ?? 48 8B 47 08 48 8B 50 10 48 89 94 24 A8 00 00 00 85 ED 0F 84 ?? ?? ?? ?? 41 BC 01 00 00 00 "
     "49 8B 07 4C 8B 40 28 48 8D 05 ?? ?? ?? ?? 4C 3B C0 75 0D"},
};

enum SiteKind : uint8_t { kCall, kNopCall, kJump };  // e8 | 90 e8 | e9 90 90
struct Site {
    const char* name;
    const char* pattern;
    int at;  // the instruction inside the pattern
    SiteKind kind;
    uint8_t len;
    uint8_t orig[5];  // its fixed first bytes
    uint8_t nOrig;
    void (*cave)();
};
constexpr int kSites = 5;
const Site kJobSites[kSites] = {
    {"JTc", "48 8B CB FF D2 48 8B F0 33 C9 48 89 4B 08",
     0, kCall, 5, {0x48, 0x8B, 0xCB, 0xFF, 0xD2}, 5, caveJtJob},
    {"JTw", "48 83 C2 08 48 83 C1 08 45 33 C9 41 83 C8 FF FF 15 ?? ?? ?? ?? 85 C0 74 05",
     15, kNopCall, 6, {0xFF, 0x15}, 2, caveJtWait},
    {"JTx", "48 83 C2 08 48 83 C1 08 45 33 C9 FF 15 ?? ?? ?? ?? 85 C0 0F 95 C0",
     11, kNopCall, 6, {0xFF, 0x15}, 2, caveJtWait},
    {"JTn1", "CC 48 83 C1 08 48 FF 25 ?? ?? ?? ?? CC 48 83 EC 28 48 83 C2 08 48 83 C1 08 41 83 C8 FF FF 15",
     5, kJump, 7, {0x48, 0xFF, 0x25}, 3, caveJtWake1},
    {"JTn2", "CC 48 83 C1 08 48 FF 25 ?? ?? ?? ?? CC 48 83 C1 08 48 FF 25 ?? ?? ?? ?? CC 48 83 C1 08 48 FF 25 ?? ?? ?? ?? "
     "CC 48 83 EC 28",
     5, kJump, 7, {0x48, 0xFF, 0x25}, 3, caveJtWakeAll},
};

// the first check whose code is not there exactly once; nullptr = all found
template <int N>
const char* Missing(uintptr_t base, const Check (&c)[N]) {
    for (const Check& k : c)
        if (!dgscan::Unique(base, k.pattern)) return k.what;
    return nullptr;
}

struct Write {
    uint8_t* at;
    uint8_t bytes[7];
    unsigned len;
};

// The site's new bytes: a rel32 call / jump to `to` (the site's trampoline), padded with nops.
void Encode(const Site& s, uint8_t* at, const uint8_t* to, Write& w) {
    w.at = at;
    w.len = s.len;
    memset(w.bytes, 0x90, sizeof w.bytes);
    const int op = s.kind == kNopCall ? 1 : 0;
    w.bytes[op] = s.kind == kJump ? 0xE9 : 0xE8;
    const int32_t d = (int32_t)((intptr_t)to - (intptr_t)(at + op + 5));
    memcpy(w.bytes + op + 1, &d, 4);
}

}  // namespace

bool MarkerCodeOk(uintptr_t base, LogFn log, const char* key) {
    const char* miss = Missing(base, kMarkerCode);
    const uint32_t rTok = Grva(0x3C02220), rA5 = Grva(0x114024), rA6 = Grva(0x113FC8);
    if (miss) {
        log("GP: %s - not found by byte pattern on this game build%s", miss, gamerva::MissTail());
    } else if (!rTok || !rA5 || !rA6) {
        miss = "token table";
        log("GP: the marker token table / handlers were not found on this game build%s - GP off", gamerva::MissTail());
    } else {
        const uint64_t* tok = reinterpret_cast<const uint64_t*>(base + rTok);  // KtglTokenHandlerTable
        if (tok[0xA5] != base + rA5 || tok[0xA6] != base + rA6) {
            miss = "token handlers";
            log("GP: the marker token handlers (A5/A6) are not the engine's - GP off");
        }
    }
    if (miss) PSkip_Off("Diagnostics", "GP", key);
    log("GP: engine marker code %s (%d code checks, token table)", miss ? "NOT as expected - GP off" : "verified",
        (int)(sizeof kMarkerCode / sizeof kMarkerCode[0]));
    return !miss;
}

bool InstallJobTimer(uintptr_t base, const wchar_t* ini, LogFn log, int (*hookClaim)(uintptr_t, uint32_t, const char*)) {
    const char* miss = Missing(base, kJobCode);
    uint8_t* at[kSites] = {};
    for (int i = 0; i < kSites && !miss; ++i) {
        const uintptr_t a = dgscan::Unique(base, kJobSites[i].pattern);
        at[i] = a ? (uint8_t*)a + kJobSites[i].at : nullptr;
        if (!at[i] || memcmp(at[i], kJobSites[i].orig, kJobSites[i].nOrig) != 0) miss = kJobSites[i].name;
    }
    if (miss) {
        log("JT: %s - not found by byte pattern on this game build%s - job timer off", miss, gamerva::MissTail());
        PSkip_Off("Diagnostics", "JT", "JT");
        return false;
    }
    if (hookClaim)
        for (int i = 0; i < kSites; ++i)
            if (!hookClaim((uintptr_t)at[i], kJobSites[i].len, "Diagnostics")) {
                log("JT: site %s is owned by another module (Core hook ledger) - job timer off", kJobSites[i].name);
                return false;
            }
    jt::StartInfo ji;
    ji.log = log;
    ji.iniPath = ini;
    ji.base = (uint8_t*)base;
    if (!jt::Prepare(ji, at[1], at[2], at[3], at[4])) return false;
    const auto* nt = (const IMAGE_NT_HEADERS*)(base + ((const IMAGE_DOS_HEADER*)base)->e_lfanew);
    uint8_t* blk = codepatch::AllocNear(base, base + nt->OptionalHeader.SizeOfImage, 0x1000);
    if (!blk) {
        log("JT: no memory within reach of the game code - job timer off");
        return false;
    }
    Write w[kSites];
    for (int i = 0; i < kSites; ++i) {
        uint8_t* t = blk + i * 16;  // jmp [rip+0] ; address of the cave: every register as at the site
        const uint8_t jmp[6] = {0xFF, 0x25, 0, 0, 0, 0};
        const uint64_t cave = (uint64_t)(uintptr_t)kJobSites[i].cave;
        memcpy(t, jmp, sizeof jmp);
        memcpy(t + 6, &cave, sizeof cave);
        Encode(kJobSites[i], at[i], t, w[i]);
    }
    FlushInstructionCache(GetCurrentProcess(), blk, 0x1000);
    if (!codepatch::FrozenWrite<kSites>(w, kSites)) {
        log("JT: writing the sites failed - job timer off");
        return false;
    }
    log("JT: %d sites installed", kSites);
    jt::Start();
    return true;
}

}  // namespace dgsites
