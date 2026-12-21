// Patch-site primitives (see patcher.h). Moved unchanged from dllmain.cpp (rewrite M3 step 2).
#include "patcher.h"
#include "knownsite.h"
#include "../../shared/pattern_skip.h"  // #159253 / #163749: report line per feature skipped for a missing pattern or a byte miss

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <utility>

namespace patcher {

IMAGE_NT_HEADERS64* Nt(uint8_t* base) {
    auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    return reinterpret_cast<IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
}

std::vector<Range> ExecRanges(uint8_t* base) {
    std::vector<Range> out;
    auto nt = Nt(base);
    auto sec = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        uint8_t* p = base + sec->VirtualAddress;
        uint8_t* end = p + sec->Misc.VirtualSize;
        while (p < end) {
            MEMORY_BASIC_INFORMATION mbi{};
            if (!VirtualQuery(p, &mbi, sizeof(mbi))) break;
            uint8_t* rEnd = std::min(end, (uint8_t*)mbi.BaseAddress + mbi.RegionSize);
            const DWORD readable = PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY | PAGE_READONLY |
                                   PAGE_READWRITE | PAGE_WRITECOPY;
            if (mbi.State == MEM_COMMIT && (mbi.Protect & readable) && !(mbi.Protect & PAGE_GUARD)) {
                if (!out.empty() && out.back().p + out.back().n == p)
                    out.back().n += (size_t)(rEnd - p);
                else
                    out.push_back({p, (size_t)(rEnd - p)});
            }
            p = rEnd;
        }
    }
    return out;
}

bool ParsePattern(const char* s, Pattern& p) {
    while (*s) {
        while (*s == ' ') ++s;
        if (!*s) break;
        if (s[0] == '?' && s[1] == '?') {
            p.bytes.push_back(0);
            p.wild.push_back(1);
            s += 2;
            continue;
        }
        char h[3] = {s[0], s[1], 0};
        char* e = nullptr;
        unsigned long v = strtoul(h, &e, 16);
        if (e != h + 2) return false;
        p.bytes.push_back((uint8_t)v);
        p.wild.push_back(0);
        s += 2;
    }
    size_t cur = 0, cs = 0;
    for (size_t i = 0; i < p.bytes.size(); ++i) {
        if (p.wild[i]) { cur = 0; continue; }
        if (cur == 0) cs = i;
        if (++cur > p.anchorLen) { p.anchorLen = cur; p.anchorOff = cs; }
    }
    return p.anchorLen > 0;
}

int FindPattern(const Pattern& p, const std::vector<Range>& ranges, uint8_t** first) {
    int n = 0;
    *first = nullptr;
    if (!p.anchorLen) return 0;  // #161490: an empty anchor matched at every byte
    const uint8_t* aB = p.bytes.data() + p.anchorOff;
    std::boyer_moore_horspool_searcher<const uint8_t*> searcher(aB, aB + p.anchorLen);
    for (const Range& r : ranges) {
        const uint8_t* lo = r.p;
        const uint8_t* hi = r.p + r.n;
        const uint8_t* cur = lo;
        while (cur < hi) {
            auto [hit, hitEnd] = searcher(cur, hi);
            if (hit == hi) break;
            const uint8_t* st = hit - p.anchorOff;
            if (st >= lo && st + p.bytes.size() <= hi) {
                bool ok = true;
                for (size_t k = 0; k < p.bytes.size() && ok; ++k)
                    if (!p.wild[k] && st[k] != p.bytes[k]) ok = false;
                if (ok) {
                    if (n == 0) *first = const_cast<uint8_t*>(st);
                    if (++n >= 2) return n;
                }
            }
            cur = hit + 1;
        }
    }
    return n;
}

