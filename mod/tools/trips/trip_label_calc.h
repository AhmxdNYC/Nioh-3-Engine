// trip_label_calc.h - the entry loading screen's two lines (title, detail) for the trip being loaded. Pure C (no Windows, no game reads),
// shared by the Trips tool (tools/trips/trips_cover.h; moved from training/, batch C) and the offline test (tools/trips/tests/trip_label_test.c).
//   Boss Rush, first boss / the arena trip : "Loading Boss Rush: <run>"      / "Arena: <arena>"
//   Boss Rush, boss k of N (k > 1)          : "Boss Rush: <run> (k/N)"        / "<boss> - Arena: <arena>"
//   A sender with its own name for the run (what: "Boss run") has it in place of "Boss Rush".
//   Boss Rush > One boss                    : "One boss: <boss>"              / "Arena: <arena>"
//   Training                                : "Training: <boss or arena>"     / "Arena: <arena>" (" (no boss)" for an arena-only trip)
// A missing name falls back to a generic line ("Loading Boss Rush", "Loading the boss fight", "Loading Training", "Entering the arena...").
// Lines are cut to N3TL_TITLE_MAX / N3TL_DETAIL_MAX characters by shortening the names with "..." (the prefix and "(k/N)" stay), so they
// fit EngineFix's title / stage buffers (64 / 96) and the screen at 1280 px wide (8 px glyphs at scale 2 from 6 % of the width).
#pragma once
#include <stdio.h>
#include <string.h>
#include "../../shared/abi/trips_abi.h"

#define N3TL_TITLE_MAX 60
#define N3TL_DETAIL_MAX 72
#define N3TL_NAME_MAX 47  // N3TripLabel name fields hold 47 characters

// a usable name: printable after trimming, not a placeholder ("?", "-")
static inline int N3TlKnown(const char* s) {
    if (!s) return 0;
    while (*s == ' ' || *s == '\t') ++s;
    if (!*s) return 0;
    if ((s[0] == '?' || s[0] == '-') && (s[1] == 0 || s[1] == ' ')) return 0;
    return 1;
}
// copy a name: control characters become spaces, outer spaces trimmed, cut to n - 1 bytes
static inline void N3TlCopyName(char* out, size_t n, const char* s) {
    if (!out || !n) return;
    out[0] = 0;
    if (!s) return;
    while (*s == ' ' || *s == '\t') ++s;
    size_t k = 0;
    for (; *s && k + 1 < n; ++s) out[k++] = (unsigned char)*s < 32 || (unsigned char)*s == 127 ? ' ' : *s;
    while (k && out[k - 1] == ' ') --k;
    out[k] = 0;
}
// append at most max bytes of s (with "..." when cut) to out (length *len, capacity n)
static inline void N3TlPut(char* out, size_t n, size_t* len, const char* s, size_t max) {
    if (!s || *len + 1 >= n) return;
    size_t ls = strlen(s);
    const int cut = ls > max;
    size_t take = cut ? (max > 3 ? max - 3 : 0) : ls;
    while (cut && take && s[take - 1] == ' ') --take;  // no "name ..." with a dangling space
    if (take > n - 1 - *len) take = n - 1 - *len;
    memcpy(out + *len, s, take); *len += take;
    if (cut) for (int i = 0; i < 3 && *len + 1 < n && i < (int)max; ++i) out[(*len)++] = '.';
    out[*len] = 0;
}
// pre + a + mid + b + post in at most max characters (and n - 1 bytes): only the names a / b are shortened, the longer one first, so
// each keeps at least half of what is left when both are long
static inline void N3TlFit2(char* out, size_t n, size_t max, const char* pre, const char* a, const char* mid, const char* b, const char* post) {
    if (!out || !n) return;
    out[0] = 0;
    pre = pre ? pre : ""; a = a ? a : ""; mid = mid ? mid : ""; b = b ? b : ""; post = post ? post : "";
    if (max > n - 1) max = n - 1;
    const size_t fixed = strlen(pre) + strlen(mid) + strlen(post);
    const size_t la = strlen(a), lb = strlen(b);
    size_t len = 0;
    if (fixed + (la ? 4 : 0) + (lb ? 4 : 0) > max) {  // not even room for "x..." per name: the whole line, cut
        char all[512];
        snprintf(all, sizeof all, "%s%s%s%s%s", pre, a, mid, b, post);
        N3TlPut(out, n, &len, all, max);
        return;
    }
    const size_t budget = max - fixed;
    size_t ba = la, bb = lb;
    if (la + lb > budget) {
        const size_t half = budget / 2;
        if (la <= half) bb = budget - la;
        else if (lb <= budget - half) { bb = lb; ba = budget - lb; }
        else { ba = half; bb = budget - half; }
        if (la && ba < 4) { ba = 4; bb = budget - 4; }
        if (lb && bb < 4) { bb = 4; ba = budget - 4; }
    }
    N3TlPut(out, n, &len, pre, (size_t)-1);
    N3TlPut(out, n, &len, a, ba);
    N3TlPut(out, n, &len, mid, (size_t)-1);
    N3TlPut(out, n, &len, b, bb);
    N3TlPut(out, n, &len, post, (size_t)-1);
}
static inline void N3TlFit(char* out, size_t n, size_t max, const char* pre, const char* name, const char* post) {
    N3TlFit2(out, n, max, pre, name, "", "", post);
}

