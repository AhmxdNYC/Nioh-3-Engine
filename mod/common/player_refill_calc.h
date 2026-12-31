// player_refill_calc.h - what the game gives back at a shrine and at every mission start, read out of its own code. Player::RecoverFullAndItem (found by name)
// calls recover(manager, 1, 0); near that function's end stands what the 1 is for: "if (!mode(modeAt)) { cores(items); stock(items); }".
//   recover(manager, 0, 0)   health, Ki, ailments, buffs and debuffs.
//   cores(items)             builds the list of the soul core uses again from the equipped soul cores. The game does it at every world start, so what a save says
//                            about that list never counts.
//   stock(items)             elixirs and the like up to the basic number, and after that out of the storehouse. NOT called, for the storehouse: player_items_calc.h.
// Every ?? is a field offset or a call. No game address. Pure: mod/tools/trips/tests/trips_refill_test.c, on the dumps player_refill_patterns_test.py.
#ifndef N3_PLAYER_REFILL_CALC_H
#define N3_PLAYER_REFILL_CALC_H
#include "player_style_calc.h"
enum { N3RF_RECOVER = 0, N3RF_ARTS = 1, N3RF_AMRITA = 2, N3RF_N = 3 };
static const N3ScriptFn kN3RfFn[N3RF_N] = {
    {"Player::RecoverFullAndItem", "48 8B 0D ?? ?? ?? ?? 45 33 C0 B2 01 E8 ?? ?? ?? ??"},
    {"Player::IsSamuraiReinforceGaugeFull", "F3 0F 10 80 ?? ?? ?? ?? 0F 2F 80 ?? ?? ?? ??"},
    {"Player::FillAmritaGauge", "8B 93 ?? ?? ?? ?? 48 8D 8B ?? ?? ?? ?? E8 ?? ?? ?? ??"},
};
static const char kN3RfItems[] = "48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 66 85 C0 75 ?? 48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ??";
// Health the enemies of the Crucible have taken away for good (the bar's dead part): recover() fills only up to "most minus that" and leaves it. The game keeps it in the
// character's health block; its own "how much may he have" reads both numbers: most - [+ last ??]. Reached from recover(): heal -> set -> room. Its mission code sets it to 0 the same way.
static const char kN3RfHeal[] = "48 83 C1 ?? E8 ?? ?? ?? ??", kN3RfSet[] = "48 8B 51 ?? 48 85 D2 74 ?? E8 ?? ?? ?? ??";
static const char kN3RfRoom[] = "48 8B 51 ?? 4C 8B C1 48 85 D2 74 ?? 44 8B CA 41 BA 01 00 00 00 44 2B 49 ??";
#define N3RF_LOOK 0x400  // the items' part is this near the start of recover()
typedef struct {
    const uint8_t *manager, *recover;             // recover(*(u64*)manager, 0, 0)
    const uint8_t *modeAt, *mode, *items, *cores, *stock; // mode(*(u64*)modeAt) == 0: cores(*(u64*)items); stock is only read, never called
    uint32_t arts, artsMax;                       // Arts Proficiency: floats at [character + status] + these. Only read, for the log: no refill touches it
    uint32_t amrita, amritaMax; const uint8_t* amritaSet;  // the gauge object there, its most as a whole number; amritaSet(gauge, whole number) is the game's own way
    uint32_t lost;                                // u64 at [character + status] + this: the health that is held back. 0 = not on this game version
} N3RfOffs;
static inline int N3RfIn(const uint8_t* p, const uint8_t* lo, const uint8_t* hi) { return p >= lo && p < hi; }
static inline uint32_t N3RfLost(const uint8_t* recover, const uint8_t* lo, const uint8_t* hi) {
    const uint8_t *h = N3PsPlace(recover, 0x100, kN3RfHeal), *f = h ? N3PsCall(h, 5) : 0;
    const uint8_t *s = f && N3RfIn(f, lo, hi - 0x20) ? N3PsPlace(f, 0x20, kN3RfSet) : 0, *t = s ? N3PsCall(s, 10) : 0;
    if (!t || !N3RfIn(t, lo, hi - 0x80)) return 0;
    for (int i = 0; i < 0x60; ++i) {
        const uint8_t* r = t[i] == 0xE8 ? N3PsCall(t + i, 1) : 0;
        if (r && N3RfIn(r, lo, hi - 0x40) && N3PsMatch(r, r + 0x40, kN3RfRoom) && r[3] == s[3] && h[3] + r[3] == 0x50 && h[3] + r[24] > 0x58 && h[3] + r[24] < 0x80 && !(r[24] & 7)) return (uint32_t)(h[3] + r[24]);
    }
    return 0;
}
// m = the three places (0 = not found), [lo, hi) = the game's image. Returns: 1 = recover, 2 = soul core uses, 4 = Arts Proficiency, 8 = Amrita gauge.
static inline int N3RfDecode(const uint8_t* const m[N3RF_N], const uint8_t* lo, const uint8_t* hi, N3RfOffs* o) {
    int can = 0;
    memset(o, 0, sizeof *o);
    if (m[N3RF_RECOVER]) {
        const uint8_t *g = N3PsCall(m[N3RF_RECOVER], 3), *f = N3PsCall(m[N3RF_RECOVER], 13);
        if (N3RfIn(g, lo, hi - 8) && N3RfIn(f, lo, hi - N3RF_LOOK) && f != g) {
            o->manager = g; o->recover = f; can |= 1; o->lost = N3RfLost(f, lo, hi);
            const uint8_t* i = N3PsPlace(f, N3RF_LOOK, kN3RfItems);
            if (i) {
                const uint8_t *ma = N3PsCall(i, 3), *mo = N3PsCall(i, 8), *a = N3PsCall(i, 20), *c = N3PsCall(i, 25), *a2 = N3PsCall(i, 32), *st = N3PsCall(i, 37);
                if (a == a2 && c != st && c != mo && st != mo && N3RfIn(ma, lo, hi - 8) && N3RfIn(mo, lo, hi) && N3RfIn(a, lo, hi - 8) && N3RfIn(c, lo, hi)) {
                    o->modeAt = ma; o->mode = mo; o->items = a; o->cores = c; o->stock = st; can |= 2;
                }
            }
        }
    }
    if (m[N3RF_ARTS]) {
        o->arts = N3PsU32(m[N3RF_ARTS], 4); o->artsMax = N3PsU32(m[N3RF_ARTS], 11);
        if (o->artsMax == o->arts + 4 && o->arts < 0x8000 && !(o->arts & 3)) can |= 4;
    }
    if (m[N3RF_AMRITA]) {
        o->amritaMax = N3PsU32(m[N3RF_AMRITA], 2); o->amrita = N3PsU32(m[N3RF_AMRITA], 9); o->amritaSet = N3PsCall(m[N3RF_AMRITA], 14);
        if (o->amrita < 0x8000 && !(o->amrita & 7) && o->amritaMax == o->amrita + 0x18 && N3RfIn(o->amritaSet, lo, hi)) can |= 8;
    }
    return can;
}
// A gauge goes back up to what it was when the fight began: never down, never over its own most. A broken number is left alone.
static inline float N3RfBack(float now, float began, float most) {
    if (!(most > 0) || !(most <= 100000.f) || !(now >= 0) || !(now <= most) || !(began >= 0)) return now;
    if (began > most) began = most;
    return began > now ? began : now;
}