uint8_t* AllocNearDownFirst(uintptr_t lo, uintptr_t hi, size_t size) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uintptr_t gran = si.dwAllocationGranularity;
    const uintptr_t reach = 0x7FF00000;  // stay comfortably inside rel32 from every byte of the image
    const uintptr_t minA = (hi > reach) ? ((hi - reach + gran - 1) & ~(gran - 1)) : gran;
    const uintptr_t maxA = lo + reach - size;
    // downward from the image
    for (uintptr_t p = (lo - gran) & ~(gran - 1); p >= minA && p < lo;) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (!VirtualQuery((void*)p, &mbi, sizeof(mbi))) break;
        if (mbi.State == MEM_FREE) {
            if (void* r = VirtualAlloc((void*)p, size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE)) return (uint8_t*)r;
        }
        uintptr_t next = ((uintptr_t)mbi.AllocationBase ? (uintptr_t)mbi.AllocationBase : p) - gran;
        if (next >= p) break;
        p = next & ~(gran - 1);
    }
    // upward from the image end
    for (uintptr_t p = (hi + gran - 1) & ~(gran - 1); p <= maxA;) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (!VirtualQuery((void*)p, &mbi, sizeof(mbi))) break;
        if (mbi.State == MEM_FREE) {
            if (void* r = VirtualAlloc((void*)p, size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE)) return (uint8_t*)r;
        }
        uintptr_t next = ((uintptr_t)mbi.BaseAddress + mbi.RegionSize + gran - 1) & ~(gran - 1);
        if (next <= p) break;
        p = next;
    }
    return nullptr;
}

bool Rel32(const uint8_t* next, const void* target, int32_t* out) {
    int64_t d = (int64_t)(uintptr_t)target - (int64_t)(uintptr_t)next;
    if (d < INT32_MIN || d > INT32_MAX) return false;
    *out = (int32_t)d;
    return true;
}

uint32_t Fnv1a(const uint8_t* p, size_t n) {
    uint32_t h = 0x811C9DC5u;
    for (size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 0x01000193u;
    return h;
}

// #163749: a site that turns off on a byte miss (not unique / wrong RVA / original bytes / slot value): same line as n == 0
static void SiteOff(const gen::Site& s) {
    char f[96];
    snprintf(f, sizeof f, "%s (site %s)", s.group, s.id);
    PSkip_Off("EngineFix", f, s.group);
}

// #330: VPtr site on another build: its function by the site's unique pattern, then the aligned 8-byte slots outside the
// executable sections that point at it. Returns the slot count (stops at 2), 0 when the function is not unique.
static int FindVPtrSlot(uint8_t* base, const gen::Site& s, const std::vector<Range>& ranges, uint8_t** slot) {
    Pattern p;
    uint8_t* fn = nullptr;
    if (!ParsePattern(s.pattern, p) || FindPattern(p, ranges, &fn) != 1) return 0;
    const uint64_t want = (uint64_t)(uintptr_t)(fn + s.offset);
    int n = 0;
    auto nt = Nt(base);
    auto sec = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        if (sec->Characteristics & (IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_WRITE)) continue;
        if (!(sec->Characteristics & IMAGE_SCN_CNT_INITIALIZED_DATA)) continue;
        uint8_t* p0 = base + sec->VirtualAddress;
        uint8_t* end = p0 + (sec->Misc.VirtualSize & ~7u);
        while (p0 < end) {
            MEMORY_BASIC_INFORMATION mbi{};
            if (!VirtualQuery(p0, &mbi, sizeof(mbi))) break;
            uint8_t* rEnd = std::min(end, (uint8_t*)mbi.BaseAddress + mbi.RegionSize);
            if (mbi.State == MEM_COMMIT && (mbi.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY)) && !(mbi.Protect & PAGE_GUARD))
                for (const uint64_t* q = (const uint64_t*)p0; (const uint8_t*)(q + 1) <= rEnd; ++q)
                    if (*q == want) {
                        if (n++ == 0) *slot = (uint8_t*)q;
                        if (n >= 2) return n;
                    }
            p0 = rEnd;
        }
    }
    return n;
}

static uintptr_t ExpectedCallee(uint8_t* base, const gen::Site& s, const std::vector<Range>& ranges, LogFn log);
static uintptr_t ExpectedCalleeScan(uint8_t* base, const gen::Site& s, const std::vector<Range>& ranges, LogFn log);

