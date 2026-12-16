// extra_weapons.h (Nioh3Training, plain C, no game access) - Extra weapon slots (branch extra-weapons, 2026-12-04).
// Pure logic behind extra_weapons_game.h (game thread) and the Boss Rematch menu page (extra_weapons_menu.h); tests/extra_weapons_test.c.
//
// What the feature does (2026-12-06 rework, user: "piggy back off the regular in-game weapon swap"): each style (Samurai = 0, Ninja = 1)
// keeps a ring of EW_MAXPOS weapons: the two game slots plus one extra. The game keeps its two weapon slots and its own weapon switch
// (RB + LT), which is never read, changed or sent: no input is involved at all. After the game's own switch has finished, the slot you just
// put away gets the ring weapon after the one now in your hands (the game's own equip routine), so the game's switch cycles 1 -> 2 -> 3 -> 1.
// No weapon is created or removed, no native array grows. Off by default; on only through the mod menu.
// Ring position 0 / 1 = the weapons that were in the two game slots; position 2 = the extra weapon (picked in the mod menu, or by changing
// the weapon in that slot with the game's own equipment menu while it is loaded there).
// Duplicates (2026-12-16, user: "add a duplicate weapon"): a ring entry names one bag record (EwKey = id + serial + bag index), so two
// copies of the same weapon (same item id) are two different entries. The SAME bag record may also stand at more than one position (e.g.
// weapon 3 = weapon 1): that is a second ring entry, not a second item. Nothing is copied; the planners below never ask the game to put
// a record into a slot while it is in your hands or in the other game slot (the cycle goes on past it, or counts it as loaded already).
//
// Game layout this logic assumes (Nioh3.exe v2.02, static RE 2026-12-04; extra_weapons_game.h checks the code bytes before using any of it):
//   inv = [[4751530]]; equipment slot table u32 bag index at inv + 0x23B630 + (set * 17 + slot) * 4 (set = style, weapon slots 0 / 1;
//   0xFFFFFFFF or > 2499 = empty); bag record inv + 0x10 + i * 0xF0 (u16 item id +0, u64 +0x28 serial (unverified),
//   u32 slot-in-set markers +0xE8 + set * 4, 0x11 = not equipped); bag count u64 at inv + 0x927D0.
#ifndef N3_EXTRA_WEAPONS_H
#define N3_EXTRA_WEAPONS_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define EW_MAXPOS 3          // ring positions per style: the 2 game slots + 1 extra
#define EW_NONE 0xFFFFFFFFu  // no weapon / not resolved
#define EW_MAXBAG 2500u      // the game's equipment bag size (SetEquipmentByBagIndex refuses > 0x9C3)
#define EW_MAXOWN 256        // owned weapons listed per style in the menu snapshot
#define EW_NAME 48

// ---- ring entry identity (what the ini keeps per position) ------------------------------------------------------------------------
typedef struct { uint16_t id; uint64_t serial; uint32_t idx; } EwKey;  // id 0 = empty position

static inline int EwKeyEmpty(const EwKey* k) { return !k || !k->id || k->id == 0xFFFF; }
// "1A2B,0123456789ABCDEF,57" (hex id, hex serial, decimal bag index); "" = empty
static inline void EwKeyFormat(const EwKey* k, char* b, size_t n) {
    if (EwKeyEmpty(k)) { if (n) b[0] = 0; return; }
    snprintf(b, n, "%X,%llX,%u", (unsigned)k->id, (unsigned long long)k->serial, (unsigned)k->idx);
}
static inline int EwKeyParse(const char* s, EwKey* k) {  // 1 = a key, 0 = empty / malformed (k cleared)
    unsigned id = 0, idx = 0; unsigned long long ser = 0;
    memset(k, 0, sizeof *k); k->idx = EW_NONE;
#ifdef _MSC_VER
    if (!s || !*s || sscanf_s(s, "%x,%llx,%u", &id, &ser, &idx) != 3 || !id || id >= 0xFFFF) return 0;
#else
    if (!s || !*s || sscanf(s, "%x,%llx,%u", &id, &ser, &idx) != 3 || !id || id >= 0xFFFF) return 0;
#endif
    k->id = (uint16_t)id; k->serial = ser; k->idx = idx;
    return 1;
}
// Bag index of a ring entry in the current bag (ids / serials of every record, n records), EW_NONE = not owned now.
// Order: exact (index, id, serial) -> the one record with this (id, serial) -> (index, id) -> the one record with this id.
// *weak = 1 when only the last two rules matched (the caller refreshes the stored key).
static inline uint32_t EwResolve(const EwKey* k, const uint16_t* ids, const uint64_t* ser, uint32_t n, int* weak) {
    uint32_t hit = EW_NONE, cnt = 0, i;
    if (weak) *weak = 0;
    if (EwKeyEmpty(k) || !ids || !ser) return EW_NONE;
    if (k->idx < n && ids[k->idx] == k->id && ser[k->idx] == k->serial) return k->idx;
    for (i = 0; i < n; ++i) if (ids[i] == k->id && ser[i] == k->serial) { hit = i; ++cnt; }
    if (cnt == 1) return hit;
    if (weak) *weak = 1;
    if (k->idx < n && ids[k->idx] == k->id) return k->idx;
    hit = EW_NONE; cnt = 0;
    for (i = 0; i < n; ++i) if (ids[i] == k->id) { hit = i; ++cnt; }
    return cnt == 1 ? hit : EW_NONE;
}

