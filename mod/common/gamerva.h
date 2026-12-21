// gamerva.h (Nioh3Training, C) - every fixed game address goes through Grva(rva) (tools/check_fixed_rvas.py enforces it).
// Port of mod/Nioh3EngineFix/src/gamerva.{h,cpp}: rva is the v2.02 RVA; on the known build (TimeDateStamp + SizeOfImage match) Grva()
// returns it unchanged - zero cost, no behaviour change. On another build the RVA's byte pattern (rvas.json -> rvas_gen.h, made by
// tools/gen_rvas.py) is looked up in the running image and the RVA on THIS build is returned; 0 if the pattern is missing / not
// unique, or the RVA is not in the table (never guess). Kinds:
//   GRV_CODE    the bytes at rva - offset match `pattern` exactly once in the executable sections -> rva = hit + offset
//   GRV_GLOBAL  data slot: rip-relative anchor instruction found by pattern; rva = anchor + insnLen + disp32 + addend
//   GRV_IAT     import slot dll!func (or dll!#ordinal): found in the import directory by name (no pattern)
//   GRV_NONE    no unique pattern exists: known build only, 0 elsewhere
// Included once, by training.c, right after <windows.h>. GrInit(B, Log) in DllMain; GrVerify() once .text is decrypted.
#pragma once
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rvas_gen.h"
#include "../shared/known_build.h"
#include "../shared/pattern_skip.h"  /* #159253 */

