// combat_foe.h - the service side of combat_foe_calc.h: whoever knows it about an enemy says it here, whoever measures the fight asks.
#pragma once
#include "combat_foe_calc.h"
static FoeState g_foe; static SRWLOCK g_foe_lk = SRWLOCK_INIT;
static int CbHumanSet(uint64_t actor, int on) { AcquireSRWLockExclusive(&g_foe_lk); const int r = FoeHumanSet(&g_foe, actor, on); ReleaseSRWLockExclusive(&g_foe_lk); return r; }
static int CbHuman(uint64_t actor) { AcquireSRWLockShared(&g_foe_lk); const int r = FoeHuman(&g_foe, actor); ReleaseSRWLockShared(&g_foe_lk); return r; }
static int CbKiFloorsSet(const uint64_t* ki, const float* floor, int n) { AcquireSRWLockExclusive(&g_foe_lk); const int r = FoeFloorsSet(&g_foe, ki, floor, n); ReleaseSRWLockExclusive(&g_foe_lk); return r; }
static float CbKiFloor(uint64_t ki, float stock) { AcquireSRWLockShared(&g_foe_lk); const float r = FoeFloor(&g_foe, ki, stock); ReleaseSRWLockShared(&g_foe_lk); return r; }