// Same item behind two keys: identical keys, or the same (id, non-zero serial) (the bag index may be stale in one of them).
static inline int EwKeySameItem(const EwKey* a, const EwKey* b) {
    return a->id == b->id && a->serial == b->serial && (a->serial != 0 || a->idx == b->idx);
}
// The whole ring of one style (keys[EW_MAXPOS]) -> bag indexes (out) and weak flags (weak, may be 0). Positions whose keys name the same
// item resolve together (a weapon picked twice). Two keys of DIFFERENT items (e.g. two copies of one weapon) never end on the same record:
// the better match keeps it (exact index > unique (id, serial) > weak; equal: the lower position); the other is not owned now.
static inline void EwResolveRing(const EwKey* keys, const uint16_t* ids, const uint64_t* ser, uint32_t n, uint32_t* out, int* weak) {
    uint32_t r[EW_MAXPOS]; int wk[EW_MAXPOS], rank[EW_MAXPOS], p, q;
    for (p = 0; p < EW_MAXPOS; ++p) {
        r[p] = EwResolve(&keys[p], ids, ser, n, &wk[p]);
        rank[p] = r[p] == EW_NONE ? 0 : wk[p] ? 1 : r[p] == keys[p].idx ? 3 : 2;
    }
    for (p = 0; p < EW_MAXPOS; ++p) {
        out[p] = r[p];
        if (weak) weak[p] = wk[p];
        if (r[p] == EW_NONE) continue;
        for (q = 0; q < EW_MAXPOS; ++q)
            if (q != p && r[q] == r[p] && !EwKeySameItem(&keys[p], &keys[q]) && (rank[q] > rank[p] || (rank[q] == rank[p] && q < p))) { out[p] = EW_NONE; break; }
    }
}

// ---- the decision of one settled tick ----------------------------------------------------------------------------------------------
// EW_OP_LOADED: the slot already holds the bag record of ring position pos (the same weapon at two positions): remember it, no equip.
// EW_OP_HELD: R1 + up while weapon 3 is the very record in your hands as weapon 1 / 2: nothing to load or swap.
enum { EW_OP_NONE = 0, EW_OP_EQUIP = 1, EW_OP_CAPTURE = 2, EW_OP_RESTORED = 3, EW_OP_LOADED = 5, EW_OP_HELD = 6 };
typedef struct {
    uint32_t ring[EW_MAXPOS];  // resolved bag index per position (EW_NONE = empty or not owned)
    uint32_t nat[2];           // bag index in game slot 0 / 1 of this style (EW_NONE = empty)
    int active;                // game slot in your hands (0 / 1)
    int loaded[2];             // ring position last seen / put in game slot 0 / 1 (-1 = unknown; <= -2: position -2 - v was re-picked in the
                               // mod menu while this slot held its old weapon: no capture back), kept by the caller between ticks
} EwState;
typedef struct { int op; int slot; uint32_t idx; int pos; } EwPlan;

