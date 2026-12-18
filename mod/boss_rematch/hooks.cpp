// hooks.cpp - entry hooks (one thunk per site, any number of handlers) and the per-frame pump (call-site retarget).
// Thunk: push rcx, rdx, r8-r11; sub rsp 98h; save xmm0-5; Dispatch(rcx, rdx, r8, r9, entry rsp, site*); restore; then the
// relocated head + jmp back (fresh site) or jmp to the other module's thunk (chained site; it runs the original head itself).
// Volatile registers incl. r10/r11 and xmm0-5 are preserved (the 1.7.17 / 1.7.19 lessons of the perf ASI: LTCG callers keep
// values live across calls to functions the compiler knows do not write them).
#include "common/addon.h"
#include "../shared/pattern_skip.h"  // #163749
#include "common/sites_gen.h"

#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <intrin.h>

#if defined(__clang__) && defined(__x86_64__) && !defined(__CX16__)
// Clang's intrinsic header hides this declaration for generic x64 targets.
extern "C" unsigned char _InterlockedCompareExchange128(volatile long long*, long long, long long, long long*) noexcept;
#endif

#include "../shared/hookchain.h"  // TASK #163042: chain-correct patches at sites other mods patch too

namespace addon {
bool SiteHookedByOther(int i);

namespace {

constexpr int kMaxSites = 112, kMaxHandlers = 4;
struct Slot {
    int site = -1;
    Handler h[kMaxHandlers] = {};
    int nh = 0;
    bool installed = false;
    // Script-native veto (site report #7): when veto() returns true the original native body is skipped; SkipNative runs the
    // binding's own argument reader (ctor) and result writer (fin) instead, so the script VM stack stays balanced.
    volatile Veto veto = nullptr;
    uint64_t ctor = 0, fin = 0;
};
Slot g_slots[kMaxSites];
int g_nslots = 0;

uint8_t* g_thunks = nullptr;
size_t g_used = 0;
// target of the rel32 branch (E8 call / E9 jmp) at p; `bytes` = its 5 bytes as read
uint8_t* Rel32Dest(uint8_t* p, const uint8_t* bytes) {
    int32_t rel = 0;
    memcpy(&rel, bytes + 1, 4);
    return p + 5 + rel;
}
// the thunk written at t..w is complete: flush it and claim its room (rounded up to 16 bytes)
void ThunkDone(uint8_t* t, uint8_t* w) {
    FlushInstructionCache(GetCurrentProcess(), t, (size_t)(w - t));
    g_used += ((size_t)(w - t) + 15) & ~size_t(15);
}
// rel32 of a 5-byte branch at p that goes to t; false when t is out of rel32 range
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

// Windows x64 supports CMPXCHG16B. Clang's generic x64 target can otherwise
// lower this intrinsic to a 128-bit runtime helper with an incompatible ABI
// (observed with Zig 0.16 on Windows). Emit the instruction in this function.
#if defined(__clang__) && defined(__x86_64__)
__attribute__((target("cx16")))
#endif
bool PatchAtomic(uint8_t* p, const uint8_t* bytes, size_t len) {
    const uintptr_t a = (uintptr_t)p, w8 = a & ~uintptr_t(7), w16 = a & ~uintptr_t(15);
    const bool fit8 = a + len <= w8 + 8, fit16 = a + len <= w16 + 16;
    if (!fit8 && !fit16) return false;
    void* win = fit8 ? (void*)w8 : (void*)w16;
    const size_t wlen = fit8 ? 8 : 16;
    DWORD old = 0;
    if (!VirtualProtect(win, wlen, PAGE_EXECUTE_READWRITE, &old)) return false;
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
    VirtualProtect(win, wlen, old, &old);
    FlushInstructionCache(GetCurrentProcess(), win, wlen);
    return ok;
}
bool PatchSpin(uint8_t* p, const uint8_t* bytes, size_t len) {  // straddles 16 bytes: park the head, write the tail, then the head
    static const uint8_t spin[2] = {0xEB, 0xFE};
    uint8_t orig[2] = {p[0], p[1]};
    if (len < 3 || !PatchAtomic(p, spin, 2)) return false;
    DWORD old = 0;
    if (!VirtualProtect(p + 2, len - 2, PAGE_EXECUTE_READWRITE, &old)) {
        PatchAtomic(p, orig, 2);
        return false;
    }
    memcpy(p + 2, bytes + 2, len - 2);
    VirtualProtect(p + 2, len - 2, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, len);
    return PatchAtomic(p, bytes, 2);
}
bool Patch(uint8_t* p, const uint8_t* bytes, size_t len) { return PatchAtomic(p, bytes, len) || PatchSpin(p, bytes, len); }

uint64_t Dispatch(uint64_t a, uint64_t b, uint64_t c, uint64_t d, const uint64_t* sp, Slot* s) {
    for (int i = 0; i < s->nh; ++i) s->h[i](a, b, c, d, sp);
    const Veto v = s->veto;
    return v && s->ctor && s->fin && v(s->site) ? 1 : 0;
}

// Runs in place of a vetoed script native (jumped to from the thunk with the native's own entry stack: rcx = VM arg, rdx = slot).
// Every Nioh 3 script binding wrapper is ctor(ctx, rcx) ... r = u16 ctx+0x10C; fin(ctx+0x110); return r (see ParseNative).
uint64_t SkipNative(uint64_t vmArg, Slot* s) {
    alignas(16) uint8_t ctx[0x400];
    memset(ctx, 0, sizeof(ctx));
    ((void (*)(void*, uint64_t))s->ctor)(ctx, vmArg);
    uint16_t r = 0;
    memcpy(&r, ctx + 0x10C, 2);
    ((void (*)(void*))s->fin)(ctx + 0x110);
    return r;
}

// 0 ok, else a reason
const char* InstallSlot(Slot& s) {
    const sites::Def& d = sites::kDefs[s.site];
    uint8_t* p = (uint8_t*)Site(d.name);
    if (!p) return "unresolved";
    if (!Thunks()) return "no executable page within 2 GB";
    if (g_used + kThunk > kPage) return "thunk page full";
    if (d.head < 5 || d.head > 16) return "head length";
    // TASK #163042: the stock head comes from the site pattern; whether another module hooked the head is read at install
    // time by HcChainHead (not the Init-time flag: Training KIFX, for one, hooks EffectCreate long after Init).
    // TASK #163312: Site() is pattern-match + d.offset, so the head starts at pattern byte d.offset (MissionUnlockedGet and
    // ScProbe_23CBF9C have offset 8; reading from byte 0 made them HC_FOREIGN). Pattern tokens are "XX " = 3 chars.
    uint8_t stock[16] = {};
    for (unsigned k = 0; k < d.head; ++k) {
        const char* tok = d.pattern;
        for (unsigned j = 0; j < d.offset + k && *tok; ++j) tok += tok[2] ? 3 : 2;
        if (!tok[0]) return "head runs past the site pattern";
        if (!tok[0] || tok[0] == '?') return "head pattern has a wildcard";
        auto hex = [](char c) { return (uint8_t)(c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10); };
        stock[k] = (uint8_t)(hex(tok[0]) << 4 | hex(tok[1]));
    }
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
    put({0x85, 0xC0, 0x74, 0x16});  // test eax,eax ; jz +22 (Dispatch 0 = run the original)
    put({0x48, 0xBA});              // mov rdx, slot
    put64((uint64_t)&s);
    put({0x48, 0xB8});  // mov rax, SkipNative ; jmp rax (entry stack unchanged: SkipNative returns to the native's caller)
    put64((uint64_t)&SkipNative);
    put({0xFF, 0xE0});
    // exit: written per chain try by the callback (chained -> jmp to the other module's hook, else the relocated stock head
    // (derive_sites.py proved: whole instructions, no rip-relative / branch) then jmp back to site+head)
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

// ---- pump ----
void (*g_tick)() = nullptr;
volatile LONG g_inTick = 0;
void PumpTick() {
    if (InterlockedExchange(&g_inTick, 1)) return;  // never re-entered
    __try {
        g_tick();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        static volatile LONG once = 0;
        if (!InterlockedExchange(&once, 1)) Log("Pump: exception in the tick (logged once; the game continues)");
    }
    InterlockedExchange(&g_inTick, 0);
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

// Script binding wrapper layout (all 1072 wrappers of the native table share it, see notes/arena-keep-gear-65470.md):
//   mov rdx,rcx ; lea rcx,[ctx] ; call ctor            (argument reader 0x139938 on v2.02)
//   ... movzx ebx,word [ctx+0x10C] ; lea rcx,[ctx+0x110] ; call fin   (result writer 0x1181730 / 0x11803D0)
// Found by these instruction shapes, not by address, so a game patch that moves the code keeps working; a mismatch = no veto.
namespace {
int LeaRcx(const uint8_t* b, int32_t* disp) {  // lea rcx,[rsp/rbp + disp8/disp32] -> length, 0 = not one
    if (b[0] != 0x48 || b[1] != 0x8D) return 0;
    const uint8_t m = b[2];
    if ((m & 0x38) != 0x08) return 0;
    const int mod = m >> 6, rm = m & 7, sib = rm == 4;
    if (sib && b[3] != 0x24) return 0;
    if (!sib && rm != 5) return 0;  // rsp (via SIB) or rbp
    const int o = 3 + sib;
    if (mod == 1) { *disp = (int8_t)b[o]; return o + 1; }
    if (mod == 2) { memcpy(disp, b + o, 4); return o + 4; }
    return 0;
}
int MovzxEbxW(const uint8_t* b, int32_t* disp) {  // movzx ebx,word [rsp/rbp + disp]
    if (b[0] != 0x0F || b[1] != 0xB7) return 0;
    const uint8_t m = b[2];
    if ((m & 0x38) != 0x18) return 0;
    const int mod = m >> 6, rm = m & 7, sib = rm == 4;
    if (sib && b[3] != 0x24) return 0;
    if (!sib && rm != 5) return 0;
    const int o = 3 + sib;
    if (mod == 1) { *disp = (int8_t)b[o]; return o + 1; }
    if (mod == 2) { memcpy(disp, b + o, 4); return o + 4; }
    return 0;
}
uint64_t CallTarget(const uint8_t* b, uint64_t at) {  // E8 rel32 at `at`
    if (b[0] != 0xE8) return 0;
    int32_t rel = 0;
    memcpy(&rel, b + 1, 4);
    const uint64_t t = at + 5 + (int64_t)rel;
    return t >= g_img.base + 0x1000 && t < g_img.end ? t : 0;
}
}  // namespace

bool ParseNative(uint64_t fn, uint64_t* ctor, uint64_t* fin) {
    uint8_t b[0x500];
    if (!Copy(b, fn, sizeof(b))) return false;
    *ctor = *fin = 0;
    for (int i = 0; i + 16 < 0xA0 && !*ctor; ++i) {
        if (b[i] != 0x48 || b[i + 1] != 0x8B || b[i + 2] != 0xD1) continue;  // mov rdx,rcx
        int32_t d = 0;
        const int n = LeaRcx(b + i + 3, &d);
        if (n) *ctor = CallTarget(b + i + 3 + n, fn + i + 3 + n);
    }
    for (int i = 0; i + 24 < (int)sizeof(b) && *ctor && !*fin; ++i) {
        int32_t dw = 0, dl = 0;
        const int n = MovzxEbxW(b + i, &dw);
        if (!n) continue;
        const int k = LeaRcx(b + i + n, &dl);
        if (!k || dl != dw + 4 || ((b[i + 2] & 7) == 4) != ((b[i + n + 2] & 7) == 4)) continue;  // same base, ctx+0x10C -> ctx+0x110
        *fin = CallTarget(b + i + n + k, fn + i + n + k);
    }
    return *ctor && *fin;
}

bool InstallVeto(const char* site, Veto v, const char** why) {
    const int i = SiteIndex(site);
    if (i < 0) { if (why) *why = "no such site"; return false; }
    const uint64_t p = (uint64_t)Site(site);
    if (!p) { if (why) *why = "unresolved"; return false; }
    uint64_t ctor = 0, fin = 0;
    if (!ParseNative(p, &ctor, &fin)) {
        if (why) *why = "binding layout not recognised (ctor/fin)";
        char f[128]; snprintf(f, sizeof f, "veto on %s (script binding layout)", site); PSkip_Off("BossRematch", f, nullptr);  // #163749
        return false;
    }
    Slot* s = nullptr;
    for (int k = 0; k < g_nslots && !s; ++k)
        if (g_slots[k].site == i) s = &g_slots[k];
    if (!s) {
        if (g_nslots >= kMaxSites) { if (why) *why = "no free hook slot"; return false; }
        s = &g_slots[g_nslots++];
        s->site = i;
    }
    s->ctor = ctor;
    s->fin = fin;
    MemoryBarrier();
    s->veto = v;
    if (!s->installed)
        if (const char* r = InstallSlot(*s)) { s->veto = nullptr; if (why) *why = r; return false; }
    Log("KeepGear: veto on %s (ctor +%llX, fin +%llX)", site, (unsigned long long)(ctor - g_img.base), (unsigned long long)(fin - g_img.base));
    return true;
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

bool InstallPump(void (*tick)(), const char** why) {
    if (!GroupOk("PUMP", why)) return false;
    uint8_t* p = (uint8_t*)Site("PerFrameTickCall");
    uint8_t b[5];
    if (!Copy(b, (uint64_t)p, 5) || b[0] != 0xE8) {
        if (why) *why = "PUMP call site is not a call";
        PSkip_Off("BossRematch", "Shared pump (PerFrameTickCall call guard)", nullptr);  // #163749
        return false;
    }
    if (!Thunks() || g_used + kThunk > kPage) {
        if (why) *why = "no thunk room";
        return false;
    }
    g_tick = tick;
    uint8_t* t = g_thunks + g_used;
    uint8_t* w = t;
    auto put = [&](std::initializer_list<uint8_t> x) {
        for (uint8_t c : x) *w++ = c;
    };
    // the call site's own frame: rsp = 8 mod 16 at our entry (a call pushed the return address)
    put({0x51, 0x52, 0x41, 0x50, 0x41, 0x51, 0x41, 0x52, 0x41, 0x53, 0x50});  // push rcx..r11, rax (7: 16-aligned)
    put({0x48, 0x81, 0xEC, 0x80, 0x00, 0x00, 0x00});                          // sub rsp,80h
    for (uint8_t i = 0; i < 6; ++i) put({0xF3, 0x0F, 0x7F, (uint8_t)(0x44 | (i << 3)), 0x24, (uint8_t)(0x20 + 0x10 * i)});
    put({0x48, 0xB8});
    const uint64_t fn = (uint64_t)&PumpTick;
    memcpy(w, &fn, 8);
    w += 8;
    put({0xFF, 0xD0});
    for (uint8_t i = 0; i < 6; ++i) put({0xF3, 0x0F, 0x6F, (uint8_t)(0x44 | (i << 3)), 0x24, (uint8_t)(0x20 + 0x10 * i)});
    put({0x48, 0x81, 0xC4, 0x80, 0x00, 0x00, 0x00});
    put({0x58, 0x41, 0x5B, 0x41, 0x5A, 0x41, 0x59, 0x41, 0x58, 0x5A, 0x59});  // pop rax, r11..rcx
    put({0xFF, 0x25, 0, 0, 0, 0});
    uint8_t* lit = w;  // TASK #163042: the chain target, (re)written by HcChainCall before each exchange
    w += 8;
    ThunkDone(t, w);
    uint64_t next = 0;
    const int r = HcChainCall(p, (uintptr_t)t, [](void* ctx, uintptr_t prev) { memcpy(ctx, &prev, 8); }, lit, (uintptr_t*)&next);
    if (r != HC_OK) {
        if (why) *why = r == HC_RANGE ? "thunk out of rel32 range" : r == HC_FOREIGN ? "PUMP call site is not a call" : "atomic write failed";
        return false;
    }
    Log("Pump: per-frame call +%llX now runs the add-on tick first, then %s +%llX", (unsigned long long)((uintptr_t)p - g_img.base),
        (next >= g_img.base && next < g_img.end) ? "the original" : "ANOTHER MODULE's thunk (chained)",
        (unsigned long long)(next - g_img.base));
    return true;
}

// retarget an E8 rel32 call site (kind "call") to `fn` (same signature and ABI as the callee); *orig = the previous callee
bool InstallCallRetarget(const char* site, void* fn, void** orig, const char** why) {
    return InstallCallRetargetAt((uint8_t*)Site(site), site, fn, orig, why);
}

#if BR_SOULCORE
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
#endif  // BR_SOULCORE

bool InstallCallRetargetAt(uint8_t* p, const char* site, void* fn, void** orig, const char** why) {
    uint8_t b[5];
    if (!p || !Copy(b, (uint64_t)p, 5) || b[0] != 0xE8) {
        if (why) *why = "call site not resolved / not a call";
        return false;
    }
    *orig = (void*)Rel32Dest(p, b);
    if (!Thunks() || g_used + 16 > kPage) {
        if (why) *why = "no thunk room";
        return false;
    }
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
    if (!Patch(p + 1, nb + 1, 4) && !Patch(p, nb, 5)) {  // pc #54384: rel32 at +F38AF straddles a 16-byte line; the 5-byte form can park the head
        if (why) *why = "atomic write failed";
        return false;
    }
    Log("Hook: call +%llX (%s) now goes through the add-on, then +%llX", (unsigned long long)((uintptr_t)p - g_img.base), site,
        (unsigned long long)((uintptr_t)*orig - g_img.base));
    return true;
}

// GH #203. CharacterUpdate (0x27ed9c) calls the timed-lerp walk (0x27e92c) on [chr+0x20].
// The walk does node = [[obj+0x458]] and calls TimedLerpAdvance(node+0x14). A node that is
// not 8-byte aligned, or whose 0x28-byte body is unreadable, is the 0x468fc access violation
// (read of [node+0x20] in free memory). The old mod write that stored floats over +0x450/+0x458
// is gone; this only runs when the list is already bad. The game then reads [rax+0x1c], so a
// bad node must not return to that instruction: the return is sent to the walk's epilogue
// after the sentinel is made empty (next = prev = sentinel).
static int LerpNodeReadable(uint64_t node) {
    if (!node || (node & 7)) return 0;
    __try {
        volatile uint8_t b = *(volatile uint8_t*)node;
        volatile uint8_t e = *(volatile uint8_t*)(node + 0x27);
        (void)b;
        (void)e;
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
static void LerpListClear(uint64_t obj) {
    uint64_t p = 0;
    __try {
        p = *(uint64_t*)(obj + 0x458);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    if (!p || (p & 7)) return;
    // obj+0x450 is an MSVC unordered_map: head +0x458, size +0x460, bucket vector
    // [+0x468, +0x470) of (lo, hi) node pairs, mask +0x480 (erase 0x65e038 / 0x65e0f8).
    // Empty it the way the game's own clear does: head links to itself, size 0, every bucket
    // entry = head (an empty bucket, as at 0x65e110). The dropped nodes are left as they are
    // (one is not a real node, so it is never freed). Without the bucket reset the next
    // insert or find into one of those buckets walks the dropped nodes.
    __try {
        const uint64_t first = *(uint64_t*)(obj + 0x468);
        const uint64_t last = *(uint64_t*)(obj + 0x470);
        *(uint64_t*)p = p;
        *(uint64_t*)(p + 8) = p;
        *(uint64_t*)(obj + 0x460) = 0;
        if (first && !(first & 7) && last >= first && ((last - first) & 15) == 0 && last - first <= (uint64_t(1) << 24)) {
            for (uint64_t q = first; q < last; q += 8) *(uint64_t*)q = p;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    static volatile LONG n = 0;
    const LONG k = InterlockedIncrement(&n);
    if (k <= 8)
        Log("TimedLerp: dropped a bad list node on the character component, list cleared (%ld)", k);
}

// TASK #194914: the kPre scan of InstallLerpNodeGuard, over the executable sections only (the whole-image memcmp also walked the header,
// data and any gap between sections) and fault-protected, so an unmapped / guard page on another game build ends the scan, not the game.
// Returns the number of matches whose callee starts with kCallee (stops at 2); *found = the first.
static int LerpScanExec(const uint8_t* kPre, size_t nPre, const uint8_t* kCallee, size_t nCallee, uint8_t** found) {
    uint8_t* const img = (uint8_t*)g_img.base;
    const size_t n = (size_t)(g_img.end - g_img.base);
    int hits = 0;
    __try {
        const auto* dos = (const IMAGE_DOS_HEADER*)img;
        const auto* nt = (const IMAGE_NT_HEADERS64*)(img + dos->e_lfanew);
        const IMAGE_SECTION_HEADER* sh = IMAGE_FIRST_SECTION(nt);
        for (unsigned k = 0; k < nt->FileHeader.NumberOfSections && hits < 2; ++k) {
            if (!(sh[k].Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
            const size_t lo = sh[k].VirtualAddress, hi = lo + sh[k].Misc.VirtualSize;
            if (hi > n || hi < lo) continue;
            for (size_t i = lo; i + nPre + 4 <= hi && hits < 2; ++i) {
                if (memcmp(img + i, kPre, nPre) != 0) continue;
                int32_t rel = 0;
                memcpy(&rel, img + i + nPre, 4);
                uint8_t* tgt = img + i + nPre + 4 + rel;
                if (tgt < img || tgt + nCallee > img + n || memcmp(tgt, kCallee, nCallee) != 0) continue;
                if (!hits) *found = img + i;
                ++hits;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("TimedLerp: scan of the game image faulted, node guard not installed");
        return -1;
    }
    return hits;
}

bool InstallLerpNodeGuard(const char** why) {
    // 0x27e9d2 .. the E8 at 0x27e9fc. One match, and the callee must be TimedLerpAdvance (addss xmm1,[rcx+0xC]).
    static const uint8_t kPre[] = {
        0x48, 0x8B, 0x81, 0x58, 0x04, 0x00, 0x00, 0x48, 0x8B, 0x00, 0x48, 0x3B, 0x83, 0x58, 0x04, 0x00, 0x00, 0x75, 0x10,
        0x0F, 0x28, 0x74, 0x24, 0x30, 0x0F, 0x28, 0x7C, 0x24, 0x20, 0x48, 0x83, 0xC4, 0x40, 0x5B, 0xC3, 0x48, 0x8D, 0x48,
        0x14, 0x0F, 0x28, 0xCF, 0xE8};
    static const uint8_t kCallee[] = {0xF3, 0x0F, 0x58, 0x49, 0x0C};
    if (!g_img.base || g_img.end <= g_img.base + sizeof(kPre) + 4) {
        if (why) *why = "no game image";
        return false;
    }
    uint8_t* found = nullptr;
    const int hits = LerpScanExec(kPre, sizeof(kPre), kCallee, sizeof(kCallee), &found);
    if (hits != 1 || !found) {
        if (why) *why = hits < 0 ? "timed-lerp scan faulted" : hits ? "timed-lerp walk matched more than once" : "timed-lerp walk not found";
        PSkip_Off("BossRematch", "TimedLerp node guard (GH #203)", nullptr);
        return false;
    }
    uint8_t* call = found + (sizeof(kPre) - 1);
    uint8_t* epilogue = found + 19;
    int32_t rel = 0;
    memcpy(&rel, call + 1, 4);
    const uint64_t orig = (uint64_t)(call + 5 + rel);
    if (!Thunks() || g_used + 128 > kPage) {
        if (why) *why = "no thunk room";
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
    // Entry rsp%16==8. Two pushes leave rsp%16==8; sub 0x38 leaves rsp%16==0 before the call.
    // xmm1 is the dt TimedLerpAdvance adds. The probe is a normal call and may clobber it.
    put({0x50, 0x51, 0x48, 0x83, 0xEC, 0x38, 0xF3, 0x0F, 0x11, 0x4C, 0x24, 0x28, 0x48, 0x89, 0xC1, 0x48, 0xB8});
    put64((uint64_t)&LerpNodeReadable);
    put({0xFF, 0xD0, 0xF3, 0x0F, 0x10, 0x4C, 0x24, 0x28, 0x85, 0xC0, 0x74, 0x14});  // jz bad; good cleanup is 20 bytes
    put({0x48, 0x83, 0xC4, 0x38, 0x59, 0x58, 0xFF, 0x25, 0x00, 0x00, 0x00, 0x00});
    put64(orig);
    put({0x48, 0x83, 0xC4, 0x38, 0x59, 0x58, 0x48, 0x89, 0xD9, 0x48, 0xB8});
    put64((uint64_t)&LerpListClear);
    put({0x48, 0x83, 0xEC, 0x28, 0xFF, 0xD0, 0x48, 0x83, 0xC4, 0x28, 0x48, 0xB8});
    put64((uint64_t)epilogue);
    put({0x48, 0x89, 0x04, 0x24, 0xC3});
    const size_t bytes = (size_t)(w - t);
    if (bytes > 120) {
        if (why) *why = "guard thunk too big";
        return false;
    }
    FlushInstructionCache(GetCurrentProcess(), t, bytes);
    g_used += (bytes + 15) & ~size_t(15);
    const intptr_t dd = (intptr_t)t - (intptr_t)(call + 5);
    if (dd < INT32_MIN || dd > INT32_MAX) {
        if (why) *why = "thunk out of rel32 range";
        return false;
    }
    uint8_t nb[4];
    const int32_t r2 = (int32_t)dd;
    memcpy(nb, &r2, 4);
    if (!Patch(call + 1, nb, 4)) {
        if (why) *why = "atomic write failed";
        return false;
    }
    Log("Hook: timed-lerp node guard on +%llX (bad node empties the list)", (unsigned long long)((uintptr_t)call - g_img.base));
    return true;
}

}  // namespace addon
