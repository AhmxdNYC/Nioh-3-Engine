# The save library

Code: `mod/saves/savelib.cpp` (operations), `savetree.cpp` (files), `savelock_calc.h` (whose lock is it). Test: `mod/saves/tests/run_fault_test.py`.
Setup, import and backup each run on their own worker thread (`StartOp`), never on a thread of the game.

## Two programs, one library

The game's Saves page (title screen only; with a character loaded it shows one line) and the Saves page of Mod Forge (game closed only) use
the same library. Mod Forge's part: `launcher/forge-core/SaveLibrary.cs` (keep, start new, rename, delete), `SaveSnapshots.cs` (backups, switch),
`SaveImport.cs` (zip). Test that one takes what the other made: `mod/saves/tests/test_forge_library.py`.

- Same layout, same names (`ValidSlotName`), same `operation.lock`, at most 64 slots. `manifest.json` from Mod Forge also has `"whole": true`: it
  holds all of the save, also `Savedata_backup`. The game's code ignores that key.
- Without a library Mod Forge builds it beside its place and moves it there when the first slot is in it. An empty one is never left: the game
  makes its own first copy only while there is none.
- "Start a new save" keeps the current one as a slot, checks it, and then moves all characters away, also the game's copies in
  `Savedata_backup`. `SYSTEMSAVEDATA00` (settings) stays. `new-save.json` remembers the headers of the old characters: if one of them is back,
  Steam Cloud did it, and the page says so.
- Steam Cloud cannot be seen or stopped from outside. The player is told to turn it off before a new save.

## A file someone else has open

A virus scanner or an indexer opens new files for a moment. While any file inside a folder is open, Windows refuses to rename that folder
with error 5; a single file gives 32. So every rename, and the removal of our own lock, goes through `Patiently`: only these two errors are
tried again, every 100 ms for about two seconds after the first failure. The time counts for each rename, not for the whole operation.

- Before each try of a rename that publishes something, all checks run again: title screen and cancel (import, backup), source and copies
  unchanged (import, first setup), target still free. Nothing is ever replaced. The first setup has no title check.
- `WriteAtomic` replaces the library's own small files (receipts, manifests); it never writes into the game's saves.
- The lock is removed only if it still names this process. If it cannot be removed, one log line says so, the page tells the player that a
  restart frees it, and the next start removes it because its owner is gone.
- If a rename stays denied, the page shows one sentence that says whether the saves are unchanged. The log has the error number.

## What a crash or a refusal leaves behind

| Left over | Today |
|---|---|
| `<library>\slots\.stage-<32 hex>` | moved to `<library>\unfinished` by the next start or backup |
| `<library>.bootstrap-<32 hex>` (first setup) | stays: a full copy of the saves each time |
| `<save folder>.live-incoming-<32 hex>` (import) | stays: one profile |

### Proposal for the last two (not built)

Nothing is deleted. A later start moves such a folder to `<library>\unfinished` when all of this is true:

1. **It is ours.** The name is exact, with 32 hex digits, and it is a real folder, not a link. Proof inside or about it: for the first setup
   our marker in its `sandbox.json`; for an import a receipt in the library that names exactly this folder. The import must therefore write
   that receipt before it makes the folder; today it writes it afterwards.
2. **Nobody works on it.** An owner note, process number and start time as in `operation.lock`, says who made it, and `savelock::Gone` says
   that process is certainly gone.
3. **It can be moved.** The library exists and is on the same drive; the target name is free, or gets a random ending. Otherwise the folder
   stays and one log line names it.

Folders from versions without an owner note are only named in the log.
