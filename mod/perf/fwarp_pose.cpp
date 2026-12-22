// fwarp_pose.cpp - FrameWarp: reads the game camera and shares its poses between the game and the presenter thread (no locks).
#include "fwarp_internal.h"

namespace fwarp {
namespace {

// ---- Game RVAs (every use goes through Grva() -> rvas.json / rvas_gen.h) ---------------------------------------------
constexpr uint32_t kRvaGameMain    = 0x4759910;  // G: +0x618 game-update tick counter (DLC2 +0x8 shift)
constexpr uint32_t kOffTick        = 0x618;
constexpr uint32_t kRvaCamMgr      = 0x4751490;  // camera manager: +0x40 eye, +0x50 target, +0x08/+0x10 camera list
constexpr uint32_t kOffEye         = 0x40;
constexpr uint32_t kOffTgt         = 0x50;
constexpr uint32_t kOffList        = 0x08;
constexpr uint32_t kOffCamLens     = 0x40;       // active camera lens in radians
constexpr uint32_t kOffCamLockOn   = 0x4D0;      // active camera lock-on byte (CamKiProbe camera.cpp:513)

// ---- Camera pose reader (read-only, SEH-guarded, safe from both game thread and presenter thread) --------------------
bool ReadPoseOnce(Pose& p) {
    p = Pose{};
    uintptr_t G = 0, mgr = 0;
    if (!Rd(g_base + Grva(kRvaGameMain), &G, 8) || G < 0x10000) return false;
    if (!Rd(G + kOffTick, &p.tick, 4)) return false;
    if (!Rd(g_base + Grva(kRvaCamMgr), &mgr, 8) || mgr < 0x10000) return false;
    if (!Rd(mgr + kOffEye, p.eye, 12) || !Rd(mgr + kOffTgt, p.tgt, 12)) return false;
    uintptr_t begin = 0, end = 0, cam = 0;
    if (!Rd(mgr + kOffList, &begin, 8) || !Rd(mgr + kOffList + 8, &end, 8) || end < begin + 8 || end - begin > 0x2000)
        return false;
    if (!Rd(end - 8, &cam, 8) || cam < 0x10000 || !Rd(cam + kOffCamLens, &p.lens, 4)) return false;
    uint8_t lockByte = 0;
    if (Rd(cam + kOffCamLockOn, &lockByte, 1)) p.lockOn = (lockByte != 0);
    if (!Fin3(p.eye) || !Fin3(p.tgt) || !std::isfinite(p.lens)) return false;
    p.valid = true;
    return true;
}
}  // namespace

// Consistency retry for cross-thread live camera reads on the presenter thread.
bool ReadPose(Pose& p, int64_t now) {
    for (int tries = 0; tries < 2; ++tries) {
        if (!ReadPoseOnce(p)) return false;
        uintptr_t G = 0;
        uint32_t tick2 = 0;
        if (Rd(g_base + Grva(kRvaGameMain), &G, 8) && G >= 0x10000 && Rd(G + kOffTick, &tick2, 4) && tick2 == p.tick) {
            p.at = now;
            return true;
        }
    }
    p.at = now;
    return p.valid;
}

// Gate off warp & stick regression in menus, pause, loading, cutscenes, and player control-off screens.
bool IsGatedOff() {
    return menulink::WarpOff();  // unknown = gated: the frame is passed on unchanged
}

SharedPoseState g_shared;

bool SharedReadForFg(uint64_t frameID, bool isGeneratedFrame, float maxDeg, FgPoseSnapshot& out) {
    for (int attempt = 0; attempt < 4; ++attempt) {
        const uint64_t s1 = g_shared.seq.load(std::memory_order_acquire);
        if (s1 & 1ull) continue;  // writer active; retry without blocking
        FgPoseSnapshot tmp{};
        tmp.haveSrc = g_shared.fgRing.ResolveSourcePose(frameID, isGeneratedFrame, maxDeg, tmp.src);
        if (const Pose* n = g_shared.ring.Newest()) {
            tmp.newest = *n;
            tmp.haveNewest = n->valid;
        }
        tmp.predictor = g_shared.predictor;
        tmp.avgRealFrameSec = g_shared.avgRealFrameSec;
        std::atomic_thread_fence(std::memory_order_acquire);
        const uint64_t s2 = g_shared.seq.load(std::memory_order_acquire);
        if (s1 == s2) {
            out = tmp;
            return true;
        }
    }
    return false;
}

}  // namespace fwarp
