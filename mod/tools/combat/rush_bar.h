// rush_bar.h - Boss Rush: a wave has a rhythm to play along with, made of which attack comes and when (pure, no game access; tests/rush_beat_test.c).
// Game glue: combat_rush.h, combat_rushhold.h. "difficulty regarding adapting combos to rhythm, not becoming defence only", "not scary and not a fast beat".
// A wave = a bar two or three times round, then his heavy attack and the big opening. A bar = three or four of his short, quick attacks or strings on the beat
// and one or two holes, always at the same place and of the same length: short (a quick hit), middle (a short string) or long (a full combo). Whoever has heard it
// once knows the next one; whoever hits too long gets the next attack. A fight has two such patterns, each for two waves running, and they come back with the hole on another place ("a bit too random").
// The attacks are his own, chosen by himself within the last N3BR_FRESH_MS (so they belong to his phase; and what he chose at this health in earlier fights),
// from about this distance; what he chooses himself in a free place of the bar stays in it. Nothing waits for his own mind: it takes up to 2.5 s to choose again,
// and he stands there. So it may choose all the time, and when it is time its choice is answered with the attack of the bar.
#ifndef N3_RUSH_BAR_H
#define N3_RUSH_BAR_H
#include "rush_beat.h"

#define N3BR_FRESH_MS 90000
#define N3BR_FORM_HP 12         /* a form ends about here: an attack he never chose with less health than this below now belongs to the one before */
#define N3BR_LAST_HP 25         /* below this no new form comes: what he does here he does until the end */
#define N3BR_MORE 1.8           /* an attack comes at most so many times as often as he takes it himself */
#define N3BR_FREE_PCT 6
#define N3BR_RARE 0.5           /* so much less often than with him is rare */
#define N3BR_RARE_PCT 25
#define N3BR_TWO 0              /* 1 = a bar of four or five attacks has two holes (to be measured in the game first) */
#define N3BR_OWN_MS 200         /* so long his own mind has for a free place */
#define N3BR_HIT 64             /* a quick attack: its first blow by this frame (a string: N3BR_HIT_STR), ... */
#define N3BR_HIT_STR 85
#define N3BR_END 160            /* ... its last one by this one */
#define N3BR_BIG 118            /* a heavy attack: its first blow after N3BR_HIT and by this frame */
#define N3BR_ANY 230            /* any attack of his (a free place): its first blow by this frame */
#define N3BR_AFTER 0            /* frames from its last blow until the bar may answer (the game itself lets him choose from the next frame on) */
#define N3BR_NEAR_CM 200        /* so much further away than he was when he chose it */
#define N3BR_STRING 60          /* a string that has not gone on so many frames after its last blow does not */
#define N3BR_ANSWER_MS 40       /* the game takes this long to ask him (the middle of 134 times in a real fight) */
#define N3BR_SOON_MS 600        /* so long before the end of a hole he takes no step any more: one lasts 0.4 to 1.5 s */
#define N3BR_WISH_MS 60        /* so long before the end of a hole he may think of the next attack */
#define N3BR_EARLY_MS 90        /* he is asked this much before the start that would be on the beat: the rest of it is a hold at the attack's start, whatever the game's answer took */
#define N3BR_LOST_MS 1200       /* asked for and not begun by then: his own mind, for this one */
#define N3BR_WAVE_MS 9000      /* a wave with a bar this old goes to its heavy attack: the big opening comes at the latest every 10 to 12 s */

