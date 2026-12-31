// gs_calc.h - Guardian Spirit attacks: when the last hit is over, and how fast each part plays (pure C, no game access).
// The 56 attacks are known by the skill word of the action row (+0xDC). An attack can run over several actions. Where it can go on
// is in the game's own data: the row's "next" (+0xE0) and the action's follow-up list (records of 0x80 bytes: targets, frame window,
// kind). "Past the last hit" is only said when neither this action nor any action it can still go on to has a hit left.
// Tests: mod/combatflow/tests/gs_calc_test.c and gs_archive_test.py (the game's real table).
#ifndef N3_GS_CALC_H
#define N3_GS_CALC_H
#include <stdint.h>
#include <string.h>

// Sorted table of all 56 Guardian Spirit skill words (from the game's Guardian Spirit table, Samurai & Ninja).
static const uint16_t k_gs_words[56] = {
    0x04C6, 0x096F, 0x0BE1, 0x0CB8, 0x1051, 0x1CFA, 0x1D35, 0x233F, 0x286B, 0x2DE3, 0x3488, 0x3A09, 0x3A12, 0x4346,
    0x4625, 0x496C, 0x4DA8, 0x4F42, 0x6498, 0x64F5, 0x6C60, 0x6FD1, 0x743E, 0x76AC, 0x7F21, 0x801A, 0x8252, 0x8460,
    0x86BA, 0x885E, 0x88CB, 0x8973, 0x8A52, 0x948B, 0x96DE, 0x9A7C, 0xA76C, 0xA9E9, 0xB05D, 0xB522, 0xBC3B, 0xBE8E,
    0xC144, 0xC227, 0xC247, 0xC5D0, 0xC8F0, 0xCA3D, 0xD59D, 0xDD21, 0xDDDE, 0xE615, 0xEC6F, 0xF531, 0xFC53, 0xFE45,
};

static inline int GsIsSpiritWord(uint32_t word) {
    int lo = 0, hi = 55;
    if (word > 0xFFFFu) return 0;
    while (lo <= hi) {
        const int m = (lo + hi) >> 1;
        if (k_gs_words[m] == (uint16_t)word) return 1;
        if (k_gs_words[m] < (uint16_t)word) lo = m + 1;
        else hi = m - 1;
    }
    return 0;
}

enum {
    GS_AFTER_OFF = 0,
    GS_AFTER_SPEED = 1,
    GS_AFTER_END = 2,
    GS_MAX_ACTS = 512,
    GS_MAX_CHAIN = 8,
    GS_MAX_SEEN = 24,
    GS_MAX_FOLLOW = 8,
    GS_ALWAYS = 0x7FFF,      // a follow-up window that stays open to the end of the action
    GS_EXIT_GROUND = 17000,
    GS_EXIT_AIR = 1009,
    GS_EV_SUMMON = 10001,
    GS_EV_TRIG_HIT = 10195,
    GS_EVENT_PAD = 4,        // frames after a summon / send-out / trigger event, so the game has surely handled it
    GS_SPEED_MIN = 50,
    GS_SPEED_MAX = 300,
    GS_WINDUP_MIN = 50,
    GS_WINDUP_MAX = 300,
    GS_AFTER_MIN = 100,
    GS_AFTER_MAX = 500,
};

typedef struct {
    int overallSpeed;     // 50..300 %, 100 = vanilla (start to finish)
    int windupSpeed;      // 50..300 %, 100 = vanilla (before first hitbox / release)
    int afterMode;        // GS_AFTER_OFF / GS_AFTER_SPEED / GS_AFTER_END
    int afterSpeed;       // 100..500 %, used when afterMode == GS_AFTER_SPEED
    int includeSummon;    // 1 = also speed up / end summon-pose skills after spirit spawns + scale spirit actor
} GsCfg;

static inline int GsClamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline GsCfg GsSanitize(GsCfg c) {
    c.overallSpeed = GsClamp(c.overallSpeed, GS_SPEED_MIN, GS_SPEED_MAX);
    c.windupSpeed = GsClamp(c.windupSpeed, GS_WINDUP_MIN, GS_WINDUP_MAX);
    c.afterMode = GsClamp(c.afterMode, GS_AFTER_OFF, GS_AFTER_END);
    c.afterSpeed = GsClamp(c.afterSpeed, GS_AFTER_MIN, GS_AFTER_MAX);
    c.includeSummon = c.includeSummon ? 1 : 0;
    return c;
}
static inline int GsAnyActive(const GsCfg* c) {
    return c->overallSpeed != 100 || c->windupSpeed != 100 || c->afterMode != GS_AFTER_OFF;
}

