// code_ready_test.cpp - Jumpscare starts once all of the game's code is unpacked (shared/code_ready.h). Built by run_code_ready.py.
#include "../../shared/tests/code_ready_image.h"
#include "../../common/gamerva.h"
#include "../../common/code_wait.h"
static void Log(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    LogV(fmt, a);
    va_end(a);
}
static int installed = 0;
#include "../../shared/tests/code_ready_old.h"
static const uint32_t kOld[] = {0x56529C, 0x1C0C5E0};
// the game manager, the stage manager, its highest address
static const uint32_t kNeed[] = {0x4759910, 0x45B9E58, 0x1C1DF80};
#include "../../shared/tests/code_ready_gr.h"
