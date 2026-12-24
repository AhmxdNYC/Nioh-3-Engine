## v2.0.29 — Boss instant reset, boss move picker, every boss reachable, fixes

### New (all OFF by default)
- **Boss instant reset** ([Summon] FieldBossReset, Shift + P): in a game boss fight (field bosses, mission bosses, duo / trio fights) a hit that would kill you resets the fight instead: full HP + Ki, back where you stood when the boss bar appeared, the boss refilled and back on his spot (his Dark Realm ended), your consumables and soul cores back to the fight start. The boss waits until you come close again. Offline only; Carnage / Depths bosses never.
- **Fresh round** ([Summon] FreshRound): a round reset in Training (lost round / retry) is a fresh fight: style meter, result card, Arts Proficiency, DPS meter and Attack names start over, Ki refilled. [Summon] BeatenNotice shows "round N starts again" on screen.
- **Pick a move to repeat by boss state** ([Summon] MoveStates): the move list knows which moves a boss uses in his regular, Dark Realm and low-HP states, and hides moves his AI never starts. A picked repeat keeps his Dark Realm up while it runs.
- **Boss move list** (Shift + M, [Practice] MoveListPanel): opens a Move list page in the mod menu for the boss you fight; pick a move and A repeats it. Keys are only read when it is ON.
- **Every boss reachable from the Boss tab** ([Rematch] AllBossRoutes): bosses with no mission of their own go to their own spot, or are summoned beside you. NativeBossRoutes takes you to the game's own open-field encounter instead.
- **Depths test boss** (Player Training Tools): load a Depths Floor Boss fight with a boss you pick from the 50-boss pool.

### Fixes
- Style meter: crouch cancels were never counted on the result card (the Summoning Seal throw has a new action id since the DLC2 game update).
- Attack names: attacks out of a dodge (Spear and others) and moves with no name are no longer listed.
- Rodrigo & Cerberus (DLC2 final boss): crash when a summoned boss was removed mid-fight; full HP after a lost round.
- Includes everything from earlier versions.

### How to Install / Update
- **Existing Users (Mod Forge v2.0.0+):** Open **Nioh 3 Mod Forge** and click **Check updates** / **Update**.
- **Fresh Install (Windows):** Download and run **`Nioh3-Setup.exe`**.
- **Fresh Install (Linux / Steam Deck / ROG Ally):** Run `python3 Nioh3-Setup-Linux.pyz`.
- **Manual Zip:** Extract **`Nioh3-2.0.29-full-install.zip`** directly into your Nioh 3 game folder (next to `Nioh3.exe`).
