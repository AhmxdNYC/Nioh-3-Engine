// sc_hooks.cpp - Nioh3SoulCores: entry hooks (one thunk per site, several handlers), call-site retargets and the FormKey call
// override of the soul core form code (tools plan S25). The same thunks as Boss Rematch's hooks.cpp, this DLL's own copy, plus:
//   * every patch claims its bytes in the Core hook ledger first (HookClaim = core->hook_claim(site, len, "SoulCores")); a refused
//     claim writes nothing, logs once and turns that capability off (PSkip_Off). One owner per byte (rule 3).
//   * entry handlers run only while the Soul Cores mod flag is on (Core mod_flag); off = the thunk runs the original straight away.
// Thunk: push rcx, rdx, r8-r11; sub rsp 98h; save xmm0-5; Dispatch(rcx, rdx, r8, r9, entry rsp, slot*); restore; then the relocated
// head + jmp back (fresh site) or jmp to the other module's thunk (chained site, shared/hookchain.h HcChainHead).
#include "sc_addon.h"
#include "sc_sites_gen.h"
#include "../shared/hookchain.h"
#include "../shared/freeze_guard.h"

#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <intrin.h>

#if defined(__clang__) && defined(__x86_64__) && !defined(__CX16__)
extern "C" unsigned char _InterlockedCompareExchange128(volatile long long*, long long, long long, long long*) noexcept;
#endif

