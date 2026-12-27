## v2.0.30 — Burst Counter and Stone of Penance fixes, boss combo repeat, start before the gate

### Changed: dying in a Boss Match
- **When you die in a boss fight** (Player Training Tools, [Summon] DeathInBossFight): the default is now **normal death**: the game's death screen and shrine respawn, and the Boss Match ends. Before, a lethal hit kept you alive and restarted the round. Set it to **reset the round in the arena** to get that back.
- This also applies to the boss instant reset (FieldBossReset): a lethal hit only resets the fight when this is set to reset. Infinite health (Shift + 9) and Boss Rush are unchanged.

### Fixes
- **Style meter:** Burst Counters against red attacks that can be blocked (Rodrigo's, for example) counted as plain Counters. They now count as Burst Counters and pay the burst bonus.
- **Stone of Penance:** the menu row showed "?" on the current game version. The row and the result card read the right place again.
- **Repeat move:** the delay counts from the real end of the move, not about 6 seconds later. The default delay is now 2 s (was 1 s); a delay already in your settings is kept.
- **Boss Match:** a boss the mod lost track of after a round reset is picked up again. The Stand still key now says why when there is no session.
- **Move list:** Rodrigo's big fire explosion, fireball blast and fire combo are listed as attacks.

### New
- **Combo repeat:** Repeat move replays a boss's whole combo, also under Stand still. Rodrigo's combos have their own rows on the Move list page (Shift + M, needs [Practice] MoveListPanel = 1).
- **Shift + 2** repeats the boss's whole last chain. Press it again within 2 s for the chain before it.
- **Rodrigo's fire phase:** its moves are on the Move list page, with a row to start the phase now.
- **Start before the boss gate** (Player Training Tools > Boss start, OFF by default): start 3 m outside the boss's area and walk in. Resets and Boss Match rounds go back there too. 13 bosses have a gate point; the others start at the shrine.
- **Shift + P** during a fight resets it right away (any Boss Match round, or a game boss fight with the instant reset on). Outside a fight it still switches the instant reset on / off.
- **Journey line on each boss's page** (Boss tab): pick the Journey for that fight, from the ones your save has unlocked.
- **Shift + J:** your damage x100 on / off. Offline only, OFF at every game start, and the style meter pauses while it is on. Move or remove the key with [Practice] KeyDamageBoost (0 = no key).

### Good to know
- These changes passed the offline tests, but most are not confirmed in game yet, including both fixes at the top of the list. Please report anything odd.
- Includes everything from earlier versions.

### How to Install / Update
- **Existing Users (Mod Forge v2.0.0+):** Open **Nioh 3 Mod Forge** and click **Check updates** / **Update**.
- **Fresh Install (Windows):** Download and run **`Nioh3-Setup.exe`**.
- **Fresh Install (Linux / Steam Deck / ROG Ally):** Run `python3 Nioh3-Setup-Linux.pyz`.
- **Manual Zip:** Extract **`Nioh3-2.0.30-full-install.zip`** directly into your Nioh 3 game folder (next to `Nioh3.exe`).