// One follow-up of an action (game record of 0x80 bytes) that stays in the same attack.
typedef struct {
    uint16_t tgt;
    int16_t end;              // last frame it can be taken, GS_ALWAYS = to the end of the action
} GsFollow;

// What one action of the loaded action file does (descriptor [P+0x30]).
typedef struct {
    uint16_t id;
    uint16_t next;
    uint32_t skill;
    uint16_t mot;             // motion id: a follow-up with the same motion goes on at the same frame
    uint16_t firstHit;        // first frame of a hitbox, a hitting send-out or a trigger (0xFFFF = none)
    uint16_t firstSummon;     // frame of the first summon event (0xFFFF = none)
    int32_t lastHit;          // first frame after the last of them, 0 = none
    int32_t lastSummon;       // same for the summon events, 0 = none
    uint8_t untimedUnknown;   // damaging hitbox without any frame: this action's last hit is not known
    uint8_t nf;
    GsFollow f[GS_MAX_FOLLOW];
} GsActInfo;

typedef struct {
    uint64_t descPtr;
    uint64_t check[4];   // the descriptor's own pointers and count: a file loaded later at the same address is read anew
    int n;
    GsActInfo acts[GS_MAX_ACTS];
} GsFile;

// Parse one action's 192-byte hitbox rows + 16 events into GsActInfo.
static inline uint16_t GsU16(const uint8_t* p, int o) { uint16_t v; memcpy(&v, p + o, 2); return v; }

static inline void GsMaxI(int32_t* m, int32_t v) { if (v > *m) *m = v; }

static inline void GsSummarizeAct(GsActInfo* a, uint16_t id, uint16_t next, uint32_t skill, uint16_t mot,
                                  const uint8_t* hbRows, int nhb,
                                  const uint16_t* evId, const uint16_t* evFrame, const uint8_t* evMayHit, int nev) {
    memset(a, 0, sizeof *a);
    a->id = id;
    a->next = next;
    a->skill = skill;
    a->mot = mot;
    a->firstHit = 0xFFFFu;
    a->firstSummon = 0xFFFFu;
    int untimed = 0, trig = 0;
    int32_t untimedLen = 0, lastTrig = 0;
    for (int i = 0; i < nhb; ++i) {
        const uint8_t* r = hbRows + (size_t)i * 192u;
        const uint16_t s = GsU16(r, 8), ef = GsU16(r, 10), ln = GsU16(r, 12);
        if (s == 0xFFFFu) {
            if (GsU16(r, 16) || GsU16(r, 18)) { untimed = 1; GsMaxI(&untimedLen, ln); }
            continue;
        }
        if (s < a->firstHit) a->firstHit = s;
        // no end and no length = open until the game closes it: the live hitbox count decides, a few frames after it began
        const int32_t end = ef != 0xFFFFu ? (int32_t)ef : ln ? (int32_t)s + ln : (int32_t)s + GS_EVENT_PAD;
        GsMaxI(&a->lastHit, end < s ? s : end);
    }
    int spawn = 0;
    for (int k = 0; k < nev; ++k) {
        const uint16_t e = evId[k], f = evFrame[k];
        if (!e || e == 0xFFFFu) continue;
        if (e >= 20000u) {
            if (evMayHit && !evMayHit[k]) continue;
            spawn = 1;
            if (f < a->firstHit) a->firstHit = f;
            GsMaxI(&a->lastHit, (int32_t)f + GS_EVENT_PAD);
        } else if (e == GS_EV_TRIG_HIT) {
            trig = 1;
            if (f < a->firstHit) a->firstHit = f;
            GsMaxI(&lastTrig, f);
        } else if (e == GS_EV_SUMMON) {
            if (f < a->firstSummon) a->firstSummon = f;
            GsMaxI(&a->lastSummon, (int32_t)f + GS_EVENT_PAD);
        }
    }
    if (trig) GsMaxI(&a->lastHit, lastTrig + GS_EVENT_PAD + (untimed ? untimedLen : 0));
    if (untimed && !trig && !spawn && !a->lastHit) a->untimedUnknown = 1;
}

