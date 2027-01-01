// codes_calc.h - the share codes' format (service "codes", shared/abi/codes_abi.h; codes_svc.h is the service). Pure. The Menu tool runs it; nobody else, but for the
// tests of the mods that have codes. Tests: tools/menu/tests/codes_test.cpp, and each kind's in its mod.
// N3<kind><version>-<two characters: how long><the rest>, letters and digits only, because chat programs change or swallow other signs. Inside: a checksum, then the values,
// packed by a predictor that has read the kind's own texts first (so short things get short codes too). Every length has a limit before anything is written.
// CODES ARE OUT THERE: a change to the predictor, the coder or the letters makes every old code of every kind unreadable (the golden codes in the tests).
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include "abi/codes_abi.h"
#define CC_BODY 3843                       // characters after the length: 62 * 62 - 1
#define CC_DATA 2800                       // bytes of a packed thing
#define CC_IN 4                            // guesses mixed per bit
#define CC_SLOTS (1 << 16)
#define CC_KINDS 32
#define CC_PRIME 8192
#define CC_ITEM 40                         // characters of a thing's name in a message
#define CC_MESSAGE (N3CODE_TEXT + 512)     // room for a code with the words around it
enum { CC_OK = 1, CC_NOCODE = -1, CC_CUT = -2, CC_BROKEN = -3, CC_NEWER = -4 };
static_assert(CC_BODY + 16 <= N3CODE_TEXT, "a code and its end");

