// ef_live.h - [Tuning] values that change while the game runs (LiveCtl, the menu, a profiler).
#pragma once
#include <cstddef>

namespace eflive {

// true = one of our keys took the value; reply says what happened
bool Tuning(const char* key, const char* val, char* reply, size_t n);

}  // namespace eflive
