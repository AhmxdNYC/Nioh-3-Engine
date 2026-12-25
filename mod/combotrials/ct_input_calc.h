// ct_input_calc.h - the inputs of a trial (pure; tests/ct_calc_test.cpp). Two layers:
//  - what the GAME got: its own input numbers (0..255, the same for controller and keyboard, after the player's key settings). A trial keeps these.
//  - what the HAND did: one code per button: 0..15 = the bit in XInput's buttons (the two triggers use bits 10 and 11, which XInput leaves free),
//    0x100 | key code = a key or mouse button. Only for the picture: which button makes which input is learned from the player's own presses (CtMap),
//    so a trial shows the buttons of whoever plays it, on any key setting.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CT_KEY 0x100u
#define CT_NONE 0xFFFFu
enum { CTB_UP = 0, CTB_DOWN = 1, CTB_LEFT = 2, CTB_RIGHT = 3, CTB_L3 = 6, CTB_R3 = 7, CTB_LB = 8, CTB_RB = 9, CTB_LT = 10, CTB_RT = 11, CTB_A = 12, CTB_B = 13, CTB_X = 14, CTB_Y = 15 };
#define CT_PAD_USED 0xFFCFu       // all but Start (4) and Back (5): they open menus
#define CT_TRIGGER 100            // a trigger pressed this far counts, as in the input display
#define CT_CHORD_MS 120.0         // buttons pressed this close together are one press
#define CT_LEARN_MS 60.0          // the game has the press at most this long after the hand did it
#define CT_HELD 3                 // at most this many buttons with the pressed one
#define CT_IDS 8                  // inputs per press (one button often is several: light attack, pick up, confirm)

typedef struct { uint16_t code, held[CT_HELD]; int n; } CtBtn;  // buttons to draw; code CT_NONE = not known
typedef struct { uint16_t pad; uint32_t key[8]; double padT[16], keyT[256]; } CtIn;  // the hand: down now, and since when

static inline uint16_t CtPadMask(uint16_t buttons, int lt, int rt) {
    return (uint16_t)(((buttons & ~0x0C00u) | (lt >= CT_TRIGGER ? 1u << CTB_LT : 0) | (rt >= CT_TRIGGER ? 1u << CTB_RT : 0)) & CT_PAD_USED);
}
// ---- button names (the caps on the strip, the ini's list of learned buttons, the log)
struct CtName { uint16_t code; const char* name; };
static const CtName k_ct_names[] = {
    {CTB_LB, "LB"}, {CTB_RB, "RB"}, {CTB_LT, "LT"}, {CTB_RT, "RT"}, {CTB_L3, "L3"}, {CTB_R3, "R3"}, {CTB_UP, "Up"}, {CTB_DOWN, "Down"}, {CTB_LEFT, "Left"},
    {CTB_RIGHT, "Right"}, {CTB_A, "A"}, {CTB_B, "B"}, {CTB_X, "X"}, {CTB_Y, "Y"},
    {CT_KEY | 1, "Mouse1"}, {CT_KEY | 2, "Mouse2"}, {CT_KEY | 4, "Mouse3"}, {CT_KEY | 5, "Mouse4"}, {CT_KEY | 6, "Mouse5"},
    {CT_KEY | 0xA0, "Key-LShift"}, {CT_KEY | 0xA1, "Key-RShift"}, {CT_KEY | 0xA2, "Key-LCtrl"}, {CT_KEY | 0xA3, "Key-RCtrl"}, {CT_KEY | 0xA4, "Key-LAlt"}, {CT_KEY | 0xA5, "Key-RAlt"},
    {CT_KEY | 0x20, "Key-Space"}, {CT_KEY | 0x09, "Key-Tab"}, {CT_KEY | 0x14, "Key-Caps"},
    {CT_KEY | 0xBA, "Key-Semicolon"}, {CT_KEY | 0xBB, "Key-Equals"}, {CT_KEY | 0xBC, "Key-Comma"}, {CT_KEY | 0xBD, "Key-Minus"}, {CT_KEY | 0xBE, "Key-Period"},
    {CT_KEY | 0xBF, "Key-Slash"}, {CT_KEY | 0xC0, "Key-Grave"}, {CT_KEY | 0xDB, "Key-LBracket"}, {CT_KEY | 0xDC, "Key-Backslash"}, {CT_KEY | 0xDD, "Key-RBracket"}, {CT_KEY | 0xDE, "Key-Quote"}};
