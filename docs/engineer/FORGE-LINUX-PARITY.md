# Mod Forge: Linux next to Windows

What a player on Linux does not get, compared with Windows. Checked by reading the code on `feat/linux-fixes`.
Windows files are in `launcher/shrine/`, Linux files in `launcher/shrine/linux/`.
"Absent" means a search of the Linux code found nothing for it. Line numbers move; search for the name if one is off.

Linux has two UIs. The Tk window (`shrine_tk.py`) is the normal one. The web page (`shrine_web.py`) is the fallback when
Tk cannot open a window.

## Big gaps, both Linux UIs

Sorted by how much a player notices them. None of these are built.

| # | Missing on Linux | Windows | Linux | Rough idea |
|---|---|---|---|---|
| 1 | Updates: check, banner, changes text, mod update, Mod Forge update, automatic update | `ToolsView.cs:81`, `:180`; `UpdateCheck.cs` | absent | Port the check first and show a banner that opens the download page. Installing can call the Linux installer later. |
| 2 | Saves page: live slots, snapshots, restore, delete, zip export, slots kept by the in-game library | `SavesView.cs:43`; `SaveSnapshots.cs:167`, `:222`, `:271`, `:296`, `:306` | absent | New `save_snapshots.py` that finds the save folder inside the Proton prefix. Make a backup before every restore and refuse while the game runs. |
| 3 | Profiles: four presets, save the current state, edit, import, export, delete, restore defaults, apply | `Profiles.cs:43`, `:269`, `:306`; `ToolsView.cs:698` | absent | New `shrine_profiles.py` that uses the same files as Windows, so a profile works on both. Apply through `Library.set_enabled` and `write_ini_atomic`. |
| 4 | Launch Vanilla and Restore Mods | `VanillaLaunch.cs:28`, `:95`; `ToolsView.cs:69` | absent in the app. The mod ships `restore-vanilla.sh` and `put-mod-back.sh` | Port `VanillaLaunch.cs` with the same journal file and the same suffix, so either app can undo it. Outfits need `sync_package_rdb(root, True)`. |
| 5 | The in-game Outfits tab has no outfits. The game reads `shrine-outfits.tsv`, and only Windows writes it | `OutfitWardrobe.cs:202`; reader `mod/outfits/outfits_core.h:13` | absent | Port the table reader and writer. It reads the game's item tables, so it needs real game files to test. |
| 6 | Outfit options (choose a version of a part) | `RdbSkins.cs:1251` | absent. All option folders are read as one outfit and the first file with a name wins (`rdb_skins.py:237`, `:449`) | Port the option part of the import, the `features` list in `skin.json`, and one drop-down per option. |
| 7 | Body parts under an outfit: Hide, Show, Auto. Mask files are copied but nothing uses them | `RdbSkins.cs:968`; `OutfitBodyView.cs`; `BodyPartMasks.cs` | absent | Port `BodyPartMasks.cs` after options. |
| 8 | Which armor an outfit replaces ("equip one of these to see it") | `ModsView.cs:1043`; `BodyPartMasks.cs:705` | absent | Ship `armor_models.tsv.gz` with the Linux app and port the lookup. |
| 9 | Health check page | `DiagnosticsBundle.cs:120`; `ToolsView.cs:65` | absent. The parts exist: loader clashes, old mods, needs, key conflicts | One function that collects these parts, and a list in both UIs. |
| 10 | Support zip to keep, and the 30 second freeze capture | `DiagnosticsBundle.cs:338`, `:576`; `ToolsView.cs:67`, `:68` | absent in the UI. A report builds a zip to send (`shrine_report.py:823`) | A "save zip" button can reuse `build_bundle`. The capture needs its own work under Proton. |
| 11 | Own categories, moving mods between them, drag to sort | `Arrangement.cs:90`, `:102`, `:107` | Tk only reads the layout file (`shrine_lib.py`, `read_categories`). The web page ignores it | Port `Arrangement.cs` writes. Start with a "Move to" menu. Without a layout file, Linux also lacks the "Mod Packs" and "Graphics & Overlays" groups (`Arrangement.cs:18`). |
| 12 | Views All, Active, Disabled, Needs attention. Warning tags that jump to the problem | `ModsList.cs:210`, `:398`; `Reveal.cs:50`, `:78` | absent. The warnings themselves are now shown on the mod | Filter on the same warnings as `shrine_notes.mod_notes`. |
| 13 | "Launch with Nioh 3" and the button that copies the Steam launch option | `App.cs:113`; `ToolsView.cs:50` | absent. Only the `--launch-game` command exists | Copy button first. The option text must keep Proton's own command. |
| 14 | A multi-mod pack becomes one named pack on import | `Library.cs:1189`; `DropImport.cs:133` | absent. The files are placed as laid out (`shrine_lib.py`, `import_loose`) | Port `MultiModPackRoot` and save the result as a custom pack. |
| 15 | A note after Mod Forge itself crashed, with a report button | `ActivityLog.cs:114`; `App.cs:137` | absent | Write the error to the Mod Forge log and show a banner at the next start. |
| 16 | Mod icons, sounds, the automatic update and sound switches | `Names.cs:193`; `App.cs:93`, `:102` | absent | Low value. |

