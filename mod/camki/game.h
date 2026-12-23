// game.h - Nioh 3 objects the add-on reads, shared by the camera feature and the diagnostics (diag.cpp).
// RVAs are v2.02 and always go through Grva(): rvas.json / rvas_gen.h list every one of them.
#pragma once
#include <stdint.h>

static const uintptr_t kPlayerTab = 0x4745348;  // actor table; the player is entry 0xCD (stride 0x18), position at +0x110
static const uintptr_t kCamMgr = 0x4751490;     // camera manager: +8/+10 camera list, +40 output eye, +178 lens copy

// 1 = a player exists; actor and pos (x, y, z, w at actor+0x110) are filled.
int Player(uint64_t base, uint64_t* actor, float pos[4]);
