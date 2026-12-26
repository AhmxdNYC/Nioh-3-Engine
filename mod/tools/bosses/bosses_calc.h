// bosses_calc.h - the Bosses tool's pure logic (no game access): the slot table (ids, states, event counters), resource-ref
// hand-over, the owner reservation, the despawn plan and its timings, the summon catalogue (mission -> character) and the bar wait.
// Game side: bosses_game.h. ABI: shared/abi/bosses_abi.h + summon_abi.h. Tests: tests/bosses_calc_test.c.
#pragma once
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include "../../shared/abi/bosses_abi.h"
#include "../../shared/abi/summon_abi.h"
#include "../../common/arena_tsv.h"

#define BS_MAX 32                 // tracked bosses at once (spawned + registered)
#define BS_NATIVE_MAX 8           // native HUD rows listed
#define BS_RES_TIMEOUT_MS 30000u  // Load::Character not ready by then: the summon fails (Training's SpawnTick: same 30 s)
#define BS_OWNER_WAIT_MS 3000u    // no free owner placement yet: keep trying this long, then the player owns it (team fix)
#define BS_APPEAR_MS 4000u        // CreateDynamic handle given but no actor in the table by then: failed
#define BS_FADE_AFTER_MS 3000u    // AUTOCLEAN: a dead boss stays this long (death animation), then fades
#define BS_DELETE_AFTER_MS 6000u  // GH #108: a dead / fading boss is deleted this long after the fade starts (never at once)
#define BS_RELEASE_AFTER_MS 1500u // resources released this long after the last actor using them is gone (Training's pool rule)
#define BS_BAR_VIS_MS 600u        // the bar waits until the screen is visible this long (Training's #9685 default)
#define BS_BAR_MAX_WAIT_MS 60000u

typedef struct {
    int id;              // > 0, never reused in a session; 0 = free entry
    int kind;            // N3_BK_*
    int state;           // N3_BS_*
    uint32_t chr, mission, handle, owner, flags;
    uint64_t actor;      // last actor seen for handle (game thread)
    uint32_t h0;         // actor +0 at the delete decision (identity for the delayed delete)
    char tag[16];
    float pos[4], yaw, dist;
    int reqd;            // 1 = this slot holds one Load::Character ref (one ResRelease owed)
    int bar;             // 1 = bar requested for it
    int del;             // 0 none, 1 delete planned at delAt, 2 done
    int fade;            // despawn asked for a fade first
    int despawn;         // despawn requested (game thread acts on it)
    uint64_t t0, tOwn, tCreated, deadAt, fadeAt, delAt, goneAt;
    uint64_t hp, hpMax;
} BsSlot;
typedef struct {
    BsSlot s[BS_MAX];
    int nextId;
    uint32_t ev[N3_BEV_KINDS];
} BsTable;

static inline void BsInit(BsTable* t) { memset(t, 0, sizeof *t); t->nextId = 0; }
static inline BsSlot* BsFind(BsTable* t, int id) {
    if (id <= 0) return 0;
    for (int i = 0; i < BS_MAX; ++i) if (t->s[i].id == id) return &t->s[i];
    return 0;
}
// a free entry (FREE state, or a finished GONE / FAILED slot with no ref and no pending delete); 0 = full
static inline int BsReusable(const BsSlot* s) {
    return !s->id || ((s->state == N3_BS_GONE || s->state == N3_BS_FAILED) && !s->reqd && s->del != 1);
}
static inline BsSlot* BsAlloc(BsTable* t, int kind, const char* tag) {
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < BS_MAX; ++i) {
            BsSlot* s = &t->s[i];
            if (pass == 0 ? s->id != 0 : !BsReusable(s)) continue;
            memset(s, 0, sizeof *s);
            s->id = ++t->nextId; s->kind = kind; s->state = N3_BS_LOADING;
            if (tag) snprintf(s->tag, sizeof s->tag, "%s", tag);
            return s;
        }
    return 0;
}
// state change; returns the event kind it counts (0 = none). Counters are monotonic (bosses_abi.h N3_BEV_*).
static inline int BsSetState(BsTable* t, BsSlot* s, int st) {
    if (!s || s->state == st) return 0;
    const int was = s->state;
    s->state = st;
    int ev = st == N3_BS_ALIVE && was == N3_BS_LOADING ? N3_BEV_SPAWNED : st == N3_BS_DEAD ? N3_BEV_DIED : st == N3_BS_GONE ? N3_BEV_GONE
           : st == N3_BS_FAILED ? N3_BEV_FAILED : 0;
    if (ev) t->ev[ev]++;
    return ev;
}
// slot_add: a mod reports the boss it has just created. The game puts the actor into its table a tick later (about 15 ms), so the slot
// starts without one. The same for a slot that is still listed under this handle: the respawned boss has the owner's handle again.
static inline void BsRegister(BsSlot* s, uint32_t handle, uint32_t chr, uint64_t now) {
    s->handle = handle; s->chr = chr; s->owner = handle >= 0x10000000u ? handle & 0x0FFFFFFFu : 0;
    s->state = N3_BS_ALIVE; s->t0 = now; s->actor = 0; s->hp = s->hpMax = 0; s->deadAt = 0;
}
// the handle has no actor in the table now: 1 = the boss is gone, 0 = a registered boss that has not appeared yet (t0 may be a little
// later than now: another thread can register between the tick's clock and its lock)
static inline int BsMissingIsGone(const BsSlot* s, uint64_t now) {
    return s->kind != N3_BK_EXTERNAL || s->actor || now >= s->t0 + BS_APPEAR_MS;
}
static inline int BsLive(const BsSlot* s) { return s->id && (s->state == N3_BS_LOADING || s->state == N3_BS_ALIVE || s->state == N3_BS_DEAD); }

