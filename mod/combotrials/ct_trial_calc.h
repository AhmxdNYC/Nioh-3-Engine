// ct_trial_calc.h - a combo trial, and its file (pure; tests/ct_calc_test.cpp).
// A press is kept as the game's own inputs, not as a key, so a trial fits controller, keyboard and any key setting; "button" is only a word for people.
// A trial file is plain text that anyone may have written, so it is read strictly: known keys only, each once and in range, plain ASCII, limits on size,
// lines and steps. Anything else = the file is refused with the line number and the reason. Nothing in a file names a path, a program or a player.
#pragma once
#include "ct_input_calc.h"
#include "../common/move_names/an_name_calc.h"

#define CT_FORMAT 1
#define CT_STEPS 64
#define CT_ALSO 8
#define CT_FILE_MAX (24 * 1024)
#define CT_LINE_MAX 160
#define CT_TITLE 48
#define CT_BY 24
#define CT_BY_LINE "; by ="      // a comment, so that older versions read the file too
#define CT_MS_MAX 60000
enum { CT_ST_NONE = -1, CT_ST_LOW, CT_ST_MID, CT_ST_HIGH, CT_ST_NINJA, CT_ST_N };  // names for the file only, not the game's numbers
static const char* const k_ct_stance[CT_ST_N] = {"low", "mid", "high", "ninja"};

typedef struct {
    CtPress press;        // press.t: only while recording
    int wait;             // ms from the press before it to this press
    int delay;            // ms from the press to the move
    int hold;             // ms the button stayed down, 0 = not known
    uint32_t act, skill;  // the move: action id, and its skill id (0 = none)
    uint16_t also[CT_ALSO]; int nalso;  // the other actions of the same move
    int stance, weapon;   // CT_ST_*, index into k_ao_weapons
    char name[AO_NAME];
} CtStep;
typedef struct { char title[CT_TITLE], by[CT_BY]; int got, weapon, n; CtStep s[CT_STEPS]; } CtTrial;  // by = who made it, "" = not known; got = it came as a code (ct_code_calc.h), so it is not the player's own

static inline int CtWeapon(const char* name) { for (int i = 0; i < AO_WEAPONS_N; ++i) if (!strcmp(k_ao_weapons[i].name, name)) return i; return -1; }
static inline int CtPlainText(const char* s) { for (; *s; ++s) if (*s < 0x20 || *s > 0x7E) return 0; return 1; }
static inline int CtClampMs(double ms) { return ms <= 0 ? 0 : ms >= CT_MS_MAX ? CT_MS_MAX : (int)(ms + 0.5); }

// ---- writing. Returns the length, 0 = it does not fit in cap.
static inline int CtWrite(const CtTrial* t, char* out, size_t cap) {
    size_t k = 0;
#define CT_PUT(...) do { const int w_ = snprintf(out + k, cap - k, __VA_ARGS__); if (w_ < 0 || (size_t)w_ >= cap - k) return 0; k += (size_t)w_; } while (0)
    CT_PUT("; Combo trial for Nioh 3 (Combo Trials mod). Times are milliseconds of game time.\nformat = %d\ntitle = %s\nweapon = %s\n", CT_FORMAT, t->title, AoWeaponName(t->weapon));
    if (t->got || t->by[0]) CT_PUT(CT_BY_LINE " %s\n", t->by);
    for (int i = 0; i < t->n; ++i) {
        const CtStep* s = &t->s[i];
        CT_PUT("\n[step]\nname = %s\n", s->name);
        if (s->press.word) CT_PUT("button = %s\n", k_ct_word[s->press.word]);
        if (s->press.nin) { CT_PUT("input ="); for (int a = 0; a < s->press.nin; ++a) CT_PUT(" %d", s->press.in[a]); CT_PUT("\n"); } else CT_PUT("input = none\n");
        if (s->press.nheld) { CT_PUT("with ="); for (int a = 0; a < s->press.nheld; ++a) CT_PUT(" %d", s->press.held[a]); CT_PUT("\n"); }
        if (s->press.dir) CT_PUT("stick = %s\n", k_ct_dir[s->press.dir]);
        CT_PUT("wait = %d\ndelay = %d\n", s->wait, s->delay);
        if (s->hold) CT_PUT("hold = %d\n", s->hold);
        if (s->stance != CT_ST_NONE) CT_PUT("stance = %s\n", k_ct_stance[s->stance]);
        if (s->weapon != t->weapon) CT_PUT("weapon = %s\n", AoWeaponName(s->weapon));
        CT_PUT("move = 0x%04X\n", s->act);
        if (s->skill) CT_PUT("skill = 0x%04X\n", s->skill);
        if (s->nalso) { CT_PUT("also ="); for (int a = 0; a < s->nalso; ++a) CT_PUT(" 0x%04X", s->also[a]); CT_PUT("\n"); }
    }
#undef CT_PUT
    return (int)k;
}

