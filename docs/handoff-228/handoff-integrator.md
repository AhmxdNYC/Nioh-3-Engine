# Integrator handoff: release/2.0.28-stack (stopped by user order)

## State
- Branch `release/2.0.28-stack`, worktree `C:\nioh3-wt-c\stack228`, head **227a06f44**. Working tree clean, no merge in progress.
- Nothing pushed or published. 2.0.28 is on HOLD.
- Last full fastrel: fr228-47 at 227a06f44 (deletions staged, then committed unchanged): ALL PASSED, nothing quarantined, 3.6 min wall.
  Logs: `C:\nioh3-wt-c\_scripts\fr228-47`.
- Guards at head: test_isolation OK, abi_lock OK (16 headers), log_names OK.

## Run fastrel (Git Bash; the env must be exported in every call)
```
cd C:/nioh3-wt-c/stack228
export ZIG_GLOBAL_CACHE_DIR=C:/nioh3-wt-c/_zigcache ZIG_LOCAL_CACHE_DIR=C:/nioh3-wt-c/_zigcache QG_BUILD_NOWAIT=1
py -I tools/fastrel/fastrel.py run --full --logs C:/nioh3-wt-c/_scripts/frNNN > C:/nioh3-wt-c/_scripts/frNNN.out 2>&1
```
(fastrel now defaults the zig cache to build/zigcache if unset.) The allow file is generated: after a conflict in
`tools/fastrel/isolation_allow.json`, take theirs and run `py -I tools/fastrel/tests/test_isolation.py --update`.

## Landed this session (high level)
- Audit cleanups (a)-(e). Dead src folders removed: mod/Nioh3BossRematch/src, mod/Nioh3Training/src (except training.c),
  mod/Nioh3CamKiProbe/src, and 248 unbuilt files in mod/Nioh3EngineFix/src (84 live remain). owners.json fixed.
  test_isolation G4 now also checks infra includers. Trips no longer waits 10 s for EF.
- Merged branches: F-sc (rebased), tr-crossmod, trips-layers, G-br (br-off-training), meters-crossmod, #25 f-helpers,
  D layers parts 2, interim, #6 and final follow-up (bbc1f506f; D is finished), G-perf aef266365, f8150e8c6, a3ee776bc,
  7392cb65c, 61ec91070 and 1a6dc9857, ea-bi-standalone (f13eccce6), boss realm regen (ee90a729a), tr-mf-test (4937275fc).
- Dead tests: split proofs and split helpers are gone. BR, Training and SoulCores py tests run in fastrel
  (BossRematch:run_py_tests 24, Training:run_py_tests 26, SoulCores:run_offline 20).
- Release pipeline fixes found by the bench, each with tests:
  - e3b3ae543: package.py and sitefeed.py follow the layout. They add new members and drop RETIRED/RELOCATED ones. Before this,
    2.0.28 would have shipped without BossRush and Mods/Tools/*. module_of now maps mod/tools/<x> to tools/<x>.
  - 3e63b74fd: publish_github --source-pending, used only by --bench dry runs.
  - 521bcc3c5: the smoke test expects kept player inis to be unchanged.
  - fc1977e9a: install_mod ships the BR and Training manifest.ini.
  - 35b036370: rematch_catalog --check ignores EOL. The catalogue was in sync; the arenas table is up to date per auto_arena --check.
- test_catalog RELEASE pin: 0d1585b03.

## Benchmark (interim, pre-audit-cleanup)
`C:\nioh3-wt-c\_scripts\bench228\interim\` holds fastrel_timings.json, stats.csv, summary.json, LABEL.txt and run.log. rc 0, 3.78 min.
The updater exe rebuild (49.9 s) is in `interim\updater\`. Real v2.0.27 Linux CI: 93 s (`bench228\linux_ci_*.json`).
Rerun (sampler without -I, because psutil is in the user site; --work on D:):
```
py C:/nioh3-wt-c/_scripts/bench228/sample.py --out <dir> -- py -I tools/fastrel/release.py --bench --full --version 2.0.28 \
  --prev-version 2.0.27 --prev-dir C:/uo-rel227/out --sitelive D:/uo-scratch/sitelive --news "<=240 chars" \
  --work D:/uo-scratch/bench228-work --updater-exe C:/nioh3-wt-c/stack228/tools/updater/dist/Nioh3Updater.exe --timings <dir>/fastrel_timings.json
```
Rebuild the updater first if tools/updater changed: `powershell -File tools/updater/build-windows.ps1`.

## Pending (not merged)
- G-perf Streaming part 1: 380e2d00e and ef87c4b72 on feat/perf-independent. Announced ready, NOT merged (stop order came first).
  A follow-up for the boot IO gate and caves is coming.
- feat/perf-diagnostics (5abd041aa): exists, not yet announced ready.
- fix/xssr-offset (extraperf_harness XSSR 0x530 vs 0x538): no branch yet.
- G-fp (FramePacing), G-fs (FpsShaders + pso tool): rebasing onto sections v2.
- A1's BossRematchSplit migration: no branch seen.
- test/upgrade-e2e (new fastrel suite), feat/tidy-folders (Setup folder, single Nioh3Engine folder, Forge mods-location
  setting), feat/carnage-mod (Nioh3Carnage.dll; its rows leave Training's Player tab): branches have no commits of their own yet.
  Rules-check tidy-folders extra carefully: it touches the loader, installer, updater and Forge.
- The independent review `C:\nioh3-audit\review-228.md` did not exist yet. Treat its findings as fix items.

## Next steps
1. When resumed, merge the ready branches in the order announced. Rules-check each against USER-RULES.md and run fastrel after each batch.
2. After all code lands, run the final timed practice publish (above) into `bench228\final`.
3. Re-pin settings/test_catalog RELEASE if a later merge touches rematch.cpp, menu.cpp or menu/*.h protected sections.
4. Final in-game pass (deferred), then restore the inis.

## Real-release checklist (only when the user says publish)
- Push the scrubbed 2.0.28 source to public main first (publish refuses while public MOD_VERSION != 2.0.28).
- Rebuild Nioh3Updater.exe and pass it with --updater-exe.
- Run the Linux Forge CI and pass --linux-ci-ref. The bench used a local stand-in, which is never publishable.
- Collect the v2.0.27 inis, then regenerate gen_ini_defaults (both tables are stale and v2.0.27 is missing from the history).
- check_release G5.
- Repoint the test_catalog RELEASE pin to the final release commit.
- The hosted_input_harness runner (mod/tests/run_rematch_bridge_tests.py) still fails; it is not part of fastrel.
- Check the dupe-loader in-game tagged strings.
