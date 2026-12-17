// extra_weapons_menu.h - Player > Extra weapon slots (branch extra-weapons, 2026-12-04). Included inside the rematch UI namespace before
// sub_pages_menu.h. Nioh3Training.asi does the work (extra_weapons_game.h, exports Nioh3Training_Ew*); these rows only read its snapshot
// and send one setting / one ring edit at a time. Older Nioh3Training.asi (no exports): the page is not listed.
#include "../../Nioh3Training/src/extra_weapons.h"
#include "../../Nioh3Training/src/moveset_swap.h"
#include "../../Nioh3Training/src/custom_weapon.h"
constexpr int uWeapons = 970;
constexpr int kItEwOn = 0xF4000, kItEwStyle = 0xF4001, kItEwCtrl = 0xF4002, kItEwDup = 0xF4003, kItEwMsOn = 0xF4004, kItEwMs = 0xF4005, kItCwOn = 0xF4006, kItCwGive = 0xF4007, kItCwMoves = 0xF4008, kItEwPosBase = 0xF4010;  // + ring position 0..2 (0 / 1 = the game slots, shown only; 2 = the extra weapon)
bool IsEwItem(int item) { return item == kItEwOn || item == kItEwStyle || item == kItEwCtrl || item == kItEwDup || item == kItEwMsOn || item == kItEwMs || item == kItCwOn || item == kItCwGive || item == kItCwMoves || (item >= kItEwPosBase && item < kItEwPosBase + EW_MAXPOS); }
bool EwAvailable() { return TrainingExport("Nioh3Training_EwSnapshot") && TrainingExport("Nioh3Training_EwSet") && TrainingExport("Nioh3Training_EwSetRing"); }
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
    const auto f = (F)TrainingExport("Nioh3Training_EwSnapshot");
    if (!f || f(&g_ewSnap, (int)sizeof g_ewSnap) != 1) g_ewSnap.ok = 0;
    okLast = g_ewSnap.ok == 1;
    return okLast;
}
int EwGet(int what) { using F = int (*)(int); const auto f = (F)TrainingExport("Nioh3Training_EwGet"); return f ? f(what) : -1; }
int EwSet(int what, int v) { using F = int (*)(int, int); const auto f = (F)TrainingExport("Nioh3Training_EwSet"); return f ? f(what, v) : -1; }
void EwWeaponName(uint16_t id, char* b, size_t n) {
    using F = int (*)(int, char*, int);
    const auto f = (F)TrainingExport("Nioh3Training_EwName");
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
// other ring position (shown) that holds bag record idx, except position p (-1 = none): the same weapon picked twice
int EwSamePos(int s, int p, uint32_t idx) {
    if (idx == EW_NONE) return -1;
    for (int q = 0; q < EW_MAXPOS; ++q) if (q != p && g_ewSnap.ringIdx[s][q] == idx) return q;
    return -1;
}
int EwShownStyle() {
    if (g_ewStyle < 0 && g_ewSnap.ok && (g_ewSnap.style == 0 || g_ewSnap.style == 1)) g_ewStyle = g_ewSnap.style;
    return g_ewStyle < 0 ? 0 : g_ewStyle;
}
// ---- Duplicate weapon (2026-12-16): a real second copy in the bag, made by Nioh3Training on the game thread (Nioh3Training_EwDuplicate)
bool EwDupAvailable() { return TrainingExport("Nioh3Training_EwDuplicate") && TrainingExport("Nioh3Training_EwDupState"); }
uint32_t g_ewDupPick[2] = {EW_NONE, EW_NONE};  // weapon (bag index) the Duplicate row acts on, per shown style
unsigned g_ewDupPicked;                         // bit s = g_ewDupPick[s] was chosen on the row (else it follows weapon 3)
uint32_t g_ewDupArm = EW_NONE; DWORD g_ewDupArmT;  // first A: armed for this bag index (second A within 8 s duplicates it)
int g_ewDupSeen = -1;                           // Nioh3Training_EwDupState sequence already shown
int EwDupState(int* ok, int* pending, int* avail, char* text, int cap) {
    using F = int (*)(int*, int*, int*, char*, int);
    const auto f = (F)TrainingExport("Nioh3Training_EwDupState");
    *ok = *pending = 0; *avail = -1; if (cap > 0) text[0] = 0;
    return f ? f(ok, pending, avail, text, cap) : -1;
}
uint32_t EwDupTarget(int s) {  // the weapon the Duplicate row acts on: picked on the row, else weapon 3 (its pick while picking)
    if (g_ewDupPicked >> s & 1) return g_ewDupPick[s];
    if (g_ewPicking[s] >> 2 & 1) return g_ewPick[s][2];
    return g_ewSnap.ringState[s][2] == EW_ST_OK ? g_ewSnap.ringIdx[s][2] : EW_NONE;
}
bool EwDupChange(int s, int dir) {
    if (!g_ewSnap.ok) { snprintf(g_msg, sizeof g_msg, "Load a save first: the weapon list is read from your inventory."); return true; }
    const uint32_t cur = EwDupTarget(s);
    if (dir) {
        g_ewDupPick[s] = EwPickStep(cur, dir, g_ewSnap.own[s], g_ewSnap.nown[s] < EW_MAXOWN ? g_ewSnap.nown[s] : EW_MAXOWN);
        g_ewDupPicked |= 1u << s; g_ewDupArm = EW_NONE; g_msg[0] = 0;
        return true;
    }
    int ok, pend, avail; char t[8]; EwDupState(&ok, &pend, &avail, t, sizeof t);
    if (avail < 0) { snprintf(g_msg, sizeof g_msg, "Duplicate is off for this session (game code differs): see Nioh3Training.log."); return true; }
    if (pend) { snprintf(g_msg, sizeof g_msg, "Busy: the last Duplicate is still running."); return true; }
    if (cur == EW_NONE) { snprintf(g_msg, sizeof g_msg, "Pick the weapon to duplicate with Left / Right first, then A."); return true; }
    char nm[EW_NAME + 8]; EwPickName(s, cur, EwOwnId(s, cur), nm, sizeof nm);
    const DWORD now = GetTickCount();
    if (g_ewDupArm != cur || now - g_ewDupArmT > 8000) {  // the confirm prompt
        g_ewDupArm = cur; g_ewDupArmT = now;
        snprintf(g_msg, sizeof g_msg, "Duplicate %s (bag %u)? A second copy is added to your inventory and kept in your save. A again to confirm.", nm, (unsigned)cur);
        return true;
    }
    g_ewDupArm = EW_NONE;
    using D = int (*)(int);
    const auto dup = (D)TrainingExport("Nioh3Training_EwDuplicate");
    const int q = dup ? dup((int)cur) : -1;
    Log("Rematch: menu Extra weapon slots Duplicate %s (bag %u) -> %d", nm, (unsigned)cur, q);
    snprintf(g_msg, sizeof g_msg, q == 1 ? "Duplicating %s..." : "Busy, try again in a moment.", nm);
    return true;
}
// ---- Weapon moveset swap (2026-12-16): the weapon in your hands plays another weapon type's moves (Nioh3Training_Ms*, moveset_swap_game.h)
bool MsAvailable() { return TrainingExport("Nioh3Training_MsInfo") && TrainingExport("Nioh3Training_MsRequest") && TrainingExport("Nioh3Training_MsSet"); }
MsInfo g_msInfo;
uint32_t g_msPick;            // type picked on the row (0 = none yet); reset when the weapon in hand changes
uint16_t g_msPickItem;
int g_msSeen = -1;
bool MsRead() {
    static DWORD last; static bool okLast;
    const DWORD now = GetTickCount();
    if (last && now - last < 100) return okLast;
    last = now;
    using F = int (*)(MsInfo*, int);
    const auto f = (F)TrainingExport("Nioh3Training_MsInfo");
    if (!f || f(&g_msInfo, (int)sizeof g_msInfo) != 1) { memset(&g_msInfo, 0, sizeof g_msInfo); g_msInfo.status = 1; }
    if (g_msInfo.item != g_msPickItem) { g_msPickItem = g_msInfo.item; g_msPick = 0; }
    okLast = g_msInfo.ok == 1;
    return okLast;
}
int MsGetOn() { using F = int (*)(int); const auto f = (F)TrainingExport("Nioh3Training_MsGet"); return f ? f(0) : -1; }
bool MsLoaded(uint32_t t) { const int i = MsTypeIndex(t); return i >= 0 && (g_msInfo.loadedMask >> i & 1); }
uint32_t MsShownPick() { return g_msPick ? g_msPick : g_msInfo.target ? g_msInfo.target : 0; }
bool MsChange(int item, int dir) {
    MsRead();
    if (item == kItEwMsOn) {
        using S = int (*)(int, int);
        const auto set = (S)TrainingExport("Nioh3Training_MsSet");
        const int cur = MsGetOn(), v = dir > 0 ? 1 : dir < 0 ? 0 : !(cur > 0);
        const int now = set ? set(0, v) : -1;
        Log("Rematch: menu Moveset swap %s", now > 0 ? "ON" : "OFF");
        snprintf(g_msg, sizeof g_msg, now > 0 ? "Moveset swap ON. Pick the moves for the weapon in your hands below. Saved."
                                              : "Moveset swap OFF: every swapped weapon gets its own moves back. Your list is kept. Saved.");
        return true;
    }
    if (!g_msInfo.ok) { snprintf(g_msg, sizeof g_msg, "Load a save and hold a weapon first."); return true; }
    if (dir) {  // Left / Right: the moveset to use ('own' = 0 is one step of the cycle too)
        const uint32_t own = g_msInfo.origType, cur = MsShownPick();
        uint32_t nx = MsTypeStep(cur, dir, own);
        if ((dir > 0 && cur && MsTypeIndex(nx) <= MsTypeIndex(cur)) || (dir < 0 && cur && MsTypeIndex(nx) >= MsTypeIndex(cur))) nx = 0;  // wrapped: 'own moves'
        g_msPick = nx ? nx : 0xFFFFFFFFu; g_msg[0] = 0;
        return true;
    }
    if (MsGetOn() <= 0) { snprintf(g_msg, sizeof g_msg, "Turn Moveset swap ON first (row above)."); return true; }
    const uint32_t pick = MsShownPick() == 0xFFFFFFFFu ? 0 : MsShownPick();
    if (pick && !MsLoaded(pick)) {
        snprintf(g_msg, sizeof g_msg, "The %s moves are not loaded now: equip a %s in another slot (or the other style) first.", MsTypeName(pick), MsTypeName(pick));
        return true;
    }
    using R = int (*)(int, int);
    const auto req = (R)TrainingExport("Nioh3Training_MsRequest");
    const int q = req ? req(-1, (int)pick) : -1;
    Log("Rematch: menu Moveset swap: weapon in hand (item %X) -> %s -> %d", g_msInfo.item, pick ? MsTypeName(pick) : "own", q);
    snprintf(g_msg, sizeof g_msg, q == 1 ? "Working..." : "Busy, try again in a moment.");
    if (q == 1) g_msPick = 0;
    return true;
}
bool MsRowText(int item, bool sel, const char* mk, char* buf, size_t n, uint32_t* color) {
    const bool ok = MsRead();
    if (g_msSeen < 0) g_msSeen = g_msInfo.seq;
    else if (g_msInfo.seq > g_msSeen) { snprintf(g_msg, sizeof g_msg, "%s", g_msInfo.msg); g_msSeen = g_msInfo.seq; }
    if (item == kItEwMsOn) {
        const int on = MsGetOn();
        snprintf(buf, n, "%s Moveset swap: %s%s   A / Left / Right", mk, on > 0 ? "ON" : "OFF", g_msInfo.status < 0 ? " (off: game code differs, see Nioh3Training.log)" : "");
        *color = sel ? cWhite : g_msInfo.status < 0 ? cDim : on > 0 ? cGreen : cGray;
        return true;
    }
    if (!ok) { snprintf(buf, n, "%s Moves of the weapon in hand: (load a save, hold a weapon)", mk); *color = cDim; return true; }
    char nm[EW_NAME + 8]; EwWeaponName(g_msInfo.item, nm, sizeof nm);
    const uint32_t pk = MsShownPick();
    const bool picking = g_msPick != 0 && g_msPick != g_msInfo.target;
    char now[48];
    if (g_msInfo.rowType != g_msInfo.origType) snprintf(now, sizeof now, "%s moves", MsTypeName(g_msInfo.rowType)); else snprintf(now, sizeof now, "own (%s)", MsTypeName(g_msInfo.origType));
    if (picking) snprintf(buf, n, "%s Moves of %s: %s -> %s%s   A: apply, Left / Right: pick", mk, nm, now, pk == 0xFFFFFFFFu ? "own moves" : MsTypeName(pk),
                          pk != 0xFFFFFFFFu && !MsLoaded(pk) ? " (not loaded)" : "");
    else snprintf(buf, n, "%s Moves of %s: %s   Left / Right: pick", mk, nm, now);
    *color = sel ? cWhite : picking ? cYellow : g_msInfo.rowType != g_msInfo.origType ? cGreen : cGray;
    return true;
}
// ---- Custom weapon (2026-12-17, M1 + M2a): a new katana item with its own name and its own moveset pack (Nioh3Training_Cw*, custom_weapon_game.h)
bool CwAvailable() { return TrainingExport("Nioh3Training_CwInfo") && TrainingExport("Nioh3Training_CwSet") && TrainingExport("Nioh3Training_CwRequest") && TrainingExport("Nioh3Training_CwGet"); }
CwInfo g_cwInfo;
int g_cwSeen = -1;
DWORD g_cwArmT;   // first A on 'Give': armed (second A within 8 s gives)
bool CwRead() {
    static DWORD last; static bool okLast;
    const DWORD now = GetTickCount();
    if (last && now - last < 100) return okLast;
    last = now;
    using F = int (*)(CwInfo*, int);
    const auto f = (F)TrainingExport("Nioh3Training_CwInfo");
    if (!f || f(&g_cwInfo, (int)sizeof g_cwInfo) != 1) { memset(&g_cwInfo, 0, sizeof g_cwInfo); g_cwInfo.status = 1; g_cwInfo.owned = -1; }
    okLast = g_cwInfo.size == (int)sizeof g_cwInfo;
    return okLast;
}
int CwGet(int what) { using F = int (*)(int); const auto f = (F)TrainingExport("Nioh3Training_CwGet"); return f ? f(what) : -1; }
int CwSet(int what, int v) { using F = int (*)(int, int); const auto f = (F)TrainingExport("Nioh3Training_CwSet"); return f ? f(what, v) : -1; }
bool CwChange(int item, int dir) {
    CwRead();
    if (item == kItCwOn) {
        const int cur = CwGet(0), v = dir > 0 ? 1 : dir < 0 ? 0 : !(cur > 0);
        const int now = CwSet(0, v);
        Log("Rematch: menu Custom weapon %s", now > 0 ? "ON" : "OFF");
        snprintf(g_msg, sizeof g_msg, now > 0 ? "Custom weapon ON: the custom katana is set up in a moment (see 'Give custom weapon' below). Saved."
                                              : "Custom weapon OFF: the item is the game's plain DUMMY katana again (your copies stay in the bag). Saved.");
        return true;
    }
    if (item == kItCwMoves) {
        const int cur = CwGet(1), v = dir > 0 ? 1 : dir < 0 ? 0 : !(cur > 0);
        const int now = CwSet(1, v);
        Log("Rematch: menu Custom moves %s", now > 0 ? "custom" : "vanilla");
        snprintf(g_msg, sizeof g_msg, now > 0 ? "Custom moves: the custom katana plays from its own moveset pack (for now a copy of the katana moves). Saved."
                                              : "Custom moves: vanilla katana pack. Saved.");
        return true;
    }
    if (dir) return true;  // 'Give': A only
    if (CwGet(0) <= 0) { snprintf(g_msg, sizeof g_msg, "Turn Custom weapon ON first (row above)."); return true; }
    if (!g_cwInfo.patched) { snprintf(g_msg, sizeof g_msg, "The custom weapon is not set up yet (see Nioh3Training.log, 'CUSTOM WEAPON')."); return true; }
    const DWORD now = GetTickCount();
    if (!g_cwArmT || now - g_cwArmT > 8000) {
        g_cwArmT = now;
        if (g_cwInfo.owned > 0) snprintf(g_msg, sizeof g_msg, "You already have %d. Press A again to add one more %s.", g_cwInfo.owned, g_cwInfo.name);
        else snprintf(g_msg, sizeof g_msg, "Press A again to add the %s to your inventory.", g_cwInfo.name);
        return true;
    }
    g_cwArmT = 0;
    using R = int (*)(int, int);
    const auto req = (R)TrainingExport("Nioh3Training_CwRequest");
    const int q = req ? req(1, 1) : -1;
    Log("Rematch: menu Give custom weapon -> %d", q);
    snprintf(g_msg, sizeof g_msg, q == 1 ? "Working..." : "Busy, try again in a moment.");
    return true;
}
bool CwRowText(int item, bool sel, const char* mk, char* buf, size_t n, uint32_t* color) {
    CwRead();
    if (g_cwSeen < 0) g_cwSeen = g_cwInfo.seq;
    else if (g_cwInfo.seq > g_cwSeen) { snprintf(g_msg, sizeof g_msg, "%s", g_cwInfo.msg); g_cwSeen = g_cwInfo.seq; }
    const int on = CwGet(0);
    if (item == kItCwOn) {
        const char* st = g_cwInfo.status < 0 ? " (off: game code differs, see Nioh3Training.log)" : on > 0 && g_cwInfo.patched ? (g_cwInfo.textOn ? " - ready" : " - ready (donor's name)") : on > 0 ? " - setting up..." : "";
        snprintf(buf, n, "%s Custom weapon: %s%s   A / Left / Right", mk, on > 0 ? "ON" : "OFF", st);
        *color = sel ? cWhite : g_cwInfo.status < 0 ? cDim : on > 0 ? cGreen : cGray;
        return true;
    }
    if (item == kItCwGive) {
        const bool armed = g_cwArmT && GetTickCount() - g_cwArmT <= 8000;
        char own[32] = ""; if (g_cwInfo.owned >= 0) snprintf(own, sizeof own, " (you have %d)", g_cwInfo.owned);
        snprintf(buf, n, "%s Give custom weapon: %s%s   %s", mk, g_cwInfo.name[0] ? g_cwInfo.name : "(custom katana)", own, armed ? "A again: confirm" : "A: give");
        *color = sel ? cWhite : on <= 0 || !g_cwInfo.patched ? cDim : armed ? cYellow : cGray;
        return true;
    }
    const int mv = CwGet(1), m2 = g_cwInfo.m2;
    const char* st = mv <= 0 ? "" : m2 < 0 ? " (off: see Nioh3Training.log - vanilla moves)" : m2 == 2 ? " (loading the pack...)" : m2 == 0 ? (g_cwInfo.routed ? " (in your hands: custom pack)" : " (pack ready)") : on > 0 ? " (starts once set up, solo)" : "";
    snprintf(buf, n, "%s Custom moves: %s%s   A / Left / Right", mk, mv > 0 ? "Custom" : "Vanilla", st);
    *color = sel ? cWhite : mv > 0 && m2 < 0 ? cDim : mv > 0 ? cGreen : cGray;
    return true;
}
template <class Add> void EwAddRows(Add&& add) {
    add(kItEwOn);
    add(kItEwCtrl);
    add(kItEwStyle);
    for (int p = 0; p < EW_MAXPOS; ++p) add(kItEwPosBase + p);
    if (EwDupAvailable()) add(kItEwDup);  // 2026-12-16 Duplicate weapon (needs a Nioh3Training.asi with Nioh3Training_EwDuplicate)
    if (MsAvailable()) { add(kItEwMsOn); add(kItEwMs); }  // 2026-12-16 Weapon moveset swap (needs a Nioh3Training.asi with Nioh3Training_Ms*)
    if (CwAvailable()) { add(kItCwOn); add(kItCwGive); add(kItCwMoves); }  // 2026-12-17 Custom weapon (needs a Nioh3Training.asi with Nioh3Training_Cw*)
}
bool EwChange(int item, int dir) {  // dir 0 = A
    if (!IsEwItem(item)) return false;
    if (item == kItEwMsOn || item == kItEwMs) return MsChange(item, dir);
    if (item == kItCwOn || item == kItCwGive || item == kItCwMoves) return CwChange(item, dir);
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
    if (item == kItEwDup) return EwDupChange(s, dir);
    const int p = item - kItEwPosBase;
    if (!g_ewSnap.ok) { snprintf(g_msg, sizeof g_msg, "Load a save first: the weapon list is read from your inventory."); return true; }
    if (p < 2) { snprintf(g_msg, sizeof g_msg, "Weapons 1 and 2 are your two game slots: change them in the game's equipment menu."); return true; }
    if (dir) {
        const uint32_t cur = (g_ewPicking[s] >> p & 1) ? g_ewPick[s][p] : g_ewSnap.ringIdx[s][p];
        g_ewPick[s][p] = EwPickStep(cur, dir, g_ewSnap.own[s], g_ewSnap.nown[s] < EW_MAXOWN ? g_ewSnap.nown[s] : EW_MAXOWN);  // weapons already in the list too
        g_ewPicking[s] |= 1u << p; g_msg[0] = 0;
        return true;
    }
    if (!(g_ewPicking[s] >> p & 1)) { snprintf(g_msg, sizeof g_msg, "Pick a weapon with Left / Right first, then A."); return true; }
    using R = int (*)(int, int, int);
    const auto set = (R)TrainingExport("Nioh3Training_EwSetRing");
    const uint32_t pick = g_ewPick[s][p];
    const int q = set ? set(s, p, pick == EW_NONE ? -1 : (int)pick) : -1;
    if (q == 1) g_ewPicking[s] &= ~(1u << p);
    char nm[EW_NAME + 8]; EwPickName(s, pick, pick == EW_NONE ? 0 : EwOwnId(s, pick), nm, sizeof nm);
    Log("Rematch: menu Extra weapon slots %s weapon %d = %s (bag %d) -> %d", EwStyleName(s), p + 1, nm, pick == EW_NONE ? -1 : (int)pick, q);
    const int dup = EwSamePos(s, p, pick);
    if (q == 1 && dup >= 0) snprintf(g_msg, sizeof g_msg, "%s extra weapon: %s (the same weapon as weapon %d: the swap skips it while it is already in a game slot). Saved.", EwStyleName(s), nm, dup + 1);
    else if (q == 1) snprintf(g_msg, sizeof g_msg, "%s extra weapon: %s. Saved.", EwStyleName(s), nm);
    else snprintf(g_msg, sizeof g_msg, "Busy, try again in a moment.");
    return true;
}
bool EwRowText(int item, bool sel, const char* mk, char* buf, size_t n, uint32_t* color) {
    if (!IsEwItem(item)) return false;
    if (item == kItEwMsOn || item == kItEwMs) return MsRowText(item, sel, mk, buf, n, color);
    if (item == kItCwOn || item == kItCwGive || item == kItCwMoves) return CwRowText(item, sel, mk, buf, n, color);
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
    if (item == kItEwDup) {
        int dok, pend, avail; char res[160]; const int seq = EwDupState(&dok, &pend, &avail, res, sizeof res); (void)dok;
        if (g_ewDupSeen < 0) g_ewDupSeen = seq < 0 ? 0 : seq;  // a result from before the page was opened is not shown again
        else if (seq > g_ewDupSeen) { snprintf(g_msg, sizeof g_msg, "%s", res); g_ewDupSeen = seq; }
        if (!ok) { snprintf(buf, n, "%s Duplicate a weapon: (load a save)", mk); *color = cDim; return true; }
        const uint32_t t = EwDupTarget(s);
        char nm[EW_NAME + 8]; EwPickName(s, t, t == EW_NONE ? 0 : EwOwnId(s, t), nm, sizeof nm);
        const bool armed = g_ewDupArm != EW_NONE && g_ewDupArm == t && GetTickCount() - g_ewDupArmT <= 8000;
        snprintf(buf, n, "%s Duplicate a weapon: %s%s   %s", mk, t == EW_NONE ? "(pick one)" : nm, pend ? "  (working...)" : avail < 0 ? "  (off: see the log)" : "",
                 armed ? "A again: confirm" : "Left / Right: pick, A: duplicate");
        *color = sel ? cWhite : avail < 0 ? cDim : armed ? cYellow : cGray;
        return true;
    }
    const int p = item - kItEwPosBase;
    if (!ok) { snprintf(buf, n, "%s Weapon %d: (load a save)", mk, p + 1); *color = cDim; return true; }
    char nm[EW_NAME + 8], tag[80] = "";
    const uint32_t idx = g_ewSnap.ringIdx[s][p];
    const uint8_t st = g_ewSnap.ringState[s][p];
    if (g_ewPicking[s] >> p & 1) {
        const uint32_t pk = g_ewPick[s][p];
        EwPickName(s, pk, pk == EW_NONE ? 0 : EwOwnId(s, pk), nm, sizeof nm);
        const int dup = EwSamePos(s, p, pk);
        if (dup >= 0) snprintf(tag, sizeof tag, " (dup: = weapon %d)", dup + 1);
        snprintf(buf, n, "%s Weapon %d (extra): -> %s%s   A: set, Left / Right: pick", mk, p + 1, nm, tag);
        *color = sel ? cWhite : cYellow;
        return true;
    }
    EwPickName(s, idx, g_ewSnap.ringId[s][p], nm, sizeof nm);
    if (st == EW_ST_MISSING) snprintf(tag, sizeof tag, "  (not in your inventory)");
    else if (st == EW_ST_BAD) snprintf(tag, sizeof tag, "  (not a %s weapon)", EwStyleName(s));
    else if (st == EW_ST_SKIP) snprintf(tag, sizeof tag, "  (could not be equipped: pick again)");
    else if (st == EW_ST_OK && EwSamePos(s, p, idx) >= 0) snprintf(tag, sizeof tag, "  (dup: = weapon %d)", EwSamePos(s, p, idx) + 1);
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
    if (item == kItEwDup)
        return "Adds a real second copy of the picked weapon to your inventory (the game's own add routine, new serial), e.g. to have the same weapon "
               "as weapon 3 and in a game slot. The copy stays in your save like any item. Solo only; refused when the inventory holds 2000 items. "
               "Left / Right picks (default: weapon 3), A asks, A again adds.";
    if (item == kItEwMsOn)
        return "Moveset swap: a weapon plays another weapon type's moves (e.g. a katana with odachi moves). Solo only. OFF (default): every "
               "swapped weapon gets its own moves back. Memory only (your save keeps the weapon as it is); the mod reapplies it after a load.";
    if (item == kItEwMs)
        return "The weapon in your hands: Left / Right picks the moves (or its own), A applies. The moves must be loaded by the game: equip a "
               "weapon of that type in another slot first. Applies to every copy of this weapon (same item); use Duplicate on a different "
               "weapon to keep one plain. Not while attacking, swapping or hit.";
    if (item == kItCwOn)
        return "Custom weapon: a new katana item (a free DUMMY katana of the game's item table, rewritten in memory from a donor katana) with its own "
               "name. Solo only (online it is the plain DUMMY katana). OFF (default): nothing is changed. Your copies stay in the save; without the "
               "mod they are a plain DUMMY katana - unequip it before you uninstall. Name / donor: [CustomWeapon] in Nioh3Training.ini.";
    if (item == kItCwGive)
        return "Adds the custom katana to your inventory with the game's own item routine (A asks, A again adds). Solo only; not in menus or while "
               "loading; refused at 2000 items.";
    if (item == kItCwMoves)
        return "Custom: the custom katana plays from its own moveset pack (milestone 2a: a copy of the katana moves, to prove the plumbing). "
               "Vanilla (default): the katana pack. Your other katanas always keep the katana moves. Solo only.";
    if (item >= kItEwPosBase && item < kItEwPosBase + EW_MAXPOS)
        return "Weapons 1 / 2: your two game slots (change them in the game's equipment menu). Weapon 3: Left / Right picks one of your weapons "
               "(or empty), A sets it; a weapon already in the list may be picked too (dup: the same weapon, not a copy - the swap passes over "
               "it while it is in a game slot). Two copies you own are told apart by their bag number (#). Changing a weapon in the game's "
               "equipment menu while it is in your hands also updates its place here.";
    return nullptr;
}
void EwPageReset() { EwSet(0, 0); EwSet(3, 0); if (MsAvailable()) { using S = int (*)(int, int); const auto f = (S)TrainingExport("Nioh3Training_MsSet"); if (f) f(0, 0); } if (CwAvailable()) { CwSet(0, 0); CwSet(1, 0); } g_msPick = 0; for (auto& b : g_ewPicking) b = 0; g_ewDupPicked = 0; g_ewDupArm = EW_NONE; }  // Reset to defaults: feature OFF; your weapon list stays
