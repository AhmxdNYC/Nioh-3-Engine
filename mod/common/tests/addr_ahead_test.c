// addr_ahead_test.c - common/addr_ahead.h on a fake game image: finds what the lookups at first use find, without a later search; a miss
// stays "ask again when the code has changed"; encrypted code gives nothing; a second DLL of the process copies the result.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
static char g_dir[MAX_PATH];
#define N3_LOG_NAME "addr_ahead_test"
#include "../addr_ahead.h"
#define LOOKUP(r) Grva(r)
#define VERIFY() (void)GrVerify()
#define SCANS() g_gr_scans
#define COUNT GR_COUNT
#define STEP 7
#define IS_CODE(i) (k_grdefs[i].kind == GRV_CODE)
#define PATTERN(i) k_grdefs[i].pattern
#define OFFSET(i) k_grdefs[i].offset
#define RVA(i) k_grdefs[i].rva
static void Reset(uintptr_t b) {
    memset((void*)g_gr_cache, 0, sizeof g_gr_cache);
    memset((void*)g_gr_miss, 0, sizeof g_gr_miss);
    g_gr_settled = 0; g_gr_sample_tick = 0; g_gr_sample_since = 0; g_gr_sample_id = 0; g_gr_ahead_shared = 0;
    GrInit(b, 0);
}
#define RESET(b) Reset(b)
#include "../../shared/tests/early_lookup_body.h"
static int g_ticked;
static void CountTick(void* c) { (void)c; ++g_ticked; }
int main(void) {
    if (Body("base")) return 1;  // builds the image, plants entries 0..5, leaves 6 and 7 out; the plain lookups still work
    {   // FindWrapper: another mod hooks its first 12 bytes; a pattern on them hid it from every mod that looked later
        const int i = GrIndex(0x135B78);
        OK(i >= 0 && k_grdefs[i].offset <= -12, "the pattern lies past the bytes a hook overwrites");
    }
#ifdef GR_OLDER_COUNT
    int old = 0;  // a row that this build has only as an older game version wrote it: found by the same search, and in the copy and the thread's result
    while (k_grolder[old].kind != GRV_CODE) ++old;
    Plant(0x340123, k_grolder[old].pattern);
    #define OLDER_THERE(what) OK(LOOKUP(k_grolder[old].rva) == kText + 0x340123 + (uint32_t)k_grolder[old].offset, what)
#else
    #define OLDER_THERE(what) (void)0
#endif
    Encrypt();
    RESET((uintptr_t)g_img);
    OK(GrAheadFill(0) == -1, "encrypted code must give nothing");
    OK(!g_gr_cache[g_idx[0]] && !g_gr_miss[g_idx[0]], "and nothing may be remembered");
    Decrypt(0, kTextLen);
    LONG s0 = SCANS();
    OK(GrAheadFill(0) >= 6, "the planted entries are found");
    OK(SCANS() == s0 + 1, "with one search");
    for (int k = 0; k < 6; ++k) OK(LOOKUP(RVA(g_idx[k])) == g_at[k], "same address as the lookup at first use");
    for (int k = 6; k < 8; ++k) OK(LOOKUP(RVA(g_idx[k])) == 0, "missing entries read 0");
    OLDER_THERE("the older pattern, by the search");
    OK(SCANS() == s0 + 1, "no search after that, not for a miss either");
    // code that changes later is searched again for a miss (as without the helper)
    RESET((uintptr_t)g_img);
    s0 = SCANS();
    OK(GrAheadFill(0) >= 6 && g_gr_ahead_shared, "the second DLL copies");
    OK(SCANS() == s0, "without a search of its own");
    for (int k = 0; k < 6; ++k) OK(LOOKUP(RVA(g_idx[k])) == g_at[k], "same addresses from the copy");
    OLDER_THERE("the older pattern, from the copy");
    OK(SCANS() == s0, "and no search for it");
    Plant(0x300000, PATTERN(g_idx[6]));
    Decrypt(0, kTextLen);
    g_img[kText] ^= 0xFF;  // a sampled block
    OK(LOOKUP(RVA(g_idx[6])) == kText + 0x300000 + (uint32_t)OFFSET(g_idx[6]), "a miss is looked for again once the code changed");
    // a copy made from other code is not taken
    RESET((uintptr_t)g_img);
    s0 = SCANS();
    OK(GrAheadFill(0) >= 7 && !g_gr_ahead_shared && SCANS() == s0 + 1, "changed code: own search");
    // the whole thread: packed code, then the check spots; every entry is in the table before the mod's ticks run, and a miss stays one
    for (int i = 0; i < N3CR_SPOTS; ++i) Plant(0x10000 + (uint32_t)i * 0x100000, n3cr_spots[i]);
    Encrypt();
    RESET((uintptr_t)g_img);
    g_gr_ahead_busy = 1;
    HANDLE th = CreateThread(0, 0, GrAheadThread, (LPVOID)"test", 0, 0);
    GrTick tick = {CountTick, 0};
    Sleep(600);
    GrTickRun(&tick);
    OK(!g_ticked && GrAheadBusy(), "no tick while the code is packed");
    Decrypt(0, kTextLen);
    WaitForSingleObject(th, INFINITE);
    GrTickRun(&tick);
    OK(g_ticked == 1 && !GrAheadBusy(), "the tick runs after the lookup");
    for (int i = 0; i < GR_COUNT; ++i) if (!g_gr_cache[i]) { OK(0, "an entry is not in the table"); break; }
    for (int k = 0; k < 6; ++k) OK(LOOKUP(RVA(g_idx[k])) == g_at[k], "same addresses from the thread");
    s0 = SCANS();
    OLDER_THERE("the older pattern, before the first tick");
    g_img[kText] ^= 0xFF;
    OK(LOOKUP(RVA(g_idx[7])) == 0 && SCANS() == s0, "a miss is final after the thread");
    // the switch
    GetTempPathA(sizeof g_dir, g_dir);
    char ini[MAX_PATH]; OwnIniPath((const void*)&GrAheadThread, N3_LOG_NAME ".ini", ini);
    DeleteFileA(ini);
    OK(GrAheadOn() == N3_ADDR_AHEAD_DEFAULT, "no ini = the default");
    WritePrivateProfileStringA("Speed", "AddressesAhead", N3_ADDR_AHEAD_DEFAULT ? "0" : "1", ini);
    OK(GrAheadOn() == !N3_ADDR_AHEAD_DEFAULT, "the own ini decides");
    DeleteFileA(ini);
    printf("addr_ahead_test: %s\n", g_bad ? "FAILED" : "ALL PASSED");
    return g_bad != 0;
}
