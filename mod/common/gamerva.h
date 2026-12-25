// gamerva.h (Nioh3Training, C) - every fixed game address goes through Grva(rva) (tools/check_fixed_rvas.py enforces it).
// Port of mod/Nioh3EngineFix/src/gamerva.{h,cpp}: rva is the v2.02 RVA; on the known build (TimeDateStamp + SizeOfImage match) Grva()
// returns it unchanged - zero cost, no behaviour change. On another build the RVA's byte pattern (rvas.json -> rvas_gen.h, made by
// tools/gen_rvas.py) is looked up in the running image and the RVA on THIS build is returned; 0 if the pattern is missing / not
// unique, or the RVA is not in the table (never guess). Kinds:
//   GRV_CODE    the bytes at rva - offset match `pattern` exactly once in the executable sections -> rva = hit + offset
//   GRV_GLOBAL  data slot: rip-relative anchor instruction found by pattern; rva = anchor + insnLen + disp32 + addend
//   GRV_IAT     import slot dll!func (or dll!#ordinal): found in the import directory by name (no pattern)
//   GRV_NONE    no unique pattern exists: known build only, 0 elsewhere
// Older builds: where an older game version compiled the same code differently, the row has that version's pattern as well (rvas.json "older"
// -> k_grolder, GR_OLDER_COUNT rows). It is looked for only when the row's own pattern has NO match at all; the own patterns are never loosened.
// Included once, by training.c, right after <windows.h>. GrInit(B, Log) in DllMain; GrVerify() once .text is decrypted
// (code_wait.h GrWaitCode).
#pragma once
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rvas_gen.h"
#include "../shared/known_build.h"
#include "../shared/pattern_skip.h"  /* #159253 */
#include "../shared/code_settle.h"

static int g_gr_known = 1;
static uintptr_t g_gr_base;
static uint32_t g_gr_hi;
static void (*g_gr_log)(const char*, ...);
static const char* g_gr_mod = "Training";  // owner named in GrVerify's Report lines (a module DLL sets its own name before GrVerify)
static struct { const uint8_t* p; size_t n; } g_gr_exec[16];
static int g_gr_nexec;
static volatile LONG g_gr_cache[GR_COUNT];  // resolved rva + 1 (0 = not tried, 1 = failed); a race only repeats the same lookup
// A miss before GrVerify is not remembered for the session (the code may still be encrypted): g_gr_miss[i] = the code sample it was
// made on, scanned for again only once the code has changed. GrVerify ends this (g_gr_settled): from then on a miss is final.
static volatile LONG g_gr_miss[GR_COUNT];
static volatile LONG g_gr_settled;
static volatile LONG g_gr_sample_tick, g_gr_sample_since;  // when the last sample was taken / when its id was first seen
static volatile LONG g_gr_sample_id;                       // 0 = encrypted
static volatile LONG g_gr_scans;        // whole-exe scans made (tests)