// a label Training may keep: right size / version, a known mode
static inline int N3TlValid(const N3TripLabel* l) {
    return l && l->size >= N3TRIPLABEL_V1_SIZE && l->version >= 1 && l->mode > N3TRIP_UNKNOWN && l->mode < N3TRIP_MODE_COUNT;
}
// the sent label applies to this trip: valid, fresh, names at least one mission and every mission it names is one of the trip's (m1 / m2 /
// m3: the trip's boss, arena and the row the screen is for; 0 = none)
static inline int N3TlMissionOf(uint32_t m, uint32_t m1, uint32_t m2, uint32_t m3) { return m && (m == m1 || m == m2 || m == m3); }
static inline int N3TlUsable(const N3TripLabel* l, uint32_t ageMs, uint32_t m1, uint32_t m2, uint32_t m3) {
    if (!N3TlValid(l) || ageMs > N3TRIPLABEL_LEASE_MS) return 0;
    if (!l->bossMission && !l->arenaMission) return 0;
    if (l->bossMission && !N3TlMissionOf(l->bossMission, m1, m2, m3)) return 0;
    if (l->arenaMission && !N3TlMissionOf(l->arenaMission, m1, m2, m3)) return 0;
    return 1;
}
// the sender knows the trip best: its mode, counts and every name it gave replace Training's own
static inline void N3TlMerge(N3TripLabel* own, const N3TripLabel* sent) {
    if (!own || !sent) return;
    if (sent->mode > N3TRIP_UNKNOWN && sent->mode < N3TRIP_MODE_COUNT) own->mode = sent->mode;
    if (sent->index > 0) own->index = sent->index;
    if (sent->total > 0) own->total = sent->total;
    if (N3TlKnown(sent->run)) N3TlCopyName(own->run, sizeof own->run, sent->run);
    if (N3TlKnown(sent->boss)) N3TlCopyName(own->boss, sizeof own->boss, sent->boss);
    if (N3TlKnown(sent->arena)) N3TlCopyName(own->arena, sizeof own->arena, sent->arena);
    if (N3TlKnown(sent->what)) N3TlCopyName(own->what, sizeof own->what, sent->what);
    if (sent->bossMission) own->bossMission = sent->bossMission;
    if (sent->arenaMission) own->arenaMission = sent->arenaMission;
}

