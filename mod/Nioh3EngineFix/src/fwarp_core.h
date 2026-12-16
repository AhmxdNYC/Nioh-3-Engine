// fwarp_core.h - Pure math, pose ring, FG-on midpoint interpolation, right-stick turn-rate predictor,
// gating, and FFX ABI / resource-state conversion for [Latency] FrameWarp.
// Header-only and D3D12-free so both fwarp.cpp and tests/fwarp_test.cpp share the exact same logic.
#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace fwarp {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kRadToDeg = 57.2957795130823208768f;
constexpr float kDegToRad = 0.01745329251994329577f;

// ---- Public ffx-api 3.1 structs (verified in notes/framewarp-fgon-192430.md §1.2 & §2) ------------------------------

constexpr uint64_t kFfxDescTypeFgPrepare = 0x20004ull;
constexpr uint64_t kFfxDescTypeFgPresent = 0x20005ull;
constexpr int32_t kFfxApiReturnOk = 0;

struct FfxApiHeader {
    uint64_t type = 0;
    void* pNext = nullptr;
};
static_assert(sizeof(FfxApiHeader) == 0x10, "FfxApiHeader size");

struct FfxApiResourceDescription {
    uint32_t type = 0;
    uint32_t format = 0;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t depth = 0;
    uint32_t mipCount = 0;
    uint32_t flags = 0;
    uint32_t usage = 0;
};
static_assert(sizeof(FfxApiResourceDescription) == 0x20, "FfxApiResourceDescription size");

struct FfxApiResource {
    void* resource = nullptr;
    FfxApiResourceDescription description{};
    uint32_t state = 0;
    uint32_t pad_ = 0;
};
static_assert(sizeof(FfxApiResource) == 0x30, "FfxApiResource size");

struct FfxCallbackDescFrameGenerationPresent {
    FfxApiHeader header{};                  // +0x00 (type = 0x20005)
    void* device = nullptr;                 // +0x10 ID3D12Device*
    void* commandList = nullptr;            // +0x18 ID3D12GraphicsCommandList* (OPEN, DIRECT, PresentQueue)
    FfxApiResource currentBackBuffer{};     // +0x20 FI output (generated) or real replacement buffer
    FfxApiResource currentUI{};             // +0x50 null in Nioh 3
    FfxApiResource outputSwapChainBuffer{}; // +0x80 real swapchain back buffer (state 0x80 PRESENT)
    bool isGeneratedFrame = false;          // +0xB0
    uint8_t pad_[7] = {};
    uint64_t frameID = 0;                   // +0xB8
};
static_assert(offsetof(FfxCallbackDescFrameGenerationPresent, device) == 0x10, "device offset");
static_assert(offsetof(FfxCallbackDescFrameGenerationPresent, commandList) == 0x18, "commandList offset");
static_assert(offsetof(FfxCallbackDescFrameGenerationPresent, currentBackBuffer) == 0x20, "currentBackBuffer offset");
static_assert(offsetof(FfxCallbackDescFrameGenerationPresent, currentUI) == 0x50, "currentUI offset");
static_assert(offsetof(FfxCallbackDescFrameGenerationPresent, outputSwapChainBuffer) == 0x80, "outputSwapChainBuffer offset");
static_assert(offsetof(FfxCallbackDescFrameGenerationPresent, isGeneratedFrame) == 0xB0, "isGeneratedFrame offset");
static_assert(offsetof(FfxCallbackDescFrameGenerationPresent, frameID) == 0xB8, "frameID offset");

