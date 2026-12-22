// assetlog_core.h - ASSETS / LOADTIME diagnostics, the parts with no game code (tests/assetlog_test.cpp):
//   - the game addresses as byte signatures (unique on 3.00.02 and 3.00.01: tests/test_assetlog_patterns.py),
//   - a lock-free ring of the last kRing asset events, a rate limiter, the top-N slowest assets,
//   - per-load records (the 58A level-load window) and the two report sections "-- loading times --" / "-- asset loading --",
//   - Mod Forge state parsing (Mods/Outfits/overlay, or package/shrine-rdb-state.json up to 2.0.27, + shrine-skins/<slug>/skin.json) -> modded hash -> outfit name,
//   - a tiny printf for the game's own error lines (%d %u %x %08x %s only; never more than three arguments).
// MEASUREMENT ONLY: nothing here changes what the game loads.
#pragma once
#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace assetlog {

// ---- game code (3.00.02 RVA in brackets; 3.00.01 the same unless noted) ----
// Create [3422c]: bool ResourceCreate(a1, a2, mgr (r8), a4, a5, flag, req (7th, [rsp+30h] at the call), ... 14 args). The
// per-type handler builds the resource: req+10h = handler result; null -> the game prints "can't create resource Name[%s]
// Hash[0x%08x]" with Hash = HashOf(mgr+218h, req). Returns al = 1 created / 0 failed. 5 E8 callers on both builds.
inline constexpr const char* kCreateSig =
    "40 55 56 57 41 54 41 55 41 56 41 57 48 81 EC 50 01 00 00 48 8D 6C 24 30 48 89 9D 78 01 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C5 "
    "48 89 85 10 01 00 00 48 8B 85 80 01 00 00 4D 8B F0";
// Inside Create, each proving one layout fact (must sit at exactly Create + the offset):
//   +299h mov edx,[r13+8] / mov rcx,r14 / call  -> req+8 = resource type id (the handler lookup key)
//   +2D4h call [rbx+0B0h] / lea rcx,[rbp+?] / mov [r13+10h],rax -> req+10h = handler result
//   +319h lea rcx,[r14+218h] / mov rdx,r13 / mov rdi,[rax] / call HashOf / mov edx,80000000h -> HashOf(mgr+218h, req)
inline constexpr const char* kCreateTypeSig = "41 8B 55 08 49 8B CE E8 ?? ?? ?? ??";
inline constexpr const char* kCreateResultSig = "FF 93 B0 00 00 00 48 8D 4D ?? 49 89 45 10";
inline constexpr const char* kHashOfSig = "49 8D 8E 18 02 00 00 49 8B D5 48 8B 38 E8 ?? ?? ?? ?? BA 00 00 00 80";
constexpr uint32_t kCreateTypeOff = 0x299, kCreateResultOff = 0x2D4, kHashOfOff = 0x319, kHashOfCall = 13;
constexpr uint32_t kTableOff = 0x218, kReqTypeOff = 8, kReqResultOff = 0x10;
// Lookup [723480]: int FindByHash(table, hash) - binary search of the sorted hash array, -1 = not found. Decoded from its
// resource-table caller [b9b17]: lea rbx,[r14+218h] / mov edx,edi / mov rcx,rbx / call Lookup / mov edx,eax / mov rcx,rbx /
// call Slot / mov ebx,0FFFFFFh. 24 E8 callers (other tables use the same function: a miss only counts when the table is a
// resource table Create has seen).
inline constexpr const char* kLookupSiteSig =
    "49 8D 9E 18 02 00 00 8B D7 48 8B CB E8 ?? ?? ?? ?? 8B D0 48 8B CB E8 ?? ?? ?? ?? BB FF FF FF 00";
constexpr uint32_t kLookupCall = 12;
// ErrLog [b86e90]: the game's resource error printf (varargs). Its 19 E8 callers are the resource/inflate failure lines:
// "can't create resource Name[%s] Hash[0x%08x]" (3), "Error at CInflateTask::Execute InflateFunc , %d / %d" (4),
// "Resource Info Header is corrupted", "failed to register/create an Object Header {objectNameHash:0x%08x}", "CResourceDatabase::
// DeqCreate CreateResource failed. [nResFileID:%d]", "[Error] Failed to read RIS Header ...", "Detected Illegal State ...".
inline constexpr const char* kErrLogSig =
    "48 8B C4 48 89 48 08 48 89 50 10 4C 89 40 18 4C 89 48 20 48 83 EC 48 BA 01 00 00 00 48 8D 0D ?? ?? ?? ?? E8";
