// depths_hook_test.cpp - the real carnage_depths.h on a small fake game image: one Floor Boss function, its two callers, a spawn table.
// Checks the install (found, claimed, both calls redirected), the swap, every reason to leave the game's boss alone, and a refused install.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <atomic>
#include "../../n3engine/src/core_api.h"
#include "../../shared/hookchain.h"

static int g_n = 0, g_bad = 0;
#define CHECK(c, what) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL %s (line %d)\n", what, __LINE__); } } while (0)
static void Log(const char*, ...) {}
static int g_skips; static void PSkip_Off(const char*, const char*, const char*) { ++g_skips; }
static uintptr_t B;
static int g_modOn = 1; static int MtModOn() { return g_modOn; }
static int g_online = 0; static int N3OnlineRead() { return g_online; }
static uint64_t g_pmObj = 1, g_n3_pm = (uint64_t)&g_pmObj;

#include "../depths_calc.h"
namespace carnage {
std::atomic<bool> g_grReady{true};
int g_dlc = 1; int OwnsDlcBit(int) { return g_dlc; }
bool CwRd(uint64_t a, void* d, size_t n) { if (a < 0x10000) return false; memcpy(d, (const void*)a, n); return true; }
uintptr_t g_fn; uintptr_t CwScan(const char*) { return g_fn; }
#include "../carnage_depths.h"
}  // namespace carnage

static int g_calls;
static uint64_t GameBossInfo(uint32_t, uint64_t, uint64_t, uint64_t, uint8_t* out) {  // the game: always the same Floor Boss
    ++g_calls;
    const uint32_t c = 0x777, w = 0x888;
    memcpy(out, &c, 4); memcpy(out + 4, &w, 4); out[8] = 0x6A; out[9] = 0; out[10] = out[11] = 0;
    return 0x55;
}
static uint8_t g_table[8 + 3 * carn::kSpawnRow];
static uint64_t g_tableObj, g_root[0x200];
static int g_claims, g_claimNo; static int Claim(uintptr_t, uint32_t len, const char*) { ++g_claims; return len == 5 && !g_claimNo; }

