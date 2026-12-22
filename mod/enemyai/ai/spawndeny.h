#pragma once
#include <stdint.h>
// 2026-12-17 (user): never spawned by ANY elite / add / human-add roll (the CE spawn commands still work for testing): the training-sword dummies, Fuma Kotaro
// 833653 (already a regular type). Hattori Hanzo (Adept) 339773 is a training-sword dummy too.
// 2026-12-21 (user): Cerberus never spawns: 110077 (base-game row) and the two DLC2 rows 929124 / 23329 (chara table archive_03 C4E1CBAE, name id 6798897).
// 2026-12-21 (user): Mermaids are never added: 26273 / 26280. 2026-12-22: those two keys were never in any add list; the mermaids that were added are 792745 and 621730 (chara table: name + move file D90DF1E5 CE_NINGYO), 828137 / 565059 = the unplaced ones.
// 2026-12-22 (user 11:27: the wind dragon of DLC 1, "I shouldn't see him as an add anywhere"): Ichimokuren 450193 (placed as ICHIMOKUREN_FIRST with a boss bar, then as a regular enemy) and his unplaced sibling 541994.
// 2026-12-22: Mujina 225553 / 702734: a merchant / quest NPC in 8 of his 9 placements (placement word +98 = 0), 2 attacks.
static int SpawnDenied(uint32_t k) { static const uint32_t d[] = { 79941u, 112332u, 139791u, 339773u, 653618u, 865761u, 833653u, 110077u, 929124u, 23329u, 26273u, 26280u, 792745u, 621730u, 828137u, 565059u, 450193u, 541994u, 225553u, 702734u }; for (unsigned i = 0; i < sizeof d / sizeof d[0]; ++i) if (d[i] == k) return 1; return 0; }
