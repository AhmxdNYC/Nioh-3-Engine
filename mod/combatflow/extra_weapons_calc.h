// extra_weapons_calc.h (Nioh3ExtraWeapons, plain C, no game access; was training/extra_weapons.h) - Extra weapon slots (branch extra-weapons, 2026-12-04).
// Pure logic behind extra_weapons_game.h (game thread) and the Extra Weapons tab's weapon rows (its own "Weapon slots" page provider (page.ExtraWeapons, ew_pages.h)); tests/extra_weapons_test.c.
//
// What the feature does (2026-12-06 rework, user: "piggy back off the regular in-game weapon swap"): each style (Samurai = 0, Ninja = 1)
// keeps a ring of EW_MAXPOS weapons: the two game slots plus one extra. The game keeps its two weapon slots and its own weapon switch
// (RB + LT), which is never read, changed or sent: no input is involved at all. After the game's own switch has finished, the slot you just
// put away gets the ring weapon after the one now in your hands (the game's own equip routine), so the game's switch cycles 1 -> 2 -> 3 -> 1.
// No weapon is created or removed, no native array grows. Off by default; on only through the mod menu.
// Ring position 0 / 1 = the weapons that were in the two game slots; position 2 = the extra weapon (picked in the mod menu, or by changing
// the weapon in that slot with the game's own equipment menu while it is loaded there).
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
#include "../shared/abi/trips_abi.h"
// v = N3CTX_TRIP_KEEPGEAR. On an arena trip the player has his own weapons, so everything works as at home. WAIT: what he wears is not his, or is
// being compared with his save. RUN: his own weapons, but the save from before the run is loaded at its end (EwKeep).
enum { EW_TRIP_NONE = 0, EW_TRIP_WAIT, EW_TRIP_RUN };
static inline int EwTripPart(int64_t v) { return v == N3TRIP_KEEPGEAR_HANDS_OFF ? EW_TRIP_WAIT : v == N3TRIP_KEEPGEAR_OWN_RUN ? EW_TRIP_RUN : EW_TRIP_NONE; }

#define EW_SNAP_AWAY 2       // EwSnap.status with ok 0: a save is loaded, but he has not his own weapons now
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

// ---- the decision of one settled tick ----------------------------------------------------------------------------------------------
enum { EW_OP_NONE = 0, EW_OP_EQUIP = 1, EW_OP_CAPTURE = 2, EW_OP_RESTORED = 3 };
typedef struct {
    uint32_t ring[EW_MAXPOS];  // resolved bag index per position (EW_NONE = empty or not owned)
    uint32_t nat[2];           // bag index in game slot 0 / 1 of this style (EW_NONE = empty)
    int active;                // game slot in your hands (0 / 1)
    int loaded[2];             // ring position last seen / put in game slot 0 / 1 (-1 = unknown; <= -2: position -2 - v was re-picked in the
                               // mod menu while this slot held its old weapon: no capture back), kept by the caller between ticks
    uint32_t spare;            // restore only: a weapon of yours that may push another one out of a slot (EwSpareOk; EW_NONE = none)
} EwState;
#define EW_LOADED_SPARE (-2 - EW_MAXPOS)  // loaded[]: a spare weapon we put there, no ring position
typedef struct { int op; int slot; uint32_t idx; int pos; } EwPlan;