bool Resolve(uint8_t* base, const gen::Site& s, const std::vector<Range>& ranges, bool known, Item& it, LogFn log) {
    it.s = &s;
    if (s.kind == gen::Kind::VPtr) {  // .rdata pointer slot, verified by value
        if (!known) {  // #330: the function the slot points at by its pattern; the slot = the only aligned pointer to it
            uint8_t* slot = nullptr;
            const int n = s.pattern && *s.pattern ? FindVPtrSlot(base, s, ranges, &slot) : -1;
            if (n != 1) {
                log("  %-4s data slot: %s (skipped)", s.id, n < 0 ? "no pattern for its function" : n == 0 ? "function or slot not found" : "not unique");
                SiteOff(s);  // #169438
                return false;
            }
            log("  %-4s data slot found at RVA %X", s.id, (unsigned)(slot - base));
            it.addr = slot;
            it.found = true;
            it.expect = (uintptr_t)*reinterpret_cast<const volatile uint64_t*>(slot);  // #292: FindVPtrSlot matched this value
            return true;
        }
        uint64_t cur = *reinterpret_cast<const volatile uint64_t*>(base + s.rva);
        if (cur != (uint64_t)(uintptr_t)(base + s.expectRva)) {
            log("  %-4s slot RVA %X holds %llX, expected Nioh3+%X (another mod?) (skipped)", s.id, s.rva, (unsigned long long)cur, s.expectRva);
            SiteOff(s);  // #163749
            return false;
        }
        it.addr = base + s.rva;
        it.found = true;
        it.expect = (uintptr_t)(base + s.expectRva);
        return true;
    }
    Pattern p;
    if (!ParsePattern(s.pattern, p)) {
        log("  %-4s bad pattern", s.id);
        SiteOff(s);  // #169438: the group turns off like a pattern miss
        return false;
    }
    if (known && s.rva >= (uint32_t)s.offset) {
        const uint8_t* expectStart = base + s.rva - s.offset;
        bool inExec = false;
        for (const Range& r : ranges) {
            if (expectStart >= r.p && expectStart + p.bytes.size() <= r.p + r.n) { inExec = true; break; }
        }
        // #203880: pattern bytes AND the exact original bytes (another mod's hook in a wildcard span must not pass)
        if (inExec && s.len > 0 &&
            knownsite::Matches(expectStart, p.bytes.data(), p.wild.data(), p.bytes.size(), (size_t)s.offset,
                               (size_t)s.len, s.orig)) {
            it.addr = base + s.rva;
            it.found = true;
            if (s.expectRva) it.expect = (uintptr_t)(base + s.expectRva);
            return true;
        }
    }
    uint8_t* first = nullptr;
    int n = FindPattern(p, ranges, &first);
    if (n != 1) {
        log("  %-4s pattern %s (skipped)", s.id, n == 0 ? "NOT FOUND (other mod / different build?)" : "NOT UNIQUE");
        if (n == 0) {  // #159253: the group turns off; one line in the Report text (feature = patches.json group + site id)
            char f[96];
            snprintf(f, sizeof f, "EngineFix %s (site %s)", s.group, s.id);
            PSkip_NoteGroup(f, s.group);
        } else {
            SiteOff(s);  // #163749: NOT UNIQUE turns the site off too
        }
        return false;
    }
    uint8_t* a = first + s.offset;
    uint32_t rva = (uint32_t)(a - base);
    if (known && rva != s.rva) {
        log("  %-4s found at RVA %X, expected %X on this build (skipped)", s.id, rva, s.rva);
        SiteOff(s);  // #163749
        return false;
    }
    // original bytes: exact on the known build; on another build the pattern's wildcards inside the site are allowed
    for (int k = 0; k < s.len; ++k) {
        bool wildHere = p.wild[s.offset + k] != 0;
        if (a[k] != s.orig[k] && (known || !wildHere)) {
            log("  %-4s original bytes differ at RVA %X+%d (already patched by another mod?) (skipped)", s.id, rva, k);
            SiteOff(s);  // #163749
            return false;
        }
    }
    it.addr = a;
    it.found = true;
    if (s.expectRva) {
        if (known) it.expect = (uintptr_t)(base + s.expectRva);
        else if (s.kind == gen::Kind::Call || s.kind == gen::Kind::Jmp) it.expect = ExpectedCallee(base, s, ranges, log);
    }
    return true;
}