// ---- reading
typedef struct { int line; char why[96]; } CtErr;
static inline int CtBad(CtErr* e, int line, const char* why) { e->line = line; snprintf(e->why, sizeof e->why, "%s", why); return 0; }
static inline int CtNum(const char* s, int hi, int* v) {  // digits only
    if (*s < '0' || *s > '9' || strlen(s) > 6) return 0;
    char* e; const long n = strtol(s, &e, 10);
    if (*e || n > hi) return 0;
    *v = (int)n; return 1;
}
static inline int CtHex(const char* s, const char** end, uint32_t* v) {  // 0x1 .. 0xFFFE
    uint32_t n = 0; int d = 0;
    if (s[0] != '0' || s[1] != 'x') return 0;
    for (s += 2; d < 5; ++s, ++d) {
        const char c = *s;
        if (c >= '0' && c <= '9') n = n * 16 + (uint32_t)(c - '0');
        else if (c >= 'A' && c <= 'F') n = n * 16 + (uint32_t)(c - 'A' + 10);
        else if (c >= 'a' && c <= 'f') n = n * 16 + (uint32_t)(c - 'a' + 10);
        else break;
    }
    if (d < 1 || d > 4 || !n || n >= 0xFFFF) return 0;
    *end = s; *v = n; return 1;
}
static inline int CtIds(const char* s, uint8_t* v, int* n) {  // "1 11": 1 to CT_IDS numbers, each once
    for (*n = 0;;) {
        int d = 0, x = 0;
        for (; *s >= '0' && *s <= '9' && d < 4; ++s, ++d) x = x * 10 + *s - '0';
        if (!d || d > 3 || x > 255 || *n >= CT_IDS || CtHasId(v, *n, x)) return 0;
        v[(*n)++] = (uint8_t)x;
        if (!*s) return 1;
        if (*s++ != ' ') return 0;
    }
}
enum { CTK_FORMAT, CTK_TITLE, CTK_WEAPON, CTK_BUTTON, CTK_INPUT, CTK_WITH, CTK_STICK, CTK_NAME, CTK_WAIT, CTK_DELAY, CTK_HOLD, CTK_STANCE, CTK_MOVE, CTK_SKILL, CTK_ALSO, CTK_N };
static const char* const k_ct_key[CTK_N] = {"format", "title", "weapon", "button", "input", "with", "stick", "name", "wait", "delay", "hold", "stance", "move", "skill", "also"};
#define CT_HEAD_KEYS ((1u << CTK_FORMAT) | (1u << CTK_TITLE) | (1u << CTK_WEAPON))
#define CT_STEP_KEYS (((1u << CTK_N) - 1u) & ~((1u << CTK_FORMAT) | (1u << CTK_TITLE)))
#define CT_STEP_MUST ((1u << CTK_INPUT) | (1u << CTK_NAME) | (1u << CTK_WAIT) | (1u << CTK_DELAY) | (1u << CTK_MOVE))

