// The song (rush_song.h): a made-up boss who plays what he is asked for, with real recoveries. Sections, rounds, the time between first blows, gaps.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../rush_song.h"
static int checks, fails;
#define CHECK(x) do { ++checks; if (!(x)) { ++fails; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
typedef struct Mv { uint32_t id; int hit, end, rec, part, next; } Mv;
static const Mv kM[] = {{1, 49, 59, 140, 0, 0}, {2, 33, 33, 95, 0, 0}, {3, 48, 55, 142, 0, 0}, {4, 42, 48, 100, 0, 0}, {5, 60, 66, 130, 0, 0}, {6, 81, 89, 114, 1, 60}, {7, 55, 131, 260, 0, 0}, {8, 42, 82, 160, 0, 0}, {9, 90, 141, 280, 0, 0}, {10, 110, 150, 300, 0, 0},
                        {60, 16, 31, 41, 1, 61}, {61, 19, 32, 136, 0, 0}};
static const Mv* Of(uint32_t id) { for (int i = 0; i < 12; ++i) if (kM[i].id == id) return &kM[i]; return 0; }
static N3RushCfg Tier(int t) {  // Boss Rush's BuildRushCfg values (the real ones: bossrush/tests/rush_phases_test.cpp)
    static const int k[3][10] = {{20, 8, 33, 111, 18, 90, 13, 120, 101, 20}, {40, 16, 66, 123, 36, 80, 26, 140, 102, 40}, {60, 25, 100, 135, 55, 70, 40, 160, 103, 60}};
    N3RushCfg c; memset(&c, 0, sizeof c);
    c.size = (int)sizeof c; c.version = N3RUSH_VERSION; c.on = 1; c.hpPct = 100; c.dmgPct = 100; c.recoveryPct = 100;
    c.chancePct = k[t][0]; c.enrageAddPct = k[t][1]; c.enrageHpPct = 40; c.basePct = k[t][8];
    c.fastW = k[t][2]; c.fastPct = k[t][3]; c.fastMinMs = 6000; c.fastMaxMs = 10000; c.slowW = k[t][4]; c.slowPct = k[t][5]; c.slowMinMs = 6000; c.slowMaxMs = 9000;
    c.odW = k[t][6]; c.odPct = k[t][7]; c.odMinMs = 4000; c.odMaxMs = 6000; c.odCoolMs = 32000;
    c.tempoSlowPct = 70; c.tempoSlowMs = 1200; c.tempoFastPct = 140; c.tempoFastMs = 2400;
    N3RushSanitize(&c); c.cancelChancePct = k[t][9]; return c;
}
// 25 December, 00:01 and 00:03 in the real game: "U broke his ai he spamming one move". kind 0 = the player far off, only one attack reaches him; 1 = the quick attack goes on into a
// second one that his data does not name (4E87 > 4E88), told apart or not; 2 = at every step his own choice, an attack that does not come or a stagger now and then; 3 = nothing asked for ever comes.
static void Spam(int kind, uint32_t seed) {
    static N3BeatMoves k; memset(&k, 0, sizeof k); const N3RushCfg c = Tier(2); N3RushBeat b; N3BeatReset(&b, seed); N3BeatBar r; memset(&r, 0, sizeof r); r.who = 7; srand(seed);
    for (int i = 0; i < 10; ++i) { N3BeatMove* m = N3BeatMoveOf(&k, 100 + (uint64_t)i, kM[i].id); m->who = 7; m->own = 1; m->hit = kM[i].hit; m->end = kM[i].end; m->rec = kM[i].rec; m->part = kM[i].part; m->chose = 9; m->hi = kind == 0 && i != 1 ? 300 : 830; m->top = 100; }
    const Mv* cur = 0; static const Mv follow = {77, 24, 0, 68, 0, 0}; uint64_t row = 1, wantAt = 0, idle = 0, secAt = 0; double fr = 0; uint32_t want = 0, lastId = 0, heads[4] = {0}; int same = 0, most = 0, react = 0, cm = 300, sec = -1, bars = 0, part = 0, ends = 0, attacks = 0; double longest = 0;
    for (uint64_t t = 1000; t < 90000; t += 12) {
        if (kind == 0) cm = cur ? 700 : 300 + 400 * (t / 1000 % 9 < 6);
        int begun = 0, linked = 0; if (cur) fr += 12 * b.pct * .0006;
        if (react && --react == 0) ++row;
        if (cur && kind == 1 && cur->id == 2 && fr >= (seed & 1 ? 12 : 60)) { cur = &follow; fr = 0; ++row; begun = 1; linked = seed % 4 < 3; part = 1; }
        else if (cur && fr >= cur->rec) { cur = 0; ++row; idle = t; }
        if (!cur && !react) {
            const int leak = kind == 2 && rand() % 260 == 0, own = (!b.keep && t - idle > 400) || leak; uint32_t id = 0;
            if (want && kind != 3 && t >= wantAt && !(kind == 2 && rand() % 5 == 0)) id = want; else if (own) { id = kM[rand() % 9].id; if (N3SongBanned(&r, id)) id = 0; }
            if (want && t >= wantAt) want = 0;
            if (id) { cur = Of(id); fr = 0; ++row; begun = 1; part = 0; }
        }
        if (cur && !begun && kind == 2 && rand() % 900 == 0) { react = 60; cur = 0; ++row; want = 0; }
        N3BeatAct a; memset(&a, 0, sizeof a); a.ok = 1; a.row = row; a.react = react > 0; if (cur) { a.attack = 1; a.hit = cur->hit; a.end = cur->end; a.rec = cur->rec; a.frame = fr; a.past = cur->end ? fr >= cur->end ? 1 : -1 : 0; a.rate = 1; a.locked = 1; }
        N3BeatMove* mv = cur ? N3BeatMoveOf(&k, row, cur->id) : 0; if (mv && !mv->hit) { mv->hit = cur->hit; mv->rec = cur->rec; mv->who = 7; }
        N3BeatStep(&c, &b, t, 90, &a); if (b.changed && mv) N3BarCame(&k, &r, mv->id);
        if (begun && !part) { ++attacks; same = cur->id == lastId ? same + 1 : 1; lastId = cur->id; if (same > most) most = same; memmove(heads + 1, heads, 3 * sizeof *heads); heads[0] = lastId; }
        const uint32_t w = N3SongStep(&c, &b, &k, &r, mv, &a, linked, 90, cm, t); if (!r.asked) want = 0;
        if (w) { want = w; wantAt = t + (uint64_t)(10 + rand() % 70); CHECK(!N3SongBanned(&r, w)); }
        if (r.bars != bars || r.sec != sec || r.secNew) { if (bars && !b.open && (double)(t - secAt) > longest) longest = (double)(t - secAt); ends += r.say[0] != 0; bars = r.bars; sec = r.sec; secAt = t; }
        if (r.big || b.open || react) secAt = t;
    }
    if (most > 2 || longest > 19500 || ends < 3 || attacks < 20) printf("kind %d seed %u: the same attack %d times in a row, longest section %.1f s, %d sections, %d attacks\n", kind, seed, most, longest / 1000, ends, attacks);
    CHECK(most <= 2); CHECK(longest <= 19500); CHECK(ends >= 3); CHECK(attacks >= 20);
}
int main(void) {
    for (int kind = 0; kind < 4; ++kind) for (uint32_t s = 1; s < 60; ++s) Spam(kind, s);
    const N3RushCfg c = Tier(2); static N3BeatMoves k; int show = getenv("SHOW") != 0; int off = 0, pairs = 0, secN[3] = {0}, full = 0, planned = 0, waves = 0, breaks = 0;
    for (uint32_t seed = 1; seed < 40; ++seed) {
        memset(&k, 0, sizeof k); N3RushBeat b; N3BeatReset(&b, seed); N3BeatBar r; memset(&r, 0, sizeof r); r.who = 7;
        for (int i = 0; i < 10; ++i) { N3BeatMove* m = N3BeatMoveOf(&k, 100 + (uint64_t)i, kM[i].id); m->who = 7; m->own = 1; m->hit = kM[i].hit; m->end = kM[i].end; m->rec = kM[i].rec; m->part = kM[i].part; m->chose = 9; m->hi = 700; m->top = 100; }
        const Mv* cur = 0; uint64_t row = 1; double fr = 0; uint32_t want = 0; uint64_t wantAt = 0; int piece = 0, wasPiece = 0, react = 0, lastCame = 0; uint64_t lastMs = 0; int sum[4][4]; memset(sum, 0, sizeof sum);
        srand(seed);
        for (uint64_t t = 1000; t < 100000; t += 12) {
            const int hp = 100 - (int)(t / 1100); int newAct = 0; if (cur) fr += 12 * b.pct * .0006;
            if (react && --react == 0) { ++row; cur = 0; }
            if (cur && cur->next && fr >= cur->rec) { cur = Of((uint32_t)cur->next); fr = 0; ++row; piece = 1; newAct = 1; }
            else if (cur && fr >= cur->rec) { cur = 0; ++row; piece = 0; }
            if (!cur && !react && want && t >= wantAt) { cur = Of(want); fr = 0; ++row; piece = 0; newAct = 1; want = 0; }
            if (cur && !react && seed % 3 == 0 && rand() % 900 == 0) { react = 60; cur = 0; ++row; want = 0; ++breaks; }
            N3BeatAct a; memset(&a, 0, sizeof a); a.ok = 1; a.row = row; a.react = react > 0; if (cur) { a.attack = 1; a.hit = cur->hit; a.end = cur->end; a.rec = cur->rec; a.link = cur->next != 0; a.frame = fr; a.piece = piece; a.past = fr >= cur->end ? 1 : -1; a.rate = 1; a.locked = 1; }
            N3BeatMove* mv = cur ? N3BeatMoveOf(&k, row, cur->id) : 0; if (mv && !mv->hit) { mv->hit = cur->hit; mv->end = cur->end; mv->rec = cur->rec; mv->who = 7; mv->own = 2; }
            N3BeatStep(&c, &b, t, hp, &a); if (b.changed && mv) N3BarCame(&k, &r, mv->id);
            CHECK(b.changed == newAct || react); const uint32_t w = N3SongStep(&c, &b, &k, &r, mv, &a, wasPiece && piece, hp, 300, t); wasPiece = cur && cur->next; (void)lastCame; (void)lastMs; if (r.asked == 0) want = 0;
            if (w) { CHECK(!cur || fr >= cur->rec || b.open); want = w; wantAt = t + (uint64_t)(10 + rand() % 70); }
            if (r.say[0]) { if (show && seed < 4) printf("%5.1f %s\n", (double)t / 1000, r.say); ++secN[r.sec % 3]; full += r.full; planned += r.rounds; 
                if (!r.why[0]) { int at[4] = {0}, n = 0; for (int i = 1; i < r.nb; ++i) { const int s = r.bs[i]; if (s == r.n - 1 && i >= r.nb - 1 && r.rounds > 2) continue;   /* the last round may close with another attack */ if (n++ >= r.n && at[s]) { ++pairs; if (abs(at[s] - r.bt[i]) > 100) { ++off; if (show) printf("OFF %u: %s\n", seed, r.say); } } at[s] = r.bt[i]; } } }
            if (b.newWave) ++waves;
        }
    }
    printf("waves %d, rounds %d of %d, the same place in the next round more than 100 ms off: %d of %d, staggers %d\n", waves, full, planned, off, pairs, breaks);
    CHECK(pairs > 120 && off * 50 < pairs); CHECK(waves > 60); CHECK(N3SongPct(&c, 0) * 13 < N3SongPct(&c, 1) * 10 + 20 && N3SongPct(&c, 2) >= N3SongPct(&c, 0) * 16 / 10);
    printf("speeds %d %d %d\n", N3SongPct(&c, 0), N3SongPct(&c, 1), N3SongPct(&c, 2));
    printf("rush_song_test: %d checks, %d failed\n", checks, fails); return fails ? 1 : 0;
}
