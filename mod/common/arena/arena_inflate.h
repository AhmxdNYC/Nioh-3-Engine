// Inflate (RFC 1951) for the archive reader (part of arena_scan.h, rewrite M8; included only from there).
#pragma once
// ---------------------------------------------------------------- inflate (RFC 1951, stored / fixed / dynamic blocks)
typedef struct { const uint8_t* in; size_t inLen, pos; uint32_t bit, nbit; uint8_t* out; size_t outLen, outCap; int err; } AsInf;
typedef struct { uint16_t count[16], sym[320]; } AsHuff;
static uint32_t AsBits(AsInf* s, int n) {
    while (s->nbit < (uint32_t)n) { if (s->pos >= s->inLen) { s->err = 1; return 0; } s->bit |= (uint32_t)s->in[s->pos++] << s->nbit; s->nbit += 8; }
    uint32_t v = s->bit & ((1u << n) - 1); s->bit >>= n; s->nbit -= n; return v;
}
static int AsBuild(AsHuff* h, const uint8_t* len, int n) {
    uint16_t offs[16]; memset(h->count, 0, sizeof h->count);
    for (int i = 0; i < n; ++i) h->count[len[i]]++;
    h->count[0] = 0; offs[1] = 0;
    for (int i = 1; i < 15; ++i) offs[i + 1] = offs[i] + h->count[i];
    for (int i = 0; i < n; ++i) if (len[i]) h->sym[offs[len[i]]++] = (uint16_t)i;
    return 0;
}
static int AsDecode(AsInf* s, const AsHuff* h) {
    int code = 0, first = 0, index = 0;
    for (int l = 1; l < 16; ++l) {
        code |= (int)AsBits(s, 1); if (s->err) return -1;
        int c = h->count[l];
        if (code - c < first) return h->sym[index + (code - first)];
        index += c; first += c; first <<= 1; code <<= 1;
    }
    s->err = 1; return -1;
}
static void AsPut(AsInf* s, uint8_t b) { if (s->outLen < s->outCap) s->out[s->outLen] = b; s->outLen++; }
static int AsCodes(AsInf* s, const AsHuff* lc, const AsHuff* dc) {
    static const uint16_t lb[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const uint8_t le[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const uint16_t db[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static const uint8_t de[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    for (;;) {
        int sym = AsDecode(s, lc); if (sym < 0 || s->err) return -1;
        if (sym < 256) { AsPut(s, (uint8_t)sym); if (s->outLen >= s->outCap) return 1; continue; }
        if (sym == 256) return 0;
        sym -= 257; if (sym >= 29) return -1;
        int len = lb[sym] + (int)AsBits(s, le[sym]);
        int ds = AsDecode(s, dc); if (ds < 0 || ds >= 30) return -1;
        size_t dist = db[ds] + AsBits(s, de[ds]); if (s->err || dist > s->outLen) return -1;
        for (int i = 0; i < len; ++i) { size_t from = s->outLen - dist; AsPut(s, from < s->outCap ? s->out[from] : 0); }
        if (s->outLen >= s->outCap) return 1;
    }
}
// raw deflate -> out (stops early once outCap bytes are produced: return 1); 0 = stream end, -1 = error. *used = input bytes consumed.
static int AsInflate(const uint8_t* in, size_t inLen, uint8_t* out, size_t outCap, size_t* outLen, size_t* used) {
    AsInf s; memset(&s, 0, sizeof s); s.in = in; s.inLen = inLen; s.out = out; s.outCap = outCap;
    static AsHuff fl, fd; static int fixedOk;
    if (!fixedOk) { uint8_t l[320]; int i = 0; for (; i < 144; ++i) l[i] = 8; for (; i < 256; ++i) l[i] = 9; for (; i < 280; ++i) l[i] = 7; for (; i < 288; ++i) l[i] = 8; AsBuild(&fl, l, 288); for (i = 0; i < 30; ++i) l[i] = 5; AsBuild(&fd, l, 30); fixedOk = 1; }
    int last, r = 0;
    do {
        last = (int)AsBits(&s, 1); int type = (int)AsBits(&s, 2); if (s.err) return -1;
        if (type == 0) {
            s.bit = 0; s.nbit = 0;
            if (s.pos + 4 > s.inLen) return -1;
            unsigned n = s.in[s.pos] | (s.in[s.pos + 1] << 8); s.pos += 4;
            if (s.pos + n > s.inLen) return -1;
            for (unsigned i = 0; i < n; ++i) { AsPut(&s, s.in[s.pos++]); if (s.outLen >= s.outCap) { r = 1; break; } }
            if (r) break;
        } else if (type == 1) {
            r = AsCodes(&s, &fl, &fd); if (r) break;
        } else if (type == 2) {
            static const uint8_t ord[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
            int nlen = (int)AsBits(&s, 5) + 257, ndist = (int)AsBits(&s, 5) + 1, ncode = (int)AsBits(&s, 4) + 4;
            uint8_t l[320] = {0}; AsHuff lc, dc;
            if (s.err || nlen > 286 || ndist > 30) return -1;
            for (int i = 0; i < ncode; ++i) l[ord[i]] = (uint8_t)AsBits(&s, 3);
            AsBuild(&lc, l, 19);
            int idx = 0;
            while (idx < nlen + ndist) {
                int sym = AsDecode(&s, &lc); if (sym < 0 || s.err) return -1;
                if (sym < 16) { l[idx++] = (uint8_t)sym; continue; }
                int rep, val = 0;
                if (sym == 16) { if (!idx) return -1; val = l[idx - 1]; rep = 3 + (int)AsBits(&s, 2); }
                else if (sym == 17) rep = 3 + (int)AsBits(&s, 3);
                else rep = 11 + (int)AsBits(&s, 7);
                if (idx + rep > nlen + ndist) return -1;
                while (rep--) l[idx++] = (uint8_t)val;
            }
            AsBuild(&lc, l, nlen); AsBuild(&dc, l + nlen, ndist);
            r = AsCodes(&s, &lc, &dc); if (r) break;
        } else return -1;
    } while (!last);
    *outLen = s.outLen < outCap ? s.outLen : outCap; *used = s.pos;
    return r < 0 ? -1 : r;
}
