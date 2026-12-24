// user 2026-12-23 'Pick a move to repeat' with move states. Pure logic, shared by Nioh3Training (records live, owns the file) and
// Nioh3BossRematch (Boss moves page: state filter, names, state match on Repeat). No game reads here.
//
// A boss move is counted in the state the boss was in when the move STARTED:
//   MS_REG   regular
//   MS_DARK  Dark Realm (the boss's own Dark Realm sphere is on: DrIsOn, 9BB014)
//   MS_LOW   low-HP phase: the boss already did its phase-change action in this life (a row with phase = 1; Demon of Pride 0x4E42 from
//            neutral / 0x4E44 after a Ki-break get-up: his '+1000' blue-fire twins follow only these in every logged fight); a boss with
//            no phase-change row: HP <= [Summon] MoveStateLowHpPct (default 34) of max
// Low HP wins over Dark Realm (Demon of Pride reaches its 3rd state inside the Dark Realm). The move's state for the menu is MsOnly().
//
// File Nioh3Training_boss_moves.tsv (Mods\Training, tab separated, CRLF):
//   chr  action_id  regular  dark_realm  low_hp  ms_total  hp_min_pct  phase  script  name
// script (user 2026-12-23, tools/re/boss_ai_scripts.py, from the boss AI scripts: plan table + behaviour trees + move-file transitions):
//   0 = unknown, 1 = an attack the boss's AI starts (regular), 2 = an attack the AI starts only in its later phase (Demon of Pride blue
//   fire; flag-gated in the move file and seen only after the phase change), 9 = in the move file but the AI never starts it (hidden).
//   A file without the script column (written before it existed) loads with script 0 everywhere.
// A name a person wrote (or the seed from tools/re/boss_move_states.py) is kept; the mod never overwrites a non-empty name.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MS_REG = 0, MS_DARK = 1, MS_LOW = 2, MS_N = 3 };
enum { MS_CAP = 4096, MS_NAME = 64, MS_ANY = -2, MS_UNSEEN = -1 };
typedef struct {
    uint32_t chr, id;
    uint32_t n[MS_N];  // starts seen in each state
    uint32_t ms;       // total run time (ms) over every start
    uint8_t hpMin;     // lowest boss HP % seen at a start, 0 = unknown
    uint8_t phase;     // 1 = this action is the boss's phase change (low-HP state from here on), 2 = not the boss's own action (an extra
                       // layer the game plays with another move, Demon of Pride 0x7530-0x7532 blue projectiles): never offered in the picker
    uint8_t script;    // MS_SCRIPT_* (0 = unknown)
    uint8_t pad;
    char name[MS_NAME];
} MsRow;
enum { MS_SCRIPT_NONE = 0, MS_SCRIPT_REG = 1, MS_SCRIPT_LOW = 2, MS_SCRIPT_UNUSED = 9 };
// Nioh3Training_MoveStateInfo record (ABI: 84 bytes; a bigger caller size is filled up to this, a smaller one is refused)
typedef struct {
    uint32_t n[MS_N];
    uint32_t ms;
    uint8_t hpMin, phase;
    int8_t only;  // MsOnly
    uint8_t script;  // MS_SCRIPT_* (was a pad byte: an older Training fills 0 = unknown)
    char name[MS_NAME];
} MsInfo;
#ifdef __cplusplus
static_assert(sizeof(MsInfo) == 84, "MsInfo ABI (Nioh3Training_MoveStateInfo)");
#else
_Static_assert(sizeof(MsInfo) == 84, "MsInfo ABI (Nioh3Training_MoveStateInfo)");
#endif
typedef struct { int n; MsRow r[MS_CAP]; } MsTable;

