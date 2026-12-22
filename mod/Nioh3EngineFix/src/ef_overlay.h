// ef_overlay.h - Engine Fix's side of the overlay (mod/overlay, which knows no Engine Fix source): hands it the menu, and publishes what
// the startup popup says about Engine Fix (shared/abi/efstatus_abi.h).
#pragma once
#include <cstdint>

struct Nioh3CoreApi;

namespace efoverlay {

struct StartInfo {
    const Nioh3CoreApi* core = nullptr;           // Core v4, null = none
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* iniPath = nullptr;             // Nioh3Menu.ini
    uint8_t* base = nullptr;                      // Nioh3.exe image base
    bool knownBuild = false;
    const char* version = "";                     // the texts are copied
    int applied = 0, skipped = 0;                 // patch groups
    const char* skippedNames = "";
    bool vrr = false;                             // VRR group applied
};
// After the patches and menu::Configure (the overlay asks whether the menu is wanted). Returns at once.
void Start(const StartInfo& info);

}  // namespace efoverlay
