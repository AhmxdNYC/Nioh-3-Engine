// extra_weapons_menu.h - Player > Extra weapon slots (branch extra-weapons, 2026-12-04). Included inside the rematch UI namespace before
// sub_pages_menu.h. Nioh3ExtraWeapons.dll does the work (extra_weapons_game.h, exports Nioh3ExtraWeapons_Ew*; TASK #197465); these rows only
// read its snapshot and send one setting / one ring edit at a time. No Nioh3ExtraWeapons.dll (mod off or not installed): the page is not listed.
#include "../training/extra_weapons.h"
void* EwExport(const char* name) {
    HMODULE m = GetModuleHandleA("Nioh3ExtraWeapons.dll");
    if (!m) m = N3ModA("Nioh3ExtraWeapons");
    return m ? (void*)GetProcAddress(m, name) : nullptr;
}
constexpr int uWeapons = 970;
constexpr int kItEwOn = 0xF4000, kItEwStyle = 0xF4001, kItEwCtrl = 0xF4002, kItEwPosBase = 0xF4010;  // + ring position 0..2 (0 / 1 = the game slots, shown only; 2 = the extra weapon)
bool IsEwItem(int item) { return item == kItEwOn || item == kItEwStyle || item == kItEwCtrl || (item >= kItEwPosBase && item < kItEwPosBase + EW_MAXPOS); }
bool EwAvailable() { return EwExport("Nioh3ExtraWeapons_EwSnapshot") && EwExport("Nioh3ExtraWeapons_EwSet") && EwExport("Nioh3ExtraWeapons_EwSetRing"); }
int g_ewStyle = -1;                 // style whose list the page shows (-1 = follow the current style once)
uint32_t g_ewPick[2][EW_MAXPOS];    // picker position per row (EW_NONE = '(empty)'); valid while g_ewPicking bit is set
unsigned g_ewPicking[2];            // bit p = row p has a pick that is not applied yet
EwSnap g_ewSnap;
bool EwRead(bool fresh = false) {  // one copy per 100 ms for all rows of the page
    static DWORD last; static bool okLast;
    const DWORD now = GetTickCount();
    if (!fresh && last && now - last < 100) return okLast;
    last = now;
    using F = int (*)(EwSnap*, int);
    const auto f = (F)EwExport("Nioh3ExtraWeapons_EwSnapshot");
    if (!f || f(&g_ewSnap, (int)sizeof g_ewSnap) != 1) g_ewSnap.ok = 0;
    okLast = g_ewSnap.ok == 1;
    return okLast;
}
int EwGet(int what) { using F = int (*)(int); const auto f = (F)EwExport("Nioh3ExtraWeapons_EwGet"); return f ? f(what) : -1; }
int EwSet(int what, int v) { using F = int (*)(int, int); const auto f = (F)EwExport("Nioh3ExtraWeapons_EwSet"); return f ? f(what, v) : -1; }
void EwWeaponName(uint16_t id, char* b, size_t n) {
    using F = int (*)(int, char*, int);
    const auto f = (F)EwExport("Nioh3ExtraWeapons_EwName");
    if (!id) { snprintf(b, n, "(empty)"); return; }
    if (!f || f(id, b, (int)n) != 1 || !b[0]) snprintf(b, n, "Weapon %X", id);
}
void EwPickName(int s, uint32_t idx, uint16_t id, char* b, size_t n) {  // name, plus the bag number when you own two of the same weapon
    EwWeaponName(id, b, n);
    if (!id || idx == EW_NONE) return;
    int same = 0;
    for (int i = 0; i < g_ewSnap.nown[s] && i < EW_MAXOWN; ++i) same += g_ewSnap.ownId[s][i] == id;
    if (same > 1) { const size_t l = strlen(b); snprintf(b + l, l < n ? n - l : 0, " #%u", (unsigned)idx); }
}
uint16_t EwOwnId(int s, uint32_t idx) {
    for (int i = 0; i < g_ewSnap.nown[s] && i < EW_MAXOWN; ++i) if (g_ewSnap.own[s][i] == idx) return g_ewSnap.ownId[s][i];
    return 0;
}
int EwShownStyle() {
    if (g_ewStyle < 0 && g_ewSnap.ok && (g_ewSnap.style == 0 || g_ewSnap.style == 1)) g_ewStyle = g_ewSnap.style;
    return g_ewStyle < 0 ? 0 : g_ewStyle;
}
template <class Add> void EwAddRows(Add&& add) {
    add(kItEwOn);
    add(kItEwCtrl);
    add(kItEwStyle);
    for (int p = 0; p < EW_MAXPOS; ++p) add(kItEwPosBase + p);
}
bool EwChange(int item, int dir) {  // dir 0 = A
    if (!IsEwItem(item)) return false;
    EwRead(true);
    if (item == kItEwOn) {
        const int cur = EwGet(0), v = dir > 0 ? 1 : dir < 0 ? 0 : !(cur > 0);
        const int now = EwSet(0, v);
        Log("Rematch: menu Extra weapon slots %s", now > 0 ? "ON" : "OFF");
        if (now > 0) snprintf(g_msg, sizeof g_msg, "Extra weapon slots ON. Pick your extra weapon below; the game's own weapon swap then cycles weapon 1 -> 2 -> 3. Saved.");
        else snprintf(g_msg, sizeof g_msg, "Extra weapon slots OFF. Weapons 1 and 2 go back into the game's two slots when you close the menu. Saved.");
        return true;
    }
    if (item == kItEwCtrl) {  // human 2026-12-06: Cycle (the game's swap 1 -> 2 -> 3) or Direct (R1 / RB + d-pad up = weapon 3)
        const int now = EwSet(3, !(EwGet(3) > 0));
        Log("Rematch: menu Extra weapon slots control %s", now > 0 ? "Direct" : "Cycle");
        if (now > 0) snprintf(g_msg, sizeof g_msg, "Direct: the game's weapon swap goes between weapons 1 and 2; R1 / RB + d-pad up goes straight to weapon 3 (again: back). Saved.");
        else snprintf(g_msg, sizeof g_msg, "Cycle: the game's weapon swap goes 1 -> 2 -> 3 -> 1. Saved.");
        return true;
    }
    const int s = EwShownStyle();
    if (item == kItEwStyle) {
        g_ewStyle = s ^ 1; g_msg[0] = 0;
        return true;
    }
    const int p = item - kItEwPosBase;
    if (!g_ewSnap.ok) { snprintf(g_msg, sizeof g_msg, "Load a save first: the weapon list is read from your inventory."); return true; }
    if (p < 2) { snprintf(g_msg, sizeof g_msg, "Weapons 1 and 2 are your two game slots: change them in the game's equipment menu."); return true; }
    if (dir) {
        const uint32_t cur = (g_ewPicking[s] >> p & 1) ? g_ewPick[s][p] : g_ewSnap.ringIdx[s][p];
        g_ewPick[s][p] = EwPickStep(cur, dir, g_ewSnap.own[s], g_ewSnap.nown[s], g_ewSnap.ringIdx[s], p);
        g_ewPicking[s] |= 1u << p; g_msg[0] = 0;
        return true;
    }
    if (!(g_ewPicking[s] >> p & 1)) { snprintf(g_msg, sizeof g_msg, "Pick a weapon with Left / Right first, then A."); return true; }
    using R = int (*)(int, int, int);
    const auto set = (R)EwExport("Nioh3ExtraWeapons_EwSetRing");
    const uint32_t pick = g_ewPick[s][p];
    const int q = set ? set(s, p, pick == EW_NONE ? -1 : (int)pick) : -1;
    if (q == 1) g_ewPicking[s] &= ~(1u << p);
    char nm[EW_NAME + 8]; EwPickName(s, pick, pick == EW_NONE ? 0 : EwOwnId(s, pick), nm, sizeof nm);
    Log("Rematch: menu Extra weapon slots %s weapon %d = %s (bag %d) -> %d", EwStyleName(s), p + 1, nm, pick == EW_NONE ? -1 : (int)pick, q);
    if (q == 1) snprintf(g_msg, sizeof g_msg, "%s extra weapon: %s. Saved.", EwStyleName(s), nm);
    else snprintf(g_msg, sizeof g_msg, "Busy, try again in a moment.");
    return true;
}
bool EwRowText(int item, bool sel, const char* mk, char* buf, size_t n, uint32_t* color) {
    if (!IsEwItem(item)) return false;
    const bool ok = EwRead();
    if (item == kItEwOn) {
        const int on = EwGet(0), st = EwGet(2);
        snprintf(buf, n, "%s Extra weapon slots: %s%s   A / Left / Right", mk, on > 0 ? "ON" : "OFF", st < 0 ? " (off: game code differs, see Nioh3Training.log)" : "");
        *color = sel ? cWhite : st < 0 ? cDim : on > 0 ? cGreen : cGray;
        return true;
    }
    if (item == kItEwCtrl) {
        const int c = EwGet(3);
        snprintf(buf, n, "%s Swap control: %s   A / Left / Right", mk, c > 0 ? "Direct (R1 / RB + up = weapon 3)" : c == 0 ? "Cycle (weapon swap 1 -> 2 -> 3)" : "(update Nioh3Training)");
        *color = sel ? cWhite : c < 0 ? cDim : cGray;
        return true;
    }
    const int s = EwShownStyle();
    if (item == kItEwStyle) {
        snprintf(buf, n, "%s List for: %s%s   Left / Right", mk, EwStyleName(s), ok && g_ewSnap.style == s ? " (your style now)" : "");
        *color = sel ? cWhite : cGray;
        return true;
    }
    const int p = item - kItEwPosBase;
    if (!ok) { snprintf(buf, n, "%s Weapon %d: (load a save)", mk, p + 1); *color = cDim; return true; }
    char nm[EW_NAME + 8], tag[48] = "";
    const uint32_t idx = g_ewSnap.ringIdx[s][p];
    const uint8_t st = g_ewSnap.ringState[s][p];
    if (g_ewPicking[s] >> p & 1) {
        const uint32_t pk = g_ewPick[s][p];
        EwPickName(s, pk, pk == EW_NONE ? 0 : EwOwnId(s, pk), nm, sizeof nm);
        snprintf(buf, n, "%s Weapon %d (extra): -> %s   A: set, Left / Right: pick", mk, p + 1, nm);
        *color = sel ? cWhite : cYellow;
        return true;
    }
    EwPickName(s, idx, g_ewSnap.ringId[s][p], nm, sizeof nm);
    if (st == EW_ST_MISSING) snprintf(tag, sizeof tag, "  (not in your inventory)");
    else if (st == EW_ST_BAD) snprintf(tag, sizeof tag, "  (not a %s weapon)", EwStyleName(s));
    else if (st == EW_ST_SKIP) snprintf(tag, sizeof tag, "  (could not be equipped: pick again)");
    else if (st == EW_ST_OK && g_ewSnap.style == s && g_ewSnap.active >= 0 && g_ewSnap.nat[s][g_ewSnap.active] == idx) snprintf(tag, sizeof tag, "  (in your hands)");
    else if (st == EW_ST_OK && (g_ewSnap.nat[s][0] == idx || g_ewSnap.nat[s][1] == idx)) snprintf(tag, sizeof tag, "  (in a game slot)");
    snprintf(buf, n, "%s Weapon %d%s: %s%s%s", mk, p + 1, p < 2 ? " (game slot)" : " (extra)", st == EW_ST_EMPTY ? (p < 2 ? "(seen when ON)" : "(empty)") : nm, tag, p < 2 ? "" : "   Left / Right: pick");
    *color = sel ? cWhite : p < 2 ? cDim : st == EW_ST_OK ? cGray : st == EW_ST_EMPTY ? cDim : cYellow;
    return true;
}
const char* EwFooter(int item) {
    if (item == kItEwOn)
        return "ON: the game's own weapon swap cycles three weapons per style: 1 -> 2 -> 3 -> 1 (right after a swap, the weapon you put away "
               "is replaced by the next one). The swap button itself is not changed. Solo only. OFF (default): weapons 1 and 2 come back. Saved.";
    if (item == kItEwCtrl)
        return "Cycle (default): the game's weapon swap goes 1 -> 2 -> 3 -> 1. Direct: the game's weapon swap goes between weapons 1 and 2, and "
               "R1 / RB + d-pad up goes straight to weapon 3 with the game's swap; press it again to go back. Saved.";
    if (item == kItEwStyle) return "Which list the rows below show: Samurai or Ninja. Each style has its own weapons; a weapon must be usable in that style.";
    if (item >= kItEwPosBase && item < kItEwPosBase + EW_MAXPOS)
        return "Weapons 1 / 2: your two game slots (change them in the game's equipment menu). Weapon 3: Left / Right picks one of your weapons "
               "(or empty), A sets it. Changing a weapon in the game's equipment menu while it is in your hands also updates its place here.";
    return nullptr;
}
void EwPageReset() { EwSet(0, 0); EwSet(3, 0); for (auto& b : g_ewPicking) b = 0; }  // Reset to defaults: feature OFF; your weapon list stays
