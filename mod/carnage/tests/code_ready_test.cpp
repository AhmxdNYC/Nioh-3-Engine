// code_ready_test.cpp - Carnage Select starts once all of the game's code is unpacked (shared/code_ready.h). Built by run_code_ready.py.
#include <atomic>
#include "../../shared/tests/code_ready_image.h"
#include "../../common/gamerva.h"
#include "../../common/code_wait.h"
static void Log(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    LogV(fmt, a);
    va_end(a);
}
static std::atomic<bool> g_grReady{false};
static const char* g_codeWhy = nullptr;
#include "../../shared/tests/code_ready_old.h"
static const uint32_t kOld[] = {0x4745348, 0x47514D0};
// the game manager, the data tables, the shared table's last address
static const uint32_t kNeed[] = {0x4759910, 0x45B9E30, 0x2906098};
#include "../../shared/tests/code_ready_gr.h"