// Resource refs. A slot that requested Load::Character holds one ref. When it ends (GONE / FAILED / despawned) another live slot of
// the same character takes the ref over instead of releasing it (releasing a character another boss still uses made
// that boss vanish). Returns the index that takes it, -1 = release it.
static inline int BsRefHeir(const BsTable* t, int from) {
    const BsSlot* f = &t->s[from];
    for (int i = 0; i < BS_MAX; ++i) {
        const BsSlot* s = &t->s[i];
        if (i == from || !s->id || s->reqd || s->chr != f->chr || s->kind != N3_BK_SPAWNED) continue;
        if (s->state == N3_BS_LOADING || s->state == N3_BS_ALIVE || s->state == N3_BS_DEAD || s->del == 1) return i;
    }
    return -1;
}
// 1 = this slot's ref is due for release / hand-over now (its actor is gone, the wait passed, no load running)
static inline int BsRefDue(const BsSlot* s, uint64_t now, int loading) {
    if (!s->reqd || loading) return 0;
    if (s->state != N3_BS_GONE && s->state != N3_BS_FAILED) return 0;
    if (s->del == 1) return 0;
    return now >= s->goneAt + BS_RELEASE_AFTER_MS;
}

// Owners: an owner placement used by one of our live slots is reserved (one CreateDynamic actor per owner); the player (owner 1)
// may own at most one of our live bosses (a second CreateDynamic with owner 1 returns the first one's handle).
static inline int BsOwnerReserved(const BsTable* t, uint32_t id) {
    for (int i = 0; i < BS_MAX; ++i) if (BsLive(&t->s[i]) && t->s[i].owner == id && id) return 1;
    return 0;
}
// owner pick result (1 = the player): what to do now. 1 = create, 0 = wait (try again next tick), -1 = fail
static inline int BsOwnerDecide(const BsTable* t, const BsSlot* self, uint32_t picked, uint64_t now) {
    if (picked > 1) return 1;
    if (now - self->tOwn < BS_OWNER_WAIT_MS) return 0;
    for (int i = 0; i < BS_MAX; ++i) if (&t->s[i] != self && BsLive(&t->s[i]) && t->s[i].owner == 1) return -1;
    return 1;
}

// Despawn plan for one slot. dead: ActorDeadNow; inTable: still in the actor table with its handle; fadeOk: 2BC5DC found.
enum { BS_DP_FORGET = 0, BS_DP_DELETE = 1, BS_DP_FADE = 2 };
static inline int BsDespawnPlan(int inTable, int dead, int wantFade, int fadeOk) {
    if (!inTable) return BS_DP_FORGET;
    (void)fadeOk; if (dead || wantFade) return BS_DP_FADE;  // no fade function: the game side still waits (delayed delete, GH #108)
    return BS_DP_DELETE;
}
// AUTOCLEAN timeline after death: fade at deadAt + BS_FADE_AFTER_MS, delete BS_DELETE_AFTER_MS after the fade
static inline int BsAutoFadeDue(const BsSlot* s, uint64_t now) {
    return (s->flags & N3_SP_AUTOCLEAN) && s->state == N3_BS_DEAD && !s->del && s->deadAt && now >= s->deadAt + BS_FADE_AFTER_MS;
}

