// code_ready_test.cpp - the menu looks its addresses up once all of the game's code is unpacked (shared/code_ready.h). Built by
// run_code_ready.py.
#include "../rvas_gen.h"
// the title screen's three globals, what the menu stops the game with, the SonyPad call, the overlay's frame counters
static const uint32_t kNeed[] = {0x44C91D0, 0x4709B50, 0x4759910, 0x4745348, 0x435016, 0xAE56F0, 0x45BAFF8, 0x45BB008};
#define VERIFY 1
#define OLD_SPOT "48 8B 15 ?? ?? ?? ?? 33 C0 48 85 D2 74 1C 4C 8B 42 08 4C 39 02 74 13 49 8B 50 F8 48 85 D2 74 0A 48 8B 01 48 39 42 08 0F 94 C0 C3"
#include "../../../shared/tests/code_ready_body.h"