namespace {
// #330: where dep d sits on this (non-known) build; nullptr = not found uniquely / no pattern
const uint8_t* LocateDep(uint8_t* base, const gen::Dep& d, const std::vector<Range>& ranges) {
    if (d.pattern) {
        Pattern p;
        uint8_t* hit = nullptr;
        if (!ParsePattern(d.pattern, p) || FindPattern(p, ranges, &hit) != 1) return nullptr;
        return hit + d.poff;
    }
    if (d.anchor) {  // data dep: through the rip-relative operand of the group's code dep at the anchor
        for (int i = 0; i < gen::kNumDeps; ++i) {
            const gen::Dep& e = gen::kDeps[i];
            if (e.rva > d.anchor || d.anchor >= e.rva + e.len || strcmp(e.group, d.group) != 0 || !e.pattern) continue;
            const uint8_t* a = LocateDep(base, e, ranges);
            if (!a) return nullptr;
            const uint8_t* insn = a + (d.anchor - e.rva);
            int32_t disp;
            memcpy(&disp, insn + d.dispOff, 4);
            const int64_t t = (int64_t)(insn - base) + d.insnLen + disp;
            if (t <= 0 || (uint64_t)t + d.len > Nt(base)->OptionalHeader.SizeOfImage) return nullptr;
            return base + t;
        }
    }
    return nullptr;
}

// #292: DepsOk results of the precheck (group name -> ok), filled before the first write
struct DepsMemo {
    const char* group;
    bool ok;
};
std::vector<DepsMemo> g_depsMemo;
bool g_depsPrechecked = false;
}  // namespace

// #292: the original callee of an E8/E9 site on another build. The group's own dep at expectRva (found by its verified
// pattern) or, when the group has none there, the site's calleePattern. 0 = not relocatable (the caller's compare fails and
// the feature stays off with its own log line, as before).
static uintptr_t ExpectedCallee(uint8_t* base, const gen::Site& s, const std::vector<Range>& ranges, LogFn log) {
    static std::vector<std::pair<uint32_t, uintptr_t>> memo;  // expectRva -> found (sites sharing a callee scan once)
    for (const auto& m : memo)
        if (m.first == s.expectRva) return m.second;
    const uintptr_t r = ExpectedCalleeScan(base, s, ranges, log);
    memo.push_back({s.expectRva, r});
    return r;
}

static uintptr_t ExpectedCalleeScan(uint8_t* base, const gen::Site& s, const std::vector<Range>& ranges, LogFn log) {
    for (int i = 0; i < gen::kNumDeps; ++i) {
        const gen::Dep& d = gen::kDeps[i];
        if (d.rva != s.expectRva || strcmp(d.group, s.group) != 0 || !d.pattern) continue;
        if (const uint8_t* a = LocateDep(base, d, ranges)) return (uintptr_t)a;
    }
    if (s.calleePattern) {
        Pattern p;
        uint8_t* hit = nullptr;
        if (ParsePattern(s.calleePattern, p) && FindPattern(p, ranges, &hit) == 1) return (uintptr_t)hit;
    }
    if (log) log("  %-4s expected callee (%X on the known build) not found by pattern on this build", s.id, s.expectRva);
    return 0;
}

void* const* ImportSlot(uint8_t* base, const char* dll, const char* fn) {
    auto nt = Nt(base);
    const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress || !dll || !fn) return nullptr;
    for (auto d = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress); d->Name; ++d) {
        if (_stricmp(reinterpret_cast<const char*>(base + d->Name), dll) != 0) continue;
        auto ilt = reinterpret_cast<const IMAGE_THUNK_DATA64*>(base + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        for (uint32_t k = 0; ilt[k].u1.AddressOfData; ++k) {
            if (IMAGE_SNAP_BY_ORDINAL64(ilt[k].u1.Ordinal)) continue;
            auto ibn = reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(base + (uint32_t)ilt[k].u1.AddressOfData);
            if (!strcmp(reinterpret_cast<const char*>(ibn->Name), fn))
                return reinterpret_cast<void* const*>(base + d->FirstThunk + 8 * k);
        }
    }
    return nullptr;
}

