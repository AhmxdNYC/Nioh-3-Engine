# v1.8.73

Boss keyboard shortcuts, boss HP / Ki numbers, Juggle Combo!, and the Dark Realm rows are back.

- Boss keyboard shortcuts in Training: keys 1 to 8 on the top row of the keyboard
- Boss HP / Ki numbers: a new Boss page toggle shows them next to the boss bars
- Dark Realm rows are back (the boss data file had lost its Dark Realm column), plus Enter now
- Juggle Combo!: hit an airborne human boss with 2 different moves for x1.2 points
- Level sync row shows the running mission's real setting
- Result card: Burst Counters get their own row, Flux 1 and Flux 2 sit together

Details:

- **Boss keyboard shortcuts:** in a Training session or Boss Match, with the game in front and the mod menu closed, the top-row number keys act on every live Training boss: **1** Stand still / Fight normally, **2** repeat its last move, **3** Ki break (its Ki is emptied so your next hit breaks it), **4** infinite health, **5** infinite Ki, **6** boss HP to 1/3, **7** Enter Dark Realm now, **8** Dark Realm whole fight on / off. A short line on screen confirms each press. Change the keys with `BossKey...` under `[Practice]` in Nioh3Training.ini, or turn them off with `BossHotkeys = 0`.
- **Boss HP / Ki numbers:** a new "Boss HP / Ki numbers" row on the Training menu's Boss page (off by default) shows each spawned boss's HP and Ki as numbers right of its bars, for example `HP 412,000 / 525,473 (78%)` and `Ki 2950 / 3472`. Display only. Move it with `BossNumbersX` / `BossNumbersY` under `[Practice]`.
- **Dark Realm rows are back:** since v1.8.70 the "Dark Realm whole fight" row never showed, because the shipped boss data file (Nioh3Training_actionsets.tsv) was an older one without its Dark Realm column, so every boss read as having none. This release ships the current file (38 bosses with a Dark Realm, Demon of Pride included).
- **Enter Dark Realm now:** a new row next to "Dark Realm whole fight" (Boss page and Boss Match fight settings) puts a boss that has a Dark Realm into it right away, with its own Dark Realm start. It then ends the normal way unless "Dark Realm whole fight" is on.
- **Level sync:** during a mission the Level sync row now shows the game's real setting, also when you chose level sync in the game's replay menu. Changing it applies to the running mission and is saved for Boss Matches.
- **Juggle Combo!:** when a human boss is in the air and you hit it at least twice with at least 2 different moves, "Juggle Combo!" pops and your moves score x1.2 on their own points until the boss lands. Yokai bosses do not count. Page 2 of the result card lists the extra as "Juggle Combos". Settings: `JugglePct`, `JuggleMinCm`, `JuggleHits`, `JuggleMoves` under `[StyleMeter]`.
- **Result card:** Burst Counters have their own row under Counters (they were shown in brackets), and Flux 1 / Flux 2 are listed together under Ki Pulses.
- **New settings are added to your ini files automatically.** Saved best-score cards still load.

Nioh3EngineFix.asi, Nioh3Training.asi, Nioh3BossRematch.asi and Nioh3Training_actionsets.tsv are new; the other files are the same as v1.8.72. Everything from v1.8.72 and earlier is included.

For a fresh installation use Nioh3-Setup.exe, Nioh3-Setup-Linux.pyz, or the full-install ZIP (includes the loader). The combined ZIP is an update payload; existing installs update through Nioh3Updater or the in-game Update page.