static inline int CtValue(CtTrial* t, CtStep* s, int key, const char* v, int line, CtErr* e) {
    const char* p; uint32_t h; int n;
    switch (key) {
    case CTK_FORMAT: return CtNum(v, 9999, &n) && n == CT_FORMAT ? 1 : CtBad(e, line, "made for another version of the mod (format)");
    case CTK_TITLE: if (strlen(v) >= CT_TITLE) return CtBad(e, line, "the title is too long"); strcpy(t->title, v); return 1;
    case CTK_WEAPON: n = CtWeapon(v); if (n < 0) return CtBad(e, line, "no such weapon"); if (s) s->weapon = n; else t->weapon = n; return 1;
    case CTK_BUTTON: for (n = 1; n < CTW_N; ++n) if (!strcmp(k_ct_word[n], v)) { s->press.word = n; return 1; } return CtBad(e, line, "no such button");
    case CTK_INPUT: if (!strcmp(v, "none")) return 1; return CtIds(v, s->press.in, &s->press.nin) ? 1 : CtBad(e, line, "input is no list of up to 8 numbers from 0 to 255");
    case CTK_WITH: return CtIds(v, s->press.held, &s->press.nheld) ? 1 : CtBad(e, line, "with is no list of up to 8 numbers from 0 to 255");
    case CTK_STICK: for (n = 1; n < CT_DIR_N; ++n) if (!strcmp(k_ct_dir[n], v)) { s->press.dir = n; return 1; } return CtBad(e, line, "stick is forward, back, left or right");
    case CTK_NAME: if (strlen(v) >= AO_NAME) return CtBad(e, line, "the move's name is too long"); strcpy(s->name, v); return 1;
    case CTK_WAIT: return CtNum(v, CT_MS_MAX, &s->wait) ? 1 : CtBad(e, line, "wait is no time from 0 to 60000");
    case CTK_DELAY: return CtNum(v, CT_MS_MAX, &s->delay) ? 1 : CtBad(e, line, "delay is no time from 0 to 60000");
    case CTK_HOLD: return CtNum(v, CT_MS_MAX, &s->hold) ? 1 : CtBad(e, line, "hold is no time from 0 to 60000");
    case CTK_STANCE: for (n = 0; n < CT_ST_N; ++n) if (!strcmp(k_ct_stance[n], v)) { s->stance = n; return 1; } return CtBad(e, line, "no such stance");
    case CTK_MOVE: return CtHex(v, &p, &s->act) && !*p ? 1 : CtBad(e, line, "move is no id like 0x61CC");
    case CTK_SKILL: return CtHex(v, &p, &s->skill) && !*p ? 1 : CtBad(e, line, "skill is no id like 0x4A8E");
    case CTK_ALSO:
        for (p = v; *p;) {
            if (s->nalso >= CT_ALSO) return CtBad(e, line, "too many ids in also");
            if (!CtHex(p, &p, &h) || (*p && *p != ' ')) return CtBad(e, line, "also is no list of ids");
            s->also[s->nalso++] = (uint16_t)h;
            if (*p && !*++p) return CtBad(e, line, "also is no list of ids");
        }
        return 1;
    }
    return 0;
}
// A trial nobody could pass, recorded by an older version: the button is not the one of the move (a second button was pressed before the first one's move came), or
// nothing tells how it begins. Only light, heavy and the Ki Pulse are told apart: they are the game's inputs 0, 1 and 23.
static inline int CtOdd(const CtPress* p) {  // 1 = called light, but it is heavy or the Ki Pulse; or the other way round
    if (p->word != CTW_LIGHT && p->word != CTW_HEAVY) return 0;
    const int own = p->word == CTW_HEAVY;
    return !CtHasId(p->in, p->nin, own) && (CtHasId(p->in, p->nin, !own) || CtHasId(p->in, p->nin, 23));
}
static inline int CtStepsOk(const CtTrial* t, CtErr* e) {
    char m[64];
    if (t->n && !t->s[0].press.nin) return CtBad(e, 0, "step 1 has no button. Record it again");
    for (int i = 0; i < t->n; ++i) if (CtOdd(&t->s[i].press)) { snprintf(m, sizeof m, "step %d has the wrong button. Record it again", i + 1); return CtBad(e, 0, m); }
    return 1;
}
static inline int CtStepDone(const CtStep* s, uint32_t seen, int line, CtErr* e) {
    return !s || (seen & CT_STEP_MUST) == CT_STEP_MUST ? 1 : CtBad(e, line, "a step needs name, input, wait, delay and move");
}
// text need not end with 0. 1 = *t is the trial, 0 = refused: e says where and why, *t is not to be used.
static inline int CtParse(const char* text, size_t len, CtTrial* t, CtErr* e) {
    CtStep* s = 0;
    uint32_t seen = 0, head = 0;
    int line = 0;
    memset(t, 0, sizeof *t);
    t->weapon = -1;
    if (len > CT_FILE_MAX) return CtBad(e, 0, "the file is too big for a trial");
    if (len >= 3 && !memcmp(text, "\xEF\xBB\xBF", 3)) { text += 3; len -= 3; }  // Notepad
    while (len) {
        char l[CT_LINE_MAX + 1];
        const char* nl = (const char*)memchr(text, '\n', len);
        size_t n = nl ? (size_t)(nl - text) : len;
        const char* at = text;
        ++line;
        text += nl ? n + 1 : n; len -= nl ? n + 1 : n;
        if (n && at[n - 1] == '\r') --n;
        if (n > CT_LINE_MAX) return CtBad(e, line, "the line is too long");
        memcpy(l, at, n); l[n] = 0;
        if (strlen(l) != n) return CtBad(e, line, "not a text file");
        for (char* c = l; *c; ++c) if (*c == '\t') *c = ' ';
        while (n && l[n - 1] == ' ') l[--n] = 0;
        char* k = l; while (*k == ' ') ++k;
        if (!s && !strncmp(k, CT_BY_LINE, sizeof CT_BY_LINE - 1)) {  // too long or odd: only a comment
            const char* v = k + sizeof CT_BY_LINE - 1; while (*v == ' ') ++v;
            t->got = 1;
            if (strlen(v) < CT_BY && CtPlainText(v)) strcpy(t->by, v);
        }
        if (!*k || *k == ';' || *k == '#') continue;
        if (!CtPlainText(k)) return CtBad(e, line, "only plain letters, digits and signs are allowed");
        if (!strcmp(k, "[step]")) {
            if (!s) head = seen;
            if (!CtStepDone(s, seen, line, e)) return 0;
            if (t->n >= CT_STEPS) return CtBad(e, line, "too many steps");
            s = &t->s[t->n++]; seen = 0;
            s->stance = CT_ST_NONE; s->weapon = -1; 
            continue;
        }
        char* q = strchr(k, '=');
        if (!q) return CtBad(e, line, "not a line of a trial");
        char* v = q + 1; while (*v == ' ') ++v;
        while (q > k && q[-1] == ' ') --q;
        *q = 0;
        int key = 0;
        while (key < CTK_N && strcmp(k_ct_key[key], k)) ++key;
        if (key == CTK_N || !((s ? CT_STEP_KEYS : CT_HEAD_KEYS) >> key & 1)) return CtBad(e, line, "not a setting of a trial here");
        if (seen >> key & 1) return CtBad(e, line, "said twice");
        if (!*v) return CtBad(e, line, "nothing after the =");
        seen |= 1u << key;
        if (!CtValue(t, s, key, v, line, e)) return 0;
    }
    if (!s) head = seen;
    if (!CtStepDone(s, seen, line, e)) return 0;
    if (head != CT_HEAD_KEYS) return CtBad(e, 0, "a trial needs format, title and weapon at the top");
    if (!t->n) return CtBad(e, 0, "there is no step in it");
    for (int i = 0; i < t->n; ++i) if (t->s[i].weapon < 0) t->s[i].weapon = t->weapon;
    return CtStepsOk(t, e);
}
