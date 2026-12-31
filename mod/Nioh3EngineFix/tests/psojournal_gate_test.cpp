// psojournal_gate_test.cpp - PJ / PL boot gate (../../perf/psojournal_gate_calc.h): the gate decision (including the
// 2026-12-18 RX 9070 / 3.00.02 case: ~52 built-in creates, then a multi-second quiet shader-group load, then ~17,300
// boot-list creates), the pattern / qword scanners, the journal migration plan, and the game's boot-list request on the
// decrypted 3.00.02 and 3.00.01 dumps: Execute found once by kExecPattern with the same scanner as the runtime, its done
// byte +98h, the PsoListLoad call with the list fields (+28h / +2Ch counts, +38h / +3Ch progress), and exactly one
// read-only vtable slot pointing at it. Unit checks always run; each dump check skips when its dump is not present.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

#include "../../perf/psojournal_gate_calc.h"

using namespace pj::gate;

static int g_fail = 0;
#define CHECK(c, ...)                         \
    do {                                      \
        if (!(c)) {                           \
            printf("FAIL %s: ", #c);          \
            printf(__VA_ARGS__);              \
            printf("\n");                     \
            ++g_fail;                         \
        }                                     \
    } while (0)

static void TestDecide() {
    const Cfg c;  // shipped: quiet 3000 ms, min 4000 creates, long quiet 60 s, title wait 30 s, list max 900 s
    In in;
    CHECK(Decide(in, c) == kNone, "no create yet");
    // the RX 9070 case without the signal: 52 built-ins, 3 s quiet (the serial shader-group load) -> the old gate fired here
    in.creates = 52;
    in.quietMs = 3100;
    CHECK(Decide(in, c) == kNone, "52 creates + 3.1 s quiet must not open the gate (old gate did)");
    in.quietMs = 59000;
    CHECK(Decide(in, c) == kNone, "59 s quiet after 52 creates: still waiting");
    in.quietMs = 60000;
    CHECK(Decide(in, c) == kLongQuiet, "60 s quiet: fallback long quiet");
    in.creates = 17352;
    in.quietMs = 2999;
    CHECK(Decide(in, c) == kNone, "list done, not quiet yet");
    in.quietMs = 3000;
    CHECK(Decide(in, c) == kQuietCount, "quiet after the list: fallback quiet + count");
    in.titleIdle = false;
    CHECK(Decide(in, c) == kNone, "a level load holds the fallback gate");
    in.quietMs = 120000;
    CHECK(Decide(in, c) == kNone, "a level load holds even the long-quiet gate");
    // with the signal: the list running never opens it, however quiet (its serial shader-group load)
    in = In{};
    in.listPhase = 1;
    in.creates = 52;
    in.quietMs = 8000;
    in.sinceListStartMs = 8000;
    CHECK(Decide(in, c) == kNone, "list running + quiet: no gate");
    in.creates = 20000;
    CHECK(Decide(in, c) == kNone, "list running, many creates, quiet: no gate");
    in.sinceListStartMs = 900000;
    in.quietMs = 2000;
    CHECK(Decide(in, c) == kNone, "past the list time limit but creating: no gate");
    in.quietMs = 3000;
    CHECK(Decide(in, c) == kListTimeout, "past the list time limit and quiet: timeout gate");
    // returned: opens at once (no quiet wait), held only by a level load, for at most titleWaitMs
    in = In{};
    in.listPhase = 2;
    in.creates = 17352;
    in.quietMs = 0;
    CHECK(Decide(in, c) == kListDone, "list returned: gate");
    in.titleIdle = false;
    in.sinceListEndMs = 29999;
    CHECK(Decide(in, c) == kNone, "returned, title not idle yet");
    in.sinceListEndMs = 30000;
    CHECK(Decide(in, c) == kListDoneTitleTimeout, "returned, title check timed out");
    for (int r = kNone; r <= kListTimeout; ++r) CHECK(ReasonName(r) && *ReasonName(r), "reason %d named", r);
    printf("PASS: gate decision (old early-gate case refused, list running holds, list return opens, fallbacks)\n");
}

static void TestScan() {
    const uint8_t b[] = {0x00, 0x48, 0x8B, 0x01, 0xB9, 0xC3, 0x48, 0x8B, 0xFF, 0xB9, 0xC3, 0x48, 0x8B};
    unsigned n = 0;
    CHECK(Find(b, sizeof b, "48 8B ?? B9 C3", 3, n) == b + 1 && n == 2, "two matches, first returned (n %u)", n);
    n = 0;
    CHECK(Find(b, 6, "48 8B ?? B9 C3", 3, n) == b + 1 && n == 1, "truncated: one (n %u)", n);
    n = 0;
    CHECK(!Find(b, sizeof b, "48 8B ?? B9 C4", 3, n) && n == 0, "no match");
    n = 0;
    CHECK(!Find(b, sizeof b, "48 8B ?? B9 C3", 2, n) && n == 0, "a wildcard anchor is refused");
    n = 0;
    CHECK(!Find(b + 11, 2, "48 8B ?? B9 C3", 3, n) && n == 0, "a match running past the end is not one");
    CHECK(PatByte(kExecPattern, kExecAnchor) == 0xB9 && PatByte(kExecPattern, kExecAnchor + 1) == 0xA4 &&
              PatByte(kExecPattern, kExecAnchor + 2) == 0x17,
          "anchor = mov ecx, 17A4h");
    // the pattern wildcards only displacements: every ?? run is 4 bytes (rel32 / disp32)
    const size_t len = PatLen(kExecPattern);
    for (size_t i = 0; i < len;) {
        if (PatByte(kExecPattern, i) >= 0) { ++i; continue; }
        size_t j = i;
        while (j < len && PatByte(kExecPattern, j) < 0) ++j;
        CHECK(j - i == 4, "wildcard run of %zu bytes at %zu (want 4: a displacement)", j - i, i);
        i = j;
    }
    alignas(8) uint64_t q[6] = {1, 0x140001000ull, 3, 0x140001000ull, 5, 6};
    n = 0;
    CHECK(FindQword(reinterpret_cast<const uint8_t*>(q), sizeof q, 0x140001000ull, n) == reinterpret_cast<const uint8_t*>(q + 1) && n == 2,
          "qword: two");
    n = 0;
    CHECK(FindQword(reinterpret_cast<const uint8_t*>(q), sizeof q, 5, n) == reinterpret_cast<const uint8_t*>(q + 4) && n == 1, "qword: one");
    alignas(8) uint8_t u[24] = {};
    const uint64_t v = 0x140002000ull;
    memcpy(u + 4, &v, 8);  // straddles two slots: not a vtable entry
    n = 0;
    CHECK(!FindQword(u, sizeof u, v, n) && n == 0, "qword: only 8-aligned slots");
    printf("PASS: pattern / qword scanners (wildcards, duplicates, truncation, alignment)\n");
}

static std::vector<uint8_t> Rec(int nSh, const K* sh) {
    std::vector<uint8_t> r(32 + 16 + nSh * 24, 0);
    r[0] = 1;
    r[1] = 1;
    r[2] = (uint8_t)nSh;
    const uint32_t flen = 16;
    memcpy(&r[4], &flen, 4);
    for (int i = 0; i < nSh; ++i) {
        memcpy(&r[48 + i * 24 + 8], &sh[i].a, 8);
        memcpy(&r[48 + i * 24 + 16], &sh[i].b, 8);
    }
    return r;
}

static void TestMigrationPlan() {
    const K vs{1, 11}, ps{2, 22}, cs{3, 33}, orphan{4, 44};
    std::vector<K> got;
    const K two[2] = {vs, ps};
    std::vector<uint8_t> r = Rec(2, two);
    CHECK(RecordShaders(r.data(), r.size(), got) && got.size() == 2 && got[0] == vs && got[1] == ps, "record shader keys");
    CHECK(!RecordShaders(r.data(), r.size() - 1, got), "cut record refused");
    r[1] = 2;
    CHECK(!RecordShaders(r.data(), r.size(), got), "other record version refused");
    // file: RSIG, SHDR vs/ps/cs/orphan, PSO A (vs+ps, boot), B (cs, boot), C (vs+ps, runtime)
    std::vector<Chunk> c(8);
    c[0].tag = kTagRootSig;
    c[1].tag = kTagShader, c[1].key = vs;
    c[2].tag = kTagShader, c[2].key = ps;
    c[3].tag = kTagShader, c[3].key = cs;
    c[4].tag = kTagShader, c[4].key = orphan;
    c[5].tag = kTagPso, c[5].key = {9, 1}, c[5].drop = true, c[5].sh = {vs, ps};
    c[6].tag = kTagPso, c[6].key = {9, 2}, c[6].drop = true, c[6].sh = {cs};
    c[7].tag = kTagPso, c[7].key = {9, 3}, c[7].sh = {vs, ps};
    c[0].drop = true;  // a stray input flag on a root signature is cleared: root signatures are kept
    CHECK(PlanCompact(c) == 2, "two boot-list records dropped");
    CHECK(!c[0].drop && !c[1].drop && !c[2].drop && c[3].drop && c[4].drop && c[5].drop && c[6].drop && !c[7].drop,
          "keep rs + vs/ps (used by C); drop cs (only B) and the orphan; drop A/B");
    for (Chunk& x : c) x.drop = false;
    CHECK(PlanCompact(c) == 0 && !c[3].drop && c[4].drop, "nothing to drop: only the unused orphan shader goes");
    printf("PASS: journal migration plan (boot-list records + shaders only they used; root signatures kept)\n");
}

// ---- the dumps -----------------------------------------------------------------------------------------------------------
struct Image {
    std::vector<uint8_t> m;  // mapped by section (RVA = index)
    uint64_t base = 0;
    struct Sec {
        uint32_t va, size, ch;
    };
    std::vector<Sec> sec;
    bool Load(const char* path) {
        std::ifstream f(path, std::ios::binary);
        if (!f) return false;
        std::vector<uint8_t> raw((std::istreambuf_iterator<char>(f)), {});
        if (raw.size() < 0x400) return false;
        auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(raw.data());
        auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(raw.data() + dos->e_lfanew);
        base = nt->OptionalHeader.ImageBase;
        m.assign(nt->OptionalHeader.SizeOfImage, 0);
        memcpy(m.data(), raw.data(), std::min<size_t>(nt->OptionalHeader.SizeOfHeaders, raw.size()));
        const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
        for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
            const size_t n = std::min<size_t>(s[i].SizeOfRawData, s[i].Misc.VirtualSize);
            if (s[i].PointerToRawData + n <= raw.size() && s[i].VirtualAddress + n <= m.size())
                memcpy(m.data() + s[i].VirtualAddress, raw.data() + s[i].PointerToRawData, n);
            sec.push_back({s[i].VirtualAddress, s[i].Misc.VirtualSize, s[i].Characteristics});
        }
        return true;
    }
};

