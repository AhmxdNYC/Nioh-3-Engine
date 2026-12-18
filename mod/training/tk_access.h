// Training side of the Tokoyami Watch split (TASK #197465, human #197461).
// Included once from training_field.h, where TokoyamiTick used to be. Call sites keep TokoyamiTick and TkLoadIni.
// Training only names the bosses it tracks (AcdCollect + HP / Ki); a missing Nioh3TokoyamiWatch.dll logs once and nothing is read.
#ifndef N3_TK_ACCESS_H
#define N3_TK_ACCESS_H
#include "../shared/tk_host.h"
#include "../shared/n3modules.h"

static TokoyamiWatchApi* g_tk_api;
static int g_tk_miss;

static void TkBossSummary(char* who, int cap) {
    int len = 0;
    AcdBoss l[ACD_BOSS_MAX]; int n = 0;
    if (!who || cap < 8) return;
    snprintf(who, (size_t)cap, "none");
    __try { n = AcdCollect(l); } __except (EXCEPTION_EXECUTE_HANDLER) { n = 0; }
    for (int i = 0; i < n && len < cap - 80; ++i) {
        uint64_t hc = 0, hm = 0, st = 0; float kc = 0, km = 0;
        ActorHp(l[i].actor, &hc, &hm);
        __try { if (Rd64(l[i].actor + 0x3A0, &st) && st) { kc = *(float*)(st + 0xAC); km = *(float*)(st + 0xB0); } } __except (EXCEPTION_EXECUTE_HANDLER) { }
        len += snprintf(who + len, (size_t)(cap - len), "%s%s (chr %X, HP %llu/%llu, Ki %.0f/%.0f)", i ? "; " : "", l[i].name, l[i].chr,
                        (unsigned long long)hc, (unsigned long long)hm, kc, km);
    }
}

static void TkEnsure(void) {
    if (g_tk_api || g_tk_miss) return;
    HMODULE m = GetModuleHandleW(L"Nioh3TokoyamiWatch.dll");
    if (!m) m = N3ModA("Nioh3TokoyamiWatch");
    TokoyamiWatchApi* (*getApi)(void) = m ? (TokoyamiWatchApi* (*)(void))GetProcAddress(m, "Nioh3TokoyamiWatch_GetApi") : 0;
    void (*attach)(const TkHost*) = m ? (void (*)(const TkHost*))GetProcAddress(m, "Nioh3TokoyamiWatch_Attach") : 0;
    if (!getApi || !attach) {
        g_tk_miss = 1;
        Log("TOKOYAMI: Nioh3TokoyamiWatch.dll is not loaded; no Dark Realm enter/exit log");
        return;
    }
    TkHost h;
    memset(&h, 0, sizeof h);
    h.version = N3_TK_HOST_VERSION;
    h.BossSummary = TkBossSummary;
    attach(&h);
    TokoyamiWatchApi* api = getApi();
    if (!api || api->version != N3_TK_VERSION) {
        g_tk_miss = 1;
        Log("TOKOYAMI: Nioh3TokoyamiWatch.dll table version differs; no Dark Realm enter/exit log");
        return;
    }
    g_tk_api = api;
}
__attribute__((noinline)) static void TkLoadIni(const char* ini) { TkEnsure(); if (g_tk_api && g_tk_api->LoadIni) g_tk_api->LoadIni(ini); }
__attribute__((noinline)) static void TokoyamiTick(void) { if (g_tk_api && g_tk_api->Tick) g_tk_api->Tick(); }
#endif
