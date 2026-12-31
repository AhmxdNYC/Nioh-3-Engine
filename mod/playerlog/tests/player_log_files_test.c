// player_log_files_test: the "files" lines of the Player Log header (player_log_files_calc.h) from a made-up Core mod list.
#include "../player_log_files_calc.h"

static int g_n, g_bad;
#define CK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static N3ModuleInfo g_rows[64];
static char g_file[64][96];
static int g_count;
static int32_t Count(void) { return g_count; }
static const N3ModuleInfo* Row(int32_t i, uint32_t need) { return i < 0 || i >= g_count || need > sizeof(N3ModuleInfo) ? 0 : &g_rows[i]; }
static const N3ModulesApi kApi = {N3_SVC_HDR(N3ModulesApi, N3_MODULES_VERSION), Count, Row};

static void Put(int i, const char* file, uint64_t size) {
    SYSTEMTIME st = {2026, 12, 0, 21, 10, 20, 0, 0}; FILETIME lt, ut;
    memset(&g_rows[i], 0, sizeof g_rows[i]);
    snprintf(g_file[i], sizeof g_file[i], "%s", file);
    g_rows[i].file = g_file[i];
    g_rows[i].flags = N3MOD_F_OURS;
    SystemTimeToFileTime(&st, &lt); LocalFileTimeToFileTime(&lt, &ut);
    g_rows[i].file_size = size;
    g_rows[i].file_time = size ? ((uint64_t)ut.dwHighDateTime << 32) | ut.dwLowDateTime : 0;
}
int main(void) {
    static const char* const kFour[4] = {"Performance\\EngineFix\\Nioh3EngineFix.dll", "Mods\\Training\\Nioh3Training.dll",
                                         "Mods\\BossRematch\\Nioh3BossRematch.dll", "Mods\\CamKi\\Nioh3CamKiProbe.dll"};
    char l[1024], want[256];
    int next = 0, k, m;
    // all four there: one line, each with size and local date
    for (k = 0; k < 4; ++k) Put(k, kFour[k], 1000u + (unsigned)k);
    g_count = 4;
    CK(PlFilesLine(&kApi, &next, l, sizeof l));
    CK(!strncmp(l, "files  Performance", 18));
    for (k = 0; k < 4; ++k) { snprintf(want, sizeof want, "  %s %d B 2026-12-21 10:20", kFour[k], 1000 + k); CK(strstr(l, want)); }
    CK(!PlFilesLine(&kApi, &next, l, sizeof l));
    // each one missing in turn: a "none" for it, the other three as before
    for (m = 0; m < 4; ++m) {
        for (k = 0; k < 4; ++k) Put(k, kFour[k], k == m ? 0 : 1000u + (unsigned)k);
        next = 0;
        CK(PlFilesLine(&kApi, &next, l, sizeof l));
        for (k = 0; k < 4; ++k) { snprintf(want, sizeof want, k == m ? "  %s none" : "  %s %d B 2026-12-21 10:20", kFour[k], 1000 + k); CK(strstr(l, want)); }
    }
    // each one absent from the list altogether (a mod Core does not know): the others are still written
    for (m = 0; m < 4; ++m) {
        int at = 0;
        for (k = 0; k < 4; ++k) if (k != m) Put(at++, kFour[k], 5);
        g_count = at; next = 0;
        CK(PlFilesLine(&kApi, &next, l, sizeof l) && !strstr(l, kFour[m]));
        for (k = 0; k < 4; ++k) if (k != m) CK(strstr(l, kFour[k]));
    }
    // many mods: whole rows only, every one exactly once, over several lines
    for (k = 0; k < 40; ++k) { snprintf(want, sizeof want, "Mods\\Long%02d\\Nioh3LongModuleName%02d.dll", k, k); Put(k, want, 7); }
    g_count = 40; next = 0; m = 0;
    { int lines = 0; while (PlFilesLine(&kApi, &next, l, sizeof l)) { const char* p = l; ++lines; CK(strlen(l) < sizeof l - 1); while ((p = strstr(p, " 7 B 2026-12-21 10:20"))) { ++m; ++p; } } CK(lines > 1 && lines < 6); }
    CK(m == 40);
    // somebody else's mod is not written (this file goes into player reports)
    for (k = 0; k < 4; ++k) Put(k, kFour[k], 5);
    Put(4, "Mods\\Stranger\\Stranger.dll", 5); g_rows[4].flags = N3MOD_F_MANIFEST; g_count = 5; next = 0;
    CK(PlFilesLine(&kApi, &next, l, sizeof l) && !strstr(l, "Stranger") && strstr(l, kFour[3]) && !PlFilesLine(&kApi, &next, l, sizeof l));
    // no mods at all, and no service (an older Core): one line that says so, once
    g_count = 0; next = 0;
    CK(PlFilesLine(&kApi, &next, l, sizeof l) && !strcmp(l, "files  none") && !PlFilesLine(&kApi, &next, l, sizeof l));
    next = 0;
    CK(PlFilesLine(NULL, &next, l, sizeof l) && strstr(l, "unknown") && !PlFilesLine(NULL, &next, l, sizeof l));
    printf("player_log_files: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
