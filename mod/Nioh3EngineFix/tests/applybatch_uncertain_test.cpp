// applybatch_uncertain_test.cpp - which flag ApplyBatch's failure line reads (M3 behaviour change 7). Not a game test.
// run_applybatch_uncertain_test.py pastes dllmain.cpp's MWInstallDiag and ApplyBatch at the markers; the attempts are
// stubs: CensusAttempt fails with the publication uncertain or not, FrozenAttempt fails.
// Before the fix the line read g_mwInstallUncertain for every Census group: an uncertain RD publication printed
// "no writes retained" (unless MW had been uncertain before), and a clean RD failure after an uncertain MW printed
// "UNRESOLVED ...".
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace gen { struct Site { const char* id; const uint8_t* orig; size_t len; }; }
namespace meshletwait { struct Site { uint8_t* address; const uint8_t* original; const uint8_t* replacement; size_t size; }; }
struct Item { const gen::Site* s = nullptr; uint8_t* addr = nullptr; bool found = false; std::vector<uint8_t> repl; };
enum class Writer { Frozen, Census };
using NextThreadFn = LONG(NTAPI*)(HANDLE, HANDLE, ACCESS_MASK, ULONG, ULONG, PHANDLE);

static uint8_t* g_base = nullptr;
static bool g_mwInstallUncertain = false;
static bool g_rdInstallUncertain = false;
static std::string g_last;
static void Log(const char* fmt, ...) {
    char b[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    g_last = b;
}
static bool BuildRepl(Item& it) { it.repl.assign(it.s->len, 0x90); return true; }

// MWINSTALLDIAG

static bool g_stubUncertain = false;
static bool CensusAttempt(std::vector<Item*>&, std::vector<meshletwait::Site>&, NextThreadFn, DWORD, DWORD, MWInstallDiag&,
                          bool* uncertain, bool* stop) {
    *uncertain = g_stubUncertain;
    if (g_stubUncertain) *stop = true;
    return false;
}
static bool FrozenAttempt(std::vector<Item*>&, DWORD, DWORD) { return false; }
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

int main() {
    Case("RD uncertain, MW clean", "RD", Writer::Census, &g_rdInstallUncertain, false, false, true, "UNRESOLVED rollback/cache flush");
    Case("RD clean failure after MW was uncertain", "RD", Writer::Census, &g_rdInstallUncertain, true, false, false, "no writes retained");
    Case("MW uncertain", "MW", Writer::Census, &g_mwInstallUncertain, false, false, true, "UNRESOLVED rollback/cache flush");
    Case("MW clean failure after RD was uncertain", "MW", Writer::Census, &g_mwInstallUncertain, false, true, false, "no writes retained");
    Case("Frozen failure while MW is uncertain", "W1", Writer::Frozen, nullptr, true, true, false, "no writes retained");
    printf("%s\n", g_fail ? "APPLYBATCH UNCERTAIN: FAILED" : "APPLYBATCH UNCERTAIN: ALL OK");
    return g_fail ? 1 : 0;
}
