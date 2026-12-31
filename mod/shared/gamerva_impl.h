// gamerva_impl.h - pattern lookup behind Grva() (gamerva.h) for builds other than v2.02, shared by every C++ mod. Each mod's
// src/gamerva.cpp includes its own table (src/rvas_gen.h, generated from rvas.json by tools/gen_rvas.py from a decrypted dump)
// and then this file, once; nothing else includes it. CamKiProbe defines GAMERVA_YIELD_PER_SCAN first (yield after each
// scan, #77); EF/BR do not, so their code is unchanged. Kinds:
//   code    the bytes at rva - offset match `pattern` exactly once in the executable sections -> rva = hit + offset
//   global  data slot: rip-relative anchor instruction found by pattern; rva = anchor + insnLen + disp32 + addend
//   iat     import slot dll!func: found in the game's import directory by name (no pattern)
//   none    no unique pattern exists (rvas.json "why"): known build only, 0 elsewhere
// Older builds: where an older game version compiled the same code differently, the row has that version's pattern as well (rvas.json
// "older" -> kOlder, GAMERVA_HAS_OLDER). It is looked for only when the row's own pattern has NO match at all.
// Known build: Grva() never gets here; Verify() only checks every entry at its v2.02 place and logs the count.
#pragma once
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "code_settle.h"
#include "gamerva.h"  // the mod's rvas_gen.h (gamerva::rvas) is already included by its src/gamerva.cpp
#include "pattern_skip.h"  // #159253

#ifndef GAMERVA_MOD_NAME  // #159253: the "<mod> game address +X" Report line names the mod; each src/gamerva.cpp defines it
#error "define GAMERVA_MOD_NAME (\"EngineFix\" / \"BossRematch\" / \"CamKiProbe\") before including gamerva_impl.h"
#endif

