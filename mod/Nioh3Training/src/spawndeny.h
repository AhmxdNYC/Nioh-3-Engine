#pragma once
#include <stdint.h>
// 2026-12-17 (user): never spawned by ANY elite / add / human-add roll (the CE spawn commands still work for testing): the training-sword dummies, Fuma Kotaro
// 833653 (already a regular type), and nothing else. Hattori Hanzo (Adept) 339773 is a training-sword dummy too.
static int SpawnDenied(uint32_t k) { static const uint32_t d[] = { 79941u, 112332u, 139791u, 339773u, 653618u, 865761u, 833653u }; for (unsigned i = 0; i < sizeof d / sizeof d[0]; ++i) if (d[i] == k) return 1; return 0; }
