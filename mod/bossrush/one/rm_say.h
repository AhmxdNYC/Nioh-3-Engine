// rm_say.h - what the player and the log are told: the clock, the toast and the last result line.
// Owns: the toast, the last result and their lock. Any thread.
#pragma once
#include "rm_base.h"

namespace addon {
namespace rematch {

ULONGLONG Ms();
void ToastF(uint32_t color, ULONGLONG ms, const char* fmt, ...);
void Result(const char* fmt, ...);
void LastResult(char* out, size_t n);
}  // namespace rematch
}  // namespace addon