static inline int EwFind(const uint32_t* ring, uint32_t idx) {
    if (idx == EW_NONE) return -1;
    for (int p = 0; p < EW_MAXPOS; ++p) if (ring[p] == idx) return p;
    return -1;
}
static inline int EwCount(const uint32_t* ring) { int c = 0; for (int p = 0; p < EW_MAXPOS; ++p) c += ring[p] != EW_NONE; return c; }
// other ring position holding the same bag record as position p (-1 = none): the same weapon picked twice
static inline int EwDupOf(const uint32_t* ring, int p) {
    if (p < 0 || p >= EW_MAXPOS || ring[p] == EW_NONE) return -1;
    for (int q = 0; q < EW_MAXPOS; ++q) if (q != p && ring[q] == ring[p]) return q;
    return -1;
}
// ring position game slot j holds (-1 = none): the one it was loaded as while that still matches (the same record can stand at two
// positions), else the first position with its record that the other slot is not loaded as
static inline int EwPosOf(const EwState* s, int j) {
    const uint32_t v = s->nat[j];
    if (v == EW_NONE) return -1;
    const int l = s->loaded[j];
    if (l >= 0 && l < EW_MAXPOS && s->ring[l] == v) return l;
    int first = -1;
    for (int p = 0; p < EW_MAXPOS; ++p) if (s->ring[p] == v) { if (first < 0) first = p; if (p != s->loaded[1 - j]) return p; }
    return first;
}
// remember which ring position each game slot holds (call before EwPlanTick)
static inline void EwSync(EwState* s) {
    for (int j = 0; j < 2; ++j) { const int p = EwPosOf(s, j); if (p >= 0) s->loaded[j] = p; }
}
// next ring position after k holding a weapon other than `skip` (-1 = none)
static inline int EwNext(const uint32_t* ring, int k, uint32_t skip) {
    for (int d = 1; d <= EW_MAXPOS; ++d) {
        const int p = ((k + d) % EW_MAXPOS + EW_MAXPOS) % EW_MAXPOS;
        if (ring[p] != EW_NONE && ring[p] != skip) return p;
    }
    return -1;
}
// A game slot holds a weapon that is not in the ring: the player changed it with the game's equipment menu (or the ring is new).
// It becomes the ring position that slot held last (the menu edits "the weapon loaded there"). Not knowing that: position j if it is
// empty, else the first empty extra position (a weapon picked in the mod menu is never overwritten), else nothing.
static inline EwPlan EwCapture(const EwState* s) {
    EwPlan r = {EW_OP_NONE, -1, EW_NONE, -1};
    for (int j = 0; j < 2; ++j) {
        const uint32_t c = s->nat[j];
        if (c == EW_NONE || EwFind(s->ring, c) >= 0 || s->loaded[j] <= -2) continue;
        int p = s->loaded[j] >= 0 && s->loaded[j] < EW_MAXPOS ? s->loaded[j] : j;
        // Weapons 1 / 2 out of date (neither is in the game's slots, e.g. a list left over from an older build): the game slot is weapon j.
        const int oth = EwFind(s->ring, s->nat[1 - j]);
        const int stale = j == p && s->ring[p] != s->nat[1 - j] && (oth < 0 || oth == 1 - j);
        if (s->ring[p] != EW_NONE && (s->ring[p] == s->nat[1 - j] || (s->loaded[j] < 0 && !stale))) {  // never overwrite a weapon we did not see in this slot
            p = -1;
            for (int q = 2; q < EW_MAXPOS; ++q) if (s->ring[q] == EW_NONE) { p = q; break; }
        }
        if (p < 0) continue;
        r.op = EW_OP_CAPTURE; r.slot = j; r.idx = c; r.pos = p;
        return r;
    }
    return r;
}
// After the game's own weapon switch (feature ON): the slot you are NOT holding gets the ring weapon after the one in your hands
// (EW_OP_EQUIP), unless it already holds it. With only weapons 1 / 2 in the ring this is never needed.
static inline EwPlan EwFollow(const EwState* s) {
    EwPlan r = {EW_OP_NONE, -1, EW_NONE, -1};
    if (s->active != 0 && s->active != 1) return r;
    const int a = s->active, x = 1 - a;
    int k = EwPosOf(s, a);
    if (k < 0 && s->loaded[a] <= -2 && -2 - s->loaded[a] < EW_MAXPOS) k = -2 - s->loaded[a];  // held weapon re-picked in the mod menu: go on from its position
    if (k < 0) return r;
    const int t = EwNext(s->ring, k, s->nat[a]);  // positions holding the record in your hands are passed over
    if (t < 0) return r;
    if (s->nat[x] == s->ring[t]) {  // already there (maybe as another position of the same record): count it as loaded
        if (s->loaded[x] != t) { r.op = EW_OP_LOADED; r.slot = x; r.idx = s->ring[t]; r.pos = t; }
        return r;
    }
    r.op = EW_OP_EQUIP; r.slot = x; r.idx = s->ring[t]; r.pos = t;
    return r;
}
// ---- Control = Direct (human 2026-12-06: "R1+Dpad right (later: up) goes directly into the 3rd weapon slot") --------------------------------------
// The game's own swap stays between weapons 1 and 2: holding weapon 1 or 2, the put-away slot keeps the other of the two. Holding
// weapon 3 (reached with R1 + up), the put-away slot keeps the weapon you came from, so the game's swap goes back to it.
static inline EwPlan EwFollowDirect(const EwState* s) {
    EwPlan r = {EW_OP_NONE, -1, EW_NONE, -1};
    if (s->active != 0 && s->active != 1) return r;
    const int a = s->active, x = 1 - a, k = EwPosOf(s, a);
    if (k != 0 && k != 1) return r;  // weapon 3 or unknown in hand: leave the put-away slot alone
    const int t = 1 - k;
    if (s->ring[t] == EW_NONE || s->ring[t] == s->nat[a]) return r;  // weapon t is the record in your hands
    if (s->nat[x] == s->ring[t]) {
        if (s->loaded[x] != t) { r.op = EW_OP_LOADED; r.slot = x; r.idx = s->ring[t]; r.pos = t; }
        return r;
    }
    r.op = EW_OP_EQUIP; r.slot = x; r.idx = s->ring[t]; r.pos = t;
    return r;
}
// R1 + up pressed: EW_OP_EQUIP = load weapon 3 into the put-away slot first; EW_OP_SWAP = start the game's swap now (the put-away
// slot already holds weapon 3, or weapon 3 is in your hands and the put-away slot holds the weapon you came from); NONE = no weapon 3.
enum { EW_OP_SWAP = 4 };
static inline EwPlan EwDirectPress(const EwState* s) {
    EwPlan r = {EW_OP_NONE, -1, EW_NONE, -1};
    if ((s->active != 0 && s->active != 1) || s->ring[2] == EW_NONE) return r;
    const int a = s->active, x = 1 - a;
    if (s->nat[a] == s->ring[2]) {
        if (EwPosOf(s, a) != 2) { r.op = EW_OP_HELD; r.slot = a; r.idx = s->ring[2]; r.pos = 2; return r; }  // weapon 3 = this weapon 1 / 2
        if (s->nat[x] != EW_NONE) { r.op = EW_OP_SWAP; r.slot = x; }
        return r;
    }
    if (s->nat[x] == s->ring[2]) { r.op = EW_OP_SWAP; r.slot = x; r.idx = s->ring[2]; r.pos = 2; return r; }
    r.op = EW_OP_EQUIP; r.slot = x; r.idx = s->ring[2]; r.pos = 2;
    return r;
}
// Feature turned OFF: weapons 1 and 2 (ring positions 0 / 1) go straight back into the game's two slots (the put-away slot first, then
// the one in your hands). Either order counts as restored.
static inline int EwIsHome(uint32_t v, uint32_t r0, uint32_t r1) { return v != EW_NONE && (v == r0 || v == r1); }
static inline EwPlan EwRestore(const EwState* s) {
    EwPlan r = {EW_OP_NONE, -1, EW_NONE, -1};
    const int a = s->active & 1, x = 1 - a;
    const uint32_t r0 = s->ring[0], r1 = s->ring[1];
    const int h0 = r0 != EW_NONE && (s->nat[0] == r0 || s->nat[1] == r0), h1 = r1 != EW_NONE && (s->nat[0] == r1 || s->nat[1] == r1);
    if ((r0 == EW_NONE || h0) && (r1 == EW_NONE || h1)) { r.op = EW_OP_RESTORED; return r; }
    const int pos = r0 != EW_NONE && !h0 ? 0 : 1;
    const int slot = !EwIsHome(s->nat[x], r0, r1) ? x : !EwIsHome(s->nat[a], r0, r1) ? a : -1;
    if (slot < 0) return r;
    r.op = EW_OP_EQUIP; r.slot = slot; r.idx = pos ? r1 : r0; r.pos = pos;
    return r;
}
// One settled tick. on = feature ON (a game-menu change is captured first, then the put-away slot follows the ring, EwFollow); restore =
// OFF with a pending restore.
// direct = Control Direct (EwFollowDirect instead of the 1 -> 2 -> 3 cycle).
// Last check of every equip plan: a record already in a game slot is never equipped again (the same weapon at two ring positions).
// In the target slot = loaded already; in the other slot (in your hands or put away) = nothing.
static inline EwPlan EwGuard(const EwState* s, EwPlan r) {
    if (r.op != EW_OP_EQUIP || (r.slot != 0 && r.slot != 1)) return r;
    if (r.idx == s->nat[r.slot]) { r.op = r.pos >= 0 && s->loaded[r.slot] != r.pos ? EW_OP_LOADED : EW_OP_NONE; return r; }
    if (r.idx == s->nat[1 - r.slot]) { const EwPlan n = {EW_OP_NONE, -1, EW_NONE, -1}; return n; }
    return r;
}
static inline EwPlan EwPlanTickMode(const EwState* s, int on, int restore, int direct) {
    EwPlan r = {EW_OP_NONE, -1, EW_NONE, -1};
    if (s->active != 0 && s->active != 1) return r;
    if (on) { r = EwCapture(s); return r.op ? r : EwGuard(s, direct ? EwFollowDirect(s) : EwFollow(s)); }
    if (restore) return EwGuard(s, EwRestore(s));
    return r;
}
static inline EwPlan EwPlanTick(const EwState* s, int on, int restore) { return EwPlanTickMode(s, on, restore, 0); }

