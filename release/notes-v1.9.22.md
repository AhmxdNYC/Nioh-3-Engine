# Nioh 3 EngineFix v1.9.22

Fixes the **Frame Generation / VSync toggle retry crash** (`Nioh3.exe+0x2ee8479` read `0x40000000`, report `#257` / public `#300`, and the underlying cause of `#256`) where turning FSR or DLSS Frame Generation on while an overlay (Medal / Discord / Streamline) caused the first swapchain rebuild to fail crashed 44 ms later on retry #1.

## What's Fixed

### Root-Cause Fix: `DeviceResetGuard` Retry Pointer (`Nioh3.exe+0x2ee8479`, report `#257` / `#300`)
- **Root cause:** When `DeviceResetGuard` held frames and ticked `DisplaySettingsWatcher` (`1350210`) to run retry #1 after a failed display reset, `DrgFrame` passed `engine` instead of `renderer` (`*(engine + 0xF8)`) as argument 2. `DisplaySettingsWatcher` (`1350389` / `1350C96`) and `DisplayResetRebuildSwapchain` (`226D170`) read `[arg2 + 0x70]` as `CGraphicsDevice*`. Passing `engine` made retry #1 read `[engine + 0x70]` (`Nioh3.exe+0x475A738`, an unrelated static `.data` global) instead of the real heap `CGraphicsDevice*` — hitting null at `+0x5B0` (`#256`) and `0x40000000` at `+0x6A10` (`#257` `ComPtr::Release` at `Nioh3.exe+0x2ee8479`) and preventing the real device from ever retrying swapchain recreation.
- **Fix:** `drgRs` (`devresetguard.asm`) now captures `r15` (the exact `renderer` pointer `1350210` received from the game on the failed reset call), and `DrgFrame` passes that `renderer` (with fallback to `*(engine + 0xF8)`, never `engine`) when ticking `DisplaySettingsWatcher` during held frames. Keeps the `v1.9.21` `kFlush` (`0x2F00A82`) teardown ring-flush guard for safe double-teardown on the real DX12 device as well.
- **Verified:** All 10 callees of `1896AC8` audited idempotent on double-teardown; `devresetguard_harness` updated to execute real v2.02 bytes and assert `arg2 == renderer` with `[arg2 + 0x70] == dev`.
