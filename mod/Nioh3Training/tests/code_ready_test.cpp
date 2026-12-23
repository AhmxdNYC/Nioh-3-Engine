// code_ready_test.cpp - Training starts once all of the game's code is unpacked (shared/code_ready.h). Built by run_code_ready.py.
#define START_MS 45000  // it lets the other mods patch first
#include "../../shared/tests/code_ready_image.h"
#include "../../common/gamerva.h"
#include "../../common/code_wait.h"
static void Log(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    LogV(fmt, a);
    va_end(a);
}
#include "../../shared/tests/code_ready_old.h"
// (older versions waited for nothing but the clock)
static const uint32_t kOld[] = {0x4745348, 0x4759910};
// the data tables, the game's fade, the shared table's last address
static const uint32_t kNeed[] = {0x45B9E30, 0x2A3264, 0x2906098};
#include "../../shared/tests/code_ready_gr.h"
