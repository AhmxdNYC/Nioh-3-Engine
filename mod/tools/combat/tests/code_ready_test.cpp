// code_ready_test.cpp - The Combat tool starts once all of the game's code is unpacked (shared/code_ready.h). Built by run_code_ready.py.
#include "../../../shared/tests/code_ready_image.h"
#include "../../../common/gamerva.h"
#include "../../../common/code_wait.h"
static void Log(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    LogV(fmt, a);
    va_end(a);
}
#include "../../../shared/tests/code_ready_old.h"
static const uint32_t kOld[] = {0x329890, 0x134E68};
// the data tables, a hook, its highest address
static const uint32_t kNeed[] = {0x45B9E30, 0x5D4434, 0x1D220C1};
#include "../../../shared/tests/code_ready_gr.h"
