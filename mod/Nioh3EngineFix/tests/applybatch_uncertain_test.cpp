// applybatch_uncertain_test.cpp - which flag ApplyBatch's failure line reads (M3 behaviour change 7). Not a game test.
// run_applybatch_uncertain_test.py pastes dllmain.cpp's MWInstallDiag and ApplyBatch at the markers; the attempts are
// stubs: CensusAttempt fails with the publication uncertain or not, FrozenAttempt fails.
// Before the fix the line read g_mwInstallUncertain for every Census group: an uncertain RD publication printed
// "no writes retained" (unless MW had been uncertain before), and a clean RD failure after an uncertain MW printed
// "UNRESOLVED ...".
// And ApplyBatch takes the process-wide freeze guard before it unlocks a page or suspends anything (HoldGuard below).
// Also: two groups on one place (AW = 2's AWK and FWP): the second is refused with a log line and writes nothing; and two sites
// on one page: the page gets its own protection back (restored first to last it stayed writable).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../../shared/codepatch.h"

namespace gen { struct Site { const char* id; const uint8_t* orig; size_t len; }; }
namespace meshletwait { struct Site { uint8_t* address; const uint8_t* original; const uint8_t* replacement; size_t size; }; }
struct Item { const gen::Site* s = nullptr; uint8_t* addr = nullptr; bool found = false; std::vector<uint8_t> seen; std::vector<uint8_t> repl; };
enum class Writer { Frozen, Census };
using NextThreadFn = LONG(NTAPI*)(HANDLE, HANDLE, ACCESS_MASK, ULONG, ULONG, PHANDLE);

