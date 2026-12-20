// sc_sites.cpp - Nioh3SoulCores: patch-resilient resolution of the soul core sites (sc_sites_gen.h, derived with Boss Rematch's
// tools/derive_sites.py from sites.json; tools plan S25). The same rules as Boss Rematch's sites.cpp, this DLL's own copy:
//   * known build (timestamp + SizeOfImage match): checked at the expected RVA first (fast path); otherwise, or if that fails, the
//     executable sections are scanned and the pattern must match EXACTLY once.
//   * kGlobal: target = anchor instruction + insnLen + disp32 (+ addend).
// A site already hooked by another module (a jump over the head) still resolves: the head is skipped in the match and
// sc_hooks.cpp chains onto it. No build gates: every build resolves by pattern (rule 5).
#include "sc_addon.h"
#include "sc_sites_gen.h"
#include "../shared/hookchain.h"  // HcForeignJump

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace addon {

namespace {

struct Res {
    uintptr_t addr = 0;
    const char* why = nullptr;  // failure
    bool hookedByOther = false;
};
Res g_res[sites::kCount];
std::string g_why[sites::kCount];

struct Pat {
    std::vector<uint8_t> b;
    std::vector<uint8_t> m;  // 1 = literal
};
Pat Parse(const char* s) {
    Pat p;
    for (const char* c = s; *c;) {
        while (*c == ' ') ++c;
        if (!*c) break;
        if (c[0] == '?') {
            p.b.push_back(0);
            p.m.push_back(0);
            c += 2;
        } else {
            p.b.push_back((uint8_t)strtoul(std::string(c, 2).c_str(), nullptr, 16));
            p.m.push_back(1);
            c += 2;
        }
    }
    return p;
}
bool MatchAt(const uint8_t* p, const Pat& pt) {
    for (size_t i = 0; i < pt.b.size(); ++i)
        if (pt.m[i] && p[i] != pt.b[i]) return false;
    return true;
}

struct Sec {
    uintptr_t a;
    size_t n;
};
std::vector<Sec> g_exec;

void Sections() {
    const auto* dos = (const IMAGE_DOS_HEADER*)g_img.base;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(g_img.base + dos->e_lfanew);
    const auto* sh = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i)
        if (sh[i].Characteristics & IMAGE_SCN_MEM_EXECUTE) g_exec.push_back({g_img.base + sh[i].VirtualAddress, sh[i].Misc.VirtualSize});
}

// raw search of a literal run in [lo, hi) (SEH-guarded, POD only); returns hi when not found
const uint8_t* FindRun(const uint8_t* lo, const uint8_t* hi, const uint8_t* nb, size_t n, bool* fault) {
    const uint8_t* found = hi;  // no return inside __try: clang -fasync-exceptions crashes on it
    __try {
        for (const uint8_t* cur = lo; cur + n <= hi;) {
            const uint8_t* f = (const uint8_t*)memchr(cur, nb[0], (size_t)(hi - cur) - n + 1);
            if (!f) break;
            if (!memcmp(f, nb, n)) { found = f; break; }
            cur = f + 1;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *fault = true;
        found = hi;
    }
    return found;
}

// count matches in the executable sections (stops at 2); anchor = the longest literal run
int Scan(const Pat& pt, uintptr_t& hit) {
    size_t best = 0, blen = 0;
    for (size_t i = 0; i < pt.b.size();) {
        if (!pt.m[i]) {
            ++i;
            continue;
        }
        size_t j = i;
        while (j < pt.b.size() && pt.m[j]) ++j;
        if (j - i > blen) {
            blen = j - i;
            best = i;
        }
        i = j;
    }
    if (blen < 3) return -1;
    const uint8_t* nb = pt.b.data() + best;
    int n = 0;
    for (const Sec& s : g_exec) {
        const uint8_t* lo = (const uint8_t*)s.a;
        const uint8_t* hi = lo + s.n;
        for (const uint8_t* cur = lo + best;;) {
            bool fault = false;
            const uint8_t* f = FindRun(cur, hi, nb, blen, &fault);
            if (fault) return -2;
            if (f == hi) break;
            const uint8_t* st = f - best;
            if (st >= lo && st + pt.b.size() <= hi && MatchAt(st, pt)) {
                if (++n == 1) hit = (uintptr_t)st;
                if (n >= 2) return n;
            }
            cur = f + 1;
        }
    }
    return n;
}

bool InImg(uint64_t v) { return v > g_img.base && v < g_img.end; }

void Fail(int i, const char* fmt, const char* nm) {
    char b[160];
    snprintf(b, sizeof(b), fmt, nm);
    g_why[i] = b;
    g_res[i].why = g_why[i].c_str();
}

// any miss that leaves the site unresolved (its group off): one Report line
void SiteOff(const sites::Def& d) {
    char f[128];
    snprintf(f, sizeof f, "%s (site %s)", d.group, d.name);
    PSkip_Off("SoulCores", f, d.group);
}

// Another module's entry hook over the head (shared/hookchain.h HcForeignJump); *len = how many head bytes the jump covers
bool HeadHooked(uintptr_t p, size_t head, size_t* len = nullptr) {
    uint8_t b[16] = {};
    uintptr_t dest = 0;
    if (head < 5 || head > 16 || !Copy(b, p, 14)) return false;
    const unsigned n = HcForeignJump((const uint8_t*)p, b, &dest);
    if (!n) return false;
    if (len) *len = n > head ? n : head;
    return true;
}

void ResolveOne(int i) {
    const sites::Def& d = sites::kDefs[i];
    Res& r = g_res[i];
    const Pat pt = Parse(d.pattern);
    if (d.kind == sites::kNative) {  // no soul core site is a script native; the resolver for those is Boss Rematch's
        SiteOff(d);
        return Fail(i, "native site %s: not resolved by Soul Cores", d.name);
    }
    uintptr_t at = 0;
    // fast path: the known build, at the expected RVA (also accepts another module's hook over the head)
    if (g_img.knownBuild) {
        const uintptr_t exp = g_img.base + (d.kind == sites::kGlobal ? d.anchor : d.rva) - d.offset;
        uint8_t buf[128];
        if (pt.b.size() <= sizeof(buf) && Copy(buf, exp, pt.b.size())) {
            if (MatchAt(buf, pt)) at = exp;
            else if (size_t jl = 0; d.kind == sites::kHook && HeadHooked(exp + d.offset, d.head, &jl)) {
                bool ok = true;  // skip exactly the jump's bytes [offset, offset+jl); everything else must still match
                for (size_t k = 0; k < pt.b.size() && ok; ++k)
                    if (pt.m[k] && (k < d.offset || k >= d.offset + jl) && buf[k] != pt.b[k]) ok = false;
                if (ok) {
                    at = exp;
                    r.hookedByOther = true;
                }
            }
        }
    }
    if (!at) {
        uintptr_t hit = 0;
        const int n = Scan(pt, hit);
        if (n == 0) {
            char f[128];
            snprintf(f, sizeof f, "SoulCores %s (site %s)", d.group, d.name);
            PSkip_NoteGroup(f, d.group);
            return Fail(i, "pattern not found: %s", d.name);
        }
        if (n >= 2) return SiteOff(d), Fail(i, "pattern matches twice: %s", d.name);
        if (n < 0) return SiteOff(d), Fail(i, "pattern scan failed: %s", d.name);
        at = hit;
    }
    const uintptr_t site = at + d.offset;
    if (d.kind == sites::kGlobal) {
        int32_t disp = 0;
        if (!Rd(site + d.dispOff, disp)) return SiteOff(d), Fail(i, "anchor unreadable: %s", d.name);
        r.addr = (uintptr_t)((int64_t)site + d.insnLen + disp + d.addend);
        if (!InImg(r.addr)) {
            r.addr = 0;
            SiteOff(d);
            return Fail(i, "global outside the image: %s", d.name);
        }
        return;
    }
    r.addr = site;
}

}  // namespace

// SteamStub decrypts .text after the DLL loads: poll three sentinel patterns of this table (never a hook head: another mod may own it)
bool CodeReady() {
    if (g_exec.empty()) Sections();
    static const char* const kSent[] = {"fn:HasSkill", "chk:AttackCancelGate", "chk:SetPos_tail_a"};
    for (const char* nm : kSent) {
        const int i = SiteIndex(nm);
        if (i < 0) return false;
        const sites::Def& d = sites::kDefs[i];
        const Pat pt = Parse(d.pattern);
        if (g_img.knownBuild) {
            uint8_t buf[128];
            if (pt.b.size() > sizeof(buf) || !Copy(buf, g_img.base + d.rva - d.offset, pt.b.size()) || !MatchAt(buf, pt)) return false;
        } else {
            uintptr_t hit = 0;
            if (Scan(pt, hit) != 1) return false;
        }
    }
    return true;
}

void ResolveAll() {
    if (g_exec.empty()) Sections();
    for (int i = 0; i < sites::kCount; ++i) ResolveOne(i);
    const char* groups[8];
    int ng = 0;
    for (int i = 0; i < sites::kCount; ++i) {
        bool have = false;
        for (int k = 0; k < ng; ++k) have |= !strcmp(groups[k], sites::kDefs[i].group);
        if (!have && ng < 8) groups[ng++] = sites::kDefs[i].group;
    }
    for (int k = 0; k < ng; ++k) {
        int n = 0, ok = 0, other = 0, moved = 0;
        const char* why = nullptr;
        for (int i = 0; i < sites::kCount; ++i) {
            if (strcmp(sites::kDefs[i].group, groups[k])) continue;
            ++n;
            if (g_res[i].addr) {
                ++ok;
                other += g_res[i].hookedByOther;
                moved += (g_res[i].addr - g_img.base) != sites::kDefs[i].rva;
            } else if (!why) {
                why = g_res[i].why;
            }
        }
        Log("Sites %-7s %d/%d resolved%s%s%s%s", groups[k], ok, n, moved ? " (moved vs v2.02: pattern scan)" : "",
            other ? " (some heads already hooked by another module: chained)" : "", why ? " - first failure: " : "", why ? why : "");
    }
}

uintptr_t Site(const char* name) {
    for (int i = 0; i < sites::kCount; ++i)
        if (!strcmp(sites::kDefs[i].name, name)) return g_res[i].addr;
    return 0;
}

bool GroupOk(const char* group, const char** why) {
    for (int i = 0; i < sites::kCount; ++i) {
        if (strcmp(sites::kDefs[i].group, group)) continue;
        if (!g_res[i].addr) {
            if (why) *why = g_res[i].why ? g_res[i].why : "unresolved";
            return false;
        }
    }
    return true;
}

int SiteIndex(const char* name) {
    for (int i = 0; i < sites::kCount; ++i)
        if (!strcmp(sites::kDefs[i].name, name)) return i;
    return -1;
}
bool SiteHookedByOther(int i) { return i >= 0 && i < sites::kCount && g_res[i].hookedByOther; }

}  // namespace addon