// Bar wait (#9685): 1 = show now. visible = the screen is visible (no load cover, stage ready); *tVis tracks how long.
static inline int BsBarDue(uint64_t now, uint64_t t0, int visible, uint64_t* tVis) {
    if (now - t0 >= BS_BAR_MAX_WAIT_MS) return 1;
    if (!visible) { *tVis = 0; return 0; }
    if (!*tVis) *tVis = now;
    return now - *tVis >= BS_BAR_VIS_MS;
}

// ---- summon catalogue: Nioh3Bosses.tsv (the arena table format, common/arena_tsv.h) -> mission / character ----
#define BS_CAT_MAX 768
typedef struct { uint32_t mission, chr; uint8_t world, isS, summon; char name[80]; } BsCatRow;  // name: the longest row is 54 chars
typedef struct { BsCatRow r[BS_CAT_MAX]; int n; } BsCat;
// parse the whole text (modified in place); returns rows kept
static inline int BsCatParse(BsCat* c, char* text) {
    c->n = 0;
    for (char* line = text; line && *line && c->n < BS_CAT_MAX; ) {
        char* nl = strchr(line, '\n');
        if (nl) *nl = 0;
        N3ArenaTsvRow t;
        if (N3ArenaTsvParse(line, &t) && t.chr) {
            BsCatRow* r = &c->r[c->n++];
            memset(r, 0, sizeof *r);
            r->mission = t.mission; r->chr = t.chr; r->world = t.world;
            r->isS = t.id && t.id[0] == 'S';
            r->summon = t.kind && !strcmp(t.kind, "summon");
            snprintf(r->name, sizeof r->name, "%s", t.name ? t.name : "");
        }
        line = nl ? nl + 1 : 0;
    }
    return c->n;
}
// Training's SummonTok rule: a mission's own arena row (not an S<chr> row), else a summon-only row of that mission.
// byChr: any character the table knows (an unknown id is passed through: the caller asked for that character).
static inline uint32_t BsCatChr(const BsCat* c, uint32_t id, int byChr) {
    if (!id) return 0;
    if (byChr) return id;
    for (int i = 0; i < c->n; ++i) if (c->r[i].mission == id && !c->r[i].isS && !c->r[i].summon) return c->r[i].chr;
    for (int i = 0; i < c->n; ++i) if (c->r[i].mission == id && c->r[i].summon) return c->r[i].chr;
    return 0;
}
// every arena mission of a character (for its DLC lock: locked only when every one is DLC and not owned); -1 = more than cap
static inline int BsCatChrMissions(const BsCat* c, uint32_t chr, uint32_t* out, int cap) {
    int n = 0;
    for (int i = 0; i < c->n; ++i) {
        if (c->r[i].chr != chr || !c->r[i].mission || c->r[i].summon) continue;
        int seen = 0;
        for (int k = 0; k < n && k < cap; ++k) seen |= out[k] == c->r[i].mission;
        if (seen) continue;
        if (n >= cap) return -1;
        out[n++] = c->r[i].mission;
    }
    return n;
}
static inline const char* BsCatName(const BsCat* c, uint32_t chr) {
    for (int i = 0; i < c->n; ++i) if (c->r[i].chr == chr && c->r[i].name[0]) return c->r[i].name;
    return "";
}
// bosses v2 name(): the row name (full) or the boss's own name (cut before " ("; Training's Nioh3Training_BossName rule). 1 = found.
static inline int BsCatNameCopy(const BsCat* c, uint32_t chr, int full, char* out, int cap) {
    if (!out || cap <= 0) return 0;
    out[0] = 0;
    if (!chr) return 0;
    const char* n = BsCatName(c, chr);
    if (!n[0]) return 0;
    const char* p = full ? 0 : strstr(n, " (");
    snprintf(out, (size_t)cap, "%.*s", p ? (int)(p - n) : (int)strlen(n), n);
    return 1;
}

// bosses v4 catalogue(): a table file's text (rules: bosses_abi.h). 0 = no such file, or empty.
static inline int BsTextCopy(const char* path, char* out, int cap) {
    FILE* f = fopen(path, "rb");
    long len;
    size_t got = 0;
    if (out && cap > 0) out[0] = 0;
    if (!f) return 0;
    len = fseek(f, 0, SEEK_END) ? 0 : ftell(f);
    if (len <= 0 || len > (16 << 20) || fseek(f, 0, SEEK_SET)) { fclose(f); return 0; }
    if (out && cap > 0) {
        const size_t want = (size_t)(len < cap ? len : cap - 1);
        got = fread(out, 1, want, f);
        out[got] = 0;
        if (got != want) { out[0] = 0; len = 0; }
    }
    fclose(f);
    return (int)len;
}