## Smaller gaps still open, both Linux UIs

- Numbers in the ini of a third-party mod get a slider on Windows (`Settings.cs:1365`). Linux shows a text box.
- The import result box lists every note and refusal on Windows (`ModsView.cs:372`). Linux shows the first one in the status
  line. All of them are in the activity log.
- "Not now" on a notice (`ModsView.cs:1303`): absent.
- The game version line (`App.cs:669`): absent. `shrine_lib.game_build_label` is only used for reports.
- A settings button and the hotkeys on each mod: absent.

## Only the Tk window lacks it (the web page has it)

- Charts of a mod. Web: `/api/chart`. Windows: `SettingsView.cs:430`.
- Section buttons on long settings pages. Web: `renderSettings`. Windows: `SettingsView.cs:328`.

## Only the web page lacks it (the Tk window has it)

- Categories from the layout file.
- A folder picker. The path must be typed.
- A "Turn off" button on the old-mod banner. The switch of each mod works.

## Linux has it, Windows does not

- Launch with a custom command also takes `NAME=value` words, adds the DLL override the loader needs and explains it
  (`shrine_launch.py`).
- Launch offers to end a running Nioh 3 and then starts it again. Windows only says that it is running (`LaunchWith.cs:228`).
- The web page as a fallback, and a desktop entry that takes dropped files (`shrine_lib.ensure_linux_desktop_entry`).

Not a gap: starting `Nioh3.exe` directly is Windows only. On Linux the game needs Proton.

## Coming in other branches

- `feat/forge-menu-ini`: settings and keys of the mod menu use the ini the game reads.
- `feat/reports-dll`: the Reports module in the catalog, and the settings of all our mods in a report.

## Closed on feat/linux-parity

- Tk window: Mod Packs. Create, edit, ungroup, a card that opens and closes, one switch. A closed card names the members that
  have a warning. A search shows each hit on its own row.
- Tk window: "Starts off in-game" with an "Enable at start" button.
- Both UIs: turning a pack off asks first when that turns off mods outside it. A pack with outfits is refused as a whole while
  the game runs.

Still different from Windows for packs: a new pack is not moved into the "Mod Packs" category (Linux does not write the layout
file), and the smaller groups inside a pack have no own card or switch.

## Closed on ally/forge-parity

Both UIs:

- Text settings of third-party mods can be edited. They were read-only.
- Reset for one setting. For third-party inis the first seen value is the default, kept in `shrine-defaults.json` like on
  Windows (`ini_defaults.py`).
- A true/false setting keeps the words the ini uses. Linux wrote 1 or 0 over them.
- A line on a settings page when its mod is off, or needs a mod that is off (`shrine_notes.py`).
- Warnings on a mod: needs another mod. Outfits have no overlap warning (feat/outfit-groups): one that the newly turned on outfit
  covers completely is switched off, and the message names it.
- Outfits in groups by game: Nioh 3, Nioh 2, Nioh 1, also when empty (`outfit_origin.py`, same rule as `OutfitOrigin.cs`).
- The outfit turned on last wins, like on Windows. Linux used the folder name.
- Turning an outfit on or off on Linux keeps the options and body parts chosen on Windows. Linux deleted them from `skin.json`.
- Outfits cannot be switched or deleted, and mods cannot be deleted, while the game runs.
- Reset all keybinds at once.
- The auto-fix choice is kept (`forge-prefs.json`, same keys as Windows).
- The description of a mod. In the Tk window it is under "details".

Tk window: one-click Off for a key, Reset for the keys of one mod, Ctrl+F, more file types in Browse, a key set in the dialog
is written to the activity log, no empty extra window when the drag and drop library cannot load.

Web page: search, rename, set or clear keys, Reset section, Advanced, Disabled mods, the question before other mods go off
too, the choice to delete the settings file, the old-mod banner, the Outfit mark, a line while the game runs, clash names on
launch. Mod names are now shown as text and cannot run as page code.