static bool DepsOkLive(uint8_t* base, const char* group, bool known, LogFn log);

bool DepsOk(uint8_t* base, const char* group, bool known, LogFn log) {
    for (const DepsMemo& m : g_depsMemo)
        if (!strcmp(m.group, group)) return m.ok;
    return DepsOkLive(base, group, known, log);
}

void PrecheckDeps(uint8_t* base, bool known, bool (*wanted)(const char* group, void* ctx), void* ctx, LogFn log) {
    if (g_depsPrechecked) return;
    g_depsPrechecked = true;
    for (int i = 0; i < gen::kNumDeps; ++i) {
        const char* g = gen::kDeps[i].group;
        bool seen = false;
        for (const DepsMemo& m : g_depsMemo)
            if (!strcmp(m.group, g)) { seen = true; break; }
        if (seen || (wanted && !wanted(g, ctx))) continue;
        g_depsMemo.push_back({g, DepsOkLive(base, g, known, log)});
    }
}

static bool DepsOkLive(uint8_t* base, const char* group, bool known, LogFn log) {
    std::vector<Range> ranges;
    for (int i = 0; i < gen::kNumDeps; ++i) {
        const gen::Dep& d = gen::kDeps[i];
        if (strcmp(d.group, group) != 0) continue;
        if (known) {
            const uint8_t* a = base + d.rva;
            const bool ok = d.bytes ? memcmp(a, d.bytes, d.len) == 0 : Fnv1a(a, d.len) == d.fnv1a;
            if (!ok) { log("%s: original code at RVA %X (%u bytes) differs from v2.02 (another mod?) - group skipped", group, d.rva, d.len);
                char f[96]; snprintf(f, sizeof f, "%s (deps RVA %X)", group, d.rva); PSkip_Off("EngineFix", f, group); return false; }
            continue;
        }
        // #330 other game build: the dep is found by its own unique pattern (wildcards only on rel32 / rip displacements,
        // verified offline to mean the same on 3.00.01 and 3.00.02); a data dep through its anchor, then exact bytes.
        if (ranges.empty()) ranges = ExecRanges(base);
        const uint8_t* a = LocateDep(base, d, ranges);
        bool ok = a != nullptr;
        if (ok && !d.pattern) ok = d.bytes ? memcmp(a, d.bytes, d.len) == 0 : Fnv1a(a, d.len) == d.fnv1a;
        if (!ok) { log("%s: original code of RVA %X (%u bytes) not found uniquely on this game build - group skipped", group, d.rva, d.len);
            char f[96]; snprintf(f, sizeof f, "%s (deps RVA %X)", group, d.rva); PSkip_Off("EngineFix", f, group); return false; }
        if (log) log("%s: dep %X found at RVA %X", group, d.rva, (unsigned)(a - base));
    }
    return true;
}

Sentinels DecryptSentinels(const gen::Site* sites, int n, LogFn log) {
    Sentinels s;
    for (int i = 0, k = 0; i < n && k < 4; ++i) {
        const char* id = sites[i].id;
        if (!strcmp(id, "W1") || !strcmp(id, "P1") || !strcmp(id, "L1") || !strcmp(id, "P3g")) s.site[k++] = &sites[i];
    }
    s.patOk = s.site[0] && s.site[0]->pattern && ParsePattern(s.site[0]->pattern, s.pat);
    if (!s.patOk)
        log("decrypt wait: sentinel %s - an unknown build can only wait for DecryptWait",
            s.site[0] ? "pattern does not parse" : "site missing from the site table");
    for (int k = 0; k < 4; ++k)
        if (!s.site[k]) { log("decrypt wait: only %d of 4 sentinel sites in the site table", k); break; }
    return s;
}

}  // namespace patcher
