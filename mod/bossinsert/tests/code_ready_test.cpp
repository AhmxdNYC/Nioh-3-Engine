// code_ready_test.cpp - Boss Insert starts once all of the game's code is unpacked (shared/code_ready.h). Built by run_code_ready.py.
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
static const uint32_t kOld[] = {0x47514D0, 0x45B9E58};
// its lowest and its two highest addresses, the shared table's last one
static const uint32_t kNeed[] = {0xD8D90, 0x1325620, 0x1C0B120, 0x2906098};
#include "../../shared/tests/code_ready_gr.h"