static uint8_t* Image(int callers) {  // headers, one code section: callers at +1100 / +1200 / +1300, the function at +1800
    uint8_t* m = (uint8_t*)VirtualAlloc(nullptr, 0x3000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    IMAGE_DOS_HEADER* d = (IMAGE_DOS_HEADER*)m; d->e_magic = IMAGE_DOS_SIGNATURE; d->e_lfanew = 0x80;
    IMAGE_NT_HEADERS64* nt = (IMAGE_NT_HEADERS64*)(m + 0x80);
    nt->FileHeader.NumberOfSections = 1; nt->FileHeader.SizeOfOptionalHeader = sizeof nt->OptionalHeader;
    IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
    s->VirtualAddress = 0x1000; s->Misc.VirtualSize = 0x1000; s->Characteristics = IMAGE_SCN_MEM_EXECUTE;
    memset(m + 0x1000, 0xCC, 0x1000);
    uint8_t* f = m + 0x1800; const uint64_t to = (uint64_t)&GameBossInfo;
    f[0] = 0x48; f[1] = 0xB8; memcpy(f + 2, &to, 8); f[10] = 0xFF; f[11] = 0xE0;
    f[0x44] = 0x48; f[0x45] = 0x8B; f[0x46] = 0x2D;
    uint64_t* slot = (uint64_t*)(m + 0x2800); *slot = (uint64_t)g_root;  // the data root global
    const int32_t disp = (int32_t)((uint8_t*)slot - (f + 0x4B)); memcpy(f + 0x47, &disp, 4);
    for (int i = 0; i < callers; ++i) {
        uint8_t* c = m + 0x1100 + i * 0x100;
        static const uint8_t k[] = {0x48,0x83,0xEC,0x38, 0x48,0x8B,0x44,0x24,0x60, 0x48,0x89,0x44,0x24,0x20, 0xE8,0,0,0,0, 0x48,0x83,0xC4,0x38, 0xC3};
        memcpy(c, k, sizeof k);
        const int32_t r = (int32_t)(f - (c + 19)); memcpy(c + 15, &r, 4);
    }
    B = (uintptr_t)m; carnage::g_fn = (uintptr_t)f;
    return m;
}
static uint32_t Ask(uint8_t* m, int site, uint32_t kind, uint8_t* out, uint32_t seed = 0x1234567) {
    memset(out, 0, 12);
    const uint64_t r = ((carnage::DepthsInfoFn)(m + 0x1100 + site * 0x100))(seed, 7, 0, kind, out);
    CHECK(r == 0x55, "the game's own return value");
    uint32_t c; memcpy(&c, out, 4);
    return c;
}

int main() {
    using namespace carnage;
    // spawn table: two rows of the pool, one that is not
    { const uint32_t n = 3; memcpy(g_table + 4, &n, 4);
      for (uint32_t i = 0; i < n; ++i) { uint8_t* r = g_table + 8 + i * carn::kSpawnRow; const uint32_t c = 0x100 + i, w = 0x200 + i; const uint16_t k = i ? 0x8841 : 0x940A;
          memcpy(r + 4, &c, 4); memcpy(r + 8, &w, 4); memcpy(r + 0x10, &k, 2); r[0x12] = 7; r[0x13] = 1; r[0x16] = i ? 6 : 0; }
      g_tableObj = (uint64_t)g_table; g_root[0xB10 / 8] = (uint64_t)&g_tableObj; }
    Nioh3CoreApi core; memset(&core, 0, sizeof core); core.hook_claim = Claim;
    uint8_t out[12];

    // three callers: not the code we know, nothing patched
    uint8_t* m = Image(3); uint8_t was[0x1000]; memcpy(was, m + 0x1000, sizeof was);
    CHECK(DepthsInstall(&core) == 0 && g_dpState.load() == -1 && g_dpWhy[0] && g_skips == 1 && !memcmp(was, m + 0x1000, sizeof was), "three callers: refused, not a byte changed");
    // the place belongs to another mod
    g_dpState.store(0); m = Image(2); memcpy(was, m + 0x1000, sizeof was); g_claimNo = 1;
    CHECK(DepthsInstall(&core) == 0 && !memcmp(was, m + 0x1000, sizeof was), "claimed by another mod: refused, not a byte changed");
    // not found; not ready yet (that one may try again)
    g_dpState.store(0); g_fn = 0; CHECK(DepthsInstall(&core) == 0 && g_dpState.load() == -1, "not in this game version");
    g_dpState.store(0); g_grReady.store(false); CHECK(DepthsInstall(&core) == 0 && g_dpState.load() == 0, "the game is still starting: tried again later"); g_grReady.store(true);

    g_claimNo = 0; g_claims = 0; m = Image(2);
    CHECK(DepthsInstall(&core) == 1 && g_dpState.load() == 2 && g_claims == 2 && DepthsInstall(&core) == 1 && g_claims == 2, "in, once");
    for (int s = 0; s < 2; ++s) CHECK(Ask(m, s, 2, out) == 0x777, "row off: the game's boss");
    g_dpOn.store(1); DepthsTick();
    CHECK(g_dpDlc.load() && g_dpSolo.load(), "tick: both DLCs, offline");
    const uint32_t a = Ask(m, 0, 2, out);
    CHECK((a == 0x101 || a == 0x102) && out[8] == 0x6A && out[9] == 1, "a boss of the pool, the arena stays");
    CHECK(Ask(m, 1, 2, out) == a, "the gate names the same boss as the run");
    CHECK(DepthsPredict(0x1234567) && !strcmp(DepthsPredict(0x1234567), "Nue"), "the toast names it");
    CHECK(Ask(m, 0, 1, out) == 0x777 && Ask(m, 1, 0, out) == 0x777, "floors 1-20: the game's boss");
    g_modOn = 0; CHECK(Ask(m, 0, 2, out) == 0x777 && !DepthsPredict(1), "mod off: the game's boss at once"); g_modOn = 1;
    g_dpDlc.store(false); CHECK(Ask(m, 0, 2, out) == 0x777, "a DLC not confirmed"); g_dpDlc.store(true);
    g_dpSolo.store(false); CHECK(Ask(m, 0, 2, out) == 0x777, "co-op"); g_dpSolo.store(true);
    g_root[0xB10 / 8] = 0; CHECK(Ask(m, 0, 2, out) == 0x777 && !DepthsPredict(1), "no spawn table: the game's boss"); g_root[0xB10 / 8] = (uint64_t)&g_tableObj;
    // the online answer: kept while a loading screen has no play-mode object, off when it can't be told
    g_online = 1; Sleep(1050); DepthsTick(); CHECK(!g_dpSolo.load(), "online");
    g_online = 0; g_pmObj = 0; Sleep(1050); DepthsTick(); CHECK(!g_dpSolo.load(), "loading: the last answer stays");
    g_pmObj = 1; Sleep(1050); DepthsTick(); CHECK(g_dpSolo.load(), "offline again");
    g_online = -1; Sleep(1050); DepthsTick(); CHECK(!g_dpSolo.load(), "not readable counts as online");
    CHECK(g_calls > 0, "the game's function always runs first");
    printf("depths_hook_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad ? 1 : 0;
}