constexpr int kWantCreateCallers = 5, kWantLookupCallers = 24, kWantErrCallers = 19;

// ---- an address that may not be there yet ----
// Asked for once a poller tick (50 ms): at once, then once a second while it is 0, for half a minute. A lookup made while the game's
// code was still being unpacked is then not the answer for the whole session; one that is really missing costs 30 cheap lookups.
struct LateLookup {
    static constexpr int kTicks = 20, kTries = 30;
    uint32_t at = 0;
    int tries = 0, wait = 0;
    // true once: it was found (at != 0) or given up (at == 0)
    template <class Find>
    bool Tick(Find find) {
        if (at || tries >= kTries || (wait && --wait)) return false;
        at = find();
        wait = kTicks;
        return ++tries >= kTries || at;
    }
};

// ---- events ----
enum Kind : uint8_t { kNone = 0, kMiss, kFail, kGameErr, kInflateErr, kSlow, kModded, kKinds };
inline const char* KindName(int k) {
    static const char* const n[kKinds] = {"?", "MISS", "FAIL", "GAMEERR", "INFLATE", "SLOW", "MODDED"};
    return k > 0 && k < kKinds ? n[k] : "?";
}
struct Event {
    uint32_t tMs = 0;   // ms of the local day (report stamp)
    uint32_t hash = 0;  // asset hash, 0 = unknown
    uint32_t type = 0;  // resource type id (req+8), 0xFFFFFFFF = unknown
    uint32_t ms = 0;    // create time (slow / modded / fail)
    uint16_t load = 0;  // load # it happened in (0 = outside a load)
    uint8_t kind = 0;
    char text[81] = {};  // outfit name or the game's error text
};
static_assert(sizeof(Event) == 100, "Event layout");

// Last N events; Push from any thread, Read from any thread (also the crash writer: no lock, torn slots are skipped).
template <int N>
struct Ring {
    std::atomic<uint32_t> next{0};
    std::atomic<uint32_t> seq[N] = {};
    Event ev[N];
    void Push(const Event& e) {
        const uint32_t i = next.fetch_add(1, std::memory_order_relaxed);
        const uint32_t s = i % N;
        seq[s].store(0, std::memory_order_release);
        ev[s] = e;
        seq[s].store(i + 1, std::memory_order_release);
    }
    // Oldest first, at most max; returns the count copied.
    int Read(Event* out, int max) const {
        const uint32_t end = next.load(std::memory_order_acquire);
        const uint32_t begin = end > (uint32_t)N ? end - (uint32_t)N : 0;
        int n = 0;
        for (uint32_t i = begin; i < end && n < max; ++i) {
            const uint32_t s = i % N;
            if (seq[s].load(std::memory_order_acquire) != i + 1) continue;
            Event e = ev[s];
            if (seq[s].load(std::memory_order_acquire) != i + 1) continue;
            out[n++] = e;
        }
        return n;
    }
    uint32_t Total() const { return next.load(std::memory_order_relaxed); }
};
constexpr int kRing = 200;

// Spin lock with a bounded try (the crash writer must never wait on a frozen thread).
struct Spin {
    std::atomic<bool> f{false};
    bool TryLock(int spins = 1 << 16) {
        for (int i = 0; i < spins; ++i)
            if (!f.exchange(true, std::memory_order_acquire)) return true;
        return false;
    }
    void Lock() {
        while (f.exchange(true, std::memory_order_acquire)) {
        }
    }
    void Unlock() { f.store(false, std::memory_order_release); }
};

// At most perWindow log lines per windowMs; the rest are counted and reported once by the next allowed line / summary.
struct Rate {
    uint32_t start = 0;
    int used = 0, suppressed = 0;
    bool primed = false;
    // true = log it. *dropped = lines swallowed since the last allowed one (reported with this line).
    bool Allow(uint32_t nowMs, int perWindow, uint32_t windowMs, int* dropped) {
        *dropped = 0;
        if (!primed || nowMs - start >= windowMs) {
            primed = true;
            start = nowMs;
            used = 0;
        }
        if (used >= perWindow) {
            ++suppressed;
            return false;
        }
        ++used;
        *dropped = suppressed;
        suppressed = 0;
        return true;
    }
};

