// rush_song.h - Boss Rush: a fight as a song (pure, no game access; tests/rush_song_test.c). Game glue: combat_rush.h, combat_rushhold.h.
// "Like we fast for a bit we flow for a bit we super fast like beat rhythm. With gaps, some randomness to feel fresh."
// Three sections with three speeds, the same three all fight long: flow, fast (1.35 times), super fast (as near to double time as his moves allow). A section is one
// phrase played two or three times: two or three quick attacks of his, then one with several blows, then a gap, the longer the more blows that one had. After the last
// section his heavy attack and slow time. One song: every length is a number of beats, the beat goes with the section's speed.
// In a wave only the phrase plays. An attack of it is asked for when the one before is completely over: its blows, its string and his own recovery. The time from
// one first blow to the next is measured in the section's first round, brought to full beats, and kept in the rounds after it by waiting. Nothing is cut and
// the speed of a single attack never changes.
#ifndef N3_RUSH_SONG_H
#define N3_RUSH_SONG_H
#include <stdio.h>
#include "rush_bar.h"

#define N3SG_BEAT_MS 600        /* a beat at the flow section's speed on Nightmare (110 %) */
#define N3SG_LATE_MS 40         /* so late is still on time */
#define N3SG_STRING 60          /* a string that has not gone on so many frames after its last blow does not */
#define N3SG_MAX_MS 14000       /* no attack of a section is asked for later than this: with the one that runs it is over by about 16 s */
#define N3SG_OFF_MS 6000        /* so long his own mind plays after two misses, then the next section */
#define N3SG_BLIND 90           /* frames after the last blow when his recovery is not known */