// Up or down: each try of a trial begins with the gauge the trial began with. A broken number is left alone.
static inline float N3RfSame(float now, float began, float most) {
    if (!(most > 0) || !(most <= 100000.f) || !(now >= 0) || !(now <= most) || !(began >= 0)) return now;
    return began > most ? most : began;
}

// ---- one refill asked for. It waits for a moment in which the player can take it, is given once, and is forgotten after 60 s. A fight that loads its mission
// (load = 1): after that load, once he stood there for 3 s, because the game's own refill at a mission start comes first.
#define N3RF_WAIT_MS 60000u
#define N3RF_LOAD_MS 300000u
#define N3RF_STAND_MS 3000u
typedef struct { char owner[25]; int on, first, load, saw; uint32_t t, tReady; } N3RfAsk;  // first: a new fight, not the same one again
enum { N3RF_NOTHING = 0, N3RF_WAITS = 1, N3RF_GIVE = 2, N3RF_LATE = 3 };
static inline int N3RfAskSet(N3RfAsk* a, const char* owner, int on, uint32_t now) {  // 1 = taken (or taken back), 0 = no owner, or not his
    if (!owner || !*owner) return 0;
    if (a->on && strncmp(a->owner, owner, 24)) return 0;
    if (!on) { a->on = 0; return 1; }
    if (a->on) return 1;  // pressed twice: still one refill
    memset(a, 0, sizeof *a); strncpy(a->owner, owner, 24); a->on = 1; a->t = now;
    return 1;
}
static inline int N3RfAskStep(N3RfAsk* a, int loading, int ready, uint32_t now) {  // ready: a player who is alive, no load, not online
    if (!a->on) return N3RF_NOTHING;
    if (now - a->t > (a->load ? N3RF_LOAD_MS : N3RF_WAIT_MS)) { a->on = 0; return N3RF_LATE; }
    if (loading) a->saw = 1;
    if (!ready || (a->load && !a->saw)) { a->tReady = 0; return N3RF_WAITS; }
    if (a->load) { if (!a->tReady) a->tReady = now ? now : 1; if (now - a->tReady < N3RF_STAND_MS) return N3RF_WAITS; }
    a->on = 0;
    return N3RF_GIVE;
}
#endif
