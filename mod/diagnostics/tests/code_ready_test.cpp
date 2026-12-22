// code_ready_test.cpp - Diagnostics starts once all of the game's code is unpacked (shared/code_ready.h). Built by run_code_ready.py.
#include "../dg_scan.h"
#include "../rvas_gen.h"
namespace dg { void LogFlush() {} }
// the level-load flag, the stage state, the highest place: looked up once right after the wait
static const uint32_t kNeed[] = {0x4759910, 0x45B9E58, 0x2F0D774};
#define VERIFY 0
#include "../../shared/tests/code_ready_body.h"