namespace gamerva {
namespace {

uintptr_t g_base = 0;
void (*g_log)(const char*, ...) = nullptr;
struct Sec {
    const uint8_t* p;
    size_t n;
};
std::vector<Sec> g_exec;
std::atomic<uint32_t> g_cache[rvas::kCount];  // resolved rva + 1 (0 = not tried, 1 = failed)
// A miss before Verify is not remembered for the session (the code may still be encrypted): g_miss[i] = the code sample it was
// made on, scanned for again only once the code has changed. Verify ends this (g_settled): from then on a miss is final.
std::atomic<uint32_t> g_miss[rvas::kCount];
std::atomic<bool> g_settled{false};
std::atomic<DWORD> g_sampleTick{0}, g_sampleSince{0};  // when the last sample was taken / when its id was first seen
std::atomic<uint32_t> g_sampleId{0};                   // 0 = encrypted
std::atomic<uint32_t> g_scans{0};       // whole-exe scans made (tests)
uint32_t g_lo = 0, g_hi = 0;                 // image range
// Source files (rvas.json used_in) of features that are off this session (QuietFile): an entry only they use is still
// resolved, but a miss is not a Report / skipped.txt line (a feature that never runs must not warn the player).
const char* g_quiet[8] = {};
int g_quietN = 0;

struct Pat {
    uint8_t b[160];
    uint8_t m[160];  // 1 = literal
    size_t n = 0;
};
bool Parse(const char* s, Pat& p) {
    p.n = 0;
    for (const char* c = s; *c && p.n < sizeof p.b;) {
        while (*c == ' ') ++c;
        if (!*c) break;
        if (c[0] == '?') {
            p.b[p.n] = 0;
            p.m[p.n++] = 0;
        } else {
            char h[3] = {c[0], c[1], 0};
            p.b[p.n] = (uint8_t)strtoul(h, nullptr, 16);
            p.m[p.n++] = 1;
        }
        c += 2;
    }
    return p.n > 0;
}
bool MatchAt(const uint8_t* q, const Pat& p, size_t skipLo = 0, size_t skipHi = 0) {
    __try {
        for (size_t i = 0; i < p.n; ++i)
            if (p.m[i] && !(i >= skipLo && i < skipHi) && q[i] != p.b[i]) return false;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
// longest literal run = memchr anchor
void Anchor(const Pat& p, size_t& off, size_t& len) {
    off = len = 0;
    for (size_t i = 0, cur = 0, st = 0; i < p.n; ++i) {
        if (!p.m[i]) { cur = 0; continue; }
        if (cur == 0) st = i;
        if (++cur > len) { len = cur; off = st; }
    }
}
// matches in the executable sections (stops at 2); *hit = first match
int Scan(const Pat& p, const uint8_t** hit) {
    size_t ao, al;
    Anchor(p, ao, al);
    if (!al) return -1;
    g_scans.fetch_add(1, std::memory_order_relaxed);
    int n = 0;
    for (const Sec& s : g_exec) {
        const uint8_t* lo = s.p;
        const uint8_t* hi = s.p + s.n;
        __try {
            for (const uint8_t* cur = lo + ao; cur + (p.n - ao) <= hi;) {
                const uint8_t* f = (const uint8_t*)memchr(cur, p.b[ao], (size_t)(hi - cur));
                if (!f || f + (p.n - ao) > hi) break;
                const uint8_t* st = f - ao;
                if (st >= lo && !memcmp(f, p.b + ao, al) && MatchAt(st, p)) {
                    if (n++ == 0) *hit = st;
                    if (n >= 2) return n;
                }
                cur = f + 1;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return -1;
        }
    }
    return n;
}

const IMAGE_NT_HEADERS64* Nt() {
    auto dos = (const IMAGE_DOS_HEADER*)g_base;
    return (const IMAGE_NT_HEADERS64*)(g_base + dos->e_lfanew);
}

uint32_t IatSlot(const char* name) {  // "KERNEL32.dll!ReadFile" or "XINPUT1_4.dll!#2"
    const char* bang = strchr(name, '!');
    if (!bang) return 0;
    const auto& dir = Nt()->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return 0;
    for (auto d = (const IMAGE_IMPORT_DESCRIPTOR*)(g_base + dir.VirtualAddress); d->Name; ++d) {
        if (_strnicmp((const char*)(g_base + d->Name), name, (size_t)(bang - name)) || ((const char*)(g_base + d->Name))[bang - name]) continue;
        auto ilt = (const IMAGE_THUNK_DATA64*)(g_base + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        for (uint32_t k = 0; ilt[k].u1.AddressOfData; ++k) {
            if (IMAGE_SNAP_BY_ORDINAL64(ilt[k].u1.Ordinal)) {  // "XINPUT1_4.dll!#2" = import by ordinal
                if (bang[1] == '#' && IMAGE_ORDINAL64(ilt[k].u1.Ordinal) == strtoul(bang + 2, nullptr, 10)) return d->FirstThunk + 8 * k;
                continue;
            }
            auto ibn = (const IMAGE_IMPORT_BY_NAME*)(g_base + (uint32_t)ilt[k].u1.AddressOfData);
            if (!strcmp((const char*)ibn->Name, bang + 1)) return d->FirstThunk + 8 * k;
        }
    }
    return 0;
}

// expected (v2.02) match start of an entry
uint32_t Expected(const rvas::Def& d) { return (d.kind == rvas::kGlobal ? d.anchor : d.rva) - d.offset; }

uint32_t FromHit(const rvas::Def& d, const uint8_t* hit) {  // the only match of d's pattern -> the rva it stands for
    const uintptr_t site = (uintptr_t)hit + d.offset;
    if (d.kind == rvas::kCode) return (uint32_t)(site - g_base);
    int32_t disp = 0;
    memcpy(&disp, (const void*)(site + d.dispOff), 4);
    const int64_t r = (int64_t)(site - g_base) + d.insnLen + disp + d.addend;
    return r > 0 && (uint64_t)r < g_hi ? (uint32_t)r : 0;
}

int ScanYield(const Pat& p, const uint8_t** hit) {
    const int n = Scan(p, hit);
#ifdef GAMERVA_YIELD_PER_SCAN
    SwitchToThread();  // #77: a whole-exe scan per entry; let the game's threads run between scans (4-core PCs)
#endif
    return n;
}

uint32_t ResolveOne(int i) {
    const rvas::Def& d = rvas::kDefs[i];
    if (d.kind == rvas::kIat) return IatSlot(d.iat);
    if (d.kind == rvas::kNone) return 0;
    Pat p;
    if (!Parse(d.pattern, p)) return 0;
    const uint8_t* hit = nullptr;
    const int n = ScanYield(p, &hit);
    if (n == 1) return FromHit(d, hit);
#ifdef GAMERVA_HAS_OLDER
    if (n == 0)
        for (const rvas::Def& o : rvas::kOlder) {
            if (o.rva != d.rva || !Parse(o.pattern, p) || ScanYield(p, &hit) != 1) continue;
            if (const uint32_t r = FromHit(o, hit)) return r;
        }
#endif
    return 0;
}

int Index(uint32_t rva) {
    const rvas::Def* e = rvas::kDefs + rvas::kCount;
    const rvas::Def* f = std::lower_bound(rvas::kDefs, e, rva, [](const rvas::Def& d, uint32_t v) { return d.rva < v; });
    return f != e && f->rva == rva ? (int)(f - rvas::kDefs) : -1;
}

N3CodeSample SampleNow() {  // of the largest code section (.text)
    const Sec* big = nullptr;
    for (const Sec& s : g_exec)
        if (!big || s.n > big->n) big = &s;
    const N3CodeSample s = n3cs_sample(big ? big->p : nullptr, big ? big->n : 0);
    const uint32_t id = s.encrypted ? 0 : s.id;
    const DWORD now = GetTickCount();
    if (g_sampleId.exchange(id, std::memory_order_relaxed) != id) g_sampleSince.store(now, std::memory_order_relaxed);
    g_sampleTick.store(now, std::memory_order_release);
    return s;
}

// Lookup of a code / global entry before Verify: 0 = not found yet, ask again.
uint32_t ResolveUnsettled(int i) {
    const DWORD now = GetTickCount();
    if (g_sampleTick.load(std::memory_order_acquire) != now || !g_sampleId.load(std::memory_order_relaxed) ||
        now - g_sampleSince.load(std::memory_order_relaxed) < N3CS_STABLE_MS)
        SampleNow();
    const uint32_t seen = g_sampleId.load(std::memory_order_relaxed);
    if (!seen || seen == g_miss[i].load(std::memory_order_relaxed)) return 0;
    for (int tries = 0; tries < 3; ++tries) {
        const N3CodeSample before = SampleNow();
        if (before.encrypted) return 0;
        const uint32_t r = ResolveOne(i);
        if (!r) {
            g_miss[i].store(before.id, std::memory_order_relaxed);
            return 0;
        }
        if (SampleNow().id != before.id) continue;  // code changed during the scan: "exactly one match" is not proven
        g_cache[i].store(r + 1, std::memory_order_release);
        return r;
    }
    return 0;
}

uint32_t Resolve(uint32_t rva) {
    const int i = Index(rva);
    if (i < 0) return 0;  // not in rvas.json: never guess on a foreign build
    uint32_t c = g_cache[i].load(std::memory_order_acquire);
    if (!c) {
        const auto kind = rvas::kDefs[i].kind;
        if ((kind == rvas::kCode || kind == rvas::kGlobal) && !g_settled.load(std::memory_order_acquire)) return ResolveUnsettled(i);
        c = ResolveOne(i) + 1;
        g_cache[i].store(c, std::memory_order_release);
    }
    return c - 1;
}

// One pass over the code for the rows of `defs` with batched[i] != 0; a row that cannot be looked for gets batched[i] = 0. hits[i] = its
// matches (stops at 2), firstHit[i] = the first one. false = nothing was searched, or the code could not be read.
bool BatchRows(const rvas::Def* defs, int count, std::vector<uint8_t>& batched, std::vector<int>& hits, std::vector<const uint8_t*>& firstHit) {
    std::vector<Pat> pats(count);
    std::vector<uint16_t> aoff(count, 0);
    std::vector<int32_t> head(65536, -1);
    std::vector<int32_t> next(count, -1);

    int queued = 0;
    for (int i = 0; i < count; ++i) {
        if (!batched[i]) continue;
        batched[i] = 0;
        const rvas::Def& d = defs[i];
        if (d.kind != rvas::kCode && d.kind != rvas::kGlobal) continue;
        if (!Parse(d.pattern, pats[i])) continue;
        int best = -1, bestScore = -1;
        const Pat& p = pats[i];
        for (size_t j = 0; j + 1 < p.n; ++j) {
            if (!p.m[j] || !p.m[j + 1]) continue;
            uint16_t k = (uint16_t)p.b[j] | ((uint16_t)p.b[j + 1] << 8);
            int score = 10;
            if (k == 0x0000 || k == 0xFFFF || k == 0xCCCC || k == 0x9090) score = 0;
            else if (p.b[j] == 0x48 && (p.b[j + 1] == 0x8B || p.b[j + 1] == 0x89 || p.b[j + 1] == 0x83 || p.b[j + 1] == 0x8D || p.b[j + 1] == 0x85)) score = 1;
            else if (p.b[j] == 0x4C && (p.b[j + 1] == 0x8B || p.b[j + 1] == 0x89 || p.b[j + 1] == 0x8D)) score = 2;
            else if (p.b[j] == 0x24 && (p.b[j + 1] == 0x08 || p.b[j + 1] == 0x10 || p.b[j + 1] == 0x18 || p.b[j + 1] == 0x20 || p.b[j + 1] == 0x28 || p.b[j + 1] == 0x30)) score = 2;
            else if (k == 0xC085 || k == 0xC985 || k == 0xC033 || k == 0x840F || k == 0x850F || k == 0x0001 || k == 0x0100) score = 2;
            else if (p.b[j] == 0x00 || p.b[j + 1] == 0x00 || p.b[j] == 0xFF || p.b[j + 1] == 0xFF) score = 4;
            if (score > bestScore) { bestScore = score; best = (int)j; if (score >= 10) break; }
        }
        if (best < 0) continue;
        aoff[i] = (uint16_t)best;
        uint16_t key = (uint16_t)p.b[best] | ((uint16_t)p.b[best + 1] << 8);
        next[i] = head[key];
        head[key] = i;
        batched[i] = 1;
        ++queued;
    }
    if (queued == 0) return false;

    auto scanSec = [](const uint8_t* lo, const uint8_t* hi,
                      const int32_t* hd, const int32_t* nx,
                      const Pat* ps, const uint16_t* ao,
                      int* hs, const uint8_t** fh) -> bool {
        if (!lo || hi - lo < 2) return true;
        const uint8_t* end = hi - 1;
        __try {
            for (const uint8_t* q = lo; q < end; ++q) {
                uint16_t k = (uint16_t)q[0] | ((uint16_t)q[1] << 8);
                int32_t idx = hd[k];
                while (idx >= 0) {
                    if (hs[idx] < 2) {
                        const Pat& p = ps[idx];
                        const uint8_t* st = q - ao[idx];
                        if (st >= lo && st + p.n <= hi) {
                            bool ok = true;
                            for (size_t j = 0; j < p.n; ++j) {
                                if (p.m[j] && st[j] != p.b[j]) { ok = false; break; }
                            }
                            if (ok) {
                                if (hs[idx]++ == 0) fh[idx] = st;
                            }
                        }
                    }
                    idx = nx[idx];
                }
            }
            return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    };

    for (const Sec& s : g_exec) {
        if (!scanSec(s.p, s.p + s.n, head.data(), next.data(), pats.data(), aoff.data(), hits.data(), firstHit.data()))
            return false;
    }
    return true;
}

#ifdef GAMERVA_HAS_OLDER
// The rows without any match, once more with the patterns of older builds: a second pass, made only if such a row has one.
void BatchOlder(const std::vector<uint8_t>& batched, const std::vector<int>& hits, std::vector<uint32_t>& found) {
    constexpr int kN = (int)(sizeof(rvas::kOlder) / sizeof(rvas::kOlder[0]));
    std::vector<uint8_t> want(kN, 0);
    std::vector<int> h(kN, 0);
    std::vector<const uint8_t*> at(kN, nullptr);
    bool any = false;
    for (int k = 0; k < kN; ++k) {
        const int i = Index(rvas::kOlder[k].rva);
        if (i >= 0 && batched[i] && !hits[i]) want[k] = 1, any = true;
    }
    if (!any || !BatchRows(rvas::kOlder, kN, want, h, at)) return;
    for (int k = 0; k < kN; ++k) {
        const int i = Index(rvas::kOlder[k].rva);
        if (want[k] && h[k] == 1 && !found[i]) found[i] = FromHit(rvas::kOlder[k], at[k]);
    }
}
#endif

int ResolveAllBatch() {
    if (g_exec.empty() || rvas::kCount <= 0) return 0;
    std::vector<uint8_t> batched(rvas::kCount, 0);
    std::vector<int> hits(rvas::kCount, 0);
    std::vector<const uint8_t*> firstHit(rvas::kCount, nullptr);
    std::vector<uint32_t> found(rvas::kCount, 0);
    for (int i = 0; i < rvas::kCount; ++i) batched[i] = g_cache[i].load(std::memory_order_acquire) == 0;
    if (!BatchRows(rvas::kDefs, rvas::kCount, batched, hits, firstHit)) return 0;
    for (int i = 0; i < rvas::kCount; ++i)
        if (batched[i] && hits[i] == 1 && firstHit[i]) found[i] = FromHit(rvas::kDefs[i], firstHit[i]);
#ifdef GAMERVA_HAS_OLDER
    BatchOlder(batched, hits, found);
#endif

    int filled = 0;
    for (int i = 0; i < rvas::kCount; ++i) {
        if (!batched[i]) continue;
        uint32_t expected0 = 0;
        if (g_cache[i].compare_exchange_strong(expected0, found[i] + 1, std::memory_order_release, std::memory_order_relaxed))
            ++filled;
    }
    return filled;
}

}  // namespace

#ifdef GAMERVA_HAS_USES
// true when every rvas.json user of `rva` is a quiet file (and there is at least one user)
bool QuietOnlyImpl(uint32_t rva) {
    if (!g_quietN) return false;
    bool any = false;
    for (int i = 0; i < rvas::kUseCount; ++i) {
        if (rvas::kUses[i].rva != rva) continue;
        bool q = false;
        for (int k = 0; k < g_quietN && !q; ++k) q = strcmp(rvas::kUses[i].file, g_quiet[k]) == 0;
        if (!q) return false;
        any = true;
    }
    return any;
}
#else
bool QuietOnlyImpl(uint32_t) { return false; }
#endif

#ifdef GAMERVA_HAS_USES
// #anybuild: gamerva::SitesOk - how many of `file`'s fixed addresses (rvas.json used_in) this build does not have. Resolves on
// demand, so call it once the code is decrypted (the module Start functions run after Verify).
int SitesMissing(const char* file, uint32_t* first) {
    int n = 0;
    for (int i = 0; i < rvas::kUseCount; ++i) {
        if (strcmp(rvas::kUses[i].file, file) != 0) continue;
        const uint32_t r = rvas::kUses[i].rva;
        const int d = Index(r);
        const bool none = d < 0 || rvas::kDefs[d].kind == rvas::kNone;
        if (g_known ? none : Resolve(r) == 0) {
            if (!n && first) *first = r;
            ++n;
        }
    }
    return n;
}
#endif

void Init(uintptr_t base, bool known, void (*log)(const char*, ...)) {
    g_base = base;
    g_log = log;
    g_hi = Nt()->OptionalHeader.SizeOfImage;
    auto sh = IMAGE_FIRST_SECTION(Nt());
    for (int k = 0; k < Nt()->FileHeader.NumberOfSections; ++k)
        if (sh[k].Characteristics & IMAGE_SCN_MEM_EXECUTE) g_exec.push_back({(const uint8_t*)(base + sh[k].VirtualAddress), sh[k].Misc.VirtualSize});
    const uint32_t stamp = Nt()->FileHeader.TimeDateStamp;
    g_isDlc2 = stamp >= 0x6B1FC343u;
    g_known = known && stamp == rvas::kBuildTimestamp;
    g_playerSlot0Off = g_isDlc2 ? 0x1360u : (0xCDu * 0x18u);
    g_resolve = &Resolve;
#ifdef GAMERVA_HAS_USES
    g_sitesMissing = &SitesMissing;
#endif
    (void)g_lo;
}

bool ResolveAs(uint32_t rva, const char* pattern) {
    if (!g_base || g_known || !pattern) return false;
    const int i = Index(rva);
    if (i < 0 || rvas::kDefs[i].kind != rvas::kCode) return false;
    if (g_cache[i].load(std::memory_order_acquire) > 1) return true;  // already resolved (before the hook went in)
    Pat p;
    const uint8_t* hit = nullptr;
    if (!Parse(pattern, p) || Scan(p, &hit) != 1) return false;
    g_cache[i].store((uint32_t)((uintptr_t)hit + rvas::kDefs[i].offset - g_base) + 1, std::memory_order_release);
    return true;
}

void QuietFile(const char* file) {
    if (file && g_quietN < (int)(sizeof g_quiet / sizeof g_quiet[0])) g_quiet[g_quietN++] = file;
}
bool QuietOnly(uint32_t rva) { return QuietOnlyImpl(rva); }

int Verify() {
    if (!g_base) return -1;
    const DWORD t0 = GetTickCount();
    if (!g_known) {
        // the caller says the code is ready; from here on a miss is final - unless it is plainly still encrypted (a wait gave up)
        if (!SampleNow().encrypted) {
            g_settled.store(true, std::memory_order_release);
            ResolveAllBatch();
        }
    }
    int ok = 0, hooked = 0, iat = 0, none = 0, bad = 0, quiet = 0;
    char miss[512] = "";
    for (int i = 0; i < rvas::kCount; ++i) {
        const rvas::Def& d = rvas::kDefs[i];
        bool good = false;
        if (d.kind == rvas::kNone) {
            ++none;
            continue;
        }
        if (!g_known) {
            good = Resolve(d.rva) != 0;
        } else if (d.kind == rvas::kIat) {
            good = IatSlot(d.iat) == d.rva;
            iat += good;
        } else {
            Pat p;
            const uint8_t* at = (const uint8_t*)(g_base + Expected(d));
            if (Parse(d.pattern, p) && MatchAt(at, p)) {
                good = true;
            } else if (d.kind == rvas::kCode && Parse(d.pattern, p) && (at[d.offset] == 0xE9 || at[d.offset] == 0xCC || (at[d.offset] == 0xFF && at[d.offset + 1] == 0x25)) &&
                       MatchAt(at, p, d.offset, d.offset + 16)) {
                good = true;  // a hook (ours or another module's: jmp rel32 / int3 / jmp [rip] abs64) already sits on the site
                ++hooked;
            }
        }
        if (good) {
            ++ok;
        } else if (QuietOnlyImpl(d.rva)) {
            ++quiet;  // only a feature that is off uses it: no Report line, not counted as missing
        } else {
            ++bad;
            size_t l = strlen(miss);
            if (l < sizeof miss - 12) snprintf(miss + l, sizeof miss - l, " %X", d.rva);
            if (!g_known) {  // #159253: Grva() reads 0 here, the code using it stays off on this build; one Report line
                PSkip_NoteAddr(GAMERVA_MOD_NAME, d.rva, d.kind == rvas::kIat ? d.iat : nullptr);
            }
        }
    }
    if (g_log)
        g_log("game RVAs (rvas.json, %d entries): %d %s (%d with a hook on them, %d imports by name), %d missing%s%s, %d without a "
              "pattern (known build only) [%lu ms]",
              rvas::kCount, ok, g_known ? "verified at their v2.02 place" : "resolved by pattern on this build", hooked, iat, bad,
              bad ? ":" : "", miss, none, GetTickCount() - t0);
    if (g_log && quiet)
        g_log("game RVAs: %d more not found, used only by features that are off this session (not reported)", quiet);
    return bad;
}

}  // namespace gamerva