#define N3TL_ENTERING "Entering the arena..."
// the two lines for a label (title <= N3TL_TITLE_MAX, detail <= N3TL_DETAIL_MAX characters)
static inline void N3TlLines(const N3TripLabel* l, char* title, size_t tn, char* detail, size_t dn) {
    if (!title || !tn || !detail || !dn) return;
    title[0] = detail[0] = 0;
    char run[N3TL_NAME_MAX + 1] = "", boss[N3TL_NAME_MAX + 1] = "", arena[N3TL_NAME_MAX + 1] = "";
    int mode = N3TRIP_UNKNOWN, k = 0, total = 0;
    if (l) {
        mode = l->mode;
        k = l->index; total = l->total;
        if (N3TlKnown(l->run)) N3TlCopyName(run, sizeof run, l->run);
        if (N3TlKnown(l->boss)) N3TlCopyName(boss, sizeof boss, l->boss);
        if (N3TlKnown(l->arena)) N3TlCopyName(arena, sizeof arena, l->arena);
    }
    const int hasRun = run[0] != 0, hasBoss = boss[0] != 0, hasArena = arena[0] != 0;
    switch (mode) {
    case N3TRIP_BOSS_RUSH: {
        const int counted = k >= 1 && total >= k;
        char what[sizeof l->what] = "", pre[40];
        if (N3TlKnown(l->what)) N3TlCopyName(what, sizeof what, l->what);
        if (!what[0]) snprintf(what, sizeof what, "Boss Rush");
        if (counted && k > 1) {  // the next boss of a run that is already going
            char kn[48];
            snprintf(kn, sizeof kn, "%s (%d/%d)", hasRun ? "" : what, k, total);
            snprintf(pre, sizeof pre, "%s: ", what);
            if (hasRun) N3TlFit(title, tn, N3TL_TITLE_MAX, pre, run, kn);
            else N3TlFit(title, tn, N3TL_TITLE_MAX, "", kn, "");
            if (hasBoss && hasArena) N3TlFit2(detail, dn, N3TL_DETAIL_MAX, "", boss, " - Arena: ", arena, "");
            else if (hasBoss) N3TlFit(detail, dn, N3TL_DETAIL_MAX, "", boss, "");
            else if (hasArena) N3TlFit(detail, dn, N3TL_DETAIL_MAX, "Arena: ", arena, "");
            else N3TlFit(detail, dn, N3TL_DETAIL_MAX, "", N3TL_ENTERING, "");
        } else {
            snprintf(pre, sizeof pre, "Loading %s%s", what, hasRun ? ": " : "");
            N3TlFit(title, tn, N3TL_TITLE_MAX, pre, run, "");
            if (hasArena) N3TlFit(detail, dn, N3TL_DETAIL_MAX, "Arena: ", arena, "");
            else if (hasBoss) N3TlFit(detail, dn, N3TL_DETAIL_MAX, "", boss, "");
            else N3TlFit(detail, dn, N3TL_DETAIL_MAX, "", N3TL_ENTERING, "");
        }
        return;
    }
    case N3TRIP_BOSS_MATCH:
        if (hasBoss) N3TlFit(title, tn, N3TL_TITLE_MAX, "One boss: ", boss, "");
        else N3TlFit(title, tn, N3TL_TITLE_MAX, "", "Loading the boss fight", "");
        break;
    case N3TRIP_TRAINING:
        if (hasBoss || hasArena) N3TlFit(title, tn, N3TL_TITLE_MAX, "Training: ", hasBoss ? boss : arena, "");
        else N3TlFit(title, tn, N3TL_TITLE_MAX, "", "Loading Training", "");
        if (hasArena && !hasBoss) { N3TlFit(detail, dn, N3TL_DETAIL_MAX, "Arena: ", arena, " (no boss)"); return; }
        break;
    default:  // not known what the trip is: the old screen's look without naming a mode
        N3TlFit(title, tn, N3TL_TITLE_MAX, "", "Loading the arena", "");
        if (!hasArena && hasBoss) { N3TlFit(detail, dn, N3TL_DETAIL_MAX, "", boss, ""); return; }
        break;
    }
    if (hasArena) N3TlFit(detail, dn, N3TL_DETAIL_MAX, "Arena: ", arena, "");
    else N3TlFit(detail, dn, N3TL_DETAIL_MAX, "", N3TL_ENTERING, "");
}