// The N slowest creates this session (hash, type, ms, load #).
struct Slowest {
    static constexpr int N = 10;
    Event e[N];
    int n = 0;
    // false when ms does not beat the current N-th.
    bool Offer(const Event& x) {
        if (n == N && x.ms <= e[N - 1].ms) return false;
        int i = n < N ? n++ : N - 1;
        while (i > 0 && e[i - 1].ms < x.ms) {
            e[i] = e[i - 1];
            --i;
        }
        e[i] = x;
        return true;
    }
};

// ---- per-load records (58A window) ----
struct LoadRec {
    uint16_t n = 0;
    bool open = false;
    uint32_t startMs = 0;              // ms of day at 58A set
    float totalS = 0, readyS = -1;     // readyS: set -> stage ready, -1 = never seen
    float mbRead = -1, cpuS = -1;      // process disk reads (GetProcessIoCounters), process CPU-s
    uint32_t creates = 0, fails = 0, errs = 0, inflErrs = 0, misses = 0, slow = 0, modded = 0;  // errs includes inflErrs
    uint32_t maxMs = 0, maxHash = 0;   // slowest create in this load
};
struct LoadBook {
    static constexpr int N = 20;
    LoadRec r[N];
    int total = 0;  // loads seen this session
    LoadRec& Open(uint32_t startMs) {
        LoadRec& x = r[total % N];
        x = LoadRec{};
        x.n = (uint16_t)(total + 1);
        x.open = true;
        x.startMs = startMs;
        ++total;
        return x;
    }
    LoadRec* Cur() { return total && r[(total - 1) % N].open ? &r[(total - 1) % N] : nullptr; }
    // Oldest first.
    int Read(LoadRec* out, int max) const {
        const int k = (std::min)(total, N);
        int n = 0;
        for (int i = total - k; i < total && n < max; ++i) out[n++] = r[i % N];
        return n;
    }
};

// ---- session counters ----
struct Counters {
    std::atomic<uint64_t> creates{0}, createUs{0};
    std::atomic<uint32_t> fails{0}, misses{0}, errs{0}, inflErrs{0}, slow{0}, modded{0}, lookups{0};
};

// ---- text ----
struct Out {
    char* p;
    size_t cap, n = 0;
    Out(char* b, size_t c) : p(b), cap(c) {
        if (cap) p[0] = 0;
    }
    void F(const char* fmt, ...) {
        if (n + 1 >= cap) return;
        va_list a;
        va_start(a, fmt);
        const int k = vsnprintf(p + n, cap - n, fmt, a);
        va_end(a);
        if (k > 0) n = (std::min)(cap - 1, n + (size_t)k);
    }
};
inline void Stamp(char* b, size_t cap, uint32_t tMs) {
    snprintf(b, cap, "%02u:%02u:%02u.%03u", (unsigned)(tMs / 3600000 % 24), (unsigned)(tMs / 60000 % 60), (unsigned)(tMs / 1000 % 60),
             (unsigned)(tMs % 1000));
}
inline void Num(char* b, size_t cap, float v, const char* fmt) {
    if (v < 0) snprintf(b, cap, "-");
    else snprintf(b, cap, fmt, (double)v);
}