static inline const char* MsStateName(int s) {
    return s == MS_REG ? "Regular" : s == MS_DARK ? "Dark Realm" : s == MS_LOW ? "Low HP" : s == MS_ANY ? "Any state" : "Not seen yet";
}
static inline const char* MsStateTag(int s) {  // short tag for a 58-column menu row
    return s == MS_DARK ? "DR" : s == MS_LOW ? "LowHP" : "";
}
static inline int MsState(int dark, int low) { return low ? MS_LOW : dark ? MS_DARK : MS_REG; }
static inline uint32_t MsTotal(const MsRow* r) { return r->n[0] + r->n[1] + r->n[2]; }
// The state a move belongs to: Regular when the boss used it in the regular state at least 1 time in 4; otherwise Low HP when it was seen
// at least as often at low HP as in the Dark Realm, else Dark Realm. Demon of Pride 12-22/23: 0x4E84 (212/34/2) Regular, 0x4EAC (1/26/0)
// Dark Realm, 0x4E87 (0/2/4) Low HP, 0x4EDE (1/15/2) Dark Realm.
static inline int MsOnly(const MsRow* r) {
    const uint32_t t = MsTotal(r);
    if (!t) return MS_UNSEEN;
    if (r->n[MS_REG] * 4 >= t) return MS_REG;
    return r->n[MS_LOW] >= r->n[MS_DARK] ? MS_LOW : MS_DARK;
}
// the state the boss AI script puts a move in: MS_REG / MS_LOW, MS_UNSEEN = no script data
static inline int MsScriptState(int script) { return script == MS_SCRIPT_REG ? MS_REG : script == MS_SCRIPT_LOW ? MS_LOW : MS_UNSEEN; }
static inline int MsHasScript(const MsTable* t, uint32_t chr) {
    for (int i = 0; i < t->n; ++i) if (t->r[i].chr == chr && t->r[i].script) return 1;
    return 0;
}
// filter: MS_ANY = all moves; a state = moves seen in it at least once (a move can be on two state pages)
static inline int MsInFilter(const MsRow* r, int filter) {
    if (filter == MS_ANY) return 1;
    if (!r) return 0;
    return filter >= 0 && filter < MS_N && r->n[filter] > 0;
}
static inline int MsFind(const MsTable* t, uint32_t chr, uint32_t id) {
    for (int i = 0; i < t->n; ++i) if (t->r[i].chr == chr && t->r[i].id == id) return i;
    return -1;
}
static inline MsRow* MsGet(MsTable* t, uint32_t chr, uint32_t id) {
    const int i = MsFind(t, chr, id);
    if (i >= 0) return &t->r[i];
    if (t->n >= MS_CAP) return 0;
    MsRow* r = &t->r[t->n++];
    memset(r, 0, sizeof *r);
    r->chr = chr; r->id = id;
    return r;
}
static inline int MsIsPhase(const MsTable* t, uint32_t chr, uint32_t id) { const int i = MsFind(t, chr, id); return i >= 0 && t->r[i].phase == 1; }
// the boss's phase-change action to play when a later-phase move is picked: its most used phase = 1 row, 0 = none
static inline uint32_t MsPhaseAction(const MsTable* t, uint32_t chr) {
    uint32_t best = 0, bn = 0;
    for (int i = 0; i < t->n; ++i) {
        const MsRow* r = &t->r[i];
        if (r->chr != chr || r->phase != 1) continue;
        const uint32_t n = r->n[0] + r->n[1] + r->n[2];
        if (!best || n > bn) { best = r->id; bn = n; }
    }
    return best;
}
static inline int MsHasPhase(const MsTable* t, uint32_t chr) { for (int i = 0; i < t->n; ++i) if (t->r[i].chr == chr && t->r[i].phase == 1) return 1; return 0; }
// one finished boss action: state at its start, run time, boss HP % at its start (0 = unknown)
static inline void MsRecord(MsTable* t, uint32_t chr, uint32_t id, int state, uint32_t ms, int hpPct) {
    if (!chr || id == 0xFFFFFFFFu || state < 0 || state >= MS_N) return;
    MsRow* r = MsGet(t, chr, id);
    if (!r) return;
    r->n[state]++;
    r->ms += ms;
    if (hpPct > 0 && hpPct <= 100 && (!r->hpMin || hpPct < r->hpMin)) r->hpMin = (uint8_t)hpPct;
}
// one TSV line into r (0 = header / bad line)
// ncol = 8 (file without the script column) or 9 (with it)
static inline int MsParseLineN(const char* s, MsRow* r, int ncol) {
    memset(r, 0, sizeof *r);
    if (!s || !*s || *s == '#' || !strncmp(s, "chr", 3)) return 0;
    char* e = 0;
    unsigned long v[9] = {0};
    const char* p = s;
    if (ncol != 9) ncol = 8;
    for (int k = 0; k < ncol; ++k) {
        v[k] = strtoul(p, &e, 0);
        if (e == p) return 0;
        p = e;
        if (*p == '\t') ++p;
        else if (k < ncol - 1) return 0;
    }
    if (!v[0] || v[1] > 0xFFFFu) return 0;
    r->chr = (uint32_t)v[0]; r->id = (uint32_t)v[1];
    for (int k = 0; k < MS_N; ++k) r->n[k] = (uint32_t)v[2 + k];
    r->ms = (uint32_t)v[5]; r->hpMin = (uint8_t)(v[6] > 100 ? 0 : v[6]); r->phase = (uint8_t)(v[7] > 2 ? 0 : v[7]);
    r->script = (uint8_t)(ncol == 9 && (v[8] == MS_SCRIPT_REG || v[8] == MS_SCRIPT_LOW || v[8] == MS_SCRIPT_UNUSED) ? v[8] : MS_SCRIPT_NONE);
    if (*e == '\t') {
        size_t i = 0;
        for (const char* q = e + 1; *q && *q != '\r' && *q != '\n' && i + 1 < MS_NAME; ++q) r->name[i++] = *q == '\t' ? ' ' : *q;
        r->name[i] = 0;
    }
    return 1;
}
static inline int MsParseLine(const char* s, MsRow* r) { return MsParseLineN(s, r, 8); }
// merge a line into t: counts are the file's (load at start), a name in the table wins only when the line has none
static inline int MsLoadText(MsTable* t, const char* text) {
    int n = 0, ncol = 8;
    const char* p = text;
    while (p && *p) {
        const char* e = strchr(p, '\n');
        char line[512];
        size_t L = e ? (size_t)(e - p) : strlen(p);
        if (L >= sizeof line) L = sizeof line - 1;
        memcpy(line, p, L); line[L] = 0;
        MsRow r;
        if (!strncmp(line, "chr\t", 4)) ncol = strstr(line, "\tscript\t") ? 9 : 8;  // the header says whether the script column is there
        if (MsParseLineN(line, &r, ncol)) {
            MsRow* d = MsGet(t, r.chr, r.id);
            if (d) {
                char keep[MS_NAME]; memcpy(keep, d->name, sizeof keep);
                *d = r;
                if (!d->name[0]) memcpy(d->name, keep, sizeof keep);
                ++n;
            }
        }
        p = e ? e + 1 : 0;
    }
    return n;
}
static inline int MsWrite(const MsTable* t, FILE* f) {
    if (!f) return 0;
    fprintf(f, "chr\taction_id\tregular\tdark_realm\tlow_hp\tms_total\thp_min_pct\tphase\tscript\tname\r\n");
    for (int i = 0; i < t->n; ++i) {
        const MsRow* r = &t->r[i];
        fprintf(f, "%u\t0x%X\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%s\r\n", r->chr, r->id, r->n[0], r->n[1], r->n[2], r->ms, r->hpMin, r->phase, r->script, r->name);
    }
    return t->n;
}
static inline void MsInfoOf(const MsRow* r, MsInfo* o) {
    memset(o, 0, sizeof *o);
    if (!r) { o->only = MS_UNSEEN; return; }
    for (int k = 0; k < MS_N; ++k) o->n[k] = r->n[k];
    o->ms = r->ms; o->hpMin = r->hpMin; o->phase = r->phase; o->only = (int8_t)MsOnly(r); o->script = r->script;
    memcpy(o->name, r->name, sizeof o->name);
}
// A readable name from the game data when nobody wrote one: '3-hit attack, unblockable, projectile' / 'Grab' / 'Blue-element version of
// 0x4E84' (variantOf = the id whose motion is this one's motion - 1000, 0 = none: Demon of Pride 2000-series rows carry element power,
// tools/yoritomo_move_facts.py, and are only seen in its low-HP state). hits 0 = unknown.
static inline void MsAutoName(char* b, size_t n, int attack, int hits, int great, int grab, int proj, int nohit, uint32_t variantOf) {
    if (!n) return;
    b[0] = 0;
    if (variantOf) { snprintf(b, n, "Blue-element version of 0x%04X", variantOf); return; }
    if (grab) { snprintf(b, n, "%s", great ? "Unblockable grab" : "Grab"); return; }
    if (!attack && !great && !proj) { snprintf(b, n, "%s", nohit ? "Move with no hit" : ""); return; }
    size_t o = 0;
    if (hits > 0) o += (size_t)snprintf(b + o, n - o, "%d-hit attack", hits);
    else o += (size_t)snprintf(b + o, n - o, "%s", nohit && !proj ? "Feint / wind-up (no hit)" : "Attack");
    if (great && o < n) o += (size_t)snprintf(b + o, n - o, ", unblockable");
    if (proj && o < n) o += (size_t)snprintf(b + o, n - o, ", projectile");
}
