# 2.0.28 master handoff: architecture work left, rules and how to continue

Written 2026-12-20 after a full stop. No agents are running. Nothing is pushed or published.
**2.0.28 is on HOLD: do not publish until the owner says "publish".**

Start here, then read the per-branch notes listed in section 4 (all in `C:\nioh3-audit\`).

---

## 1. Where things are

| Thing | Location |
|---|---|
| Integration branch | `release/2.0.28-stack`, worktree `C:\nioh3-wt-c\stack228`, head **227a06f44**, tree clean |
| Last full test run | fastrel `fr228-47` at 227a06f44: ALL PASSED, nothing quarantined, 3.6 min (logs `C:\nioh3-wt-c\_scripts\fr228-47`) |
| Guards at head | test_isolation OK, abi_lock OK (16 headers), log_names OK |
| Live release | v2.0.27 (public repo AhmxdNYC/Nioh-3-Engine; private repo nioh3-engine) |
| Game builds to support | 3.00.02 (stamp 6B223E95), 3.00.01 (6B1FC343); v2.02 dumps (6AA7C106) are also used by tests |
| Decrypted exe dumps | `D:\nioh3-re\exe-dlc2-day1`, `D:\nioh3-re\exe-dlc2-30002`, `D:\nioh3-re\exe-baseline-pre-dlc2-e22c4a63` (installed Nioh3.exe is SteamStub-encrypted and cannot be scanned) |
| Feature worktrees | `D:\nioh3-wt\G-*` and `C:\nioh3-wt-c\A1` (section 4) |
| Release notes draft | `C:\nioh3-audit\notes-228.md` (news line must stay <= 240 chars) |

---

## 2. The rules (every commit is checked against these; full text in USER-RULES.md)

1. **Mod Forge decides what loads.** The in-game Mods page is the only on/off switch, synced live with Forge.
2. **Each mod's settings live in its own tab.** No mod hosts another's page, and there are no combined sections.
3. **No dependency on unrelated mods.** For example, the meters must work with Training and Boss Rematch off. Use `Requires=` only for a true need.
4. **Combos are gameplay or visual bonuses only**, declared in manifests and shown only in Mod Forge. A settings page is never a combo.
5. **Any build.** Every feature finds its code by byte pattern, with no build gates.
6. **Vendor-neutral fixes** (NVIDIA, AMD and Intel).
7. **No guessing.** Cite log lines and file:line.
8. **Small modules.** Pure logic goes in `*_calc.h` with tests. Reuse rather than duplicate.
9. **No player data in the public repo**, not even redacted.
10. **Third-party mod issues are not ours**, except outfit mods.
11. **2.0.28 is the ONE release** and includes the whole tools refactor (there is no 2.0.29). The in-game test happens once, at the end.
12. **Changing one mod never rebuilds or re-ships another.** Shared capabilities are TOOLS behind versioned ABIs.
13. **Layers: tools (hidden), then mods, then packs.**
    - A mod switched off never affects another mod, even in the same pack.
    - A pack switched off never affects another pack.
    - The only cross-mod effect allowed is a combo appearing or disappearing.

**Owner decisions made this cycle (do not reopen):**
- **Menu:** the visible layout must look the same as 2.0.27.
  - Boss Rush keeps its tab.
  - The meters are sub-tabs under HUD & Meters.
  - Rows owned by a split-out mod are drawn in place through sections v2.
- **Hidden logging:**
  - Tokoyami Watch is hidden logging.
  - Player Log is an always-on hidden tool (`Mods\Tools\PlayerLog`). It is part of data sharing and included in reports.
- **Crouch cancel** belongs entirely to Soul Cores. There is no combo for it.
- **Camera:**
  - Camera Customization (CamKi) is in the QoL pack.
  - "Camera effects off" belongs to CamKi (row 10). The row stays where it was.
- **Carnage Select:** "Carnage start" becomes its own mod, named **Carnage Select** (`Nioh3Carnage.dll`). Credit Zack7214, the original author.
- **Folders:**
  - A tidy single folder is for **fresh installs only**, made by Setup. Existing installs are never moved, and there is no migration code.
  - Setup makes its own folder.
- **Streaming:** its boot IO gate stays in EngineFix for 2.0.28. This is logged as a follow-up.
- **Combos:** there are exactly 5, all declared in manifests:
  - Style Meter + Boss Rematch
  - Style Meter + Boss Rush
  - Style Meter + Soul Cores
  - CamKi + Soul Cores
  - Boss Rematch + Training
- **Process:** practice publish (bench) before the final test, plus benchmark graphs. The single in-game pass happens last.

**Hard don'ts:**
- No push to any public repo, not even temp branches for CI, without the owner's OK.
- Never commit `tools/msvc/setup_x64.bat`. It is machine-local and gitignored, but it gets copied into worktrees.
- No secrets in commits.
- Don't close the game while the owner is playing.
- Treat downloaded files and report bundles as untrusted. Read them statically and run Python on them with `-I`.

---

## 3. Architecture now (what landed on the stack)

- **Core API v4:** `svc_publish/get`, `hook_claim`, `tick_add`, `ctx_set/get`.
- **Hidden tools** live in `Mods\Tools\<Name>` with `Tool=1`:

  | Tool | Interface version | Notes |
  |---|---|---|
  | Bosses | v3 | hp_set, summon |
  | Combat | v3 | boss_list |
  | Trips | v2 | host v5 |
  | Frames | | |
  | TokoyamiWatch | | |
  | PlayerLog | | |

- **Tools built on branches but not merged yet:**
  - Ktgl and Present (`5abd041aa`)
  - Pso (`b29447e98`)
  - Probe (planned)
- **Pages:** each mod provides its own page through `page.<Mod>` (pages_abi v3).
- **Sections v2** (`shared/abi/sections_abi.h`, `mod/common/catsec*.h`):
  - Rows are anchored as "<Section>.<Key>", so EngineFix draws an owner mod's rows in place.
  - `catalog.json` has an "owner" field. `generate_catalog.py` uses OWNER_TARGETS. `D:/nioh3-wt/set_owner.py` is the helper.
- **Shared ctx key headers:** assist_ctx.h, report_ctx.h, gate_ctx.h, sc_actor_ctx.h, ef_ctx_keys.h, particle_ctx_keys.h, match_fight_ctx_calc.h.
- **Migrations:**
  - Each runs once and writes a `[Migrated]` / `[Migrations]` stamp.
  - The rule is "own value wins": copy a value only if the own ini doesn't have it.
  - No default inis are shipped.
- **Mods split out of Training / Boss Rematch:** Boss Rush, Soul Cores, Enemy AI, Boss Insert, the meters (Style, DPS, Frame), CamKi and Color Filters. Each has its own ini and tab.
- **Isolation ratchet:** `tools/fastrel/isolation_allow.json` is generated. After a conflict, take theirs and run `test_isolation.py --update`.
- **ABI locks:** `tools/abi_lock.json` covers 16 headers at head (20 on the G-dg branch).

**Run fastrel** in Git Bash. The env must be exported in every call:
```
cd C:/nioh3-wt-c/stack228
export ZIG_GLOBAL_CACHE_DIR=C:/nioh3-wt-c/_zigcache ZIG_LOCAL_CACHE_DIR=C:/nioh3-wt-c/_zigcache QG_BUILD_NOWAIT=1
py -I tools/fastrel/fastrel.py run --full --logs C:/nioh3-wt-c/_scripts/frNNN > C:/nioh3-wt-c/_scripts/frNNN.out 2>&1
```
Gotcha: give each worktree its own ZIG cache dir. The shared cache lost files during parallel builds.

---

## 4. Work left: branches and state

All of these are local only and not merged unless noted. Each has its own handoff note with exact next steps.

| # | Work | Branch / worktree | Tip | State | Note file |
|---|---|---|---|---|---|
| 1 | Streaming owns its 26 rows + "streaming" service | feat/perf-independent, D:/nioh3-wt/G-perf | ef87c4b72 | **Green, ready to merge** (380e2d00e + ef87c4b72). Left: an "EF not present" log line, followups-229 entry | handoff-feat-perf-independent.md |
| 2 | Boss Rematch split migration | feat/ea-bi-standalone, C:\nioh3-wt-c\A1 | 90a52281d | Tests green. EF + BR not rebuilt on the new base. Then run test_isolation (move `*/build/*.inc.json` aside first) | handoff-feat-ea-bi-standalone.md |
| 3 | FramePacing as its own DLL + Ktgl/Present tools | feat/perf-framepacing, D:/nioh3-wt/G-fp | b6f77d473 WIP (last green 5abd041aa) | **Doesn't build.** Missing `#include <initializer_list>` in pm_probes.cpp. EF-side removals not started. Then rebase on ef87c4b72 and do the menu rows | handoff-feat-perf-framepacing.md |
| 4 | FpsShaders + Pso tool | feat/perf-fpsshaders, D:/nioh3-wt/G-fs | 77fe710ad WIP (last green b29447e98) | EF pso_client half moved and unbuilt. FpsShaders' own ini, migration and sections not started. Not rebased on ef87c4b72 | handoff-feat-perf-fpsshaders.md |
| 5 | Diagnostics as its own DLL + Probe tool | feat/perf-diagnostics, D:/nioh3-wt/G-dg | 80c13214b | Merges only, no Diagnostics code yet. Design decided (present v2, probe tool, diag_site shim) | handoff-feat-perf-diagnostics.md |
| 6 | XSSR offset (derive disp from the game instruction) | fix/xssr-offset, D:/nioh3-wt/G-xssr | 116ca5b7c WIP | Code written, not built. Needs `import mmap`, a live_keys guard and suites.json entries | handoff-fix-xssr-offset.md |
| 7 | Carnage Select mod | feat/carnage-mod, D:/nioh3-wt/G-carn | 76f4c7c62 | All 3 steps done on feat/fresh-carnage (merged there) | handoff-feat-carnage-mod.md |
| 8 | Setup's own folder (B) | feat/tidy-folders, D:/nioh3-wt/G-tidy | 73d5b92b0 | **Done**, test_setup 20/20. The exe hasn't been rebuilt | handoff-feat-tidy-folders.md |
| 9 | Tidy single folder for fresh installs (A) | same | â€” | Mapped only. Open owner questions: 2 root files (the ASI loader needs `.asi` at the root), folder names, PyInstaller unpacking to %TEMP% | handoff-feat-tidy-folders.md |
| 10 | Upgrade 2.0.27 â†’ 2.0.28 e2e test | test/upgrade-e2e, D:/nioh3-wt/G-up | c572126c6 WIP | Helper only. test_upgrade_e2e.py not written. Bench package at D:/uo-scratch/G-up-work/out | handoff-test-upgrade-e2e.md |

**Suggested order:**
1. Merge #1 and #2. Run fastrel.
2. Finish #3, #4 and #5, which all rebase on ef87c4b72 and follow the sections recipe in #1's note. Run fastrel after each.
3. Finish #6 and #7.
4. Finish #8 and #9 (#9 needs owner answers first).
5. Write #10 and fix whatever it finds.
6. Fix the review items (section 5).
7. Run the final practice publish with graphs, then the single in-game pass.
8. Hand to the owner for "publish".

---

## 5. Bugs found by review (fix before release)

From `review-228.md` and `handoff-hook-review.md`. [V] means verified in code; the others are unverified.

1. **HIGH [V]: installed 2.0.27 updaters reject the 2.0.28 manifest.**
   - Where: `tools/updater/updater.py` `validate()`.
   - Cause: `ALLOWED_2` comes from the old `install_mod.FILES` and lacks 26 new names (Mods/Tools/*, Mods/BossRush/*, the new manifest.ini files). The updater cannot replace itself.
   - Player impact: the Update button and auto-update fail for every existing player.
   - Fix: route the update through the full-install zip path, or add a step that fetches the new updater first.
2. **HIGH: CamKi "Camera effects off" never installs while EF RCO is on (the default).**
   - The pattern `cam_post_calc.h:26-29` expects bytes that RCO1 rewrites (`patches_gen.h:408/788`, `dllmain.cpp:3546`).
   - Fix: wildcard `kPat[20..25]`, or accept `E8 ?? ?? ?? ?? 90`.
3. **MED: DPS and Style meters latch "no hooks" for the whole session if Combat isn't ready yet.** See `combat.c:79-84`, `dpsmeter.c:54-71` and `stylemeter.c:122-139`. Fix: retry instead of storing 0 as final.
4. **MED (code read): CamKi migration loses XPOST when EF is off** (`cam_post.cpp:57-68`). Fix: fall back to the Mods\EngineFix ini path.
5. **MED (code read): FrameMeter migration overwrites own values** (`fm_settings_calc.h:146-147`). It must be copy-if-absent.
6. **LOW-MED: Combat decide-frame install race** (`combat_decide.h:308-345`). Fix: use InterlockedCompareExchange on `g_ea_state`.
7. **LOW-MED: callback ordering in `core.cpp:283-296` SvcRef.** The watch callback runs outside the lock, so `cb(1)` / `cb(0)` can arrive in reverse order.
8. **LOW: Combat's 134E68 hook can switch off SoulCores FastThrow** (`forms_air.inc:326-328`). This is partly pre-existing.
9. **LOW:**
   - Boss Rush reads a stale session.mode (`bossrush_game.h:72/107`).
   - The `rush.move_cancel` latch never releases (`combat_rush.h:571-577`).
   - The own_ini whole-section copy picks up `;` comment lines (`own_ini.h:36-43`).
   - Trips looks for Training's ini in only one path (`trips.c:64`).

Not reviewed yet:
- Forge LegacyAsiRepair and DownloadAndInstallModZip.
- The CamKi and ColorFilters migrations in detail.
- The SoulCores MigrateFromBr and MigrateCcFromTraining migrations.
- The stable2.json contents.

---

## 6. Open owner decisions

1. **Tidy folder:**
   - Two root files (`dinput8.dll` + `Nioh3Engine.asi`) plus the `Nioh3Engine\` folder.
   - Names: "Nioh 3 Engine" for Setup's folder and "Nioh3Engine" for the install.
2. **FramePacing (resolved by owner):** preserve 2.0.27 player-visible behavior through the ownership split. At startup VRR requires both an available FramePacing implementation and the saved VRR setting (v2.0.27, mod/Nioh3EngineFix/src/dllmain.cpp:2509). Check both settings with FramePacing present and absent. Preserve the existing online disarm and rearm rules.
3. **"Load only CPU fixes":** it is currently owned by Streaming, but it gates EF's own patches. Should it move back to EF?

---

## 7. Finish line (from handoff-integrator.md)

**Practice publish** (bench, a local Linux stand-in that can never be published):
- Run `release.py --bench --full --version 2.0.28 --prev-version 2.0.27 ...`. The full command is in handoff-integrator.md.
- Output goes to `C:\nioh3-wt-c\_scripts\bench228\final`.
- Graph scripts: `C:\uo-diagrams\bench228.py`.

**In-game pass, once:**
- Scripts are in `C:\nioh3-audit\ingame228\` (ini_state.py, logcheck.py). The checklist itself still needs writing.
- Back up the player inis first and restore them after.

**Real publish, only on the owner's word:**
1. Push the scrubbed 2.0.28 source to public main first.
2. Rebuild Nioh3Updater.exe and pass it with `--updater-exe`.
3. Run the real Linux Forge CI and pass `--linux-ci-ref`.
4. Collect the v2.0.27 inis, then regenerate gen_ini_defaults.
5. Run check_release G5.
6. Repoint the test_catalog RELEASE pin.
7. Check the dupe-loader tagged strings.

**Other reference docs:**
- tools-plan.md (the tools design)
- crossmod-final.md (the 28-item cross-mod audit)
- MASTER.md, live-sync.md, deps-controls.md
- followups-229.md (deferred items: moving the Present hook into a tool, the Streaming boot gate)

---

## 8. FINAL STATE at full stop (6:45 AM): supersedes the hashes above

The stack is now **efdab14d6**. Before it was stopped, the integrator merged #1 G-perf (ef87c4b72) and #2 A1 (90a52281d).
**No fastrel has run since those merges.** Run a full fastrel before anything else.
The last green fastrel was fr228-47, at 227a06f44.

Branch tips (all local, no agents running):

| Branch | Tip | Status |
|---|---|---|
| feat/perf-independent | 8f8fddfab | WIP: "EF not present" log line, unbuilt (last green: ef87c4b72, already merged) |
| feat/ea-bi-standalone | 90a52281d | Merged. EF/BR rebuild + test_isolation not rerun |
| feat/perf-framepacing | 7dc286a4c | WIP: include fix + test path, unbuilt |
| feat/perf-fpsshaders | f3c718aa0 | WIP: gpuopt.h partial, unbuilt |
| feat/perf-diagnostics | 426bcef67 | WIP: present v2 ABI draft; abi_lock --check FAILS until the tool and lock are updated |
| fix/xssr-offset | 94b689f22 | WIP: xssr_calc.h + harness edits, unbuilt |
| feat/carnage-mod | 76f4c7c62 | All slices done on feat/fresh-carnage |
| feat/tidy-folders | 73d5b92b0 | Part B done. Part A design in C:\nioh3-audit\tidy-folders.md (decisions proposed, NOT owner-confirmed) |
| test/upgrade-e2e | c572126c6 | Helper only |

Commits named "WIP: saved at user stop" were made by the coordinator from uncommitted files. Treat them as unbuilt.


## 9. Solo resume checkpoint (after section 8)

- Integrated source fd6a27351. Full fastrel: 74 PASS in 3.7 minutes, logs in C:/nioh3-wt-c/_scripts/fr228-resume-xssr2. The run on 4f38c2e60 reproduced four failures. Regenerating the EngineFix catalog ownership table fixed the catalog, Forge and two menu suites (3e7b09209).
- XSSR 0bdbba6b1 merged, then its decoder include was moved to the installer and harness to keep FpsShaders independent. ExtraPerf and SameLook passed. ExtraPerf checked three builds; the optional live_keys check skipped because tools/testmatrix/live_keys.py is absent.
- FramePacing branch 7b99dc913. Standalone DLL and bundled tests built. The FPW, FLP load, PollFix, render timer and Wine scheduling runners now use FramePacing sources. All five passed. FLP's fake load byte was stale (DLC2 +0x592, corroborated by mod/loading/loadwin.h). Remaining work includes the other runners, moving EngineFix consumers and the menu section. Section 6 records the owner decision on VRR.
- FpsShaders branch e67ab5ab1. Both its DLL and EngineFix ASI built. Particle context, ShaderHot key, particle twin selection and both menu tests passed. The EngineFix client now builds; the FpsShaders provider still needs its independent startup, ShaderHot publication/updates, shader swap, settings and migration. This branch has not passed full fastrel or been merged.
- No in-game test or publish. The other release work in sections 4-7 is pending.

## 10. Checkpoint, 2026-12-20 evening (supersedes sections 8 and 9 where they differ)

**Done on the stack**
- Mod off = tab gone, pack off = pack tab gone (b10d2610b). Follows Mod Forge's `[Mods]` live, third-party manifest mods included.
- Cross-mod links go only through Core or a declared `Combo=` / `Uses=`. `guard:links` (tools/fastrel/tests/test_links.py) enforces it on every fastrel run.
- review-228 #2 fixed: CamKi's site pattern no longer includes the bytes RCO1 rewrites.
- review-228 #3 fixed: Combat answers `N3CB_CAP_PENDING` until the game code is decrypted; the DPS and Style meters ask again.

**`guard:links` is clean (feat/fresh-carnage).** The owner approved removing the one-time moves of settings between mods: every mod reads its own ini only. Kept because they carry player data, not settings: Boss Rush's lists / best runs / favorites, Training's favorites (both from Boss Rematch's files) and the Combat tool's learned boss HP (from Training's `Nioh3Training_learned.ini`).

**Owner direction:** treat 2.0.28 as a fresh install made with the new installer. The 2.0.27 updater rejects the 2.0.28 manifest (review-228 #1, still open).

**Deferred by the owner (large):** FramePacing, FpsShaders and Diagnostics splits; the tidy folder.

**Still needed before a publish:** an in-game pass, release notes, a practice publish with the guard on, and the owner's word.

## 11. Checkpoint, 2026-12-20 23:55 (supersedes section 10 where they differ)

- Merged: feat/fresh-carnage (settings moves gone, Carnage Select is its own mod) and feat/tidy-folders2 (one `Nioh3Engine` folder, Setup's clean install with a dated backup and rollback).
- The three meters no longer read their old inner on/off switch: on a fresh install it turned a meter off again at its first start.
- Full fastrel bench at e2e42146e: 79 pass, 0 fail, `guard:links` on; Setup smoke 70/70. Setup's clean install was run on a copy of a real 1473-file install: every file still there, byte for byte.
- `tools/hooks/pre-commit`: the link check as a lint at commit time. Install once per clone: `sh tools/hooks/install.sh`.
- Benches: keep TEMP, `--work` and the zig cache on an SSD. On a hard disk the same run took several times longer and gave false failures.
- Still open: FramePacing / FpsShaders / Diagnostics split, the in-game pass, the native Linux Forge build (public CI), release number, the owner's word to publish.

**Rules that are now checks** (`guard:rules` = tools/fastrel/tests/test_rules.py on every build; `tools/hooks/pre-commit` at commit time): no player data in a tracked file, a graphics vendor id only with `vendor-fact: <reason>`, every `*_calc.h` has a test and stays under 350 lines, no fixed game address in any mod. Rule 13: the n3engine build turns each module off once and checks that all others load; `tools/testhub/mod_toggle_check.py` does the same live in the running game.