#define CT_NAMES_N ((int)(sizeof k_ct_names / sizeof *k_ct_names))
static inline const char* CtTableName(uint16_t code) { for (int i = 0; i < CT_NAMES_N; ++i) if (k_ct_names[i].code == code) return k_ct_names[i].name; return 0; }
static inline int CtPlainKey(int vk) { return (vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z'); }
static inline int CtNumKey(int vk) { return vk >= 0x60 && vk <= 0x69; }
// "LB", "Mouse1", "Key-R", "Key-Num4". Returns the characters written; 0 = no such button.
static inline int CtButtonName(uint16_t code, char* out, size_t n) {
    const char* t = CtTableName(code);
    const int vk = code & 0xFF;
    if (t) return snprintf(out, n, "%s", t);
    if ((code & ~0xFFu) == CT_KEY && CtPlainKey(vk)) return snprintf(out, n, "Key-%c", vk);
    if ((code & ~0xFFu) == CT_KEY && CtNumKey(vk)) return snprintf(out, n, "Key-Num%d", vk - 0x60);
    if (n) *out = 0;
    return 0;
}
// A key this mod looks at. Walking (W A S D, arrows), Escape, Enter and the function keys are no part of a combo.
static inline int CtKeyUsed(int vk) {
    char t[24];
    return vk != 'W' && vk != 'A' && vk != 'S' && vk != 'D' && CtButtonName((uint16_t)(CT_KEY | vk), t, sizeof t) > 0;
}
static inline int CtCodeOk(int code) { char t[24]; return code >= 0 && (code < 16 ? (CT_PAD_USED >> code & 1) != 0 : (code & ~0xFF) == (int)CT_KEY) && CtButtonName((uint16_t)code, t, sizeof t) > 0; }
static inline int CtIsModifier(uint16_t c) {  // counts as "held with it" however long it is down; any other button only when pressed together
    return (c >= CTB_LB && c <= CTB_RT) || c == (CT_KEY | 2) || (c >= (CT_KEY | 0xA0) && c <= (CT_KEY | 0xA5));
}
// One frame of the hand. Returns how many buttons went down; *code = the last of them.
static inline int CtInStep(CtIn* in, uint16_t pad, const uint32_t key[8], double now, uint16_t* code) {
    int nn = 0;
    const uint16_t np = (uint16_t)(pad & ~in->pad);
    for (int b = 0; b < 16; ++b) if (np >> b & 1) { in->padT[b] = now; *code = (uint16_t)b; ++nn; }
    for (int w = 0; w < 8; ++w)
        for (uint32_t m = key[w] & ~in->key[w]; m; m &= m - 1) { const int vk = w * 32 + __builtin_ctz(m); in->keyT[vk] = now; *code = (uint16_t)(CT_KEY | vk); ++nn; }
    in->pad = pad;
    memcpy(in->key, key, sizeof in->key);
    return nn;
}

// ---- which button makes which input: learned, because nobody but the player knows the key settings
typedef struct { uint16_t code[256]; uint8_t votes[256]; } CtMap;  // [input number]; votes 0 = nothing known
static inline int CtLearn(CtMap* m, int id, uint16_t code) {  // 1 = something new is known
    if (m->votes[id] && m->code[id] == code) { if (m->votes[id] < 9) ++m->votes[id]; return 0; }
    if (m->votes[id] > 1) { --m->votes[id]; return 0; }
    m->code[id] = code; m->votes[id] = 1;
    return 1;
}
// "1:14 9:14": the ini's line. Only what was seen twice; returns the length.
static inline int CtMapWrite(const CtMap* m, char* out, size_t n) {
    size_t k = 0;
    *out = 0;
    for (int i = 0; i < 256; ++i) {
        if (m->votes[i] < 2) continue;
        const int w = snprintf(out + k, n - k, "%s%d:%d", k ? " " : "", i, m->code[i]);
        if (w < 0 || (size_t)w >= n - k) { out[k] = 0; break; }
        k += (size_t)w;
    }
    return (int)k;
}
static inline void CtMapRead(CtMap* m, const char* s) {  // anything odd in it is skipped
    memset(m, 0, sizeof *m);
    while (*s) {
        char* e; const long id = strtol(s, &e, 10);
        if (e == s) { ++s; continue; }
        s = e;
        if (*s != ':') continue;
        const long c = strtol(s + 1, &e, 10);
        if (e == s + 1) { ++s; continue; }
        s = e;
        if (id >= 0 && id < 256 && c >= 0 && c < 0x200 && CtCodeOk((int)c)) { m->code[id] = (uint16_t)c; m->votes[id] = 3; }
    }
}

// ---- a press, as the game got it
enum { CT_DIR_NONE, CT_DIR_FWD, CT_DIR_BACK, CT_DIR_LEFT, CT_DIR_RIGHT, CT_DIR_N };  // the stick, as seen from the character or its target; NONE = not pushed or not known
static const char* const k_ct_dir[CT_DIR_N] = {"none", "forward", "back", "left", "right"};
enum { CTW_NONE, CTW_LIGHT, CTW_HEAVY, CTW_DODGE, CTW_PULSE, CTW_STANCE, CTW_BLOCK, CTW_STYLE, CTW_JUMP, CTW_N };
static const char* const k_ct_word[CTW_N] = {"", "light", "heavy", "dodge", "ki-pulse", "stance", "block", "style", "jump"};
static const char* const k_ct_cap[CTW_N] = {"?", "Light", "Heavy", "Dodge", "Ki Pulse", "Stance", "Block", "Style", "Jump"};  // while the player's button is not known
typedef struct { uint8_t in[CT_IDS], held[CT_IDS]; int nin, nheld, dir, word; double t; } CtPress;  // in = went down, held = was down with it; nin 0 = the move came without a press

// What an input is called when no move of the recording said it (a martial art's name says nothing about its button). 0 and 23 were seen in the game (Mid Quick 1;
// Ki Pulse, Perfect Ki Pulse); 1 is the other attack button, the one that starts the martial arts.
static inline int CtPressWord(const CtPress* p) {
    for (int i = 0; i < p->nin && !p->word; ++i) if (p->in[i] == 0 || p->in[i] == 1 || p->in[i] == 23) return p->in[i] == 0 ? CTW_LIGHT : p->in[i] == 1 ? CTW_HEAVY : CTW_PULSE;
    return p->word;
}
typedef struct { uint64_t cur[4]; double t[256]; } CtAct;  // the game's inputs: down now, and since when
static inline int CtBit(const uint64_t w[4], int id) { return (int)(w[id >> 6] >> (id & 63) & 1); }
// The inputs that make moves. It is the game's own list: when a character cannot act, the game looks for the last press of one of these and keeps it
// (the player input's update, the numbers stand in its code). The others are walking, the camera, menus.
static inline int CtActs(int id) {
    static const uint8_t k[] = {0x00, 0x01, 0x02, 0x04, 0x05, 0x06, 0x08, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x14, 0x1C, 0x1D, 0x35, 0x36, 0x3E, 0x3F, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9A, 0x9B,
                                0xA4, 0xA5, 0xA6, 0xA8, 0xAA, 0xAB, 0xAC, 0xAD, 0xB5, 0xB7, 0xD1, 0xD2};
    for (unsigned i = 0; i < sizeof k; ++i) if (k[i] == id) return 1;
    return 0;
}
static inline int CtHasId(const uint8_t* v, int n, int id) { for (int i = 0; i < n; ++i) if (v[i] == id) return 1; return 0; }
static inline int CtShare(const CtPress* a, const CtPress* b) { for (int i = 0; i < a->nin; ++i) if (CtHasId(b->in, b->nin, a->in[i])) return 1; return 0; }  // the same button, as far as the game cares
static inline int CtWalks(int id) { return (id >= 0x1F && id <= 0x2C) || id == 0x6A || id == 0x6B; }  // the stick's directions
// One frame. usedT = when the last press that made a move happened: what went down before it is spent. hand = a button really went down just now: then an input
// that is not on the list counts too (guarding). 1 = *p is a new press.
static inline int CtActStep(CtAct* a, const uint64_t held[4], const uint64_t pressed[4], double now, double usedT, int hand, const CtMap* map, CtPress* p) {
    uint64_t neu[4];
    memset(p, 0, sizeof *p);
    p->t = now;
    for (int w = 0; w < 4; ++w) { const uint64_t c = held[w] | pressed[w]; neu[w] = c & ~a->cur[w]; a->cur[w] = c; }
    for (int id = 0; id < 256; ++id) {
        if (!CtBit(a->cur, id)) continue;
        if (CtBit(neu, id)) { a->t[id] = now; if (CtActs(id) && p->nin < CT_IDS) p->in[p->nin++] = (uint8_t)id; }
    }
    // All of them: one button often makes several, another one only some (seen in the game: RB makes 3 and 23, Left Shift only 23, both are the Ki Pulse).
    if (hand && !p->nin) for (int id = 0; id < 256 && p->nin < CT_IDS; ++id) if (CtBit(neu, id) && !CtWalks(id)) p->in[p->nin++] = (uint8_t)id;
    if (!p->nin) return 0;
    for (int id = 0; id < 256 && p->nheld < CT_IDS; ++id) {
        if (!CtBit(a->cur, id) || CtBit(neu, id) || CtWalks(id)) continue;
        const int mod = map && map->votes[id] && CtIsModifier(map->code[id]);
        if (mod || (CtActs(id) && now - a->t[id] <= CT_CHORD_MS && a->t[id] > usedT)) p->held[p->nheld++] = (uint8_t)id;
    }
    return 1;
}
// The button that stands for most of v; ties = the lowest input.
static inline uint16_t CtBest(const CtMap* m, const uint8_t* v, int n, uint32_t done) {
    int best = 0; uint16_t code = CT_NONE;
    for (int i = 0; i < n; ++i) {
        if (done >> i & 1 || !m->votes[v[i]]) continue;
        int k = 0;
        for (int j = 0; j < n; ++j) k += !(done >> j & 1) && m->votes[v[j]] && m->code[v[j]] == m->code[v[i]];
        if (k > best) { best = k; code = m->code[v[i]]; }
    }
    return code;
}
static inline CtBtn CtShow(const CtMap* m, const CtPress* p) {  // the player's own buttons for a press
    CtBtn b; memset(&b, 0, sizeof b);
    b.code = CtBest(m, p->in, p->nin, 0);
    if (b.code == CT_NONE) return b;
    for (uint32_t done = 0; b.n < CT_HELD;) {
        const uint16_t c = CtBest(m, p->held, p->nheld, done);
        if (c == CT_NONE) break;
        for (int i = 0; i < p->nheld; ++i) if (m->votes[p->held[i]] && m->code[p->held[i]] == c) done |= 1u << i;
        if (c != b.code) b.held[b.n++] = c;
    }
    return b;
}

// ---- the stick, seen from the character. The game compares the stick's direction in the world with where the character (or its target) is, in quarters.
#define CT_PI 3.14159265358979
static inline double CtWrap(double a) { while (a > CT_PI) a -= 2 * CT_PI; while (a < -CT_PI) a += 2 * CT_PI; return a; }
// stick / front: the game's angles (its "not pushed" is a full turn). turn: +1 = its angles grow clockwise, -1 = the other way, 0 = not known.
static inline int CtDirOf(double stick, double front, int turn) {
    if (!(stick >= -6.2 && stick <= 6.2) || !(front > -100 && front < 100)) return CT_DIR_NONE;
    const double a = CtWrap(stick - front);
    if (a > -CT_PI / 4 && a < CT_PI / 4) return CT_DIR_FWD;
    if (a > CT_PI * 3 / 4 || a < -CT_PI * 3 / 4) return CT_DIR_BACK;
    return !turn ? CT_DIR_NONE : (a > 0) == (turn > 0) ? CT_DIR_RIGHT : CT_DIR_LEFT;
}
// Which way the game's angles grow is not written anywhere: the hand turns the stick, the game's angle follows (hand: clockwise from up).
typedef struct { int have, votes[2]; double hand, game; } CtTurn;
static inline int CtTurnStep(CtTurn* t, int pushed, double hand, double game) {  // the answer so far: +1, -1, 0
    if (!pushed || !(game >= -6.2 && game <= 6.2)) t->have = 0;
    else {
        const double dh = CtWrap(hand - t->hand), dg = CtWrap(game - t->game), size = dh < 0 ? -dh : dh;
        if (t->have && size < 0.17) return t->votes[0] >= 6 && t->votes[0] > 4 * t->votes[1] ? 1 : t->votes[1] >= 6 && t->votes[1] > 4 * t->votes[0] ? -1 : 0;  // wait for a real turn
        if (t->have && size < 2.9) { if (dg - dh < .25 && dg - dh > -.25) ++t->votes[0]; else if (dg + dh < .25 && dg + dh > -.25) ++t->votes[1]; }
        t->have = 1; t->hand = hand; t->game = game;
    }
    return t->votes[0] >= 6 && t->votes[0] > 4 * t->votes[1] ? 1 : t->votes[1] >= 6 && t->votes[1] > 4 * t->votes[0] ? -1 : 0;
}