static uint8_t* g_base = nullptr;
static bool g_mwInstallUncertain = false;
static bool g_rdInstallUncertain = false;
static std::string g_last;
static int g_heldLines = 0;  // log lines written while ApplyBatch kept the guard
static DWORD WINAPI GuardFree(void*) { return static_cast<bool>(codepatch::FreezeGuard(0)); }
static void Log(const char* fmt, ...) {
    char b[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    g_last = b;
    HANDLE t = CreateThread(nullptr, 0, GuardFree, nullptr, 0, nullptr);  // another module: can it patch while this line is written?
    DWORD free = 0;
    WaitForSingleObject(t, INFINITE), GetExitCodeThread(t, &free), CloseHandle(t);
    if (!free) ++g_heldLines;
}
static bool BuildRepl(Item& it) { it.repl.assign(it.s->len, 0x90); return true; }

// MWINSTALLDIAG

static bool g_stubUncertain = false;
static volatile LONG g_attempts = 0;
static bool g_censusFits = true;  // every site was handed over with the bytes that are really there
static bool CensusAttempt(const codepatch::FreezeGuard& g, std::vector<Item*>&, std::vector<meshletwait::Site>& sites, NextThreadFn, DWORD, DWORD, MWInstallDiag&,
                          bool* uncertain, bool* stop) {
    if (g) InterlockedIncrement(&g_attempts);
    for (const meshletwait::Site& s : sites) g_censusFits = g_censusFits && memcmp(s.address, s.original, s.size) == 0;
    *uncertain = g_stubUncertain;
    if (g_stubUncertain) *stop = true;
    return false;
}
static bool g_stubWrites = false;
static bool FrozenAttempt(const codepatch::FreezeGuard& g, std::vector<Item*>& items, bool*) {
    if (g) InterlockedIncrement(&g_attempts);
    if (g_stubWrites) for (Item* it : items) memcpy(it->addr, it->repl.data(), it->repl.size());
    return g_stubWrites;
}
#define Sleep(ms) ((void)(ms))  // the stubs never succeed: skip the 200 retry pauses
// APPLYBATCH
#undef Sleep

static int g_fail = 0;
static void Case(const char* what, const char* group, Writer w, bool* flag, bool mwBefore, bool rdBefore, bool pubUncertain,
                 const char* want) {
    static uint8_t code[64];
    static const uint8_t orig[8] = {};
    static const gen::Site site{"T1", orig, 8};
    g_base = code;
    Item it;
    it.s = &site;
    it.addr = code + 16;
    it.seen.assign(it.addr, it.addr + 8);
    std::vector<Item*> items{&it};
    g_mwInstallUncertain = mwBefore;
    g_rdInstallUncertain = rdBefore;
    g_stubUncertain = pubUncertain;
    g_last.clear();
    const bool ok = ApplyBatch(group, items, w, flag);
    const bool pass = !ok && g_last.find(want) != std::string::npos;
    if (!pass) ++g_fail;
    printf("%s %-44s %s\n", pass ? "ok  " : "FAIL", what, g_last.c_str());
}

// Another module's freezer is at work: ApplyBatch must wait, with the page still locked. Without the guard both suspend each other.
static HANDLE g_held, g_release;
static DWORD WINAPI HoldGuard(void*) {
    const codepatch::FreezeGuard guard;
    if (!guard) return 1;
    SetEvent(g_held);
    WaitForSingleObject(g_release, INFINITE);
    return 0;
}
static uint8_t* g_page;
static DWORD WINAPI Apply(void* writer) {
    static const uint8_t orig[8] = {};
    static const gen::Site site{"T2", orig, 8};
    Item it;
    it.s = &site;
    it.addr = g_page;
    it.seen.assign(it.addr, it.addr + 8);
    std::vector<Item*> items{&it};
    bool uncertain = false;
    g_stubUncertain = false;
    ApplyBatch("T2", items, writer ? Writer::Census : Writer::Frozen, &uncertain);
    return 0;
}
static void Waits(const char* what, bool census) {
    g_held = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    g_release = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    g_page = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READ);
    g_attempts = 0;
    HANDLE hold = CreateThread(nullptr, 0, HoldGuard, nullptr, 0, nullptr);
    WaitForSingleObject(g_held, 10000);
    HANDLE t = CreateThread(nullptr, 0, Apply, census ? (void*)1 : nullptr, 0, nullptr);
    const bool waited = WaitForSingleObject(t, 300) == WAIT_TIMEOUT && g_attempts == 0;
    MEMORY_BASIC_INFORMATION mbi{};
    VirtualQuery(g_page, &mbi, sizeof mbi);
    const bool locked = mbi.Protect == PAGE_EXECUTE_READ;
    SetEvent(g_release);
    const bool went = WaitForSingleObject(t, 10000) == WAIT_OBJECT_0 && g_attempts == 200;
    WaitForSingleObject(hold, 10000);
    const bool pass = waited && locked && went;
    if (!pass) ++g_fail;
    printf("%s %-44s waited %d, page still locked %d, went on after %d\n", pass ? "ok  " : "FAIL", what, waited, locked, went);
    CloseHandle(t), CloseHandle(hold), CloseHandle(g_held), CloseHandle(g_release);
    VirtualFree(g_page, 0, MEM_RELEASE);
}
static void Check(bool ok, const char* what) {
    if (!ok) ++g_fail;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}
// Another game version: the place holds the same call with another distance than patches.json. The Census writer (MW, AW, AX, PD, RD) must
// get the bytes that are there; with patches.json's it refused all of them on 3.00.01.
static void OtherGameVersion() {
    static const uint8_t orig[6] = {0xFF, 0x15, 1, 2, 3, 4};
    static const gen::Site site{"MWR", orig, 6};
    static uint8_t code[16] = {0xFF, 0x15, 9, 8, 7, 6};
    Item it;
    it.s = &site;
    it.addr = code;
    it.seen.assign(code, code + 6);
    std::vector<Item*> items{&it};
    bool uncertain = false;
    g_stubUncertain = false;
    g_censusFits = true;
    g_attempts = 0;
    ApplyBatch("MW", items, Writer::Census, &uncertain);
    Check(g_censusFits && g_attempts > 0, "a call with this version's distance is accepted by the Census writer");
}
static void SharedPlaceAndProtection() {
    static const uint8_t orig[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    static const gen::Site a{"A", orig, 8}, b{"B", orig, 8};
    uint8_t* page = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!page) { Check(false, "page"); return; }
    memcpy(page + 16, orig, 8);
    memcpy(page + 64, orig, 8);
    DWORD old;
    VirtualProtect(page, 4096, PAGE_EXECUTE_READ, &old);
    g_base = page;
    g_stubWrites = true;
    Item first, other, second;  // first + other = one group; second = another group at first's place, all found before any write
    first.s = &a; first.addr = page + 16;
    other.s = &b; other.addr = page + 64;
    second.s = &b; second.addr = page + 16;
    for (Item* it : {&first, &other, &second}) it->seen.assign(it->addr, it->addr + 8);
    std::vector<Item*> g1{&first, &other}, g2{&second};
    Check(ApplyBatch("AWK", g1, Writer::Frozen, nullptr) && page[16] == 0x90, "the first group is written");
    MEMORY_BASIC_INFORMATION mbi{};
    VirtualQuery(page, &mbi, sizeof mbi);
    Check(mbi.Protect == PAGE_EXECUTE_READ, "two sites on one page: the page's own protection is back");
    VirtualProtect(page, 4096, PAGE_EXECUTE_READWRITE, &old);
    page[16] = 0xE9;  // the first group's bytes, unlike the stub's own
    g_last.clear();
    Check(!ApplyBatch("FWP", g2, Writer::Frozen, nullptr) && page[16] == 0xE9, "the second group on that place is refused, nothing written");
    Check(g_last.find("already changed this place") != std::string::npos, g_last.c_str());
    g_stubWrites = false;
}

