// dxbcpatch.h - [Look] color filter (TASK #194017): append our grade to the game's composite pixel shader bytecode on
// the player's machine. No game-derived shader is shipped (PUBLIC_EXCLUSIONS.md); only this patcher and our own grade.
// Port of gpu-shaders/post/dxbcpatch.py (private oracle: gradecheck.py, pso_check). Design: notes/colorfilter-194017.md.
//
// Patch(blob, grade, out):
//   * accepts only an SM4/5 pixel shader (SHEX/SHDR) with exactly one output register declared (o0) and a dcl_temps;
//   * dcl_temps N -> N + 3: rN takes every write the shader made to o0, rN+1 / rN+2 are scratch;
//   * before every `ret`: our grade on rN.xyz (immediate literals), then mov o0, rN;
//   * fixes the chunk and container sizes, recomputes the DXBC checksum.
// Anything unexpected (unknown operand form, no ret, more outputs) returns false and the caller keeps the stock shader.
// IsComposite(blob): RDEF names a cbuffer "cbComposite" and a resource "g_tLdrLut" (the game's last scene pass before
// the UI; the HUD is drawn later, so it is never tinted).
#pragma once
#include <cstdint>
#include <cstring>
#include <vector>

namespace dxbcpatch {

struct Grade {
    float sat = 1, contrast = 1, bright = 0, warm = 0, black = 0;
    float shadow[3] = {0, 0, 0}, highlight[3] = {0, 0, 0};
};

namespace detail {

inline uint32_t Rd(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }
inline void Wr(uint8_t* p, uint32_t v) { memcpy(p, &v, 4); }
inline uint32_t F(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }

// ---- DXBC checksum: MD5 core over bytes 20..end with the DXBC padding (matches all 1812 dumped game blobs) ----------
inline uint32_t Rotl(uint32_t x, int c) { return (x << c) | (x >> (32 - c)); }
inline void Md5Block(uint32_t st[4], const uint8_t* blk) {
    static const int S[64] = {7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 5, 9,  14, 20, 5, 9,
                              14, 20, 5, 9,  14, 20, 5, 9,  14, 20, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
                              4, 11, 16, 23, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21};
    static const uint32_t K[64] = {
        0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501, 0x698098d8,
        0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821, 0xf61e2562, 0xc040b340,
        0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8, 0x21e1cde6, 0xc33707d6, 0xf4d50d87,
        0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a, 0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c,
        0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70, 0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039,
        0xe6db99e5, 0x1fa27cf8, 0xc4ac5665, 0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92,
        0xffeff47d, 0x85845dd1, 0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb,
        0xeb86d391};
    uint32_t m[16];
    for (int i = 0; i < 16; ++i) m[i] = Rd(blk + 4 * i);
    uint32_t a = st[0], b = st[1], c = st[2], d = st[3];
    for (int i = 0; i < 64; ++i) {
        uint32_t f;
        int g;
        if (i < 16) { f = (b & c) | (~b & d); g = i; }
        else if (i < 32) { f = (d & b) | (~d & c); g = (5 * i + 1) % 16; }
        else if (i < 48) { f = b ^ c ^ d; g = (3 * i + 5) % 16; }
        else { f = c ^ (b | ~d); g = (7 * i) % 16; }
        f = f + a + K[i] + m[g];
        a = d; d = c; c = b; b = b + Rotl(f, S[i]);
    }
    st[0] += a; st[1] += b; st[2] += c; st[3] += d;
}

}  // namespace detail

inline void Checksum(const uint8_t* blob, size_t size, uint8_t out[16]) {
    using namespace detail;
    const uint8_t* data = blob + 20;
    const size_t n = size - 20;
    const uint32_t bits = (uint32_t)(n * 8);
    uint32_t st[4] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476};
    const size_t full = n - n % 64;
    for (size_t o = 0; o < full; o += 64) Md5Block(st, data + o);
    const size_t last = n - full;
    uint8_t blk[64];
    if (last >= 56) {
        memset(blk, 0, 64);
        memcpy(blk, data + full, last);
        blk[last] = 0x80;
        Md5Block(st, blk);
        memset(blk, 0, 64);
        Wr(blk, bits);
        Wr(blk + 60, (bits >> 2) | 1);
        Md5Block(st, blk);
    } else {
        memset(blk, 0, 64);
        Wr(blk, bits);
        memcpy(blk + 4, data + full, last);
        blk[4 + last] = 0x80;
        Wr(blk + 60, (bits >> 2) | 1);
        Md5Block(st, blk);
    }
    for (int i = 0; i < 4; ++i) Wr(out + 4 * i, st[i]);
}

