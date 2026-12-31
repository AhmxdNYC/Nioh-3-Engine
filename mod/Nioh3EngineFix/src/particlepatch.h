// particlepatch.h - Particle visibility / Particle size on the GPU particle path (notes/particle-visibility-material.md).
//
// The game builds the quads of its GPU particles in cs_5_0 "vertex builder" kernels (embedded in the exe, created
// with CreateComputePipelineState). They read a structure-of-arrays ParticleBuffer (u#, byte address):
// field K of particle id lives at  nMaxParticleNum * K + id * 4, and every load site looks like
//     imad rA.c, cb0[i].n, l(.., K, ..), rId.c          (address of field K)
//     ld_raw rD.c, rA.c, u<ParticleBuffer>             (load)
// Field 48 = RGBA8 colour (alpha in the top byte), fields 52 / 56 = X / Y quad scale. The kernels only read u1 (the
// one write is the vertex counter atomic), so scaling right after the load changes the drawn quads, never the game's
// simulation state.
//
// PatchParticleBuilder(blob, size, alpha, scale, out): after every load of field 48 insert
//     ushr T.x, rD.c, l(24) / utof / mul l(alpha) / round_pi / ftou / bfi rD.c, l(8), l(24), T.x, rD.c
// (round_pi keeps a non-zero alpha non-zero, so the kernels' "alpha 0 = skip" test never drops a particle) and after
// every load of field 52 / 56 `mul rD.c, rD.c, l(scale)`. dcl_temps N -> N + 1 (T = rN).
// Address tracking is a straight-line scan: (temp, component) -> K from the imad above; any write to that temp
// component or any control-flow boundary (else / endif / loop / switch / case ...) forgets it. A load whose address
// is not known is left alone. Anything unexpected (subroutines, multi-component loads, unknown operand forms, no
// patch site) returns false and the caller keeps the stock kernel.
#pragma once
#include "../../common/dxbcpatch.h"
#include <cstdint>
#include <cstring>
#include <vector>