namespace addon {

namespace {

constexpr int kMaxSites = 48, kMaxHandlers = 4;
struct Slot {
    int site = -1;
    Handler h[kMaxHandlers] = {};
    int nh = 0;
    bool installed = false;
};
Slot g_slots[kMaxSites];
int g_nslots = 0;

uint8_t* g_thunks = nullptr;
size_t g_used = 0;
uint8_t* Rel32Dest(uint8_t* p, const uint8_t* bytes) {
    int32_t rel = 0;
    memcpy(&rel, bytes + 1, 4);
    return p + 5 + rel;
}
void ThunkDone(uint8_t* t, uint8_t* w) {
    FlushInstructionCache(GetCurrentProcess(), t, (size_t)(w - t));
    g_used += ((size_t)(w - t) + 15) & ~size_t(15);
}
bool Rel32To(const uint8_t* p, const uint8_t* t, int32_t& rel) {
    const intptr_t dd = (intptr_t)t - (intptr_t)(p + 5);
    if (dd < INT32_MIN || dd > INT32_MAX) return false;
    rel = (int32_t)dd;
    return true;
}
constexpr size_t kPage = 64 * 1024, kThunk = 224;

uint8_t* AllocIn(uintptr_t from, uintptr_t to) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uintptr_t g = si.dwAllocationGranularity;
    MEMORY_BASIC_INFORMATION mbi;
    for (uintptr_t a = (from + g - 1) & ~(g - 1); a < to;) {
        if (!VirtualQuery((void*)a, &mbi, sizeof(mbi))) break;
        const uintptr_t rb = (uintptr_t)mbi.BaseAddress, re = rb + mbi.RegionSize;
        if (mbi.State == MEM_FREE) {
            const uintptr_t c = (rb + g - 1) & ~(g - 1);
            if (c >= from && c + kPage <= re && c + kPage <= to)
                if (void* p = VirtualAlloc((void*)c, kPage, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE)) return (uint8_t*)p;
        }
        if (re <= a) break;
        a = re;
    }
    return nullptr;
}
bool Thunks() {
    if (g_thunks) return true;
    const uintptr_t lo = g_img.base, hi = g_img.end;
    const uintptr_t reach = 0x7FF00000ull - (hi - lo);
    g_thunks = AllocIn(hi, hi + reach);
    if (!g_thunks) g_thunks = AllocIn(lo > reach + 0x10000 ? lo - reach : 0x10000, lo);
    return g_thunks != nullptr;
}

// Windows x64 supports CMPXCHG16B; emit the instruction here (Zig's generic x64 target would call an incompatible helper).
#if defined(__clang__) && defined(__x86_64__)
__attribute__((target("cx16")))
#endif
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
bool PatchSpin(uint8_t* p, const uint8_t* bytes, size_t len) {  // straddles 16 bytes: park the head, write the tail, then the head
    static const uint8_t spin[2] = {0xEB, 0xFE};
    const codepatch::FreezeGuard guard;  // over all three steps
    if (!guard) return false;
    uint8_t orig[2] = {p[0], p[1]};
    if (len < 3 || !PatchAtomic(p, spin, 2)) return false;
    codepatch::PageUnlock page(p + 2, len - 2);
    if (!page) {
        PatchAtomic(p, orig, 2);
        return false;
    }
    memcpy(p + 2, bytes + 2, len - 2);
    page.Close();
    FlushInstructionCache(GetCurrentProcess(), p, len);
    return PatchAtomic(p, bytes, 2);
}
bool Patch(uint8_t* p, const uint8_t* bytes, size_t len) { return PatchAtomic(p, bytes, len) || PatchSpin(p, bytes, len); }

uint64_t Dispatch(uint64_t a, uint64_t b, uint64_t c, uint64_t d, const uint64_t* sp, Slot* s) {
    if (!ModOn()) return 0;  // Soul Cores turned off on the Mods page: pass straight through
    for (int i = 0; i < s->nh; ++i) s->h[i](a, b, c, d, sp);
    return 0;
}

// 0 ok, else a reason
const char* InstallSlot(Slot& s) {
    const sites::Def& d = sites::kDefs[s.site];
    uint8_t* p = (uint8_t*)Site(d.name);
    if (!p) return "unresolved";
    if (!Thunks()) return "no executable page within 2 GB";
    if (g_used + kThunk > kPage) return "thunk page full";
    if (d.head < 5 || d.head > 16) return "head length";
    // the stock head comes from the site pattern (head starts at pattern byte d.offset; tokens are "XX " = 3 chars)
    uint8_t stock[16] = {};
    for (unsigned k = 0; k < d.head; ++k) {
        const char* tok = d.pattern;
        for (unsigned j = 0; j < d.offset + k && *tok; ++j) tok += tok[2] ? 3 : 2;
        if (!tok[0]) return "head runs past the site pattern";
        if (tok[0] == '?') return "head pattern has a wildcard";
        auto hex = [](char c) { return (uint8_t)(c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10); };
        stock[k] = (uint8_t)(hex(tok[0]) << 4 | hex(tok[1]));
    }
    if (!HookClaim((uintptr_t)p, d.head, d.name)) return "bytes held by another mod (Core hook ledger)";
    uint8_t* t = g_thunks + g_used;
    uint8_t* w = t;
    auto put = [&](std::initializer_list<uint8_t> b) {
        for (uint8_t x : b) *w++ = x;
    };
    auto put64 = [&](uint64_t v) {
        memcpy(w, &v, 8);
        w += 8;
    };
    put({0x51, 0x52, 0x41, 0x50, 0x41, 0x51, 0x41, 0x52, 0x41, 0x53});  // push rcx, rdx, r8, r9, r10, r11
    put({0x48, 0x81, 0xEC, 0x98, 0x00, 0x00, 0x00});                    // sub rsp,98h (16-aligned at the call)
    for (uint8_t i = 0; i < 6; ++i) put({0xF3, 0x0F, 0x7F, (uint8_t)(0x44 | (i << 3)), 0x24, (uint8_t)(0x30 + 0x10 * i)});  // movdqu [rsp+30h+i*10h],xmm_i
    put({0x48, 0x8D, 0x84, 0x24, 0xC8, 0x00, 0x00, 0x00});  // lea rax,[rsp+0C8h] = entry rsp
    put({0x48, 0x89, 0x44, 0x24, 0x20});                    // mov [rsp+20h],rax  (arg 5)
    put({0x48, 0xB8});                                      // mov rax, imm64 slot
    put64((uint64_t)&s);
    put({0x48, 0x89, 0x44, 0x24, 0x28});  // mov [rsp+28h],rax  (arg 6)
    put({0x48, 0xB8});                    // mov rax, Dispatch
    put64((uint64_t)&Dispatch);
    put({0xFF, 0xD0});  // call rax
    for (uint8_t i = 0; i < 6; ++i) put({0xF3, 0x0F, 0x6F, (uint8_t)(0x44 | (i << 3)), 0x24, (uint8_t)(0x30 + 0x10 * i)});
    put({0x48, 0x81, 0xC4, 0x98, 0x00, 0x00, 0x00});                    // add rsp,98h
    put({0x41, 0x5B, 0x41, 0x5A, 0x41, 0x59, 0x41, 0x58, 0x5A, 0x59});  // pop r11, r10, r9, r8, rdx, rcx
    // exit: written per chain try by the callback (chained -> jmp to the other module's hook, else the relocated stock head then jmp back)
    struct Tail { uint8_t* at; uint8_t* site; unsigned head; } tail = {w, p, d.head};
    auto back = [](void* ctx, const uint8_t* head, int chained, uintptr_t prev) {
        const Tail& tl = *(const Tail*)ctx;
        uint8_t* o = tl.at;
        uint64_t to = chained ? (uint64_t)prev : (uint64_t)(tl.site + tl.head);
        if (!chained) { memcpy(o, head, tl.head); o += tl.head; }
        o[0] = 0xFF; o[1] = 0x25; memset(o + 2, 0, 4);  // jmp [rip+0]
        memcpy(o + 6, &to, 8);
        FlushInstructionCache(GetCurrentProcess(), tl.at, tl.head + 14);
    };
    w += d.head + 14;  // room for the longer exit
    ThunkDone(t, w);
    int chained = 0;
    uintptr_t prev = 0;
    const int r = HcChainHead(p, stock, d.head, (uintptr_t)t, back, &tail, &chained, &prev);
    if (r == HC_FOREIGN) return "head holds neither the stock bytes nor another module's E9 hook";
    if (r == HC_RANGE) return "thunk out of rel32 range";
    if (r != HC_OK) return "atomic write failed";
    if (chained) Log("Startup: %s head carries another module's entry hook (%p) - chained onto it", d.name, (void*)prev);
    s.installed = true;
    return nullptr;
}

}  // namespace