// The section's speed. The lower tiers' sections lie closer together.
static inline int N3SongPct(const N3RushCfg* c, int sec) {
    const int ch = N3RushClampI(c->chancePct, 0, 60), flow = N3BeatTempo(c, 20), up = sec == N3SG_FAST && c->fastW > 0 ? 35 * ch / 60 : sec == N3SG_SUPER ? c->odW > 0 ? 72 * ch / 60 : c->fastW > 0 ? 35 * ch / 60 : 0 : 0;
    return N3RushClampI(flow * (100 + up) / 100, 40, 195);
}
static inline const char* N3SongName(int sec) { return sec == N3SG_FLOW ? "flow" : sec == N3SG_FAST ? "fast" : "super fast"; }
// The blows of one attack as far as his data tells: one, or two and more when the last comes well after the first.
static inline int N3SongBlows(const N3BeatMove* m) { return !m ? 1 : m->end >= m->hit + 60 && m->hit > 0 ? 3 : m->end >= m->hit + 15 && m->hit > 0 ? 2 : 1; }
static inline int N3SongMany(const N3BeatMove* m) { return m->part || N3SongBlows(m) > 1; }
// The gap after an attack with so many blows: room for a hit or two, a short string, a full combo.
static inline int N3SongGap(int blows, int sec) { const int ms = blows <= 1 ? 800 : blows == 2 ? 1100 : blows <= 4 ? 1400 : 1900; return sec == N3SG_SUPER ? ms * 85 / 100 : ms; }
static inline int N3SongCost(const N3BeatMove* m) { const int from = m->end > m->hit ? m->end : m->hit; return m->hit + (m->rec > from ? m->rec - from : 100); }   // how long he is busy around the blow
// An attack for a place of the phrase: many = the one with several blows. Quick ones with a short recovery first, one of the best few.
static inline N3BeatMove* N3SongFind(N3RushBeat* b, N3BeatMoves* k, const N3BeatBar* r, const uint32_t* not, int nn, int many, int hp, int cm, uint64_t now) {
    N3BeatMove* p[3] = {0, 0, 0}; int n = 0;
    for (int i = 0; i < k->n; ++i) {
        N3BeatMove* const m = &k->m[i]; int no = !N3BarFits(k, m, r->who, 0, hp, cm, now) || N3SongMany(m) != many; for (int q = 0; q < nn; ++q) no |= not[q] == m->id;
        if (no) continue;
        int j = n < 3 ? n++ : N3SongCost(m) < N3SongCost(p[2]) ? 2 : 3;
        if (j < 3) { p[j] = m; for (; j > 0 && N3SongCost(p[j]) < N3SongCost(p[j - 1]); --j) { N3BeatMove* const t = p[j]; p[j] = p[j - 1]; p[j - 1] = t; } }
    }
    return n ? p[N3BeatRoll(b, 0, n - 1)] : 0;
}
// The phrase of this section: known ones stay, an attack that no longer belongs to him now gives way to another one. 0 = he has not shown enough yet.
static inline int N3SongPhrase(N3RushBeat* b, N3BeatMoves* k, N3BeatBar* r, int hp, uint64_t now) {
    const int z = r->sec == N3SG_SUPER; uint32_t* const id = r->ph[z].id; const int n = z ? 4 : 3; uint32_t not[8]; int nn = 0;
    for (int i = 0; i < n; ++i) { const N3BeatMove* const m = N3BarMove(k, id[i]); if (m && !N3BarFits(k, m, r->who, 0, hp, 0, now)) id[i] = 0; }
    for (int i = 0; i < n; ++i) if (id[i]) not[nn++] = id[i];
    for (int i = 0; i < n; ++i) if (!id[i]) {
        N3BeatMove* m = N3SongFind(b, k, r, not, nn, i == n - 1, hp, 0, now); if (!m) m = N3SongFind(b, k, r, not, nn, i != n - 1, hp, 0, now); if (!m) m = N3BarMove(k, id[i ? i - 1 : 0]);
        if (!m) return 0;
        id[i] = m->id; if (nn < 8) not[nn++] = m->id;
    }
    { const N3BeatMove* const m = N3SongFind(b, k, r, not, nn, 1, hp, 0, now); r->alt = m ? m->id : 0; }
    r->n = n; memcpy(r->id, id, sizeof r->id); return 1;
}
static inline void N3SongSection(const N3RushCfg* c, N3RushBeat* b, N3BeatMoves* k, N3BeatBar* r, int hp, uint64_t now) {
    r->sec = r->plan[r->part] - '0'; r->rounds = r->sec == N3SG_SUPER && N3BeatDice(b, 40) ? 3 : 2; r->round = r->full = 0; r->at = -1; memset(r->len, 0, sizeof r->len); memset(r->parts, 0, sizeof r->parts);
    b->wave = N3SongPct(c, r->sec); b->beatLen = N3SG_BEAT_MS * 110 / b->wave; r->secAt = now; r->told = r->mine = r->own = r->nb = 0; r->why[0] = 0; r->off = r->missed = r->bad = 0; r->on = N3SongPhrase(b, k, r, hp, now); r->loops = r->rounds; r->holeAt = r->n - 1; r->secNew = 1;
}
static inline void N3SongCycle(const N3RushCfg* c, N3RushBeat* b, N3BeatMoves* k, N3BeatBar* r, int hp, uint64_t now) {
    static const char* const f[4] = {"012", "02", "12", "01"}; int q = 0;
    if (r->bars) { q = N3BeatRoll(b, 0, 3); if (q == r->was) q = (q + 1) % 4; if (hp >= 0 && hp <= N3BT_LAST_PCT) q = 2; }          // the first one builds up; near the end only the fast ones
    r->was = q; ++r->bars; r->plan = f[q]; r->part = 0; r->big = 0; b->seq[0] = 'r'; b->seq[1] = 'H'; b->seq[2] = 0; b->pos = 0; b->again = 0; b->waveMax = 60000; N3SongSection(c, b, k, r, hp, now);
}
static inline void N3SongWhy(N3BeatBar* r, const char* w) { const size_t l = strlen(r->why); if (l + strlen(w) + 3 < sizeof r->why) { if (l) strcat(r->why, ", "); strcat(r->why, w); } }
// A place of the phrase was missed: on to the next one. After two in a row his own mind plays until the next section.
static inline void N3SongMiss(N3BeatBar* r, const char* w, uint64_t now) { N3SongWhy(r, w); r->bad = 1; if (++r->missed >= 2 && !r->off) { r->off = 1; r->offAt = now; N3SongWhy(r, "his own mind now"); } }
// The section is over: its line for the log.
static inline void N3SongSay(const N3RushBeat* b, N3BeatBar* r, uint64_t now) {
    int l = snprintf(r->say, sizeof r->say, "%s over: %d %%, beat %d ms, %.1f s, rounds planned %d, played %d, attacks %d, of the phrase %d, missed: %s; first blow to first blow", N3SongName(r->sec), b->wave, b->beatLen, (double)(now - r->secAt) / 1000, r->rounds, r->full, r->told + r->own, r->told, r->why[0] ? r->why : "none");
    for (int i = 0; i < r->nb && l > 0 && l < (int)sizeof r->say - 16; ++i) l += snprintf(r->say + l, sizeof r->say - (size_t)l, r->bs[i] == 0 ? " | %d" : " %d", r->bt[i]);
}
static inline void N3SongEnd(const N3RushCfg* c, N3RushBeat* b, N3BeatMoves* k, N3BeatBar* r, int hp, uint64_t now) {
    N3SongSay(b, r, now); const uint64_t at = r->blowAt;
    if (r->plan[r->part + 1]) { ++r->part; N3SongSection(c, b, k, r, hp, now); r->blowAt = at; r->fresh = 1; } else { r->big = 1; r->bigAt = now; r->off = r->missed = 0; b->pos = 1; }
}
static inline int N3SongBanned(const N3BeatBar* r, uint32_t id) { return id && r->sameN >= 2 && id == r->lastId; }                // never the same attack three times in a row
// After N3BeatStep, each tick; the same as N3BarStep was: returns the attack he shall do next, 0 = nothing new.
static inline uint32_t N3SongStep(const N3RushCfg* c, N3RushBeat* b, N3BeatMoves* k, N3BeatBar* r, const N3BeatMove* cur, const N3BeatAct* a, int piece, int hp, int cm, uint64_t now) {
    r->holeWas = r->soon = 0; r->say[0] = 0; b->hole = 0; b->song = 1; b->aim = 0; r->linkOk = 1;
    if (r->wave > b->st.waves) { const uint32_t who = r->who; memset(r, 0, sizeof *r); r->who = who; }                      // another fight
    if (!r->plan) N3SongCycle(c, b, k, r, hp, now);
    if (b->useTimed) { r->at = -1; r->asked = 0; r->aimed = 0; return 0; }
    if (b->newWave) { r->wave = b->st.waves; b->seq[0] = 'r'; b->seq[1] = 'H'; b->seq[2] = 0; b->waveMax = 60000; b->beatLen = N3SG_BEAT_MS * 110 / b->wave; }
    if (b->openBegan && b->why != N3BE_STAGGER) { if (r->told + r->own && !r->big) N3SongSay(b, r, now); N3SongCycle(c, b, k, r, hp, now); }                // his heavy attack or a Ki break: the next song
    if (b->changed) {
        r->fails = 0; const int part = piece && !r->came;
        if (cur && !part) { r->sameN = cur->id == r->lastId ? r->sameN + 1 : 1; r->lastId = cur->id; }
        if (r->holeFrom) { r->holeWas = (int)(now - r->holeFrom); r->holePlan = r->holeMs; r->size = r->blows <= 2 ? 0 : r->blows <= 4 ? 1 : 2; ++r->holes[r->size]; r->holeSum[r->size] += r->holeWas; }
        r->holeFrom = 0;
        if (r->came) {
            const uint64_t at = now + (uint64_t)b->heldMs + (uint64_t)(b->hit * 100 / (b->tempo * 0.06)); const int t = r->blowAt ? (int)(at - r->blowAt) : 0;
            if (!b->last && r->nb < 24) { r->bs[r->nb] = r->next; r->bt[r->nb++] = t < 0 || t > 30000 ? 0 : t; }
            r->at = r->next; r->isAlt = cur && r->at == r->n - 1 && cur->id != r->id[r->at]; r->pieces = 1; r->blows = N3SongBlows(cur); r->blowAt = at; ++r->told; r->missed = 0; if (r->secNew) { r->secNew = 0; r->secOn = r->sec; r->secAt = now; b->secOn = r->sec + 1; }
        } else if (part && !b->newWave) { ++r->pieces; r->blows += N3SongBlows(cur); }
        else {                                                              // an attack of his own takes the place that was next
            ++r->own; if (r->secNew) { r->secNew = 0; r->secOn = r->sec; r->secAt = now; b->secOn = r->sec + 1; }
            if (!r->off && !r->big) { N3SongMiss(r, b->ranOn ? "his string ran on" : r->keptOn ? "his own choice came through" : "his own choice", now); if (r->n && r->at < r->n - 1) ++r->at; }
            r->pieces = 1; r->isAlt = 1; r->blows = N3SongBlows(cur); r->blowAt = 0;
        }
        r->came = r->asked = r->sub = 0; r->farAt = 0; r->aimed = r->adv = 0; r->restAt = 0;
    }
    if (a->busy) r->lostAt = now;
    if (b->useTimed || a->down || a->react || a->shared || !a->ok) {
        if (r->at >= 0) N3SongWhy(r, a->shared ? "change of form" : "staggered");
        if (r->at >= 0 || r->asked) { r->at = -1; r->asked = 0; } r->aimed = 0; r->blowAt = 0; r->holeFrom = r->restAt = 0; r->adv = 0; r->missed = 0; b->lead = 0; return 0; }
    b->lead = 0; b->keep = r->on && !r->off; r->keptOn = b->keep; b->cd = N3CD_HOLD;
    const int end = a->attack && a->end > b->end ? a->end : b->end, known = end > 0 && (b->hit > 0 || a->hit > 0), last = r->n && r->at == r->n - 1;
    const int done = a->past && b->attacking ? a->past > 0 : b->frames >= end;
    if (r->at >= 0 && r->round > 0 && !r->isAlt && r->parts[r->at] && r->pieces >= r->parts[r->at]) r->linkOk = 0;                       // as long as in the first round, no longer
    const int string = a->link && b->attacking && !b->open && r->linkOk && b->frames < (known ? end : 100) + N3SG_STRING; if (string) return 0;
    const int own = b->rec > 0 ? b->frames >= b->rec : b->frames >= end + N3SG_BLIND, rest = !b->attacking || (known ? done : own), over = !b->attacking || (own && b->frames >= end) || (b->open && !a->locked && done);
    if (r->asked && !over) r->asked = 0;
    if (b->last && !b->open) return 0;                                      // the heavy attack
    if (b->open && (b->openLeft > 100 || b->cd == N3CD_HOLD) && b->openLeft > 0) return 0;                                  // slow time
    if (rest && !r->restAt) { r->restAt = now; if (last) { r->holeFrom = now; r->holeMs = N3SongGap(r->blows, r->sec); } }
    if (r->holeFrom && !b->open) b->hole = 1;
    if (!rest) return 0;
    if (!r->adv) {                                                          // what comes next, once
        r->adv = 1; if (r->at >= 0 && !r->round) r->parts[r->at] = r->pieces;
        r->next = r->at < 0 ? r->n > 1 && r->id[0] == r->lastId : last || r->at + 1 >= r->n ? 0 : r->at + 1;                                          // after a stagger another first attack than the last one he did
        if (last && !r->off && !r->big) { ++r->round; r->full += !r->bad; r->bad = 0; if (r->round >= r->rounds) { N3SongEnd(c, b, k, r, hp, now); r->next = 0; } }
    }
    if (!over) return 0;
    if (!r->big && !r->secNew && !r->asked && (now - r->secAt > N3SG_MAX_MS || (r->off && now - r->offAt > N3SG_OFF_MS))) { N3SongWhy(r, "time"); N3SongEnd(c, b, k, r, hp, now); r->next = 0; r->aimed = 0; b->keep = 1; }
    if (r->big && now - r->bigAt > 10000 && !r->asked) { N3SongCycle(c, b, k, r, hp, now); r->next = 0; r->aimed = 0; }     // no heavy attack of his came: the next song
    if (r->off) { b->keep = 0; b->cd = N3CD_DUE; return 0; }                // his own mind until the next section
    if (r->asked) {
        b->cd = N3CD_DUE; b->aim = r->aim; if (now - r->lostAt <= N3BR_LOST_MS) return 0;
        r->asked = 0; r->aimed = 0; r->blowAt = 0; if (r->big) { r->big = 2; b->keep = 0; return 0; }
        N3SongMiss(r, "did not come", now); r->at = r->next; r->adv = 0; r->holeFrom = 0; return 0;                             // on to the next place
    }
    if (r->big == 2) { b->keep = 0; b->cd = N3CD_DUE; return 0; }           // his own mind: whatever he begins closes the song
    N3BeatMove* m = 0;
    if (r->big) { for (int t = 0; t < 3 && !m; ++t) { static const int kind[3] = {1, 3, 2}; m = N3BarPick(b, k, r, kind[t], hp, cm, now, r->lastId); if (m && N3SongBanned(r, m->id)) m = 0; } }
    else {
        for (int t = 0; t < 2 && !m; ++t) {
            if (r->on) m = N3BarMove(k, r->next == r->n - 1 && r->round == r->rounds - 1 && r->rounds > 2 && r->alt ? r->alt : r->id[r->next]);
            if (m && !N3BarFits(k, m, r->who, 0, hp, 0, now)) m = 0;        // another form of his: the phrase gets new attacks
            if (!m && !t) { r->on = N3SongPhrase(b, k, r, hp, now); memset(r->len, 0, sizeof r->len); memset(r->parts, 0, sizeof r->parts); }
        }
        if (m && (N3SongBanned(r, m->id) || !N3BarFits(k, m, r->who, 0, hp, cm, now))) {                                      // out of reach: another one that gets to the player takes this place, or he walks up
            const int away = !N3BarFits(k, m, r->who, 0, hp, cm, now); N3BeatMove* to = N3SongFind(b, k, r, &r->lastId, 1, r->next == r->n - 1, hp, cm, now); if (!to) to = N3SongFind(b, k, r, &r->lastId, 1, r->next != r->n - 1, hp, cm, now);
            if (!r->farAt) r->farAt = now;
            if (!to) { b->cd = N3CD_DUE; if (now - r->farAt < 1500) return 0; N3SongMiss(r, away ? "out of reach" : "twice already", now); r->farAt = 0; if (r->off) { b->keep = 0; return 0; } r->at = r->next; r->adv = 0; r->holeFrom = 0; return 0; }
            m = to; if (!r->sub) { r->sub = 1; N3SongWhy(r, away ? "another one, out of reach" : "another one, twice already"); }
        } else r->farAt = 0;
    }
    if (m && N3SongBanned(r, m->id)) m = 0;
    if (!m) { b->keep = 0; r->keptOn = 0; b->cd = N3CD_DUE; return 0; }     // nothing known: his own mind
    const int hit = (int)(N3BeatMoveHit(k, m, 0) * 100 / (b->wave * 0.06)), gap = r->holeFrom && !b->open ? r->holeMs : 0;
    if (!r->aimed) {
        uint64_t at = now + N3BR_ANSWER_MS; if (gap && r->holeFrom + (uint64_t)gap > at) at = r->holeFrom + (uint64_t)gap;
        r->aim = at + (uint64_t)hit;
        if (r->blowAt && !b->open) {                                        // full beats after the last first blow, the same as in the round before
            const int slot = r->fresh || r->big ? 4 : r->at < 0 ? 4 : r->at, need = (int)(r->aim - r->blowAt), beat = b->beatLen; int len = slot < 4 ? r->len[slot] : 0;
            if (!len || need > len + N3SG_LATE_MS) { const int up = (need - 20 + beat - 1) / beat * beat; if (slot < 4 && (!len || up <= len + beat)) r->len[slot] = up; len = up; }
            r->aim = r->blowAt + (uint64_t)len;
        }
        r->fresh = 0; r->aimed = 1; if (gap) r->holeMs = (int)((r->aim > (uint64_t)hit ? r->aim - (uint64_t)hit : 0) - r->holeFrom);
    }
    const int left = (int)((int64_t)r->aim - (int64_t)now) - hit; r->soon = left < N3BR_SOON_MS;
    if (left > N3BR_EARLY_MS) { if (left < N3BR_EARLY_MS + N3BR_WISH_MS) b->cd = N3CD_DUE; return 0; }
    b->cd = N3CD_DUE; b->aim = r->aim; return N3BarAsk(r, m, now);
}
#endif