// Add one follow-up. end < 0 = the game does not test the window. When the list is full the action counts as "may still hit".
static inline void GsAddFollow(GsActInfo* a, uint16_t tgt, int end) {
    if (tgt == 0xFFFFu) return;
    if (a->nf >= GS_MAX_FOLLOW) { a->untimedUnknown = 1; return; }
    a->f[a->nf].tgt = tgt;
    a->f[a->nf++].end = (int16_t)(end < 0 || end > GS_ALWAYS ? GS_ALWAYS : end);
}

static inline const GsActInfo* GsFindAct(const GsFile* f, uint16_t id) {
    if (!f) return 0;
    for (int i = 0; i < f->n && i < GS_MAX_ACTS; ++i)
        if (f->acts[i].id == id) return &f->acts[i];
    return 0;
}

// Read one follow-up record (0x80 bytes) of the action with row `row`. 0 = switched off.
// Bounds -100..-106 name a word of the row; kind 0xFF = switched off (as Soul Cores reads them, proven there). The two flag bits it
// also takes for "off" are ignored here: 0x8252 and 0x801A reach their hits over such records, so they count as possible.
static inline int GsReadFollow(const uint8_t* rec, const uint8_t* row, uint16_t tgt[6], int* end) {
    static const uint16_t kRef[7] = {0x100, 0x24, 0x102, 0xE8, 0xEA, 0x26, 0xEE};
    int16_t e;
    if (rec[0x19] == 0xFF) return 0;
    memcpy(&e, rec + 0x0E, 2);
    if (e <= -100 && e >= -106) e = (int16_t)GsU16(row, kRef[-100 - e]);
    *end = e < 0 ? GS_ALWAYS : e;
    for (int i = 0; i < 6; ++i) tgt[i] = GsU16(rec, 2 * i);
    return 1;
}

// Keep a follow-up record of action a when it stays in the same attack (same skill word). All actions must be summarized first.
static inline void GsTakeFollow(const GsFile* f, GsActInfo* a, const uint8_t* rec, const uint8_t* row) {
    uint16_t tgt[6]; int end;
    if (!GsReadFollow(rec, row, tgt, &end)) return;
    for (int i = 0; i < 6; ++i) {
        const GsActInfo* t = tgt[i] == 0xFFFFu ? 0 : GsFindAct(f, tgt[i]);
        if (t && t->skill == a->skill) GsAddFollow(a, tgt[i], end);
    }
}

static inline int GsActFirstFrame(const GsActInfo* a) {
    if (!a) return -1;
    if (a->firstHit != 0xFFFFu) return a->firstHit;
    return a->firstSummon != 0xFFFFu ? a->firstSummon : -1;
}

// Frame from which this action itself has nothing left (0 = it never had anything).
static inline int GsActLastFrame(const GsActInfo* a) {
    return !a ? 0 : a->lastHit > a->lastSummon ? a->lastHit : a->lastSummon;
}

static inline int GsActHasAnyHit(const GsActInfo* a) { return a && (GsActLastFrame(a) > 0 || a->untimedUnknown); }

static inline int GsIsTerminalExit(uint16_t id) {
    return id == GS_EXIT_GROUND || id == GS_EXIT_AIR || id <= 3;
}

enum {
    GS_ST_NONE = 0,       // not in a Guardian Spirit skill
    GS_ST_WINDUP = 1,     // before the first hit / send-out
    GS_ST_ACTIVE = 2,     // after the first hit, hits left here or in an action it can still go on to
    GS_ST_COLLIDER = 3,   // nothing left in the data, but a live hitbox is still open
    GS_ST_PAST_HIT = 4,   // the last hit is over
    GS_ST_UNKNOWN = 5,    // not readable, or its last hit is not known: plays as in the game
};

// Can the attack still hit in an action it can go on to? `frame` = where action `id` is now, below 0 = at its start.
// own = also count the action's own hits left. seenAt keeps the earliest frame each action was looked at, so loops end.
typedef struct { uint16_t id; float at; } GsSeen;
static inline int GsMayHitLater(const GsFile* f, const GsActInfo* a, float frame, int own, GsSeen* seen, int* nSeen) {
    if (own && (a->untimedUnknown || (GsActLastFrame(a) > 0 && (float)GsActLastFrame(a) > frame))) return 1;
    if (own) {
        for (int i = 0; i < *nSeen; ++i)
            if (seen[i].id == a->id) { if (seen[i].at <= frame) return 0; seen[i].at = frame; goto go; }
        if (*nSeen >= GS_MAX_SEEN) return 1;
        seen[*nSeen].id = a->id; seen[(*nSeen)++].at = frame;
    }
go:;
    const GsActInfo* n = GsIsTerminalExit(a->next) ? 0 : GsFindAct(f, a->next);
    if (n && GsMayHitLater(f, n, -1.f, 1, seen, nSeen)) return 1;
    for (int i = 0; i < a->nf; ++i) {
        if (frame >= 0.f && a->f[i].end != GS_ALWAYS && frame > (float)a->f[i].end) continue;  // window over
        const GsActInfo* t = GsFindAct(f, a->f[i].tgt);
        if (t && GsMayHitLater(f, t, t->mot == a->mot && t->id != a->id ? frame : -1.f, 1, seen, nSeen)) return 1;
    }
    return 0;
}