struct FfxDispatchDescFrameGenerationPrepare {
    FfxApiHeader header{};                  // +0x00 (type = 0x20004)
    uint64_t frameID = 0;                   // +0x10
    uint32_t flags = 0;                     // +0x18
    uint32_t pad0_ = 0;
    void* commandList = nullptr;            // +0x20
    uint32_t renderWidth = 0;               // +0x28
    uint32_t renderHeight = 0;              // +0x2C
    float jitterX = 0.f;                    // +0x30
    float jitterY = 0.f;                    // +0x34
    float mvScaleX = 0.f;                   // +0x38
    float mvScaleY = 0.f;                   // +0x3C
    float frameTimeDelta = 0.f;             // +0x40
    bool reset = false;                     // +0x44
    uint8_t pad1_[3] = {};
    float cameraNear = 0.f;                 // +0x48
    float cameraFar = 0.f;                  // +0x4C
    float cameraFovAngleVertical = 0.f;     // +0x50
    float viewSpaceToMetersFactor = 0.f;    // +0x54
    FfxApiResource depth{};                 // +0x58
    FfxApiResource motionVectors{};         // +0x88
};
static_assert(offsetof(FfxDispatchDescFrameGenerationPrepare, frameID) == 0x10, "prep frameID");
static_assert(offsetof(FfxDispatchDescFrameGenerationPrepare, renderWidth) == 0x28, "prep renderWidth");
static_assert(offsetof(FfxDispatchDescFrameGenerationPrepare, jitterX) == 0x30, "prep jitterX");
static_assert(offsetof(FfxDispatchDescFrameGenerationPrepare, mvScaleX) == 0x38, "prep mvScaleX");
static_assert(offsetof(FfxDispatchDescFrameGenerationPrepare, frameTimeDelta) == 0x40, "prep dt");
static_assert(offsetof(FfxDispatchDescFrameGenerationPrepare, cameraNear) == 0x48, "prep near");
static_assert(offsetof(FfxDispatchDescFrameGenerationPrepare, cameraFar) == 0x4C, "prep far");
static_assert(offsetof(FfxDispatchDescFrameGenerationPrepare, cameraFovAngleVertical) == 0x50, "prep fovY");
static_assert(offsetof(FfxDispatchDescFrameGenerationPrepare, depth) == 0x58, "prep depth");
static_assert(offsetof(FfxDispatchDescFrameGenerationPrepare, motionVectors) == 0x88, "prep mv");

// Exact FFX -> D3D12_RESOURCE_STATES mapping decoded from Nioh3.exe 0x3718E70.
inline uint32_t FfxStateToD3D12Bits(uint32_t ffxState) {
    switch (ffxState) {
        case 0x001: return 0x000;  // COMMON
        case 0x002: return 0x008;  // UNORDERED_ACCESS
        case 0x004: return 0x040;  // NON_PIXEL_SHADER_RESOURCE
        case 0x008: return 0x080;  // PIXEL_SHADER_RESOURCE
        case 0x00C: return 0x0C0;  // NON_PIXEL_SHADER_RESOURCE | PIXEL_SHADER_RESOURCE
        case 0x010: return 0x800;  // COPY_SOURCE
        case 0x014: return 0xAC3;  // GENERIC_READ
        case 0x020: return 0x400;  // COPY_DEST
        case 0x040: return 0x200;  // INDIRECT_ARGUMENT
        case 0x080: return 0x000;  // PRESENT
        case 0x100: return 0x004;  // RENDER_TARGET
        default:    return 0x000;  // COMMON
    }
}

// ---- Camera Pose & Basis & Pivot-Plane Homography Math ---------------------------------------------------------------

struct Pose {
    uint32_t tick = 0;
    float eye[3] = {};
    float tgt[3] = {};
    float lens = 0.f;       // vertical FOV in radians (active camera +0x40)
    int64_t at = 0;         // QPC timestamp
    bool lockOn = false;    // active camera +0x4D0 != 0
    bool valid = false;
};

struct Basis {
    float eye[3] = {}, f[3] = {}, r[3] = {}, u[3] = {};
    bool ok = false;
};

inline bool Fin3(const float* v) {
    return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]);
}