// ---- menu snapshot (Nioh3Training_EwSnapshot; same layout in C and C++) -----------------------------------------------------------
enum { EW_ST_EMPTY = 0, EW_ST_OK = 1, EW_ST_MISSING = 2, EW_ST_BAD = 3, EW_ST_SKIP = 4 };  // ring entry: empty / owned weapon / not in the bag now / not a weapon of this style / refused this session
typedef struct {
    uint32_t size;               // sizeof(EwSnap) of the writer (version check)
    int32_t ok;                  // 1 = a save is loaded and readable
    int32_t style, active;       // current style (0 Samurai, 1 Ninja), game slot in your hands (-1 unknown)
    int32_t on, restore[2];      // feature ON, restore pending per style
    int32_t status;              // 0 ready, 1 not checked yet, -1 off (game code differs, see Nioh3Training.log)
    uint32_t nat[2][2];          // bag index in game slot 0 / 1, per style
    uint32_t ringIdx[2][EW_MAXPOS];
    uint16_t ringId[2][EW_MAXPOS];
    uint8_t ringState[2][EW_MAXPOS];
    int32_t nown[2];
    uint32_t own[2][EW_MAXOWN];  // owned weapons usable in that style (bag order)
    uint16_t ownId[2][EW_MAXOWN];
} EwSnap;

