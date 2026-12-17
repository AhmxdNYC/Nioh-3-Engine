// moveset_swap.h (Nioh3Training, plain C, no game access) - Weapon moveset swap, milestone 1 of "a new weapon with its own moveset"
// (branch pc0/moveset-swap, 2026-12-16): one of your weapons plays another weapon type's moveset (e.g. a katana with odachi moves).
// Pure logic behind moveset_swap_game.h (game thread) and the Boss Rematch menu row (extra_weapons_menu.h); tests/moveset_swap_test.c.
//
// How (static RE, Nioh3.exe v2.02 RVA [DLC2 day-1 RVA], both checked byte for byte with capstone 2026-12-16; not seen live yet):
//   The moveset is chosen by the weapon TYPE only: 74C1DC [4F1C2C](ctrl, force) reads the weapon in hand (pc + 0x590 + style * 0xF70 +
//   slot * 0xE8, F65D8), its item row (F4DBC [303384]: [tbl] + 8 + idx * 0x1A0) and type = row + 0x58, then SetForm 74C2FC -> 74C608
//   [4F2404] installs the form pack 0x600000000 + map[type] (11793D0 [1219B60]; map = the 17 pairs below, identical in both builds) into
//   [ctrl + 0x1D8] and sets [ctrl + 0xA68] = type. It returns early when type == [ctrl + 0xA68]; it installs nothing (but still sets
//   A68!) when the pack is not loaded: 133440([G], key) == 0 or byte [pack + 0x2C8] == 0. 205DD7C [22E0DD0](chr) = 74C1DC(ctrl, 1): the
//   game's own "refresh weapon form" call (the equipment refresh 1C0F4E9 calls it); force = 1 clears A68 / 1D8 first.
//   So: write row + 0x58 = target type, then 205DD7C(player) -> the target moveset is installed with the game's own code.
// The item row is the in-memory copy of the item table: the change is memory only (the save keeps item ids) and applies to EVERY copy
// of that item id (Duplicate weapon only copies the same id, so both copies change; a different weapon of the same type does not).
// Other readers of row + 0x58 (slot fit 551364, ~26 sites) see the new type too while it is applied: that is the point and the risk.
#ifndef N3_MOVESET_SWAP_H
#define N3_MOVESET_SWAP_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define MS_NTYPES 16      // weapon types (the 0x3C2E unarmed form is not one)
#define MS_MAX 8          // weapons with a swapped moveset at once (ini Swap1..8)
#define MS_KEY_BASE 0x600000000ull
#define MS_UNARMED 0x3C2Eu

typedef struct { uint32_t type; uint16_t pack; const char* name; } MsType;
// type -> pack index (11793F0 constants, v2.02 and DLC2 identical); names from the item table categories (100000x00 per class)
static const MsType kMsTypes[MS_NTYPES] = {
    {0x1909, 0x184, "Katana"},       {0x6E73, 0x19F, "Dual katana"},   {0x5095, 0x154, "Spear"},        {0x1C17, 0x131, "Axe"},
    {0x2D3F, 0x1EA, "Kusarigama"},   {0x72B1, 0x10F, "Odachi"},        {0x5E1B, 0x010, "Tonfa"},        {0x027C, 0x158, "Hatchets"},
    {0x0D2F, 0x0C5, "Switchglaive"}, {0x17D6, 0x100, "Splitstaff"},    {0x04E6, 0x110, "Cestus"},       {0x5FFF, 0x05D, "Tachi"},
    {0x5455, 0x099, "Dual blades"},  {0x2552, 0x139, "Talons"},        {0x1302, 0x00D, "Hoko & shield"}, {0x33C9, 0x0FD, "Ryukyu hoko"},
};
static inline int MsTypeIndex(uint32_t t) { for (int i = 0; i < MS_NTYPES; ++i) if (kMsTypes[i].type == t) return i; return -1; }
static inline int MsTypeAllowed(uint32_t t) { return MsTypeIndex(t) >= 0; }  // only the known weapon types (never 0, 0x3C2E or junk)
static inline const char* MsTypeName(uint32_t t) { const int i = MsTypeIndex(t); return i < 0 ? (t == MS_UNARMED ? "Unarmed" : "?") : kMsTypes[i].name; }
static inline uint64_t MsPackKey(uint32_t t) { const int i = MsTypeIndex(t); return i < 0 ? 0 : MS_KEY_BASE + kMsTypes[i].pack; }
// next allowed type after cur in direction dir (+1 / -1), skipping 'skip' (the weapon's own type); wraps
static inline uint32_t MsTypeStep(uint32_t cur, int dir, uint32_t skip) {
    int i = MsTypeIndex(cur);
    for (int k = 0; k < MS_NTYPES; ++k) {
        i = i < 0 ? (dir < 0 ? MS_NTYPES - 1 : 0) : (i + (dir < 0 ? MS_NTYPES - 1 : 1)) % MS_NTYPES;
        if (kMsTypes[i].type != skip) return kMsTypes[i].type;
    }
    return 0;
}