// "-- loading times --" body. drive = "C: SSD (NVMe)" etc.; hooks = asset hooks on (else the slowest list says why it is empty).
// mode = [Debug] AssetLog now; 0 adds a one-line hint on how to get the per-asset detail (-1 = unknown, no hint).
inline size_t LoadTimesText(char* buf, size_t cap, const LoadRec* rec, int n, int total, const char* drive, const Event* slow,
                            int nSlow, bool hooks, uint32_t nowMs, int mode = -1) {
    Out o(buf, cap);
    o.F("  game drive: %s | loads this session: %d%s\r\n", drive && drive[0] ? drive : "unknown", total,
        total > n ? " (oldest not shown)" : "");
    if (!n) o.F("  (no level load seen yet)\r\n");
    else
        o.F("  load  start         total s  set->ready  ready->clear  read MB  CPU-s  creates  fail err infl miss slow  slowest\r\n");
    for (int i = 0; i < n; ++i) {
        const LoadRec& r = rec[i];
        char st[16], tot[16], rd[16], rc[16], mb[16], cpu[16], sl[40];
        Stamp(st, sizeof st, r.startMs);
        const float t = r.open ? (float)((nowMs - r.startMs) % 86400000u) / 1000.0f : r.totalS;
        Num(tot, sizeof tot, t, "%.1f");
        Num(rd, sizeof rd, r.readyS, "%.1f");
        Num(rc, sizeof rc, r.readyS >= 0 && !r.open ? r.totalS - r.readyS : -1.0f, "%.1f");
        Num(mb, sizeof mb, r.mbRead, "%.0f");
        Num(cpu, sizeof cpu, r.cpuS, "%.1f");
        if (r.maxMs) snprintf(sl, sizeof sl, "0x%08X %u ms", r.maxHash, r.maxMs);
        else snprintf(sl, sizeof sl, "-");
        o.F("  #%-4u %s %8s%s %10s  %12s  %7s  %5s  %7u  %4u %3u %4u %4u %4u  %s\r\n", (unsigned)r.n, st, tot, r.open ? "+" : " ", rd, rc,
            mb, cpu, r.creates, r.fails, r.errs, r.inflErrs, r.misses, r.slow, sl);
    }
    if (n && rec[n - 1].open) o.F("  (+ = load still running)\r\n");
    bool noSplit = false;  // GH #297: the stage state never left 'ready' during that load (no set->ready split)
    for (int i = 0; i < n; ++i) noSplit |= !rec[i].open && rec[i].readyS < 0;
    if (noSplit) o.F("  (set->ready \"-\": the stage stayed in its ready state for the whole load, so there is no split)\r\n");
    if (nSlow) {
        o.F("  slowest assets this session (create time on the loader thread; size not known at this point):\r\n");
        for (int i = 0; i < nSlow; ++i) {
            const Event& e = slow[i];
            char type[16];
            if (e.type == 0xFFFFFFFFu) snprintf(type, sizeof type, "?");
            else snprintf(type, sizeof type, "0x%X", e.type);
            o.F("    0x%08X type %-6s %5u ms  load #%u%s%s%s\r\n", e.hash, type, e.ms, (unsigned)e.load, e.text[0] ? "  outfit \"" : "",
                e.text, e.text[0] ? "\"" : "");
        }
    } else {
        o.F("  slowest assets: %s\r\n", hooks ? "(none recorded yet)" : "(asset hooks off: [Debug] AssetLog = 0 or not found on this build)");
    }
    if (mode == 0)
        o.F("  more detail: mod menu > Report tab > \"Asset loading log\" = Basic, play until a slow load, then send a Report right after.\r\n");
    return o.n;
}

struct HookState {
    int mode = 0;  // [Debug] AssetLog
    int create = 0, lookup = 0, errlog = 0;  // call sites hooked
    int modHashes = 0, outfits = 0;          // Mod Forge assets known
    const char* why = "";                    // why hooks are off
};
// "-- asset loading --" body.
inline size_t AssetText(char* buf, size_t cap, const HookState& h, const Counters& c, const Event* ev, int n, uint32_t ringTotal) {
    Out o(buf, cap);
    o.F("  AssetLog %d | hooks: create %d/%d, lookup %d/%d, game error lines %d/%d%s%s | Mod Forge: %d assets of %d outfits\r\n", h.mode,
        h.create, kWantCreateCallers, h.lookup, kWantLookupCallers, h.errlog, kWantErrCallers, h.why[0] ? " - " : "", h.why, h.modHashes,
        h.outfits);
    const uint64_t cr = c.creates.load();
    o.F("  session: %llu creates (avg %.2f ms), %u failed, %u lookup misses, %u game error lines (%u inflate), %u slow >250 ms, "
        "%u modded loads\r\n",
        (unsigned long long)cr, cr ? (double)c.createUs.load() / 1000.0 / (double)cr : 0.0, c.fails.load(), c.misses.load(), c.errs.load(),
        c.inflErrs.load(), c.slow.load(), c.modded.load());
    if (!n) {
        o.F("  (no asset events)\r\n");
        return o.n;
    }
    o.F("  last %d of %u events (oldest first):\r\n", n, ringTotal);
    for (int i = 0; i < n; ++i) {
        const Event& e = ev[i];
        char st[16];
        Stamp(st, sizeof st, e.tMs);
        o.F("  %s %-7s", st, KindName(e.kind));
        if (e.hash) o.F(" 0x%08X", e.hash);
        if (e.type != 0xFFFFFFFFu && e.kind != kGameErr && e.kind != kInflateErr) o.F(" type 0x%X", e.type);
        if (e.ms) o.F(" %u ms", e.ms);
        if (e.load) o.F(" load #%u", (unsigned)e.load);
        if (e.text[0]) o.F(e.kind == kModded || e.kind == kSlow || e.kind == kFail ? " outfit \"%s\"" : " | %s", e.text);
        o.F("\r\n");
    }
    return o.n;
}