namespace detail {

enum : uint32_t { kAdd = 0, kExp = 25, kLog = 47, kDp3 = 16, kMad = 50, kMax = 52, kMov = 54, kMul = 56, kRet = 62, kCustom = 53,
                  kDclTemps = 104, kDclOutput = 101 };
enum : uint32_t { kTemp = 0, kOutput = 2, kImm32 = 4, kImm64 = 5 };
constexpr double kGamma = 2.2;  // = dxbcpatch.py GAMMA
constexpr float kLuma[3] = {0.2126f, 0.7152f, 0.0722f};  // = struct.pack('<f', 0.2126) etc. in dxbcpatch.py
inline bool IsDecl(uint32_t op) { return (op >= 88 && op <= 106) || op >= 143; }

// Operand length in dwords at t[i] (bounded by end); 0 = unsupported or out of range.
inline size_t OperandLen(const uint32_t* t, size_t i, size_t end, int depth = 0) {
    if (i >= end || depth > 4) return 0;
    const uint32_t tok = t[i];
    size_t n = 1;
    for (bool ext = tok >> 31; ext; ++n) {
        if (i + n >= end) return 0;
        ext = t[i + n] >> 31;
    }
    const uint32_t type = (tok >> 12) & 0xFF, ncomp = tok & 3;
    if (type == kImm32 || type == kImm64) {
        const size_t k = ncomp == 0 ? 0 : ncomp == 1 ? 1 : ncomp == 2 ? 4 : SIZE_MAX;
        if (k == SIZE_MAX) return 0;
        n += k * (type == kImm64 ? 2 : 1);
        return i + n <= end ? n : 0;
    }
    const uint32_t dims = (tok >> 20) & 3;
    for (uint32_t d = 0; d < dims; ++d) {
        const uint32_t rep = (tok >> (22 + 3 * d)) & 7;
        if (rep == 0) n += 1;
        else if (rep == 1) n += 2;
        else if (rep == 2 || rep == 3) {
            if (rep == 3) n += 1;
            const size_t r = OperandLen(t, i + n, end, depth + 1);
            if (!r) return 0;
            n += r;
        } else return 0;
    }
    return i + n <= end ? n : 0;
}

struct Emit {
    std::vector<uint32_t>& v;
    void Op(uint32_t code, std::initializer_list<std::vector<uint32_t>> ops, bool sat = false) {
        uint32_t len = 1;
        for (auto& o : ops) len += (uint32_t)o.size();
        v.push_back(code | (len << 24) | (uint32_t(sat) << 13));
        for (auto& o : ops) v.insert(v.end(), o.begin(), o.end());
    }
};
inline std::vector<uint32_t> Dst(uint32_t reg, uint32_t mask = 0xF) { return {2u | (mask << 4) | (kTemp << 12) | (1u << 20), reg}; }
inline std::vector<uint32_t> DstO0() { return {2u | (0xFu << 4) | (kOutput << 12) | (1u << 20), 0}; }
inline std::vector<uint32_t> Src(uint32_t reg, int a = 0, int b = 1, int c = 2, int d = 3) {
    const uint32_t s = uint32_t(a) | (uint32_t(b) << 2) | (uint32_t(c) << 4) | (uint32_t(d) << 6);
    return {2u | (1u << 2) | (s << 4) | (kTemp << 12) | (1u << 20), reg};
}
inline std::vector<uint32_t> Neg(std::vector<uint32_t> o) { o[0] |= 1u << 31; o.insert(o.begin() + 1, 1u | (1u << 6)); return o; }
inline std::vector<uint32_t> Imm(float x, float y, float z, float w) { return {2u | (kImm32 << 12), F(x), F(y), F(z), F(w)}; }
inline std::vector<uint32_t> Imm(float x) { return Imm(x, x, x, x); }

enum : uint32_t { X = 1, Y = 2, Z = 4, W = 8, XYZ = 7 };

// Same instruction sequence as dxbcpatch.py grade_code (the test compares the bytes). Derived constants are computed
// in double from the float inputs, then rounded once (dxbcpatch.py does the same), so both produce the same bits.
inline void GradeCode(Emit& e, uint32_t T, uint32_t S, uint32_t U, const Grade& g) {
    e.Op(kMax, {Dst(T, XYZ), Src(T), Imm(0)});
    // The composite writes LINEAR light (Main PC live check 12-13): grade on c^(1/2.2), then back to linear.
    e.Op(kLog, {Dst(T, XYZ), Src(T)});
    e.Op(kMul, {Dst(T, XYZ), Src(T), Imm((float)(1.0 / kGamma))});
    e.Op(kExp, {Dst(T, XYZ), Src(T)});
    if (g.black != 0) {
        const double k = 1.0 / (1.0 - (double)g.black);
        e.Op(kMad, {Dst(T, XYZ), Src(T), Imm((float)k), Imm((float)(-(double)g.black * k))});
        e.Op(kMax, {Dst(T, XYZ), Src(T), Imm(0)});
    }
    const bool split = g.shadow[0] != 0 || g.shadow[1] != 0 || g.shadow[2] != 0 || g.highlight[0] != 0 ||
                       g.highlight[1] != 0 || g.highlight[2] != 0;
    if (g.contrast != 1 || split) {
        e.Op(kDp3, {Dst(U, X), Src(T), Imm(kLuma[0], kLuma[1], kLuma[2], 0)});
        e.Op(kMul, {Dst(U, X), Src(U, 0, 0, 0, 0), Imm(20)}, true);
    }
    if (g.contrast != 1) {
        const double k = g.contrast;
        e.Op(kMad, {Dst(S, XYZ), Src(T), Imm((float)k), Imm((float)(0.5 - 0.5 * k))});
        e.Op(kMax, {Dst(S, XYZ), Src(S), Imm(0)});
        e.Op(kAdd, {Dst(S, XYZ), Src(S), Neg(Src(T))});
        e.Op(kMad, {Dst(T, XYZ), Src(S), Src(U, 0, 0, 0, 0), Src(T)});
    }
    if (g.bright != 0) e.Op(kMul, {Dst(T, XYZ), Src(T), Imm((float)(1.0 + (double)g.bright))});
    if (split) {
        e.Op(kDp3, {Dst(S, X), Src(T), Imm(kLuma[0], kLuma[1], kLuma[2], 0)});
        e.Op(kMul, {Dst(S, Y), Src(S, 0, 0, 0, 0), Imm(2)}, true);
        e.Op(kMad, {Dst(S, Z), Src(S, 0, 0, 0, 0), Imm(2), Imm(-1)}, true);
        e.Op(kMad, {Dst(S, W | X), Src(S, 1, 1, 2, 2), Imm(-2), Imm(3)});
        e.Op(kMul, {Dst(S, Y | Z), Src(S, 1, 1, 2, 3), Src(S, 1, 1, 2, 3)});
        e.Op(kMul, {Dst(S, Y | Z), Src(S, 1, 1, 2, 3), Src(S, 0, 0, 3, 3)});
        e.Op(kAdd, {Dst(S, Y), Neg(Src(S, 1, 1, 1, 1)), Imm(1)});
        e.Op(kMul, {Dst(S, Y), Src(S, 1, 1, 1, 1), Src(U, 0, 0, 0, 0)});
        e.Op(kMad, {Dst(T, XYZ), Imm(g.shadow[0], g.shadow[1], g.shadow[2], 0), Src(S, 1, 1, 1, 1), Src(T)});
        e.Op(kMad, {Dst(T, XYZ), Imm(g.highlight[0], g.highlight[1], g.highlight[2], 0), Src(S, 2, 2, 2, 2), Src(T)});
    }
    if (g.warm != 0) {
        const double w = g.warm;
        e.Op(kMul, {Dst(T, XYZ), Src(T), Imm((float)(1.0 + 0.08 * w), (float)(1.0 + 0.01 * w), (float)(1.0 - 0.08 * w), 1.0f)});
    }
    if (g.sat != 1) {
        e.Op(kDp3, {Dst(S, X), Src(T), Imm(kLuma[0], kLuma[1], kLuma[2], 0)});
        e.Op(kMul, {Dst(S, X), Src(S, 0, 0, 0, 0), Imm((float)(1.0 - (double)g.sat))});
        e.Op(kMad, {Dst(T, XYZ), Src(T), Imm(g.sat), Src(S, 0, 0, 0, 0)});
    }
    e.Op(kMax, {Dst(T, XYZ), Src(T), Imm(0)});
    e.Op(kLog, {Dst(T, XYZ), Src(T)});
    e.Op(kMul, {Dst(T, XYZ), Src(T), Imm((float)kGamma)});
    e.Op(kExp, {Dst(T, XYZ), Src(T)});
    e.Op(kMov, {DstO0(), Src(T)});
}

// Offset of the chunk with this fourcc (0 = none / malformed container); *count = how many chunks have it.
inline size_t FindChunk(const uint8_t* b, size_t size, const char* cc, int* count = nullptr) {
    if (count) *count = 0;
    if (size < 32 || memcmp(b, "DXBC", 4) != 0 || Rd(b + 24) != size) return 0;
    const uint32_t n = Rd(b + 28);
    if (32 + 4ull * n > size) return 0;
    size_t found = 0;
    for (uint32_t i = 0; i < n; ++i) {
        const uint32_t o = Rd(b + 32 + 4 * i);
        if (o + 8ull > size) return 0;
        if (memcmp(b + o, cc, 4) == 0) {
            found = o;
            if (count) ++*count;
        }
    }
    return found;
}

}  // namespace detail

