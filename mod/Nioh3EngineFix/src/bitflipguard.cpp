// bitflipguard.cpp - BitFlipGuard ([General] BitFlipGuard = 1 by default). See bitflipguard.h.
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "../../common/n3logtag.h"  // N3L_AREA: these lines belong to the crash area
#include "bitflipguard.h"

namespace bitflipguard {
namespace {

constexpr uint64_t kLowest = 0x10000, kEnd = 0x7FFFFFFF0000;  // user addresses
constexpr int kMaxDepth = 96;  // a red-black tree of 2^47 nodes is not deeper
constexpr int kMaxRanges = 8;
const char* const kRegName[16] = {"rax", "rcx", "rdx", "rbx", "rsp", "rbp", "rsi", "rdi", "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15"};

enum class Memory : uint8_t { Good, Bad, Unknown };  // what the link holds when it is read again

struct Node {  // the first 1Ah bytes of a std::map / std::set node
    uint64_t left, parent, right;
    uint8_t color, isnil;
};
constexpr size_t kNodeBytes = 0x1A;

struct Chain {  // a node and everything above it, the head last
    uint64_t at[kMaxDepth];
    int n = 0;
    uint64_t badLink = 0;  // the address of the link that still holds the wrong pointer
    bool Has(uint64_t a) const {
        for (int i = 0; i < n; ++i)
            if (at[i] == a) return true;
        return false;
    }
};

struct Record {
    uint64_t bad, good, link;
    uint32_t rva;
    uint8_t reg, bit;
    Memory memory;
    bool wrote;
    volatile LONG ready;
};

void (*g_log)(const char*, ...) = nullptr;
void (*g_onRepair)(long, const char*) = nullptr;
uintptr_t g_base = 0;
struct { uintptr_t lo, hi; } g_code[kMaxRanges];
int g_ranges = 0;
PVOID g_veh = nullptr;
HANDLE g_wake = nullptr;
Record g_rec[kMax];
volatile LONG g_count = 0, g_wrote = 0;
volatile LONG g_unproven = 0, g_unprovenRva = 0;

bool Read(uint64_t a, void* out, size_t n) {
    SIZE_T got = 0;
    return a >= kLowest && a < kEnd && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(a), out, n, &got) && got == n;
}

bool ReadNode(uint64_t a, Node* o) {
    uint8_t b[kNodeBytes];
    if ((a & 7) || !Read(a, b, sizeof b)) return false;
    memcpy(o, b, sizeof b);
    return o->color <= 1 && o->isnil <= 1;
}

// p's links to its child x. The link that should be `good` may still hold `bad`.
bool LinksTo(uint64_t p, const Node& n, uint64_t x, uint64_t bad, uint64_t good, uint64_t* badLink) {
    const uint64_t v[3] = {n.left, n.parent, n.right};
    const int from = n.isnil ? 1 : 0, to = n.isnil ? 2 : 3, step = 2;  // the head's child is the root, in its parent link
    for (int i = from; i < to; i += step)
        if (v[i] == x) return true;
    if (x != good) return false;
    for (int i = from; i < to; i += step) {
        if (v[i] != bad) continue;
        const uint64_t link = p + 8 * static_cast<uint64_t>(i);
        if (*badLink && *badLink != link) return false;
        *badLink = link;
        return true;
    }
    return false;
}

// From a node up to the head of its tree, every link checked in both directions.
bool Climb(uint64_t from, uint64_t bad, uint64_t good, Chain* c) {
    c->n = 0;
    c->badLink = 0;
    Node n;
    if (!ReadNode(from, &n)) return false;
    uint64_t x = from;
    c->at[c->n++] = x;
    if (n.isnil) {  // the head itself: an empty tree, or a root that points back
        uint64_t root = n.parent;
        if (root == x) return true;
        if (root == bad) root = good, c->badLink = x + 8;
        Node r;
        return root == x || (ReadNode(root, &r) && !r.isnil && (r.parent == x || (x == good && r.parent == bad)));
    }
    while (c->n < kMaxDepth) {
        uint64_t p = n.parent;
        if (p == bad) {
            if (c->badLink) return false;
            c->badLink = x + 8;
            p = good;
        }
        if (!ReadNode(p, &n) || !LinksTo(p, n, x, bad, good, &c->badLink)) return false;
        x = p;
        c->at[c->n++] = x;
        if (n.isnil) return true;
    }
    return false;
}

const DWORD64* Regs(const CONTEXT* c) { return &c->Rax; }  // Rax .. R15 in the order of their numbers
static_assert(offsetof(CONTEXT, R15) == offsetof(CONTEXT, Rax) + 15 * 8, "the registers lie in order");
constexpr int kRsp = 4;

// Is `good` in a tree that the faulting code is walking? *link = the link that still holds `bad`, 0 = none seen.
bool Proven(uint64_t good, uint64_t bad, const CONTEXT* c, uint64_t* link) {
    Chain up;
    if (!Climb(good, bad, good, &up)) return false;
    *link = up.badLink;
    bool related = false;
    const DWORD64* r = Regs(c);
    for (int i = 0; i < 16; ++i) {
        if (i == kRsp || r[i] == bad || (r[i] & 7) || r[i] < kLowest || r[i] >= kEnd) continue;
        if (up.Has(r[i])) {
            related = true;
            continue;
        }
        Chain down;
        if (!Climb(r[i], bad, good, &down) || !down.Has(good)) continue;
        related = true;
        if (!*link) *link = down.badLink;
    }
    return related;
}

// The link in the nodes that the walk can have come from: the head, the nodes in registers, and the two paths next to them that a search
// or a step to the neighbour takes (one side, then the other side all the way).
Memory FindLink(uint64_t good, uint64_t bad, const CONTEXT* c, uint64_t* link) {
    Node n;
    if (*link) return Memory::Bad;
    Chain up;
    if (!ReadNode(good, &n) || !Climb(good, bad, good, &up)) return Memory::Unknown;
    Memory m = n.isnil ? Memory::Unknown : Memory::Good;  // a node: Climb read the link from its parent. The head: many links lead to it
    uint64_t from[17];
    int k = 0;
    from[k++] = up.at[up.n - 1];
    const DWORD64* r = Regs(c);
    for (int i = 0; i < 16; ++i)
        if (i != kRsp && r[i] != bad) from[k++] = r[i];
    for (int i = 0; i < k; ++i) {
        Chain ch;
        if (!Climb(from[i], bad, good, &ch) || !ReadNode(from[i], &n)) continue;
        if (ch.at[ch.n - 1] != up.at[up.n - 1]) continue;  // another tree
        const uint64_t v[3] = {n.left, n.parent, n.right};
        for (int side = 0; side < 3; ++side) {
            uint64_t at = from[i] + 8 * static_cast<uint64_t>(side), x = v[side];
            for (int d = 0; d < kMaxDepth; ++d) {
                if (x == bad) {
                    *link = at;
                    return Memory::Bad;
                }
                if (x == good) m = Memory::Good;
                if (side == 1 || n.isnil) break;  // only down, and the head's links are not a path
                Node s;
                if (!ReadNode(x, &s) || s.isnil) break;
                at = x + (side == 0 ? 0x10 : 0);
                x = side == 0 ? s.right : s.left;
            }
        }
    }
    return m;
}

// The wrong value is still there at a second fault: the link gets the right one, unless somebody else changed it meanwhile.
bool WriteBack(uint64_t link, uint64_t bad, uint64_t good) {
    __try {
        return InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(link), static_cast<LONG64>(good), static_cast<LONG64>(bad)) ==
               static_cast<LONG64>(bad);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SeenBefore(uint64_t link, uint64_t bad, LONG before) {
    for (LONG i = 0; i < before; ++i)
        if (g_rec[i].ready && g_rec[i].link == link && g_rec[i].bad == bad) return true;
    return false;
}

LONG Take() {  // the next free record, -1 = the repairs are used up
    for (LONG n = g_count; n < kMax;) {
        const LONG was = InterlockedCompareExchange(&g_count, n + 1, n);
        if (was == n) return n;
        n = was;
    }
    return -1;
}

bool Repair(CONTEXT* c, uint64_t faultAddr) {
    const uintptr_t rip = static_cast<uintptr_t>(c->Rip);
    size_t room = 0;
    for (int i = 0; i < g_ranges; ++i)
        if (rip >= g_code[i].lo && rip < g_code[i].hi) room = g_code[i].hi - rip;
    uint8_t code[8];
    if (room > sizeof code) room = sizeof code;
    NilCheck k;
    if (!room || !Read(rip, code, room) || !Decode(code, room, &k)) return false;
    DWORD64* r = &c->Rax;
    if (k.reg >= 0 && static_cast<uint8_t>(r[k.reg] >> (k.high ? 8 : 0))) return false;  // compared with something else
    const uint64_t bad = r[k.base];
    // an address that is no address at all is reported as -1
    const bool canonical = static_cast<int64_t>(bad << 16) >> 16 == static_cast<int64_t>(bad);
    if (bad < kLowest || (faultAddr != bad + 0x19 && (canonical || faultAddr != ~0ull))) return false;

    uint64_t good = 0, link = 0;
    int found = 0, bit = 0;
    for (int b = 0; b < 64; ++b) {
        const uint64_t v = bad ^ (1ull << b);
        uint64_t l = 0;
        if (v < kLowest || v >= kEnd || (v & 7) || !Proven(v, bad, c, &l)) continue;
        good = v, link = l, bit = b;
        if (++found > 1) break;
    }
    const uint32_t rva = static_cast<uint32_t>(rip - g_base);
    const LONG idx = found == 1 ? Take() : -1;
    if (idx < 0) {
        g_unprovenRva = static_cast<LONG>(rva);
        InterlockedIncrement(&g_unproven);
        SetEvent(g_wake);
        return false;
    }
    Record& o = g_rec[idx];
    o.memory = FindLink(good, bad, c, &link);
    o.bad = bad, o.good = good, o.link = link, o.rva = rva, o.reg = k.base, o.bit = static_cast<uint8_t>(bit);
    o.wrote = o.memory == Memory::Bad && SeenBefore(link, bad, idx) && WriteBack(link, bad, good);
    if (o.wrote) InterlockedIncrement(&g_wrote);
    for (int i = 0; i < 16; ++i)
        if (i != kRsp && r[i] == bad) r[i] = good;
    InterlockedExchange(&o.ready, 1);
    SetEvent(g_wake);
    return true;
}

LONG CALLBACK Veh(EXCEPTION_POINTERS* ep) {
    const EXCEPTION_RECORD* er = ep->ExceptionRecord;
    if (er->ExceptionCode != EXCEPTION_ACCESS_VIOLATION || er->NumberParameters < 2 || er->ExceptionInformation[0] != 0)
        return EXCEPTION_CONTINUE_SEARCH;  // only reads
    if (reinterpret_cast<uintptr_t>(er->ExceptionAddress) != ep->ContextRecord->Rip) return EXCEPTION_CONTINUE_SEARCH;
    const DWORD err = GetLastError();
    const bool ok = Repair(ep->ContextRecord, er->ExceptionInformation[1]);
    SetLastError(err);
    return ok ? EXCEPTION_CONTINUE_EXECUTION : EXCEPTION_CONTINUE_SEARCH;
}

void Say(long n, const Record& o) {
    const char* const memory = o.wrote                       ? "the tree still held the wrong value at %llX, so it was corrected there too"
                               : o.memory == Memory::Bad     ? "the tree still holds the wrong value at %llX"
                               : o.memory == Memory::Good    ? "the tree in memory is right when read again"
                                                             : "the link it came from was not found";
    char where[128];
    snprintf(where, sizeof where, memory, static_cast<unsigned long long>(o.link));
    g_log(N3L_AREA("crash") "BITFLIPGUARD: +%X %s was %016llX, one bit (%u) away from the right node %016llX; %s - repair %ld of at most %ld, the game goes on%s",
          o.rva, kRegName[o.reg], static_cast<unsigned long long>(o.bad), o.bit, static_cast<unsigned long long>(o.good), where, n, kMax,
          n == kMax ? ". No more repairs this session" : "");
    if (!g_onRepair) return;
    char last[80];
    snprintf(last, sizeof last, "+%X %s bit %u, memory %s", o.rva, kRegName[o.reg], o.bit,
             o.wrote ? "corrected" : o.memory == Memory::Bad ? "wrong" : o.memory == Memory::Good ? "right on re-read" : "not found");
    g_onRepair(n, last);
}

DWORD WINAPI Watch(void*) {
    LONG said = 0, unproven = 0;
    for (;;) {
        WaitForSingleObject(g_wake, INFINITE);
        if (said > g_count) said = 0;  // ResetForTest
        while (said < g_count && said < kMax && g_rec[said].ready) {
            const Record o = g_rec[said++];
            Say(said, o);
        }
        const LONG u = g_unproven;
        if (u != unproven && u <= 8)
            g_log(N3L_AREA("crash") "BITFLIPGUARD: +%X looks like a tree walk that read a wrong address, but no single wrong bit could be proven (or the %ld repairs "
                  "are used up): left to the game", static_cast<unsigned>(g_unprovenRva), kMax);
        unproven = u;
    }
}

int CodeRanges(uintptr_t base) {
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
    int n = 0;
    for (int i = 0; i < nt->FileHeader.NumberOfSections && n < kMaxRanges; ++i) {
        if (!(s[i].Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        g_code[n].lo = base + s[i].VirtualAddress;
        g_code[n].hi = g_code[n].lo + s[i].Misc.VirtualSize;
        ++n;
    }
    return n;
}

}  // namespace

bool Decode(const uint8_t* p, size_t n, NilCheck* o) {
    size_t i = 0;
    uint8_t rex = 0;
    if (n && (p[0] & 0xF0) == 0x40) rex = p[i++];
    if (n < i + 3) return false;
    const uint8_t op = p[i++], modrm = p[i++], rm = modrm & 7, reg = (modrm >> 3) & 7;
    if ((op != 0x80 && op != 0x38 && op != 0x3A) || (modrm >> 6) != 1) return false;  // [base + disp8]
    if (rm == 4) {  // rsp / r12 need a SIB byte: only r12 without an index
        if (!(rex & 1) || (rex & 2) || n < i + 1 || (p[i++] & 0x3F) != 0x24) return false;
    }
    if (n < i + 1 || p[i++] != 0x19) return false;
    *o = NilCheck{};
    o->base = static_cast<uint8_t>(rm | (rex & 1) << 3);
    if (op == 0x80) {
        if (reg != 7 || n < i + 1 || p[i++] != 0) return false;  // cmp , 0
    } else {
        o->high = !rex && reg >= 4;
        o->reg = static_cast<int8_t>(o->high ? reg - 4 : reg | (rex & 4) << 1);
    }
    o->len = static_cast<uint8_t>(i);
    return true;
}

bool Installed() { return g_veh != nullptr; }
long Repairs() { return g_count; }
long WrittenBack() { return g_wrote; }

void ResetForTest() {
    g_count = g_wrote = g_unproven = 0;
    memset(g_rec, 0, sizeof g_rec);
}

void Start(const StartInfo& info) {
    g_log = info.log;
    if (!g_log || !info.base || !info.iniPath || g_veh) return;
    const int want = static_cast<int>(GetPrivateProfileIntW(L"General", L"BitFlipGuard", 1, info.iniPath));
    if (want == 0) {
        g_log(N3L_AREA("crash") "BITFLIPGUARD: off ([General] BitFlipGuard = 0) - one wrong bit in a tree pointer closes the game");
        return;
    }
    g_base = info.base;
    g_onRepair = info.onRepair;
    g_ranges = CodeRanges(info.base);
    g_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    const HANDLE t = g_ranges && g_wake ? CreateThread(nullptr, 0, Watch, nullptr, 0, nullptr) : nullptr;
    if (t) {
        CloseHandle(t);
        g_veh = AddVectoredExceptionHandler(1, &Veh);
    }
    if (!g_veh) {
        g_log(N3L_AREA("crash") "BITFLIPGUARD: not installed (%s)", !g_ranges ? "no code section" : "Windows refused the event, thread or handler");
        return;
    }
    g_log(N3L_AREA("crash") "BITFLIPGUARD: installed - a tree pointer with one wrong bit is repaired when the right one can be proven, at most %ld times - "
          "[General] BitFlipGuard = %d", kMax, want);
}

}  // namespace bitflipguard
