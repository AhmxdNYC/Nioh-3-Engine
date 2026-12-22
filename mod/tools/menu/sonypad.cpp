// sonypad.cpp - hide a PlayStation pad from the game while the mod menu is open (GitHub #223). See sonypad.h / sonypad_core.h.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../../shared/gamerva.h"

#include <cstdint>
#include <cstring>

#include "sonypad.h"
#include "sonypad_core.h"
#include "../../shared/pattern_skip.h"  // #163749: report line when a byte check turns a feature off
#include "../../shared/freeze_guard.h"

namespace sonypad {
namespace {

// ---- v2.02 (RVAs; patches.json site SNY1, verified by tests\test_patterns.py) ----
constexpr uint32_t kSite = 0x435016;    // PadPollDevices 434E18: E8 rel32 -> ScePadReadState (the only caller)
constexpr uint32_t kCallee = 0xAE56F0;  // ScePadReadState(int handle, ScePadData* out): 0 = ok, 0x8092xxxx = SCE_PAD_ERROR_*
// around the site: mov ecx,[rbx-20h] ; lea rdx,[r15+8] ; call ScePadReadState ; test eax,eax ; je rel8 (DLC2: rdi->rbx, jne->je)
const uint8_t kBefore[] = {0x8B, 0x4B, 0xE0, 0x49, 0x8D, 0x57, 0x08};
const uint8_t kAfter[] = {0x85, 0xC0, 0x74};
// ScePadReadState head: mov [rsp+8],rbx ; push rdi ; sub rsp,20h ; cmp byte [rip+x],0 (library initialised)
const uint8_t kCalleeHead[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x80, 0x3D};

using ReadState_t = int (*)(int, uint8_t*);
void (*g_log)(const char*, ...) = nullptr;
bool (*g_menuOpen)() = nullptr;
ReadState_t g_orig = nullptr;
volatile long g_blanked = 0;
volatile long g_logged = 0;

struct Slot {
    int handle = -1;
    sonypad_core::Latch latch;
};
Slot g_slots[8];  // the input worker thread is the only caller (one read per open handle per input frame)

sonypad_core::Latch& LatchFor(int h) {
    for (Slot& s : g_slots)
        if (s.handle == h) return s.latch;
    for (Slot& s : g_slots)
        if (s.handle == -1 || !s.latch.on) {
            s.handle = h;
            s.latch = {};
            return s.latch;
        }
    return g_slots[0].latch;
}

int ReadState(int handle, uint8_t* data) {
    const int r = g_orig(handle, data);
    if (r != 0 || !data) return r;
    bool open = false;
    __try {
        open = g_menuOpen && g_menuOpen();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        open = false;
    }
    sonypad_core::Latch& l = LatchFor(handle);
    if (!open && !l.on) return r;
    if (sonypad_core::Filter(data, open, l) != sonypad_core::kPassed) {
        InterlockedIncrement(&g_blanked);
        if (!InterlockedExchange(&g_logged, 1) && g_log)
            g_log("SonyPad: mod menu open - PlayStation pad (game HID path, handle %d) hidden from the game: no buttons, left stick "
                  "centred, triggers released, right stick live (GitHub #223)", handle);
    }
    return r;
}

uint8_t* AllocIn(uintptr_t from, uintptr_t to, size_t size) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uintptr_t g = si.dwAllocationGranularity;
    MEMORY_BASIC_INFORMATION mbi;
    for (uintptr_t a = (from + g - 1) & ~(g - 1); a < to;) {
        if (!VirtualQuery((void*)a, &mbi, sizeof(mbi))) break;
        const uintptr_t rb = (uintptr_t)mbi.BaseAddress, re = rb + mbi.RegionSize;
        if (mbi.State == MEM_FREE) {
            const uintptr_t c = (rb + g - 1) & ~(g - 1);
            if (c >= from && c + size <= re && c + size <= to)
                if (void* p = VirtualAlloc((void*)c, size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE)) return (uint8_t*)p;
        }
        if (re <= a) break;
        a = re;
    }
    return nullptr;
}
uint8_t* AllocNear(uintptr_t lo, uintptr_t hi, size_t size) {
    const uintptr_t reach = 0x7FF00000ull - (hi - lo);
    if (uint8_t* p = AllocIn(hi, hi + reach, size)) return p;
    return AllocIn(lo > reach + 0x10000 ? lo - reach : 0x10000, lo, size);
}

// One interlocked 8- or 16-byte compare-exchange (same scheme as autocont.cpp). 435016..43501A fits one 16-byte word.
bool PatchAtomic(uint8_t* p, const uint8_t* bytes, size_t len) {
    const uintptr_t a = (uintptr_t)p, w8 = a & ~uintptr_t(7), w16 = a & ~uintptr_t(15);
    const bool fit8 = a + len <= w8 + 8, fit16 = a + len <= w16 + 16;
    if (!fit8 && !fit16) return false;
    void* win = fit8 ? (void*)w8 : (void*)w16;
    const size_t wlen = fit8 ? 8 : 16;
    codepatch::PageUnlock page(win, wlen);
    if (!page) return false;
    bool ok = false;
    if (fit8) {
        volatile LONG64* q = (volatile LONG64*)w8;
        const LONG64 cur = *q;
        LONG64 nw = cur;
        memcpy((uint8_t*)&nw + (a - w8), bytes, len);
        ok = InterlockedCompareExchange64(q, nw, cur) == cur;
    } else {
        volatile LONG64* q = (volatile LONG64*)w16;
        alignas(16) LONG64 cur[2] = {q[0], q[1]};
        LONG64 nw[2] = {cur[0], cur[1]};
        memcpy((uint8_t*)nw + (a - w16), bytes, len);
        ok = _InterlockedCompareExchange128(q, nw[1], nw[0], cur) != 0;
    }
    page.Close();
    FlushInstructionCache(GetCurrentProcess(), win, wlen);
    return ok;
}

bool Same(uintptr_t at, const uint8_t* b, size_t n) {
    __try {
        return memcmp((const void*)at, b, n) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

}  // namespace

long BlankedReads() { return g_blanked; }

bool Start(const StartInfo& info) {
    g_log = info.log;
    g_menuOpen = info.menuOpen;
    if (!g_log || !info.base || !g_menuOpen || !info.owner || g_orig) return false;
    uint8_t* site = (uint8_t*)(info.base + Grva(kSite));
    const uintptr_t callee = info.base + Grva(kCallee);
    if ((uintptr_t)site == info.base || callee == info.base) {  // Grva 0: pattern missing on this game build
        g_log("SonyPad: not installed (pad read call not found on this game build)");
        PSkip_Off(info.owner, "SonyPad", nullptr);
        return false;
    }
    const uint32_t siteRva = (uint32_t)((uintptr_t)site - info.base), calleeRva = (uint32_t)(callee - info.base);
    int32_t rel = 0;
    if (!Same((uintptr_t)site - sizeof(kBefore), kBefore, sizeof(kBefore)) || !Same((uintptr_t)site + 5, kAfter, sizeof(kAfter)) ||
        !Same(callee, kCalleeHead, sizeof(kCalleeHead)) || site[0] != 0xE8) {
        g_log("SonyPad: not installed (pad read call bytes differ - another patch or build)");
        PSkip_Off(info.owner, "SonyPad", nullptr);
        return false;
    }
    memcpy(&rel, site + 1, 4);
    if ((uintptr_t)(site + 5 + rel) != callee) {
        g_log("SonyPad: not installed (the pad read call goes to %p, not ScePadReadState - another mod hooks it)", (void*)(site + 5 + rel));
        return false;
    }
    const auto* dos = (const IMAGE_DOS_HEADER*)info.base;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(info.base + dos->e_lfanew);
    uint8_t* page = AllocNear(info.base, info.base + nt->OptionalHeader.SizeOfImage, 4096);
    if (!page) {
        g_log("SonyPad: not installed (no executable page within 2 GB of the image)");
        return false;
    }
    // jmp qword [rip+0] ; dq ReadState - a bare jump: no frame of its own, the unwinder sees the game's call then ReadState
    page[0] = 0xFF;
    page[1] = 0x25;
    memset(page + 2, 0, 4);
    const uint64_t target = (uint64_t)(uintptr_t)&ReadState;
    memcpy(page + 6, &target, 8);
    FlushInstructionCache(GetCurrentProcess(), page, 14);
    const intptr_t d = (intptr_t)page - (intptr_t)(site + 5);
    if (d < INT32_MIN || d > INT32_MAX) {
        g_log("SonyPad: not installed (stub out of rel32 reach)");
        VirtualFree(page, 0, MEM_RELEASE);
        return false;
    }
    g_orig = reinterpret_cast<ReadState_t>(callee);
    uint8_t nb[5] = {0xE8, 0, 0, 0, 0};
    const int32_t nrel = (int32_t)d;
    memcpy(nb + 1, &nrel, 4);
    if (!PatchAtomic(site, nb, 5)) {
        g_log("SonyPad: not installed (site write failed)");
        g_orig = nullptr;
        VirtualFree(page, 0, MEM_RELEASE);
        return false;
    }
    g_log("SonyPad: installed (PadPollDevices %X -> ScePadReadState %X): while the mod menu is open a PlayStation pad read through "
          "the game's HID path is hidden from the game like the XInput pad (GitHub #223)", siteRva, calleeRva);
    return true;
}

}  // namespace sonypad
