// menu_overlay.h - starts the overlay (mod/overlay, which knows no menu source) with the menu in it.
#pragma once
#include <cstdint>

struct Nioh3CoreApi;
struct N3EfStatus;

namespace menuoverlay {

struct StartInfo {
    const Nioh3CoreApi* core = nullptr;           // Core v4, null = none
    void (*log)(const char* fmt, ...) = nullptr;
    const char* owner = nullptr;                  // short name of the DLL this is built into; valid for the session
    const wchar_t* iniPath = nullptr;             // Nioh3Menu.ini
    uint8_t* base = nullptr;                      // Nioh3.exe image base
    bool knownBuild = false;
};
void Bind();  // menu::g_overlay = the overlay's functions. Before the services are published.
const N3EfStatus* EfStatus();  // what Engine Fix handed over (shared/abi/efstatus_abi.h), null = nothing
// After menu::Configure: the overlay asks whether the menu is wanted. Copies everything, returns at once.
void Start(const StartInfo& info);

}  // namespace menuoverlay
