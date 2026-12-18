// Training side of the BossInsert split (TASK #195783). Included once from training.c,
// before the training headers. Call sites keep the old names. Until Nioh3BossInsert.dll
// resolves, the fight bar and owner pick use the same one-line decisions as boss_insert.h.
#ifndef N3_BI_ACCESS_H
#define N3_BI_ACCESS_H
#include "bi_api.h"

static BossInsertApi* g_bi_p;
static int g_bi_miss;
static int g_bi_ini_done;
static volatile LONG g_bi_lock;
static volatile LONG g_bi_ready;
static DWORD g_bi_t0;
static int BiPublish(void);
static void BiPublishRetry(void);

#define BI_DYN_HANDLE(owner) (0x10000000u | (uint32_t)(owner))
enum { BH_NONE = 0, BH_REBUILD = 1, BH_FULL = 2 };

static int BiOwnerBusy(uint32_t id, uint32_t reserved, int needFree, int dynAlive) {
    if (g_bi_p && g_bi_p->OwnerBusy) return g_bi_p->OwnerBusy(id, reserved, needFree, dynAlive);
    if (!dynAlive) return 0;
    return needFree || (reserved && id == reserved);
}
static int BiBarHideKind(int hidingShown, int otherShown) {
    if (g_bi_p && g_bi_p->BarHideKind) return g_bi_p->BarHideKind(hidingShown, otherShown);
    return !hidingShown ? BH_NONE : otherShown ? BH_REBUILD : BH_FULL;
}
static void BiGaugeIds(int mainShown, uint32_t mainId, int insShown, uint32_t insId, uint32_t out[3]) {
    if (g_bi_p && g_bi_p->GaugeIds) { g_bi_p->GaugeIds(mainShown, mainId, insShown, insId, out); return; }
    out[0] = out[1] = out[2] = 0;
}
static uint32_t BiBar2Id(uint32_t n) {
    if (g_bi_p && g_bi_p->Bar2Id) return g_bi_p->Bar2Id(n);
    return 0x7FFF2000u + (n & 0xFFFu);
}
static uint64_t BiInsertActor(void) {
    return (g_bi_p && g_bi_p->InsertActor) ? g_bi_p->InsertActor() : 0;
}
static void BiLoadIni(const char* ini) {
    if (!ini || g_bi_ini_done || !g_bi_p || !g_bi_p->LoadIni) return;
    g_bi_p->LoadIni(ini);
    g_bi_ini_done = 1;
}
// One refusal after the 60 s load window, and one last resolve attempt just before that.
static void BiRefuseOnce(void) {
    if (g_bi_miss || !g_bi_t0 || GetTickCount() - g_bi_t0 <= 60000) return;
    g_bi_miss = 1;
    Log("boss insert refused: BossInsert.dll is not loaded");
}
static void BossInsertTick(void) {
    if (!g_bi_ready) {
        if (!g_bi_t0 || GetTickCount() - g_bi_t0 <= 60000 || !g_bi_miss) BiPublish();
        if (!g_bi_ready) { BiRefuseOnce(); return; }
    }
    if (g_bi_p && g_bi_p->Tick) g_bi_p->Tick();
}

__declspec(dllexport) int Nioh3Training_InsertAt(uint32_t mission, float x, float y, float z, float yaw, uint32_t chr) {
    if (!g_bi_ready) BiPublish();
    if (g_bi_ready && g_bi_p && g_bi_p->InsertAt) return g_bi_p->InsertAt(mission, x, y, z, yaw, chr);
    if (!g_bi_miss) { g_bi_miss = 1; Log("boss insert refused: BossInsert.dll is not loaded"); }
    return 0;
}

#endif