// Native boss fight from the game's boss HUD rows (tool-placed and Training bars excluded), sampled outside loads:
// returns N3_BEV_BOSSMODE_START when rows appear, N3_BEV_BOSSMODE_END when they all leave and the last sample read every one dead
// (a win), else 0. A load in between keeps the last sample (no rows are read during a load).
typedef struct { int open, allDead; } BsMode;
static inline int BsModeStep(BsMode* m, int rows, int dead) {
    if (rows > 0) { const int ev = m->open ? 0 : N3_BEV_BOSSMODE_START; m->open = 1; m->allDead = dead >= rows; return ev; }
    if (!m->open) return 0;
    const int won = m->allDead;
    m->open = 0; m->allDead = 0;
    return won ? N3_BEV_BOSSMODE_END : 0;
}
// The player's alive -> dead edge (HP state +0x48 == 1, the read Jumpscare and Boss Rush use). known = 0 (no player / loading)
// forgets the last state, so a reload never counts. Returns 1 once per death.
typedef struct { int seen, dead; } BsLife;
static inline int BsLifeStep(BsLife* l, int known, int dead) {
    if (!known) { l->seen = 0; l->dead = 0; return 0; }
    const int edge = l->seen && !l->dead && dead;
    l->seen = 1; l->dead = dead;
    return edge;
}

// fill an N3BossInfo from a slot (only what fits in out->size)
static inline void BsInfoFill(const BsSlot* s, N3BossInfo* out) {
    N3BossInfo i;
    uint32_t sz = out->size && out->size < sizeof i ? out->size : (uint32_t)sizeof i;
    memset(&i, 0, sizeof i);
    i.size = sz; i.slot = s->id; i.kind = s->kind; i.state = s->state; i.chr = s->chr; i.handle = s->handle; i.actor = s->actor;
    i.hp = s->hp; i.hp_max = s->hpMax; i.owner_placement = s->owner; i.mission = s->mission;
    memcpy(i.owner, s->tag, sizeof i.owner);
    memcpy(out, &i, sz);
}
// v5: the favourites: ids in the order they were marked, one a line in the file. A line that is no id is dropped, so a damaged file loses that
// line and nothing else.
#define BS_FAV_MAX 1024
#define BS_FAV_ID 32
typedef struct { int n; char id[BS_FAV_MAX][BS_FAV_ID]; } BsFavs;
static inline int BsFavIdOk(const char* id, int n) {
    if (!id || n < 1 || n >= BS_FAV_ID) return 0;
    for (int i = 0; i < n; ++i) {
        const char c = id[i];
        if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_' || c == '-')) return 0;
    }
    return 1;
}
static inline int BsFavAt(const BsFavs* f, const char* id) {
    for (int i = 0; id && i < f->n; ++i) if (!strcmp(f->id[i], id)) return i;
    return -1;
}
static inline int BsFavPut(BsFavs* f, const char* id, int len, int on) {  // 1 = the list is as asked, 0 = no id or full
    char k[BS_FAV_ID];
    if (!BsFavIdOk(id, len)) return 0;
    memcpy(k, id, (size_t)len); k[len] = 0;
    const int at = BsFavAt(f, k);
    if (on && at < 0) { if (f->n >= BS_FAV_MAX) return 0; memcpy(f->id[f->n++], k, (size_t)len + 1); }
    else if (!on && at >= 0) { --f->n; memmove(f->id[at], f->id[at + 1], (size_t)(f->n - at) * BS_FAV_ID); }
    return 1;
}
static inline void BsFavParse(BsFavs* f, const char* text) {
    f->n = 0;
    while (*text) {
        const int n = (int)strcspn(text, "\r\n");
        BsFavPut(f, text, n, 1);
        text += n;
        text += strspn(text, "\r\n");
    }
}

// v3 hp_set: thou / 1000 of max, at least 1, never above max (0 = bad arguments: no max or thou < 1). Exact for any max (no overflow).
static inline uint64_t BsHpFromThou(uint64_t max, int thou) {
    if (!max || thou < 1) return 0;
    if (thou > 1000) thou = 1000;
    uint64_t t = max / 1000 * (uint64_t)thou + (max % 1000) * (uint64_t)thou / 1000;
    if (t < 1) t = 1;
    if (t > max) t = max;
    return t;
}