enum { N3SG_FLOW = 0, N3SG_FAST, N3SG_SUPER };                               // the song's sections (rush_song.h)
typedef struct N3BeatBar {
    uint32_t who;                       // which boss, set by the caller: only his own attacks
    uint32_t id[5]; int n, holeAt, holeMs, size, loops; // the bar: attacks (N3BeatMove ids, 0 = his own choice), the hole comes after this one, how long, 0 short 1 middle 2 long, times round
    int at, wave, was, on;              // which attack of the bar runs, counted through (-1 = the first of the wave); the wave; the size before
    uint32_t key, last;                       // the attacks before, not played again at once
    int free, waiting, both; uint64_t waitAt, ownAt, restAt; // the next one is his own choice; the next one waits for its moment since; no hole this time round (-1 = never); his own mind may choose since; he can no longer hit since
    uint32_t pick; uint64_t beatFrom;         // chosen and waiting for the beat; since when
    uint64_t holeFrom; int holeWas, holePlan; // the hole began; this tick: a hole of so many ms is over (an attack began), as long as it was meant to be
    uint32_t asked; uint64_t askedAt, lostAt; int soon, fails, same; // asked for and not seen yet; attacks that did not come; the same attack told so many times in a row; soon = a hole is about to end: no step now, it would make the hole longer
    struct { uint32_t id[5]; int n, hole; } pat[2];                         // the fight's two patterns: each comes back until he is in another form
    int played, bars, holes[3]; double holeSum[3];
    // the song (rush_song.h). off = his own mind until the next section; missed = places missed in a row, bad = this round had one; the attack begun last and how often in a row
    struct { uint32_t id[4]; } ph[2]; uint32_t alt;                         // the fight's two phrases (the second for the super fast section); another closing attack for the last round
    const char* plan; int part, sec, secOn, secNew, big;                    // the sections of this song, which one runs, the one heard now; his heavy attack is due
    int round, rounds, full, next, adv, came, aimed, fresh, linkOk, keptOn, isAlt; int off, missed, bad, sub, sameN; uint32_t lastId; uint64_t offAt, bigAt; // rounds begun, planned, played to the end; the place asked for; the asked one began
    int len[4], parts[4], pieces, blows; uint64_t blowAt, aim, secAt, farAt; // ms from each first blow to the next one, the attacks of each string; the running one's so far; its first blow, the next one's
    int told, mine, own, nb; int bs[24], bt[24]; char why[160], say[640];   // for the log
} N3BeatBar;
static inline const char* N3BarSizeName(int s) { return s == 0 ? "short" : s == 1 ? "middle" : "long"; }

