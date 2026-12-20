// cam_post_calc.h - "Camera effects off" (motion blur / depth of field / bloom), CamKi's own feature since 2.0.28 (was EngineFix's
// ExtraPerf XPOST). Pure parts: the site pattern, the three RenderConfig field overrides and the one-time copy of EngineFix's
// setting. No Windows calls (tests/cam_post_calc_test.cpp). Hook and ini: cam_post.cpp.
//
// Site (any build, byte pattern; checked unique on 3.00.02 / 3.00.01 at +6406EA and v2.02 at +39B7B6):
//   4D 8B C4              mov r8, r12
//   48 8B CD              mov rcx, rbp
//   E8 ?? ?? ?? ??        call ApplyGraphicsSettings          <- CamKi: this call's rel32 goes to its stub (site + 6, 5 bytes)
//   48 8B 06              mov rax, [rsi]
//   48 8B CE              mov rcx, rsi                       (rsi = the frame's RenderConfig S, callee-saved across the call)
//   49 8B 17              mov rdx, [r15]
//   FF 90 B8 04 00 00     call [rax+4B8h]                    <- EngineFix's RCO1 cave (site + 0x14, 6 bytes): a separate range
// The stub calls the original ApplyGraphicsSettings, then CamPostApplyC(rsi). The game refills the three fields inside that call
// every frame (MOTION_BLUR 39B4A4, DEPTH_OF_FIELD, BLOOM on v2.02), so writing right after it is what the renderer reads.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace campost {

constexpr int kLevels = 3;  // 0 = the game, 1 = motion blur + depth of field off, 2 = + bloom off
inline const char* LevelName(int l) { return l == 1 ? "blur + DOF off" : l == 2 ? "+ bloom off" : "game"; }

// pattern: -1 = wildcard
constexpr int kPat[] = {0x4D, 0x8B, 0xC4, 0x48, 0x8B, 0xCD, 0xE8, -1, -1, -1, -1, 0x48, 0x8B, 0x06, 0x48, 0x8B,
                        0xCE, 0x49, 0x8B, 0x17, 0xFF, 0x90, 0xB8, 0x04, 0x00, 0x00};
constexpr size_t kPatLen = sizeof kPat / sizeof kPat[0];
constexpr size_t kCallOff = 6, kCallLen = 5;  // the E8 call inside the pattern

inline bool MatchAt(const uint8_t* p) {
    for (size_t i = 0; i < kPatLen; ++i)
        if (kPat[i] >= 0 && p[i] != (uint8_t)kPat[i]) return false;
    return true;
}
// Offset of the only match in [buf, buf + n), -1 = none, -2 = more than one (never patch an ambiguous site).
inline ptrdiff_t FindUnique(const uint8_t* buf, size_t n) {
    ptrdiff_t at = -1;
    if (n < kPatLen) return -1;
    for (size_t i = 0; i + kPatLen <= n; ++i) {
        if (buf[i] != 0x4D || !MatchAt(buf + i)) continue;
        if (at >= 0) return -2;
        at = (ptrdiff_t)i;
    }
    return at;
}

// One RenderConfig field override: the engine value is the base whenever the field no longer holds what we wrote (the engine
// refilled it); off puts the base back if nobody refilled it since (EngineFix extraperf.cpp Field / Base / Put / Off, same rule).
struct Field {
    uint32_t off;
    bool wrote = false;
    uint32_t last = 0, base = 0;
    uint64_t writes = 0, refills = 0;
};
inline void PutConst(uint8_t* S, Field& f, uint32_t v) {
    uint32_t cur;
    memcpy(&cur, S + f.off, 4);
    if (!f.wrote || cur != f.last) {
        if (f.wrote) ++f.refills;
        f.base = cur;
    }
    memcpy(S + f.off, &v, 4);
    f.last = v;
    f.wrote = true;
    ++f.writes;
}
inline void Off(uint8_t* S, Field& f) {
    if (!f.wrote) return;
    uint32_t cur;
    memcpy(&cur, S + f.off, 4);
    if (cur == f.last) memcpy(S + f.off, &f.base, 4);
    f.wrote = false;
}

struct State {
    Field mb{0x188C};    // LensSimulationMotionBlur2Enable (int; MOTION_BLUR OFF = 0)
    Field dof{0x1700};   // LensSimulationDOFFlag (int; DEPTH_OF_FIELD OFF = 0)
    Field bloom{0x30};   // BloomWeight (float; BLOOM OFF = 0.0)
};
inline void Apply(uint8_t* S, State& st, int level) {
    if (!S) return;
    if (level >= 1) {
        PutConst(S, st.mb, 0);
        PutConst(S, st.dof, 0);
    } else {
        Off(S, st.mb);
        Off(S, st.dof);
    }
    if (level >= 2) PutConst(S, st.bloom, 0);  // 0.0f has all bits 0
    else Off(S, st.bloom);
}

// The one-time copy of EngineFix's setting ([ExtraPerf] XPOST, or the level its Preset gave XPOST: a Preset in the ini won over
// the per-option keys). efPreset / efXpost: the ini values, -1 = key absent. Presets 1..8 = EngineFix's kPresetLv XPOST column
// (game, Optimized with effect visuals, Optimized, Risky, Extreme, Extreme HQ, Handheld Performance, Handheld Balanced, Handheld 60).
inline int FromEngineFix(int efPreset, int efXpost) {
    static const int kPresetPost[9] = {0, 0, 1, 2, 2, 0, 2, 1, 2};
    if (efPreset > 0 && efPreset < 9) return kPresetPost[efPreset];
    return efXpost >= 0 && efXpost < kLevels ? efXpost : 0;
}

}  // namespace campost
