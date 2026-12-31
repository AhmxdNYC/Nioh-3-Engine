// ef_status.h - what Engine Fix tells the player through the menu and the overlay ("overlay" service, ef_status; shared/abi/efstatus_abi.h): its
// patch groups, for the startup popup, and the note about the game's version, for the menu's corner.
#pragma once

struct Nioh3CoreApi;

namespace efstatus {

struct Info {
    const Nioh3CoreApi* core = nullptr;           // Core v4, null = none
    void (*log)(const char* fmt, ...) = nullptr;
    const char* version = "";                     // the texts are copied
    int applied = 0, skipped = 0;                 // patch groups
    const char* skippedNames = "";
    bool vrr = false;                             // VRR group applied
};
void Publish(const Info& info);       // once, after the patches
void SetGameNote(const char* text);   // "" or null = none; any thread, before and after Publish; copied

}  // namespace efstatus
