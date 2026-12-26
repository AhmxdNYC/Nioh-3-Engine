# Engineer onboarding

Start here if you are joining the project to work on the code. Read in this order:

| Doc | What it covers |
|---|---|
| [SETUP.md](SETUP.md) | Toolchain, building the modules, game folder layout, ini settings, logs, installing a dev build and rolling back, how releases are packaged. Includes a first-hour checklist. |
| [SYMBOLS.md](SYMBOLS.md) | The symbol / reverse-engineering database (`symbols/symbols.tsv`): format, how names are added and merged, Ghidra/IDA/x64dbg exports, and how addresses reach the mods through byte patterns. |
| [LIVE-TO-RE.md](LIVE-TO-RE.md) | From a live symptom, a Player log line, or the overlay to the code: find the value, break on the write in x64dbg, open the RVA in Ghidra, add a `symbols.tsv` row, then reach it from a mod by byte pattern. Worked example: charged-attack action id `0x629d`. |
| [performance-features.md](performance-features.md) | Every EngineFix performance feature: what ships on, why, and where the code is. The settings table is generated from the ini. |
| [performance-measurement.md](performance-measurement.md) | How fps, CPU, and load numbers are measured, the A/B method, and the checks that keep a result honest. |
| [game-call-alignment.md](game-call-alignment.md) | Every place where a buffer of ours goes to a game function, whether it is aligned as the game needs it, and what a test's stand-in must check. |
| [FEATURES-BOSS-TRAINING.md](FEATURES-BOSS-TRAINING.md) | Every gameplay feature: Boss Match / rematch, Fight now, Train in arena, the boss catalog, Training mode, move controls, frame meter, style meter, soul cores and transformation, Player log. |
| [return-object.md](return-object.md) | The Return object after a fight: who owns it, how a mod uses it, how to test it in the game. |
| [ENEMY-AI.md](ENEMY-AI.md) | The Enemy AI mod: what each part does, what it takes from the shared tools, how its game code is found, its tests. |
| [FEATURES-ENGINEFIX.md](FEATURES-ENGINEFIX.md) | Every Nioh3EngineFix feature (performance, pacing, loading, PSO/shader work, reports), the Menu & Overlay tool (menu, overlays, update notice) and Nioh3CamKiProbe. |
| [save-library.md](save-library.md) | The Saves page's library: what happens when a virus scanner has a file open, whose lock it is, what a crash leaves behind. |
| [MOD-COMBOS.md](MOD-COMBOS.md) | Add a bonus between two mods: one `Combo=` line and one call, with an example to copy. |
| [TESTS.md](TESTS.md) | Offline tests and harnesses, the base-vs-candidate regression rule, the no-hardcode audit, and the live in-game test scripts. |
| [FORGE-LINUX-PARITY.md](FORGE-LINUX-PARITY.md) | What Mod Forge for Linux lacks next to the Windows one, and what each part needs. |
| [TODO.md](../../TODO.md) | Open work for contributors, by area. |
| [PLAY-AS-BOSS.md](PLAY-AS-BOSS.md) | Starter brief for a "play as a boss" mod: what is known about spawning, actors, input, forcing actions, AI, the game's own transformation mechanic and the camera, plus suggested approaches and the missing reverse engineering. |

Also read [CONTRIBUTING.md](../../CONTRIBUTING.md), [PUBLIC_EXCLUSIONS.md](../../PUBLIC_EXCLUSIONS.md) and
[docs/subsystems/](../subsystems/).

**Note on the source.** Some of these docs were written for release 1.8.40, when there were four `.asi` mods. Now there are 31 mods, 16 tools and
Core: [ARCHITECTURE.md](../dev/ARCHITECTURE.md). A few pages still mention an "older snapshot": that predates the last sync. Some project tools outside `mod/` (for example
the boss catalog generator `tools/rematch_catalog.py` and `tools/setup/`) are not published yet.