// Two sites on one page: the second one saved "writable" as its old protection, so the page is locked again only when they are put back
// last first. third = a site that cannot be unlocked (the early way out).
static void OnePage(const char* what, bool census, bool third) {
    static const uint8_t orig[8] = {};
    static const gen::Site site{"T3", orig, 8};
    uint8_t* p = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READ);
    uint8_t* none = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_RESERVE, PAGE_NOACCESS);
    Item it[3];
    for (Item& i : it) i.s = &site;
    it[0].addr = p, it[1].addr = p + 64, it[2].addr = none;
    for (int i : {0, 1}) it[i].seen.assign(it[i].addr, it[i].addr + 8);
    std::vector<Item*> items{&it[0], &it[1]};
    if (third) items.push_back(&it[2]);
    bool uncertain = false;
    g_attempts = 0;
    ApplyBatch("T3", items, census ? Writer::Census : Writer::Frozen, &uncertain);
    MEMORY_BASIC_INFORMATION mbi{};
    VirtualQuery(p, &mbi, sizeof mbi);
    const bool pass = mbi.Protect == PAGE_EXECUTE_READ && g_attempts == (third ? 0 : 200);
    if (!pass) ++g_fail;
    printf("%s %-44s protection %lX (want %X)\n", pass ? "ok  " : "FAIL", what, mbi.Protect, PAGE_EXECUTE_READ);
    VirtualFree(p, 0, MEM_RELEASE), VirtualFree(none, 0, MEM_RELEASE);
}

int main() {
    SharedPlaceAndProtection();
    OtherGameVersion();
    Case("RD uncertain, MW clean", "RD", Writer::Census, &g_rdInstallUncertain, false, false, true, "UNRESOLVED rollback/cache flush");
    Case("RD clean failure after MW was uncertain", "RD", Writer::Census, &g_rdInstallUncertain, true, false, false, "no writes retained");
    Case("MW uncertain", "MW", Writer::Census, &g_mwInstallUncertain, false, false, true, "UNRESOLVED rollback/cache flush");
    Case("MW clean failure after RD was uncertain", "MW", Writer::Census, &g_mwInstallUncertain, false, true, false, "no writes retained");
    Case("Frozen failure while MW is uncertain", "W1", Writer::Frozen, nullptr, true, true, false, "no writes retained");
    Waits("Frozen waits for another module's freezer", false);
    Waits("Census waits for another module's freezer", true);
    OnePage("two sites on one page, Frozen", false, false);
    OnePage("two sites on one page, Census", true, false);
    OnePage("two sites on one page, a third fails", false, true);
    if (g_heldLines) ++g_fail;
    printf("%s %d log lines written while the guard was held\n", g_heldLines ? "FAIL" : "ok  ", g_heldLines);
    printf("%s\n", g_fail ? "APPLYBATCH UNCERTAIN: FAILED" : "APPLYBATCH UNCERTAIN: ALL OK");
    return g_fail ? 1 : 0;
}