void OnEntry(const char* site, Handler h) {
    const int i = SiteIndex(site);
    if (i < 0) {
        Log("internal: OnEntry(%s): no such site", site);
        return;
    }
    for (int k = 0; k < g_nslots; ++k)
        if (g_slots[k].site == i) {
            for (int j = 0; j < g_slots[k].nh; ++j)
                if (g_slots[k].h[j] == h) return;
            if (g_slots[k].nh < kMaxHandlers) {
                if (g_slots[k].installed) {  // installed already: append is safe (single pointer store, count after)
                    g_slots[k].h[g_slots[k].nh] = h;
                    InterlockedIncrement((volatile LONG*)&g_slots[k].nh);
                } else {
                    g_slots[k].h[g_slots[k].nh++] = h;
                }
            }
            return;
        }
    if (g_nslots >= kMaxSites) return;
    Slot& s = g_slots[g_nslots++];
    s.site = i;
    s.h[s.nh++] = h;
}

bool InstallEntry(const char* site, Handler h, const char** why) {
    const int i = SiteIndex(site);
    if (i < 0) { if (why) *why = "no such site"; return false; }
    if (!Site(site)) { if (why) *why = "unresolved"; return false; }
    Slot* s = nullptr;
    for (int k = 0; k < g_nslots && !s; ++k)
        if (g_slots[k].site == i) s = &g_slots[k];
    if (!s) {
        if (g_nslots >= kMaxSites) { if (why) *why = "no free hook slot"; return false; }
        s = &g_slots[g_nslots++];
        s->site = i;
    }
    for (int j = 0; j < s->nh; ++j)
        if (s->h[j] == h) return s->installed || !InstallSlot(*s);
    if (s->nh >= kMaxHandlers) { if (why) *why = "no free handler"; return false; }
    s->h[s->nh] = h;
    MemoryBarrier();
    ++s->nh;
    if (!s->installed)
        if (const char* r = InstallSlot(*s)) { if (why) *why = r; return false; }
    return true;
}

bool InstallGroup(const char* group, const char** why) {
    if (!GroupOk(group, why)) return false;
    for (int k = 0; k < g_nslots; ++k) {
        Slot& s = g_slots[k];
        if (s.installed || strcmp(sites::kDefs[s.site].group, group)) continue;
        Log("Startup: installing hook %s (%s)", sites::kDefs[s.site].name, group);
        if (const char* r = InstallSlot(s)) {
            Log("Startup: hook %s failed: %s", sites::kDefs[s.site].name, r);
            static char b[160];
            snprintf(b, sizeof(b), "%s: %s", sites::kDefs[s.site].name, r);
            if (why) *why = b;
            return false;
        }
        Log("Startup: installed hook %s", sites::kDefs[s.site].name);
    }
    return true;
}

