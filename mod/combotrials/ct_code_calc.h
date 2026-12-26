// ct_code_calc.h - a trial as a share code (N3CT1-..., the Menu tool's service "codes": shared/abi/codes_abi.h): what of a trial is in it, in one function for both ways, and what
// the player is told about it. Pure; tests/ct_code_test.cpp. The recorded ghost is not in it: megabytes. A pasted code is untrusted: what comes out is written as a trial
// file and read back by the strict reader (ct_trial_calc.h), so a code can hold nothing a file could not. Nothing in it names a path, an account or a character.
// CODES ARE OUT THERE: a change to k_cc_prime or to CcWalk makes every old code unreadable. Then the kind's version goes up, and version 1 must still be read.
#pragma once
#include "ct_trial_calc.h"
#include "../shared/abi/codes_abi.h"
static const char k_cc_prime[] =
    "Spear\0Sword\0Switchglaive\0Dual Swords\0Axe\0Odachi\0Caestus\0Hoko and Shield\0Ninja Sword\0Ninja Dual Swords\0Kusarigama\0Tonfa\0Hatchets\0Splitstaff\0Talons\0"
    "Ninja Hoko and Shield\0Sword trial 1\0Odachi trial 2\0Dual Swords trial 3\0Ninja Sword trial 4\0Kusarigama trial 1\0Combo\0The Dragon of the Heavenly Mountain\0"
    "Flying Swallow\0Falling Moon\0Phantom Thunder Strike\0Divine Wind Slash\0Living Water: Heaven\0Living Water: Earth\0Piercing Fang\0Shadow Walk\0Tiger Sprint\0"
    "Demon Dance\0Phoenix Rain\0Lightning Blade\0Rising Whirlwind Kick\0Aerial Drop\0Ultimate Technique\0Izuna Drop\0Mist\0Style Shift\0Switch Stance: Blade\0Sword Ki: Fire\0"
    "Backstep\0Dodge (Low)\0Dodge (Mid)\0Dodge (High)\0Dodge, forward\0Dodge, back\0Dodge, left\0Dodge, right\0Deflect\0Perfect Deflect\0Stance change (Low)\0"
    "Stance change (Mid)\0Stance change (High)\0Jump, takeoff\0Aerial Quick 1\0Aerial Strong 1\0Running Quick\0Running Strong\0Dash Quick\0Dash Strong\0Ninja Strong 1\0"
    "Ninja Quick 1\0Ninja Quick 2\0Quick 1\0Quick 2\0Quick 3\0Quick 4\0Strong 1\0Strong 2\0Strong 3\0Low Quick 3\0Low Quick 4\0High Quick 3\0High Quick 2\0High Quick 1\0"
    "High Strong 2\0High Strong 1\0Low Strong 2\0Low Strong 1\0Low Quick 2\0Low Quick 1\0Mid Strong 2\0Mid Strong 1\0Mid Quick 4\0Mid Quick 3\0Mid Quick 2\0Mid Quick 1\0"
    "Ki Pulse (High)\0Ki Pulse (Low)\0Ki Pulse (Mid)\0Flux\0Flux II\0Perfect Ki Pulse (High)\0Perfect Ki Pulse (Low)\0Perfect Ki Pulse (Mid)\0";