// ---- bookkeeping: what the mod changed and what it must put back ---------------------------------------------------------------------
// item = item id; target = type wanted (ini); orig = the row's own type, known once applied; applied = the row holds target because of us.
typedef struct { uint16_t item; uint32_t target, orig; uint8_t applied; } MsEntry;
typedef struct { MsEntry e[MS_MAX]; } MsTable;

static inline int MsFind(const MsTable* t, uint16_t item) { for (int i = 0; i < MS_MAX; ++i) if (item && t->e[i].item == item) return i; return -1; }
static inline int MsCount(const MsTable* t) { int c = 0; for (int i = 0; i < MS_MAX; ++i) c += t->e[i].item != 0; return c; }
// set / change the wanted type of an item; -1 = refused (bad type / table full). Keeps orig / applied of an existing entry.
static inline int MsSet(MsTable* t, uint16_t item, uint32_t target) {
    if (!item || item == 0xFFFF || !MsTypeAllowed(target)) return -1;
    int i = MsFind(t, item);
    if (i < 0) for (int k = 0; k < MS_MAX && i < 0; ++k) if (!t->e[k].item) { i = k; t->e[k].item = item; t->e[k].orig = 0; t->e[k].applied = 0; }
    if (i < 0) return -1;
    t->e[i].target = target;
    return i;
}
// the row of an entry now holds 'cur'. Returns the value to write (0 = nothing to write). Records orig the first time.
// A row that no longer holds what we wrote (the table was reloaded) is taken as the original again.
static inline uint32_t MsPlanApply(MsEntry* e, uint32_t cur) {
    if (!e->item || !MsTypeAllowed(e->target)) return 0;
    if (e->applied && cur == e->target) return 0;          // already ours
    if (e->applied) e->applied = 0;                        // the row no longer holds our value (reloaded): cur is its own type again
    if (!MsTypeAllowed(cur)) return 0;                    // the row is not a weapon of a known type: never touched
    if (cur == e->target) {
        // Not applied, but the row still shows the wanted type. A different known own type means a
        // failed put-back cleared the flag while our write is still in the row. Keep that own type.
        if (MsTypeAllowed(e->orig) && e->orig != cur) { e->applied = 1; return 0; }
        e->applied = 0; e->orig = cur; return 0;          // the weapon already has that type: nothing to restore
    }
    return e->target;
}
static inline void MsNoteApplied(MsEntry* e, uint32_t cur) { if (!e->applied) e->orig = cur; e->applied = 1; }  // cur = value before our write
// value to write back on reset / OFF / unload (0 = nothing): only while the row still holds what we wrote
static inline uint32_t MsPlanRestore(const MsEntry* e, uint32_t cur) { return e->item && e->applied && cur == e->target && MsTypeAllowed(e->orig) ? e->orig : 0; }
static inline void MsNoteRestored(MsEntry* e) { e->applied = 0; }
// wrote = 1 when the put-back landed, or when there was nothing to write. A failed write leaves
// applied and orig alone, so the next plan cannot store the foreign type as the weapon's own.
static inline int MsFinishRestore(MsEntry* e, int wrote) { if (!wrote) return 0; MsNoteRestored(e); return 1; }
// Once a second, while the feature is on. 0 = write the target. 1 = leave the row alone. 2 = put the own type back.
// Online undoes a swap that is already on the weapon. gaveUp means the game did not install it, so the next second must not write it again.
static inline int MsTickPlan(int online, int gaveUp, int applied, int curIsTarget) {
    if (online) return applied ? 2 : 1;
    if (gaveUp) return 1;
    if (applied && curIsTarget) return 1;
    return 0;
}
static inline void MsClear(MsEntry* e) { memset(e, 0, sizeof *e); }

