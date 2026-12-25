// gadgetlistguard.cpp - GadgetListGuard ([General] GadgetListGuard = 1 by default). See gadgetlistguard.h.
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <emmintrin.h>
#include <intrin.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "../../common/n3logtag.h"  // N3L_AREA: these lines belong to the crash area
#include "../../shared/pattern_skip.h"
#include "gadgetlistguard.h"
#include "patcher.h"

namespace gadgetlistguard {
namespace {

enum Reg : uint8_t { kRax, kRcx, kRdx, kRbx, kRsp, kRbp, kRsi, kRdi, kR8, kR9, kR10 };  // the order in CONTEXT

struct Read {
    uint8_t at;     // the reading instruction, offset into the loop's code; 0 = none
    uint8_t field;  // the field of the part it reads
};
struct Loop {
    const char* what;
    const char* code;
    Reg part;      // holds the part
    Read read[2];
    uint8_t next;  // the loop's own step to the next entry
};
// 3.00.02 addresses in the comments. The same name twice = the same loop as another build of the game has it.
constexpr Loop kLoops[] = {
    // +4D421, the position update (the crash)
    {"position update", "48 8B 7B 08 45 84 FF 74 06 80 7F 09 00 74 0A 80 7F 03 00 0F 85 ?? ?? ?? ?? 48 83 C3 10 EB D0", kRdi, {{9, 9}, {15, 3}}, 25},
    {"position update", "48 8B 73 08 41 BA 01 00 00 00 41 3B FA 75 06 44 38 66 09 74 06 44 38 66 03 75 ?? F3 44 0F 10 64 24 ?? 48 83 C3 10 EB C7", kRsi, {{15, 9}, {21, 3}}, 27},
    // +4F5F02 and +A90BDE, all parts on or off
    {"switch", "48 8B 53 08 80 7A 04 00 75 21 44 8A C6 48 8B CF E8 ?? ?? ?? ?? 48 83 C3 10 EB D4", kRdx, {{4, 4}}, 21},
    {"switch 2", "48 8B 53 08 44 8A C6 80 7A 04 00 75 0E 48 8B CF E8 ?? ?? ?? ?? 48 83 C3 10 EB C4", kRdx, {{7, 4}}, 21},
    // +4ABEF1, a range of parts gets ready; +4ABF30 is what it and the next loop call for one part
    {"get ready", "48 8B 53 08 80 7A 04 00 75 08 48 8B CE E8 ?? ?? ?? ?? FF C7 48 83 C3 10 3B FD 7C D3", kRdx, {{4, 4}}, 18},
    {"get ready", "48 8B 53 08 80 7A 04 00 75 14 80 7A 02 00 75 0E 80 7A 01 00 C6 42 02 01 75 23 C6 47 28 02 FF C6 48 83 C3 10 3B F5 7C C7", kRdx, {{4, 4}}, 30},
    {"get one part ready", "40 53 48 83 EC 20 33 C0 48 8B D9 38 42 02 75 0D C6 42 02 01 38 42 01 75 0A C6 43 28 02 48 83 C4 20 5B C3", kRdx, {{11, 2}}, 29},
    // +4ABDC0, all parts get ready
    {"all get ready", "48 8B 73 08 48 8B CF 48 8B D6 E8 ?? ?? ?? ?? 80 7E 0A 00 75 0B 80 7E 02 00 74 05 80 3E 02 75 10 80 7F 29 00 0F 84 ?? ?? ?? ?? 48 83 C3 10 EB AB",
     kRsi, {{15, 10}}, 42},
    // +6271CA and +A18DFF, parts that are not on yet
    {"switch on", "48 8B 53 08 80 7A 02 00 74 16 80 3A 01 74 11 80 7A 01 00 C6 02 01 74 08 48 8B CE E8 ?? ?? ?? ?? 48 83 C3 10 EB C9", kRdx, {{4, 2}}, 32},
    {"switch on 2", "48 8B 53 08 80 7A 02 00 74 16 80 3A 01 74 11 80 7A 01 00 C6 02 01 74 08 48 8B CF E8 ?? ?? ?? ?? 48 83 C3 10 EB C9", kRdx, {{4, 2}}, 32},
    // +4C8EB0; its step is 137 bytes on, after the only other use of the part
    {"link", "4C 8B 53 08 41 80 7A 08 00 74 7E 48 8B 4F 08 E8 ?? ?? ?? ?? 48 85 C0 74 68", kR10, {{4, 8}}, 137},
    // +24CF62B and +24CF6C3, parts of one kind on or off
    {"switch a kind", "48 8B 73 08 80 7E 05 00 74 25 8A 46 04 40 84 ED 74 23 84 C0 74 2E 48 8B D6 48 8B CF E8 ?? ?? ?? ?? 41 B0 01 48 8B D6 48 8B CF E8 ?? ?? ?? ?? 48 83 C3 10 EB BA",
     kRsi, {{4, 5}}, 47},
    {"switch a group", "48 8B 7B 08 80 7F 05 00 74 39 48 8B 47 20 48 85 C0 74 30 80 38 00 75 2B 44 39 70 10 75 25 8A 47 04 40 84 ED 74 23 84 C0 74 2E 48 8B D7 48 8B CE E8 ?? ?? ?? ?? "
                       "41 B0 01 48 8B D7 48 8B CE E8 ?? ?? ?? ?? 48 83 C3 10 EB A6", kRdi, {{4, 5}}, 67},
    // +24D0AB9, +24D0D96, +24D4F6A
    {"add a range", "48 8B 53 08 80 7A 01 00 74 08 48 8B CE E8 ?? ?? ?? ?? 48 83 C3 10 FF C7 3B FD 7C D3", kRdx, {{4, 1}}, 18},
    {"add all", "48 8B 53 08 80 7A 04 00 75 08 48 8B CF E8 ?? ?? ?? ?? 48 83 C3 10 EB D7", kRdx, {{4, 4}}, 18},
    {"question", "48 8B 43 08 80 78 01 00 74 1F 48 8B 48 18 4C 85 71 10 74 15 4C 8D 4D 27 4C 8D 45 07 48 8D 55 F7 E8 ?? ?? ?? ?? 84 C0 75 06 48 83 C3 10 EB C0", kRax,
     {{4, 1}}, 41},
};
constexpr int kLoopCount = static_cast<int>(sizeof kLoops / sizeof kLoops[0]);
constexpr int FindName(const char* name) {
    for (int i = 0; i < kLoopCount; ++i) {
        const char *a = kLoops[i].what, *b = name;
        while (*a && *a == *b) ++a, ++b;
        if (*a == *b) return i;
    }
    return -1;
}
constexpr int kOnePart = FindName("get one part ready");  // a function of its own: rbx is not the entry there
static_assert(kOnePart >= 0);
uintptr_t g_code[kLoopCount];  // where each loop's code is, 0 = not found

void (*g_log)(const char*, ...) = nullptr;
void (*g_onSkip)(long, const char*) = nullptr;
uintptr_t g_base = 0;
PVOID g_veh = nullptr;
HANDLE g_wake = nullptr;
volatile LONG g_skipped = 0, g_again = 0, g_lastAgain = 0, g_lastLoop = 0, g_lastRva = 0;
volatile LONG64 g_lastPart = 0;

bool Get(uint64_t a, void* out, size_t n) {
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(a), out, n, &got) && got == n;
}

// What the first faults of a session looked like, to tell a list that another thread changes from memory that reads wrong.
struct ListHead {
    uint64_t owner, array, count, room, state;  // the list object from +8 on
};
struct Entry {
    uint64_t key, part;
};
struct Proof {
    volatile LONG ready;
    int loop;
    DWORD tid, cpu;
    int64_t qpc;
    uint64_t entry, wrong, again, flushed, list;  // the part: in the register, read again, read once more past the processor's cache
    ListHead head;
    Entry near3[3];  // the entry before, this one, the one after
    bool haveAgain, haveFlushed, have3[3];
};
constexpr LONG kProofs = 10;
Proof g_proof[kProofs];
volatile LONG g_proofs = 0;

// The list object is still in a register: the one whose array holds the entry.
uint64_t FindList(const CONTEXT* c, uint64_t entry, ListHead* h) {
    for (int i = 0; i < 16; ++i) {
        const uint64_t a = (&c->Rax)[i];
        if (i == kRsp || a < 0x10000 || (a & 7) || !Get(a + 8, h, sizeof *h)) continue;
        if (h->array && h->count <= h->room && h->room < 1u << 20 && entry >= h->array && entry <= h->array + 16 * h->count && !((entry - h->array) & 15)) return a;
    }
    *h = {};
    return 0;
}

// Drops the entry's cache line (what was written goes to memory first), so the next read comes from memory.
bool Flush(uint64_t a) {
    __try {
        _mm_clflush(reinterpret_cast<const void*>(a));
        _mm_mfence();
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The loops keep the entry in rbx. True = its part is another one by now, and one that can be read.
bool ReadAgain(const CONTEXT* c, int loop, uint64_t part, uint64_t* now) {
    const uint64_t entry = loop == kOnePart ? 0 : c->Rbx;
    uint8_t head[16];
    const bool have = entry && Get(entry + 8, now, 8);
    bool ok = have && *now != part && Get(*now, head, sizeof head);
    const LONG n = g_proofs < kProofs ? InterlockedIncrement(&g_proofs) - 1 : kProofs;
    if (n >= kProofs) return ok;
    Proof& p = g_proof[n];
    p.loop = loop, p.tid = GetCurrentThreadId(), p.cpu = GetCurrentProcessorNumber(), p.entry = entry, p.wrong = part;
    p.haveAgain = have, p.again = have ? *now : 0;
    if (have && !ok && Flush(entry + 8) && Get(entry + 8, &p.flushed, 8)) {
        p.haveFlushed = true;
        if (p.flushed != part && Get(p.flushed, head, sizeof head)) *now = p.flushed, ok = true;
    }
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    p.qpc = q.QuadPart;
    for (int i = 0; entry && i < 3; ++i) p.have3[i] = Get(entry - 16 + 16u * static_cast<unsigned>(i), &p.near3[i], sizeof(Entry));
    p.list = entry ? FindList(c, entry, &p.head) : 0;
    InterlockedExchange(&p.ready, 1);
    return ok;
}

bool Skip(CONTEXT* c, uint64_t faultAddr) {
    for (int i = 0; i < kLoopCount; ++i) {
        if (!g_code[i]) continue;
        const Loop& l = kLoops[i];
        for (const Read& r : l.read) {
            if (!r.at || c->Rip != g_code[i] + r.at) continue;
            const uint64_t part = (&c->Rax)[l.part];
            // an address that is no address at all is reported as -1
            const bool canonical = static_cast<int64_t>(part << 16) >> 16 == static_cast<int64_t>(part);
            if (faultAddr != part + r.field && (canonical || faultAddr != ~0ull)) return false;
            g_lastLoop = i;
            g_lastPart = static_cast<LONG64>(part);
            g_lastRva = static_cast<LONG>(c->Rip - g_base);
            uint64_t now = 0;
            const bool again = ReadAgain(c, i, part, &now);
            if (again)
                (&c->Rax)[l.part] = now;  // the same instruction runs again, now with the part
            else
                c->Rip = g_code[i] + l.next;
            g_lastAgain = again;
            InterlockedIncrement(again ? &g_again : &g_skipped);
            SetEvent(g_wake);
            return true;
        }
    }
    return false;
}

LONG CALLBACK Veh(EXCEPTION_POINTERS* ep) {
    const EXCEPTION_RECORD* er = ep->ExceptionRecord;
    if (er->ExceptionCode != EXCEPTION_ACCESS_VIOLATION || er->NumberParameters < 2 || er->ExceptionInformation[0] != 0) return EXCEPTION_CONTINUE_SEARCH;
    const DWORD err = GetLastError();
    const bool ok = Skip(ep->ContextRecord, er->ExceptionInformation[1]);
    SetLastError(err);
    return ok ? EXCEPTION_CONTINUE_EXECUTION : EXCEPTION_CONTINUE_SEARCH;
}

void ThreadName(DWORD tid, char* out, size_t n) {
    using GetDescFn = HRESULT(WINAPI*)(HANDLE, PWSTR*);
    static const auto get = reinterpret_cast<GetDescFn>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetThreadDescription")));
    snprintf(out, n, "no name");
    const HANDLE t = get ? OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, tid) : nullptr;
    if (!t) return;
    PWSTR w = nullptr;
    if (SUCCEEDED(get(t, &w)) && w) {
        if (*w) snprintf(out, n, "%.60ls", w);
        LocalFree(w);
    }
    CloseHandle(t);
}

void SayProof(int n, const Proof& p) {
    const auto ull = [](uint64_t v) { return static_cast<unsigned long long>(v); };
    Entry late{};
    ListHead head{};
    const bool haveLate = p.entry && Get(p.entry, &late, sizeof late), haveHead = p.list && Get(p.list + 8, &head, sizeof head);
    LARGE_INTEGER q, f;
    QueryPerformanceCounter(&q);
    QueryPerformanceFrequency(&f);
    char who[80], part[4][24], side[2][48], list[240];
    ThreadName(p.tid, who, sizeof who);
    const auto put = [&](char* to, size_t size, bool have, uint64_t v) { have ? snprintf(to, size, "%llX", ull(v)) : snprintf(to, size, "-"); };
    put(part[0], sizeof part[0], p.haveAgain, p.again);
    put(part[1], sizeof part[1], p.haveFlushed, p.flushed);
    put(part[2], sizeof part[2], haveLate, late.part);
    put(part[3], sizeof part[3], p.have3[1], p.near3[1].key);
    const uint64_t at = p.list ? (p.entry - p.head.array) / 16 : 0;
    const bool in[2] = {p.list && at > 0 && p.have3[0], p.list && at + 1 < p.head.count && p.have3[2]};
    for (int i = 0; i < 2; ++i) in[i] ? snprintf(side[i], sizeof side[i], "%llX/%llX", ull(p.near3[2 * i].key), ull(p.near3[2 * i].part)) : snprintf(side[i], sizeof side[i], "none");
    if (p.list)
        snprintf(list, sizeof list, "entry %llu of %llu (room %llu) in list %llX of owner %llX, state %X, which %s", ull(at), ull(p.head.count), ull(p.head.room), ull(p.list),
                 ull(p.head.owner), static_cast<unsigned>(p.head.state & 0xFFFF), !haveHead ? "is gone since" : memcmp(&head, &p.head, sizeof head) ? "has changed since" : "is the same since");
    else
        snprintf(list, sizeof list, "list not found");
    g_log(N3L_AREA("crash") "GADGETLISTGUARD: proof %d, +%X on '%s' (%lu, cpu %lu), entry at %llX, key %s: part %llX, read again %s, past the cache %s, %lld us later %s; "
          "before it %s, after it %s; %s",
          n, static_cast<unsigned>(g_code[p.loop] - g_base), who, p.tid, p.cpu, ull(p.entry), part[3], ull(p.wrong), part[0], part[1],
          (q.QuadPart - p.qpc) * 1000000 / f.QuadPart, part[2], side[0], side[1], list);
}

DWORD WINAPI Watch(void*) {
    LONG said = 0;
    int proofs = 0;
    for (;;) {
        WaitForSingleObject(g_wake, INFINITE);
        for (; proofs < kProofs && g_proof[proofs].ready; ++proofs) SayProof(proofs + 1, g_proof[proofs]);
        const LONG n = g_skipped + g_again;
        // a list that stays broken is skipped every frame: the first ten, then each time the count has doubled
        if (n == said || (n > 10 && n < said * 2)) continue;
        said = n;
        const char* const what = kLoops[g_lastLoop].what;
        const unsigned rva = static_cast<unsigned>(g_lastRva);
        g_log(N3L_AREA("crash") "GADGETLISTGUARD: +%X (%s) a part of a stage object was at %llX, where nothing can be read; %s (so far %ld passed over, %ld right when read again), the game goes on",
              rva, what, static_cast<unsigned long long>(g_lastPart), g_lastAgain ? "read again it was right" : "passed over", static_cast<long>(g_skipped),
              static_cast<long>(g_again));
        if (g_onSkip) {
            char last[80];
            snprintf(last, sizeof last, "+%X %s", rva, what);
            g_onSkip(n, last);
        }
    }
}

// Every loop starts with one of two sets of bytes, so one pass over the code finds them all.
void FindLoops(uintptr_t base, int* hits) {
    patcher::Pattern p[kLoopCount];
    for (int i = 0; i < kLoopCount; ++i) patcher::ParsePattern(kLoops[i].code, p[i]);
    const auto same = [](const uint8_t* at, int v) { return _mm_cmpeq_epi8(_mm_loadu_si128(reinterpret_cast<const __m128i*>(at)), _mm_set1_epi8(static_cast<char>(v))); };
    for (const auto& r : patcher::ExecRanges(reinterpret_cast<uint8_t*>(base)))
        for (size_t o = 0; o + 19 <= r.n; o += 16) {
            const uint8_t* const at = r.p + o;
            // mov r64, [r+8] (?? 8B ?? 08) or push rbx ; sub rsp (40 53 48 83)
            unsigned m = static_cast<unsigned>(_mm_movemask_epi8(_mm_or_si128(_mm_and_si128(same(at + 1, 0x8B), same(at + 3, 0x08)), _mm_and_si128(same(at + 1, 0x53), same(at + 3, 0x83)))));
            for (unsigned long bit; _BitScanForward(&bit, m); m &= m - 1) {
                const uint8_t* const a = at + bit;
                for (int i = 0; i < kLoopCount; ++i) {
                    const size_t n = p[i].bytes.size();
                    if (o + bit + n > r.n) continue;
                    size_t k = 0;
                    while (k < n && (p[i].wild[k] || a[k] == p[i].bytes[k])) ++k;
                    if (k == n && !hits[i]++) g_code[i] = reinterpret_cast<uintptr_t>(a);
                }
            }
        }
    for (int i = 0; i < kLoopCount; ++i)
        if (hits[i] != 1) g_code[i] = 0;
}

}  // namespace

bool Installed() { return g_veh != nullptr; }
long Skipped() { return g_skipped; }
long ReadAgainOk() { return g_again; }

void Start(const StartInfo& info) {
    g_log = info.log;
    if (!g_log || !info.base || !info.iniPath || g_veh) return;
    const int want = static_cast<int>(GetPrivateProfileIntW(L"General", L"GadgetListGuard", 1, info.iniPath));
    if (want == 0) {
        g_log(N3L_AREA("crash") "GADGETLISTGUARD: off ([General] GadgetListGuard = 0) - a missing part of a stage object closes the game");
        return;
    }
    g_base = info.base;
    g_onSkip = info.onSkip;
    int hits[kLoopCount] = {}, found = 0, loops = 0;
    FindLoops(info.base, hits);
    for (int i = 0, last; i < kLoopCount; i = last) {
        int here = 0, most = 0;
        for (last = i; last < kLoopCount && !strcmp(kLoops[last].what, kLoops[i].what); ++last) here += g_code[last] != 0, most = hits[last] > most ? hits[last] : most;
        ++loops, found += here != 0;
        if (!here) g_log(N3L_AREA("crash") "GADGETLISTGUARD: '%s' is not guarded (code pattern %s)", kLoops[i].what, most ? "not unique" : "not found");
    }
    if (!found) {
        g_log(N3L_AREA("crash") "GADGETLISTGUARD: off (none of its code patterns was found)");
        PSkip_Off("EngineFix", "missing stage object part guard", nullptr);
        return;
    }
    g_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    const HANDLE t = g_wake ? CreateThread(nullptr, 0, Watch, nullptr, 0, nullptr) : nullptr;
    if (t) {
        CloseHandle(t);
        g_veh = AddVectoredExceptionHandler(1, &Veh);
    }
    if (!g_veh) {
        g_log(N3L_AREA("crash") "GADGETLISTGUARD: not installed (Windows refused the event, thread or handler)");
        return;
    }
    g_log(N3L_AREA("crash") "GADGETLISTGUARD: installed in %d of %d loops - a part of a stage object that is not there is passed over instead of closing the game - "
          "[General] GadgetListGuard = %d", found, loops, want);
}

}  // namespace gadgetlistguard