inline float Dot3(const float* a, const float* b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

inline float Len3(const float* v) {
    return std::sqrt(Dot3(v, v));
}

inline float Dist3(const float* a, const float* b) {
    const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return Len3(d);
}

inline float WrapAngleDeg(float deg) {
    while (deg > 180.f) deg -= 360.f;
    while (deg < -180.f) deg += 360.f;
    return deg;
}

inline Basis MakeBasis(const Pose& p, int flip = 0) {
    Basis b;
    if (!Fin3(p.eye) || !Fin3(p.tgt)) return b;
    float f[3] = {p.tgt[0] - p.eye[0], p.tgt[1] - p.eye[1], p.tgt[2] - p.eye[2]};
    float len = Len3(f);
    if (!(len > 1e-3f)) return b;
    for (float& x : f) x /= len;
    // right = forward x worldUp (CamKiProbe's CamOffsetRight convention), up = worldUp minus its forward part
    float r[3] = {-f[2], 0.f, f[0]};
    len = std::sqrt(r[0] * r[0] + r[2] * r[2]);
    if (len < 0.01f) return b;  // looking straight up/down
    r[0] /= len;
    r[2] /= len;
    if (flip) {
        r[0] = -r[0];
        r[2] = -r[2];
    }
    float u[3] = {-f[0] * f[1], 1.f - f[1] * f[1], -f[2] * f[1]};
    len = Len3(u);
    if (len < 0.01f) return b;
    for (float& x : u) x /= len;
    std::memcpy(b.eye, p.eye, 12);
    std::memcpy(b.f, f, 12);
    std::memcpy(b.r, r, 12);
    std::memcpy(b.u, u, 12);
    b.ok = true;
    return b;
}

inline float AngleDeg(const Basis& a, const Basis& b) {
    const float c = std::clamp(Dot3(a.f, b.f), -1.f, 1.f);
    return std::acos(c) * kRadToDeg;
}

inline float YawDeg(const Basis& b) {
    return std::atan2(b.f[0], b.f[2]) * kRadToDeg;
}

inline float PitchDeg(const Basis& b) {
    return std::asin(std::clamp(b.f[1], -1.f, 1.f)) * kRadToDeg;
}

// Orbit rotation around pose.tgt preserving boom length and pivot.
inline Pose ApplyYawPitchOrbit(const Pose& base, float dYawDeg, float dPitchDeg) {
    Pose out = base;
    if (!Fin3(base.eye) || !Fin3(base.tgt)) return out;
    const float boomVec[3] = {base.tgt[0] - base.eye[0], base.tgt[1] - base.eye[1], base.tgt[2] - base.eye[2]};
    const float boom = Len3(boomVec);
    if (!(boom > 1e-3f)) return out;
    const float f[3] = {boomVec[0] / boom, boomVec[1] / boom, boomVec[2] / boom};
    const float yaw = std::atan2(f[0], f[2]) + dYawDeg * kDegToRad;
    const float pitch = std::clamp(std::asin(std::clamp(f[1], -1.f, 1.f)) + dPitchDeg * kDegToRad,
                                   -75.f * kDegToRad, 75.f * kDegToRad);
    const float cp = std::cos(pitch);
    const float nf[3] = {cp * std::sin(yaw), std::sin(pitch), cp * std::cos(yaw)};
    out.eye[0] = base.tgt[0] - nf[0] * boom;
    out.eye[1] = base.tgt[1] - nf[1] * boom;
    out.eye[2] = base.tgt[2] - nf[2] * boom;
    return out;
}

// Spherical orbit interpolation between two consecutive real-frame poses (e.g. alpha = 0.5 for FSR FI generated frames).
// Returns valid=false on camera cut (> maxDeg) or degenerate boom vectors.
inline Pose InterpolatePose(const Pose& a, const Pose& b, float alpha, float maxDeg) {
    Pose out{};
    if (!a.valid || !b.valid || !Fin3(a.eye) || !Fin3(a.tgt) || !Fin3(b.eye) || !Fin3(b.tgt)) return out;
    const float va[3] = {a.eye[0] - a.tgt[0], a.eye[1] - a.tgt[1], a.eye[2] - a.tgt[2]};
    const float vb[3] = {b.eye[0] - b.tgt[0], b.eye[1] - b.tgt[1], b.eye[2] - b.tgt[2]};
    const float ra = Len3(va);
    const float rb = Len3(vb);
    if (!(ra > 1e-3f) || !(rb > 1e-3f)) return out;
    const float da[3] = {va[0] / ra, va[1] / ra, va[2] / ra};
    const float db[3] = {vb[0] / rb, vb[1] / rb, vb[2] / rb};
    const float cosT = std::clamp(Dot3(da, db), -1.f, 1.f);
    const float theta = std::acos(cosT);
    if (theta * kRadToDeg > maxDeg) return out;  // camera cut between N-1 and N

    const float t = std::clamp(alpha, 0.f, 1.f);
    float dMid[3];
    if (theta < 1e-4f) {
        for (int i = 0; i < 3; ++i) dMid[i] = (1.f - t) * da[i] + t * db[i];
        const float dl = Len3(dMid);
        if (dl > 1e-6f) for (float& x : dMid) x /= dl;
    } else {
        const float invSin = 1.f / std::sin(theta);
        const float wa = std::sin((1.f - t) * theta) * invSin;
        const float wb = std::sin(t * theta) * invSin;
        for (int i = 0; i < 3; ++i) dMid[i] = wa * da[i] + wb * db[i];
    }
    const float rMid = ra + t * (rb - ra);
    for (int i = 0; i < 3; ++i) {
        out.tgt[i] = a.tgt[i] + t * (b.tgt[i] - a.tgt[i]);
        out.eye[i] = out.tgt[i] + dMid[i] * rMid;
    }
    out.lens = a.lens + t * (b.lens - a.lens);
    out.tick = (t < 0.5f) ? a.tick : b.tick;
    out.at = a.at + (int64_t)((double)(b.at - a.at) * (double)t);
    out.lockOn = a.lockOn || b.lockOn;
    out.valid = true;
    return out;
}

// 40-float constant buffer layout matching the HLSL warp pixel shader.
struct WarpConstants {
    float k[40] = {};
};

enum class WarpDecision : uint8_t {
    kWarp = 0,
    kNoPose,
    kBadLens,
    kGated,     // menu / pause / cutscene / ScreenHold / lock-on
    kDeadzone,  // < 0.05 deg and < 1.0 eye movement
    kCut,       // > maxDeg camera cut
};

struct WarpEval {
    WarpDecision decision = WarpDecision::kNoPose;
    float angleDeg = 0.f;
    float eyeMove = 0.f;
    Basis bs{};
    Basis bd{};
    WarpConstants cb{};
};

constexpr float kIdleAngleDeadzoneDeg = 0.05f;
constexpr float kIdleEyeMoveDeadzone = 1.0f;

// Decide whether to warp src -> dst and pack the 40-float pivot-plane homography constant buffer.
inline WarpEval EvaluateWarp(const Pose& src, const Pose& dst, uint32_t width, uint32_t height,
                             float maxDeg, int flip, bool gated, bool hasUiMask = false, bool useHudless = false) {
    WarpEval ev{};
    if (gated || src.lockOn || dst.lockOn) {
        ev.decision = WarpDecision::kGated;
        return ev;
    }
    if (!src.valid || !dst.valid || width < 64 || height < 64) {
        ev.decision = WarpDecision::kNoPose;
        return ev;
    }
    ev.bs = MakeBasis(src, flip);
    ev.bd = MakeBasis(dst, flip);
    if (!ev.bs.ok || !ev.bd.ok) {
        ev.decision = WarpDecision::kNoPose;
        return ev;
    }
    if (!(src.lens > 0.1f && src.lens < 2.8f)) {
        ev.decision = WarpDecision::kBadLens;
        return ev;
    }
    ev.angleDeg = AngleDeg(ev.bs, ev.bd);
    ev.eyeMove = Dist3(src.eye, dst.eye);
    // Gate strictly on camera rotation (Report #255): pure walking translation must never trigger a planar warp
    // (warping forward/lateral character translation through a single pivot plane zooms/shears the entire frame).
    if (ev.angleDeg < kIdleAngleDeadzoneDeg) {
        ev.decision = WarpDecision::kDeadzone;
        return ev;
    }
    if (ev.angleDeg > maxDeg) {
        ev.decision = WarpDecision::kCut;
        return ev;
    }

    // Subtract player target translation from dst.eye when the camera eye actually moved (Report #255):
    // keeps the player character locked at pivot = src.tgt during orbit turns while eliminating walking zoom/shear.
    float eyeD[3] = {ev.bd.eye[0], ev.bd.eye[1], ev.bd.eye[2]};
    if (ev.eyeMove > 1e-3f) {
        eyeD[0] -= (dst.tgt[0] - src.tgt[0]);
        eyeD[1] -= (dst.tgt[1] - src.tgt[1]);
        eyeD[2] -= (dst.tgt[2] - src.tgt[2]);
    }

    const float tanY = std::tan(src.lens * 0.5f);
    const float tanX = tanY * (float)width / (float)height;
    auto put = [&](int at, const float* v) {
        ev.cb.k[at] = v[0];
        ev.cb.k[at + 1] = v[1];
        ev.cb.k[at + 2] = v[2];
        ev.cb.k[at + 3] = 0.f;
    };
    put(0, eyeD);
    put(4, ev.bd.f);
    put(8, ev.bd.r);
    put(12, ev.bd.u);
    put(16, ev.bs.eye);
    put(20, ev.bs.f);
    put(24, ev.bs.r);
    put(28, ev.bs.u);
    put(32, src.tgt);
    ev.cb.k[36] = tanX;
    ev.cb.k[37] = tanY;
    ev.cb.k[38] = hasUiMask ? 1.f : 0.f;
    ev.cb.k[39] = useHudless ? 1.f : 0.f;
    ev.decision = WarpDecision::kWarp;
    return ev;
}

// CPU reference mirror of the HLSL ps_main pivot-plane homography UV calculation.
inline void EvalPivotPlaneUv(const WarpConstants& w, float u, float v, float& outU, float& outV) {
    const float* eyeD = &w.k[0];
    const float* fD = &w.k[4];
    const float* rD = &w.k[8];
    const float* uD = &w.k[12];
    const float* eyeS = &w.k[16];
    const float* fS = &w.k[20];
    const float* rS = &w.k[24];
    const float* uS = &w.k[28];
    const float* pivot = &w.k[32];
    const float tanX = w.k[36];
    const float tanY = w.k[37];

    const float ndcX = u * 2.f - 1.f;
    const float ndcY = 1.f - v * 2.f;
    const float d[3] = {
        fD[0] + ndcX * tanX * rD[0] + ndcY * tanY * uD[0],
        fD[1] + ndcX * tanX * rD[1] + ndcY * tanY * uD[1],
        fD[2] + ndcX * tanX * rD[2] + ndcY * tanY * uD[2],
    };
    const float den = Dot3(d, fS);
    outU = u;
    outV = v;
    if (den > 1e-4f) {
        const float pToE[3] = {pivot[0] - eyeD[0], pivot[1] - eyeD[1], pivot[2] - eyeD[2]};
        const float t = Dot3(pToE, fS) / den;
        if (t > 0.f) {
            const float vec[3] = {
                eyeD[0] + t * d[0] - eyeS[0],
                eyeD[1] + t * d[1] - eyeS[1],
                eyeD[2] + t * d[2] - eyeS[2],
            };
            const float z = Dot3(vec, fS);
            if (z > 1e-3f) {
                const float sx = Dot3(vec, rS) / (z * tanX);
                const float sy = Dot3(vec, uS) / (z * tanY);
                outU = sx * 0.5f + 0.5f;
                outV = 0.5f - sy * 0.5f;
            }
        }
    }
}

// ---- Lock-Free Pose Ring & FG-on Frame-ID Pose Pairing ---------------------------------------------------------------

constexpr int kPoseRingSize = 32;
constexpr int kFgPoseRingSize = 16;

struct PoseRing {
    Pose poses[kPoseRingSize]{};
    int head = 0;
    int count = 0;

    void Clear() {
        head = 0;
        count = 0;
    }

    void Push(const Pose& p) {
        if (!p.valid) return;
        if (count == 0 || poses[(head + kPoseRingSize - 1) % kPoseRingSize].tick != p.tick) {
            poses[head] = p;
            head = (head + 1) % kPoseRingSize;
            if (count < kPoseRingSize) ++count;
        } else {
            poses[(head + kPoseRingSize - 1) % kPoseRingSize] = p;
        }
    }

    const Pose* Newest() const {
        if (count == 0) return nullptr;
        return &poses[(head + kPoseRingSize - 1) % kPoseRingSize];
    }

    // Newest pose at or before targetTick (handles tick skips cleanly).
    const Pose* FindAtOrBefore(uint32_t targetTick) const {
        for (int i = 0; i < count; ++i) {
            const Pose& p = poses[(head + kPoseRingSize - 1 - i) % kPoseRingSize];
            if ((int32_t)(p.tick - targetTick) <= 0) return &p;
        }
        return nullptr;
    }
};

struct FgFramePoseEntry {
    uint64_t frameID = 0;
    Pose pose{};
    bool valid = false;
};

struct FgFramePoseRing {
    FgFramePoseEntry entries[kFgPoseRingSize]{};
    int head = 0;
    int count = 0;

    void Clear() {
        head = 0;
        count = 0;
    }

    void Push(uint64_t frameID, const Pose& p) {
        if (!p.valid) return;
        // Overwrite if same frameID is already newest
        if (count > 0) {
            FgFramePoseEntry& top = entries[(head + kFgPoseRingSize - 1) % kFgPoseRingSize];
            if (top.valid && top.frameID == frameID) {
                top.pose = p;
                return;
            }
        }
        FgFramePoseEntry& dst = entries[head];
        dst.frameID = frameID;
        dst.pose = p;
        dst.valid = true;
        head = (head + 1) % kFgPoseRingSize;
        if (count < kFgPoseRingSize) ++count;
    }

    // Resolve the source pose R_src for an FSR FG displayed frame:
    //   * isGeneratedFrame == false (held real frame): exact pose P_N for frameID (or newest <= frameID)
    //   * isGeneratedFrame == true  (FI midpoint frame): slerp midpoint InterpolatePose(P_{N-1}, P_N, 0.5)
    bool ResolveSourcePose(uint64_t frameID, bool isGeneratedFrame, float maxDeg, Pose& outSrc) const {
        int idxN = -1;
        for (int i = 0; i < count; ++i) {
            const int slot = (head + kFgPoseRingSize - 1 - i) % kFgPoseRingSize;
            const FgFramePoseEntry& e = entries[slot];
            if (!e.valid) continue;
            if (e.frameID == frameID) {
                idxN = i;
                break;
            }
            if (e.frameID < frameID && idxN < 0) {
                idxN = i;
                break;
            }
        }
        if (idxN < 0) return false;
        const FgFramePoseEntry& cur = entries[(head + kFgPoseRingSize - 1 - idxN) % kFgPoseRingSize];
        if (!isGeneratedFrame) {
            outSrc = cur.pose;
            return outSrc.valid;
        }
        // Generated frame needs the previous real frame P_{N-1} to interpolate the midpoint pose.
        if (idxN + 1 >= count) return false;
        const FgFramePoseEntry& prev = entries[(head + kFgPoseRingSize - 1 - (idxN + 1)) % kFgPoseRingSize];
        if (!prev.valid) return false;
        outSrc = InterpolatePose(prev.pose, cur.pose, 0.5f, maxDeg);
        return outSrc.valid;
    }
};

// ---- Online Right-Stick Turn-Rate Predictor (EWLS Regression + Gating) -----------------------------------------------

struct StickTurnPredictor {
    struct Axis {
        double sxx = 0.0;
        double sxy = 0.0;
        double syy = 0.0;
        double nEff = 0.0;

        void Reset() { sxx = sxy = syy = nEff = 0.0; }

        void Update(double stick, double rateDegPerSec, double decay = 0.94) {
            sxx = sxx * decay + stick * stick;
            sxy = sxy * decay + stick * rateDegPerSec;
            syy = syy * decay + rateDegPerSec * rateDegPerSec;
            nEff = nEff * decay + 1.0;
        }

        double Gain() const { return (sxx > 1e-4) ? (sxy / sxx) : 0.0; }

        double R2() const {
            const double denom = sxx * syy;
            if (denom <= 1e-6) return 0.0;
            return std::clamp((sxy * sxy) / denom, 0.0, 1.0);
        }

        bool Confident(double minSamples = 6.0, double minR2 = 0.65) const {
            if (nEff < minSamples || R2() < minR2) return false;
            const double ag = std::abs(Gain());
            return ag >= 10.0 && ag <= 600.0;
        }
    };

    Axis yaw{};
    Axis pitch{};
    Pose lastPose{};
    bool hasLast = false;

    static constexpr float kStickDeadzone = 0.15f;

    static float NormAxis(int raw) {
        const float f = std::clamp((float)raw / 32767.f, -1.f, 1.f);
        return (std::abs(f) < kStickDeadzone) ? 0.f : f;
    }

    void Reset() {
        yaw.Reset();
        pitch.Reset();
        lastPose = Pose{};
        hasLast = false;
    }

    // Observe a new logic pose paired with right-stick input.
    // Gated inputs (lock-on, menu, cutscene, ScreenHold) never corrupt the fit.
    void Observe(const Pose& cur, float dtSec, int rawRx, int rawRy, bool gated, float maxCutDeg = 12.f) {
        if (!cur.valid || gated || cur.lockOn) {
            hasLast = false;
            return;
        }
        if (!hasLast) {
            lastPose = cur;
            hasLast = true;
            return;
        }
        if (cur.tick == lastPose.tick) return;
        const Pose prev = lastPose;
        lastPose = cur;
        if (!(dtSec > 0.001f && dtSec < 0.25f)) return;

        const Basis bp = MakeBasis(prev, 0);
        const Basis bc = MakeBasis(cur, 0);
        if (!bp.ok || !bc.ok) return;
        if (AngleDeg(bp, bc) > maxCutDeg) return;  // camera cut: do not fit

        const float rx = NormAxis(rawRx);
        const float ry = NormAxis(rawRy);
        const float dYaw = WrapAngleDeg(YawDeg(bc) - YawDeg(bp));
        const float dPitch = PitchDeg(bc) - PitchDeg(bp);

        if (std::abs(rx) >= kStickDeadzone) {
            yaw.Update((double)rx, (double)(dYaw / dtSec));
        }
        if (std::abs(ry) >= kStickDeadzone) {
            pitch.Update((double)ry, (double)(dPitch / dtSec));
        }
    }

    // Predict an absolute target pose from basePose + current right-stick + leadSec.
    // Always non-accumulating; returns basePose unchanged when gated, unconfident, or stick idle.
    Pose Predict(const Pose& basePose, int rawRx, int rawRy, float leadSec, float maxPredDeg, bool gated,
                 bool* outPredicted = nullptr) const {
        if (outPredicted) *outPredicted = false;
        if (!basePose.valid || gated || basePose.lockOn || !(leadSec > 0.f)) return basePose;
        const float rx = NormAxis(rawRx);
        const float ry = NormAxis(rawRy);
        if (rx == 0.f && ry == 0.f) return basePose;

        float dYaw = 0.f;
        float dPitch = 0.f;
        if (rx != 0.f && yaw.Confident()) dYaw = (float)(yaw.Gain() * (double)rx * (double)leadSec);
        if (ry != 0.f && pitch.Confident()) dPitch = (float)(pitch.Gain() * (double)ry * (double)leadSec);

        const float mag = std::sqrt(dYaw * dYaw + dPitch * dPitch);
        if (mag < 0.02f) return basePose;
        const float cap = std::clamp(maxPredDeg, 0.5f, 15.f);
        if (mag > cap) {
            const float s = cap / mag;
            dYaw *= s;
            dPitch *= s;
        }
        if (outPredicted) *outPredicted = true;
        return ApplyYawPitchOrbit(basePose, dYaw, dPitch);
    }
};

// ---- Prepare Metadata Snapshot (from ffxDispatch 0x20004 for future Stage-3 depth-aware warp) ------------------------

struct PrepareMeta {
    uint64_t frameID = 0;
    uint32_t flags = 0;
    uint32_t renderW = 0, renderH = 0;
    float jitterX = 0.f, jitterY = 0.f;
    float mvScaleX = 0.f, mvScaleY = 0.f;
    float dt = 0.f;
    float cameraNear = 0.f, cameraFar = 0.f, fovY = 0.f;
    void* depthResource = nullptr;
    uint32_t depthState = 0, depthW = 0, depthH = 0, depthFmt = 0;
    void* mvResource = nullptr;
    uint32_t mvState = 0, mvW = 0, mvH = 0, mvFmt = 0;
    bool valid = false;
};

// ---- Mode B FFX presentCallback Lifecycle Decision (pure, offline-testable) ------------------------------------------
// Prevents re-injecting WarpFgPresent into 0x44BB568 while FSR FG is paused in menus or tearing down after the user
// switches FRAME_GENERATION away from FSR (2).
enum class FgHookAction : uint8_t {
    kTeardownAll = 0,     // Mode off, faulted, FRAME_GENERATION != 2 (FSR), or g_FfxFgCtx == 0 -> uninstall & free GPU ctx
    kUninstallPaused,     // FSR FG configured (setting == 2, ctx != 0) but paused/no swapchain -> uninstall cb, keep ring
    kArmAndTick,          // FSR FG active & enabled -> install/keep presentCallback + copy HUD-less/UI mask
};

inline FgHookAction DecideFgHookAction(int mode, int fgOnCfg, bool faulted,
                                       int frameGenSetting, bool hasFgCtx,
                                       bool fgEnabledFlag, bool hasSwapChain) {
    if (mode <= 0 || fgOnCfg == 0 || faulted || frameGenSetting != 2 || !hasFgCtx) {
        return FgHookAction::kTeardownAll;
    }
    if (!fgEnabledFlag || !hasSwapChain) {
        return FgHookAction::kUninstallPaused;
    }
    return FgHookAction::kArmAndTick;
}

}  // namespace fwarp