namespace particlepatch {

namespace detail {
using dxbcpatch::detail::Rd;
using dxbcpatch::detail::Wr;
using dxbcpatch::detail::F;
using dxbcpatch::detail::FindChunk;
using dxbcpatch::detail::OperandLen;
// declarations (D3D10 88..106, D3D11 143..162); everything else is parsed as an instruction
inline bool IsDecl(uint32_t op) { return (op >= 88 && op <= 106) || (op >= 143 && op <= 162); }

enum : uint32_t {
    kBreak = 2, kBreakc = 3, kCall = 4, kCallc = 5, kCase = 6, kContinue = 7, kContinuec = 8, kDefault = 10,
    kElse = 18, kEndif = 21, kEndloop = 22, kEndswitch = 23, kFtou = 28, kIf = 31, kImad = 35, kLabel = 44, kLoop = 48,
    kCustom = 53, kMul = 56, kRet = 62, kRetc = 63, kRoundPi = 66, kSwitch = 76, kUshr = 85, kUtof = 86,
    kDclTemps = 104, kBfi = 140, kLdRaw = 165
};
enum : uint32_t { kTemp = 0, kImm32 = 4, kCb = 8, kUav = 30 };
constexpr uint32_t kColor = 48, kScaleX = 52, kScaleY = 56;

inline uint32_t Type(uint32_t tok) { return (tok >> 12) & 0xFF; }
// a plain 1-D-indexed temp r#: (type temp, 1 index, immediate32 index)
inline bool PlainTemp(const uint32_t* o, size_t n) {
    return n == 2 && Type(o[0]) == kTemp && !(o[0] >> 31) && ((o[0] >> 20) & 3) == 1 && ((o[0] >> 22) & 7) == 0;
}
// 4-component destination in mask mode: returns the mask (0 = not one)
inline uint32_t DstMask(uint32_t tok) { return (tok & 3) == 2 && ((tok >> 2) & 3) == 0 ? (tok >> 4) & 0xF : 0; }
// component a source operand reads for destination component c (-1 = not a 4-comp temp source)
inline int SrcComp(uint32_t tok, int c) {
    if ((tok & 3) != 2) return -1;
    const uint32_t mode = (tok >> 2) & 3;
    if (mode == 1) return (int)((tok >> (4 + 2 * c)) & 3);  // swizzle
    if (mode == 2) return (int)((tok >> 4) & 3);            // select 1
    return -1;
}
inline int OneBit(uint32_t m) { return m == 1 ? 0 : m == 2 ? 1 : m == 4 ? 2 : m == 8 ? 3 : -1; }

// bind point of the RDEF binding `name` (any resource type), -1 = none
inline int BindPoint(const uint8_t* b, size_t size, const char* name) {
    const size_t rdef = FindChunk(b, size, "RDEF");
    if (!rdef) return -1;
    const uint32_t len = Rd(b + rdef + 4);
    if (rdef + 8ull + len > size || len < 28) return -1;
    const uint8_t* d = b + rdef + 8;
    const uint32_t n = Rd(d + 8), off = Rd(d + 12);
    if (off > len || n > (len - off) / 32) return -1;
    const size_t k = strlen(name);
    for (uint32_t i = 0; i < n; ++i) {
        const uint8_t* r = d + off + 32 * i;
        const uint32_t no = Rd(r);
        if (no + k + 1 <= len && memcmp(d + no, name, k + 1) == 0) return (int)Rd(r + 20);
    }
    return -1;
}
inline bool RdefHas(const uint8_t* b, size_t size, const char* s) {
    const size_t rdef = FindChunk(b, size, "RDEF");
    if (!rdef) return false;
    const uint32_t len = Rd(b + rdef + 4);
    if (rdef + 8ull + len > size) return false;
    const char* p = (const char*)b + rdef + 8;
    const size_t k = strlen(s);
    for (uint32_t i = 0; i + k + 1 <= len; ++i)
        if (memcmp(p + i, s, k + 1) == 0) return true;
    return false;
}
// SHEX / SHDR chunk offset and its token copy (false = malformed)
inline bool Tokens(const uint8_t* b, size_t size, size_t* co, std::vector<uint32_t>& t) {
    int hx = 0, hd = 0;
    const size_t cx = FindChunk(b, size, "SHEX", &hx), cd = FindChunk(b, size, "SHDR", &hd);
    if (hx + hd != 1) return false;
    *co = cx ? cx : cd;
    const uint32_t csize = Rd(b + *co + 4);
    if (csize % 4 || *co + 8ull + csize > size || csize < 8) return false;
    t.resize(csize / 4);
    memcpy(t.data(), b + *co + 8, csize);
    return t[1] == t.size();
}
inline size_t InsLen(const std::vector<uint32_t>& t, size_t p) {
    const uint32_t op = t[p] & 0x7FF;
    const size_t ln = op == kCustom ? (p + 1 < t.size() ? t[p + 1] : 0) : (t[p] >> 24) & 0x7F;
    return ln && p + ln <= t.size() ? ln : 0;
}
// index of the first operand (skips extended opcode tokens)
inline size_t FirstOperand(const uint32_t* ins, size_t ln) {
    size_t i = 1;
    if (ins[0] >> 31) {
        while (i < ln && ins[i] >> 31) ++i;
        ++i;
    }
    return i;
}
inline std::vector<uint32_t> DstC(uint32_t reg, int c) { return {2u | (1u << (4 + c)) | (kTemp << 12) | (1u << 20), reg}; }
inline std::vector<uint32_t> SrcC(uint32_t reg, int c) {
    return {2u | (2u << 2) | (uint32_t(c) << 4) | (kTemp << 12) | (1u << 20), reg};
}
inline std::vector<uint32_t> ImmU(uint32_t v) { return {1u | (kImm32 << 12), v}; }
inline std::vector<uint32_t> ImmF(float v) { return {1u | (kImm32 << 12), F(v)}; }

}  // namespace detail

// The game's GPU particle vertex builders: a compute shader whose RDEF binds VertexBuffer + ParticleBuffer and whose
// $Globals carries nAlphaTest + matLookAt.
inline bool IsParticleBuilder(const uint8_t* b, size_t size) {
    using namespace detail;
    if (!b || size < 64) return false;
    size_t co;
    std::vector<uint32_t> t;
    if (!Tokens(b, size, &co, t) || (t[0] >> 16) != 5) return false;  // program type 5 = compute
    return BindPoint(b, size, "ParticleBuffer") >= 0 && BindPoint(b, size, "VertexBuffer") >= 0 &&
           RdefHas(b, size, "nAlphaTest") && RdefHas(b, size, "matLookAt");
}

struct Sites {
    int alpha = 0, scale = 0;
};

// alpha: 0..1 multiplier of the vertex colour alpha; scale: multiplier of the quad X / Y size. Either may be 1.
inline bool PatchParticleBuilder(const uint8_t* b, size_t size, float alpha, float scale, std::vector<uint8_t>& out,
                                 Sites* sites = nullptr) {
    using namespace detail;
    if (sites) *sites = Sites{};
    if (!IsParticleBuilder(b, size)) return false;
    if (!(alpha >= 0 && alpha <= 1) || !(scale > 0 && scale <= 4)) return false;
    const bool doA = alpha < 1, doS = scale != 1;
    if (!doA && !doS) return false;
    size_t co;
    std::vector<uint32_t> t;
    if (!Tokens(b, size, &co, t)) return false;
    const int pb = BindPoint(b, size, "ParticleBuffer");
    // pass 1: declarations
    uint32_t temps = UINT32_MAX;
    for (size_t p = 2; p < t.size();) {
        const size_t ln = InsLen(t, p);
        if (!ln) return false;
        const uint32_t op = t[p] & 0x7FF;
        if (op == kDclTemps && ln == 2) temps = t[p + 1];
        if (op == kCall || op == kCallc || op == kLabel) return false;
        p += ln;
    }
    if (temps == UINT32_MAX || temps >= 4096) return false;
    const uint32_t T = temps;
    // pass 2: rewrite
    int16_t field[4096][4];  // (temp, comp) -> field offset K, -1 = unknown
    auto clearAll = [&] { memset(field, 0xFF, sizeof field); };
    clearAll();
    std::vector<uint32_t> o(t.begin(), t.begin() + 2);
    dxbcpatch::detail::Emit e{o};
    Sites s;
    for (size_t p = 2; p < t.size();) {
        const size_t ln = InsLen(t, p);
        const uint32_t op = t[p] & 0x7FF;
        std::vector<uint32_t> ins(t.begin() + p, t.begin() + p + ln);
        p += ln;
        if (op == kDclTemps) {
            ins[1] = temps + 1;
            o.insert(o.end(), ins.begin(), ins.end());
            continue;
        }
        if (IsDecl(op) || op == kCustom) {
            o.insert(o.end(), ins.begin(), ins.end());
            continue;
        }
        o.insert(o.end(), ins.begin(), ins.end());
        switch (op) {
            case kBreak: case kBreakc: case kCase: case kContinue: case kContinuec: case kDefault: case kElse:
            case kEndif: case kEndloop: case kEndswitch: case kLoop: case kSwitch: case kRet: case kRetc:
                clearAll();
                continue;
            default: break;
        }
        // operands
        size_t at[8], len[8];
        int n = 0;
        for (size_t i = FirstOperand(ins.data(), ln); i < ln;) {
            const size_t k = OperandLen(ins.data(), i, ln);
            if (!k || n == 8) return false;
            at[n] = i; len[n] = k; ++n;
            i += k;
        }
        // the address an imad computes: dst temp, one cb source, one immediate source
        int16_t newK[4] = {-1, -1, -1, -1};
        uint32_t imadReg = UINT32_MAX;
        if (op == kImad && n == 4 && PlainTemp(&ins[at[0]], len[0]) && DstMask(ins[at[0]])) {
            int imm = -1, cb = -1;
            for (int j = 1; j < 4; ++j) {
                if (Type(ins[at[j]]) == kImm32 && !(ins[at[j]] >> 31)) imm = j;
                else if (Type(ins[at[j]]) == kCb) cb = j;
            }
            if (imm > 0 && cb > 0) {
                imadReg = ins[at[0] + 1];
                const uint32_t m = DstMask(ins[at[0]]), nc = ins[at[imm]] & 3;
                for (int c = 0; c < 4; ++c) {
                    if (!(m >> c & 1)) continue;
                    const uint32_t v = nc == 1 ? ins[at[imm] + 1] : nc == 2 ? ins[at[imm] + 1 + c] : 0xFFFF;
                    if (v < 0x7FFF) newK[c] = (int16_t)v;
                }
            }
        }
        // a load of a field we scale (looked up before this instruction's own write: `ld_raw r4.y, r4.y, u1`)
        int site = 0;  // 1 = colour, 2 = scale
        uint32_t D = 0;
        int dc = -1;
        if (op == kLdRaw && n == 3) {  // ld_raw rD.c, rA.c, u<pb>
            const uint32_t* d = &ins[at[0]];
            const uint32_t* a = &ins[at[1]];
            const uint32_t* u = &ins[at[2]];
            if (Type(u[0]) == kUav && len[2] >= 2 && ((u[0] >> 20) & 3) == 1 && u[1] == (uint32_t)pb &&
                PlainTemp(a, len[1]) && a[1] < 4096) {
                // the address is read through the swizzle slot of each destination component
                const uint32_t dm = DstMask(d[0]);
                int16_t K = -1;
                bool mixed = false;
                for (int c = 0; c < 4; ++c) {
                    if (!(dm >> c & 1)) continue;
                    const int ac = SrcComp(a[0], c);
                    const int16_t k = ac < 0 ? (int16_t)-1 : field[a[1]][ac];
                    if (K >= 0 && k != K) mixed = true;
                    if (k >= 0) K = k;
                }
                if (doA && K == (int16_t)kColor) site = 1;
                if (doS && (K == (int16_t)kScaleX || K == (int16_t)kScaleY)) site = 2;
                if (site) {
                    if (!PlainTemp(d, len[0]) || mixed) return false;
                    dc = OneBit(dm);
                    if (dc < 0) return false;  // multi-component load of a field we scale: keep the stock kernel
                    D = d[1];
                }
            }
        }
        // forget every temp component this instruction writes
        for (int j = 0; j < n; ++j) {
            const uint32_t tok = ins[at[j]];
            const uint32_t m = DstMask(tok);
            if (Type(tok) == kTemp && m && len[j] == 2 && ((tok >> 20) & 3) == 1 && ((tok >> 22) & 7) == 0) {
                const uint32_t r = ins[at[j] + 1];
                if (r >= 4096) return false;
                for (int c = 0; c < 4; ++c)
                    if (m >> c & 1) field[r][c] = -1;
            }
        }
        if (imadReg != UINT32_MAX && imadReg < 4096)
            for (int c = 0; c < 4; ++c)
                if (newK[c] >= 0) field[imadReg][c] = newK[c];
        if (site == 1) {
            e.Op(kUshr, {DstC(T, 0), SrcC(D, dc), ImmU(24)});
            e.Op(kUtof, {DstC(T, 0), SrcC(T, 0)});
            e.Op(kMul, {DstC(T, 0), SrcC(T, 0), ImmF(alpha)});
            e.Op(kRoundPi, {DstC(T, 0), SrcC(T, 0)});
            e.Op(kFtou, {DstC(T, 0), SrcC(T, 0)});
            e.Op(kBfi, {DstC(D, dc), ImmU(8), ImmU(24), SrcC(T, 0), SrcC(D, dc)});
            ++s.alpha;
        } else if (site == 2) {
            e.Op(kMul, {DstC(D, dc), SrcC(D, dc), ImmF(scale)});
            ++s.scale;
        }
        // our inserted code writes only T (never tracked) and D.c (forgotten above)
    }
    if (doA && !s.alpha) return false;
    if (doS && !s.scale) return false;
    o[1] = (uint32_t)o.size();
    // rebuild the container (as dxbcpatch::Patch)
    const uint32_t csize = Rd(b + co + 4);
    const size_t newChunk = 8 + o.size() * 4, oldEnd = co + 8 + csize;
    out.assign(b, b + co);
    out.resize(co + newChunk);
    memcpy(out.data() + co, b + co, 4);
    Wr(out.data() + co + 4, (uint32_t)(o.size() * 4));
    memcpy(out.data() + co + 8, o.data(), o.size() * 4);
    out.insert(out.end(), b + oldEnd, b + size);
    const int64_t delta = (int64_t)newChunk - (int64_t)(8 + csize);
    const uint32_t nc = Rd(out.data() + 28);
    for (uint32_t i = 0; i < nc; ++i) {
        const uint32_t off = Rd(out.data() + 32 + 4 * i);
        if (off > co) Wr(out.data() + 32 + 4 * i, (uint32_t)(off + delta));
    }
    Wr(out.data() + 24, (uint32_t)out.size());
    dxbcpatch::Checksum(out.data(), out.size(), out.data() + 4);
    if (sites) *sites = s;
    return true;
}

}  // namespace particlepatch
