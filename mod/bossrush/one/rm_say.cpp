// rm_say.cpp - what the player and the log are told: the clock, the toast and the last result line.
#include "rm_say.h"

namespace addon {
namespace rematch {
ULONGLONG Ms() { return GetTickCount64(); }
namespace {
// ---- toast + last result (any thread) ----
SRWLOCK g_lock = SRWLOCK_INIT;
char g_toast[160] = "", g_last[200] = "none";
uint32_t g_toastColor = cWhite;
ULONGLONG g_toastUntil = 0;
}  // namespace
void ToastF(uint32_t color, ULONGLONG ms, const char* fmt, ...) {
    char b[160];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof(b), fmt, a);
    va_end(a);
    AcquireSRWLockExclusive(&g_lock);
    memcpy(g_toast, b, sizeof(b));
    g_toastColor = color;
    g_toastUntil = Ms() + ms;
    ReleaseSRWLockExclusive(&g_lock);
}
void Result(const char* fmt, ...) {
    char b[200];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof(b), fmt, a);
    va_end(a);
    AcquireSRWLockExclusive(&g_lock);
    memcpy(g_last, b, sizeof(b));
    ReleaseSRWLockExclusive(&g_lock);
}
void LastResult(char* out, size_t n) {  // n = at most the size of g_last
    AcquireSRWLockShared(&g_lock);
    memcpy(out, g_last, n);
    ReleaseSRWLockShared(&g_lock);
}

bool Toast(char* buf, size_t n, uint32_t& color) {
    bool on = false;
    AcquireSRWLockShared(&g_lock);
    if (g_toast[0] && Ms() < g_toastUntil) {
        snprintf(buf, n, "%s", g_toast);
        color = g_toastColor;
        on = true;
    }
    ReleaseSRWLockShared(&g_lock);
    return on;
}
}  // namespace rematch
}  // namespace addon
