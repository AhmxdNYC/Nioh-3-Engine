// hud_probe.h - LOG-ONLY memory search + hardware watchpoint for finding where the HUD N/N base counter lives (TODO C2).
// Cheat-Engine style, run inside the game process. Changes nothing in the game.
//   hs <value> [width 1|2|4]   first scan: every aligned committed RW private/image value == <value>  (default width 4)
//   hn <value> [width]         next scan: keep candidates whose current value == <value> (same width as hs)
//   hl [count]                 log the first N candidates (address, module RVA if inside the exe, region base/size)
//   hw <index> [r|w] [slot]    hardware watch candidate <index> (w = write, r = read+write, default w) in debug slot 0..3 on every thread
//   hw off                     clear all watches
//   hr                         log the table of distinct code addresses that hit a watch (rip RVA, count, first value, stack RVAs)
// Typical use at a base showing 0/7: kill one native -> hs 1, kill another -> hn 2, ... -> hl -> hw 0 w -> kill -> hr.
#include <tlhelp32.h>
static uint8_t* g_hp_meta; static uint64_t* g_hp_c; static int g_hp_n, g_hp_w = 4, g_hp_cap = 12000000;
static uint64_t g_hp_wa[4]; static int g_hp_wm[4], g_hp_ww[4] = {4, 4, 4, 4};
typedef struct { uint64_t rip, st[6]; int cnt; uint64_t first, addr; int slot; uint64_t rg[6]; uint64_t ra[10]; int nra; } HpHit;
static HpHit g_hp_hit[768]; static int g_hp_nh; static PVOID g_hp_veh;
static int HpW(int i) { return g_hp_w ? g_hp_w : (g_hp_meta[i] & 0x7F); }
static int HpEq(int i, uint64_t v) { const uint8_t* p = (const uint8_t*)g_hp_c[i]; if (g_hp_w == 0 && (g_hp_meta[i] & 0x80)) { if ((g_hp_meta[i] & 0x7F) == 4) return *(const float*)p == (float)v; return *(const double*)p == (double)v; } return 0; }
static uint64_t HpVal(const uint8_t* p, int w) { return w == 1 ? *p : w == 2 ? *(const uint16_t*)p : w == 8 ? *(const uint64_t*)p : *(const uint32_t*)p; }
static __attribute__((noinline)) int HpRegion(const uint8_t* a, size_t sz, uint64_t v, int w, uint64_t self0, uint64_t self1) {
    __try {
        for (size_t o = 0; o + w <= sz; o += w) {
            if (HpVal(a + o, w) == v) {
                const uint64_t ad = (uint64_t)(a + o);
                if (ad >= self0 && ad < self1) continue;
                if (g_hp_n < g_hp_cap) g_hp_c[g_hp_n++] = ad; else return 0;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 1; }
    return 1;
}
static void HpScan(uint64_t v, int w) {
    if (!g_hp_c) g_hp_c = (uint64_t*)VirtualAlloc(0, (size_t)g_hp_cap * 8, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!g_hp_c) { Log("HS: no memory"); return; }
    g_hp_n = 0; g_hp_w = w; const DWORD t0 = GetTickCount();
    const uint64_t s0 = (uint64_t)g_hp_c, s1 = s0 + (uint64_t)g_hp_cap * 8; uint64_t total = 0; int capped = 0;
    MEMORY_BASIC_INFORMATION mbi; uint8_t* p = 0;
    while (VirtualQuery(p, &mbi, sizeof mbi) == sizeof mbi) {
        uint8_t* nx = (uint8_t*)mbi.BaseAddress + mbi.RegionSize;
        const DWORD pr = mbi.Protect;
        if (mbi.State == MEM_COMMIT && (mbi.Type == MEM_PRIVATE || mbi.Type == MEM_IMAGE) && (pr & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE | PAGE_WRITECOPY))
            && !(pr & (PAGE_GUARD | PAGE_NOACCESS | PAGE_NOCACHE | PAGE_WRITECOMBINE)) && mbi.RegionSize < ((size_t)3 << 30)) {
            total += mbi.RegionSize;
            if (!HpRegion((const uint8_t*)mbi.BaseAddress, mbi.RegionSize, v, w, s0, s1)) { capped = 1; break; }
        }
        if (nx <= p) break; p = nx;
    }
    Log("HS: value %llu width %d -> %d candidates%s (%.0f MB scanned, %lu ms)", (unsigned long long)v, w, g_hp_n, capped ? " (CAPPED - use a rarer value)" : "", total / 1048576.0, GetTickCount() - t0);
}
static void HpNext(uint64_t v) {
    int k = 0;
    for (int i = 0; i < g_hp_n; ++i) { int ok = 0; __try { ok = (g_hp_w == 0 && (g_hp_meta[i] & 0x80)) ? HpEq(i, v) : HpVal((const uint8_t*)g_hp_c[i], HpW(i)) == v; } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; } if (ok) { if (g_hp_meta) g_hp_meta[k] = g_hp_meta[i]; g_hp_c[k++] = g_hp_c[i]; } }
    Log("HN: value %llu -> %d of %d candidates remain", (unsigned long long)v, k, g_hp_n); g_hp_n = k;
}
static void HpList(int cnt) {
    uint64_t lo = B, hi = B + 0x5300000;
    for (int i = 0; i < g_hp_n && i < cnt; ++i) {
        const uint64_t a = g_hp_c[i]; MEMORY_BASIC_INFORMATION m; VirtualQuery((void*)a, &m, sizeof m); uint64_t v = 0; __try { v = HpVal((const uint8_t*)a, HpW(i)); } __except (EXCEPTION_EXECUTE_HANDLER) {}
        if (a >= lo && a < hi) Log("HL[%d] %p = %llu  exe+%llX (.data/.bss)", i, (void*)a, (unsigned long long)v, (unsigned long long)(a - B));
        else Log("HL[%d] %p = %llu  region %p size %llX type %lX", i, (void*)a, (unsigned long long)v, m.BaseAddress, (unsigned long long)m.RegionSize, (unsigned long)m.Type);
    }
}
static LONG CALLBACK HpVeh(EXCEPTION_POINTERS* ep) {
    if (ep->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP) return EXCEPTION_CONTINUE_SEARCH;
    CONTEXT* c = ep->ContextRecord; const uint64_t d6 = c->Dr6;
    if (!(d6 & 0xF)) return EXCEPTION_CONTINUE_SEARCH;
    int s = 0; while (!((d6 >> s) & 1)) ++s;
    const uint64_t rip = c->Rip; int f = -1;
    for (int i = 0; i < g_hp_nh; ++i) if (g_hp_hit[i].rip == rip && g_hp_hit[i].slot == s) { f = i; break; }
    if (f < 0 && g_hp_nh < 768) {
        f = g_hp_nh++; HpHit* h = &g_hp_hit[f]; h->rip = rip; h->slot = s; h->cnt = 0; h->addr = g_hp_wa[s]; h->first = 0;
        __try { h->first = HpVal((const uint8_t*)g_hp_wa[s], g_hp_ww[s]); const uint64_t* sp = (const uint64_t*)c->Rsp; for (int k = 0; k < 6; ++k) h->st[k] = sp[k];
            h->rg[0] = c->Rcx; h->rg[1] = c->Rdx; h->rg[2] = c->R8; h->rg[3] = c->R9; h->rg[4] = c->Rsi; h->rg[5] = c->Rdi; h->nra = 0;
            for (int k = 0; k < 96 && h->nra < 10; ++k) if (sp[k] >= B + 0x1000 && sp[k] < B + g_gr_hi) h->ra[h->nra++] = sp[k] - B; } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }
    if (f >= 0) g_hp_hit[f].cnt++;
    c->Dr6 = 0; c->EFlags |= 0x10000;   // resume flag: do not re-trigger on the same instruction
    return EXCEPTION_CONTINUE_EXECUTION;
}
static void HpApply(void) {
    uint64_t dr7 = 0;
    for (int i = 0; i < 4; ++i) if (g_hp_wa[i]) { const uint64_t rw = g_hp_wm[i] ? 3 : 1; const int ww = g_hp_ww[i]; const uint64_t ln = ww == 1 ? 0 : ww == 2 ? 1 : ww == 8 ? 2 : 3; dr7 |= (1ull << (i * 2)) | (rw << (16 + i * 4)) | (ln << (18 + i * 4)); }
    if (!g_hp_veh) g_hp_veh = AddVectoredExceptionHandler(1, HpVeh);
    HANDLE sn = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0); if (sn == INVALID_HANDLE_VALUE) { Log("HW: no snapshot"); return; }
    THREADENTRY32 te; te.dwSize = sizeof te; int ok = 0, tot = 0; const DWORD me = GetCurrentThreadId(), pid = GetCurrentProcessId();
    for (BOOL r = Thread32First(sn, &te); r; r = Thread32Next(sn, &te)) {
        if (te.th32OwnerProcessID != pid) continue; ++tot;
        HANDLE th = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_SET_CONTEXT, FALSE, te.th32ThreadID); if (!th) continue;
        const int self = te.th32ThreadID == me;
        if (self || SuspendThread(th) != (DWORD)-1) {
            CONTEXT cx; memset(&cx, 0, sizeof cx); cx.ContextFlags = CONTEXT_DEBUG_REGISTERS;
            if (GetThreadContext(th, &cx)) { cx.Dr0 = g_hp_wa[0]; cx.Dr1 = g_hp_wa[1]; cx.Dr2 = g_hp_wa[2]; cx.Dr3 = g_hp_wa[3]; cx.Dr6 = 0; cx.Dr7 = dr7; if (SetThreadContext(th, &cx)) ++ok; }
            if (!self) ResumeThread(th);
        }
        CloseHandle(th);
    }
    CloseHandle(sn); Log("HW: dr7 %llX applied to %d of %d threads", (unsigned long long)dr7, ok, tot);
}
static void HpWatch(int idx, int rw, int slot) {
    if (idx < 0 || idx >= g_hp_n || slot < 0 || slot > 3) { Log("HW: bad index %d (have %d)", idx, g_hp_n); return; }
    g_hp_ww[slot] = HpW(idx); g_hp_wa[slot] = g_hp_c[idx] & ~(uint64_t)(g_hp_ww[slot] - 1); g_hp_wm[slot] = rw; g_hp_nh = 0;
    Log("HW: slot %d watching %p (%s, width %d)", slot, (void*)g_hp_wa[slot], rw ? "read+write" : "write", g_hp_ww[slot]); HpApply();
}
static void HpOff(void) { memset(g_hp_wa, 0, sizeof g_hp_wa); HpApply(); }
static void HpDropStacks(void) {   // hx: remove candidates that live in a thread stack (their values churn and they are never the counter)
    uint64_t bases[1024]; int nb = 0; HANDLE sn = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0); const DWORD me = GetCurrentThreadId(), pid = GetCurrentProcessId();
    if (sn != INVALID_HANDLE_VALUE) { THREADENTRY32 te; te.dwSize = sizeof te;
        for (BOOL r = Thread32First(sn, &te); r && nb < 1024; r = Thread32Next(sn, &te)) {
            if (te.th32OwnerProcessID != pid || te.th32ThreadID == me) continue;
            HANDLE th = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, te.th32ThreadID); if (!th) continue;
            if (SuspendThread(th) != (DWORD)-1) { CONTEXT cx; memset(&cx, 0, sizeof cx); cx.ContextFlags = CONTEXT_CONTROL;
                if (GetThreadContext(th, &cx)) { MEMORY_BASIC_INFORMATION m; if (VirtualQuery((void*)cx.Rsp, &m, sizeof m)) bases[nb++] = (uint64_t)m.AllocationBase; }
                ResumeThread(th); }
            CloseHandle(th); }
        CloseHandle(sn); }
    { MEMORY_BASIC_INFORMATION m; int x = 0; if (VirtualQuery(&x, &m, sizeof m)) bases[nb < 1024 ? nb++ : nb] = (uint64_t)m.AllocationBase; }
    int k = 0;
    for (int i = 0; i < g_hp_n; ++i) { MEMORY_BASIC_INFORMATION m; int st = 0; if (VirtualQuery((void*)g_hp_c[i], &m, sizeof m)) for (int j = 0; j < nb; ++j) if ((uint64_t)m.AllocationBase == bases[j]) { st = 1; break; }
        if (!st) { if (g_hp_meta) g_hp_meta[k] = g_hp_meta[i]; g_hp_c[k++] = g_hp_c[i]; } }
    Log("HX: removed %d stack candidates, %d remain", g_hp_n - k, k); g_hp_n = k;
}
static void HpReport(void) {
    Log("HR: %d distinct code addresses hit a watch", g_hp_nh);
    for (int i = 0; i < g_hp_nh; ++i) { HpHit* h = &g_hp_hit[i];
        Log("HR[%d] slot %d %p rip exe+%llX count %d first value %llu  stack: %llX %llX %llX %llX %llX %llX", i, h->slot, (void*)h->addr, (unsigned long long)(h->rip - B), h->cnt, (unsigned long long)h->first,
            (unsigned long long)(h->st[0] - B), (unsigned long long)(h->st[1] - B), (unsigned long long)(h->st[2] - B), (unsigned long long)(h->st[3] - B), (unsigned long long)(h->st[4] - B), (unsigned long long)(h->st[5] - B));
        char mn[64] = "?"; { MEMORY_BASIC_INFORMATION m; char fn[260] = {0}; if (VirtualQuery((void*)h->rip, &m, sizeof m) && GetModuleFileNameA((HMODULE)m.AllocationBase, fn, sizeof fn)) { const char* q = strrchr(fn, '\\'); snprintf(mn, sizeof mn, "%s+%llX", q ? q + 1 : fn, (unsigned long long)(h->rip - (uint64_t)m.AllocationBase)); } }
        Log("HR[%d] code %s regs rcx %llX rdx %llX r8 %llX r9 %llX rsi %llX rdi %llX | exe return addrs (RVA):", i, mn, (unsigned long long)h->rg[0], (unsigned long long)h->rg[1], (unsigned long long)h->rg[2], (unsigned long long)h->rg[3], (unsigned long long)h->rg[4], (unsigned long long)h->rg[5]);
        for (int k = 0; k < h->nra; ++k) Log("HR[%d]   ret %llX", i, (unsigned long long)h->ra[k]); }
}