// The game's LUT composite: RDEF has the cbuffer "cbComposite" and the texture "g_tLdrLut".
inline bool IsComposite(const uint8_t* b, size_t size) {
    const size_t o = detail::FindChunk(b, size, "RDEF");
    if (!o) return false;
    const uint32_t len = detail::Rd(b + o + 4);
    if (o + 8ull + len > size) return false;
    const char* p = (const char*)b + o + 8;
    auto has = [&](const char* s) {
        const size_t k = strlen(s);
        for (uint32_t i = 0; i + k + 1 <= len; ++i)
            if (memcmp(p + i, s, k + 1) == 0) return true;  // NUL-terminated name
        return false;
    };
    return has("cbComposite") && has("g_tLdrLut");
}

inline bool Patch(const uint8_t* blob, size_t size, const Grade& g, std::vector<uint8_t>& out) {
    using namespace detail;
    int hx = 0, hd = 0;
    const size_t cx = FindChunk(blob, size, "SHEX", &hx), cd = FindChunk(blob, size, "SHDR", &hd);
    if (hx + hd != 1) return false;
    const size_t co = cx ? cx : cd;
    const uint32_t csize = Rd(blob + co + 4);
    if (csize % 4 || co + 8ull + csize > size || csize < 8) return false;
    const size_t nt = csize / 4;
    std::vector<uint32_t> t(nt);
    memcpy(t.data(), blob + co + 8, csize);
    if ((t[0] >> 16) != 0 || t[1] != nt) return false;  // program type 0 = pixel shader; length matches
    // Pass 1: declarations.
    uint32_t temps = UINT32_MAX;
    int outputs = 0, o0 = 0;
    for (size_t p = 2; p < nt;) {
        const uint32_t op = t[p] & 0x7FF;
        const size_t ln = op == kCustom ? (p + 1 < nt ? t[p + 1] : 0) : (t[p] >> 24) & 0x7F;
        if (!ln || p + ln > nt) return false;
        if (op == kDclTemps && ln == 2) temps = t[p + 1];
        if (op == kDclOutput) {
            ++outputs;
            if (ln == 3 && ((t[p + 1] >> 12) & 0xFF) == kOutput && ((t[p + 1] >> 20) & 3) == 1 && t[p + 2] == 0) ++o0;
        }
        p += ln;
    }
    if (temps == UINT32_MAX || temps > 4093 || outputs != 1 || o0 != 1) return false;
    const uint32_t T = temps, S = temps + 1, U = temps + 2;
    // Pass 2: rewrite.
    std::vector<uint32_t> o(t.begin(), t.begin() + 2);
    Emit e{o};
    int rets = 0;
    for (size_t p = 2; p < nt;) {
        const uint32_t op = t[p] & 0x7FF;
        const size_t ln = op == kCustom ? t[p + 1] : (t[p] >> 24) & 0x7F;
        std::vector<uint32_t> ins(t.begin() + p, t.begin() + p + ln);
        if (op == kDclTemps) {
            ins[1] = temps + 3;
        } else if (op == kRet) {
            GradeCode(e, T, S, U, g);
            ++rets;
        } else if (!IsDecl(op) && op != kCustom) {
            size_t i = 1;
            if (ins[0] >> 31) {
                while (i < ln && ins[i] >> 31) ++i;
                ++i;
            }
            while (i < ln) {
                const size_t n = OperandLen(ins.data(), i, ln);
                if (!n) return false;
                const uint32_t tok = ins[i];
                if (((tok >> 12) & 0xFF) == kOutput) {
                    if (((tok >> 20) & 3) != 1 || ((tok >> 22) & 7) != 0 || (tok >> 31) || ins[i + 1] != 0) return false;
                    ins[i] = (tok & ~(0xFFu << 12)) | (kTemp << 12);
                    ins[i + 1] = T;
                }
                i += n;
            }
            if (i != ln) return false;
        }
        o.insert(o.end(), ins.begin(), ins.end());
        p += ln;
    }
    if (!rets) return false;
    o[1] = (uint32_t)o.size();
    // Rebuild the container.
    const size_t newChunk = 8 + o.size() * 4, oldEnd = co + 8 + csize;
    out.assign(blob, blob + co);
    out.resize(co + newChunk);
    memcpy(out.data() + co, blob + co, 4);
    Wr(out.data() + co + 4, (uint32_t)(o.size() * 4));
    memcpy(out.data() + co + 8, o.data(), o.size() * 4);
    out.insert(out.end(), blob + oldEnd, blob + size);
    const int64_t delta = (int64_t)newChunk - (int64_t)(8 + csize);
    const uint32_t n = Rd(out.data() + 28);
    for (uint32_t i = 0; i < n; ++i) {
        const uint32_t off = Rd(out.data() + 32 + 4 * i);
        if (off > co) Wr(out.data() + 32 + 4 * i, (uint32_t)(off + delta));
    }
    Wr(out.data() + 24, (uint32_t)out.size());
    Checksum(out.data(), out.size(), out.data() + 4);
    return true;
}

}  // namespace dxbcpatch
