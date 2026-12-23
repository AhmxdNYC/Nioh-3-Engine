// code_ready_test.cpp - Enemy AI starts once all of the game's code is unpacked (shared/code_ready.h). Built by run_code_ready.py.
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
static const uint32_t kOld[] = {0x9BACFC, 0x2757A8};
// the addresses of its hooks that older versions did not wait for
static const uint32_t kNeed[] = {0xA83D4, 0x8DCA20, 0x35F158};
#include "../../shared/tests/code_ready_gr.h"
