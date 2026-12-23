# Soul core names from the game's own tables

A soul core item has no name text of its own. The name the game shows ("Summoning Seal: Yasha") comes from the yokai the core's
Summoning Seal spawns. Both the mods and the offline tool below follow that chain through the game's data tables, so nothing is
hard-coded per core and new cores from a patch or DLC get names too.

## The chain

Every table is a param file in the LFM archives: u32 magic `0x20042200`, u32 row count, rows from +8. At run time the game keeps
the same table at a GameData slot (GameData = the qword at exe+0x45B9E30).

| step | table (LFM path, GameData slot) | stride | fields |
|---|---|---|---|
| 1 | item table `/2E/D4E1DB3B...` (+0x68) | 0x1A0 | u16 +0x152 item id, u32 +0x64 = 900000000 for a soul core, u16 +0x180 soul-core key |
| 2 | soul-core table `/23/DAC95BA0...` (+0x118) | 0x54 | u32 +0x0C key, u32 +0x18 Yang item = the core's Summoning Seal item |
| 3 | seal item row (item table) | 0x1A0 | u32 +0x54 = the seal's spawn character id |
| 4 | character table `/C4/E1CBAE08...` (slot found at run time) | 0x398 | u32 +0x64 spawn id, u32 +0xA0 name text id (text group 1 = names, id >> 22 == 1) |
| 5 | text | | the game's text lookup (exe+0x5A4B04) live, or the archive_17 text files offline |

The character table has no fixed GameData slot in this code: the mod tries each slot and keeps the one whose rows hold the
chain's own spawn id with a group-1 name.

## In the mods

- `mod/soul_cores/soul_core_name.h` (steps 1-3) and `mod/common/chr_names.h` (step 4, shared with Training's enemy list): the chain as
  pure logic over a read callback (no game access), with `ScnAscii` turning the game's UTF-16 text (colour tags, accents) into plain ASCII for the overlay font.
  Tests: `mod/soulcores/tests/soul_core_name_test.c` (synthetic tables, plus the real param files when extracted).
- `mod/soul_cores/soul_core_swap_game.h`: the live reader (the guarded read and the text lookup are in `mod/common/chr_names_game.h`). Every read is SEH-guarded and read-only; the result is cached per
  item id. Two exports:
  - `Nioh3Training_SoulCoreName(itemId, out, cap)`: resolves on demand (used by the Boss Rematch soul core overlay,
    `mod/Nioh3BossRematch/src/soul_core_tuning_menu.h`). 0 = not known yet, the caller shows `Core <id>`.
  - `Nioh3Training_SoulCoreNameCached(id, bySpawn, out, cap)`: cache only, any thread, never touches game memory
    (used by Boss Rematch log lines, `mod/Nioh3BossRematch/src/main.cpp`). A game-thread prefetch fills the cache for every core
    once the item list is ready.
- Log lines in `Nioh3Training.log`:
  `SOULCORE name: core DFFB spawn 5B402 name id 8292503 -> Yasha` (one per core) and
  `SOULCORE name: 117 of 117 soul core names cached for the logs`.

A menu that lists cores (for example a pick-a-core list) gets names by calling `Nioh3Training_SoulCoreName` with the core's item
id through `GetProcAddress` on the Training module, the same way the overlay does.

## Offline tool (no game running)

```
py -I tools/re/soulcore_names.py <Nioh3 game folder> [--out soulcore_names.tsv]
```

Reads the three param files and the text straight from the game's archives (`tools/n3lfm.py`, `re/scripts_re/text_dump.py`) and
writes `core_item  spawn  name_id  name` for every soul core. Checked 2026-12-04 on game v2.02 (Linux Proton install):
117 cores, all 117 named, and every row (item id, spawn id, name id, name) equals the mod's live `SOULCORE name` log lines.

Two more helpers:
- `tools/re/core_chain.py <core id hex> ...` (Windows): walks steps 1-3 in a running game with ReadProcessMemory.
- `tools/soulcore/table.py cores.jsonl`: the soul-core timing survey table; its Name column comes from the `SOULCORE name` lines in
  that run's `logsnap/Nioh3Training.log`.
