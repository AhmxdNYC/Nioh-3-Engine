# Why the 2.0.28 architecture makes development much faster

The graphs are in [graphs/](graphs/). The numbers below come from real local runs.

## Before (up to 2.0.27)
- **Mods tangled together.** Training hosted other mods' pages and code: 130 exported functions, about 120 of them used by Boss Rematch. Editing any shared file rebuilt all 23 modules.
- **Slow serial release.** A release took about **31 minutes** (v2.0.25):
  - every module was built and tested, one after another;
  - some tests ran twice;
  - a single upload error killed the whole publish.
- **Ripple effect.** A small change to one mod (for example Style Meter) meant rebuilding, retesting and re-shipping several mods. See `ripple_27_vs_28.png` and `publish_style_27_vs_28.png`.

## After (2.0.28)
- **Three layers:**
  - **Tools** (hidden, shared, behind versioned ABIs): Bosses, Combat, Trips, Frames, PlayerLog, ...
  - **Mods**, each with its own DLL, ini and tab.
  - **Mod packs** that group them.

  A mod switched off never breaks another; only optional combo bonuses appear or disappear. See `layers_27_vs_28.png` and `arch_before/after.png`.
- **Small rebuilds.** Changing one mod rebuilds and re-ships only that mod.
- **Fast release tool (`tools/fastrel`)** (`flow_before/after.png`, `speed_before/after.png`):
  - it plans which modules a change affects;
  - it builds and tests in parallel, longest first;
  - safety checks always run;
  - uploads go in parallel, with retry and resume.

| Measurement | Before | After |
|---|---|---|
| One small mod: build + test | ~18-24 min | **~1.2 min** |
| Everything, warm cache | ~31 min (full release) | **~3.7 min** build+test |
| Full practice publish (build, test, package, publish dry run, site, smoke) | ~31 min | **3.78 min** (`bench_publish_27_vs_28.png`) |
| Peak memory during the publish | n/a | about 945 MB process tree (`bench_system_228.png`) |

## For contributors
- Work in one mod's folder, then run `py -I tools/fastrel/fastrel.py run`: only your mod and its tests run.
- Shared needs go in a **tool** with a versioned ABI. Never reach into another mod.
- Read `docs/handoff-228/HANDOFF-2.0.28.md` for the rules and the work left.

## Faster updates
- **Small fixes ship fast.** A fix to one mod is built, tested and practice-published in minutes, not half an hour, so fixes reach players the same day.
- **Smaller, safer updates.** An update only changes the mods that actually changed, so an update for one mod can't break another.
- **Uploads don't fail as easily.** They run in parallel, retry, verify checksums and can resume. One network hiccup no longer kills a release.

## What players get
- **Every mod stands alone.** Each has its own on/off switch, settings tab and ini. Turning one off never breaks another, even inside the same pack. Only optional combo bonuses appear or disappear.
- **No forced extras.** Boss Rush, Soul Cores, Enemy AI and Boss Insert work without Training, and the meters work with Training and Boss Rematch off.
- **Settings carry over.** One-time migrations copy your old settings into each mod's own ini and never overwrite a value you already set.
- **Same menu.** The in-game menu looks the same as 2.0.27, even though each tab is now drawn by its own mod.
- **Works on more game versions.** Features find the game code by byte pattern, not by build number.
