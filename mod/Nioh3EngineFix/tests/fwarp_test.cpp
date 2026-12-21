// fwarp_test.cpp - Offline unit tests for [Latency] FrameWarp (Mode A + Mode B math, pose ring, midpoint slerp,
// right-stick turn-rate predictor, gating, and FFX state conversion). Zero D3D12 or live game dependency.
#include "../../perf/fwarp_core.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace fwarp;

static int g_fails = 0;

#define CHECK(cond, ...)                                                               \
    do {                                                                               \
        if (!(cond)) {                                                                 \
            std::fprintf(stderr, "FAIL [%s:%d]: " #cond " | ", __FILE__, __LINE__);    \
            std::fprintf(stderr, __VA_ARGS__);                                         \
            std::fprintf(stderr, "\n");                                                \
            ++g_fails;                                                                 \
        }                                                                              \
    } while (0)

static Pose MakeOrbitPose(uint32_t tick, float yawDeg, float pitchDeg, float boom = 350.f,
                          float px = 100.f, float py = 50.f, float pz = -200.f, float lensRad = 0.8290314f,
                          bool lockOn = false) {
    Pose p{};
    p.tick = tick;
    p.tgt[0] = px;
    p.tgt[1] = py;
    p.tgt[2] = pz;
    const float yr = yawDeg * kDegToRad;
    const float pr = pitchDeg * kDegToRad;
    const float cp = std::cos(pr);
    const float f[3] = {cp * std::sin(yr), std::sin(pr), cp * std::cos(yr)};
    p.eye[0] = px - f[0] * boom;
    p.eye[1] = py - f[1] * boom;
    p.eye[2] = pz - f[2] * boom;
    p.lens = lensRad;
    p.at = (int64_t)tick * 166667ll;
    p.lockOn = lockOn;
    p.valid = true;
    return p;
}

static void TestHomographyIdentityAndPivot() {
    // 1. Identity: identical src and dst -> exact UV across 5x5 grid (force bypass deadzone by building constants directly)
    const Pose src = MakeOrbitPose(10, 25.f, -10.f);
    const Pose dstSame = src;
    const WarpEval evDead = EvaluateWarp(src, dstSame, 2560, 1440, 12.f, 0, false);
    CHECK(evDead.decision == WarpDecision::kDeadzone, "identical pose must hit deadzone, got %d", (int)evDead.decision);

    // Manually pack identical src/dst into WarpConstants and verify exact UV identity
    const Basis bs = MakeBasis(src, 0);
    WarpConstants idCb{};
    const float tanY = std::tan(src.lens * 0.5f);
    const float tanX = tanY * (2560.f / 1440.f);
    auto put = [&](int at, const float* v) { idCb.k[at] = v[0]; idCb.k[at + 1] = v[1]; idCb.k[at + 2] = v[2]; };
    put(0, bs.eye); put(4, bs.f); put(8, bs.r); put(12, bs.u);
    put(16, bs.eye); put(20, bs.f); put(24, bs.r); put(28, bs.u);
    put(32, src.tgt);
    idCb.k[36] = tanX; idCb.k[37] = tanY;
    for (int iy = 0; iy <= 4; ++iy) {
        for (int ix = 0; ix <= 4; ++ix) {
            const float u = ix * 0.25f, v = iy * 0.25f;
            float ou = 0.f, ov = 0.f;
            EvalPivotPlaneUv(idCb, u, v, ou, ov);
            CHECK(std::abs(ou - u) < 1e-4f && std::abs(ov - v) < 1e-4f,
                  "identity UV mismatch at (%.2f,%.2f) -> (%.5f,%.5f)", u, v, ou, ov);
        }
    }

    // 2. Player-pivot invariance: orbiting yaw +5 deg and pitch +3 deg around the same pivot keeps center (0.5, 0.5) fixed!
    const Pose dstOrbit = MakeOrbitPose(11, 30.f, -7.f);
    const WarpEval ev = EvaluateWarp(src, dstOrbit, 2560, 1440, 12.f, 0, false);
    CHECK(ev.decision == WarpDecision::kWarp, "orbit 5 deg should warp, got %d", (int)ev.decision);
    CHECK(std::abs(ev.angleDeg - AngleDeg(MakeBasis(src, 0), MakeBasis(dstOrbit, 0))) < 1e-4f, "angle mismatch");
    float cu = 0.f, cv = 0.f;
    EvalPivotPlaneUv(ev.cb, 0.5f, 0.5f, cu, cv);
    CHECK(std::abs(cu - 0.5f) < 1e-5f && std::abs(cv - 0.5f) < 1e-5f,
          "pivot center must remain invariant under orbit: got (%.6f, %.6f)", cu, cv);

    // 3. Yaw/pitch direction + flip symmetry
    // Pure yaw +4 deg (turning right in +X/+Z convention where right = (-fz, 0, fx) -> check horizontal parallax at a point
    // behind the pivot plane? Note: on the pivot plane itself, turning the orbit camera around the pivot changes perspective
    // foreshortening symmetrically; verify pure rotation around eye = far scenery direction too!)
    Pose rotSrc = MakeOrbitPose(20, 0.f, 0.f, 350.f);
    Pose rotDst = rotSrc;
    // Rotate dst forward +4 deg around dst.eye (keeping eye fixed, moving tgt) so pivot plane is in front of both eyes
    const float yr = 4.f * kDegToRad;
    rotDst.tgt[0] = rotDst.eye[0] + std::sin(yr) * 350.f;
    rotDst.tgt[1] = rotDst.eye[1];
    rotDst.tgt[2] = rotDst.eye[2] + std::cos(yr) * 350.f;
    const WarpEval evYaw0 = EvaluateWarp(rotSrc, rotDst, 1920, 1080, 12.f, 0, false);
    const WarpEval evYaw1 = EvaluateWarp(rotSrc, rotDst, 1920, 1080, 12.f, 1, false);
    CHECK(evYaw0.decision == WarpDecision::kWarp && evYaw1.decision == WarpDecision::kWarp, "pure yaw warp");
    float u0 = 0.f, v0 = 0.f, u1 = 0.f, v1 = 0.f;
    EvalPivotPlaneUv(evYaw0.cb, 0.5f, 0.5f, u0, v0);
    EvalPivotPlaneUv(evYaw1.cb, 0.5f, 0.5f, u1, v1);
    // Flip=0 vs Flip=1 must produce exact opposite horizontal shift around 0.5
    CHECK(std::abs((u0 - 0.5f) + (u1 - 0.5f)) < 1e-5f && std::abs(u0 - 0.5f) > 0.03f,
          "flip must mirror horizontal yaw shift: u0=%.5f u1=%.5f", u0, u1);
    CHECK(std::abs(v0 - 0.5f) < 1e-5f, "pure yaw should not shift v: v0=%.5f", v0);

    // Pure pitch +3 deg around fixed eye: dst looks higher (+Y), so center of dst sees upper part of src (v < 0.5)
    Pose pitchDst = rotSrc;
    const float pr = 3.f * kDegToRad;
    pitchDst.tgt[0] = pitchDst.eye[0];
    pitchDst.tgt[1] = pitchDst.eye[1] + std::sin(pr) * 350.f;
    pitchDst.tgt[2] = pitchDst.eye[2] + std::cos(pr) * 350.f;
    const WarpEval evPitch = EvaluateWarp(rotSrc, pitchDst, 1920, 1080, 12.f, 0, false);
    CHECK(evPitch.decision == WarpDecision::kWarp, "pure pitch warp");
    float pu = 0.f, pv = 0.f;
    EvalPivotPlaneUv(evPitch.cb, 0.5f, 0.5f, pu, pv);
    CHECK(pv < 0.47f && std::abs(pu - 0.5f) < 1e-5f, "pitching up should sample higher in src (v < 0.5): got (%.5f, %.5f)", pu, pv);
}

static void TestThresholdsAndGating() {
    const Pose base = MakeOrbitPose(100, 0.f, 0.f);
    // Idle jitter deadzone: 0.03 deg (tiny angle, tiny eye move on boom=10 -> move ~0.005)
    const Pose tiny = MakeOrbitPose(101, 0.03f, 0.f, 10.f);
    const Pose baseSmallBoom = MakeOrbitPose(100, 0.f, 0.f, 10.f);
    CHECK(EvaluateWarp(baseSmallBoom, tiny, 2560, 1440, 12.f, 0, false).decision == WarpDecision::kDeadzone,
          "0.03 deg idle jitter must be suppressed by 0.05 deg deadzone");

    // Just above deadzone: 0.10 deg -> warps
    const Pose smallTurn = MakeOrbitPose(101, 0.10f, 0.f, 10.f);
    CHECK(EvaluateWarp(baseSmallBoom, smallTurn, 2560, 1440, 12.f, 0, false).decision == WarpDecision::kWarp,
          "0.10 deg turn should warp");

    // Camera cut > FrameWarpMaxDeg (12.0 deg)
    const Pose cut = MakeOrbitPose(101, 15.f, 0.f);
    CHECK(EvaluateWarp(base, cut, 2560, 1440, 12.f, 0, false).decision == WarpDecision::kCut,
          "15 deg jump must be rejected as cut (max 12 deg)");
    const Pose underCut = MakeOrbitPose(101, 11.5f, 0.f);
    CHECK(EvaluateWarp(base, underCut, 2560, 1440, 12.f, 0, false).decision == WarpDecision::kWarp,
          "11.5 deg jump must pass (max 12 deg)");

    // Bad lens
    Pose badLens = base;
    badLens.lens = 0.05f;
    CHECK(EvaluateWarp(badLens, underCut, 2560, 1440, 12.f, 0, false).decision == WarpDecision::kBadLens,
          "lens 0.05 rad must be rejected");
    badLens.lens = 3.1f;
    CHECK(EvaluateWarp(badLens, underCut, 2560, 1440, 12.f, 0, false).decision == WarpDecision::kBadLens,
          "lens 3.1 rad must be rejected");

    // Gated (menu/cutscene/ScreenHold) and Lock-on
    CHECK(EvaluateWarp(base, underCut, 2560, 1440, 12.f, 0, true).decision == WarpDecision::kGated,
          "gated=true must skip warp");
    const Pose lockDst = MakeOrbitPose(101, 5.f, 0.f, 350.f, 100.f, 50.f, -200.f, 0.829f, true);
    CHECK(EvaluateWarp(base, lockDst, 2560, 1440, 12.f, 0, false).decision == WarpDecision::kGated,
          "lock-on active must skip warp");
}

static void TestPoseRingAndFgMidpoint() {
    // 1. PoseRing tick-skip pairing & wraparound
    PoseRing ring{};
    for (uint32_t i = 0; i < 40; ++i) {
        // Push even ticks only (simulating 1 skipped tick per present)
        ring.Push(MakeOrbitPose(i * 2, (float)i * 0.5f, 0.f));
    }
    const Pose* newest = ring.Newest();
    CHECK(newest && newest->tick == 78, "newest tick should be 78");
    // Looking for tick 77 (skipped) must return newest older pose = 76
    const Pose* p77 = ring.FindAtOrBefore(77);
    CHECK(p77 && p77->tick == 76, "FindAtOrBefore(77) must return tick 76, got %u", p77 ? p77->tick : 0);
    // Old evicted tick (tick 0) must return nullptr
    CHECK(ring.FindAtOrBefore(0) == nullptr, "evicted tick 0 must return nullptr");

    // 2. FG-on FgFramePoseRing: generated frame -> exact slerped midpoint R_src_mid; held real frame -> exact R_src
    FgFramePoseRing fgRing{};
    const Pose p10 = MakeOrbitPose(100, 10.f, 0.f, 350.f);
    const Pose p11 = MakeOrbitPose(101, 14.f, 0.f, 350.f);
    const Pose p12 = MakeOrbitPose(102, 18.f, 0.f, 350.f);
    fgRing.Push(10, p10);
    fgRing.Push(11, p11);
    fgRing.Push(12, p12);

    Pose srcGen{}, srcReal{};
    CHECK(fgRing.ResolveSourcePose(11, true, 12.f, srcGen), "frame 11 generated must resolve midpoint");
    CHECK(fgRing.ResolveSourcePose(11, false, 12.f, srcReal), "frame 11 real must resolve exact pose");

    const Basis bGen = MakeBasis(srcGen, 0);
    const Basis bReal = MakeBasis(srcReal, 0);
    CHECK(std::abs(YawDeg(bGen) - 12.f) < 1e-4f, "generated midpoint yaw must be 12.0 deg, got %.5f", YawDeg(bGen));
    CHECK(std::abs(YawDeg(bReal) - 14.f) < 1e-4f, "real frame yaw must be 14.0 deg, got %.5f", YawDeg(bReal));

    // Boom radius must be preserved by spherical orbit interpolation (no chord shrinkage!)
    const float boomGen = Dist3(srcGen.eye, srcGen.tgt);
    CHECK(std::abs(boomGen - 350.f) < 1e-3f, "slerp midpoint must preserve boom radius 350.0, got %.4f", boomGen);

    // 3. No delta accumulation: when live pose catches up to real frame 12 (yaw=18), real frame 12 warp angle collapses to 0!
    Pose srcReal12{};
    CHECK(fgRing.ResolveSourcePose(12, false, 12.f, srcReal12), "frame 12 real must resolve");
    const WarpEval evCaughtUp = EvaluateWarp(srcReal12, p12, 2560, 1440, 12.f, 0, false);
    CHECK(evCaughtUp.decision == WarpDecision::kDeadzone && evCaughtUp.angleDeg < 1e-4f,
          "caught-up real frame must have 0 warp delta (no accumulation), got %.5f", evCaughtUp.angleDeg);

    // 4. Camera cut between frame 12 (18 deg) and frame 13 (45 deg) rejects generated midpoint
    fgRing.Push(13, MakeOrbitPose(103, 45.f, 0.f, 350.f));
    Pose srcCut{};
    CHECK(!fgRing.ResolveSourcePose(13, true, 12.f, srcCut), "cut between N-1 and N must reject generated midpoint");
}

static void TestStickTurnPredictorAndGating() {
    // 1. Learn steady positive yaw gain (+180 deg/s) and pitch gain (+90 deg/s)
    StickTurnPredictor pred{};
    const float dt = 1.f / 60.f;
    float yaw = 0.f, pitch = 0.f;
    const int rxFull = 16384;   // ~0.5 stick
    const int ryFull = -16384;  // ~-0.5 stick
    for (uint32_t t = 0; t < 20; ++t) {
        const Pose p = MakeOrbitPose(t, yaw, pitch);
        pred.Observe(p, dt, rxFull, ryFull, false, 12.f);
        yaw += 180.f * ((float)rxFull / 32767.f) * dt;
        pitch += 90.f * ((float)ryFull / 32767.f) * dt;
    }
    CHECK(pred.yaw.Confident(), "yaw predictor should be confident after 20 clean ticks (n=%.1f R2=%.3f gain=%.1f)",
          pred.yaw.nEff, pred.yaw.R2(), pred.yaw.Gain());
    CHECK(pred.pitch.Confident(), "pitch predictor should be confident after 20 clean ticks (n=%.1f R2=%.3f gain=%.1f)",
          pred.pitch.nEff, pred.pitch.R2(), pred.pitch.Gain());
    CHECK(std::abs(pred.yaw.Gain() - 180.f) < 1.0, "expected yaw gain ~180 deg/s, got %.2f", pred.yaw.Gain());
    CHECK(std::abs(pred.pitch.Gain() - 90.f) < 1.0, "expected pitch gain ~90 deg/s, got %.2f", pred.pitch.Gain());

    // Predict 0.01s ahead at stick 0.5 -> +0.9 deg yaw, -0.45 deg pitch
    const Pose base = MakeOrbitPose(50, 20.f, 5.f);
    bool didPred = false;
    const Pose pOut = pred.Predict(base, rxFull, ryFull, 0.01f, 6.f, false, &didPred);
    CHECK(didPred, "confident ungated stick should predict");
    const float dYaw = WrapAngleDeg(YawDeg(MakeBasis(pOut, 0)) - YawDeg(MakeBasis(base, 0)));
    const float dPitch = PitchDeg(MakeBasis(pOut, 0)) - PitchDeg(MakeBasis(base, 0));
    CHECK(std::abs(dYaw - 0.9f) < 0.05f, "expected predicted dYaw ~0.9 deg, got %.4f", dYaw);
    CHECK(std::abs(dPitch + 0.45f) < 0.05f, "expected predicted dPitch ~-0.45 deg, got %.4f", dPitch);

    // Non-accumulating: calling Predict twice on same base returns identical result
    const Pose pOut2 = pred.Predict(base, rxFull, ryFull, 0.01f, 6.f, false, &didPred);
    CHECK(Dist3(pOut.eye, pOut2.eye) < 1e-5f, "Predict must never accumulate state across calls");

    // Clamp check: huge leadSec must clamp total predicted angle to maxPredDeg (3.0 deg)
    const Pose pClamped = pred.Predict(base, 32767, 0, 0.1f, 3.0f, false, &didPred);
    const float clampedAng = AngleDeg(MakeBasis(base, 0), MakeBasis(pClamped, 0));
    CHECK(didPred && clampedAng <= 3.05f && clampedAng >= 2.95f, "prediction must clamp to 3.0 deg, got %.3f", clampedAng);

    // Deadzone check: tiny stick (< 0.15) produces zero prediction
    const Pose pDz = pred.Predict(base, 2000, -2000, 0.01f, 6.f, false, &didPred);
    CHECK(!didPred && Dist3(base.eye, pDz.eye) == 0.f, "stick inside deadzone must not predict");

    // Menu / cutscene gating: gated=true returns exact base pose
    const Pose pMenu = pred.Predict(base, 32767, 0, 0.01f, 6.f, true, &didPred);
    CHECK(!didPred && Dist3(base.eye, pMenu.eye) == 0.f, "menu/cutscene gate must disable prediction");

    // Lock-on gating: lockOn=true refuses to predict AND refuses to corrupt learned gain during wild lock-on snaps
    const Pose baseLock = MakeOrbitPose(50, 20.f, 5.f, 350.f, 100.f, 50.f, -200.f, 0.829f, true);
    const Pose pLock = pred.Predict(baseLock, 32767, 0, 0.01f, 6.f, false, &didPred);
    CHECK(!didPred && Dist3(baseLock.eye, pLock.eye) == 0.f, "lock-on must disable prediction");
    const double gainBefore = pred.yaw.Gain();
    for (uint32_t t = 60; t < 75; ++t) {
        // Wild camera movement while locked on and stick pointing opposite way
        pred.Observe(MakeOrbitPose(t, (float)(t * 5), 0.f, 350.f, 100.f, 50.f, -200.f, 0.829f, true), dt, -32767, 0, false, 12.f);
    }
    CHECK(std::abs(pred.yaw.Gain() - gainBefore) < 1e-9, "lock-on observations must never corrupt predictor gain");

    // Inverted camera test: learns negative gain (-150 deg/s) automatically!
    StickTurnPredictor inv{};
    yaw = 0.f;
    for (uint32_t t = 0; t < 20; ++t) {
        inv.Observe(MakeOrbitPose(t, yaw, 0.f), dt, 24576, 0, false, 12.f);
        yaw += -150.f * (24576.f / 32767.f) * dt;
    }
    CHECK(inv.yaw.Confident() && std::abs(inv.yaw.Gain() + 150.f) < 1.0,
          "inverted camera must learn negative gain ~-150 deg/s, got %.2f", inv.yaw.Gain());
}

static void TestFfxStateTable() {
    // Exact verification against Nioh3.exe 0x3718E70 disassembly
    CHECK(FfxStateToD3D12Bits(0x001) == 0x000, "COMMON");
    CHECK(FfxStateToD3D12Bits(0x002) == 0x008, "UAV");
    CHECK(FfxStateToD3D12Bits(0x004) == 0x040, "COMPUTE_READ");
    CHECK(FfxStateToD3D12Bits(0x008) == 0x080, "PIXEL_READ");
    CHECK(FfxStateToD3D12Bits(0x00C) == 0x0C0, "PIXEL_COMPUTE_READ");
    CHECK(FfxStateToD3D12Bits(0x010) == 0x800, "COPY_SRC");
    CHECK(FfxStateToD3D12Bits(0x014) == 0xAC3, "GENERIC_READ");
    CHECK(FfxStateToD3D12Bits(0x020) == 0x400, "COPY_DEST");
    CHECK(FfxStateToD3D12Bits(0x040) == 0x200, "INDIRECT_ARG");
    CHECK(FfxStateToD3D12Bits(0x080) == 0x000, "PRESENT");
    CHECK(FfxStateToD3D12Bits(0x100) == 0x004, "RENDER_TARGET");
    CHECK(FfxStateToD3D12Bits(0x999) == 0x000, "unknown defaults to COMMON");
}

static void TestWalkingNoZoomOrShake() {
    // Report #255 regression test: pure walking translation (eye + tgt shift by +25/+3/-18, 0 deg rotation)
    // must hit deadzone (no zoom/shear warp).
    const Pose src = MakeOrbitPose(200, 30.f, -5.f, 350.f, 100.f, 50.f, -200.f);
    const Pose walkOnly = MakeOrbitPose(201, 30.f, -5.f, 350.f, 125.f, 53.f, -218.f);
    const WarpEval evWalk = EvaluateWarp(src, walkOnly, 1920, 1080, 12.f, 0, false);
    CHECK(evWalk.decision == WarpDecision::kDeadzone,
          "pure walking translation must not trigger warp (Report #255), got %d", (int)evWalk.decision);

    // Running + turning (+3 deg yaw): UVs must match standing still + turning (+3 deg yaw) with zero walking zoom!
    const Pose standTurn = MakeOrbitPose(201, 33.f, -5.f, 350.f, 100.f, 50.f, -200.f);
    const Pose runTurn = MakeOrbitPose(201, 33.f, -5.f, 350.f, 125.f, 53.f, -218.f);
    const WarpEval evStand = EvaluateWarp(src, standTurn, 1920, 1080, 12.f, 0, false);
    const WarpEval evRun = EvaluateWarp(src, runTurn, 1920, 1080, 12.f, 0, false);
    CHECK(evStand.decision == WarpDecision::kWarp && evRun.decision == WarpDecision::kWarp, "run+turn should warp");
    for (int iy = 0; iy <= 4; ++iy) {
        for (int ix = 0; ix <= 4; ++ix) {
            const float u = ix * 0.25f, v = iy * 0.25f;
            float su = 0.f, sv = 0.f, ru = 0.f, rv = 0.f;
            EvalPivotPlaneUv(evStand.cb, u, v, su, sv);
            EvalPivotPlaneUv(evRun.cb, u, v, ru, rv);
            CHECK(std::abs(su - ru) < 1e-4f && std::abs(sv - rv) < 1e-4f,
                  "running+turning must match standing+turning with zero walking zoom at (%.2f,%.2f): (%.5f,%.5f) vs (%.5f,%.5f)",
                  u, v, su, sv, ru, rv);
        }
    }
}

static void TestFgHookLifecycle() {
    // Active FSR FG gameplay: mode=1, fgOn=1, !faulted, setting=2 (FSR), hasFgCtx=true, fgEnabled=true, hasSwapChain=true
    CHECK(DecideFgHookAction(1, 1, false, 2, true, true, true) == FgHookAction::kArmAndTick,
          "active FSR FG gameplay must arm and tick");
    CHECK(DecideFgHookAction(2, 1, false, 2, true, true, true) == FgHookAction::kArmAndTick,
          "mode=2 identity diagnostic with active FSR FG must arm and tick");

    // Step-5 regression: user turns FSR FG OFF (setting=0) while g_FfxFgCtx is STILL non-null -> MUST teardown, never re-inject!
    CHECK(DecideFgHookAction(1, 1, false, 0, true, false, true) == FgHookAction::kTeardownAll,
          "FRAME_GENERATION=0 with live g_FfxFgCtx must immediately teardown (never re-inject presentCallback)");
    CHECK(DecideFgHookAction(1, 1, false, 0, true, true, true) == FgHookAction::kTeardownAll,
          "FRAME_GENERATION=0 even if fgEnabled byte still 1 must immediately teardown");

    // Switching to DLSS-G (1) or XeSS-FG (3) must also teardown FSR Mode B hook
    CHECK(DecideFgHookAction(1, 1, false, 1, true, true, true) == FgHookAction::kTeardownAll,
          "DLSS-G (setting=1) must teardown FSR Mode B");
    CHECK(DecideFgHookAction(1, 1, false, 3, true, true, true) == FgHookAction::kTeardownAll,
          "XeSS-FG (setting=3) must teardown FSR Mode B");

    // Pause / Options menu while FSR FG is still configured (setting=2, ctx!=0, fgEnabled=0) -> uninstall cb, keep ring
    CHECK(DecideFgHookAction(1, 1, false, 2, true, false, true) == FgHookAction::kUninstallPaused,
          "FSR FG paused in Options menu must uninstall presentCallback before user can toggle FG off");
    CHECK(DecideFgHookAction(1, 1, false, 2, true, true, false) == FgHookAction::kUninstallPaused,
          "missing swapchain during reset must uninstall presentCallback");

    // Mode off, fgOn off, faulted, or null ctx -> teardown
    CHECK(DecideFgHookAction(0, 1, false, 2, true, true, true) == FgHookAction::kTeardownAll, "mode=0 -> teardown");
    CHECK(DecideFgHookAction(1, 0, false, 2, true, true, true) == FgHookAction::kTeardownAll, "fgOn=0 -> teardown");
    CHECK(DecideFgHookAction(1, 1, true,  2, true, true, true) == FgHookAction::kTeardownAll, "faulted -> teardown");
    CHECK(DecideFgHookAction(1, 1, false, 2, false, true, true) == FgHookAction::kTeardownAll, "null ctx -> teardown");
}

int main() {
    TestHomographyIdentityAndPivot();
    TestThresholdsAndGating();
    TestPoseRingAndFgMidpoint();
    TestStickTurnPredictorAndGating();
    TestFfxStateTable();
    TestWalkingNoZoomOrShake();
    TestFgHookLifecycle();
    if (g_fails == 0) {
        std::printf("ALL PASSED: fwarp_test (homography, pivot invariance, pose ring, FG midpoint slerp, stick predictor, FFX states, walking no-zoom, FG lifecycle)\n");
        return 0;
    }
    std::fprintf(stderr, "FAILED: %d check(s)\n", g_fails);
    return 1;
}