// E8 call site -> stub: if *cell != 0 { rax = *cell; *cell = 0; ++*hits; ret } else jump to the original callee with every register intact.
// The armed path touches only rax, rcx and flags (all volatile; the callee is not called). Used by [Spirit] FormKey on 0x11793D0's callers.
bool InstallCallKeyOverride(uint8_t* p, const char* site, volatile uint64_t* cell, volatile LONG* hits, const char** why) {
    uint8_t b[5];
    if (!p || !Copy(b, (uint64_t)p, 5) || b[0] != 0xE8) {
        if (why) *why = "call site not resolved / not a call";
        return false;
    }
    const uint64_t orig = (uint64_t)Rel32Dest(p, b);
    if (!Thunks() || g_used + 80 > kPage) {
        if (why) *why = "no thunk room";
        return false;
    }
    if (!HookClaim((uintptr_t)p, 5, site)) {
        if (why) *why = "bytes held by another mod (Core hook ledger)";
        return false;
    }
    uint8_t* t = g_thunks + g_used;
    uint8_t* w = t;
    auto put = [&](std::initializer_list<uint8_t> x) {
        for (uint8_t c : x) *w++ = c;
    };
    auto put64 = [&](uint64_t v) {
        memcpy(w, &v, 8);
        w += 8;
    };
    put({0x48, 0xB8});
    put64((uint64_t)cell);                            // mov rax, cell
    put({0x48, 0x8B, 0x00});                          // mov rax, [rax]
    put({0x48, 0x85, 0xC0});                          // test rax, rax
    put({0x74, 0x1F});                                // jz orig (+31)
    put({0x48, 0xB9});
    put64((uint64_t)cell);                            // mov rcx, cell
    put({0x48, 0xC7, 0x01, 0x00, 0x00, 0x00, 0x00});  // mov qword [rcx], 0
    put({0x48, 0xB9});
    put64((uint64_t)hits);                            // mov rcx, hits
    put({0xF0, 0xFF, 0x01});                          // lock inc dword [rcx]
    put({0xC3});                                      // ret (rax = key)
    put({0xFF, 0x25, 0, 0, 0, 0});                    // orig: jmp [rip+0]
    put64(orig);
    ThunkDone(t, w);
    int32_t r2 = 0;
    if (!Rel32To(p, t, r2)) {
        if (why) *why = "thunk out of rel32 range";
        return false;
    }
    uint8_t nb[4];
    memcpy(nb, &r2, 4);
    if (!Patch(p + 1, nb, 4)) {
        if (why) *why = "atomic write failed";
        return false;
    }
    Log("Hook: call +%llX (%s) now goes through the key override, else +%llX", (unsigned long long)((uintptr_t)p - g_img.base), site,
        (unsigned long long)(orig - g_img.base));
    return true;
}

// retarget an E8 rel32 call site to fn (same signature and ABI as the callee); *orig = the previous callee
bool InstallCallRetargetAt(uint8_t* p, const char* site, void* fn, void** orig, const char** why) {
    uint8_t b[5];
    if (!p || !Copy(b, (uint64_t)p, 5) || b[0] != 0xE8) {
        if (why) *why = "call site not resolved / not a call";
        return false;
    }
    if (!Thunks() || g_used + 16 > kPage) {
        if (why) *why = "no thunk room";
        return false;
    }
    if (!HookClaim((uintptr_t)p, 5, site)) {
        if (why) *why = "bytes held by another mod (Core hook ledger)";
        return false;
    }
    *orig = (void*)Rel32Dest(p, b);
    uint8_t* t = g_thunks + g_used;
    const uint8_t jmp[6] = {0xFF, 0x25, 0, 0, 0, 0};  // jmp [rip+0] ; abs64
    memcpy(t, jmp, 6);
    const uint64_t f = (uint64_t)fn;
    memcpy(t + 6, &f, 8);
    FlushInstructionCache(GetCurrentProcess(), t, 14);
    g_used += 16;
    int32_t r2 = 0;
    if (!Rel32To(p, t, r2)) {
        if (why) *why = "thunk out of rel32 range";
        return false;
    }
    uint8_t nb[5] = {0xE8};
    memcpy(nb + 1, &r2, 4);
    if (!Patch(p + 1, nb + 1, 4) && !Patch(p, nb, 5)) {  // pc #54384: rel32 straddling a 16-byte line; the 5-byte form can park the head
        if (why) *why = "atomic write failed";
        return false;
    }
    Log("Hook: call +%llX (%s) now goes through Soul Cores, then +%llX", (unsigned long long)((uintptr_t)p - g_img.base), site,
        (unsigned long long)((uintptr_t)*orig - g_img.base));
    return true;
}

}  // namespace addon
