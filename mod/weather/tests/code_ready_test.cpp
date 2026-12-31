// code_ready_test.cpp - Weather starts once all of the game's code is unpacked (shared/code_ready.h). Built by run_code_ready.py.
#include "../../shared/tests/code_ready_image.h"
#include "../../common/gamerva.h"
#include "../../common/code_wait.h"
static void Log(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    LogV(fmt, a);
    va_end(a);
}
static void WxBootstrapIni() {}
volatile LONG g_wx_tod, g_wx_preset;  // no sky chosen (older versions read them here)
#include "../../shared/tests/code_ready_old.h"
static const uint32_t kOld[] = {0x39B67D, 0x39BEA4};
// the sky manager, the event-scene check
static const uint32_t kNeed[] = {0x4751490, 0xDA7C0};
#include "../../shared/tests/code_ready_gr.h"
