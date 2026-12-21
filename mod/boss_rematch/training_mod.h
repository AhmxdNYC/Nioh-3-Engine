#pragma once
// One lookup for Training. The shipped file is Nioh3Training.asi at the game root.
// Layout 2 is Mods/Training/Nioh3Training.dll. The asi wins when both are loaded.
#include <windows.h>
#include "../shared/n3modules.h"  // N3ModA/W: module .dll first, then the layout-1 root .asi (TASK #197037)
inline HMODULE TrainingModule() {
    if (HMODULE m = N3ModW(L"Nioh3Training")) return m;
    return GetModuleHandleW(L"Nioh3Training.dll");
}
