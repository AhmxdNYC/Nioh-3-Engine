# Nioh 3 EngineFix v1.9.21

Fixes a **crash when toggling Frame Generation / VSync on** (`Nioh3.exe+0x2f13ea5`, report `#256`) and eliminates **Frame Warp screen shake when walking/moving around** (report `#255`).

## What's Fixed

### Crash Fix: Turning Frame Generation / VSync On (`Nioh3.exe+0x2f13ea5`, report `#256`)
- **Root cause:** When an overlay (Medal, Discord, Streamline) caused the game's first swapchain rebuild after toggling Frame Generation or VSync to fail, `DeviceResetGuard` scheduled a retry 30 ticks later. On retry #1, the game's teardown function (`2EEC4C8` -> `2EEDDEC` -> `2F00A74`) saw that `[dev+0x590]` had already been zeroed by teardown #1 and fell through to flush the already-destroyed fence ring at `2F00A82` -> `2F14328` -> `2F13E74`, dereferencing null `[rcx+0x10]+8` (`0xC0000005` read `0x8` at `Nioh3.exe+0x2f13ea5`).
- **Fix:** Added a guarded teardown flush site (`kFlush` at `0x2F00A82`, `drgFlush`) in `DeviceResetGuard` that checks whether the ring entries (`[rcx+0x5B0]`) or waiter (`[rcx+0x588]`) were already torn down and cleanly returns to `2EEC506`, allowing the retry to finish teardown and recreate the swapchain without crashing. Verified against real v2.02 bytes in `devresetguard_harness`.

### Frame Warp Stability Fix (report `#255`)
- **Eliminated walking zoom / screen shake:** `EvaluateWarp` now gates strictly on camera rotation (never warping pure walking translation) and subtracts character target movement (`dst.tgt - src.tgt`) from `dst.eye` during orbit turns so walking/running forward or sideways never zooms or shears the frame.
- **No more FG-off HUD shake (`FrameWarpFgOff = 0` default):** When `Frame warp` is turned ON in `Settings > Game`, it now runs **Mode B automatically whenever FSR Frame Generation is ON** (where `frameID` pairing + HUD-less color + R8 UI mask keep the HUD 100% sharp and steady) and stays cleanly idle (`ON (waiting for FSR FG)`) when Frame Gen is OFF instead of warping a finished FG-off back buffer with a baked-in HUD.