// ---- the game's error lines ----
// Mini printf over the game format: %d %i %u %x %X (with flags/width), %s through readStr (bounded), %% ; at most 3 args.
inline size_t GameFmt(char* out, size_t cap, const char* fmt, const uint64_t* args, int nArgs,
                      bool (*readStr)(const char* p, char* dst, size_t cap)) {
    size_t n = 0;
    int ai = 0;
    auto put = [&](char ch) {
        if (n + 1 < cap) out[n++] = ch;
    };
    for (const char* f = fmt; *f && n + 1 < cap; ++f) {
        if (*f == '\n' || *f == '\r') continue;
        if (*f != '%') {
            put(*f);
            continue;
        }
        const char* spec = f++;
        if (*f == '%') {
            put('%');
            continue;
        }
        while (*f && strchr("-+ #0123456789.lh", *f)) ++f;
        if (!*f) break;
        char sf[16];
        const size_t sl = (std::min)((size_t)(f - spec) + 1, sizeof sf - 1);
        memcpy(sf, spec, sl);
        sf[sl] = 0;
        char tmp[64];
        tmp[0] = 0;
        const uint64_t v = ai < nArgs ? args[ai] : 0;
        const bool have = ai < nArgs;
        ++ai;
        switch (*f) {
            case 'd': case 'i': case 'u': case 'x': case 'X': {
                // strip length modifiers, print the low 32 bits (the game passes int / u32 here)
                char clean[16];
                size_t k = 0;
                for (size_t j = 0; j < sl && k < sizeof clean - 1; ++j)
                    if (sf[j] != 'l' && sf[j] != 'h') clean[k++] = sf[j];
                clean[k] = 0;
                if (!have) snprintf(tmp, sizeof tmp, "?");
                else if (*f == 'd' || *f == 'i') snprintf(tmp, sizeof tmp, clean, (int)(uint32_t)v);
                else snprintf(tmp, sizeof tmp, clean, (unsigned)(uint32_t)v);
                break;
            }
            case 's':
                if (!have || !v || !readStr || !readStr((const char*)(uintptr_t)v, tmp, 48)) snprintf(tmp, sizeof tmp, "?");
                break;
            default: snprintf(tmp, sizeof tmp, "?"); break;
        }
        for (const char* t = tmp; *t; ++t) put(*t);
    }
    out[n] = 0;
    return n;
}
// Which hash a game error line carries: 0 none, else the argument index + 1.
struct ErrClass {
    Kind kind = kGameErr;
    int hashArg = 0;
};
inline ErrClass ClassifyErr(const char* fmt) {
    ErrClass c;
    if (!fmt) return c;
    if (strstr(fmt, "InflateFunc")) c.kind = kInflateErr;
    else if (strstr(fmt, "can't create resource")) c.hashArg = 2;  // Name[%s] Hash[0x%08x]
    else if (strstr(fmt, "objectNameHash")) c.hashArg = 1;
    return c;
}

