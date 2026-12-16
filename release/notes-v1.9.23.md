# Nioh 3 EngineFix v1.9.23

Fixes a crash (`Nioh3.exe+0xBBCA7D`, `0xC0000409`) when turning **FSR Frame Generation OFF** while **Frame Warp** is enabled.

## What's Fixed

### Frame Warp FSR Frame Generation Teardown Fix (`fwarp.cpp` / `fwarp_core.h` / `osd.cpp`)
- **Root cause:** `fwarp::OnProxyPresent` only checked `g_FfxFgCtx != 0` (`0x47092B0`) and did not check the game's `FRAME_GENERATION` setting (`0x45BB008 == 2`) or `frameGenerationEnabled` (`0x44BB588`). When turning FSR Frame Generation OFF in the Options menu, the game cleared `0x44BB568` (`presentCallback`) and `0x44BB588` (`frameGenerationEnabled`) to shut down FFX, and `OnProxyPresent` immediately re-wrote `WarpFgPresent` back into `0x44BB568` and kept submitting HUD-less/UI-mask copies on the game queue right during FFX teardown. Additionally, `0x44BB570` (`presentCallbackUserContext`) was not cleared on uninstall and `g_fg` was not synchronized/destroyed on reset.
- **Fix:**
  - Added pure, unit-tested `DecideFgHookAction()` gating Mode B on `FRAME_GENERATION == 2` (`FSR`), `g_FfxFgCtx != 0`, `frameGenerationEnabled != 0` (`0x44BB588`), and live swapchain (`0x44BB560`).
  - When FSR FG is paused (e.g. Options/pause menu), `presentCallback` (`0x44BB568`) and `presentCallbackUserContext` (`0x44BB570`) are cleanly uninstalled before the user can even toggle FG off, leaving FFX in stock passthrough mode.
  - The instant `FRAME_GENERATION` switches away from FSR (`2`) or `g_FfxFgCtx` clears or Frame Warp is turned off, Mode B disarms `g_fgArmed` (forcing stateless fallback copy in `WarpFgPresent`), uninstalls `0x44BB568`/`0x44BB570`, stops `CopyGameResourcesOnGameQueue`, and safely drains and destroys both `g_copy` and `g_fg` under `g_fgLock` (also wired through `OnBottomPresent` and `Reset`).
- **Verified:** `fwarp_test` (including new `TestFgHookLifecycle` regression cases) + live PC2 smoke test across `FG OFF -> FrameWarp ON -> walk -> FG ON -> walk/orbit -> FG OFF -> FG ON -> FG OFF` with zero crashes and zero callback faults.
