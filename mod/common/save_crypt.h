// save_crypt.h - the game's save files, one reader for every mod: AES-128-CTR with the game's own S-box, the header, the body's checksum. Pure C / C++, no
// file is opened here. MOVED from mod/saves/savecrypt.cpp, which is now a thin C++ face on it. Users: Saves (savecrypt.cpp), the Trips tool's run hold
// (tools/trips/trips_run_game.h). Format: re/scripts_re/savecrypt.py. Tests: mod/saves/tests, tools/trips/tests/trips_run_test.c (known answers).
#ifndef N3_SAVE_CRYPT_H
#define N3_SAVE_CRYPT_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define N3SV_HDR 0x158u        // header bytes of every save
#define N3SV_BODY 0x900058u    // body bytes of a user save
#define N3SV_RECS 0x190u       // the first record of a user save {u32 hash, u32 size, data}
#define N3SV_SEED 0x900190u    // where the checksum's seed is; the checksum itself is 4 behind it
#define N3SV_VERSION 0x25111400u
enum { N3SV_NONE = 0, N3SV_USER = 1, N3SV_SYSTEM = 2 };

typedef struct { uint8_t sb[256]; uint32_t t0[256], t1[256], t2[256], t3[256]; volatile int ready; } N3SvTab;
static inline int N3SvNib(char c) { return c <= '9' ? c - '0' : c - 'a' + 10; }
static inline void N3SvHex(const char* h, uint8_t* out, int n) { for (int i = 0; i < n; ++i) out[i] = (uint8_t)(N3SvNib(h[i * 2]) << 4 | N3SvNib(h[i * 2 + 1])); }
static inline uint32_t N3SvXt(uint32_t a) { a <<= 1; return a & 0x100 ? (a ^ 0x11b) & 0xff : a; }
static inline uint32_t N3SvBe(const uint8_t* p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static inline void N3SvPutBe(uint8_t* p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }
static inline const N3SvTab* N3SvT(void) {  // two threads may fill it at once: with the same values
    static N3SvTab t;
    static const char* const kBox =
        "1c2f0353a30149daa6cde08a19a704d4061ada4908e2f6b29ee12249ce7b7e5e"
        "a0092a63af49ce707b3c2380fa1747f262626c5910cc299cb54658c74413e738"
        "d5af2783d4d5a09ee3763b8504d9d6986066d47853eaca0e8d565344e2efbda9"
        "9b100aa11393f0430b7c398a47dfd3c50e3431a6ae5ab8e7e63143c0aa0fe082"
        "124cd1df8ba5ac70c53d1b8e93174d794ece63c4330e1457f0d8195b9b6171f2"
        "2b337efd2c0bb62320b9d491199404a430138af1d005ec5eac4ad4d6a5177ff9"
        "e5f60029d7932d5e2cf181a3b7633957c233872da83f02cc08677460d8f0da67"
        "40648755bb7ff210c90314b58066cb91f61f795888bc95c2065fe90932ed9b85";
    if (t.ready) return &t;
    N3SvHex(kBox, t.sb, 256);
    for (int x = 0; x < 256; ++x) {
        const uint32_t s = t.sb[x], s2 = N3SvXt(s), s3 = s2 ^ s;
        t.t0[x] = s2 << 24 | s << 16 | s << 8 | s3; t.t1[x] = s3 << 24 | s2 << 16 | s << 8 | s;
        t.t2[x] = s << 24 | s3 << 16 | s2 << 8 | s; t.t3[x] = s << 24 | s << 16 | s3 << 8 | s2;
    }
    t.ready = 1;  // x64 keeps the order of the stores
    return &t;
}
// CTR, 32-bit big-endian counter at iv[12..15]: data ^= key stream, so the same call goes both ways
static inline void N3SvCtr(const uint8_t key[16], const uint8_t iv[16], uint8_t* data, size_t n) {
    const N3SvTab* const tb = N3SvT(); const uint8_t* const sb = tb->sb;
    uint32_t k[44], rc = 1;
    for (int i = 0; i < 4; ++i) k[i] = N3SvBe(key + 4 * i);
    for (int i = 4; i < 44; ++i) {
        uint32_t t = k[i - 1];
        if (i % 4 == 0) {
            t = t << 8 | t >> 24;
            t = (uint32_t)sb[t >> 24] << 24 | (uint32_t)sb[t >> 16 & 255] << 16 | (uint32_t)sb[t >> 8 & 255] << 8 | sb[t & 255];
            t ^= rc << 24; rc = N3SvXt(rc);
        }
        k[i] = k[i - 4] ^ t;
    }
    const uint32_t a = N3SvBe(iv), b = N3SvBe(iv + 4), c = N3SvBe(iv + 8); uint32_t ctr = N3SvBe(iv + 12);
    for (size_t off = 0; off < n; off += 16, ++ctr) {
        uint32_t s0 = a ^ k[0], s1 = b ^ k[1], s2 = c ^ k[2], s3 = ctr ^ k[3]; uint8_t ks[16];
        for (int r = 1; r < 10; ++r) {
            const uint32_t* const q = k + 4 * r;
            const uint32_t x0 = tb->t0[s0 >> 24] ^ tb->t1[s1 >> 16 & 255] ^ tb->t2[s2 >> 8 & 255] ^ tb->t3[s3 & 255] ^ q[0];
            const uint32_t x1 = tb->t0[s1 >> 24] ^ tb->t1[s2 >> 16 & 255] ^ tb->t2[s3 >> 8 & 255] ^ tb->t3[s0 & 255] ^ q[1];
            const uint32_t x2 = tb->t0[s2 >> 24] ^ tb->t1[s3 >> 16 & 255] ^ tb->t2[s0 >> 8 & 255] ^ tb->t3[s1 & 255] ^ q[2];
            const uint32_t x3 = tb->t0[s3 >> 24] ^ tb->t1[s0 >> 16 & 255] ^ tb->t2[s1 >> 8 & 255] ^ tb->t3[s2 & 255] ^ q[3];
            s0 = x0; s1 = x1; s2 = x2; s3 = x3;
        }
#define N3SV_LAST(p, q, r, s, i) (((uint32_t)sb[(p) >> 24] << 24 | (uint32_t)sb[(q) >> 16 & 255] << 16 | (uint32_t)sb[(r) >> 8 & 255] << 8 | sb[(s) & 255]) ^ k[40 + (i)])
        N3SvPutBe(ks, N3SV_LAST(s0, s1, s2, s3, 0)); N3SvPutBe(ks + 4, N3SV_LAST(s1, s2, s3, s0, 1)); N3SvPutBe(ks + 8, N3SV_LAST(s2, s3, s0, s1, 2)); N3SvPutBe(ks + 12, N3SV_LAST(s3, s0, s1, s2, 3));
#undef N3SV_LAST
        const size_t m = n - off < 16 ? n - off : 16;
        for (size_t i = 0; i < m; ++i) data[off + i] ^= ks[i];
    }
}
static inline void N3SvHeader(uint8_t* h) {  // the fixed key stream over the first N3SV_HDR bytes of every save: on and off
    static const char* const k[4] = {"35311fcdf8524ea279cc51924b5848fe", "1bdfdd5727cbce873aeac29ee05b2925", "0e8c95cd6329f6c253ecfa34d5b47f5e", "fd4c40a28ece198b7701bc0c14b757bd"};
    for (int i = 0; i < 4; i += 2) { uint8_t key[16], iv[16]; N3SvHex(k[i], key, 16); N3SvHex(k[i + 1], iv, 16); N3SvCtr(key, iv, h, N3SV_HDR); }
}
static inline int N3SvKindPlain(const uint8_t* h) { return !memcmp(h, "RNNUSR", 6) ? N3SV_USER : !memcmp(h, "RNNSYS", 6) ? N3SV_SYSTEM : N3SV_NONE; }
static inline int N3SvKind(const uint8_t* blob, size_t n) {  // of a save as it is on the disk
    uint8_t h[N3SV_HDR];
    if (n <= N3SV_HDR) return N3SV_NONE;
    memcpy(h, blob, sizeof h); N3SvHeader(h);
    return N3SvKindPlain(h);
}
// the two key streams of the body; h = the readable header. On and off
static inline void N3SvBody(const uint8_t* h, uint8_t* body, size_t n) {
    uint8_t ke[16], iv[16], c8[16], b8[16], a8[16], k98[16];
    N3SvHex("545b5ebdfd7843557c7d7c7274c74491", ke, 16); N3SvHex("57077871dfece8e48762c77e69f9045d", iv, 16);
    memcpy(c8, h + 0x49, 16); N3SvCtr(ke, iv, c8, 16); memcpy(b8, h + 0x59, 16); N3SvCtr(ke, iv, b8, 16);
    memcpy(a8, h + 0x69, 16); N3SvCtr(c8, b8, a8, 16); memcpy(k98, h + 0x79, 16); N3SvCtr(c8, b8, k98, 16);
    N3SvCtr(a8, k98, body, n); N3SvCtr(c8, b8, body, n);
}
static inline int N3SvOpen(uint8_t* blob, size_t n) {  // file bytes -> readable, in place. N3SV_*; NONE = no save (the bytes are of no use then)
    if (n <= N3SV_HDR) return N3SV_NONE;
    N3SvHeader(blob);
    const int kind = N3SvKindPlain(blob);
    if (kind) N3SvBody(blob, blob + N3SV_HDR, n - N3SV_HDR);
    return kind;
}
static inline void N3SvSeal(uint8_t* plain, size_t n) { N3SvBody(plain, plain + N3SV_HDR, n - N3SV_HDR); N3SvHeader(plain); }  // back again, same keys
static inline uint32_t N3SvChecksum(const uint8_t* p) {  // of a readable user save (all of its N3SV_HDR + N3SV_BODY bytes)
    uint32_t seed; uint64_t acc = 0; memcpy(&seed, p + N3SV_SEED, 4);
    for (size_t blk = 0; blk < 9216; ++blk) {
        uint64_t w[128], s = 0; memcpy(w, p + N3SV_RECS + blk * 1024, sizeof w);
        for (int i = 0; i < 128; ++i) s += w[i];
        acc = (s + acc) ^ seed;
    }
    return (uint32_t)(acc / 0xFFFFFFFFull + acc);
}
static inline int N3SvWhole(const uint8_t* plain, size_t n) { uint32_t c; if (n != N3SV_HDR + N3SV_BODY) return 0; memcpy(&c, plain + N3SV_SEED + 4, 4); return c == N3SvChecksum(plain); }
#endif
