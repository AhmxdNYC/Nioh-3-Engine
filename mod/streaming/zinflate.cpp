// zinflate.cpp - Inflate ([Patches] Inflate = 1 by default, #108787): libdeflate for the game's 16 KiB zlib chunks, same
// bytes out, the game's own zlib on any libdeflate error. Contract and proof: zinflate.h. Call sites: patched here (Start).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "st_ini.h"

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "../shared/gamerva.h"
#include "../shared/hookpatch.h"
#include "zinflate.h"
#include "../common/third_party/libdeflate/libdeflate.h"
#include "../shared/pattern_skip.h"  // #163749: report line when a byte check turns a feature off

namespace zinfl {
namespace {

constexpr uint32_t kChunk = 0x4000;  // the wrappers' stack output buffer (rbp-60h .. rbp+3FA0h)
constexpr int kVerifyChunks = 2000;

// v2.02 / DLC2 wrapper / helper bodies, FNV-1a 64 over the whole function (no absolute addresses inside: rip-relative and rel32
// only), from decrypted dumps. A different body (other build, another patch inside) -> that wrapper stays the game's.
// #load-opt: the FNV covers the rip-relative disp32 / rel32 bytes too, so fnvDlc2 (taken on 3.00.01) does not match 3.00.02,
// where only those displacements moved. `dlc2` is the same body with every rip-relative disp32 and every rel32 to outside the
// function masked (?? = displacement only; every other byte literal), from the 3.00.01 and 3.00.02 dumps; unique in the code
// of both (tests/test_zinflate_patterns.py). A body passes on its v2.02 FNV, its 3.00.01 FNV, or the masked DLC2 bytes.
struct Body { uint32_t rva, len; uint64_t fnv, fnvDlc2; const char* dlc2; };
constexpr Body kWrapA = {0x420654, 0x11C, 0xb6b87fffdc9cf8f0ull, 0x4689a83774162d7dull,  // ZlibInflateChunk16K
    "40 55 53 56 57 41 56 48 8D AC 24 50 08 FF FF B8 B0 F8 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B 05 ?? ?? ?? ?? 48 "
    "33 C4 48 89 85 A0 F7 00 00 48 83 64 24 28 00 48 8D 85 A0 3F 00 00 48 8B FA 48 89 44 24 20 33 D2 48 C7 44 24 "
    "30 00 B8 00 00 4D 8B F0 48 8B F1 48 8D 4C 24 40 49 8B D9 44 8D 42 58 E8 ?? ?? ?? ?? 8B 85 00 F8 00 00 48 8D "
    "15 ?? ?? ?? ?? 89 44 24 48 48 8D 4C 24 40 48 8D 45 A0 48 89 5C 24 40 48 89 44 24 50 41 B8 58 00 00 00 48 8D "
    "05 ?? ?? ?? ?? 89 7C 24 58 48 89 44 24 70 48 8D 05 ?? ?? ?? ?? 48 89 44 24 78 48 8D 44 24 20 48 89 45 80 E8 "
    "?? ?? ?? ?? 85 C0 74 04 32 C0 EB 3F BA 04 00 00 00 48 8D 4C 24 40 E8 ?? ?? ?? ?? 48 8D 4C 24 40 83 F8 01 74 "
    "07 E8 ?? ?? ?? ?? EB DC 8B 54 24 5C 49 89 16 E8 ?? ?? ?? ?? 44 8B 44 24 5C 48 8D 55 A0 48 8B CE E8 ?? ?? ?? "
    "?? B0 01 48 8B 8D A0 F7 00 00 48 33 CC E8 ?? ?? ?? ?? 48 81 C4 B0 F8 00 00 41 5E 5F 5E 5B 5D C3"};
constexpr Body kWrapC = {0xA09A40, 0x137, 0x6509dcbbe8ba8732ull, 0x902a21361a4a9d0eull,  // ZlibInflateChunk16K_C
    "40 55 53 56 57 41 54 41 56 41 57 48 8D AC 24 50 08 FF FF B8 B0 F8 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B 05 ?? "
    "?? ?? ?? 48 33 C4 48 89 85 A0 F7 00 00 8B 9D 10 F8 00 00 48 8D 85 A0 3F 00 00 49 8B 31 4D 8D 71 08 48 83 64 "
    "24 28 00 48 8B FA 33 D2 48 89 44 24 20 4D 8B E0 48 C7 44 24 30 00 B8 00 00 4C 8B F9 83 C3 F8 48 8D 4C 24 40 "
    "44 8D 42 58 E8 ?? ?? ?? ?? 48 8D 45 A0 4C 89 74 24 40 48 89 44 24 50 8B D3 48 8D 05 ?? ?? ?? ?? 89 5C 24 48 "
    "48 89 44 24 70 49 8B CE 48 8D 05 ?? ?? ?? ?? 89 7C 24 58 48 89 44 24 78 48 8D 44 24 20 48 89 45 80 E8 ?? ?? "
    "?? ?? 48 3B C6 75 37 41 B8 58 00 00 00 48 8D 15 ?? ?? ?? ?? 48 8D 4C 24 40 E8 ?? ?? ?? ?? 85 C0 75 1C 8D 50 "
    "04 48 8D 4C 24 40 E8 ?? ?? ?? ?? 48 8D 4C 24 40 83 F8 01 74 28 E8 ?? ?? ?? ?? 32 C0 48 8B 8D A0 F7 00 00 48 "
    "33 CC E8 ?? ?? ?? ?? 48 81 C4 B0 F8 00 00 41 5F 41 5E 41 5C 5F 5E 5B 5D C3 8B 54 24 5C 49 89 14 24 E8 ?? ?? "
    "?? ?? 44 8B 44 24 5C 48 8D 55 A0 49 8B CF E8 ?? ?? ?? ?? B0 01 EB BD"};
constexpr Body kSumC = {0xA347D8, 0x81, 0xd4139a90f6ddeec9ull, 0x8f694b2c773ac093ull,  // payload checksum used by _C (leaf)
    "8B C2 4C 8D 05 ?? ?? ?? ?? 83 E0 1F 44 8B D2 4C 8B D9 45 8B CA 4D 8B 04 C0 83 FA 10 72 4E 49 8B C0 48 33 41 "
    "08 B9 F8 FF FF FF 83 E0 1F 4C 3B D0 44 0F 47 C8 4C 23 C9 49 8B C0 33 D2 49 33 03 49 F7 F2 48 23 D1 33 C9 4A "
    "8D 04 0A 4C 3B D0 48 0F 43 CA 4A 8D 04 19 4A 8D 0C 08 48 3B C1 72 04 49 8B C0 C3 4C 03 00 48 83 C0 08 EB EE "
    "B9 F8 FF FF FF 4C 23 C9 83 FA 08 73 BE 49 8B D2 49 33 D0 EB C1"};
// DLC2 _C: its payload-checksum call (E8 rel32, masked in the pattern) sits at +B1h and must reach kSumC (the leaf Repl calls).
constexpr uint32_t kWrapCSumCall = 0xB1;

void (*g_log)(const char*, ...) = nullptr;
uintptr_t g_base = 0;
int g_mode = 0;
bool g_repl[3] = {false, false, false};

std::atomic<int> g_verifyTaken{0}, g_verifyDone{0};
std::atomic<int> g_vMismatch{0}, g_vLdRefused{0}, g_vBothFail{0}, g_vSame{0};
std::atomic<uint64_t> g_fallbacks{0};

hookpatch::ThunkPage g_page;   // this module's thunk page (one jmp thunk per patched site)
int g_siteRes[kNSites] = {-1, -1, -1, -1, -1, -1, -1};  // SiteResult per kSites entry

// One per thread, from the process heap, never freed (no free at DLL unload or thread exit: the game's loader threads
// live as long as the process, and a decompressor is ~11 KB).
struct Tls {
    libdeflate_decompressor* d;
    int lastResult;
    uint8_t scratch[kChunk];
};
thread_local Tls* t_tls = nullptr;

void* HeapMalloc(size_t n) { return HeapAlloc(GetProcessHeap(), 0, n); }
void NoFree(void*) {}

Tls* GetTls() {
    if (Tls* t = t_tls) return t;
    Tls* t = static_cast<Tls*>(HeapAlloc(GetProcessHeap(), 0, sizeof(Tls)));
    if (!t) return nullptr;
    libdeflate_options o;
    memset(&o, 0, sizeof(o));
    o.sizeof_options = sizeof(o);
    o.malloc_func = &HeapMalloc;
    o.free_func = &NoFree;
    t->d = libdeflate_alloc_decompressor_ex(&o);
    t->lastResult = 0;
    if (!t->d) {
        HeapFree(GetProcessHeap(), 0, t);
        return nullptr;
    }
    t_tls = t;
    return t;
}

// 1 ok: out[0..*n) written. 0: libdeflate refused (t->lastResult).
int DecodeTo(Tls* t, void* out, uint32_t lim, size_t* n, const void* src, uint32_t csize) {
    const libdeflate_result r = libdeflate_zlib_decompress(t->d, src, csize, out, lim, n);
    t->lastResult = (int)r;
    return r == LIBDEFLATE_SUCCESS;
}

int DecodeT(Tls* t, void* dst, uint32_t cap, uint64_t* outLen, const void* src, uint32_t csize) {
    const uint32_t lim = cap < kChunk ? cap : kChunk;
    // Always decode into the per-thread scratch, then copy, like the game (stack buffer, memcpy on success): a refused
    // chunk leaves dst and *outLen untouched, so a chunk the game also rejects looks exactly as before (#109526).
    size_t n = 0;
    if (!DecodeTo(t, t->scratch, lim, &n, src, csize)) return 0;
    memcpy(dst, t->scratch, n);
    *outLen = n;
    return 1;
}

uint64_t Fnv(const uint8_t* p, uint32_t n) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (uint32_t i = 0; i < n; ++i) h = (h ^ p[i]) * 0x100000001b3ull;
    return h;
}
// p[0..len) against a "AA ?? BB" pattern of exactly len tokens (?? = any byte). False on a malformed pattern or a length
// mismatch, so a pattern that does not describe the whole body never passes.
bool MaskedOk(const uint8_t* p, uint32_t len, const char* pat) {
    if (!pat) return false;
    uint32_t i = 0;
    for (const char* c = pat; *c;) {
        if (*c == ' ') { ++c; continue; }
        if (!c[1] || i >= len) return false;
        if (c[0] == '?' && c[1] == '?') {
            ++i;
        } else {
            auto hex = [](char ch) -> int {
                return ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'A' && ch <= 'F' ? ch - 'A' + 10 : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : -1;
            };
            const int hi = hex(c[0]), lo = hex(c[1]);
            if (hi < 0 || lo < 0 || p[i] != (uint8_t)(hi << 4 | lo)) return false;
            ++i;
        }
        c += 2;
    }
    return i == len;
}
// 0 = no match, 1 = v2.02 / 3.00.01 FNV (exact bytes), 2 = DLC2 masked bytes (displacements free)
int BodyMatch(const Body& b) {
    const uint32_t r = Grva(b.rva);
    if (!r) return 0;
    const uint8_t* p = (const uint8_t*)(g_base + r);
    const uint64_t h = Fnv(p, b.len);
    if (h == b.fnv || (b.fnvDlc2 && h == b.fnvDlc2)) return 1;
    return MaskedOk(p, b.len, b.dlc2) ? 2 : 0;
}
// _C passes on the masked body only if its checksum call reaches the kSumC Repl uses (the rel32 there is masked).
bool WrapCSumCallOk() {
    const uint32_t c = Grva(kWrapC.rva), s = Grva(kSumC.rva);
    if (!c || !s) return false;
    const uint8_t* e8 = (const uint8_t*)(g_base + c + kWrapCSumCall);
    int32_t rel;
    memcpy(&rel, e8 + 1, 4);
    return e8[0] == 0xE8 && (uintptr_t)(e8 + 5 + rel) == g_base + s;
}

// #load-opt: decode cost, so a report can say how much of a load the unpacker is. Per libdeflate chunk one QPC pair
// (~50 ns against ~20-60 us of inflate). One "Inflate: N s since the last line" line at most every kStatsSec while >= kStatsMinChunks
// chunks came in since the last one (a level load gives one line per ~10 s of it; idle streaming stays quiet). The logger is
// whichever decoding thread wins the CAS on g_stLastQpc; the others skip, so a line costs no decoding thread a wait.
constexpr double kStatsSec = 30.0;  // like the other lines: a report has room for only a few of this log's newest lines
constexpr uint64_t kStatsMinChunks = 500;
std::atomic<uint64_t> g_stChunks{0}, g_stBytes{0}, g_stTicks{0};
std::atomic<uint64_t> g_stLastQpc{0};
std::atomic<uint64_t> g_stLogChunks{0};                                         // chunks at the last line (written by the logger)
uint64_t g_stLogBytes = 0, g_stLogTicks = 0, g_stLogFb = 0;                     // values at the last line (logging thread only)
std::atomic<uint64_t> g_vLdTicks{0}, g_vGameTicks{0};                            // verify mode: both decoders on the same chunks
double g_qpcSec = 0.0;  // seconds per QPC tick (0 until Start)
uint64_t Qpc() {
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    return (uint64_t)q.QuadPart;
}
void StatsMaybeLog(uint64_t now);

InflFn Game(int w) { return reinterpret_cast<InflFn>(g_base + Grva(kWrapRva[w])); }
using SumFn = uint64_t (*)(const void*, uint32_t);

void VerifyEnd() {
    if (g_verifyDone.fetch_add(1) + 1 != kVerifyChunks) return;
    const double ld = (double)g_vLdTicks.load() * g_qpcSec * 1e6 / kVerifyChunks, gm = (double)g_vGameTicks.load() * g_qpcSec * 1e6 / kVerifyChunks;
    g_log("Inflate verify: %d chunks, %d identical, %d MISMATCH, %d libdeflate refused (game result used), %d both failed; "
          "libdeflate %.1f us/chunk vs the game's zlib %.1f us/chunk (x%.2f); libdeflate only from now on",
          kVerifyChunks, g_vSame.load(), g_vMismatch.load(), g_vLdRefused.load(), g_vBothFail.load(), ld, gm, ld > 0 ? gm / ld : 0.0);
}

void StatsMaybeLog(uint64_t now) {
    if (!g_log || g_qpcSec <= 0) return;
    uint64_t last = g_stLastQpc.load(std::memory_order_relaxed);
    if ((double)(now - last) * g_qpcSec < kStatsSec) return;
    const uint64_t ch = g_stChunks.load(std::memory_order_relaxed);
    if (ch - g_stLogChunks.load(std::memory_order_relaxed) < kStatsMinChunks) return;
    if (!g_stLastQpc.compare_exchange_strong(last, now)) return;  // one thread logs; the others go on
    const uint64_t by = g_stBytes.load(), tk = g_stTicks.load(), fb = g_fallbacks.load();
    const uint64_t dc = ch - g_stLogChunks.load(std::memory_order_relaxed), dt = tk - g_stLogTicks;
    const double span = (double)(now - last) * g_qpcSec;
    g_log("Inflate: %.0f s since the last line: %llu chunks by libdeflate (%.0f MB out) in %.2f thread-s (%.1f us/chunk), %llu fallbacks | session %llu "
          "chunks, %.0f MB, %.2f thread-s",
          span, (unsigned long long)dc, (double)(by - g_stLogBytes) / 1048576.0, (double)dt * g_qpcSec,
          dc ? (double)dt * g_qpcSec * 1e6 / (double)dc : 0.0, (unsigned long long)(fb - g_stLogFb), (unsigned long long)ch,
          (double)by / 1048576.0, (double)tk * g_qpcSec);
    g_stLogChunks.store(ch, std::memory_order_relaxed);
    g_stLogBytes = by;
    g_stLogTicks = tk;
    g_stLogFb = fb;
}

// Repl head: wrapper A09A40 (W 2) checks a u64 sum before its payload; pay/plen/pre as the wrapper would reach inflate
template <int W>
static __forceinline void ReplPre(const void* src, uint32_t csize, const void*& pay, uint32_t& plen, bool& pre) {
    if constexpr (W == 2) {
        // A09A40: u64 sum, payload; return 0 unless A347D8(payload, csize - 8) == sum. csize < 14 cannot hold a zlib
        // stream after the header (and < 8 underflows in the game): leave those to the game.
        if (csize < 8 + 6) {
            pre = false;
        } else {
            uint64_t sum;
            memcpy(&sum, src, 8);
            pay = (const uint8_t*)src + 8;
            plen = csize - 8;
            pre = reinterpret_cast<SumFn>(g_base + Grva(kSumC.rva))(pay, plen) == sum;
        }
    }
}

// Repl tail: libdeflate refused or the precheck failed: log (first 3, #100, #10000) and run the game's own inflate
template <int W>
static __forceinline uint64_t ReplFallback(Tls* t, bool pre, void* dst, uint32_t cap, uint64_t* outLen, const void* src,
                                           uint32_t csize) {
    const uint64_t k = g_fallbacks.fetch_add(1);
    if (k < 3 || k == 100 || k == 10000)
        g_log("Inflate: fallback #%llu to the game's zlib (wrapper %X, csize %u, cap %u, %s %d)", (unsigned long long)k + 1,
              kWrapRva[W], csize, cap, pre ? "libdeflate result" : "precheck", t ? t->lastResult : -1);
    return Game(W)(dst, cap, outLen, src, csize);
}

// W: 0 = 420654, 2 = A09A40. Same arguments in, same result out as the game's wrapper.
template <int W>
uint64_t Repl(void* dst, uint32_t cap, uint64_t* outLen, const void* src, uint32_t csize) {
    const void* pay = src;
    uint32_t plen = csize;
    bool pre = true;  // the wrapper would reach inflate with (pay, plen)
    ReplPre<W>(src, csize, pay, plen, pre);
    Tls* t = pre ? GetTls() : nullptr;
    if (g_mode == 2 && g_verifyTaken.load(std::memory_order_relaxed) < kVerifyChunks &&
        g_verifyTaken.fetch_add(1) < kVerifyChunks) {
        // libdeflate first into scratch (never overlaps), then the game's into dst: dst gets the game's result
        size_t n = 0;
        const uint64_t q0 = Qpc();
        const int ld = t ? DecodeTo(t, t->scratch, cap < kChunk ? cap : kChunk, &n, pay, plen) : 0;
        const uint64_t q1 = Qpc();
        const uint64_t r = Game(W)(dst, cap, outLen, src, csize);
        g_vLdTicks.fetch_add(q1 - q0, std::memory_order_relaxed);
        g_vGameTicks.fetch_add(Qpc() - q1, std::memory_order_relaxed);
        const bool gameOk = (r & 0xFF) != 0;
        if (gameOk && ld) {
            if (*outLen == n && memcmp(dst, t->scratch, n) == 0) {
                g_vSame.fetch_add(1);
            } else if (g_vMismatch.fetch_add(1) < 5) {
                g_log("Inflate verify: MISMATCH wrapper %X csize %u: game %llu bytes, libdeflate %zu", kWrapRva[W], csize,
                      (unsigned long long)*outLen, n);
            }
        } else if (gameOk) {
            g_vLdRefused.fetch_add(1);
        } else if (ld) {
            if (g_vMismatch.fetch_add(1) < 5)
                g_log("Inflate verify: MISMATCH wrapper %X csize %u: game failed, libdeflate %zu bytes", kWrapRva[W], csize, n);
        } else {
            g_vBothFail.fetch_add(1);
        }
        VerifyEnd();
        return r;
    }
    if (t) {
        const uint64_t q0 = Qpc();
        if (DecodeT(t, dst, cap, outLen, pay, plen)) {
            const uint64_t q1 = Qpc();
            g_stChunks.fetch_add(1, std::memory_order_relaxed);
            g_stBytes.fetch_add(*outLen, std::memory_order_relaxed);
            g_stTicks.fetch_add(q1 - q0, std::memory_order_relaxed);
            StatsMaybeLog(q1);
            return 1;
        }
    }
    return ReplFallback<W>(t, pre, dst, cap, outLen, src, csize);
}

// The one result line (text unchanged from when loadstats.cpp patched these sites and called this).
void NoteSites(int patched, int wanted, const char* bad) {
    if (patched > 0)
        g_log("Inflate: ON (libdeflate) %d sites%s (of %d; 324D064 stays the game's)%s%s", patched,
              g_mode == 2 ? ", verify mode: first 2000 chunks compared" : "", wanted, bad && *bad ? " - not patched:" : "",
              bad ? bad : "");
    else
        g_log("Inflate: OFF - no call site could be patched (of %d)%s%s", wanted, bad && *bad ? ":" : "", bad ? bad : "");
}

InflFn ReplFor(int w) {
    if (!g_mode || w < 0 || w > 2 || !g_repl[w]) return nullptr;
    return w == 0 ? &Repl<0> : w == 2 ? &Repl<2> : nullptr;
}

// One E8 -> jmp thunk per call site of a replaced wrapper; the thunk goes to the replacement, or to LoadStats' timing hook
// for that wrapper when it is on (timer). Result codes per site as loadstats' InstallSite gave them (a missing page = 2).
void InstallSites(const void* (*timer)(int, InflFn)) {
    const auto* dos = (const IMAGE_DOS_HEADER*)g_base;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(g_base + dos->e_lfanew);
    hookpatch::Alloc(g_page, g_base, g_base + nt->OptionalHeader.SizeOfImage);
    int ok = 0, want = 0;
    char bad[160] = {0};
    size_t bl = 0;
    for (int i = 0; i < kNSites; ++i) {
        const Site& s = kSites[i];
        const InflFn fn = ReplFor(s.w);
        if (!fn) continue;
        ++want;
        const uint32_t srva = Grva(s.rva), wrva = Grva(kWrapRva[s.w]);
        uint8_t* p = (uint8_t*)(g_base + srva);
        int r = 2;
        if (!srva || !wrva || (g_page.base && !hookpatch::IsCallTo(p, g_base + wrva))) r = 1;
        else if (g_page.base) r = hookpatch::CallSite(p, hookpatch::JmpThunk(g_page, nullptr, 0, timer ? timer(s.w, fn) : (const void*)fn), 5);
        g_siteRes[i] = r;
        if (r == 0) { ++ok; continue; }
        if (!timer && bl < sizeof(bad) - 16) bl += (size_t)snprintf(bad + bl, sizeof(bad) - bl, " %X%s", s.rva, r == 1 ? "(bytes)" : "(atomic)");
        if (!timer && r == 1) {  // #163749: this wrapper call site stays stock (with LoadStats on, its Start reports the site)
            char f[48];
            snprintf(f, sizeof f, "Inflate site %X", s.rva);
            PSkip_Off("Streaming", f, "Inflate");
        }
    }
    // with LoadStats on, a failed site is also named in the LoadStats line (it counts these sites)
    NoteSites(ok, want, timer ? (ok == want ? "" : " (see the LoadStats line)") : bad);
}

}  // namespace