static const N3CodeKind kCtCode = {(uint32_t)sizeof(N3CodeKind), 1, "CT", "Combo Trials", "Training > Combo Trials > Play a trial", k_cc_prime, nullptr};
enum { CCF_FLAG = 1, CCF_STEPS, CCF_SAME, CCF_PRESS, CCF_COUNT, CCF_IN, CCF_MS, CCF_ID = 16 };
static inline uint32_t CtMix(uint32_t a, uint32_t b) { a = (a ^ b) * 0x9E3779B1u; return a ^ a >> 13; }
static inline int CcSame(const CtStep* a, const CtStep* b) {  // all but the times
    const CtPress *p = &a->press, *q = &b->press;
    return a->act == b->act && a->skill == b->skill && a->nalso == b->nalso && !memcmp(a->also, b->also, sizeof *a->also * (size_t)a->nalso) && a->stance == b->stance && a->weapon == b->weapon &&
           !strcmp(a->name, b->name) && p->nin == q->nin && p->nheld == q->nheld && !memcmp(p->in, q->in, (size_t)p->nin) && !memcmp(p->held, q->held, (size_t)p->nheld) && p->dir == q->dir && p->word == q->word;
}
static inline int CcWeapon(N3Coder* x, int w, int* unknown) {
    char s[32];
    snprintf(s, sizeof s, "%s", x->reading ? "" : AoWeaponName(w));
    x->text(x, s, sizeof s);
    if (x->reading && !x->bad && (w = CtWeapon(s)) < 0) { *unknown = 1; w = 0; }
    return w;
}
static inline void CcIds(N3Coder* x, uint8_t* v, int* n, uint32_t name, uint32_t kind) {
    *n = x->num(x, CCF_COUNT + 64 * kind, *n, 4, name, 0);
    if (*n > CT_IDS) { x->bad = 1; *n = 0; return; }
    for (int i = 0; i < *n; ++i) v[i] = (uint8_t)x->num(x, CCF_IN + 64 * kind, v[i], 8, i ? v[i - 1] : 256, name);
}
// The one description of what is in a code, for both ways. Unpacking: t is all 0 before, and only for CtWrite + CtParse afterwards.
static inline void CcWalk(N3Coder* x, CtTrial* t, int* unknown) {
    const int un = x->reading;
    int wait = 0, hold = 0, delay = 0;
    x->text(x, t->title, CT_TITLE);
    if (x->num(x, CCF_FLAG, t->by[0] != 0, 1, 0, 0)) x->text(x, t->by, CT_BY);
    t->weapon = CcWeapon(x, t->weapon, unknown);
    t->n = x->num(x, CCF_STEPS, t->n, 7, 0, 0);
    if (t->n > CT_STEPS) { x->bad = 1; t->n = 0; }
    for (int i = 0; i < t->n && !x->bad; ++i) {
        CtStep* s = &t->s[i];
        int back = 0;
        if (!un) for (int k = 1; k <= i && !back; ++k) if (CcSame(s, s - k)) back = k;
        if (i) back = x->num(x, CCF_SAME, back, 6, 0, 0);
        if (back > i) { x->bad = 1; break; }
        if (back) { if (un) *s = *(s - back); }
        else {
            const CtStep* was = i ? s - 1 : 0;
            const uint32_t name = x->text(x, s->name, AO_NAME);
            const uint32_t w0 = was ? (uint32_t)was->weapon : 99, st = was ? (uint32_t)was->stance + 1 : 99;
            s->press.word = x->num(x, CCF_PRESS, s->press.word, 4, name, 0);
            CcIds(x, s->press.in, &s->press.nin, CtMix((uint32_t)s->press.word, 5), 0);
            CcIds(x, s->press.held, &s->press.nheld, 0, 1);
            s->press.dir = x->num(x, CCF_PRESS + 64, s->press.dir, 3, 0, 0);
            s->stance = x->num(x, CCF_PRESS + 128, s->stance + 1, 3, st, name) - 1;
            const int own = x->num(x, CCF_FLAG + 64, s->weapon != t->weapon, 1, w0, 0);
            if (own) s->weapon = CcWeapon(x, s->weapon, unknown); else s->weapon = t->weapon;
            s->act = x->word(x, CCF_ID, s->act, was ? was->act : 0, name);
            const int sk = x->num(x, CCF_FLAG + 128, s->skill != 0, 1, name, 0);
            s->skill = sk ? x->word(x, CCF_ID + 1, s->skill, 0, name) : 0;
            s->nalso = x->num(x, CCF_COUNT + 128, s->nalso, 4, 0, 0);
            if (s->nalso > CT_ALSO) { x->bad = 1; s->nalso = 0; }
            for (int k = 0; k < s->nalso; ++k) s->also[k] = (uint16_t)x->word(x, CCF_ID, s->also[k], k ? s->also[k - 1] : s->act, 0);
            if (un && (s->press.word >= CTW_N || s->press.dir >= CT_DIR_N || s->stance >= CT_ST_N)) x->bad = 1;
        }
        s->wait = wait = (int)x->word(x, CCF_MS, (uint32_t)s->wait, (uint32_t)wait, 0);
        s->delay = delay = (int)x->word(x, CCF_MS + 1, (uint32_t)s->delay, (uint32_t)delay, 0);
        s->hold = hold = (int)x->word(x, CCF_MS + 2, (uint32_t)s->hold, (uint32_t)hold, 0);
    }
}
typedef struct { CtTrial t; int unknown; char text[CT_FILE_MAX + 1]; } CtCode;  // big: static, one thread
static inline int32_t CtCodeWalk(N3Coder* c, void* data) {
    CtCode* w = (CtCode*)data;
    if (c->reading) { memset(&w->t, 0, sizeof w->t); w->unknown = 0; }
    CcWalk(c, &w->t, &w->unknown);
    return !c->bad;
}
// After a read: 1 = w->t is a trial the file reader takes. Else why.
static inline int CtCodeDone(CtCode* w, char* why, size_t n) {
    CtErr e = {};
    if (w->unknown) { snprintf(why, n, "This trial has a weapon your version does not know. Update your mods."); return 0; }
    w->t.got = 1;
    const int k = CtWrite(&w->t, w->text, sizeof w->text);
    if (k && CtParse(w->text, (size_t)k, &w->t, &e)) return 1;
    snprintf(why, n, "This code is damaged. Copy it again, all of it.");
    return 0;
}

// ---- what the player is told before it is saved
static inline const char* CtStyle(const CtTrial* t) {
    int sam = 0, nin = 0;
    const int first = CtWeapon("Ninja Sword");  // from here on in the list: the weapons of the ninja style
    for (int i = 0; i < t->n; ++i) { const CtStep* s = &t->s[i]; if (s->stance == CT_ST_NINJA || (s->stance == CT_ST_NONE && s->weapon >= first)) nin = 1; else sam = 1; }
    return sam && nin ? "Samurai and Ninja" : nin ? "Ninja" : "Samurai";
}
// The i-th skill a trial uses, each once (moves without a skill of their own can be done by everybody). Null = no more.
static inline const char* CtSkillOf(const CtTrial* t, int i) {
    for (int a = 0; a < t->n; ++a) {
        int b = 0;
        if (!t->s[a].skill) continue;
        while (b < a && (!t->s[b].skill || strcmp(t->s[b].name, t->s[a].name))) ++b;
        if (b == a && !i--) return t->s[a].name;
    }
    return 0;
}
// What the player typed as his name -> the author of a code: plain signs, no space around it. "" = none.
static inline void CtAuthor(const char* in, char out[CT_BY]) {
    int n = 0;
    while (*in == ' ') ++in;
    for (; *in && n < CT_BY - 1; ++in) if (*in >= 0x20 && *in <= 0x7E) out[n++] = *in;
    while (n && out[n - 1] == ' ') --n;
    out[n] = 0;
}