static inline int EwFind(const uint32_t* ring, uint32_t idx) {
    if (idx == EW_NONE) return -1;
    for (int p = 0; p < EW_MAXPOS; ++p) if (ring[p] == idx) return p;
    return -1;
}
static inline int EwCount(const uint32_t* ring) { int c = 0; for (int p = 0; p < EW_MAXPOS; ++p) c += ring[p] != EW_NONE; return c; }
// remember which ring position each game slot holds (call before EwPlanTick)
static inline void EwSync(EwState* s) {
    for (int j = 0; j < 2; ++j) { const int p = EwFind(s->ring, s->nat[j]); if (p >= 0) s->loaded[j] = p; }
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
    int k = EwFind(s->ring, s->nat[a]);
    if (k < 0 && s->loaded[a] <= -2 && -2 - s->loaded[a] < EW_MAXPOS) k = -2 - s->loaded[a];  // held weapon re-picked in the mod menu: go on from its position
    if (k < 0) return r;
    const int t = EwNext(s->ring, k, s->nat[a]);
    if (t < 0 || s->nat[x] == s->ring[t]) return r;
    r.op = EW_OP_EQUIP; r.slot = x; r.idx = s->ring[t]; r.pos = t;
    return r;
}
// ---- Control = Direct (human 2026-12-06: "R1+Dpad right (later: up) goes directly into the 3rd weapon slot") --------------------------------------
// The game's own swap stays between weapons 1 and 2: holding weapon 1 or 2, the put-away slot keeps the other of the two. Holding
// weapon 3 (reached with R1 + up), the put-away slot keeps the weapon you came from, so the game's swap goes back to it.
static inline EwPlan EwFollowDirect(const EwState* s) {
    EwPlan r = {EW_OP_NONE, -1, EW_NONE, -1};
    if (s->active != 0 && s->active != 1) return r;
    const int a = s->active, x = 1 - a, k = EwFind(s->ring, s->nat[a]);
    if (k != 0 && k != 1) return r;  // weapon 3 or unknown in hand: leave the put-away slot alone
    const int t = 1 - k;
    if (s->ring[t] == EW_NONE || s->nat[x] == s->ring[t]) return r;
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
    if (s->nat[a] == s->ring[2]) { if (s->nat[x] != EW_NONE) { r.op = EW_OP_SWAP; r.slot = x; } return r; }
    if (s->nat[x] == s->ring[2]) { r.op = EW_OP_SWAP; r.slot = x; r.idx = s->ring[2]; r.pos = 2; return r; }
    r.op = EW_OP_EQUIP; r.slot = x; r.idx = s->ring[2]; r.pos = 2;
    return r;
}
// ---- feature turned OFF: weapon 1 back into game slot 1 and weapon 2 into game slot 2, each into its own slot -----------------------
// The game's equip routine refuses a weapon that is in the other slot. So a weapon that sits in the wrong slot is pushed out first by a
// spare one (weapon 3, else any other weapon of yours), then it goes into its own slot. One equip per call, the put-away slot first; every
// call looks at the slots again, so a weapon switch in between or a game that was closed half way changes nothing. At most 3 equips.
// A weapon you put into a slot yourself meanwhile (the game's equipment menu) is that slot's weapon from then on (EwAdopt).
enum { EW_OP_NOSPARE = 5 };  // both weapons sit in the wrong slot and you own no other weapon of the style
static inline EwPlan EwAdopt(const EwState* s) {
    EwPlan r = {EW_OP_NONE, -1, EW_NONE, -1};
    for (int j = 0; j < 2; ++j) {
        if (s->nat[j] == EW_NONE || s->loaded[j] < 0 || EwFind(s->ring, s->nat[j]) >= 0) continue;
        r.op = EW_OP_CAPTURE; r.slot = r.pos = j; r.idx = s->nat[j];
        return r;
    }
    return r;
}
static inline EwPlan EwRestore(const EwState* s) {
    EwPlan r = {EW_OP_NONE, -1, EW_NONE, -1};
    const int a = s->active & 1, order[2] = {1 - a, a};
    uint32_t want[2] = {s->ring[0], s->ring[1]};  // EW_NONE = that weapon is gone or there never was one: the slot stays as it is
    if (want[0] == want[1]) want[1] = EW_NONE;
    for (int j = 0; j < 2; ++j) if (want[j] == EW_NONE && s->loaded[j] == EW_LOADED_SPARE) want[j] = s->ring[2];  // not a spare one we put there
    int wrong = 0;
    for (int i = 0; i < 2; ++i) {
        const int j = order[i];
        if (want[j] == EW_NONE || s->nat[j] == want[j]) continue;
        wrong = 1;
        if (s->nat[1 - j] == want[j]) continue;
        r.op = EW_OP_EQUIP; r.slot = j; r.idx = want[j]; r.pos = want[j] == s->ring[j] ? j : 2;
        return r;
    }
    if (!wrong) { r.op = EW_OP_RESTORED; return r; }
    if (s->spare == EW_NONE) { r.op = EW_OP_NOSPARE; return r; }
    const int j = want[a] != EW_NONE && s->nat[a] != want[a] ? a : 1 - a;  // j's weapon is in the other slot: the spare one goes there
    r.op = EW_OP_EQUIP; r.slot = 1 - j; r.idx = s->spare; r.pos = s->spare == s->ring[2] ? 2 : -1;
    return r;
}
// May this weapon be the spare one? In neither slot and not weapon 1 or 2 (the caller takes weapon 3 if it may be).
static inline int EwSpareOk(const EwState* s, uint32_t i) { return i != EW_NONE && i != s->nat[0] && i != s->nat[1] && i != s->ring[0] && i != s->ring[1]; }
// One settled tick. on = feature ON (a game-menu change is captured first, then the put-away slot follows the ring, EwFollow); restore =
// OFF with a pending restore.
// direct = Control Direct (EwFollowDirect instead of the 1 -> 2 -> 3 cycle).
static inline EwPlan EwPlanTickMode(const EwState* s, int on, int restore, int direct) {
    EwPlan r = {EW_OP_NONE, -1, EW_NONE, -1};
    if (s->active != 0 && s->active != 1) return r;
    if (on) { r = EwCapture(s); return r.op ? r : direct ? EwFollowDirect(s) : EwFollow(s); }
    if (restore) { r = EwAdopt(s); return r.op ? r : EwRestore(s); }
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
// Menu picker: next owned weapon of the style after `cur` (dir -1 / +1), skipping weapons already in the ring, with EW_NONE meaning
// "(empty)" as one stop of the cycle. ring = that style's resolved ring, except = the position being edited (its own weapon is allowed).
static inline uint32_t EwPickStep(uint32_t cur, int dir, const uint32_t* own, int n, const uint32_t* ring, int except) {
    // candidate list: EW_NONE, then every owned weapon not elsewhere in the ring
    int pos = 0, cnt = 1, i, k;
    for (i = 0; i < n; ++i) {
        const int at = EwFind(ring, own[i]);
        if (at >= 0 && at != except) continue;
        ++cnt;
        if (own[i] == cur) pos = cnt - 1;
    }
    k = ((pos + (dir < 0 ? -1 : 1)) % cnt + cnt) % cnt;
    if (k == 0) return EW_NONE;
    for (i = 0, cnt = 0; i < n; ++i) {
        const int at = EwFind(ring, own[i]);
        if (at >= 0 && at != except) continue;
        if (++cnt == k) return own[i];
    }
    return EW_NONE;
}
#endif