struct Dump {
    const char* path;
    const char* name;
    uint32_t exec, slot, listLoad;  // RVAs found by hand (IDA-style walk in D:\uo-scratch\psogate, 2026-12-18)
};

static void TestDump(const Dump& d) {
    Image im;
    if (!im.Load(d.path)) {
        printf("skip %s (dump not present)\n", d.name);
        return;
    }
    // Execute: the runtime's scan (executable sections), exactly one
    unsigned n = 0;
    const uint8_t* hit = nullptr;
    for (const auto& s : im.sec) {
        if (!(s.ch & IMAGE_SCN_MEM_EXECUTE)) continue;
        const uint8_t* h = Find(im.m.data() + s.va, s.size, kExecPattern, kExecAnchor, n);
        if (h && !hit) hit = h;
    }
    CHECK(n == 1 && hit, "%s: Execute pattern matches %u times (want 1)", d.name, n);
    if (n != 1 || !hit) return;
    const uint32_t exec = (uint32_t)(hit - im.m.data());
    CHECK(exec == d.exec, "%s: Execute at %X (want %X)", d.name, exec, d.exec);
    CHECK(!memcmp(hit + kExecDoneSet, "\xC6\x85\x98\x00\x00\x00\x01", 7), "%s: mov byte [rbp+98h], 1 at +%zX", d.name, kExecDoneSet);
    CHECK(!memcmp(hit + 0x10, "\x48\x8B\xE9", 3), "%s: rbp = request (mov rbp, rcx)", d.name);
    // PsoListLoad(list = request + 58h): "lea rcx, [rbp+58h]; call rel32" within the body
    const uint8_t* call = nullptr;
    for (size_t i = 0; i < 0x200 && !call; ++i)
        if (!memcmp(hit + i, "\x48\x8D\x4D\x58\xE8", 5)) call = hit + i + 4;
    CHECK(call != nullptr, "%s: lea rcx, [rbp+%zXh]; call PsoListLoad", d.name, kReqList);
    if (call) {
        int32_t rel;
        memcpy(&rel, call + 1, 4);
        const uint32_t ll = (uint32_t)(call + 5 - im.m.data()) + rel;
        CHECK(ll == d.listLoad, "%s: PsoListLoad at %X (want %X)", d.name, ll, d.listLoad);
        // the list fields the wrapper reads: xchg [rsi+28h] / +2Ch (counts), +38h / +3Ch (progress)
        const uint8_t* f = im.m.data() + ll;
        const uint8_t want[4] = {(uint8_t)kListGfx, (uint8_t)kListCs, (uint8_t)kListGfxDone, (uint8_t)kListCsDone};
        for (uint8_t o : want) {
            bool seen = false;
            for (size_t i = 0; i + 3 <= 0x800 && !seen; ++i) seen = f[i] == 0x87 && f[i + 1] == 0x46 && f[i + 2] == o;
            CHECK(seen, "%s: xchg dword [rsi+%02Xh] in PsoListLoad", d.name, o);
        }
    }
    // the vtable slot: the only qword in read-only data that points at Execute
    n = 0;
    const uint8_t* slot = nullptr;
    for (const auto& s : im.sec) {
        if (s.ch & (IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_WRITE)) continue;
        const uint8_t* h = FindQword(im.m.data() + s.va, s.size, im.base + exec, n);
        if (h && !slot) slot = h;
    }
    CHECK(n == 1 && slot, "%s: Execute vtable slot matches %u times (want 1)", d.name, n);
    if (slot) {
        CHECK((uint32_t)(slot - im.m.data()) == d.slot, "%s: slot at %X (want %X)", d.name, (uint32_t)(slot - im.m.data()), d.slot);
        uint64_t prev;
        memcpy(&prev, slot - 8, 8);
        bool inText = false;
        for (const auto& s : im.sec)
            if ((s.ch & IMAGE_SCN_MEM_EXECUTE) && prev >= im.base + s.va && prev < im.base + s.va + s.size) inText = true;
        CHECK(inText, "%s: slot 0 of the same vtable is code (%llX)", d.name, (unsigned long long)prev);
    }
    printf("%s: Execute %X, vtable slot %X, PsoListLoad %X - %s\n", d.name, exec, slot ? (uint32_t)(slot - im.m.data()) : 0,
           d.listLoad, g_fail ? "FAIL" : "ok");
}

int main() {
    TestDecide();
    TestScan();
    TestMigrationPlan();
    const Dump dumps[] = {
        {"D:/nioh3-re/exe-dlc3-30101/Nioh3.dump.exe", "3.01.01", 0x11B7B10, 0x3DD72D0, 0x37A410C},
        {"D:/nioh3-re/exe-dlc2-30002/Nioh3.dump.exe", "3.00.02", 0x11B5D70, 0x3DD22D0, 0x379FF70},
        {"D:/nioh3-re/exe-dlc2-day1/Nioh3.dump.exe", "3.00.01", 0x11B5690, 0x3DD1278, 0x379E9D8},
    };
    for (const Dump& d : dumps) TestDump(d);
    printf(g_fail ? "psojournal_gate_test: %d FAILED\n" : "PASS: psojournal_gate_test\n", g_fail);
    return g_fail ? 1 : 0;
}
