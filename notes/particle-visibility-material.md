# Particle visibility: where effect colour / alpha / size can be scaled (RE notes, 2026-12-18)

Static analysis only (3.00.02 dump; day1 has the same shaders). Nothing here ships yet.

## What does NOT work
- `EffectColorScaler` (RenderConfig S+0x19AC float4) reaches only effect materials compiled with the `FxColorScale`
  option (4 shader archives). Many effects ignore it (user: Ki Pulse not dimmed).
- D3D12 blend-factor twins: effect pipelines are identifiable (shader digests of `shader_dx12\0x5f066893.file`,
  ~950 journaled effect PSOs), but ~95 % blend with SRC_ALPHA (SA/ISA 565, SA/1 260, SA/1 revsub 80). A blend factor
  cannot express alpha x level; only ~30 `ONE/x` PSOs could be dimmed exactly.
- `gColorScaleParams` is in the engine's shader-constant table (0x3CDA830 entry 28) next to `gVfogInfo` /
  `gCalcVolumeFactor` / `gColorScaleAtEnd`: a fog colour scale, not the per-effect colour. `vColorScale` /
  `vEffPB2AleScl` have no code reference (string or the engine's name hash h = h*27 + c): they come from effect data.

## Lead: the GPU particle vertex builders (exe-embedded cs_5_0, DXBC, patchable like the [Look] composite)
GPU particles are simulated in a byte-address `ParticleBuffer` (SoA: field at nMaxParticleNum * K + id * 4) and turned
into vertices by 4 compute kernels embedded in Nioh3.exe (3.00.02 file offsets):
  0x42DAFF0 (36656 B, $Globals clrSpriteNormal / nAlphaTest / matW2C / vecCameraClipScale / matLookAt)
  0x42E3F20 (27872 B, clrSpriteNormal / Tangent / VolumeNormal[4] / Dir[2] / nAlphaTest)
  0x42EAC00 (7280 B,  nMaxParticleNum / nIndirectOffset / nInstanceNum / nAlphaTest / vecBounding / matW2C / matLookAt)
  0x42EC870 (43312 B, nAlphaTest at +8)
Each reads ParticleBuffer (u1) and writes 64-byte vertices to VertexBuffer (u0). In 0x42EAC00:
  * scale: fields K = 52 / 56 / 60 (r0.x / r0.z / r0.w) multiply the three axis rows of the 3x4 sprite matrix just
    before the first three store_raw: scaling them there = particle SIZE.
  * alpha: field K = 48, top byte (ushr 24); `movc r6.x, flag8, l(255), alpha`; `nAlphaTest && alpha == 0 -> ret`
    confirms it is alpha. It is packed into the 4th uint4 (r0.y = ... + alpha << 16 ...). Scaling the byte = OPACITY
    for every blend mode, provided the effect PS multiplies by vertex alpha (to be confirmed in game).
Plan: a psoswap compute twin per level (dxbcpatch extended to cs_5_0: insert `utof/mul/ftou` on the alpha byte and
`mul` on the three scale regs, before the stores), bound through HotMap on SetPipelineState like [Look]. The other three
kernels need the same mapping done per kernel (different register allocation; 42EC870 has the same
`movc rX, flag, l(255), alpha` at line ~993 of its disassembly).
Not covered by this: CPU-emitted particles (EmitterEmit path, few) and mesh effects (FxMesh materials).

## Categories
At the PSO level only the blend mode separates effects (additive glow / alpha smoke / reverse-subtract darkening).
No effect resource id / owner was found on a CPU path yet; the vertex builder sees particles, not effects.

Tools: tools/re/particles (scanidrk.py, dumpidrk.py: shader_dx12 archives; pjfx.py: classify the PSO journal;
rdef.py / dxdis.py: RDEF and D3DDisassemble of exe-embedded DXBC).

## Implemented (fix/particles-material)

- `mod/Nioh3EngineFix/src/particlepatch.h`: cs_5_0 load-site patcher. After each `ld_raw` of ParticleBuffer field 48
  (RGBA8 colour): alpha byte x a, rounded up (0 stays 0, so the kernels' alpha-0 skip never drops a particle); after
  fields 52 / 56 (quad X / Y scale): `mul` by s. dcl_temps + 1. Sites per kernel (both dumps): 16-17 / 1 alpha,
  2 size. Field 60 and 44 untouched.
- `mod/Nioh3EngineFix/tests/particlepatch_test.cpp` (build.bat): synthetic kernel run on WARP (numbers checked), the
  4 game kernels from 3.00.02 and day1 patched at 3 level pairs, disassembled and validated by D3D11 CreateComputeShader.
- `mod/perf/psoswap_ptcl.inc` (Nioh3FpsShaders.dll): captures the 4 kernel PSOs (compute desc, compute stream, library
  loads), builds twins per (visibility, size) on a worker, HotMap binds them. Levels come from the ASI export
  `Nioh3EngineFix_ParticleLook` (polled every 250 ms). Armed only when a level is < 100 at launch or
  `[ExtraPerf] ParticleLive = 1`. Bind routing shared with [Look] (`BindRoute`).
- New row "Particle size" (QoL & Visuals), `[ExtraPerf] ParticleSize` 100 / 80 / 60 / 40 / 25.
- Not covered: CPU particles, mesh effects / trails, the kernels' flag-8 forced-opaque path. Whether each effect PS
  uses the vertex alpha needs an in-game look. GPU particles whose material also uses FxColorScale get both scalers.
