// Training's boss aggro / Reset boss position (training/aggro.h): forward declarations for the headers included before it.
// aggro.h itself is included from training_pump.h, after every Training object it reads exists. 2.0.28: aggro is Training's own code
// again (it lived in another DLL behind a host table, TASK #195909). Training has no tie to any other mod.
#ifndef N3_AGGRO_DECL_H
#define N3_AGGRO_DECL_H
static void AggroTick(void);
static void ResetPosTick(void);
static void AgDrillFace(uint64_t a);
static void AgSeqFace(uint64_t st);
static void AgDrillEnd(const char* why);
static __attribute__((noinline)) int BossPlace(uint64_t a, const float* p3, float yawDeg, const char* who);
static void EaAggroFault(void);
static void EaSetAggroCfg(int on, int range, int face, int walkMs);
static int EaCfgAggro(void);
__declspec(dllexport) int Nioh3Training_GetBossAggro(void);
__declspec(dllexport) int Nioh3Training_SetBossAggro(int on, int persist);
__declspec(dllexport) int Nioh3Training_GetSlotAggro(int s);
__declspec(dllexport) int Nioh3Training_SetSlotAggro(int s, int on);
__declspec(dllexport) int Nioh3Training_ResetBossPos(void);
__declspec(dllexport) int Nioh3Training_ResetSlotPos(int s);
#endif