static int g_gr_known = 1;
// v3.00.01 (PE stamp 6B1FC343, 2026-12-16): the code was rebuilt, so v2.02 RVAs are translated by an offline-verified table (research/port_v3,
// PORT_V3.md). Only entries that were checked against the new disassembly are listed; every other RVA reads 0 on this build (feature off).
#define GR_PORT_STAMP 0x6B1FC343u
#define GR_PORT_SIZE 0x567A000u
#define GR_PORT2_STAMP 0x6B223E95u   // Steam patch of 2026-12-18 on top of v3.00.01: same code, ~15% of the RVAs moved (port_v3b_gen.h)
#define GR_PORT2_SIZE 0x567B000u
static int g_gr_port;
#include "port_table_gen.h"
// struct field offsets that moved in v3.00.01 (found by aligning ~80 old/new function pairs, PORT_V3.md). Used by the observe-only logs; the
// AI features keep their v2.02 literals and stay off on this build until each one is ported.
#define OFF_PLAYER_SLOT (g_gr_port ? 0x1360 : 0xCD * 0x18)  // [mgr + x] = player chr
#define OFF_ROLE        (g_gr_port ? 0x1AE4 : 0x1AA4)       // brain: role (1 = attacker slot taker)
#define OFF_WANT        (g_gr_port ? 0x3BA : 0x3B5)         // brain: want-to-attack flag
#define OFF_WANT2       (g_gr_port ? 0x515 : 0x50B)         // brain: set to 1 when the want is cancelled
#define OFF_TIMER       (g_gr_port ? 0xFB4 : 0xF9C)         // brain: attack countdown
#define OFF_BRAINFLAG   (g_gr_port ? 0x1515 : 0x14E5)       // brain: exclusion flag (native excl getter)
#define OFF_MOVECOMP    (g_gr_port ? 0xB110 : 0xB100)       // [chr+E0]+x: component read by the select hook
#define OFF_ENEMYFLAG   (g_gr_port ? 0xAB94 : 0xAB84)       // chr: -1 = regular enemy
#define OFF_PARAM       (g_gr_port ? 0xABC0 : 0xABB0)       // chr: enemy param id
#define OFF_BEH         (g_gr_port ? 0x1AE8 : 0x1AA8)       // brain: behaviour code
#define OFF_WEIGHTS     (g_gr_port ? 0x900 : 0x8EC)         // brain: move weight table
#define OFF_MODE        (g_gr_port ? 0x1430 : 0x1420)       // brain: selector mode
#define OFF_FORM        (g_gr_port ? 0x194C : 0x191C)       // brain: form (best-effort)
#define OFF_PHASE       (g_gr_port ? 0x1078 : 0x1060)       // brain: phase (best-effort)
#include "port_v3b_gen.h"
static int g_gr_port2;   // 6B223E95: every v3.00.01 RVA goes through k_grv3b first
static inline uint32_t Gv(uint32_t rva) { if (g_gr_port2) for (size_t i = 0; i < sizeof k_grv3b / sizeof k_grv3b[0]; ++i) if (k_grv3b[i].o == rva) return k_grv3b[i].n; return rva; }
static uint32_t GrPortLookup(uint32_t rva) { for (size_t i = 0; i < sizeof k_grport / sizeof k_grport[0]; ++i) if (k_grport[i].o == rva) return Gv(k_grport[i].n); return 0; }
static uintptr_t g_gr_base;
static uint32_t g_gr_hi;
static void (*g_gr_log)(const char*, ...);
static const char* g_gr_mod = "Training";  // owner named in GrVerify's Report lines (a module DLL sets its own name before GrVerify)
static struct { const uint8_t* p; size_t n; } g_gr_exec[16];
static int g_gr_nexec;
static volatile LONG g_gr_cache[GR_COUNT];  // resolved rva + 1 (0 = not tried, 1 = failed); a race only repeats the same lookup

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
static uint32_t GrResolveOne(int i) {
    const GrDef* d = &k_grdefs[i];
    if (d->kind == GRV_IAT) return GrIatSlot(d->iat);
    if (d->kind == GRV_NONE) return 0;
    GrPat p; const uint8_t* hit = 0;
    if (!GrParse(d->pattern, &p) || GrScan(&p, &hit) != 1) return 0;
    const uintptr_t site = (uintptr_t)hit + d->offset;
    if (d->kind == GRV_CODE) return (uint32_t)(site - g_gr_base);
    int32_t disp = 0;
    memcpy(&disp, (const void*)(site + d->dispOff), 4);
    const int64_t r = (int64_t)(site - g_gr_base) + d->insnLen + disp + d->addend;
    return r > 0 && (uint64_t)r < g_gr_hi ? (uint32_t)r : 0;
}
static int GrIndex(uint32_t rva) {  // k_grdefs is sorted by rva
    int lo = 0, hi = GR_COUNT - 1;
    while (lo <= hi) { int mid = (lo + hi) / 2; if (k_grdefs[mid].rva == rva) return mid; if (k_grdefs[mid].rva < rva) lo = mid + 1; else hi = mid - 1; }
    return -1;
}
static uint32_t Gr_Resolve(uint32_t rva) {
    const int i = GrIndex(rva);
    if (i < 0) return 0;  // not in rvas.json: never guess on a foreign build
    LONG c = g_gr_cache[i];
    if (!c) { c = (LONG)GrResolveOne(i) + 1; g_gr_cache[i] = c; }
    return (uint32_t)c - 1;
}
// ported build: an address that is not translated yet must never become B+0. Code RVAs read as 'xor eax,eax; ret' (0x3B6D0), data RVAs as a zero qword in
// the PE header (0x28); every first use is recorded in g_gr_miss (PORTCHECK prints it). GrPortLookup() alone says whether it is really translated.
static uint32_t g_gr_miss[128]; static volatile LONG g_gr_nmiss;
static uint32_t GrPortMiss(uint32_t rva) {
    for (LONG i = 0, n = g_gr_nmiss; i < n && i < 128; ++i) if (g_gr_miss[i] == rva) goto done;
    { LONG k = InterlockedIncrement(&g_gr_nmiss) - 1; if (k < 128) g_gr_miss[k] = rva; }
done:
    return rva < 0x38E0000u ? 0x3B6D0u : 0x28u;
}
// 2.0.28 merge (2026-12-21): the byte-pattern resolver goes first on every build (it resolves all of rvas.json on 6B223E95 and agrees with
// the port table on 177 of the 178 RVAs both know; the one difference, 1C20600, the pattern resolver gets right). The port table only fills
// RVAs rvas.json does not list (the AI code's own addresses); a miss on the ported build is the safe stub above, never B+0.
static inline uint32_t Grva(uint32_t rva) {
    if (g_gr_known) return rva;
    const uint32_t r = Gr_Resolve(rva);
    if (r || !g_gr_port) return r;
    const uint32_t v = GrPortLookup(rva);
    return v ? v : GrPortMiss(rva);
}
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
        g_gr_port2 = nt->FileHeader.TimeDateStamp == GR_PORT2_STAMP && nt->OptionalHeader.SizeOfImage == GR_PORT2_SIZE;
        g_gr_port = g_gr_port2 || (nt->FileHeader.TimeDateStamp == GR_PORT_STAMP && nt->OptionalHeader.SizeOfImage == GR_PORT_SIZE);
        if (g_gr_port && log) log("PORTED BUILD %s: byte patterns first, %d port-table addresses for the rest", g_gr_port2 ? "v3.00.01+patch 6B223E95" : "v3.00.01", (int)(sizeof k_grport / sizeof k_grport[0]));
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
static void GrResolveAllBatch(void) {
    if (g_gr_nexec <= 0 || GR_COUNT <= 0) return;
    GrPat* pats = (GrPat*)calloc((size_t)GR_COUNT, sizeof(GrPat));
    uint16_t* aoff = (uint16_t*)calloc((size_t)GR_COUNT, sizeof(uint16_t));
    int32_t* head = (int32_t*)malloc(65536 * sizeof(int32_t));
    int32_t* next = (int32_t*)malloc((size_t)GR_COUNT * sizeof(int32_t));
    uint8_t* batched = (uint8_t*)calloc((size_t)GR_COUNT, 1);
    int* hits = (int*)calloc((size_t)GR_COUNT, sizeof(int));
    const uint8_t** firstHit = (const uint8_t**)calloc((size_t)GR_COUNT, sizeof(const uint8_t*));
    if (!pats || !aoff || !head || !next || !batched || !hits || !firstHit) {
        free(pats); free(aoff); free(head); free(next); free(batched); free(hits); free(firstHit);
        return;
    }
    for (int k = 0; k < 65536; ++k) head[k] = -1;
    for (int i = 0; i < GR_COUNT; ++i) next[i] = -1;

    int queued = 0;
    for (int i = 0; i < GR_COUNT; ++i) {
        if (g_gr_cache[i] != 0) continue;
        const GrDef* d = &k_grdefs[i];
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
    if (ok) {
        for (int i = 0; i < GR_COUNT; ++i) {
            if (!batched[i] || g_gr_cache[i] != 0) continue;
            uint32_t resolved = 0;
            if (hits[i] == 1 && firstHit[i]) {
                const GrDef* d = &k_grdefs[i];
                const uintptr_t site = (uintptr_t)firstHit[i] + d->offset;
                if (d->kind == GRV_CODE) {
                    resolved = (uint32_t)(site - g_gr_base);
                } else {
                    int32_t disp = 0;
                    memcpy(&disp, (const void*)(site + d->dispOff), 4);
                    const int64_t r = (int64_t)(site - g_gr_base) + d->insnLen + disp + d->addend;
                    if (r > 0 && (uint64_t)r < g_gr_hi) resolved = (uint32_t)r;
                }
            }
            g_gr_cache[i] = (LONG)resolved + 1;
        }
    }
    free(pats); free(aoff); free(head); free(next); free(batched); free(hits); free(firstHit);
}

// Raw-byte decrypt check for a few rvas.json entries (GRV_CODE / GRV_GLOBAL): 1 when every entry's pattern matches at its v2.02 place
// (known build) or exactly once in the executable sections (other build). Never calls Gr_Resolve, so a check made while SteamStub
// has not decrypted .text yet cannot cache 0 for those entries (call GrVerify after it returns 1, or after the wait gives up).
static int GrCodeReady(const uint32_t* rvas, int n) {
    if (!g_gr_base) return 0;
    for (int k = 0; k < n; ++k) {
        const int i = GrIndex(rvas[k]);
        if (i < 0) return 0;
        const GrDef* d = &k_grdefs[i];
        GrPat p; const uint8_t* hit = 0;
        if ((d->kind != GRV_CODE && d->kind != GRV_GLOBAL) || !GrParse(d->pattern, &p)) return 0;
        if (g_gr_known) {
            int ok = 0;
            __try { ok = GrMatchAt((const uint8_t*)(g_gr_base + GrExpected(d)), &p, 0, 0); } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
            if (!ok) return 0;
        } else if (GrScan(&p, &hit) != 1) return 0;
    }
    return 1;
}
// Once .text is decrypted: logs "game RVAs (rvas.json, N entries): ..."; returns the number of entries NOT found at their expected
// place (known build) / not resolved (other build, which also fills the cache so later lookups are a table read).
static int GrVerify(void) {
    if (!g_gr_base) return -1;
    const DWORD t0 = GetTickCount();
    if (!g_gr_known) GrResolveAllBatch();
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