// Can the attack go from `from` to `to` in one step? Otherwise `to` is a new use of the attack.
static inline int GsLeadsTo(const GsFile* f, uint16_t from, uint16_t to) {
    const GsActInfo* a = GsFindAct(f, from);
    if (!a) return 0;
    if (a->next == to) return 1;
    for (int i = 0; i < a->nf; ++i) if (a->f[i].tgt == to) return 1;
    return 0;
}

typedef struct {
    int state;            // GS_ST_*
    int firstFrame;       // resolved first hitbox / release frame of current action (-1 if none)
    int lastFrame;        // resolved last hitbox / release frame of current action (0 if post-hit follow-up)
    uint16_t exitAct;     // terminal exit action at end of chain (17000, 1009, or 2), 0xFFFF if none/loop
    int canEnd;           // 1 = safe to force-end via SetActionID(ctrl, exitAct)
} GsEval;

// Where the attack is now. prevHit = an earlier action of this same use already hit or sent something out.
// openHits = live hitboxes of the player. includeSummon = 0: a pose that only calls a spirit plays on as in the game.
static inline GsEval GsEvalAction(const GsFile* f, uint16_t actId, float frame, int openHits, int includeSummon, int prevHit) {
    GsEval ev = {GS_ST_UNKNOWN, -1, 0, 0xFFFFu, 0};
    const GsActInfo* cur = GsFindAct(f, actId);
    if (!cur || !(frame == frame)) return ev;
    ev.firstFrame = GsActFirstFrame(cur);
    ev.lastFrame = GsActLastFrame(cur);

    uint16_t walk = cur->next;  // the way out: the first standard action after this attack's own
    for (int d = 0; d < GS_MAX_CHAIN && walk != 0xFFFFu; ++d) {
        if (GsIsTerminalExit(walk)) { ev.exitAct = walk; break; }
        const GsActInfo* nx = GsFindAct(f, walk);
        if (!nx || nx->next == walk) break;
        walk = nx->next;
    }

    const int began = prevHit || openHits > 0 || (ev.firstFrame >= 0 && frame >= (float)ev.firstFrame);
    GsSeen seen[GS_MAX_SEEN]; int nSeen = 0;
    if (!began) {
        // before the first hit; an attack that never hits by itself (nothing here, nothing later) is left alone
        ev.state = ev.firstFrame >= 0 || GsMayHitLater(f, cur, frame, 0, seen, &nSeen) ? GS_ST_WINDUP : GS_ST_UNKNOWN;
        return ev;
    }
    if (cur->untimedUnknown) return ev;
    if (frame < (float)ev.lastFrame || GsMayHitLater(f, cur, frame, 0, seen, &nSeen)) { ev.state = GS_ST_ACTIVE; return ev; }
    if (openHits > 0) { ev.state = GS_ST_COLLIDER; return ev; }
    if (!includeSummon && cur->firstHit == 0xFFFFu && cur->lastSummon > 0) { ev.state = GS_ST_ACTIVE; return ev; }
    ev.state = GS_ST_PAST_HIT;
    ev.canEnd = GsIsTerminalExit(ev.exitAct);
    return ev;
}

// Compute the motion speed % to return from ComputeMotionSpeed for the player during a Guardian Spirit skill.
static inline int GsSpeedPct(const GsCfg* c, const GsEval* ev) {
    if (!c || !ev || ev->state == GS_ST_NONE) return 100;
    if (ev->state == GS_ST_WINDUP && c->windupSpeed != 100) {
        return GsClamp((c->overallSpeed * c->windupSpeed + 50) / 100, 25, GS_AFTER_MAX);
    }
    if (ev->state == GS_ST_PAST_HIT && c->afterMode == GS_AFTER_SPEED) {
        return c->afterSpeed > c->overallSpeed ? c->afterSpeed : c->overallSpeed;
    }
    return c->overallSpeed;
}

#endif  // N3_GS_CALC_H
