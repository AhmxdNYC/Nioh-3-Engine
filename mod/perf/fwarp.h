// fwarp.h - [Latency] FrameWarp: native DX12 late camera warp (Mode A: FG off; Mode B: FSR FG-on presentCallback).
// See notes/framewarp-native-192380.md and notes/framewarp-fgon-192430.md.
//
// Default OFF ([Latency] FrameWarp = 0): zero hooks installed, zero callback writes, 100% stock behavior.
//   * Mode 1 (auto FG-off / FG-on):
//       - FG off (Mode A): re-aims the finished back buffer at bottom Present before the overlay draws.
//       - FG on  (Mode B, when FrameWarpFgOn = 1): installs WarpFgPresent into the FFX FG config desc
//         (0x44BB568 / 0x44BB570) from HkProxyPresent. Runs on the "AMD FSR Presenter Thread" for both
//         generated frames (interpolated midpoint pose R_src_mid) and held real frames (R_src), warping
//         to the latest absolute pose (with optional right-stick turn-rate prediction gated off in menus
//         and lock-on). HUD-less color and the R8 UI mask are safely copied on the game queue in
//         HkProxyPresent (ordered before InterpolationFence) into our own ring so HUD and mod OSD stay
//         100% unwarped with zero cross-queue live reads.
//   * Mode 2 (identity diagnostic pass): installs Mode B callback and performs a clean bit-exact copy
//     matching stock FfxFiRecordCompositionPass (0x3780B48) to verify Mode B pacing, states, and telemetry.
#pragma once

#include <d3d12.h>
#include <dxgi1_4.h>
#include <cstdint>

namespace fwarp {

using LogFn = void (*)(const char*, ...);

struct Cfg {
    int mode = 0;            // [Latency] FrameWarp: 0 = off (default), 1 = on (Mode B auto FSR FG), 2 = identity diagnostic
    int fgOn = 1;            // [Latency] FrameWarpFgOn: 1 = allow Mode B when FSR FG is active
    int fgOff = 0;           // [Latency] FrameWarpFgOff: 0 (default) = skip FG-off Mode A (no UI mask; prevents #255 shake)
    int lag = 1;             // [Latency] FrameWarpLag: FG-off logic-to-render tick lag (only when FrameWarpFgOff = 1)
    float maxDeg = 12.f;     // [Latency] FrameWarpMaxDeg: camera-cut threshold (degrees)
    int flip = 0;            // [Latency] FrameWarpFlip: 0 = CamKi right = forward x worldUp, 1 = mirrored
    int logFrames = 300;     // [Latency] FrameWarpLog: proof lines per 30 s window
    int uiSplit = 1;         // [Latency] FrameWarpUiSplit: 1 = game-queue HUD-less + R8 UI mask copy ring
    int predict = 1;         // [Latency] FrameWarpPredict: 1 = online right-stick turn-rate prediction
    int capturePrepare = 0;  // [Latency] FrameWarpCapturePrepare: 0 (default) = no ffxDispatch code hook; 1 = opt-in diagnostic capture
};

void Init(LogFn log, const Cfg& cfg, uintptr_t exeBase);
bool On();
bool NeedsProxyTick();
int Mode();
void SetMode(int mode);
bool IsFgActive();
bool Failed();

// Mode A (FG off): presenting thread before the overlay draw. Records + submits the warp on q.
bool Apply(ID3D12Device* dev, ID3D12CommandQueue* q, IDXGISwapChain3* sc3, int64_t now);

// Mode B (FG on, game thread): called from HkProxyPresent BEFORE original proxy Present.
// Manages FFX presentCallback registration, records pose/frameID, and copies HUD-less + UI mask on gameQ.
void OnProxyPresent(ID3D12Device* dev, ID3D12CommandQueue* gameQ, int64_t now);

// Called on non-proxy Present to disarm/teardown Mode B if FSR FG was turned off without another proxy Present.
void OnBottomPresent();

// Drawing context torn down (swapchain change / resize): release Mode A, copy ring, and Mode B GPU resources.
void Reset();

}  // namespace fwarp
