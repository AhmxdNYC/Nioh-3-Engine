// code_ready_test.cpp - Soul Cores looks its sites up once all of the game's code is unpacked (shared/code_ready.h). Built by
// run_code_ready.py.
#include "../../shared/tests/code_ready_image.h"
#include <intrin.h>
#include <unordered_map>
// Everything the test reads is there: no exception to catch (clang can not build this file's __try with a return in it).
#define __try if (true)
#define __except(x) else if (x)
#include "sc_sites.cpp"  // of the mod under test
namespace addon {
void Log(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    LogV(fmt, a);
    va_end(a);
}
bool Copy(void* dst, uint64_t src, size_t n) {
    memcpy(dst, (const void*)src, n);
    return true;
}
Image g_img;
}  // namespace addon
static const char* const kOld[] = {"fn:HasSkill", "chk:AttackCancelGate", "chk:SetPos_tail_a"};
static const char* const kNeed[] = {"g:Inventory", "g:DataDb", "ScProbe_23CBF9C", "ScProbe_GSpiritWork"};
static const char* const kGoneGroup = "SC";
#include "../../shared/tests/code_ready_sites.h"
