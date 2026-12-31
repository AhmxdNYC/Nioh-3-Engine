// code_ready_test.cpp - Boss Rematch looks its sites up once all of the game's code is unpacked (shared/code_ready.h). Built by
// run_code_ready.py.
#include "../../shared/tests/code_ready_image.h"
#include <intrin.h>
#include <unordered_map>
// Everything the test reads is there: no exception to catch (clang can not build this file's __try with a return in it).
#define __try if (true)
#define __except(x) else if (x)
#include "sites.cpp"  // of the mod under test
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
int IniInt(const wchar_t*, const wchar_t*, int def) { return def; }
int N3Abort_Install(const void*, const char*, void (*)(const char*, ...)) { return 1; }  // the start code sets the crash note up first (shared/n3abort.h)
}  // namespace addon
static const char* const kOld[] = {"PerFrameTickCall", "fn:MissionRequestById", "chk:EmakiRecordGet_0x34"};
static const char* const kNeed[] = {"g:MissionMgr", "g:DataDb", "MissionLoadStep", "GameClearRewardGrant"};
static const char* const kGoneGroup = "INV";
#include "../../shared/tests/code_ready_sites.h"
