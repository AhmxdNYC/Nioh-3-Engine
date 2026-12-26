// code_ready_test.cpp - Boss Rush starts once all of the game's code is unpacked (shared/code_ready.h). Built by run_code_ready.py.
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
static const uint32_t kOld[] = {0x4745348, 0x4759910};
// the data tables, the game's fade, the highest address it uses, the shared table's last one
static const uint32_t kNeed[] = {0x45B9E30, 0x2A3264, 0x866490, 0x2906098};
#include "../../shared/tests/code_ready_gr.h"