typedef struct {
    int mode;                              // 0 = pack, 1 = unpack, 2 = only read along
    uint32_t lo, hi, x;                    // the coder's range, and what was read
    uint8_t* b; int n, cap, bad;           // the bytes; bad = no room or not allowed
    uint16_t p[CC_IN][CC_SLOTS]; uint8_t seen[CC_IN][CC_SLOTS];
    int32_t w[2][CC_IN];
    int16_t stretch[4096];
    uint32_t ctx[CC_IN]; int set;          // of the value coming now
    int values; char first[64];            // how many the walk has given; the first one, when it is a text: the name of the thing
} CcX;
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
#define CCF_TEXT 0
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
static inline void CcBegin(CcX* x, int mode, const char* prime, uint8_t* b, int n) {
    CcInit(x);
    x->mode = 2;
    for (const char* s = prime; s && *s; s += strlen(s) + 1) CcText(x, (char*)s, 64);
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
// ---- the kinds, and both ways
struct CcKind { char id[3], name[40], where[96]; int version; int32_t (*own)(const wchar_t*); char prime[CC_PRIME]; };
struct CcBook { CcX x; uint8_t data[CC_DATA + 8]; int n; CcKind k[CC_KINDS]; };  // big: static, one caller at a time

static inline int32_t CcAdd(CcBook* b, const N3CodeKind* k) {
    if (!k || k->size < sizeof *k || !k->id || strlen(k->id) != 2 || k->id[0] < 'A' || k->id[0] > 'Z' || k->id[1] < 'A' || k->id[1] > 'Z' || k->version < 1 || k->version > 999 || !k->name || !k->where) return 0;
    size_t p = 0;
    for (const char* s = k->prime; s && *s; s += strlen(s) + 1) p = (size_t)(s - k->prime) + strlen(s) + 1;
    if (p >= CC_PRIME) return 0;
    int i = 0;
    while (i < b->n && strcmp(b->k[i].id, k->id)) ++i;
    if (i == CC_KINDS) return 0;
    CcKind* t = &b->k[i];
    memset(t, 0, sizeof *t);
    snprintf(t->id, sizeof t->id, "%s", k->id); snprintf(t->name, sizeof t->name, "%s", k->name); snprintf(t->where, sizeof t->where, "%s", k->where);
    t->version = k->version; t->own = k->own;
    if (p) memcpy(t->prime, k->prime, p);
    if (i == b->n) ++b->n;
    return i + 1;
}
static inline const CcKind* CcKindAt(const CcBook* b, int32_t kind) { return kind > 0 && kind <= b->n ? &b->k[kind - 1] : nullptr; }

static inline int32_t CcoNum(N3Coder* c, uint32_t f, int32_t v, int32_t bits, uint32_t a, uint32_t b) {
    ++((CcX*)c->own)->values;
    if (bits < 1 || bits > 16 || (!c->reading && (v < 0 || v >> bits))) { c->bad = 1; return 0; }
    return CcNum((CcX*)c->own, f, v, bits, a, b);
}
static inline uint32_t CcoWord(N3Coder* c, uint32_t f, uint32_t v, uint32_t like, uint32_t a) {
    ++((CcX*)c->own)->values;
    if (!c->reading && v > 0xFFFF) { c->bad = 1; return 0; }
    return CcWord((CcX*)c->own, f, v, like, a);
}
static inline uint32_t CcoText(N3Coder* c, char* s, int32_t cap) {
    if (cap < 1) { c->bad = 1; return 0; }
    const uint32_t h = CcText((CcX*)c->own, s, cap);
    if (!((CcX*)c->own)->values++) snprintf(((CcX*)c->own)->first, sizeof ((CcX*)c->own)->first, "%s", s);
    if (((CcX*)c->own)->bad) c->bad = 1;
    return h;
}
static inline int CcRun(CcBook* b, int reading, int version, N3CodeWalk walk, void* data) {
    N3Coder c = {(uint32_t)sizeof(N3Coder), reading, version, 0, &b->x, CcoNum, CcoWord, CcoText};
    return walk(&c, data) && !c.bad && !b->x.bad;
}
static inline int CcMake(const CcKind* k, int version, const uint8_t* d, int bytes, char* out, int cap) {  // d: the checksum and what it is of
    const int n = CcChars(bytes);
    if (n > CC_BODY) return 0;
    char head[16];
    const int h = snprintf(head, sizeof head, "N3%s%d-%c%c", k->id, version, k_cc_abc[n / 62], k_cc_abc[n % 62]);
    if (h + n + 1 > cap) return 0;
    memcpy(out, head, (size_t)h);
    CcLetters(d, bytes, out + h);
    return h + n;
}
// Returns the length of the code, 0 = none: too long, or a value the walk or the coder does not allow
static inline int32_t CcWrite(CcBook* b, int32_t kind, N3CodeWalk walk, void* data, char* out, int32_t cap) {
    const CcKind* k = CcKindAt(b, kind);
    CcX* x = &b->x;
    if (!k || !walk || !out || cap < 1) return 0;
    out[0] = 0;
    CcBegin(x, 0, k->prime, b->data + 4, CC_DATA);
    if (!CcRun(b, 0, k->version, walk, data)) return 0;
    for (int i = 0; i <= 4; ++i) {         // as few bytes as it takes to name a number in the range: what is not there reads as 0
        const uint32_t rest = i ? (uint32_t)((1ull << (32 - 8 * i)) - 1) : 0xFFFFFFFFu;
        const uint64_t v = ((uint64_t)x->lo + rest) & ~(uint64_t)rest;
        if (v > x->hi) continue;
        if (x->n + i > x->cap) return 0;
        for (int j = 0; j < i; ++j) x->b[x->n++] = (uint8_t)(v >> (24 - 8 * j));
        break;
    }
    if (x->bad) return 0;
    const uint32_t c = CcCrc(b->data + 4, x->n);
    for (int i = 0; i < 4; ++i) b->data[i] = (uint8_t)(c >> (8 * i));
    return CcMake(k, k->version, b->data, x->n + 4, out, cap);
}
static inline int CcSign(wchar_t c) { return c < 128 && CcDigit((int)c) >= 0 ? (int)c : 0; }
static inline const wchar_t* CcNext(const wchar_t* s) { while (*s && !CcSign(*s)) ++s; return s; }  // spaces, line breaks, code and quote marks ...
// The first code of this kind in a text of any sort. CC_OK: data is filled and the walk has allowed all of it.
static inline int CcRead(CcBook* b, const CcKind* k, const wchar_t* text, N3CodeWalk walk, void* data) {
    const char head[5] = {'N', '3', k->id[0], k->id[1], 0};
    char body[CC_BODY + 1];
    const wchar_t* s = text;
    for (;; ++s) {
        const wchar_t* q = s = CcNext(s);
        int i = 0;
        if (!*s) return CC_NOCODE;
        while (i < 4 && CcSign(*q) == head[i]) { ++i; q = CcNext(q + 1); }
        if (i == 4 && *q >= '0' && *q <= '9') { s = q; break; }
    }
    int ver = 0, n = 0;
    for (; *s >= '0' && *s <= '9'; ++s) if (ver < 100000) ver = ver * 10 + (int)(*s - '0');
    if (!*s) return CC_CUT;
    if (CcSign(*s)) return CC_BROKEN;      // there is a dash, or whatever a chat program made of it
    if (ver > k->version) return CC_NEWER;
    if (ver < 1) return CC_BROKEN;
    for (int i = 0; i < 2; ++i, ++s) { s = CcNext(s); if (!*s) return CC_CUT; n = n * 62 + CcDigit((int)*s); }
    for (int i = 0; i < n; ++i, ++s) { s = CcNext(s); if (!*s) return CC_CUT; body[i] = (char)*s; }
    const int len = CcBytes(body, n, b->data, (int)sizeof b->data);
    if (len < 5 || CcCrc(b->data + 4, len - 4) != ((uint32_t)b->data[0] | (uint32_t)b->data[1] << 8 | (uint32_t)b->data[2] << 16 | (uint32_t)b->data[3] << 24)) return CC_BROKEN;
    CcBegin(&b->x, 1, k->prime, b->data + 4, len - 4);
    return CcRun(b, 1, ver, walk, data) ? CC_OK : CC_BROKEN;
}
// Which other kind's code is in the text? 1 = one we know (*k), 2 = one nobody here knows, 0 = none
static inline int CcOther(const CcBook* b, const wchar_t* text, const CcKind* mine, const CcKind** k) {
    for (const wchar_t* s = text; *s; ++s) {
        if (s[0] != 'N' || s[1] != '3' || s[2] < 'A' || s[2] > 'Z' || s[3] < 'A' || s[3] > 'Z' || s[4] < '1' || s[4] > '9' || (s != text && CcSign(s[-1]))) continue;
        const wchar_t* e = s + 5;
        while (*e >= '0' && *e <= '9') ++e;
        if (!*e || CcSign(*e)) continue;
        for (int i = 0; i < b->n; ++i) if (&b->k[i] != mine && b->k[i].id[0] == (char)s[2] && b->k[i].id[1] == (char)s[3]) { *k = &b->k[i]; return 1; }
        if (!mine || mine->id[0] != (char)s[2] || mine->id[1] != (char)s[3]) return 2;
    }
    for (int i = 0; i < b->n; ++i) if (&b->k[i] != mine && b->k[i].own && b->k[i].own(text)) { *k = &b->k[i]; return 1; }
    return 0;
}
// ---- the message around a code: what it is and what to do with it, then the code as it is. launcher/forge-core/ShareCode.cs makes the same ones, sign by sign; both tests have them.
// Names come from strangers: letters, digits and a few signs, so nothing in one is a link, a mention, a path or a line break.
static inline void CcPlain(const char* s, char* out, int most, const char* also) {  // most: characters, out has one more
    int n = 0, real = 0;
    for (; *s && n < most; ++s) {
        const char c = CcDigit(*s) >= 0 || strchr("-+'(),!&", *s) || strchr(also, *s) ? *s : ' ';
        if (c == ' ' && (!n || out[n - 1] == ' ')) continue;
        real |= CcDigit(c) >= 0;
        out[n++] = c;
    }
    while (n && out[n - 1] == ' ') --n;
    out[real ? n : 0] = 0;
}
static inline int CcWords(const CcBook* b, const char* m, size_t head) {  // 1 = no reader, old or new, takes the first head characters of m for a code
    wchar_t w[512];
    if (head >= 512) return 0;
    for (size_t i = 0; i < head; ++i) {
        char five[5] = {};
        if (CcDigit(m[i]) < 0) continue;
        for (int n = 0, k = (int)i; m[k] && n < 5; ++k) if (CcDigit(m[k]) >= 0) five[n++] = m[k];
        if (five[0] == 'N' && five[1] == '3' && five[2] >= 'A' && five[2] <= 'Z' && five[3] >= 'A' && five[3] <= 'Z' && five[4] >= '0' && five[4] <= '9') return 0;
    }
    for (size_t i = 0; i < head; ++i) w[i] = (wchar_t)m[i];
    w[head] = 0;
    for (int i = 0; i < b->n; ++i) if (b->k[i].own && b->k[i].own(w)) return 0;
    return 1;
}
static inline int CcLong(const char* m) { int n = 0; for (; *m; ++m) n += *m == '\n' ? 2 : 1; return n; }  // as the clipboard has it
// item: the thing's own name, "" = none. Too long for one chat message with all of the words: fewer of them, at last none. Returns its length.
static inline int CcMessage(const CcBook* b, const CcKind* k, const char* item, const char* code, char* out, int cap) {
    static const char forge[] = "Mod Forge > ";
    char name[CC_ITEM + 1], it[CC_ITEM + 1], where[97];
    CcPlain(k->name, name, CC_ITEM, ""); CcPlain(item, it, CC_ITEM, ""); CcPlain(k->where, where, 96, ">");
    const int app = !strncmp(where, forge, sizeof forge - 1);  // pasted there: all in one line, its box took only the first one before 3.0.3
    const int fits = (int)strlen(code) <= N3CODE_MESSAGE;      // else the words do not make it worse
    for (int how = 0; how < 4 && name[0]; ++how) {             // all, no "To use it", no name, neither
        const int named = how < 2 && it[0], use = !(how & 1) && where[0];
        if ((how < 2 && !it[0]) || (!(how & 1) && !where[0])) continue;
        int n = snprintf(out, (size_t)cap, "Nioh 3 %s%s%s%s%s", name, named ? ": \"" : "", named ? it : "", named ? "\"" : "", app ? ". " : "\n");
        if (use && n < cap) n += snprintf(out + n, (size_t)(cap - n), "To use it, copy this whole message, then in %s open %s%s.%s", app ? "Mod Forge" : "the game's mod menu", app ? where + sizeof forge - 1 : where, app ? "" : " and choose Paste", app ? " " : "\n");
        const int head = n;
        if (n < cap) n += snprintf(out + n, (size_t)(cap - n), "%s%s", app ? "" : "\n", code);
        if (n < cap && (!fits || CcLong(out) <= N3CODE_MESSAGE) && CcWords(b, out, (size_t)head)) return n;
    }
    return snprintf(out, (size_t)cap, "%s", code);
}
// What to tell the player. Returns 1 when it is a code of another kind
static inline int CcSay(const CcBook* b, const CcKind* mine, int r, const wchar_t* text, char* out, size_t n) {
    const CcKind* o = nullptr;
    const int other = r == CC_NOCODE ? CcOther(b, text, mine, &o) : 0;
    if (other == 1) snprintf(out, n, "This is %s %s code. Paste it under %s.", strchr("AEIOU", o->name[0]) ? "an" : "a", o->name, o->where);
    else if (other) snprintf(out, n, "This code is for a mod you do not have, that is off, or that is too old for it.");
    else if (r == CC_NOCODE) snprintf(out, n, "There is no code for %s on the clipboard. Copy one first.", mine->name);
    else if (r == CC_CUT) snprintf(out, n, "This code is cut off. Copy the whole message again.");
    else if (r == CC_NEWER) snprintf(out, n, "This code is from a newer version of %s. Update your mods.", mine->name);
    else snprintf(out, n, "This code is damaged. Copy the whole message again.");
    return other != 0;
}