// ---- Mod Forge state ----
// "managedFdatas":["0x98989898.fdata",...] -> the fdata hashes Mod Forge put into package/.
// Mods/Outfits/overlay/overlay.txt (shared/overlay_list_calc.h): "file<TAB>package\\0x12345678.fdata<TAB>size" lines
inline std::vector<uint32_t> ParseOverlayFdatas(const std::string& t) {
    std::vector<uint32_t> out;
    static const char kLine[] = "\nfile\tpackage\\0x";
    for (size_t p = 0; (p = t.find(kLine, p)) != std::string::npos;) {
        p += sizeof kLine - 1;
        if (t.compare(p + 8 > t.size() ? t.size() : p + 8, 6, ".fdata") == 0) out.push_back((uint32_t)std::strtoul(t.substr(p, 8).c_str(), nullptr, 16));
    }
    return out;
}
inline std::vector<uint32_t> ParseManaged(const std::string& j) {
    std::vector<uint32_t> out;
    size_t p = j.find("\"managedFdatas\"");
    if (p == std::string::npos) return out;
    p = j.find('[', p);
    const size_t e = p == std::string::npos ? p : j.find(']', p);
    if (e == std::string::npos) return out;
    for (size_t q = p; (q = j.find("0x", q)) != std::string::npos && q < e; q += 2) {
        char* end = nullptr;
        const unsigned long v = strtoul(j.c_str() + q + 2, &end, 16);
        if (end && end - (j.c_str() + q + 2) == 8) out.push_back((uint32_t)v);
    }
    return out;
}
inline bool JsonStr(const std::string& j, const char* key, std::string& out) {
    const std::string k = std::string("\"") + key + "\"";
    size_t p = j.find(k);
    if (p == std::string::npos) return false;
    p = j.find(':', p + k.size());
    if (p == std::string::npos) return false;
    p = j.find_first_not_of(" \t\r\n", p + 1);
    if (p == std::string::npos || j[p] != '"') return false;
    out.clear();
    for (++p; p < j.size() && j[p] != '"'; ++p) {
        if (j[p] == '\\' && p + 1 < j.size()) ++p;
        const unsigned char ch = (unsigned char)j[p];
        out += ch >= 0x20 && ch < 0x7F ? (char)ch : '?';
    }
    return true;
}
inline bool JsonNum(const std::string& j, const char* key, uint64_t& v) {
    const std::string k = std::string("\"") + key + "\"";
    size_t p = j.find(k);
    if (p == std::string::npos) return false;
    p = j.find(':', p + k.size());
    if (p == std::string::npos) return false;
    p = j.find_first_not_of(" \t\r\n", p + 1);
    if (p == std::string::npos || j[p] < '0' || j[p] > '9') return false;
    v = strtoull(j.c_str() + p, nullptr, 10);
    return true;
}
struct Skin {
    std::string name;
    bool enabled = false;
    uint32_t fdataHash = 0;
    std::vector<uint32_t> hashes;
};
inline bool ParseSkin(const std::string& j, Skin& s) {
    s = Skin{};
    if (!JsonStr(j, "displayName", s.name) && !JsonStr(j, "slug", s.name)) return false;
    size_t p = j.find("\"enabled\"");
    if (p != std::string::npos) {
        p = j.find(':', p);
        s.enabled = p != std::string::npos && j.compare(j.find_first_not_of(" \t", p + 1), 4, "true") == 0;
    }
    uint64_t fh = 0;
    if (JsonNum(j, "fdataHash", fh)) s.fdataHash = (uint32_t)fh;
    p = j.find("\"assetHashes\"");
    if (p != std::string::npos) {
        p = j.find('[', p);
        const size_t e = p == std::string::npos ? p : j.find(']', p);
        if (e != std::string::npos) {
            const char* c = j.c_str() + p + 1;
            const char* ce = j.c_str() + e;
            while (c < ce) {
                if (*c >= '0' && *c <= '9') {
                    char* end = nullptr;
                    s.hashes.push_back((uint32_t)strtoull(c, &end, 10));
                    c = end;
                } else {
                    ++c;
                }
            }
        }
    }
    return true;
}
// Sorted (hash, outfit index) table; Find -> outfit index or -1.
struct ModMap {
    std::vector<std::pair<uint32_t, int>> h;
    std::vector<std::string> names;
    // A skin counts when it is enabled and, if the managed list is known, its fdata is in it (or it was remapped: enabled wins).
    void Add(const Skin& s) {
        if (!s.enabled || s.hashes.empty()) return;
        const int idx = (int)names.size();
        names.push_back(s.name.substr(0, 48));
        for (uint32_t x : s.hashes) h.push_back({x, idx});
    }
    void Finish() {
        std::sort(h.begin(), h.end());
        h.erase(std::unique(h.begin(), h.end(), [](const std::pair<uint32_t, int>& a, const std::pair<uint32_t, int>& b) { return a.first == b.first; }),
                h.end());
    }
    int Find(uint32_t hash) const {
        auto it = std::lower_bound(h.begin(), h.end(), std::make_pair(hash, -1));
        return it != h.end() && it->first == hash ? it->second : -1;
    }
};

}  // namespace assetlog