// ---- ini: [MovesetSwap] Swap1..8 = "item_hex,type_hex" (e.g. "1A2B,72B1"); "" = empty ------------------------------------------------
static inline int MsParse(const char* s, uint16_t* item, uint32_t* type) {
    if (!s || !*s) return 0;
    char* e = 0; const unsigned long a = strtoul(s, &e, 16);
    if (e == s || *e != ',') return 0;
    const char* p = e + 1; char* e2 = 0; const unsigned long b = strtoul(p, &e2, 16);
    if (e2 == p) return 0;
    while (*e2 == ' ' || *e2 == '\t' || *e2 == '\r' || *e2 == '\n') ++e2;
    if (*e2 || !a || a >= 0xFFFF || !MsTypeAllowed((uint32_t)b)) return 0;
    *item = (uint16_t)a; *type = (uint32_t)b; return 1;
}
static inline void MsFormat(const MsEntry* e, char* b, size_t n) { if (!e->item) { if (n) b[0] = 0; return; } snprintf(b, n, "%X,%X", (unsigned)e->item, (unsigned)e->target); }
// a target type typed by the user: hex id ("72B1" / "0x72B1") or a name ("odachi", case-insensitive, spaces optional)
static inline uint32_t MsTypeFromText(const char* s) {
    if (!s || !*s) return 0;
    for (int i = 0; i < MS_NTYPES; ++i) {
        const char* a = kMsTypes[i].name; const char* b = s; int ok = 1;
        while (*a || *b) {
            if (*a == ' ' || *a == '&') { ++a; continue; }
            if (*b == ' ' || *b == '_' || *b == '-' || *b == '&') { ++b; continue; }
            const char ca = (char)(*a >= 'A' && *a <= 'Z' ? *a + 32 : *a), cb = (char)(*b >= 'A' && *b <= 'Z' ? *b + 32 : *b);
            if (!ca || !cb || ca != cb) { ok = 0; break; }
            ++a; ++b;
        }
        if (ok) return kMsTypes[i].type;
    }
    char* e = 0; const unsigned long v = strtoul(s, &e, 16);
    return e != s && !*e && MsTypeAllowed((uint32_t)v) ? (uint32_t)v : 0;
}

// ---- refusals (0 = go) ------------------------------------------------------------------------------------------------------------
// busy = why the player is not in a plain state now (0 = fine); packLoaded: 1 loaded, 0 not, -1 unknown
static inline const char* MsWhy(int online, const char* busy, uint32_t rowType, uint32_t target, int packLoaded) {
    if (online) return "online / co-op: not in multiplayer";
    if (busy) return busy;
    if (!MsTypeAllowed(rowType)) return "that item is not a weapon of a known type";
    if (!MsTypeAllowed(target)) return "unknown weapon type";
    if (packLoaded == 0) return "that moveset is not loaded now (equip a weapon of that type in another slot first, then try again)";
    if (packLoaded < 0) return "could not tell whether that moveset is loaded";
    return 0;
}

// ---- menu snapshot (Nioh3Training_MsInfo) -------------------------------------------------------------------------------------------
typedef struct {
    int size, ok, on, status;            // ok = a save is loaded and the weapon in hand is known; status 0 ready, 1 not checked, -1 off
    int style, bag;                      // weapon in hand: style, bag index (-1 unknown)
    uint16_t item; uint16_t pad;         // its item id
    uint32_t rowType, origType, target;  // its row type now, its own type (= rowType when not swapped), the wanted type (0 = none)
    uint32_t loadedMask;                 // bit i = kMsTypes[i] pack loaded now
    int nswaps;                          // entries in the table
    int seq, lastOk; char msg[160];      // last result
} MsInfo;
#endif
