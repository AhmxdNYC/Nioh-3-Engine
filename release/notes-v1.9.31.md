## Nioh 3 Engine Fix + Suite `v1.9.31` — DLC2 Launch CPU Stall & Freeze Hotfix

### Universal DLC2 Boot Performance Fix (All 4 Mods — Massive 4-Core CPU Relief)
- **Fixed 23-second (fast PC) / 60–78-second @ 100% CPU (4-core PC) startup stall and loading/title-screen freezes on Nioh 3 DLC2 (`v3.00.01`):**
  - **Root cause:** On DLC2 (`TimeDateStamp 0x6B1FC343`), `gamerva` across `Nioh3EngineFix.asi` (472 entries), `Nioh3BossRematch.asi`, `Nioh3Training.asi`, and `Nioh3CamKiProbe.asi` still compared against the pre-DLC2 `v2.02` build timestamp (`0x6AA7C106`), falling back to ~900 separate full-image 60 MB `.text` AOB scans (~55 GB of memory scanning right at game launch while the game and shader compiler boot). `EngineFix`'s patch-site resolver also full-scanned all ~130 sites even on known builds.
  - **Fix:**
    1. Upgraded `gamerva` across **all 4 mods** (`EngineFix`, `BossRematch`, `Training`, `CamKiProbe`) with a **single-pass 2-byte-indexed multi-pattern scanner (`ResolveAllBatch`)** that resolves every pattern in a single linear pass over `.text` (future-proof for DLC2 and all future game patches!).
    2. Added an **O(1) direct byte-verification fast-path** to `Nioh3EngineFix`'s `Resolve()` on known builds (falling back to full pattern search only on mismatch or unknown builds).
    3. Capped the boot decrypt-wait loop's `Sleep(0)` burst to the first 2 seconds so slow/modified boots can never pin a CPU core at 100%.
  - **Live-measured result on Steam DLC2 (`v3.00.01`):**
    - `EngineFix` `gamerva::Verify()` (472 entries): **`18,533 ms` → `250 ms`** (**74× faster**)
    - Total decryption → `VRR: applied`: **`22.66 s` → `0.60 s`** (**38× faster** on a 12-thread desktop; eliminates the **60–78 s @ 100% CPU** launch stall & loading/title-screen freeze on 4-core CPUs!)

### Also Included
- Carries all `v1.9.30` Mod Forge features (1-click `Freeze Capture (30s)` in Tools, standalone `Nioh3-Emergency-Capture.cmd`, fixed release scanner) and `v1.9.29` PE `.fptable` isolation (7 clean PE sections, 0 Windows Defender threats).