static inline const char* EwStyleName(int s) { return s == 0 ? "Samurai" : s == 1 ? "Ninja" : "?"; }
// Menu picker: next owned weapon of the style after `cur` (dir -1 / +1), with EW_NONE meaning "(empty)" as one stop of the cycle.
// Every owned weapon is a choice, also one already in the ring (the same weapon at two positions, EwDupOf; the menu marks it).
static inline uint32_t EwPickStep(uint32_t cur, int dir, const uint32_t* own, int n) {
    int pos = 0, i, k;
    if (n < 0) n = 0;
    for (i = 0; i < n; ++i) if (own[i] == cur) { pos = i + 1; break; }
    k = ((pos + (dir < 0 ? -1 : 1)) % (n + 1) + (n + 1)) % (n + 1);
    return k == 0 ? EW_NONE : own[k - 1];
}

// ---- Duplicate weapon (2026-12-16, user: "add a duplicate weapon": a real second copy in the bag) -----------------------------------
// The game's own add routine (InventoryAddItem 54D324, the funnel of every Item::Add* native) is given a copy of the weapon's bag record
// with a new serial, as Item::ResetReserveItem (23A1F78 -> 21796A8 -> 2179D8C) does with whole records. The weapon path of 54D324 takes
// the first record with id 0 (2500 records), copies desc bytes 0..0xE3 (552DD0), writes the order +0x1C (54C380) and the serial map
// (54C34C, keyed by desc +0x28); *bagIdx = the record, -1 = failed. With its last argument 0 it refuses at 2000 items like the game's
// pickups do. Static RE (Nioh3.exe v2.02 and the DLC2 build), not seen live yet: extra_weapons_game.h checks every byte first.
#define EW_REC 0xF0u         // bag record size
#define EW_DUP_COPY 0xE8u    // desc bytes copied from the source record (the 0xE8-byte ItemDesc 54CCD0 builds)
#define EW_DUP_DESC 0x100u   // desc / out buffer size the mod passes (>= 0xE8)
#define EW_DUP_CAP 2000u     // the game's own item cap for adds (54D324: F5454 count >= 2000 = refused)
#define EW_DUP_FREE_MARK 0x11u  // +0xE8 / +0xEC of a record no set has equipped
// used records (id != 0) of the bag view (= F5454)
static inline uint32_t EwBagUsed(const uint16_t* ids, uint32_t n) { uint32_t c = 0, i; for (i = 0; i < n; ++i) c += ids[i] != 0; return c; }
// the record 54D324 will fill: the first one with id 0 (EW_NONE = bag full)
static inline uint32_t EwBagFree(const uint16_t* ids, uint32_t n) { uint32_t i; for (i = 0; i < n && i < EW_MAXBAG; ++i) if (!ids[i]) return i; return EW_NONE; }
// pre-check of one duplicate request: 0 = go, else why not (text for the log and the menu)
static inline const char* EwDupWhy(int online, uint32_t used, uint32_t freeIdx, uint32_t src, uint32_t n, uint16_t srcId, int isWeapon) {
    if (online) return "online / co-op: nothing is added";
    if (src >= n || src >= EW_MAXBAG) return "no such bag record";
    if (!srcId || srcId == 0xFFFF) return "that bag record is empty";
    if (!isWeapon) return "not a weapon";
    if (used >= EW_DUP_CAP) return "inventory full (2000 items)";
    if (freeIdx == EW_NONE) return "no free bag record";
    return 0;
}
// desc for 54D324: the source record's first 0xE8 bytes, the new serial at +0x28, the rest 0 (buffer EW_DUP_DESC bytes)
static inline void EwDupDesc(uint8_t* desc, const uint8_t* src, uint64_t serial) {
    memset(desc, 0, EW_DUP_DESC);
    memcpy(desc, src, EW_DUP_COPY);
    memcpy(desc + 0x28, &serial, 8);
}
// result check after the call: idx = what 54D324 wrote, rec = that record read back (EW_REC bytes, 0 = unreadable), src = the source
// record read back. 0 = a real second copy, else what is wrong.
static inline const char* EwDupResultWhy(int idx, uint32_t srcIdx, const uint8_t* rec, const uint8_t* src, uint16_t srcId, uint64_t serial) {
    uint16_t id = 0, sid = 0; uint64_t ser = 0; uint32_t m0 = 0, m1 = 0;
    if (idx < 0) return "the game refused the add (bag index -1)";
    if ((uint32_t)idx >= EW_MAXBAG) return "bag index out of range";
    if ((uint32_t)idx == srcIdx) return "the game wrote over the source record";
    if (!rec || !src) return "record unreadable";
    memcpy(&id, rec, 2); memcpy(&ser, rec + 0x28, 8); memcpy(&m0, rec + 0xE8, 4); memcpy(&m1, rec + 0xEC, 4); memcpy(&sid, src, 2);
    if (id != srcId) return "the new record has another item id";
    if (ser != serial) return "the new record has another serial";
    if (m0 != EW_DUP_FREE_MARK || m1 != EW_DUP_FREE_MARK) return "the new record is marked equipped";
    if (sid != srcId) return "the source record changed";
    return 0;
}
#endif