// ---- text search: the HUD may keep "N/7" as a string (narrow or UTF-16) instead of an integer ----
//   hsx <n> [den]   scan for "n/den" and "n / den" as ASCII and UTF-16; candidates keep width 8 (watch covers the first 8 bytes)
//   hnx <n> [den]   keep candidates that now read "n/den" (same variant)
static int g_hp_den = 7;
static int HpPat(int variant, int kind, int n, int den, uint8_t* out) {
    char t[24]; snprintf(t, sizeof t, variant ? "%d / %d" : "%d/%d", n, den); int L = (int)strlen(t);
    if (!kind) { memcpy(out, t, L); return L; }
    for (int i = 0; i < L; ++i) { out[2 * i] = (uint8_t)t[i]; out[2 * i + 1] = 0; } return 2 * L;
}
static __attribute__((noinline)) void HpTextRegion(const uint8_t* a, size_t sz, const uint8_t* pat, int pl, int meta, uint64_t s0, uint64_t s1, uint64_t m0, uint64_t m1) {
    __try { for (size_t o = 0; o + pl <= sz; ++o) if (a[o] == pat[0] && !memcmp(a + o, pat, pl)) { const uint64_t ad = (uint64_t)(a + o);
        if ((ad >= s0 && ad < s1) || (ad >= m0 && ad < m1)) continue; if (g_hp_n < g_hp_cap) { g_hp_meta[g_hp_n] = (uint8_t)meta; g_hp_c[g_hp_n++] = ad; } } } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
static void HpTextScan(int n, int den) {
    if (!g_hp_c) g_hp_c = (uint64_t*)VirtualAlloc(0, (size_t)g_hp_cap * 8, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!g_hp_meta) g_hp_meta = (uint8_t*)VirtualAlloc(0, (size_t)g_hp_cap, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!g_hp_c || !g_hp_meta) { Log("HSX: no memory"); return; }
    g_hp_n = 0; g_hp_w = 8; g_hp_den = den; const DWORD t0 = GetTickCount();
    const uint64_t s0 = (uint64_t)g_hp_c, s1 = s0 + (uint64_t)g_hp_cap * 8, m0 = (uint64_t)g_hp_meta, m1 = m0 + g_hp_cap;
    MEMORY_BASIC_INFORMATION mbi; uint8_t* p = 0;
    while (VirtualQuery(p, &mbi, sizeof mbi) == sizeof mbi) {
        uint8_t* nx = (uint8_t*)mbi.BaseAddress + mbi.RegionSize; const DWORD pr = mbi.Protect;
        if (mbi.State == MEM_COMMIT && (mbi.Type == MEM_PRIVATE || mbi.Type == MEM_IMAGE) && (pr & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE | PAGE_WRITECOPY))
            && !(pr & (PAGE_GUARD | PAGE_NOACCESS | PAGE_NOCACHE | PAGE_WRITECOMBINE)) && mbi.RegionSize < ((size_t)3 << 30))
            for (int v = 0; v < 2; ++v) for (int k = 0; k < 2; ++k) { uint8_t pat[64]; const int pl = HpPat(v, k, n, den, pat); HpTextRegion((const uint8_t*)mbi.BaseAddress, mbi.RegionSize, pat, pl, v | (k << 1), s0, s1, m0, m1); }
        if (nx <= p) break; p = nx;
    }
    int c[4] = {0, 0, 0, 0}; for (int i = 0; i < g_hp_n; ++i) c[g_hp_meta[i] & 3]++;
    Log("HSX: \"%d/%d\" -> %d candidates (ascii tight %d, ascii spaced %d, utf16 tight %d, utf16 spaced %d), %lu ms", n, den, g_hp_n, c[0], c[1], c[2], c[3], GetTickCount() - t0);
}
static void HpTextNext(int n, int den) {
    int k = 0;
    for (int i = 0; i < g_hp_n; ++i) { uint8_t pat[64]; const int m = g_hp_meta[i], pl = HpPat(m & 1, (m >> 1) & 1, n, den, pat); int ok = 0;
        __try { ok = !memcmp((const void*)g_hp_c[i], pat, pl); } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
        if (ok) { g_hp_meta[k] = (uint8_t)m; g_hp_c[k++] = g_hp_c[i]; } }
    Log("HNX: \"%d/%d\" -> %d of %d candidates remain", n, den, k, g_hp_n); g_hp_n = k;
}

