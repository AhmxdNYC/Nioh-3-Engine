// tip_ready_test.cpp - the Trips tool looks for the load tip page's places once, only when all of the game's code is unpacked
// (shared/code_ready.h): one of them (283950) is far from the others. Built by run_code_ready.py.
#include "../../../shared/tests/code_ready_image.h"
#include "../../../common/gamerva.h"
#include "../../../common/code_wait.h"
static void Log(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    LogV(fmt, a);
    va_end(a);
}
enum { kTipCheck = 0x1CECAE4, kTipTick = 0x1CECB24, kTipCallee = 0x283950 };
static int g_have = 0;
static int TtInstall() {  // the real one looks all of them up here and gives up for good when one is missing
    g_have = (Grva(kTipCheck) ? 1 : 0) + (Grva(kTipTick) ? 1 : 0) + (Grva(kTipCallee) ? 1 : 0);
    if (g_have != 3) g_have = 0;
    return 1;
}
#include "../../../shared/tests/code_ready_old.h"
static const uint32_t kOld[] = {kTipCheck, kTipTick};
static const uint32_t kNeed[] = {kTipCallee, kTipCheck, kTipTick};
#define PLANTED_OLD  // two of the needed ones are the old ones: planted once
#define FOUND_BY_MOD g_have
#define FORGET (g_have = 0)
#include "../../../shared/tests/code_ready_gr.h"
