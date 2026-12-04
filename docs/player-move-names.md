# Player move names from the game's own skill table

The player's current move is an action id (act) in the game's action tables. The act itself has no name. A move that is a skill
(martial art, Shadow Art, Deflect, Flux, grapple, skill-tree moves) carries a skill word in its action row, and the game's skill
table maps that skill id to a name text id. Basic light/heavy attacks, dodges, walking and idle carry no skill word, so the game
data has no name for them; the tools say so instead of guessing.

## The chain (live)

1. Player action object `P = [ctrl+0xE8]` (act id = dword `[P]`), its file row `R = [P+0x20]`, skill word = dword `[R+0xDC]`
   (the same word the game's AttackSkill condition reads). Read only when `[P]` equals the current act, so the next move's row is
   never charged to this one. Code: `SmSkillWord` in `mod/Nioh3Training/src/style_meter_game.h`.
2. Skill table at GameData+0x560 (GameData = the qword at exe+0x45B9E30; the game's own lookup at exe+0x280FF0 reads this slot):
   u32 magic `0x20042200`, u32 count, rows from +8, stride 0x94. The row whose u32 +0x00 equals the skill id (low 16 bits of the
   word) has the name text id at +0x0C and the description text id at +0x10.
3. Text via the game's text lookup (exe+0x5A4B04), turned into ASCII by `ScnAscii` (`docs/soulcore-names.md`).

Examples: Deflect skill 0x67D2 -> text 47703137 "Deflect", Flux 0x7603 -> 49224129 "Flux", Earthsplitter 0x490D -> 52496680.

The live reader is the Training `[Record] PlayerMoveNames` option (TASK #173206, files `mod/Nioh3Training/src/player_move_name.h`,
`player_move_name_game.h`, test `mod/Nioh3Training/tests/player_move_name_test.c`). 1 logs one line per named move,
2 also logs unnamed action changes, 0 (default) reads nothing:

```
PLAYERMOVE: act 0x61D7 skill 0x67D2 Deflect
PLAYERMOVE: act 0x2719 (no skill row: basic move, dodge or idle)
```

Status 2026-12-04: the code passes its offline test on the real skill table; the in-game check of the log lines has not been
run yet, which is why the offline tool below exists.

## Offline tool (no game running)

```
py -I tools/re/skill_names.py <Nioh3 game folder> [--out skill_names.tsv] [--skill 67D2 ...]
```

Reads the skill table (`/BD/055B6636...` in archive_03, the same bytes the game loads into GameData+0x560) and the English text
(archive_17, language picked by `re/scripts_re/text_dump.py`) straight from the game's archives with `tools/n3lfm.py`. Writes
`skill_id  row  name_id  name  desc_id`. Checked 2026-12-04 on game v2.02: 1101 skill rows, 911 with an English name;
Deflect / Flux / Earthsplitter give the ids above.

To name a move seen in a log or a probe: take its skill id (the low 16 bits of the action row's word at +0xDC) and look it up
with `--skill`. An act with no skill word is a basic move and has no name in the game data.
