## Nioh 3 Engine Fix + Nioh 3 Mod Forge `v1.9.29`

### Urgent Startup Crash Hotfix (`Nioh3EngineFix.asi`)
- **Fixed `0xC0000005` startup crash on the autosave screen introduced in `v1.9.27`/`v1.9.28`:**
  - `v1.9.27`'s PE section cleanup merged MSVC's `.fptable` section into `.data` (`/MERGE:.fptable=.data`). At DLL initialization, MSVC UCRT's `__acrt_initialize_winapi_thunks()` calls `VirtualProtect(.fptable, 0x100, PAGE_READONLY)`, which marked that entire 4 KB page read-only and accidentally locked adjacent `expdata` globals (`gal_enable`, etc.) read-only, faulting when patch `[Patches] B = 1` activated after decryption.
  - `.fptable` now stays in its own dedicated standard MSVC PE section (`7` standard sections total: `.text`, `.rdata`, `.data`, `.pdata`, `.fptable`, `.rsrc`, `.reloc`) while keeping all 22 custom ASM data sections merged into `.data`, full `VS_VERSION_INFO`, and valid `/RELEASE` PE checksums.

### Nioh 3 Mod Forge Updates (Windows & Linux)
- **Collapsible Mod Packs + in-app `+ Mod Pack` creator/editor:**
  - Group any 2+ installed mods into a custom collapsible Mod Pack with a shared master On/Off toggle, expand arrow for per-module control, rename/edit dialog, and safe **Ungroup Pack** action (never deletes mod files).
  - Supports drag-and-drop multi-`.asi` community mod packs (with optional `pack.ini`) and automatically collapses modular packs while hiding internal helper DLLs.
- **Cancel Mod disarmed-at-start warning + 1-click fix:**
  - Surfaces an amber `⚠ STARTS OFF IN-GAME` pill (and Health Check warning + import tip) whenever a companion config like `cancel.ini` has `enabled_at_start=0`. Clicking the pill sets `enabled_at_start=1` atomically so cancels start active in-game without a second in-game toggle.
