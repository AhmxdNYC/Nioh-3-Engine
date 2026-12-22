// ef_rows_up.h - Engine Fix's own rows (src/ef_rows*.cpp, linked next to the test) in the real menu: included after
// menu.cpp; the stand-in Core must be loaded, and the runner links src/ef_rows*.cpp.
#pragma once
#include "../../shared/ef/row_host.h"
#include "../src/ef_fgstate.h"
namespace efrows { void Start(const RowHost&); }
namespace fgstate {
inline Status g_status;
Status Read(const uint8_t*) { return g_status; }
}
inline efrows::RowHost g_rowHost;  // what Engine Fix hands to its rows; a test fills it before EngineFixRowsUp
// Publishes them and waits until the menu has found them (it looks once a second). The menu's log, ini, image and version are theirs too.
inline bool EngineFixRowsUp() {
    using namespace menu;
    g_rowHost.log = g_host.log;
    g_rowHost.iniPath = g_host.iniPath;
    g_rowHost.base = g_host.base;
    g_rowHost.knownBuild = g_host.knownBuild;
    efrows::Start(g_rowHost);
    for (int i = 0; i < 600 && !secs::AtPlace(kLat); ++i) {
        Sleep(50);
        modtabs::Ensure();
        secs::Discover(modtabs::g_names);
        secs::RefreshAll();
    }
    return secs::AtPlace(kLat) != nullptr;
}
// A row of Engine Fix's section -> the menu's row whose place it has, any other row unchanged.
inline int InPlace(int id) {
    using namespace menu;
    int slot = -1, seat = -1;
    if (!seccalc::Decode(kSectionRowFirst, id, slot, seat) || !secs::ModOf(slot) || strcmp(secs::ModOf(slot), "EngineFix")) return id;
    return secs::HostId(id) >= 0 ? secs::HostId(id) : id;
}
