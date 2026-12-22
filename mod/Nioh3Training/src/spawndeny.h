#pragma once
#include <stdint.h>
// 2026-12-17 (user): never spawned by ANY elite / add / human-add roll (the CE spawn commands still work for testing): the training-sword dummies, Fuma Kotaro
// 833653 (already a regular type). Hattori Hanzo (Adept) 339773 is a training-sword dummy too.
// 2026-12-21 (user): Cerberus never spawns: 110077 (base-game row) and the two DLC2 rows 929124 / 23329 (chara table archive_03 C4E1CBAE, name id 6798897).
// 2026-12-21 (user): Mermaids are never added: 26273 / 26280.
static int SpawnDenied(uint32_t k) { static const uint32_t d[] = { 79941u, 112332u, 139791u, 339773u, 653618u, 865761u, 833653u, 110077u, 929124u, 23329u, 26273u, 26280u }; for (unsigned i = 0; i < sizeof d / sizeof d[0]; ++i) if (d[i] == k) return 1; return 0; }
