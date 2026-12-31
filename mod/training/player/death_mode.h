// death_mode.h - what a death in a boss fight does ([Summon] NormalDeath, Fight options page "Normal death in boss fights"):
//   0 (default) = as always in 3.0: a Practice or arena round starts again in place (native NoDeath, HP floor), Boss instant reset turns a deadly hit into a reset
//   1           = the game's own death and shrine: no NoDeath for our sessions, no reset by a deadly hit, the session ends right after the death
// A Boss Rush run keeps its own rule. Infinite health and Can't die still win. Shift + P resets in both. First made by Zack7214 in public v2.0.30.
// Test: Nioh3Training/tests/death_mode_test.c.
#pragma once
#include <stdint.h>
static int g_cfg_normal_death;
static uint32_t g_tr_died;             // GetTickCount of a normal death in our session, 0 = none
#define DM_NORMAL_STOP_MS 1000u        // the session ends this long after it, well before the game's own reload
static int DmNoDeath(int player, int session, int normal, int rush) { return (player || session) && (!normal || rush); }
enum { DM_NONE = 0, DM_RESET = 1, DM_DIED = 2 };
static int DmBeaten(int normal, int rush, uint64_t cur) { return !normal || rush ? DM_RESET : cur == 0 ? DM_DIED : DM_NONE; }  // the health is at its floor: without NoDeath only zero is a death
static int DmStopDue(uint32_t sinceMs, int loading) { return sinceMs >= DM_NORMAL_STOP_MS && !loading; }                      // never while the game loads