// He began an attack. prev = the attack that ran until now (0 = a step or nothing), ranTo = the frame it was left at, asked = it came from the bar.
// alone = he should not have begun one: his string went on by itself.
static inline void N3BarSaw(N3BeatMove* m, N3BeatMove* prev, int ranTo, int prevLink, int link, int asked, int alone, int hp, int cm, uint64_t now) {
    m->part |= link != 0; if (prev && alone && !asked && !m->own) { prev->part = 1; prevLink = 1; }
    if (asked) return;                                                      // nothing is learned from what he was told
    if (prev && prevLink) { if (!m->chose) m->own = 2; return; }            // a piece of a string: not to be begun with, unless he does that too
    if (!prev) m->own = 1; else if (!m->from) m->from = prev->id; else if (m->from != prev->id) m->own = 1;   // it follows on different things: his choice, no part of a string
    if (prev && ranTo > 0 && (!prev->cut || ranTo < prev->cut)) prev->cut = ranTo;
    ++m->chose; if (m->chose == 1 || cm < m->lo) m->lo = cm;
    if (m->chose == 1 || cm > m->hi) m->hi = cm;
    if (hp > m->top) m->top = hp;
    if (hp >= 0 && (m->chose == 1 || hp < m->low)) m->low = hp;
    m->seen = now ? now : 1;
}
static inline int N3BarFits(const N3BeatMoves* k, const N3BeatMove* m, uint32_t who, int big, int hp, int cm, uint64_t now) {
    const int hit = N3BeatMoveHit(k, m, 0);
    if (m->who != who || m->own != 1 || (big == 2 ? hit <= 0 && m->chose < 2 : m->runs > m->stays || hit < 12) || (big == 2 ? hit > N3BR_ANY : big == 3 ? m->part || hit > N3BR_BIG : big ? hit <= N3BR_HIT || hit > N3BR_BIG || m->part : hit > (m->part ? N3BR_HIT_STR : N3BR_HIT) || m->end > N3BR_END)) return 0;
    if (hp >= 0 && hp < N3BR_LAST_HP) hp = m->low < N3BR_LAST_HP ? m->low : N3BR_LAST_HP;
    const int known = hp >= 0 && hp <= m->top + 2 && hp >= m->low - 2;     // he chose it at this health, now or in an earlier fight
    return (known || (m->seen && now - m->seen < N3BR_FRESH_MS && hp >= m->low - N3BR_FORM_HP)) && (!cm || (cm <= m->hi + N3BR_NEAR_CM && cm >= m->lo - N3BR_NEAR_CM));
}
// Bosses played often enough: action, first blow, last blow, how often seen, the highest and lowest health % he chose it at, 1 = a string goes on from it. From the play
// logs of 24 December. Only a start: whatever else a boss has is learned from the first time he does it.
typedef struct N3BarSeed { uint32_t chr; int id, hit, end, n, top, low, part; } N3BarSeed;
static const N3BarSeed kN3BarSeed[] = {
    {16102, 0x4E4E, 49, 59, 14, 98, 61, 0}, {16102, 0x4E53, 51, 81, 8, 100, 75, 0}, {16102, 0x4E55, 93, 93, 14, 100, 22, 0}, {16102, 0x4E59, 88, 110, 2, 95, 90, 0}, {16102, 0x4E5C, 81, 107, 21, 100, 71, 1}, {16102, 0x4E64, 79, 174, 15, 99, 61, 0},
    {16102, 0x4E68, 55, 131, 14, 100, 80, 0}, {16102, 0x4E69, 93, 128, 2, 98, 92, 0}, {16102, 0x4E6C, 62, 158, 23, 100, 22, 0}, {16102, 0x4E6E, 98, 158, 5, 100, 83, 0}, {16102, 0x4E72, 65, 148, 4, 100, 25, 0}, {16102, 0x4E74, 121, 252, 23, 100, 13, 0},
    {16102, 0x4E87, 67, 0, 5, 93, 23, 0}, {16102, 0x4E8A, 78, 94, 3, 98, 80, 0}, {16102, 0x4E8D, 55, 66, 3, 69, 40, 0}, {16102, 0x4E8E, 48, 55, 13, 70, 22, 0}, {16102, 0x4E92, 67, 97, 4, 70, 24, 0}, {16102, 0x4E93, 77, 84, 4, 62, 24, 0},
    {16102, 0x4E95, 42, 82, 15, 64, 5, 0}, {16102, 0x4E9C, 80, 99, 14, 70, 10, 0}, {16102, 0x4EA0, 17, 36, 13, 70, 10, 1}, {16102, 0x4EA4, 129, 175, 4, 52, 41, 0}, {16102, 0x4EA8, 55, 152, 8, 64, 24, 0}, {16102, 0x4EAC, 117, 221, 5, 54, 10, 0},
    {16102, 0x4EAE, 94, 158, 3, 64, 26, 0}, {894462, 0x4E21, 46, 53, 23, 100, 15, 1}, {894462, 0x4E23, 36, 43, 12, 100, 15, 0}, {894462, 0x4E24, 42, 82, 6, 96, 51, 0}, {894462, 0x4E26, 47, 87, 12, 100, 17, 0}, {894462, 0x4E27, 65, 85, 4, 100, 76, 0},
    {894462, 0x4E29, 55, 94, 10, 100, 17, 0}, {894462, 0x4E2A, 50, 165, 8, 100, 51, 0}, {894462, 0x4E2C, 62, 173, 3, 49, 20, 0}, {894462, 0x4E2D, 51, 51, 3, 98, 37, 0}, {894462, 0x4E3F, 62, 129, 11, 100, 51, 0}, {894462, 0x4E45, 61, 129, 13, 57, 14, 0},
    {894462, 0x4E4E, 130, 203, 3, 96, 82, 0}, {894462, 0x4E4F, 117, 203, 3, 49, 15, 0}, {894462, 0x4E50, 74, 130, 9, 100, 51, 0}, {894462, 0x4E54, 75, 130, 9, 49, 17, 0}, {894462, 0x4E56, 125, 137, 4, 49, 23, 0}, {894462, 0x4E57, 219, 369, 2, 37, 14, 0},
    {894462, 0x4E64, 76, 156, 2, 49, 23, 0}, {894462, 0x4E66, 53, 58, 6, 100, 17, 0},
    // when these land is not known: for a free place only
    {16102, 0x4E52, 42, 81, 5, 98, 81, 0}, {16102, 0x4E76, 0, 0, 3, 69, 40, 1}, {16102, 0x4E7B, 0, 0, 31, 100, 5, 1}, {16102, 0x4E82, 0, 0, 4, 100, 95, 0}, {16102, 0x4E85, 0, 0, 5, 93, 80, 0}, {16102, 0x4E86, 0, 0, 5, 40, 13, 0},
    {894462, 0x4E58, 0, 94, 8, 100, 51, 0}, {894462, 0x4E59, 0, 94, 3, 49, 20, 0}, {894462, 0x4E5B, 0, 58, 8, 57, 23, 0}, {894462, 0x4E75, 0, 45, 5, 91, 57, 0},
    // other attacks and parts of strings: only known to be attacks, so none of them runs into a hole
    {16102, 0x4E54, 0, 0, 0, 0, 0, 0}, {16102, 0x4E5B, 0, 0, 0, 0, 0, 0}, {16102, 0x4E5E, 0, 0, 0, 0, 0, 0}, {16102, 0x4E60, 18, 33, 0, 0, 0, 0}, {16102, 0x4E62, 19, 38, 0, 0, 0, 0},
    {16102, 0x4E63, 0, 0, 0, 0, 0, 0}, {16102, 0x4E75, 0, 0, 0, 0, 0, 0}, {16102, 0x4E78, 48, 0, 0, 0, 0, 0}, {16102, 0x4E79, 17, 0, 0, 0, 0, 0}, {16102, 0x4E7A, 0, 0, 0, 0, 0, 0}, {16102, 0x4E7C, 0, 0, 0, 0, 0, 0}, {16102, 0x4E7D, 0, 0, 0, 0, 0, 0},
    {16102, 0x4E81, 0, 0, 0, 0, 0, 0}, {16102, 0x4E83, 33, 0, 0, 0, 0, 0}, {16102, 0x4E88, 30, 0, 0, 0, 0, 0}, {16102, 0x4E89, 103, 158, 0, 0, 0, 0}, {16102, 0x4E8B, 0, 0, 0, 0, 0, 0}, {16102, 0x4EA1, 14, 108, 0, 0, 0, 0}, {16102, 0x4EA2, 19, 32, 0, 0, 0, 0},
    {16102, 0x4EA6, 0, 0, 0, 0, 0, 0}, {16102, 0x4EA7, 0, 0, 0, 0, 0, 0}, {16102, 0x4EA9, 0, 0, 0, 0, 0, 0}, {894462, 0x4E5D, 0, 0, 0, 0, 0, 0},
};
static inline void N3BarSeeded(N3BeatMove* m, const N3BarSeed* s, uint32_t who) {
    if (m->chose) { if (m->own == 1 && s->top > m->top) m->top = s->top; if (m->own == 1 && s->low < m->low) m->low = s->low; return; }   // what was learned here is better
    m->who = who; if (!m->hit) m->hit = s->hit; if (!m->end) m->end = s->end; if (!s->n) return;   // only known as an attack
    m->own = 1; m->part |= s->part; m->chose = s->n; m->top = s->top; m->low = s->low; m->hi = 700;
}
static inline N3BeatMove* N3BarMove(N3BeatMoves* k, uint32_t id) { for (int i = 0; id && i < k->n; ++i) if (k->m[i].id == id) return &k->m[i]; return 0; }
// His attacks that fit, those told least for how often he takes them himself first: every one stays about as common as it is with him.
static inline int N3BarPool(N3RushBeat* b, N3BeatMoves* k, const N3BeatBar* r, int big, int hp, int cm, uint64_t now, N3BeatMove** pool) {
    int n = 0; double chose = 1, used = 0; for (int i = 0; i < k->n; ++i) if (k->m[i].who == r->who) { chose += k->m[i].chose; used += k->m[i].used; }
    for (int tight = 1; tight >= 0 && n < 2; --tight) { n = 0;                // rather one more often than none
        for (int i = 0; i < k->n && n < 32; ++i) { N3BeatMove* const m = &k->m[i]; if (N3BarFits(k, m, r->who, big, hp, cm, now) && (!tight || (m->used + m->chose) / (used + chose) <= N3BR_MORE * m->chose / chose + 0.03)) pool[n++] = m; } }
    for (int i = n - 1; i > 0; --i) { const int j = N3BeatRoll(b, 0, i); N3BeatMove* const t = pool[i]; pool[i] = pool[j]; pool[j] = t; }
    for (int i = 1; i < n; ++i) for (int j = i; j > 0 && (pool[j]->used + 1) * (pool[j - 1]->chose + 1) < (pool[j - 1]->used + 1) * (pool[j]->chose + 1); --j) { N3BeatMove* const t = pool[j]; pool[j] = pool[j - 1]; pool[j - 1] = t; }
    return n;
}
// One of them for now, not `not` if there is another.
static inline N3BeatMove* N3BarPick(N3RushBeat* b, N3BeatMoves* k, const N3BeatBar* r, int big, int hp, int cm, uint64_t now, uint32_t not) {
    N3BeatMove* p[32]; const int n = N3BarPool(b, k, r, big, hp, cm, now, p); if (!n) return 0;
    const int i = N3BeatRoll(b, 0, n > 2 ? 1 : 0); return p[i]->id == not && n > 1 ? p[i ? 0 : 1] : p[i];
}
// The hole comes after this place; a bar of four or five attacks has two, half a bar apart and equally long.
static inline int N3BarHoleAt(const N3BeatBar* r, int i) { return i == r->holeAt || (N3BR_TWO && r->n >= 4 && i == (r->holeAt + r->n / 2) % r->n); }
// One of his attacks that fit now came far less often than with him.
static inline int N3BarOverdue(N3RushBeat* b, N3BeatMoves* k, const N3BeatBar* r, int hp, int cm, uint64_t now) {
    N3BeatMove* p[32]; if (!N3BarPool(b, k, r, 2, hp, cm, now, p)) return 0;
    double chose = 1, used = 0; for (int i = 0; i < k->n; ++i) if (k->m[i].who == r->who) { chose += k->m[i].chose; used += k->m[i].used; }
    return used > 20 && (p[0]->used + 0.5) * chose < N3BR_RARE * p[0]->chose * used;
}
// Which of the fight's patterns the wave number `bars` has: each one twice running, so it can be learned.
static inline int N3BarPat(int bars) { return bars / 2 % 2; }
// A new wave, its first attack runs: the bar, written into the wave's plan. Few patterns, always the same attacks in the same order: only where the hole sits changes.
static inline void N3BarMake(const N3RushCfg* c, N3RushBeat* b, N3BeatMoves* k, N3BeatBar* r, const N3BeatMove* cur, int hp, int cm, uint64_t now) {
    static const char* const f[3][4] = {{"abc", "abc", "acb", "abc"}, {"abab", "acbc", "abcb", "acab"}, {"ababc", "abcbc", "acabc", "acbab"}}; static const int ms[2][3] = {{600, 900, 1300}, {450, 700, 1000}};
    N3BeatMove* p[32]; const int n = N3BarPool(b, k, r, 0, hp, cm, now, p), w = b->st.waves; uint32_t key = 0;
    const int pn = N3BarPat(r->bars), had = r->pat[pn].n;
    r->n = had ? had : N3BeatRoll(b, 3, 4); r->at = 0; r->free = r->waiting = 0; r->holeFrom = r->ownAt = 0; r->asked = 0; r->fails = 0;
    const char* const s = f[r->n - 3][N3BeatRoll(b, 0, 3)]; N3BeatMove* pick[3] = {0, 0, 0};
    { int q = 0; for (int i = 0; i < n && q < 3; ++i) if (!cur || p[i]->id != cur->id) pick[q++] = p[i]; if (cur && N3BarFits(k, cur, r->who, 0, hp, cm, now)) { pick[2] = pick[1]; pick[1] = pick[0]; pick[0] = N3BarMove(k, cur->id); } if (q && !pick[2]) pick[2] = pick[0]; }  // what he began with is its first part
    for (int i = 0; i < r->n; ++i) { r->id[i] = pick[s[i] - 'a'] ? pick[s[i] - 'a']->id : 0; key = key * 31 + r->id[i]; }
    if (had) for (int i = 0; i < r->n; ++i) {                               // the known pattern; an attack that no longer belongs to him now gives way to another one, everywhere it was
        uint32_t id = r->pat[pn].id[i]; const N3BeatMove* const o = N3BarMove(k, id); if (o && N3BarFits(k, o, r->who, 0, hp, 0, now)) { r->id[i] = id; continue; }
        uint32_t to = 0; for (int q = 0; q < n && !to; ++q) { int in = 0; for (int z = 0; z < r->n; ++z) in |= r->pat[pn].id[z] == p[q]->id; if (!in) to = p[q]->id; }
        for (int z = i; z < r->n; ++z) if (r->pat[pn].id[z] == id) r->pat[pn].id[z] = to; r->id[i] = to;
    }
    else if (key && key == r->key) { const uint32_t t = r->id[1]; r->id[1] = r->id[2]; r->id[2] = t; }
    r->key = key;
    { int q = b->desperate == 1 ? 0 : N3BeatRoll(b, 0, 2); if (q == r->was) q = (q + N3BeatRoll(b, 1, 2)) % 3; if (r->bars == 0 && q == 0) q = 1;
      r->size = r->was = q; r->holeMs = (int)(ms[0][q] + (ms[1][q] - ms[0][q]) * b->rise) * N3RushClampI(100 + (60 - N3RushChance(c, hp)) / 2, 90, 130) / 100; }
    r->holeAt = had ? 1 + r->pat[pn].hole % (r->n - 1) : N3BeatRoll(b, 1, r->n - 1); r->loops = 3; r->both = -1; (void)w;   // the second time the same attacks, the hole one place on
    r->pat[pn].n = r->n; r->pat[pn].hole = r->holeAt; memcpy(r->pat[pn].id, r->id, sizeof r->id); r->on = 1; ++r->bars;
    if (b->wave > 0) {                                                      // the beat also fits the blows inside his attacks, which nothing can move: the length near the wave's own that they are nearest to
        double best = 1e9; const int from = b->beatLen; for (int len = from * 88 / 100; len <= from * 112 / 100; len += 5) {
            double off = (len > from ? len - from : from - len) * 0.1; for (int i = 0; i < r->n; ++i) { const N3BeatMove* const m = N3BarMove(k, r->id[i]); if (m && m->hit > 0 && m->end > m->hit + 15) off += N3BeatOff((int)((m->end - m->hit) * 100 / (b->wave * 0.06)), len); }
            if (off < best) { best = off; b->beatLen = len; } }
    }
    int q = 1; for (int i = 1; i < r->loops * r->n; ++i) b->seq[q++] = 'r';
    b->seq[q++] = 'H'; b->seq[q] = 0; b->pos = 1; b->again = 0; b->waveMax = N3BR_WAVE_MS;
}
static inline uint32_t N3BarAsk(N3BeatBar* r, const N3BeatMove* m, uint64_t now) { r->asked = m->id; r->askedAt = r->lostAt = now; r->waiting = 0; r->ownAt = 0; return m->id; }
// After N3BeatStep, each tick. cur = the running attack (0 = none), piece = the attack that just began was a part of the string before it, cm = how far the
// player is. Returns the attack he shall do next, 0 = nothing new; r->asked = it stays asked for until he begins one. It is only an answer: the game puts it in the
// place of his own choice at the moment he makes one, so he goes on where his moves let him, with their own pose. Nothing is ever cut before its last blow, and
// one whose blows are not known not before its recovery is over. b->keep: he begins none of his own (2: but his strings go on); b->hole: the player's time.
static inline uint32_t N3BarStep(const N3RushCfg* c, N3RushBeat* b, N3BeatMoves* k, N3BeatBar* r, const N3BeatMove* cur, const N3BeatAct* a, int piece, int hp, int cm, uint64_t now) {
    r->holeWas = r->soon = 0; b->hole = 0;
    if (r->wave > b->st.waves) { const uint32_t who = r->who; memset(r, 0, sizeof *r); r->who = who; }                      // another fight
    if (b->changed && !b->useTimed) {
        if (r->holeFrom) { r->holeWas = (int)(now - r->holeFrom); r->holePlan = r->holeMs; ++r->holes[r->size]; r->holeSum[r->size] += r->holeWas; }
        r->holeFrom = r->ownAt = r->restAt = r->beatFrom = 0; r->waiting = r->fails = 0; r->pick = 0;
        if (b->newWave) { r->wave = b->st.waves; r->on = 0; if (!b->last) N3BarMake(c, b, k, r, cur, hp, cm, now); }
        else if (piece && r->on && !b->last) { if (b->pos > 1 && b->off != N3BS_EXTRA && b->seq[b->pos - 1] != 'H') --b->pos; }   // his string: one attack of the bar
        else if (b->off != N3BS_EXTRA) {
            ++r->at; const int i = r->at % (r->n ? r->n : 1);
            if (r->on && !b->last && cur && !r->id[i] && N3BarFits(k, cur, r->who, 0, hp, cm, now)) r->id[i] = cur->id;      // his own choice in a free place: from now on it is a part of the bar
        }
        r->free = N3BeatDice(b, N3BR_FREE_PCT) || (N3BarOverdue(b, k, r, hp, cm, now) && N3BeatDice(b, N3BR_RARE_PCT));      // a rare one of his gets its place
    }
    if (a->busy) r->lostAt = now;                                            // a leap or a turn of his own first
    if (r->asked && now - r->lostAt > N3BR_LOST_MS) { r->asked = 0; ++r->fails; }                                          // it did not come: his own mind, for this one
    if (b->useTimed || a->down || a->react || a->shared || !a->ok) { r->waiting = 0; r->restAt = r->holeFrom = r->ownAt = 0; r->asked = 0; return 0; }
    const int end = a->attack && a->end > b->end ? a->end : b->end, known = end > 0 && (b->hit > 0 || a->hit > 0), string = a->link && b->attacking && !b->open && (!known ? b->frames < 240 : b->frames < end + N3BR_STRING);
    if (string) { r->restAt = 0; b->lead = 0; return 0; }                   // his string plays on, at its own frames
    const int done = a->past && b->attacking ? a->past > 0 : b->frames >= end;     // his own clock knows best
    const int own = b->rec > 0 && b->frames >= b->rec;                      // his recovery is over by itself
    const int over = !b->attacking || (a->locked ? own && b->frames >= end : known ? done : b->rec > 0 && b->frames >= b->rec && b->frames >= end + N3BR_AFTER), rest = !b->attacking || (known ? done : over);   // he may go on; he can no longer hit
    if (!over) r->asked = 0;                                                // his blows last longer than was known: not yet
    if (!rest) r->restAt = 0; else if (!r->restAt) r->restAt = now;
    if (b->open && (b->openLeft > 100 || b->cd == N3CD_HOLD)) return 0;     // slow time
    if (b->last && !b->open) return 0;                                      // the heavy attack
    if (!b->open && (!r->on || r->wave != b->st.waves)) return 0;
    const int age = (int)(now - b->waveAt), big = !b->open && (b->seq[b->pos] == 'H' || age > b->waveMax);
    const char next = b->open ? 'r' : big ? 'H' : b->seq[b->pos]; const int slot = b->open || r->at < 0 ? 0 : (r->at + 1) % r->n;
    const int hole = !b->open && r->at < r->n * r->loops && N3BarHoleAt(r, r->at % r->n) && r->at / r->n != r->both && age < b->waveMax + 2500;
    b->cd = N3CD_DUE; if (!known) b->lead = 0; b->keep = 0;                 // he may think of the next one already. Nothing of his is refused but in a hole; where his last blow is not known he goes on where the game has it
    if (!rest) return 0;
    if (hole) {
        if (!r->holeFrom) r->holeFrom = now;
        const int left = r->holeMs - (int)(now - r->holeFrom); b->hole = b->keep = 1; r->soon = left < N3BR_SOON_MS;
        if (left > N3BR_WISH_MS) b->cd = N3CD_HOLD;                         // he does not think of the next one yet: refused again and again he runs out of wishes and stands there for 0.6 s
        if (left > N3BR_ANSWER_MS) return 0;                                             // never shorter than it was planned
    }
    if (!over || r->asked) return 0;
    if (r->fails) { b->keep = 0; b->lead = !a->locked; return 0; }
    if (a->busy) { if (!r->waiting) { r->waiting = 1; r->waitAt = now; } if (now < r->waitAt + (hole ? 0 : 200)) return 0; }              // a leap or a turn of his own: not cut short, unless it does not end
    N3BeatMove* m = r->pick ? N3BarMove(k, r->pick) : 0; if (m && !N3BarFits(k, m, r->who, 2, hp, 0, now) && !big) m = 0;
    if (!m) {
    if ((r->free || r->same >= 2) && !big && !hole) {                       // his own choice
        b->keep = 0; b->lead = !a->locked; if (!r->ownAt) r->ownAt = now;
        if (now - r->ownAt < N3BR_OWN_MS) return 0;
        m = N3BarPick(b, k, r, 2, hp, cm, now, cur ? cur->id : 0);    // he said nothing: any attack of his, the slow ones too
    }
    if (!m && b->open && r->pat[N3BarPat(r->bars)].n) { m = N3BarMove(k, r->pat[N3BarPat(r->bars)].id[0]); if (m && (!N3BarFits(k, m, r->who, 0, hp, cm, now) || (cur && m->id == cur->id))) m = 0; }   // the next wave opens as its pattern does
    if (!m && !big && !b->open) { m = N3BarMove(k, r->id[slot]); if (m && (!N3BarFits(k, m, r->who, 0, hp, cm, now) || (cur && m->id == cur->id))) m = 0; }
    if (!m) m = N3BarPick(b, k, r, big, hp, cm, now, cur ? cur->id : 0);
    if (!m && big) m = N3BarPick(b, k, r, 3, hp, cm, now, cur ? cur->id : 0);
    }
    if (!m || (cur && m->id == cur->id && b->attacking)) { b->lead = !a->locked; b->keep = 0; return 0; }   // nothing known: his own mind
    if (!b->open) {                                                         // the blows make the rhythm, not his speed: he waits out of his last attack until the first blow of the next one will be on the beat
        const int w = N3BeatWait(b, N3BeatMoveHit(k, m, 0), now + N3BR_ANSWER_MS); if (!r->beatFrom) r->beatFrom = now;
        if (w > N3BR_EARLY_MS && now - r->beatFrom < (uint64_t)b->beatLen) { r->pick = m->id; b->keep = 2; if (w > N3BR_EARLY_MS + N3BR_WISH_MS) b->cd = N3CD_HOLD; return 0; }
    }
    if (!b->open && !big && !r->id[slot] && N3BarFits(k, m, r->who, 0, hp, cm, now)) r->id[slot] = m->id;
    return r->pick = 0, N3BarAsk(r, m, now);
}
// An attack began (before N3BarStep): 1 = it is the one the bar asked for.
static inline int N3BarCame(N3BeatMoves* k, N3BeatBar* r, uint32_t id) {
    const int came = r->came = r->asked && r->asked == id; r->asked = 0; if (!came) { r->same = 0; return 0; }
    r->same = r->last == id ? r->same + 1 : 0; r->last = id; ++r->played; r->fails = 0; { N3BeatMove* const m = N3BarMove(k, id); if (m) ++m->used; } return 1;
}
// The game asks what he does next and he said `raw`; want = the bar's attack (0 = none), keep = the player's time. Returns what he does: raw, want, or N3BR_NOTHING.
// His own links stay his: a part of a string, or what was only ever seen to follow on this very attack, is never answered with something else, wherever his
// move has it, before its last blow too. The bar's attack only takes the place of an attack he begins anew, or of standing and a plain step.
#define N3BR_NOTHING 0xFFFFFFFFu
// keep 2 = he only waits for the beat: a string of his own still goes on.
static inline uint32_t N3BarAnswer(const N3BeatMoves* k, uint32_t raw, int plain, uint32_t want, int keep) {
    const N3BeatMove* m = 0; for (int i = 0; i < k->n && !m; ++i) if (k->m[i].id == raw) m = &k->m[i];
    if (want) return plain || (m && m->own == 1) ? want : raw;
    return m && (keep == 1 || (keep == 2 && m->own == 1)) ? N3BR_NOTHING : raw;
}
// He shall begin no attack now: is this one? One not seen yet passes, nobody knows what it is. (While his own string plays on, b->keep is 0.)
static inline int N3BarRefuse(const N3BeatMoves* k, uint32_t id, int keep) {
    if (keep) for (int i = 0; i < k->n; ++i) if (k->m[i].id == id) return 1;
    return 0;
}
#endif
