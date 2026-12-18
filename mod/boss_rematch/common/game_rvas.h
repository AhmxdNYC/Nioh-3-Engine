// game_rvas.h - named v2.02 RVAs that BossRematch uses at more than one place (rewrite M10 P7).
// Always used as Grva(kName): Grva (gamerva.h) maps the v2.02 RVA to this build's address through rvas.json, and
// tools/check_fixed_rvas.py resolves `Grva(kName)` through these definitions (keep the `kName = 0x...` form).
// One-off addresses stay inline at their use.
#pragma once
#include <cstdint>

// globals
constexpr uint32_t kDataDbGlobal = 0x45B9E30;      // game data context (sites g:DataDb): +58h / +3F0h = DB tables
constexpr uint32_t kFxMgrGlobal = 0x45B9E38;       // effect manager (EffectCreate / seal exit smoke)
constexpr uint32_t kTableMgrGlobal = 0x45B9E60;    // keyed table manager behind kTableFindFn
constexpr uint32_t kClearDbGlobal = 0x4751848;     // sites g:ClearDb: [+8] = mission state (LvSync, mission ids)
constexpr uint32_t kPlayerDataGlobal = 0x4751860;  // [[pd]] = player data (tenshin equip / spirit ids)
// actor table global, read rip-relative from `mov rcx, [rip+disp]` at 2BF7EF: disp32 at kActorTableDisp, next ip kActorTableNext
constexpr uint32_t kActorTableDisp = 0x2BF7F2;
constexpr uint32_t kActorTableNext = 0x2BF7F6;

// functions
constexpr uint32_t kTableFindFn = 0x133440;        // (mgr, key) -> entry
constexpr uint32_t kComputeMotionSpeedFn = 0x134E68;  // (ctrl, layer, flag) -> xmm0 (FastThrow hooks its calls)
constexpr uint32_t kSoulCoreRecFn = 0x3748E0;      // (DB, id) -> soul-core record (stride 100h)
constexpr uint32_t kAppearanceTickFn = 0x3FD37C;   // (chr, force, r8b) per-frame appearance commit (FormCommit / FormAttach)
constexpr uint32_t kFxParamInitFn = 0x48E97C;      // (params*) zero an effect parameter block
constexpr uint32_t kEffectCreateFn = 0x4CE90C;     // sites EffectCreate
constexpr uint32_t kFxSpawnFn = 0x2C6CE0;          // (mgr, out, id, params, owner, 0) spawn one effect
constexpr uint32_t kSetPositionYawFn = 0x669AB8;   // (chr, pos, 0) CharacterSetPositionYaw body (FormPinWarp)
constexpr uint32_t kSealDespawnFn = 0x681E9C;      // (cap) queue a seal's despawn (game's own wrapper)
constexpr uint32_t kSetFormFn = 0x74C2FC;          // (state, id) game SetForm
constexpr uint32_t kBeginFn = 0x843010;            // Begin (rematch: prologue checked against the dump)
constexpr uint32_t kSetHideModelFn = 0xA550E8;     // (chr, hide) SetHideModel
constexpr uint32_t kFormModelFn = 0x1175400;       // (key, 3) -> model (FormKey model override)
constexpr uint32_t kCoreReleaseFn = 0x1C1DF80;     // (id, 0) release a soul-core ref (type 3)
constexpr uint32_t kCameraReleaseFn = 0x20D4F28;   // () release the top-camera target override
constexpr uint32_t kCameraFollowFn = 0x20DD72C;    // (chr) set the top-camera target override
