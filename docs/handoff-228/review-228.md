# 2.0.28 release-candidate review (partial: stopped by user order)

Repo C:\nioh3-wt-c\stack228, `v2.0.27..release/2.0.28-stack`. Read-only, nothing in the repo was changed.
I verified items marked **[V]** by reading the code myself. Items marked **[SUB]** come from subagent reports that I did not re-read. Treat [SUB] items as unverified.

## Ranked findings

1. **HIGH [V]: every installed updater (2.0.27 or older) refuses the 2.0.28 manifest.**
   - Where: `tools/updater/updater.py` `validate()`, the shipped v2.0.27 copy at lines 296-316.
   - Cause: `ALLOWED_2` is `install_mod.FILES` from the copy bundled into the exe. The 2.0.28 layout adds 26 names the 2.0.27 list lacks: `Mods/Tools/{Bosses,Combat,Frames,Trips,PlayerLog,TokoyamiWatch}/*`, `Mods/BossRush/*`, and the new `manifest.ini` files for Training, BossRematch, EnemyAI, BossInsert, FrameMeter and SoulCores. I computed this from the two install_mod.py versions. `validate` raises "Unapproved or duplicate filename" before it downloads anything.
   - The updater cannot replace itself: `Nioh3Updater.exe` is excluded from `ALLOWED_2`, and `UpdateCheck.UpdaterAssetUrl` is never used.
   - Affected paths: the Mod Forge Tools > Update button (`ToolsView.cs:345`) and the auto-update at startup (`ToolsView.cs:170`) run the installed exe. Only the post-launch prompt with a full-install zip works, through `DownloadAndInstallModZip`.
   - `smoke.py` and `sitefeed.py` validate with the NEW `updater.py` from the tree, so they hide the problem.
   - Player impact: Update fails for every existing player.
   - Fix options: point the Update button at the zip path, or add a bootstrap step that downloads a new `Nioh3Updater.exe` first.

2. **HIGH [SUB, unverified]: CamKi's "Camera effects off" never installs while EngineFix's RCO patch is on, which is the default.**
   - The CamKi byte pattern (`mod/camki/cam_post_calc.h:26-29`) expects `FF 90 B8 04 00 00` at site+0x14.
   - EngineFix's RCO1 patch overwrites those bytes (`patches_gen.h:408` and `:788`, applied at `dllmain.cpp:3546`). `[ExtraPerf] Enabled` defaults to 1 (`extraperf.cpp:303`).
   - This is a regression: the feature was XPOST inside RCO before the move to CamKi.
   - Fix: wildcard `kPat[20..25]`.

3. **MED [SUB, unverified]: the DPS and Style meters can lose hits for the whole session if Combat is not ready yet.**
   - Combat's `CbHooksWant` (`combat.c:79-84`) returns 0 while `!g_cb_ready`.
   - `dpsmeter.c:54-71` and `stylemeter.c:122-139` store that 0 as final (`g_hpdmg_hooked=2`, `g_pst_atk_ok=0`) and never ask again.
   - It is most likely on an unknown build, where `GrVerify` runs a slow full-.text scan.
   - Player impact: the DPS meter stays at 0 and the log wrongly says "game code differs".

4. **LOW-MED [SUB, unverified]: the Combat tool's install of the decide-frame hook can race.**
   - `combat_decide.h:308-345` `EaInstallEx` checks `g_ea_state` without an atomic compare. Three callers on different threads can reach it: `combat.c:140`, `combat_rush.h:150` and `combat_rush.h:140`.
   - Two calls at once can both copy the patch bytes, so a torn jump is possible.

5. **LOW-MED [SUB, unverified]: Combat or Bosses can sit idle while a user still holds a reference.**
   - `core.cpp:283-296` `SvcRef` calls the watch callback outside the lock, so two threads crossing zero can deliver the callbacks in reverse order (`cb(1)` then `cb(0)`).
   - This only bites with Training off. The detours then pass straight through, so DPS gets no hits and Boss Rush modifiers do nothing.

6. **LOW [SUB, unverified]: Combat's ComputeMotionSpeed hook (0x134E68) can switch off SoulCores FastThrow.**
   - FastThrow's byte check reads the function head (`forms_air.inc:326-328`), which Combat's jump overwrites.
   - This is partly pre-existing: Training's 2.0.27 hook did the same.

7. **LOW [SUB, unverified]: Boss Rush reads `session.mode` without checking that `training.beat` is fresh** (`bossrush_game.h:72`, `:107`). If Training stalls, a stale Practice mode can let a run start inside a native boss fight.

8. **LOW [SUB, unverified]: Combat's `rush.move_cancel` latch never releases** (`combat_rush.h:571-577`). Turning Boss Rush off later leaves the decide-frame hook armed, at stock values.

9. **LOW [V]: the whole-section migration copies ini comment lines as keys.**
   - `mod/common/own_ini.h:36-43` (`OwnIniMigrate` with key=0, used by DpsMeter and ExtraWeapons) does not skip `;` lines from `GetPrivateProfileSectionA`. A comment containing `=` becomes a junk "key" in the own ini and is deleted from Training's ini.
   - StyleMeter's own scan skips them (`stylemeter.c:57`).
   - Cosmetic only: the shipped `[ExtraWeapons]` section is empty, and `[DpsMeter]` is now only a comment outside the section.

10. **LOW [V]: Trips looks for Training's ini in one place only.**
    - `mod/tools/trips/trips.c:64` reads only `Mods\Training\Nioh3Training.ini`. Unlike EnemyAI, BossInsert and own_ini, it does not fall back to the game-root copy.
    - Only layout-1 players with a root ini would lose the one-time copy, and their `[ArenaSwap]`/`[Fade]` tuning would fall back to defaults.

## Checked and OK [V]

- **Migrations:**
  - The `own_ini` rules (`own_ini_calc.h`) never overwrite an existing own value and run once, stamped after the move. Shared keys (StepPct, StepSec, Tmtm*, CrouchIds, PadPollFast, FrameMeterUnfocused) are copied, not moved.
  - The EnemyAI (`enemyai.c:108-127`), BossInsert (`bossinsert.c:47-65`), BossRush (`bossrush_migrate.h`), Combat learned (`combat_rush.h:160-183`) and Trips migrations are copy-if-absent and stamped.
  - The PlayerLog AlwaysOn drop of a 0 value is intentional (2.0.27 kept those keys in Training's ini, so no own-ini value is lost).
  - No own-mod ini is shipped: the SoulCores, BossRush, EnemyAI, BossInsert and meter inis are absent from the `stage_layout2` SOURCES and from `MODULE_DATA`. A fresh install therefore cannot overwrite the "own value wins" side.
- **Relocation:** the loader skips an old `Mods\<tool name>` folder once `Mods\Tools` has that tool (`loader.cpp:643-644`, `:792-794`), so PlayerLog or TokoyamiWatch can never run twice. The updater's `legacy_moves` (new copy) retires the RELOCATED and RETIRED entries.
- **package.py `layout_delta`** (e3b3ae543): drops only RETIRED or RELOCATED members, refuses any unexplained removal, and refuses new binaries from modules not rebuilt in this run. The combined zip leaves player inis out. I found no bug.

## Not reviewed (stopped)

- Forge `LegacyAsiRepair` and `DownloadAndInstallModZip` handling of RELOCATED and RETIRED files.
- The CamKi and ColorFilters migrations in detail.
- The SoulCores `MigrateFromBr` and `MigrateCcFromTraining` migrations.
- The stable2.json contents.
- Partial hook notes from the subagent are in `C:\nioh3-audit\handoff-hook-review.md`.
