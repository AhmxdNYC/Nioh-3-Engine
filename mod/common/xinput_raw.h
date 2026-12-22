// xinput_raw.h (Nioh3Training) - XInputGetState straight from xinput1_4.dll (else xinput1_3.dll), not through the game's IAT slot, so the
// mod menu's pad mask does not hide the real pad from our readers (rewrite M7: was the same lazy loader in 6 frame/style meter functions).
// Loaded once on first use; a missing dll is not retried. Two threads racing the first call both load the same module (LoadLibrary is
// thread safe), and `tried` is published after the pointer.
#pragma once
#include <windows.h>
#include "../controller_features.h"  // human 2026-12-13 [General] ControllerFeatures = 0: no controller reads (null = no pad)
typedef DWORD (WINAPI *N3XInputGetStateFn)(DWORD, void*);
static N3XInputGetStateFn N3XInputRaw(void) {
    static N3XInputGetStateFn fn; static volatile LONG tried;
    if (!tried) {
        HMODULE x = LoadLibraryA("xinput1_4.dll"); if (!x) x = LoadLibraryA("xinput1_3.dll");
        fn = x ? (N3XInputGetStateFn)(ControllerFeaturesOn() ? (void*)GetProcAddress(x, "XInputGetState") : 0) : 0;
        MemoryBarrier(); tried = 1;
    }
    return fn;
}