int Decode(void* dst, uint32_t cap, uint64_t* outLen, const void* src, uint32_t csize) {
    Tls* t = GetTls();
    return t ? DecodeT(t, dst, cap, outLen, src, csize) : 0;
}

bool Start(const ioctx::Ctx& ctx, const void* (*timer)(int w, InflFn inner)) {
    g_log = ctx.log;
    g_base = ctx.base;
    g_mode = (int)stini::PatchIniInt(L"Inflate", 1, ctx.iniPath);
    if (g_mode != 1 && g_mode != 2) g_mode = 0;
    if (!g_mode || !g_log || !g_base) return false;
    {
        LARGE_INTEGER f;
        g_qpcSec = QueryPerformanceFrequency(&f) && f.QuadPart > 0 ? 1.0 / (double)f.QuadPart : 0.0;
        g_stLastQpc.store(Qpc());
    }
    // #load-opt: another build (3.00.01 when 3.00.02 is the known one, or the reverse) is no longer refused outright. Its
    // wrappers / call sites come from Grva (pattern), and nothing is patched unless every body checks byte by byte (v2.02 or
    // 3.00.01 FNV, or the DLC2 bytes with only the displacements free) and each call site is an E8 to its wrapper.
    const int ma = BodyMatch(kWrapA), mc = BodyMatch(kWrapC), ms = BodyMatch(kSumC);
    const bool a = ma != 0;
    const bool c = mc != 0 && ms != 0 && (mc == 1 || WrapCSumCallOk());
    if (!a && !c && !ctx.knownBuild) {
        g_log("Inflate: refused (other game build and the wrapper bytes differ from v2.02 / 3.00.01 / 3.00.02)");
        PSkip_UnknownBuild("Streaming", "Inflate", "Inflate");  // #169438
        g_mode = 0;
        return false;
    }
    g_repl[0] = a;
    g_repl[2] = c;
    if (!a || !c) {
        g_log("Inflate: wrapper bytes differ, left to the game:%s%s", a ? "" : " 420654", c ? "" : " A09A40 (or checksum A347D8)");
        if (!a) PSkip_Off("Streaming", "Inflate wrapper 420654", "Inflate");  // #163749
        if (!c) PSkip_Off("Streaming", "Inflate wrapper A09A40", "Inflate");  // #163749
    }
    if (!a && !c) {
        g_mode = 0;
        return false;
    }
    if (ma == 2 || mc == 2)
        g_log("Inflate: %s game build - wrappers at +%X / +%X found by pattern, bodies checked byte by byte (displacements free)",
              ctx.knownBuild ? "known" : "other", Grva(kWrapA.rva), Grva(kWrapC.rva));
    InstallSites(timer);
    return true;
}

int Mode() { return g_mode; }

InflFn Replacement(int w) { return ReplFor(w); }

int SiteResult(uint32_t rva) {
    for (int i = 0; i < kNSites; ++i)
        if (kSites[i].rva == rva) return g_siteRes[i];
    return -1;
}

}  // namespace zinfl
