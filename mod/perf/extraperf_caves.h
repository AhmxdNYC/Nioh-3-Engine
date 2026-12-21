// extraperf_caves.h - the Extra performance asm caves (extraperf.asm) and the data they read (rewrite M5 F12).
// Included by extraperf.h until F3 moves the cave wiring out of dllmain.cpp.
#pragma once
#include <cstddef>
#include <cstdint>

// asm caves (extraperf.asm) and their data
extern "C" {
void caveGiScale();   // GIS1-4: call GiScaleLookup, xmm0 = max(xmm0 * ep_giMul, ep_giMin)
void caveMeshLod();   // EPL1: call ApplyMeshletLodScales(rcx, rdx), then ExtraPerfLodC(rcx)
void caveFxSim();     // EPF1: replaces movss [g_ViewGpuEffectSimFraction], xmm1  (stores xmm1 * ep_fxMul)
void caveParticleSpawn();  // #151195 PAM1: EmitterEmit spawn count x ep_pamMul (floor 1 per emitter, debt in rax)
void caveParticleStore();  // #151195 PAM2: stores that debt in the emitter accumulator instead of the remainder
void caveFxDraw();    // EPF2: replaces movss [g_ViewGpuEffectDrawFraction], xmm2 (stores xmm2 * ep_fxMul)
void caveFxKeepA();  // EPK1-4: XPRT keeps a share of every GPU effect pool (>= 1 group each) instead of dropping later pools
void caveFxKeepB();
void caveFxKeepC();
void caveFxKeepD();
void caveRenderDims();  // XRS1-4: call RenderDimsGet(rcx = out), then ExtraPerfResC(out): {w, h} x ep_resMul
void ExtraPerfResC(uint32_t* dims);
extern uintptr_t ep_resOrig;
extern float ep_resMul;
void caveDrawLimit();   // RDD1-5: xmm0 = GetDrawDistanceLimit() * ep_rdMul
void cavePlaceDist();   // RDP1-10: xmm0 = GetPlaceableDrawDistance() * ep_rdMul
void caveCharLod();     // RDC1: jmp cave, scales xmm8 then repeats comiss/ja
void cavePropDist();    // RDF1: property memcpy, then scale the distance keys in the destination
void* ExtraPerfPropC(void* dst, const void* src, size_t n, uint32_t key);
extern uintptr_t ep_drawOrig, ep_placeOrig, ep_propOrig, ep_charFall, ep_charTake;
extern float ep_rdMul;
void ExtraPerfLodC(uint8_t* obj);
extern uintptr_t ep_giOrig, ep_lodOrig, ep_pSimFrac, ep_pDrawFrac;
extern float ep_giMul, ep_giMin, ep_fxMul;
extern float ep_giLastIn, ep_giLastOut;  // caveGiScale read-back (stats line)
}
