// code_ready_test.cpp - the menu looks its addresses up once all of the game's code is unpacked (shared/code_ready.h). Built by
// run_code_ready.py. Core's pattern scan is stood in for by one over the made-up image.
#include <windows.h>
#include <cstdint>
static uintptr_t Scan(const char* pattern);
static struct { uintptr_t (*sig_scan)(const char*); } g_core_, *g_core = &g_core_;
#include "../rvas_gen.h"
// the title screen's three globals, what the menu stops the game with, the SonyPad call, the overlay's frame counters
static const uint32_t kNeed[] = {0x44C91D0, 0x4709B50, 0x4759910, 0x4745348, 0x435016, 0xAE56F0, 0x45BAFF8, 0x45BB008};
#define VERIFY 1
#define OLD_SPOT "48 8B 15 ?? ?? ?? ?? 33 C0 48 85 D2 74 1C 4C 8B 42 08 4C 39 02 74 13 49 8B 50 F8 48 85 D2 74 0A 48 8B 01 48 39 42 08 0F 94 C0 C3"
#define main code_ready_main
#include "../../../shared/tests/code_ready_body.h"
#undef main

static uintptr_t Scan(const char* pattern) {
    static uint8_t want[128];
    static bool any[128];
    size_t n = 0;
    for (const char* p = pattern; *p; ++n) {
        any[n] = *p == '?';
        want[n] = any[n] ? 0 : (uint8_t)std::strtoul(p, nullptr, 16);
        for (p += 2; *p == ' ';) ++p;
    }
    for (size_t at = kText; at + n <= kText + kLen; ++at) {
        size_t i = 0;
        while (i < n && (any[i] || g_img[at + i] == want[i])) ++i;
        if (i == n) return (uintptr_t)g_img + at;
    }
    return 0;
}
int main() {
    g_core->sig_scan = Scan;
    return code_ready_main();
}