typedef struct { uint8_t b[160]; uint8_t m[160]; size_t n; } GrPat;
static int GrParse(const char* s, GrPat* p) {
    p->n = 0;
    for (const char* c = s; *c && p->n < sizeof p->b;) {
        while (*c == ' ') ++c;
        if (!*c) break;
        if (c[0] == '?') { p->b[p->n] = 0; p->m[p->n++] = 0; }
        else { char h[3] = {c[0], c[1], 0}; p->b[p->n] = (uint8_t)strtoul(h, 0, 16); p->m[p->n++] = 1; }
        c += 2;
    }
    return p->n > 0;
}
static __attribute__((noinline)) int GrMatchAt(const uint8_t* q, const GrPat* p, size_t skipLo, size_t skipHi) {
    __try {
        for (size_t i = 0; i < p->n; ++i)
            if (p->m[i] && !(i >= skipLo && i < skipHi) && q[i] != p->b[i]) return 0;
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static void GrAnchor(const GrPat* p, size_t* off, size_t* len) {  // longest literal run = memchr anchor
    *off = *len = 0;
    for (size_t i = 0, cur = 0, st = 0; i < p->n; ++i) {
        if (!p->m[i]) { cur = 0; continue; }
        if (cur == 0) st = i;
        if (++cur > *len) { *len = cur; *off = st; }
    }
}
// matches in the executable sections (stops at 2); *hit = first match
static __attribute__((noinline)) int GrScan(const GrPat* p, const uint8_t** hit) {
    size_t ao, al;
    GrAnchor(p, &ao, &al);
    if (!al) return -1;
    InterlockedIncrement(&g_gr_scans);
    int n = 0;
    for (int k = 0; k < g_gr_nexec; ++k) {
        const uint8_t* lo = g_gr_exec[k].p;
        const uint8_t* hi = lo + g_gr_exec[k].n;
        __try {
            for (const uint8_t* cur = lo + ao; cur + (p->n - ao) <= hi;) {
                const uint8_t* f = (const uint8_t*)memchr(cur, p->b[ao], (size_t)(hi - cur));
                if (!f || f + (p->n - ao) > hi) break;
                const uint8_t* st = f - ao;
                if (st >= lo && !memcmp(f, p->b + ao, al) && GrMatchAt(st, p, 0, 0)) {
                    if (n++ == 0) *hit = st;
                    if (n >= 2) return n;
                }
                cur = f + 1;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
    }
    return n;
}
static const IMAGE_NT_HEADERS64* GrNt(void) { return (const IMAGE_NT_HEADERS64*)(g_gr_base + ((const IMAGE_DOS_HEADER*)g_gr_base)->e_lfanew); }
static uint32_t GrIatSlot(const char* name) {  // "KERNEL32.dll!ReadFile" or "XINPUT1_4.dll!#2"
    const char* bang = strchr(name, '!');
    if (!bang) return 0;
    const IMAGE_DATA_DIRECTORY dir = GrNt()->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return 0;
    for (const IMAGE_IMPORT_DESCRIPTOR* d = (const IMAGE_IMPORT_DESCRIPTOR*)(g_gr_base + dir.VirtualAddress); d->Name; ++d) {
        const char* dn = (const char*)(g_gr_base + d->Name);
        if (_strnicmp(dn, name, (size_t)(bang - name)) || dn[bang - name]) continue;
        const IMAGE_THUNK_DATA64* ilt = (const IMAGE_THUNK_DATA64*)(g_gr_base + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        for (uint32_t k = 0; ilt[k].u1.AddressOfData; ++k) {
            if (IMAGE_SNAP_BY_ORDINAL64(ilt[k].u1.Ordinal)) {
                if (bang[1] == '#' && IMAGE_ORDINAL64(ilt[k].u1.Ordinal) == strtoul(bang + 2, 0, 10)) return d->FirstThunk + 8 * k;
                continue;
            }
            const IMAGE_IMPORT_BY_NAME* ibn = (const IMAGE_IMPORT_BY_NAME*)(g_gr_base + (uint32_t)ilt[k].u1.AddressOfData);
            if (!strcmp((const char*)ibn->Name, bang + 1)) return d->FirstThunk + 8 * k;
        }
    }
    return 0;
}
static uint32_t GrExpected(const GrDef* d) { return (d->kind == GRV_GLOBAL ? d->anchor : d->rva) - d->offset; }  // v2.02 match start
static uint32_t GrFromHit(const GrDef* d, const uint8_t* hit) {  // the only match of d's pattern -> the rva it stands for
    const uintptr_t site = (uintptr_t)hit + d->offset;
    if (d->kind == GRV_CODE) return (uint32_t)(site - g_gr_base);
    int32_t disp = 0;
    memcpy(&disp, (const void*)(site + d->dispOff), 4);
    const int64_t r = (int64_t)(site - g_gr_base) + d->insnLen + disp + d->addend;
    return r > 0 && (uint64_t)r < g_gr_hi ? (uint32_t)r : 0;
}
static uint32_t GrResolveOne(int i) {
    const GrDef* d = &k_grdefs[i];
    if (d->kind == GRV_IAT) return GrIatSlot(d->iat);
    if (d->kind == GRV_NONE) return 0;
    GrPat p; const uint8_t* hit = 0;
    if (!GrParse(d->pattern, &p)) return 0;
    const int n = GrScan(&p, &hit);
    if (n == 1) return GrFromHit(d, hit);
#ifdef GR_OLDER_COUNT
    for (int k = 0; n == 0 && k < GR_OLDER_COUNT; ++k) {
        const GrDef* o = &k_grolder[k];
        if (o->rva != d->rva || !GrParse(o->pattern, &p) || GrScan(&p, &hit) != 1) continue;
        const uint32_t r = GrFromHit(o, hit);
        if (r) return r;
    }
#endif
    return 0;
}
static int GrIndex(uint32_t rva) {  // k_grdefs is sorted by rva
    int lo = 0, hi = GR_COUNT - 1;
    while (lo <= hi) { int mid = (lo + hi) / 2; if (k_grdefs[mid].rva == rva) return mid; if (k_grdefs[mid].rva < rva) lo = mid + 1; else hi = mid - 1; }
    return -1;
}
static N3CodeSample GrSampleNow(void) {  // of the largest code section (.text)
    int big = -1;
    for (int k = 0; k < g_gr_nexec; ++k)
        if (big < 0 || g_gr_exec[k].n > g_gr_exec[big].n) big = k;
    const N3CodeSample s = n3cs_sample(big < 0 ? 0 : g_gr_exec[big].p, big < 0 ? 0 : g_gr_exec[big].n);
    const LONG id = s.encrypted ? 0 : (LONG)s.id, now = (LONG)GetTickCount();
    if (InterlockedExchange(&g_gr_sample_id, id) != id) InterlockedExchange(&g_gr_sample_since, now);
    InterlockedExchange(&g_gr_sample_tick, now);
    return s;
}
// Lookup of a code / global entry before GrVerify: 0 = not found yet, ask again.
static uint32_t GrResolveUnsettled(int i) {
    const DWORD now = GetTickCount();
    if (g_gr_sample_tick != (LONG)now || !g_gr_sample_id || now - (DWORD)g_gr_sample_since < N3CS_STABLE_MS) GrSampleNow();
    const LONG seen = g_gr_sample_id;
    if (!seen || seen == g_gr_miss[i]) return 0;
    for (int tries = 0; tries < 3; ++tries) {
        const N3CodeSample before = GrSampleNow();
        if (before.encrypted) return 0;
        const uint32_t r = GrResolveOne(i);
        if (!r) { g_gr_miss[i] = (LONG)before.id; return 0; }
        if (GrSampleNow().id != before.id) continue;  // code changed during the scan: "exactly one match" is not proven
        g_gr_cache[i] = (LONG)r + 1;
        return r;
    }
    return 0;
}
static uint32_t Gr_Resolve(uint32_t rva) {
    const int i = GrIndex(rva);
    if (i < 0) return 0;  // not in rvas.json: never guess on a foreign build
    LONG c = g_gr_cache[i];
    if (!c && !g_gr_settled && (k_grdefs[i].kind == GRV_CODE || k_grdefs[i].kind == GRV_GLOBAL)) return GrResolveUnsettled(i);
    if (!c) { c = (LONG)GrResolveOne(i) + 1; g_gr_cache[i] = c; }
    return (uint32_t)c - 1;
}
static inline uint32_t Grva(uint32_t rva) { return g_gr_known ? rva : Gr_Resolve(rva); }
// #anybuild: a game FUNCTION called through Grva. On a build where its pattern is missing Grva() is 0 and B + 0 is the PE header:
// calling it would crash. GrFn(rva) (a macro: the module's B at the call site) gives the function's address on this build, or GrNoFn,
// which touches nothing and returns 0 (rax and xmm0), with one log line per address - the call is skipped, never made to B + 0.
// Every call through Grva is written ((T)GrFn(0x...))(args) (tests/test_anybuild_patterns.py checks no (B + Grva(..)) call is left).
__attribute__((naked, used)) static void GrNoFn(void) { __asm__ volatile("xorl %eax, %eax\n\txorps %xmm0, %xmm0\n\tret"); }
static volatile LONG g_gr_nofn_logged[GR_COUNT + 1];  // [GR_COUNT] = an rva that is not in rvas.json at all
static __attribute__((unused)) uintptr_t GrFnAt(uintptr_t base, uint32_t rva) {
    const uint32_t r = Grva(rva);
    if (r >= 0x1000u) return base + r;
    const int i = GrIndex(rva);
    if (!InterlockedExchange(&g_gr_nofn_logged[i < 0 ? GR_COUNT : i], 1) && g_gr_log)
        g_gr_log("game function %X not found on this build: every call to it is skipped (returns 0)", rva);
    return (uintptr_t)&GrNoFn;
}
#define GrFn(rva) GrFnAt((uintptr_t)B, (rva))

// A mod's per-frame tick from Core's tick_add. It is skipped while the mod's own thread still looks its addresses up (addr_ahead.h), so
// that no lookup, which is a search of the whole game code, runs on the game's thread. Same order, gate and handle as tick_add.
static volatile LONG g_gr_ahead_busy;  // 1 = that thread is not done yet
typedef struct { void (*fn)(void*); void* ctx; } GrTick;
static __attribute__((unused)) void GrTickRun(void* t) { const GrTick* k = (const GrTick*)t; if (!g_gr_ahead_busy) k->fn(k->ctx); }
static __attribute__((unused)) int GrTickAdd(int (*add)(int, void (*)(void*), void*, volatile long*, const char*), int order, void (*fn)(void*), void* ctx, volatile long* gate, const char* owner) {
    if (!g_gr_ahead_busy) return add(order, fn, ctx, gate, owner);  // no lookup, or done already
    static GrTick k[4]; static volatile LONG n;
    const LONG i = InterlockedIncrement(&n) - 1;
    if (i >= (LONG)(sizeof k / sizeof *k)) { if (g_gr_log) g_gr_log("%s: too many ticks, one is not added", owner); return 0; }
    k[i].fn = fn; k[i].ctx = ctx;
    return add(order, GrTickRun, &k[i], gate, owner);
}

// DllMain: right after the image base is known (PE header only; .text may still be encrypted).
static void GrInit(uintptr_t base, void (*log)(const char*, ...)) {
    g_gr_base = base; g_gr_log = log;
    g_gr_nexec = 0;  // a second GrInit must not append the sections again
    const IMAGE_NT_HEADERS64* nt = GrNt();
    g_gr_hi = nt->OptionalHeader.SizeOfImage;
    const IMAGE_SECTION_HEADER* sh = IMAGE_FIRST_SECTION(nt);
    for (int k = 0; k < nt->FileHeader.NumberOfSections && g_gr_nexec < 16; ++k)
        if (sh[k].Characteristics & IMAGE_SCN_MEM_EXECUTE) { g_gr_exec[g_gr_nexec].p = (const uint8_t*)(base + sh[k].VirtualAddress); g_gr_exec[g_gr_nexec++].n = sh[k].Misc.VirtualSize; }
    /* #77: shared check (mod/shared/known_build.h): the Steam exe, or v2.02 without the Steam DRM wrapper */
    {
        const int kind = n3kb_classify(base);
        g_gr_known = kind != N3KB_UNKNOWN && GR_BUILD_TIMESTAMP == N3KB_STAMP && GR_BUILD_SIZE_OF_IMAGE == N3KB_SIZE_STEAM;
        if (kind == N3KB_STRIPPED && log) log("known-stripped: v2.02 code without the Steam DRM wrapper (SizeOfImage 0x%X)", (unsigned)nt->OptionalHeader.SizeOfImage);
    }
}
static __attribute__((noinline)) int GrScanSectionBatch(
    const uint8_t* lo, const uint8_t* hi,
    const int32_t* hd, const int32_t* nx,
    const GrPat* ps, const uint16_t* ao,
    int* hs, const uint8_t** fh) {
    if (!lo || hi - lo < 2) return 1;
    const uint8_t* end = hi - 1;
    __try {
        for (const uint8_t* q = lo; q < end; ++q) {
            uint16_t k = (uint16_t)q[0] | ((uint16_t)q[1] << 8);
            int32_t idx = hd[k];
            while (idx >= 0) {
                if (hs[idx] < 2) {
                    const GrPat* p = &ps[idx];
                    const uint8_t* st = q - ao[idx];
                    if (st >= lo && st + p->n <= hi) {
                        int ok = 1;
                        for (size_t j = 0; j < p->n; ++j) {
                            if (p->m[j] && st[j] != p->b[j]) { ok = 0; break; }
                        }
                        if (ok) {
                            if (hs[idx]++ == 0) fh[idx] = st;
                        }
                    }
                }
                idx = nx[idx];
            }
        }
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
// One pass over the code for the rows of `defs` with batched[i] != 0; a row that cannot be looked for gets batched[i] = 0. hits[i] = its
// matches (stops at 2), firstHit[i] = the first one. 0 = nothing was searched, or the code could not be read.
static int GrBatchRows(const GrDef* defs, int count, uint8_t* batched, int* hits, const uint8_t** firstHit) {
    GrPat* pats = (GrPat*)calloc((size_t)count, sizeof(GrPat));
    uint16_t* aoff = (uint16_t*)calloc((size_t)count, sizeof(uint16_t));
    int32_t* head = (int32_t*)malloc(65536 * sizeof(int32_t));
    int32_t* next = (int32_t*)malloc((size_t)count * sizeof(int32_t));
    if (!pats || !aoff || !head || !next) {
        free(pats); free(aoff); free(head); free(next);
        return 0;
    }
    for (int k = 0; k < 65536; ++k) head[k] = -1;
    for (int i = 0; i < count; ++i) next[i] = -1;

    int queued = 0;
    for (int i = 0; i < count; ++i) {
        if (!batched[i]) continue;
        batched[i] = 0;
        const GrDef* d = &defs[i];
        if (d->kind != GRV_CODE && d->kind != GRV_GLOBAL) continue;
        if (!GrParse(d->pattern, &pats[i])) continue;
        int best = -1, bestScore = -1;
        const GrPat* p = &pats[i];
        for (size_t j = 0; j + 1 < p->n; ++j) {
            if (!p->m[j] || !p->m[j + 1]) continue;
            uint16_t k = (uint16_t)p->b[j] | ((uint16_t)p->b[j + 1] << 8);
            int score = 10;
            if (k == 0x0000 || k == 0xFFFF || k == 0xCCCC || k == 0x9090) score = 0;
            else if (p->b[j] == 0x48 && (p->b[j + 1] == 0x8B || p->b[j + 1] == 0x89 || p->b[j + 1] == 0x83 || p->b[j + 1] == 0x8D || p->b[j + 1] == 0x85)) score = 1;
            else if (p->b[j] == 0x4C && (p->b[j + 1] == 0x8B || p->b[j + 1] == 0x89 || p->b[j + 1] == 0x8D)) score = 2;
            else if (p->b[j] == 0x24 && (p->b[j + 1] == 0x08 || p->b[j + 1] == 0x10 || p->b[j + 1] == 0x18 || p->b[j + 1] == 0x20 || p->b[j + 1] == 0x28 || p->b[j + 1] == 0x30)) score = 2;
            else if (k == 0xC085 || k == 0xC985 || k == 0xC033 || k == 0x840F || k == 0x850F || k == 0x0001 || k == 0x0100) score = 2;
            else if (p->b[j] == 0x00 || p->b[j + 1] == 0x00 || p->b[j] == 0xFF || p->b[j + 1] == 0xFF) score = 4;
            if (score > bestScore) { bestScore = score; best = (int)j; if (score >= 10) break; }
        }
        if (best < 0) continue;
        aoff[i] = (uint16_t)best;
        uint16_t key = (uint16_t)p->b[best] | ((uint16_t)p->b[best + 1] << 8);
        next[i] = head[key];
        head[key] = i;
        batched[i] = 1;
        ++queued;
    }
    int ok = queued > 0;
    for (int s = 0; ok && s < g_gr_nexec; ++s) {
        if (!GrScanSectionBatch(g_gr_exec[s].p, g_gr_exec[s].p + g_gr_exec[s].n, head, next, pats, aoff, hits, firstHit))
            ok = 0;
    }
    free(pats); free(aoff); free(head); free(next);
    return ok;
}
#ifdef GR_OLDER_COUNT
// The rows without any match, once more with the patterns of older builds: a second pass, made only if such a row has one.
static void GrBatchOlder(const uint8_t* batched, const int* hits, uint32_t* found) {
    uint8_t want[GR_OLDER_COUNT] = {0};
    int h[GR_OLDER_COUNT] = {0}, any = 0;
    const uint8_t* at[GR_OLDER_COUNT] = {0};
    for (int k = 0; k < GR_OLDER_COUNT; ++k) {
        const int i = GrIndex(k_grolder[k].rva);
        if (i >= 0 && batched[i] && !hits[i]) want[k] = 1, any = 1;
    }
    if (!any || !GrBatchRows(k_grolder, GR_OLDER_COUNT, want, h, at)) return;
    for (int k = 0; k < GR_OLDER_COUNT; ++k) {
        const int i = GrIndex(k_grolder[k].rva);
        if (want[k] && h[k] == 1 && !found[i]) found[i] = GrFromHit(&k_grolder[k], at[k]);
    }
}
#endif
// Every entry with out[i] == 0: out[i] = rva + 1, or 1 = not (uniquely) found.
static void GrBatchInto(volatile LONG* out) {
    if (g_gr_nexec <= 0 || GR_COUNT <= 0) return;
    uint8_t* batched = (uint8_t*)calloc((size_t)GR_COUNT, 1);
    int* hits = (int*)calloc((size_t)GR_COUNT, sizeof(int));
    const uint8_t** firstHit = (const uint8_t**)calloc((size_t)GR_COUNT, sizeof(const uint8_t*));
    uint32_t* found = (uint32_t*)calloc((size_t)GR_COUNT, sizeof(uint32_t));
    if (batched && hits && firstHit && found) {
        for (int i = 0; i < GR_COUNT; ++i) batched[i] = out[i] == 0;
        if (GrBatchRows(k_grdefs, GR_COUNT, batched, hits, firstHit)) {
            for (int i = 0; i < GR_COUNT; ++i)
                if (batched[i] && hits[i] == 1 && firstHit[i]) found[i] = GrFromHit(&k_grdefs[i], firstHit[i]);
#ifdef GR_OLDER_COUNT
            GrBatchOlder(batched, hits, found);
#endif
            for (int i = 0; i < GR_COUNT; ++i)
                if (batched[i] && out[i] == 0) out[i] = (LONG)found[i] + 1;
        }
    }
    free(batched); free(hits); free(firstHit); free(found);
}
static void GrResolveAllBatch(void) { GrBatchInto(g_gr_cache); }

// Once .text is decrypted: logs "game RVAs (rvas.json, N entries): ..."; returns the number of entries NOT found at their expected
// place (known build) / not resolved (other build, which also fills the cache so later lookups are a table read).
static int GrVerify(void) {
    if (!g_gr_base) return -1;
    const DWORD t0 = GetTickCount();
    if (!g_gr_known && !GrSampleNow().encrypted) {
        // the caller says the code is ready; from here on a miss is final - unless it is plainly still encrypted (a wait gave up)
        InterlockedExchange(&g_gr_settled, 1);
        GrResolveAllBatch();
    }
    int ok = 0, iat = 0, none = 0, bad = 0, hooked = 0;
    char miss[512] = "";
    for (int i = 0; i < GR_COUNT; ++i) {
        const GrDef* d = &k_grdefs[i];
        int good = 0; GrPat p;
        if (d->kind == GRV_NONE) { ++none; continue; }
        if (!g_gr_known) good = Gr_Resolve(d->rva) != 0;
        else if (d->kind == GRV_IAT) { good = GrIatSlot(d->iat) == d->rva; iat += good; }
        else {
            const uint8_t* at = (const uint8_t*)(g_gr_base + GrExpected(d));
            if (GrParse(d->pattern, &p) && GrMatchAt(at, &p, 0, 0)) good = 1;
            else if (d->kind == GRV_CODE && GrParse(d->pattern, &p) && (at[d->offset] == 0xE9 || at[d->offset] == 0xCC || (at[d->offset] == 0xFF && at[d->offset + 1] == 0x25)) && GrMatchAt(at, &p, (size_t)d->offset, (size_t)d->offset + 16)) { good = 1; ++hooked; }  // a hook already sits on the site
        }
        if (good) ++ok;
        else {
            ++bad; size_t l = strlen(miss); if (l < sizeof miss - 12) snprintf(miss + l, sizeof miss - l, " %X", d->rva);
            if (!g_gr_known) {  /* #159253: Grva() reads 0 here, the code using it stays off on this build; one Report line */
                PSkip_NoteAddr(g_gr_mod, d->rva, d->kind == GRV_IAT ? d->iat : NULL);
            }
        }
    }
    if (g_gr_log)
        g_gr_log("game RVAs (rvas.json, %d entries): %d %s (%d with a hook on them, %d imports by name), %d missing%s%s, %d without a pattern (known build only) [%lu ms]",
                 GR_COUNT, ok, g_gr_known ? "verified at their v2.02 place" : "resolved by pattern on this build", hooked, iat, bad, bad ? ":" : "", miss, none, GetTickCount() - t0);
    return bad;
}
