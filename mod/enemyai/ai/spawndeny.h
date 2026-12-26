#pragma once
#include <stdint.h>
#include "../../common/dlc_own.h"
#include "deny_keys.h"   // 2026-12-23: every guardian spirit, NPC, ally, story boss, prop and left-over row of the character table; contains the hand-made list below
// 2026-12-17 (user): never spawned by ANY elite / add / human-add roll (the CE spawn commands still work for testing): the training-sword dummies, Fuma Kotaro
// 833653 (already a regular type). Hattori Hanzo (Adept) 339773 is a training-sword dummy too.
// 2026-12-21 (user): Cerberus never spawns: 110077 (base-game row) and the two DLC2 rows 929124 / 23329 (chara table archive_03 C4E1CBAE, name id 6798897).
// 2026-12-21 (user): Mermaids are never added: 26273 / 26280. 2026-12-22: those two keys were never in any add list; the mermaids that were added are 792745 and 621730 (chara table: name + move file D90DF1E5 CE_NINGYO), 828137 / 565059 = the unplaced ones.
// 2026-12-22 (user 11:27: the wind dragon of DLC 1, "I shouldn't see him as an add anywhere"): Ichimokuren 450193 (placed as ICHIMOKUREN_FIRST with a boss bar, then as a regular enemy) and his unplaced sibling 541994.
// 2026-12-22: Mujina 225553 / 702734: a merchant / quest NPC in 8 of his 9 placements (placement word +98 = 0), 2 attacks.
// 2026-12-22 (role audit): Daidara Bocchi 341630 (20000 HP giant), the loose parts of Death Veil 545076 / 702304 / 916970, the Tokugawa gate guards and dying soldiers 938553 / 141060 (NPCs),
// two Rebel Members of story scenes 111243 (turns into a yokai) / 214635 (Yamada's comrade). All were in the add lists.
static int SpawnDenied(uint32_t k) { if (DenyKey(k)) return 1; static const uint32_t d[] = { 79941u, 112332u, 139791u, 339773u, 653618u, 865761u, 833653u, 110077u, 929124u, 23329u, 26273u, 26280u, 792745u, 621730u, 828137u, 565059u, 450193u, 541994u, 225553u, 702734u, 341630u, 545076u, 702304u, 916970u, 938553u, 141060u, 111243u, 214635u }; for (unsigned i = 0; i < sizeof d / sizeof d[0]; ++i) if (d[i] == k) return 1; return 0; }
// The blacklist of the ini ([Spawns] AddBlacklist, filled by blacklist.h): enemies the mod never ADDS, anywhere. The game's own ones stay, and they are members of their groups like
// everybody else, so whoever asks "is he one of a group" asks SpawnDenied, and whoever picks somebody to spawn asks AddBlocked.
#define BL_MAX 256
static uint32_t g_bl[BL_MAX]; static int g_bl_n;   // sorted
static int BlHas(uint32_t k) { int a = 0, b = g_bl_n - 1; while (a <= b) { const int m = (a + b) / 2; if (g_bl[m] == k) return 1; if (g_bl[m] < k) a = m + 1; else b = m - 1; } return 0; }
static int AddBlocked(uint32_t k) { return BlHas(k) || SpawnDenied(k); }
// The DLCs the player does not own (common/dlc_own.h; elite.h asks once a tick). Not part of AddBlocked: a world code has to give everybody the same answer, and who is
// missing here gets his stand-in (SdStandIn) or is left out at the last gate.
static uint32_t g_dlc_shut;
static int DlcShut(uint32_t k) { return g_dlc_shut && N3DlcMaskShut(N3ChrDlcMask(k), g_dlc_shut); }
