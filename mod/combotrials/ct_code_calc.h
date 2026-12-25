// ct_code_calc.h - a trial as a code to copy and paste (pure; tests/ct_code_test.cpp): N3CT1-<two characters: how long><the rest>, letters and digits only, because chat
// programs change or swallow other signs. Inside: a checksum, then the trial, packed by a predictor that has read k_cc_prime first (so short trials get short codes too).
// The recorded ghost is not in it: megabytes. A pasted code is untrusted: every length has a limit before anything is written, and what comes out is written as a trial
// file and read back by the strict reader (ct_trial_calc.h), so a code can hold nothing a file could not. Nothing in it names a path, an account or a character.
// CODES ARE OUT THERE: a change to k_cc_prime, to CcWalk or to the predictor makes every old code unreadable. Then CC_VERSION goes up, and version 1 must still be read.
#pragma once
#include "ct_trial_calc.h"
#define CC_VERSION 1
#define CC_BODY 3843                       // characters after the length: 62 * 62 - 1
#define CC_TEXT (CC_BODY + 16)             // a whole code with its end
#define CC_DATA 2800                       // bytes of a packed trial
#define CC_PASTE 16384                     // so much of the clipboard is looked at
#define CC_DISCORD 2000                    // one message there
#define CC_IN 4                            // guesses mixed per bit
#define CC_SLOTS (1 << 16)
enum { CC_OK, CC_NOCODE, CC_CUT, CC_BROKEN, CC_NEWER, CC_WEAPON };
static inline const char* CcWhy(int r) {
    static const char* const s[] = {"", "There is no trial code on the clipboard. Copy one first.", "This code is cut off. Copy all of it, from N3CT to the end.",
        "This code is damaged. Copy it again, all of it.", "This code is from a newer Combo Trials. Update your mods.", "This trial has a weapon your version does not know. Update your mods."};
    return s[r];
}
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

typedef struct {
    int mode;                              // 0 = pack, 1 = unpack, 2 = only read along
    uint32_t lo, hi, x;                    // the coder's range, and what was read
    uint8_t* b; int n, cap, bad;           // the bytes; bad = no room or not allowed
    uint16_t p[CC_IN][CC_SLOTS]; uint8_t seen[CC_IN][CC_SLOTS];
    int32_t w[2][CC_IN];
    int16_t stretch[4096];
    uint32_t ctx[CC_IN]; int set;          // of the value coming now
} CcX;
typedef struct { CcX x; uint8_t data[CC_DATA + 8]; CtTrial t; char text[CT_FILE_MAX + 1]; } CcWork;  // big: static, and for one thread

