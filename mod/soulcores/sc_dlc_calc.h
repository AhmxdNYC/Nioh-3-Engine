// sc_dlc_calc.h - pure DLC lock rules for the soul core lists (tools plan S25). Same rules as Boss Rematch's rematch_core.h
// DlcLockItem / DlcLockCore (that file is not compiled into this DLL). Tests: tests/sc_dlc_calc_test.cpp.
// owns8 / owns9 = System::HasDLC1 / HasDLC2 (bitset index 8 / 9): 1 owned, 0 not owned, -1 unreadable. An unreadable check
// never invents a lock.
#pragma once

inline const char* sc_dlc_row_name() { return "BUY DLC SUPPORT TEAM NINJA"; }
// Item master flags (+0x186 IsDLC1, +0x187 IsDLC2)
inline const char* sc_dlc_lock_item(bool isDlc1, int owns8, bool isDlc2, int owns9) {
    if (isDlc1 && owns8 == 0) return "Buy DLC support Team Ninja!";
    if (isDlc2 && owns9 == 0) return "Buy DLC support Team Ninja!";
    return nullptr;
}
// A core locks only when every linked arena mission is DLC-only (era 8 / 9) and the player owns none of those DLCs.
inline const char* sc_dlc_lock_core(const int* eras, int n, int owns8, int owns9) {
    if (!eras || n <= 0) return nullptr;
    bool has8 = false, has9 = false;
    for (int i = 0; i < n; ++i) {
        if (eras[i] == 8) has8 = true;
        else if (eras[i] == 9) has9 = true;
        else return nullptr;
    }
    if (!has8 && !has9) return nullptr;
    if (has8 && owns8 != 0) return nullptr;
    if (has9 && owns9 != 0) return nullptr;
    return "Buy DLC support Team Ninja!";
}