// ---- pair search: the HUD keeps (killed, total) side by side, e.g. dwords 3,7 ----
//   hsp <k> <den>   every aligned (k,den) or (den,k) pair of 4-, 2- and 1-byte fields; candidate = the k field; then use hn <k+1> ... / hx / hl / hw
static __attribute__((noinline)) void HpPairRegion(const uint8_t* a, size_t sz, int k, int den, int w, uint64_t s0, uint64_t s1, uint64_t m0, uint64_t m1) {
    __try { for (size_t o = 0; o + 2 * w <= sz; o += w) { const uint64_t x = HpVal(a + o, w), y = HpVal(a + o + w, w); uint64_t ad = 0;
        if (x == (uint64_t)k && y == (uint64_t)den) ad = (uint64_t)(a + o); else if (x == (uint64_t)den && y == (uint64_t)k) ad = (uint64_t)(a + o + w); else continue;
        if ((ad >= s0 && ad < s1) || (ad >= m0 && ad < m1)) continue; if (g_hp_n < g_hp_cap) { g_hp_meta[g_hp_n] = (uint8_t)w; g_hp_c[g_hp_n++] = ad; } } } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
static __attribute__((noinline)) void HpPairRegionF(const uint8_t* a, size_t sz, int k, int den, int w, uint64_t s0, uint64_t s1, uint64_t m0, uint64_t m1) {
    __try { for (size_t o = 0; o + 2 * w <= sz; o += w) { double x, y; if (w == 4) { x = *(const float*)(a + o); y = *(const float*)(a + o + w); } else { x = *(const double*)(a + o); y = *(const double*)(a + o + w); }
        uint64_t ad = 0; if (x == (double)k && y == (double)den) ad = (uint64_t)(a + o); else if (x == (double)den && y == (double)k) ad = (uint64_t)(a + o + w); else continue;
        if ((ad >= s0 && ad < s1) || (ad >= m0 && ad < m1)) continue; if (g_hp_n < g_hp_cap) { g_hp_meta[g_hp_n] = (uint8_t)(0x80 | w); g_hp_c[g_hp_n++] = ad; } } } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
static void HpPairScan(int k, int den) {
    if (!g_hp_c) g_hp_c = (uint64_t*)VirtualAlloc(0, (size_t)g_hp_cap * 8, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!g_hp_meta) g_hp_meta = (uint8_t*)VirtualAlloc(0, (size_t)g_hp_cap, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!g_hp_c || !g_hp_meta) { Log("HSP: no memory"); return; }
    g_hp_n = 0; g_hp_w = 0; const DWORD t0 = GetTickCount();
    const uint64_t s0 = (uint64_t)g_hp_c, s1 = s0 + (uint64_t)g_hp_cap * 8, m0 = (uint64_t)g_hp_meta, m1 = m0 + g_hp_cap;
    MEMORY_BASIC_INFORMATION mbi; uint8_t* p = 0;
    while (VirtualQuery(p, &mbi, sizeof mbi) == sizeof mbi) {
        uint8_t* nx = (uint8_t*)mbi.BaseAddress + mbi.RegionSize; const DWORD pr = mbi.Protect;
        if (mbi.State == MEM_COMMIT && (mbi.Type == MEM_PRIVATE || mbi.Type == MEM_IMAGE) && (pr & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE | PAGE_WRITECOPY))
            && !(pr & (PAGE_GUARD | PAGE_NOACCESS | PAGE_NOCACHE | PAGE_WRITECOMBINE)) && mbi.RegionSize < ((size_t)3 << 30))
        {
            for (int w = 4; w >= 1; w >>= 1) HpPairRegion((const uint8_t*)mbi.BaseAddress, mbi.RegionSize, k, den, w, s0, s1, m0, m1);
            if (k != 0) { HpPairRegionF((const uint8_t*)mbi.BaseAddress, mbi.RegionSize, k, den, 4, s0, s1, m0, m1); HpPairRegionF((const uint8_t*)mbi.BaseAddress, mbi.RegionSize, k, den, 8, s0, s1, m0, m1); }
        }
        if (nx <= p) break; p = nx;
    }
    int c[5] = {0, 0, 0, 0, 0}, fl = 0, db = 0; for (int i = 0; i < g_hp_n; ++i) { if (g_hp_meta[i] == 0x84) ++fl; else if (g_hp_meta[i] == 0x88) ++db; else c[g_hp_meta[i] & 7]++; }
    Log("HSP: pair (%d,%d) -> %d candidates (dword %d, word %d, byte %d, float %d, double %d), %lu ms", k, den, g_hp_n, c[4], c[2], c[1], fl, db, GetTickCount() - t0);
}

// ---- string search over ALL readable memory (also read-only localisation tables) ----
//   hss <text...>   find the text as ASCII/UTF-8 (meta 0) and UTF-16 (meta 1); candidates keep width 8; hl prints a preview; hw <i> r <slot> = READ watch on the first 8 bytes
static void HpStrScan(const char* txt) {
    if (!g_hp_c) g_hp_c = (uint64_t*)VirtualAlloc(0, (size_t)g_hp_cap * 8, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!g_hp_meta) g_hp_meta = (uint8_t*)VirtualAlloc(0, (size_t)g_hp_cap, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!g_hp_c || !g_hp_meta) { Log("HSS: no memory"); return; }
    uint8_t pa[128], pw[256]; int L = (int)strlen(txt); if (L > 100) L = 100; while (L > 0 && (txt[L - 1] == '\r' || txt[L - 1] == '\n' || txt[L - 1] == ' ')) --L;
    memcpy(pa, txt, L); for (int i = 0; i < L; ++i) { pw[2 * i] = (uint8_t)txt[i]; pw[2 * i + 1] = 0; }
    g_hp_n = 0; g_hp_w = 8; const DWORD t0 = GetTickCount();
    const uint64_t s0 = (uint64_t)g_hp_c, s1 = s0 + (uint64_t)g_hp_cap * 8, m0 = (uint64_t)g_hp_meta, m1 = m0 + g_hp_cap;
    MEMORY_BASIC_INFORMATION mbi; uint8_t* p = 0;
    while (VirtualQuery(p, &mbi, sizeof mbi) == sizeof mbi) {
        uint8_t* nx = (uint8_t*)mbi.BaseAddress + mbi.RegionSize; const DWORD pr = mbi.Protect;
        if (mbi.State == MEM_COMMIT && (pr & (PAGE_READONLY | PAGE_READWRITE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_WRITECOPY))
            && !(pr & (PAGE_GUARD | PAGE_NOACCESS | PAGE_NOCACHE | PAGE_WRITECOMBINE)) && mbi.RegionSize < ((size_t)3 << 30)) {
            HpTextRegion((const uint8_t*)mbi.BaseAddress, mbi.RegionSize, pa, L, 0, s0, s1, m0, m1);
            HpTextRegion((const uint8_t*)mbi.BaseAddress, mbi.RegionSize, pw, 2 * L, 1, s0, s1, m0, m1); }
        if (nx <= p) break; p = nx;
    }
    int c[2] = {0, 0}; for (int i = 0; i < g_hp_n; ++i) c[g_hp_meta[i] & 1]++;
    Log("HSS: \"%s\" -> %d candidates (ascii %d, utf16 %d), %lu ms", txt, g_hp_n, c[0], c[1], GetTickCount() - t0);
}
static void HpPreview(int cnt) {
    for (int i = 0; i < g_hp_n && i < cnt; ++i) { char b[72]; int k = 0; const uint8_t* a = (const uint8_t*)g_hp_c[i]; const int wide = g_hp_meta ? (g_hp_meta[i] & 1) : 0;
        __try { for (int j = 0; j < 64 && k < 56; ++j) { const uint8_t ch = wide ? a[2 * j] : a[j]; b[k++] = (ch >= 32 && ch < 127) ? (char)ch : '.'; } } __except (EXCEPTION_EXECUTE_HANDLER) {}
        b[k] = 0; MEMORY_BASIC_INFORMATION m; VirtualQuery((void*)g_hp_c[i], &m, sizeof m);
        Log("HP[%d] %p %s prot %lX type %lX region %p+%llX \"%s\"", i, (void*)g_hp_c[i], wide ? "utf16" : "ascii", (unsigned long)m.Protect, (unsigned long)m.Type, m.AllocationBase, (unsigned long long)((uint64_t)m.BaseAddress - (uint64_t)m.AllocationBase + (g_hp_c[i] - (uint64_t)m.BaseAddress)), b); }
}