static inline int CcSquash(int d) {        // whole numbers only: the same on every machine
    static const int t[33] = {1, 2, 3, 6, 10, 16, 27, 45, 73, 120, 194, 310, 488, 747, 1101, 1546, 2047, 2549, 2994, 3348, 3607, 3785, 3901, 3975, 4022, 4050, 4068, 4079, 4085, 4089, 4092, 4093, 4094};
    if (d > 2047) return 4095;
    if (d < -2047) return 1;
    const int f = d & 127, i = (d >> 7) + 16;
    return (t[i] * (128 - f) + t[i + 1] * f + 64) >> 7;
}
static inline void CcInit(CcX* x) {
    memset(x, 0, sizeof *x);
    x->hi = 0xFFFFFFFFu;
    for (int i = 0; i < CC_IN; ++i) { for (int k = 0; k < CC_SLOTS; ++k) x->p[i][k] = 32768; x->w[0][i] = x->w[1][i] = 24000; }
    for (int d = -2047, at = 0; d <= 2047; ++d) for (const int v = CcSquash(d); at <= v; ++at) x->stretch[at] = (int16_t)d;
    for (int i = 4095; i > 0 && !x->stretch[i]; --i) x->stretch[i] = 2047;
}
static inline int CcBit(CcX* x, int bit, uint32_t node) {
    int in[CC_IN]; uint32_t at[CC_IN]; int64_t sum = 0;
    int32_t* w = x->w[x->set];
    for (int i = 0; i < CC_IN; ++i) {
        uint32_t h = (x->ctx[i] + node * 0x9E3779B1u) * 0x2545F491u;
        at[i] = (h ^ h >> 15) & (CC_SLOTS - 1);
        in[i] = x->stretch[x->p[i][at[i]] >> 4];
        sum += (int64_t)in[i] * w[i];
    }
    int d = (int)(sum / 65536);
    d = d > 2047 ? 2047 : d < -2047 ? -2047 : d;
    const int pr = CcSquash(d);
    if (x->mode != 2) {
        const uint32_t mid = x->lo + (uint32_t)(((uint64_t)(x->hi - x->lo) * (uint32_t)pr) >> 12);
        if (x->mode == 1) bit = x->x <= mid;
        if (bit) x->hi = mid; else x->lo = mid + 1;
        while (!((x->lo ^ x->hi) >> 24)) {
            if (x->mode == 1) x->x = x->x << 8 | (x->n < x->cap ? x->b[x->n] : 0);
            else if (x->n < x->cap) x->b[x->n] = (uint8_t)(x->hi >> 24);
            else x->bad = 1;
            if (x->n < x->cap) ++x->n;
            x->lo <<= 8; x->hi = x->hi << 8 | 255;
        }
    }
    const int err = ((bit << 12) - pr) * 6;
    for (int i = 0; i < CC_IN; ++i) {
        static const int rate[8] = {43690, 26214, 18724, 14563, 11915, 10082, 8738, 6553};
        uint8_t* n = &x->seen[i][at[i]]; uint16_t* p = &x->p[i][at[i]];
        w[i] += (in[i] * err + 0x2000) / 0x4000;
        *p = (uint16_t)(*p + (int)((int64_t)((bit ? 65535 : 0) - *p) * rate[*n] / 65536));
        if (*n < 7) ++*n;
    }
    return bit;
}
static inline uint32_t CcMix(uint32_t a, uint32_t b) { a = (a ^ b) * 0x9E3779B1u; return a ^ a >> 13; }
static inline void CcCtx(CcX* x, int set, uint32_t field, uint32_t a, uint32_t b, uint32_t c) {
    x->set = set; x->ctx[0] = CcMix(field, 1); x->ctx[1] = CcMix(CcMix(field, 2), a); x->ctx[2] = CcMix(CcMix(field, 3), b); x->ctx[3] = CcMix(CcMix(field, 4), c);
}
static inline int CcSym(CcX* x, int v, int bits) {  // the contexts are set
    uint32_t node = 1;
    for (int i = bits - 1; i >= 0; --i) node = node * 2 + (uint32_t)CcBit(x, v >> i & 1, node);
    return (int)(node - (1u << bits));
}
enum { CCF_TEXT, CCF_FLAG, CCF_STEPS, CCF_SAME, CCF_PRESS, CCF_COUNT, CCF_IN, CCF_MS, CCF_ID = 16 };
static inline int CcNum(CcX* x, uint32_t field, int v, int bits, uint32_t a, uint32_t b) { CcCtx(x, 1, field, a, b, CcMix(a, b)); return CcSym(x, v, bits); }
static inline uint32_t CcWord(CcX* x, uint32_t field, uint32_t v, uint32_t near_, uint32_t name) {  // 16 bits
    const uint32_t h = (uint32_t)CcNum(x, field, (int)(v >> 8 & 255), 8, near_ >> 8, name), l = (uint32_t)CcNum(x, field + 32, (int)(v & 255), 8, h, CcMix(name, h));
    return h << 8 | l;
}
static inline uint32_t CcText(CcX* x, char* s, int cap) {  // returns a number for the text
    uint32_t h = 0, word = 0, all = 7;
    for (int i = 0;; ++i) {
        CcCtx(x, 0, CCF_TEXT, h & 0xFF, h & 0xFFFF, word);
        int c = x->mode == 1 ? 0 : (uint8_t)s[i];
        if (c > 0x7E) { x->bad = 1; return all; }
        c = CcSym(x, c, 7);
        if (x->mode == 1) s[i] = (char)c;
        if (!c) return all;
        if (i >= cap - 1 || c < 0x20 || c > 0x7E) { x->bad = 1; s[x->mode == 1 ? i : 0] = 0; return all; }
        h = h << 8 | (uint32_t)c; all = CcMix(all, (uint32_t)c); word = c == ' ' ? 0 : CcMix(word + 1, (uint32_t)c);
    }
}
static inline int CcSame(const CtStep* a, const CtStep* b) {  // all but the times
    const CtPress *p = &a->press, *q = &b->press;
    return a->act == b->act && a->skill == b->skill && a->nalso == b->nalso && !memcmp(a->also, b->also, sizeof *a->also * (size_t)a->nalso) && a->stance == b->stance && a->weapon == b->weapon &&
           !strcmp(a->name, b->name) && p->nin == q->nin && p->nheld == q->nheld && !memcmp(p->in, q->in, (size_t)p->nin) && !memcmp(p->held, q->held, (size_t)p->nheld) && p->dir == q->dir && p->word == q->word;
}
static inline int CcWeapon(CcX* x, int w, int* unknown) {
    char s[32];
    snprintf(s, sizeof s, "%s", x->mode ? "" : AoWeaponName(w));
    CcText(x, s, sizeof s);
    if (x->mode == 1 && !x->bad && (w = CtWeapon(s)) < 0) { *unknown = 1; w = 0; }
    return w;
}
static inline void CcIds(CcX* x, uint8_t* v, int* n, uint32_t name, uint32_t kind) {
    *n = CcNum(x, CCF_COUNT + 64 * kind, *n, 4, name, 0);
    if (*n > CT_IDS) { x->bad = 1; *n = 0; return; }
    for (int i = 0; i < *n; ++i) v[i] = (uint8_t)CcNum(x, CCF_IN + 64 * kind, v[i], 8, i ? v[i - 1] : 256, name);
}
// The one description of what is in a code, for both ways. Unpacking: t is all 0 before, and only for CtWrite + CtParse afterwards.
static inline void CcWalk(CcX* x, CtTrial* t, int* unknown) {
    const int un = x->mode == 1;
    int wait = 0, hold = 0, delay = 0;
    CcText(x, t->title, CT_TITLE);
    if (CcNum(x, CCF_FLAG, t->by[0] != 0, 1, 0, 0)) CcText(x, t->by, CT_BY);
    t->weapon = CcWeapon(x, t->weapon, unknown);
    t->n = CcNum(x, CCF_STEPS, t->n, 7, 0, 0);
    if (t->n > CT_STEPS) { x->bad = 1; t->n = 0; }
    for (int i = 0; i < t->n && !x->bad; ++i) {
        CtStep* s = &t->s[i];
        int back = 0;
        if (!un) for (int k = 1; k <= i && !back; ++k) if (CcSame(s, s - k)) back = k;
        if (i) back = CcNum(x, CCF_SAME, back, 6, 0, 0);
        if (back > i) { x->bad = 1; break; }
        if (back) { if (un) *s = *(s - back); }
        else {
            const CtStep* was = i ? s - 1 : 0;
            const uint32_t name = CcText(x, s->name, AO_NAME);
            const uint32_t w0 = was ? (uint32_t)was->weapon : 99, st = was ? (uint32_t)was->stance + 1 : 99;
            s->press.word = CcNum(x, CCF_PRESS, s->press.word, 4, name, 0);
            CcIds(x, s->press.in, &s->press.nin, CcMix((uint32_t)s->press.word, 5), 0);
            CcIds(x, s->press.held, &s->press.nheld, 0, 1);
            s->press.dir = CcNum(x, CCF_PRESS + 64, s->press.dir, 3, 0, 0);
            s->stance = CcNum(x, CCF_PRESS + 128, s->stance + 1, 3, st, name) - 1;
            const int own = CcNum(x, CCF_FLAG + 64, s->weapon != t->weapon, 1, w0, 0);
            if (own) s->weapon = CcWeapon(x, s->weapon, unknown); else s->weapon = t->weapon;
            s->act = CcWord(x, CCF_ID, s->act, was ? was->act : 0, name);
            const int sk = CcNum(x, CCF_FLAG + 128, s->skill != 0, 1, name, 0);
            s->skill = sk ? CcWord(x, CCF_ID + 1, s->skill, 0, name) : 0;
            s->nalso = CcNum(x, CCF_COUNT + 128, s->nalso, 4, 0, 0);
            if (s->nalso > CT_ALSO) { x->bad = 1; s->nalso = 0; }
            for (int k = 0; k < s->nalso; ++k) s->also[k] = (uint16_t)CcWord(x, CCF_ID, s->also[k], k ? s->also[k - 1] : s->act, 0);
            if (un && (s->press.word >= CTW_N || s->press.dir >= CT_DIR_N || s->stance >= CT_ST_N)) x->bad = 1;
        }
        s->wait = wait = (int)CcWord(x, CCF_MS, (uint32_t)s->wait, (uint32_t)wait, 0);
        s->delay = delay = (int)CcWord(x, CCF_MS + 1, (uint32_t)s->delay, (uint32_t)delay, 0);
        s->hold = hold = (int)CcWord(x, CCF_MS + 2, (uint32_t)s->hold, (uint32_t)hold, 0);
    }
}
static inline void CcBegin(CcX* x, int mode, uint8_t* b, int n) {
    CcInit(x);
    x->mode = 2;
    for (const char* s = k_cc_prime; *s; s += strlen(s) + 1) CcText(x, (char*)s, 64);
    x->mode = mode; x->b = b; x->cap = n;
    if (mode == 1) for (int i = 0; i < 4; ++i) { x->x = x->x << 8 | (x->n < n ? b[x->n] : 0); if (x->n < n) ++x->n; }
}
static inline uint32_t CcCrc(const uint8_t* b, int n) {
    uint32_t c = 0xFFFFFFFFu;
    for (int i = 0; i < n; ++i) { c ^= b[i]; for (int k = 0; k < 8; ++k) c = c >> 1 ^ (c & 1 ? 0xEDB88320u : 0); }
    return ~c;
}
// ---- letters and digits: 8 bytes are 11 characters, a shorter end has as many as it needs
static const char k_cc_abc[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
static const uint8_t k_cc_len[9] = {0, 2, 3, 5, 6, 7, 9, 10, 11};
static inline int CcDigit(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'Z' ? c - 'A' + 10 : c >= 'a' && c <= 'z' ? c - 'a' + 36 : -1; }
static inline int CcChars(int bytes) { return bytes / 8 * 11 + k_cc_len[bytes % 8]; }
static inline void CcLetters(const uint8_t* b, int n, char* out) {
    for (int k; n > 0; n -= k, b += k) {
        k = n < 8 ? n : 8;
        uint64_t v = 0;
        for (int i = 0; i < k; ++i) v = v << 8 | b[i];
        for (int i = k_cc_len[k] - 1; i >= 0; --i) { out[i] = k_cc_abc[v % 62]; v /= 62; }
        out += k_cc_len[k];
    }
    *out = 0;
}
static inline int CcBytes(const char* s, int n, uint8_t* out, int cap) {  // -1 = no code writes this
    int len = 0;
    while (n > 0) {
        const int c = n < 11 ? n : 11;
        int k = 1; while (k < 8 && k_cc_len[k] != c) ++k;
        if (k_cc_len[k] != c || len + k > cap) return -1;
        uint64_t v = 0;
        for (int i = 0; i < c; ++i) { const uint64_t d = (uint64_t)CcDigit(s[i]); if (v > (~0ull - d) / 62) return -1; v = v * 62 + d; }
        if (k < 8 && v >> (8 * k)) return -1;
        for (int i = k - 1; i >= 0; --i) { out[len + i] = (uint8_t)v; v >>= 8; }
        len += k; s += c; n -= c;
    }
    return len;
}
// ---- both ways
// Returns the length of the code, 0 = no code for this one (longer than CC_BODY).
static inline int CcWrite(CcWork* w, const CtTrial* t, char out[CC_TEXT]) {
    int unknown = 0;
    CcX* x = &w->x;
    w->t = *t;
    CcBegin(x, 0, w->data + 4, CC_DATA);
    CcWalk(x, &w->t, &unknown);
    for (int k = 0; k <= 4; ++k) {         // as few bytes as it takes to name a number in the range: what is not there reads as 0
        const uint32_t rest = k ? (uint32_t)((1ull << (32 - 8 * k)) - 1) : 0xFFFFFFFFu;
        const uint64_t v = ((uint64_t)x->lo + rest) & ~(uint64_t)rest;
        if (v > x->hi) continue;
        if (x->n + k > x->cap) return 0;
        for (int i = 0; i < k; ++i) x->b[x->n++] = (uint8_t)(v >> (24 - 8 * i));
        break;
    }
    if (x->bad) return 0;
    const uint32_t c = CcCrc(w->data + 4, x->n);
    for (int i = 0; i < 4; ++i) w->data[i] = (uint8_t)(c >> (8 * i));
    const int n = CcChars(x->n + 4);
    if (n > CC_BODY) return 0;
    const int k = snprintf(out, CC_TEXT, "N3CT%d-%c%c", CC_VERSION, k_cc_abc[n / 62], k_cc_abc[n % 62]);
    CcLetters(w->data, x->n + 4, out + k);
    return k + n;
}
static inline int CcSign(wchar_t c) { return c < 128 && CcDigit((int)c) >= 0 ? (int)c : 0; }
static inline const wchar_t* CcNext(const wchar_t* s) { while (*s && !CcSign(*s)) ++s; return s; }  // spaces, line breaks, code and quote marks ...
// The first code in a text of any kind. Returns CC_*; CC_OK: *t is a trial the strict reader has passed.
static inline int CcRead(CcWork* w, const wchar_t* text, CtTrial* t) {
    static const char head[] = "N3CT";
    char body[CC_BODY + 1];
    const wchar_t* s = text;
    for (;; ++s) {
        const wchar_t* q = s = CcNext(s);
        int k = 0;
        if (!*s) return CC_NOCODE;
        while (k < 4 && CcSign(*q) == head[k]) { ++k; q = CcNext(q + 1); }
        if (k == 4 && *q >= '0' && *q <= '9') { s = q; break; }
    }
    int ver = 0, n = 0;
    for (; *s >= '0' && *s <= '9'; ++s) if (ver < 100000) ver = ver * 10 + (int)(*s - '0');
    if (!*s) return CC_CUT;
    if (CcSign(*s)) return CC_BROKEN;      // there is a dash, or whatever a chat program made of it
    if (ver > CC_VERSION) return CC_NEWER;
    if (ver < 1) return CC_BROKEN;
    for (int i = 0; i < 2; ++i, ++s) { s = CcNext(s); if (!*s) return CC_CUT; n = n * 62 + CcDigit((int)*s); }
    for (int i = 0; i < n; ++i, ++s) { s = CcNext(s); if (!*s) return CC_CUT; body[i] = (char)*s; }
    const int len = CcBytes(body, n, w->data, (int)sizeof w->data);
    if (len < 5 || CcCrc(w->data + 4, len - 4) != ((uint32_t)w->data[0] | (uint32_t)w->data[1] << 8 | (uint32_t)w->data[2] << 16 | (uint32_t)w->data[3] << 24)) return CC_BROKEN;
    int unknown = 0;
    CtErr e = {};
    memset(&w->t, 0, sizeof w->t);
    CcBegin(&w->x, 1, w->data + 4, len - 4);
    CcWalk(&w->x, &w->t, &unknown);
    if (w->x.bad) return CC_BROKEN;
    if (unknown) return CC_WEAPON;
    w->t.got = 1;
    const int k = CtWrite(&w->t, w->text, sizeof w->text);
    return k && CtParse(w->text, (size_t)k, t, &e) ? CC_OK : CC_BROKEN;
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
