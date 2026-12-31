// menu_start.h - starts the menu and everything that is drawn with it: the menu, the overlay, typing with a controller, the
// PlayStation pad filter, and the update notice. One call from the DLL they are built into; nothing here names that DLL.
#pragma once
#include <cstddef>
#include <cstdint>
struct Nioh3CoreApi;

namespace menustart {

struct StartInfo {  // everything is copied
    const Nioh3CoreApi* core = nullptr;
    const char* owner = nullptr;                  // short name of the DLL this is built into; valid for the session
    const char* version = nullptr;                // the installed release, for the update notice; valid for the session
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* menuIniPath = nullptr;         // Nioh3Menu.ini
    uint8_t* base = nullptr;                      // Nioh3.exe
    bool knownBuild = false;
};

// In Nioh3Mod_Init: the "menustate" and "overlay" services, before any other mod starts. false = refused.
bool PublishServices(const Nioh3CoreApi* core);
void Start(const StartInfo& in);  // once, after gamerva::Verify; returns at once
void Detach();                    // from DllMain: gives the game its time back if the menu holds it

}  // namespace menustart
