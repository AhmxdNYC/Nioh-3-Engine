// coreguard.cpp - a soul core item without a soul core row takes the game's own skip path (GitHub #307 / #308). See coreguard.h.
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <tlhelp32.h>

#include <cstdint>
#include <cstring>
#include <vector>

#include "../Nioh3EngineFix/src/patcher.h"
#include "../shared/codepatch.h"
#include "../shared/pattern_skip.h"
#include "coreguard.h"

namespace coreguard {
namespace {

constexpr size_t kSiteLen = 7;  // movzx r32, word [rax+0Ch] (4) ; movzx edx, r16 (3)
constexpr size_t kBlock = 0x60, kSlotCont = 0x48, kSlotSkip = 0x50;

struct Def {
    const char* name;
    const char* pattern;
    uint8_t siteOff;     // the replaced instructions, from the pattern start
    uint8_t skipRel;     // where the skip target is: the rel32 of the game's own branch (0 = the target is at skipAt)
    uint8_t skipAt;
    uint8_t itemReg[5];  // movzx ecx, word [item register]
    uint8_t itemLen;
};

// clang-format off
constexpr Def kDefs[kNumSites] = {
    // cmp eax,9 ; jne skip (not a soul core) ... call row ; movzx ebx,[rax+0Ch]. r15 = the inventory record.
    {"shrine soul core list",
     "83 F8 09 0F 85 ?? ?? ?? ?? 45 8A F2 8D 58 FF 45 8B C2 45 8D 4A 01 48 8B 0D ?? ?? ?? ?? 41 8A D0 E8 ?? ?? ?? ?? 48 85 C0 74 10 "
     "49 8B 4F 28 48 39 48 28 45 0F B6 F6 45 0F 44 F1 45 03 C1 44 3B C3 72 D4 0F B7 4D 6F E8 ?? ?? ?? ?? 0F B7 58 0C 0F B7 D3 E8",
     0x4B, 5, 0, {0x41, 0x0F, 0xB7, 0x0F}, 4},
    // mov r12,rax ; test rax,rax ; jne +11h ; [no item: sound, return] ; movzx ecx,[rax] ; call row ; movzx ebx,[rax+0Ch]
    {"shrine enhance confirm",
     "4C 8B E0 48 85 C0 75 11 33 D2 B9 ?? ?? ?? ?? E8 ?? ?? ?? ?? E9 ?? ?? ?? ?? 0F B7 08 E8 ?? ?? ?? ?? 0F B7 58 0C 0F B7 D3 E8",
     0x21, 0, 8, {0x41, 0x0F, 0xB7, 0x0C, 0x24}, 5},
    // test r12,r12 ; je skip (no item) ; movzx ecx,[r12] ; call row ; movzx edi,[rax+0Ch]
    {"shrine core level panel",
     "4D 85 E4 0F 84 ?? ?? ?? ?? 41 0F B7 0C 24 E8 ?? ?? ?? ?? 0F B7 78 0C 0F B7 D7 E8",
     0x13, 5, 0, {0x41, 0x0F, 0xB7, 0x0C, 0x24}, 5},
    // the same with ebx
    {"shrine core detail panel",
     "4D 85 E4 0F 84 ?? ?? ?? ?? 41 0F B7 0C 24 E8 ?? ?? ?? ?? 0F B7 58 0C 0F B7 D3 E8",
     0x13, 5, 0, {0x41, 0x0F, 0xB7, 0x0C, 0x24}, 5},
};
// clang-format on

LogFn g_log = nullptr;
SiteInfo g_site[kNumSites];
volatile LONG g_skipped = 0;
constexpr int kMaxIds = 16;
volatile LONG g_ids[kMaxIds] = {};  // item id + 1 of every core already logged

// Called from the caves on a null row, in place of the game code that would have faulted (volatile registers are free there).
void __fastcall OnNull(uint32_t itemId, uint32_t site) {
    InterlockedIncrement(&g_skipped);
    const LONG v = (LONG)itemId + 1;
    for (int i = 0; i < kMaxIds; ++i) {
        const LONG was = InterlockedCompareExchange(&g_ids[i], v, 0);
        if (was == v) return;  // this core is logged already
        if (was) continue;
        if (g_log)
            g_log("COREGUARD: soul core item %X skipped (%s): the game has no soul core data for it and would have crashed (#307). "
                  "How it got into this save is not proven; nothing in the save is changed",
                  itemId, kDefs[site].name);
        return;
    }
}

struct Write {
    uint8_t* at;
    uint8_t bytes[kSiteLen];
    unsigned len;
};

void BuildCave(uint8_t* c, int i, const SiteInfo& s) {
    memset(c, 0xCC, kBlock);
    size_t n = 0;
    auto put = [&](std::initializer_list<uint8_t> b) { for (uint8_t x : b) c[n++] = x; };
    auto jmpSlot = [&](size_t slot) {  // jmp [rip+slot]
        put({0xFF, 0x25});
        const int32_t d = (int32_t)(slot - (n + 4));
        memcpy(c + n, &d, 4);
        n += 4;
    };
    put({0x48, 0x85, 0xC0, 0x74, 0x0D});  // test rax,rax ; jz null
    memcpy(c + n, s.at, kSiteLen);        // the original two instructions
    n += kSiteLen;
    jmpSlot(kSlotCont);
    memcpy(c + n, kDefs[i].itemReg, kDefs[i].itemLen);  // null: movzx ecx, word [item]
    n += kDefs[i].itemLen;
    put({0xBA, (uint8_t)i, 0, 0, 0, 0x48, 0xB8});  // mov edx, site ; mov rax, OnNull
    const uint64_t fn = (uint64_t)(uintptr_t)&OnNull;
    memcpy(c + n, &fn, 8);
    n += 8;
    put({0xFF, 0xD0});  // call rax (the host frame has its call area: the replaced code calls too)
    jmpSlot(kSlotSkip);
    memcpy(c + kSlotCont, &s.cont, 8);
    memcpy(c + kSlotSkip, &s.skip, 8);
}

}  // namespace

const SiteInfo& Site(int i) { return g_site[i]; }
long Skipped() { return g_skipped; }

int Start(uintptr_t base, LogFn log) {
    g_log = log;
    for (SiteInfo& s : g_site) s = {};
    if (!base || !log) return 0;
    uint8_t* const img = (uint8_t*)base;
    const std::vector<patcher::Range> exec = patcher::ExecRanges(img);
    auto inCode = [&](const uint8_t* p) {
        for (const patcher::Range& r : exec)
            if (p >= r.p && p < r.p + r.n) return true;
        return false;
    };
    SiteInfo found[kNumSites];
    int n = 0;
    for (int i = 0; i < kNumSites; ++i) {
        const Def& d = kDefs[i];
        patcher::Pattern p;
        uint8_t* hit = nullptr;
        const int hits = patcher::ParsePattern(d.pattern, p) ? patcher::FindPattern(p, exec, &hit) : 0;
        if (hits == 1) {
            uint8_t* skip = hit + d.skipAt;
            if (d.skipRel) {
                int32_t rel;
                memcpy(&rel, hit + d.skipRel, 4);
                skip = hit + d.skipRel + 4 + rel;
            }
            if (inCode(skip)) {
                found[i] = {hit + d.siteOff, hit + d.siteOff + kSiteLen, skip};
                ++n;
                continue;
            }
        }
        log("COREGUARD: %s left alone (%s)", d.name, hits == 0 ? "code pattern not found" : hits > 1 ? "code pattern not unique" : "branch target outside the game code");
        PSkip_Off("EngineFix", d.name, nullptr);
    }
    if (!n) return 0;
    uint8_t* const page = patcher::AllocNearDownFirst(base, base + patcher::Nt(img)->OptionalHeader.SizeOfImage, 0x1000);
    Write w[kNumSites];
    int nw = 0;
    bool ok = page != nullptr;
    for (int i = 0; ok && i < kNumSites; ++i) {
        if (!found[i].at) continue;
        uint8_t* cave = page + kBlock * i;
        BuildCave(cave, i, found[i]);
        int32_t rel;
        ok = patcher::Rel32(found[i].at + 5, cave, &rel);
        Write& x = w[nw++];
        x = {found[i].at, {0xE9, 0, 0, 0, 0, 0x90, 0x90}, (unsigned)kSiteLen};
        memcpy(x.bytes + 1, &rel, 4);
    }
    DWORD old = 0;
    ok = ok && VirtualProtect(page, 0x1000, PAGE_EXECUTE_READ, &old) && codepatch::FrozenWrite<kNumSites>(w, nw);
    if (!ok) {  // the page stays allocated: a partly written jump may still lead there
        log("COREGUARD: not installed (the game code could not be patched)");
        return 0;
    }
    for (int i = 0; i < kNumSites; ++i) g_site[i] = found[i];
    log("COREGUARD: installed at %d of %d places (list +%X): a soul core the game has no data for is skipped instead of crashing (#307)", n,
        (int)kNumSites, found[kList].at ? (unsigned)(found[kList].at - img) : 0u);
    return n;
}

}  // namespace coreguard
