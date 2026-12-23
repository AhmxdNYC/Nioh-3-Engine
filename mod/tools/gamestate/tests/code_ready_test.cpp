// code_ready_test.cpp - the GameState tool looks for its places in the game's code once all of it is unpacked (shared/code_ready.h).
// Built by run_code_ready.py.
#include "../../../shared/tests/code_ready_image.h"
#include "../../../common/gamerva.h"
#include "../../../common/code_wait.h"
static void Log(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    LogV(fmt, a);
    va_end(a);
}
#include "gamestate_calc.h"
#include "gamestate_sites.h"
#define SetThreadPriority(...) ((void)0)
#define N3_LOG_WARN 0
#define N3_LOG_INFO 0
#define Log(level, ...) (Log)(__VA_ARGS__)
static int g_n[GSS_N];
static uint32_t UseSites(const uintptr_t*) { return 0; }
static void LogSearch(uint32_t, const int* n, unsigned, const char* = nullptr) { memcpy(g_n, n, sizeof g_n); }
#include "wait_helpers.inc"  // FindSite, GrLog

static int Needed() { return GSS_N; }
static void PlantNeeds() {  // half of the places are in the first part of the code, half in the last
    for (int i = 0; i < GSS_N; ++i) Plant((i & 1 ? 0x2A0123 : 0x40123) + 0x10000 * i, kGsSites[i].pat);
}
static void StartMod() {
    void* const arg = nullptr;
#include "wait_decrypted.inc"
}
static void Start() {
    memset(g_n, 0, sizeof g_n);
    GrInit(g_base, GrLog);
    StartMod();
}
static int Found() {
    int have = 0;
    for (int n : g_n) have += n == 1;
    return have;
}
static void CheckMod(const char* what, const char* wantWhy) {  // the one line about the wait
    CHECK((g_log.find("code decrypted after ") != std::string::npos) == !wantWhy);
    CHECK(!wantWhy || g_log.find(wantWhy) != std::string::npos);
}
