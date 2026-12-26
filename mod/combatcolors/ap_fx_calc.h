// ap_fx_calc.h - Arts Proficiency ki colour: the colour math, the effect id list and the counts of the effect log. Pure C, no game, no
// Windows (tests/ap_fx_test.c).
#ifndef N3_AP_FX_CALC_H
#define N3_AP_FX_CALC_H
#include <stdint.h>
#include <stdlib.h>
#include "../common/color_calc.h"
#include "../common/effect_tint.h"  // ApFxBytes, ApFxFloats
// "10500, 10510" -> ids; what is no number above 0 is skipped.
static inline int ApFxIds(const char* s, uint32_t* out, int max) {
    int n = 0;
    while (*s && n < max) {
        char* e; const unsigned long v = strtoul(s, &e, 10);
        if (e == s) { ++s; continue; }
        if (v && v < 0xFFFFFFFFul) out[n++] = (uint32_t)v;
        s = e;
    }
    return n;
}
// 11800 .. 11899: the game's effect list has one closed group there, and every one of it that was seen belongs to Arts Proficiency.
static inline int ApFxNear(uint32_t id) { return id >= 11800 && id < 11900; }
// The slash of a swing. From the game's motion files (361 files, each move's effects with their frame) and the effect files:
//   10060 .. 10427: ten ids per weapon type and hand; the last digit is the look: 0 the player's, 1 mostly enemies', the others variants,
//     probably elements (the files say 10230 / 10240, the log 10233 / 10243). Up to 1026x a slash is made of particle type 6, the ribbon. From
//     1029x on the second set, for special swings. 11710, 11712 always start with a 1014x. 11900 .. 11927: ribbons of one more weapon type.
//   11280, 11281: ribbons too, in moves of most weapons that have no other slash.
//   11050 .. 11060: four flashes, no ribbon, at the beats of a heavy swing, alone or with a ribbon.
//   100100 .. 100350: the strikes of skills (thrusts and others). Not 100362: that one is a change of weapon.
// Seen in the game with our colour: 10060 with 11050. Logged at the player's swings: 10064, 10065, 10068, 10100, 10123, 10133, 10140, 10233, 10243,
// 10290, 10300, 10383, 10393, 11712, 100100, 100102, 100226, 100276. The rest is from the files. A check from another side: during AP 11890
// starts with the player's swings, and at 619 of its 635 places in the files one of the ids below starts within 6 frames.
// Enemies use the same ids: whose effect it is says ApFxMine.
static inline int ApFxSlash(uint32_t id) {
    return (id >= 10060 && id <= 10427) || (id >= 11050 && id <= 11060) || id == 11280 || id == 11281 || (id >= 11710 && id <= 11712)
        || (id >= 11900 && id <= 11927) || (id >= 100100 && id <= 100350);
}
// What an effect that starts in a martial art of the player's can be (cc_martial.h): all but the pulses and Arts, which have rows of their own, and what comes with
// every move: steps, dust, sparks and marks of a hit (all below 600, 1000 .. 9999, 40xxx, 50xxx, 55xxx, 65xxx, 1400xx), what stays on a character (35xxx, 80xxx,
// 81xxx, 170xxx), an element on the blade (206482), a change of weapon (100362, 100364), and what belongs to a place (600000 up). From the effect logs.
static inline int ApFxMartial(uint32_t id) {
    const uint32_t k = id / 1000;
    if (id < 10000) return id >= 600 && id < 1000;
    if (id == 10490 || id == 10500 || id == 10510 || id == 10530 || ApFxNear(id) || id == 100362 || id == 100364 || id == 206482 || (id >= 140000 && id < 140100)) return 0;
    return k != 35 && k != 40 && k != 50 && k != 55 && k != 65 && k != 80 && k != 81 && k != 170 && k < 600;
}
// The same for the Guardian Spirit attack of the player's (cc_spirit.h). The logs of 12-22 and 12-23 have 17 Eight-Handed Blades: 180805, 180815, 180817 (the
// blows), 170003 .. 170107 (the light on the body as it starts, 170082 as it ends) start in it every time and at no other time. 10560 has a row of its own (Arts),
// 1073x and 1074x are on whoever is hit. body = the one who starts it is the spirit itself: what stays on a character is its own light then.
static inline int ApFxSpirit(uint32_t id, int body) {
    const uint32_t k = id / 1000; if (id == 10560 || (id >= 10730 && id < 10750)) return 0;
    return ApFxMartial(id) || k == 170 || (body && (k == 35 || k == 80 || k == 81));
}
static inline int ApFxHas(const uint32_t* ids, int n, uint32_t id) { for (int i = 0; i < n; ++i) if (ids[i] == id) return 1; return 0; }
// Effect log: how often each effect id started with AP on and off. Every start is counted, the first few of each kind get a line.
enum { APFX_STAT_IDS = 768, APFX_STAT_LINES = 8, APFX_STAT_OWN = 64 };  // more lines for the player's own effects
typedef struct { uint32_t id, on, off, mine; } ApFxStat;  // mine = starts with AP on whose owner is the player
typedef struct { ApFxStat s[APFX_STAT_IDS]; int n; uint32_t lost; } ApFxStats;
static inline int ApFxCount(ApFxStats* t, uint32_t id, int ap, int mine) {  // 1 = give this start its own log line
    int i = 0;
    while (i < t->n && t->s[i].id != id) ++i;
    if (i == t->n) {
        if (t->n == APFX_STAT_IDS) { ++t->lost; return 0; }
        t->s[t->n].id = id; t->s[t->n].on = t->s[t->n].off = t->s[t->n].mine = 0; ++t->n;
    }
    if (ap && mine) ++t->s[i].mine;
    return (ap ? ++t->s[i].on : ++t->s[i].off) <= (uint32_t)(mine ? APFX_STAT_OWN : APFX_STAT_LINES);
}
#endif
