## Nioh 3 Engine Fix `v1.9.32`

### Crash fix (`Nioh3EngineFix.asi`)
- **Fixed report #260 (`0xC0000005` at `Nioh3.exe+0x131957`):** when the game's per-object update meets a broken table entry (null or invalid pointer), that one entry is now skipped instead of crashing. Every valid object, the player included, updates exactly as before. New setting `[Patches] OBJN = 1` (on by default; `0` = stock).

### Mod safety (`Nioh3EngineFix.asi`)
- **Other mods' hooks are respected again:** the faster DLC2 start from `v1.9.31` could write over a spot that another mod (for example a skill mod) had already changed. Engine Fix now checks the exact original game bytes before it patches, as before `v1.9.31`, and skips that spot if they differ. Start-up stays just as fast.

### Lower CPU use (`Nioh3EngineFix.asi`)
- **Fewer thread walks:** the performance snapshot and the heartbeat now look only at Engine Fix's own threads instead of taking a snapshot of every thread on the PC.
- **ASI loader import fix:** the ASI loader (`dinput8.dll`) routes a few of the game's Windows calls (Sleep, lock and timer calls) through its own wrappers. After every mod has loaded, Engine Fix points those calls back at Windows directly (about 1.5% less CPU on PC2). Only the loader's own wrappers are undone; other mods' hooks are never touched. New setting `[Perf] IATS = 1` (on by default; `0` = keep the loader's wrappers).

### Nioh 3 Mod Forge
- Settings list now includes the two new Engine Fix settings (null object skip, ASI loader import fix).

`Nioh3Training.asi`, `Nioh3BossRematch.asi`, `Nioh3CamKiProbe.asi` and `Nioh3Updater.exe` are the same as `v1.9.31`. Engine Fix also keeps the `v1.9.31` faster DLC2 boot scan.

For a fresh installation use `Nioh3-Setup.exe`, `Nioh3-Setup-Linux.pyz`, or the full-install ZIP (includes the loader). The combined ZIP is an update payload; existing installs update through Nioh3Updater or the in-game Update page.
