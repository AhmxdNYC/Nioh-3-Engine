# The shared Mod Forge app: what it must do

Every function of the two Mod Forge apps of today. W = the Windows app (`launcher/shrine/*.cs`), L = the Linux app
(`launcher/shrine/linux`), WL = both. Where Linux has less today, see `docs/engineer/FORGE-LINUX-PARITY.md`; the shared app gives
both systems all of it.

A line is ticked only when a test covers all of it **with the real core**; "Test:" names the file in `tests/`. Mods with its dialogs, Settings,
Hotkeys, Saves, Folders and Tools run on the real core, on made-up game folders in both layouts.
"Screen:" under a line means it is built and tested (test file in `tests/`), but not all of the line is covered; "Needs" says what for the
rest. File names with a line are the Windows code (`launcher/shrine`, lines of commit 3f22c07d0).

## Window and start

- [x] WL Finds the game folder by itself; remembers it; a page to choose it when there is none
  Test: StartTests (Linux; the Windows places are tested in the core).
- [x] WL Choose game folder, open game folder, the folder shown under the entry
  Test: StartTests (with the button and in the menu, in the dialog of Linux), ShellTests (open, the folder under the entry).
- [ ] W Own title bar: move, snap, resize, minimize, maximize, close; opens in the middle; smallest size 1000 x 640
  Screen: WindowTests (minimize, maximize, restore with its own picture and name, close, smallest size, asks for the middle of the screen). Needs Windows: move, snap, resize, and where it opens.
- [x] L Opening, looking at every page and closing changes no file of the game or a mod; its own: the activity log, and icons for mods that have none. What an older version left is still
  repaired (WindowTests, OutfitTests). `LaunchModForge` is only written by its switch, only that value (note, BOM, line ends and old letters stay), and never makes an ini without our mods
  Test: StartTests, `forge-core-tests/MorePageTests.cs` (both layouts, five kinds of ini). `shrine-forge-path.txt` is tested only where the tests run in a Windows program named `Nioh3ModForge.exe` (`forge:build-verify`). The old window has the same fix, compiled by nobody here.
- [x] W Reads everything again when the window comes back to the front and a file changed meanwhile
  Test: RealModsTests. Like today it looks at the settings files and the list of what is on; a new mod file needs "Refresh list".
- [x] W The logo in the title bar
  Test: WindowTests (loaded and drawn, at 1280 x 800 and 1000 x 640).
- [x] W A clicked button keeps no gold ring; the arrows, Tab and a controller show one
  Test: WindowTests (also a click on the button that has the ring; a controller sends the arrows).
- [x] WL Ctrl+F goes to the search of the page; Escape clears it. On Saves, Folders and Tools it is the one for mods: typing leads to the list
  Test: SearchTests (from anywhere on the page; an open card, menu or a key that is waited for comes first).
- [x] WL Says at the start what it repaired in the loader files
  Test: WindowTests (two ASI loaders, both layouts; nothing is said when nothing was repaired).
- [x] WL Message after every action, in the footer where it covers nothing, with a longer time for longer texts; a click hides it; it stays while the mouse is on it
  Test: WindowTests (in real time), MessageTests (never over a page, a click hides it), ShellTests (busy note, badge, version, last launch at 1000 x 640).
- [x] WL Badge while the game runs: "Live" or "Next launch"
  Test: ShellTests ("Next launch" on Linux; "Live" is the core's, tested there).
- [x] W Footer: installed game version, active mods, last launch
  Test: ShellTests, StartTests.
- [x] W More menu: supported game versions, the player's own one marked
  Test: StartTests.
- [x] W More menu: key that opens the in-game menu; a click goes to its hotkey
  Test: ShellTests.
- [x] W Note after Mod Forge itself crashed, with Report and Dismiss
  Test: ShellTests.
- [x] W Every crash of Mod Forge itself is written down: in a thread, in a forgotten task, before the window is there; without private data, never in the way of the end
  Test: `forge-core-tests/CrashTests.cs` (programs that really end by it), ProgramTests (the real program that cannot open its window).
- [x] W One window beside the game: `--check-update-prompt` asks nothing while a Mod Forge is open; not held any more after a crash
  Test: CommandLineTests, `forge-core-tests/CrashTests.cs`, tests/start-finished.sh (ended from outside). On Windows it is the name the old app uses; old and new beside each other need Windows.
- [ ] W Sounds, and the switch for them
  Screen: ToolsPageTests, ShellTests (the switch; a page picked in the sidebar plays its sound). Needs Windows and ears: the sounds.
- [x] WL Activity log of every action; errors land in it
  Test: WindowTests, CommandLineTests, ClickTests. Every button, switch and menu entry writes one `UI_CLICK` line, by mouse, keyboard or pad (as
  LaunchWatch.cs:32-61), but never a name the player typed. A slider or a number writes one line of its value when it stands still or the window closes.
- [ ] WL Repairs old copies of our mods at start; refreshes old outfit body masks
  Screen: CommandLineTests (old copies), OutfitTests (missing outfit files are built again at start). Needs the tables of the real game: old body masks. The core does it (RdbSkins.cs:972).
- [ ] W Start menu entry; L desktop entry that takes dropped files
  Screen: InstallTests, StartTests (files given at the start are installed, or wait for the game folder); the entry itself is tested in the core. Needs Windows: the Start menu entry.
- [x] W `--launch-game`, `--check-update-prompt`, `--after-update`, `--root`, `--settings`; L `--launch-game`
  Test: CommandLineTests (made-up answers and a made-up start). The old Linux app never had a `--check` or `--game`.
- [x] WL `--selftest`: the check of a finished build. Opens every page of the real window on a made-up game without showing it, prints
  `SELFTEST OK` or `SELFTEST FAIL: <reason>` and ends with 0 or 1, after 30 seconds at the latest
  Test: ProgramTests (every page, a page that throws, an error the core only wrote down, one that hangs, no display, nothing left behind). As
  shrine_tk.py:2146-2165; the checks of Selftest.cs are the tests here and in the core. On Linux it needs an X display (Xvfb is enough). On Windows: ProgramTests.
- [x] WL `--tab mods|settings|keybinds|saves|folders|tools|uninstall` opens a page, `--search TEXT` types into its search
  Test: CommandLineTests.
- [x] WL `--shot FILE` makes a picture of the window and ends; no look for updates, no menu entry
  Test: CommandLineTests, tests/start-finished.sh (the finished program). The pictures of every page and dialog are made by Pictures.
- [x] WL Old shortcuts still work: `--port`, `--web` and `--no-browser` are ignored with their value, any other unknown option too; one line in the activity log.
  A mod file after an unknown option is still installed
  Test: CommandLineTests, `forge-core-tests/ShellTests.cs`.
- [x] L Says why on the desktop when no window can open (`shrine.sh:14-39`)
  Test: ProgramTests (the real program without a display, with stand-ins for zenity, kdialog and notify-send).
- [ ] L The web page as a fallback when no window can open: decide if the new app still needs it
  The user decides.

## Mods: the list

- [x] W Views All mods, Active, Disabled, Needs attention, each with its number
  Test: ModsPageTests, RealModsTests.
- [x] WL Search by name, nickname and file; the count says how many match; a note when nothing does
  Test: ModsPageTests, RealModsTests.
- [x] WL Groups: packs, own categories, Skins, Graphics & Overlays, Other mods; "5/7 active"
  Test: ModListTests.
- [x] WL Outfits under Nioh 3, Nioh 2, Nioh 1, also with no outfits; "Other" only when it has some
  Test: OutfitTests.
- [x] WL Parts inside a pack (quality of life, HUD, combat), each can be closed
  Test: ModsPageTests.
- [x] A tool with switches is a group of them (Menu & Overlay); a tool without any is not shown (new)
  Test: RealModsTests (both layouts).
- [x] W Groups start closed; a search or a view opens them; closing one there is remembered for that view, and a new search opens it again
  Test: ModListTests, ModsPageTests, SearchTests.
- [x] W Expand all, Collapse all
  Test: ModsPageTests.
- [x] L The details of all mods with one click
  Test: ModListTests. As shrine_tk.py:1574-1577; only the mods the list shows.
- [x] WL Switch of a mod; also features inside a mod, live while the game runs
  Test: RealModsTests, ModListTests.
- [x] WL Turning off a mod others need asks first and names them; turning one on turns on what it needs
  Test: RealModsTests.
- [x] WL Two copies of a mod: "Conflict", no switch, show the files
  Test: ModsPageTests (tag, no switch), RealModsTests (show the files).
- [x] WL Turn all on, turn all off for a group or part; Enable all mods, Disable all mods (two entries here), Reset all mods
  Test: RealModsTests.
- [x] WL Outfits and deletes are refused while the game runs
  Test: ModListTests. "All mods" and pack switches with outfits in them: being fixed in the core.
- [x] WL The outfit turned on last wins; one it covers completely is switched off, and the message names it
  Test: ModListTests.
- [x] W Warning tag on a group, warnings on a mod; a click goes to the spot, opens it and lights it up:
  Test: ModListTests (each kind has its tag, a click leads there), ModsPageTests, NoteTests (scrolls, takes the keyboard, 2.6 s lit, 0.9 s fade).
  - [x] WL needs another mod
  - [x] WL hotkey conflict
  - [x] WL starts off in-game
  - [x] WL made for an older game version
- [x] W Notices in Needs attention with a button and "Not now"
  Test: ModListTests, ModsPageTests.
- [x] WL Notice: extra mod loader, park it; old mods, turn them off
  Test: RealModsTests (the loader), ModListTests (old mods).
- [x] WL Refresh list
  Test: RealModsTests.

## Mods: one mod

- [x] WL Details: type, description, file, size, live in-game; the list of all its files, folded away (new)
  Test: OneModTests (also a list of 46 files with the arrows alone, at 1000 x 640), KeysOnlyTests, ModListTests (live in-game).
- [x] W Keys and a settings button in the details; both lead to the right place
  Test: OneModTests, SettingsPageTests.
- [x] WL Bonus lines with other mods, lit or dim
  Test: RealModsTests.
- [x] WL Rename; W change icon (library, own emoji, clear)
  Test: OneModTests, DialogTests, NoteTests.
- [x] WL Delete, with the choice to delete the settings file too
  Test: OneModTests (files compared, both layouts), DialogTests.
- [x] WL Start it on (`enabled_at_start`)
  Test: ModListTests.
- [x] W Three-dot menu and right-click menu on mods, parts and groups
  Test: OneModTests, MenuTests, KeysOnlyTests.
- [x] W Outfit: which armor it replaces
  Test: NoteTests.
- [x] W Outfit: options, one list per option; changing one rebuilds the outfit
  Test: RealModsTests.
- [x] W Outfit: body parts Auto, Hide, Show; reset all; the open tab of every outfit is remembered
  Test: NoteTests. Follows OutfitBodyView.cs:17-168
- [ ] W The table of outfits for the in-game Outfits tab
  Needs the tables of the real game: without them the core writes none (OutfitWardrobe.cs:207). The app has no part in it.
- [x] Why outfits are not shown in the game, at their group; said once when they are ready again (new)
  Test: OutfitTests (both layouts, 1280 x 800 and 1000 x 640).

## Mods: sorting and packs

- [x] W Categories in the sidebar with numbers; show one; make a new one
  Test: ModsPageTests, SortingTests, RealModsTests. Follows ModsView.cs:245-251, 263-269
- [x] W Drag a mod or pack to another place or category; "Move to category"
  Test: SortingTests. Follows ModsView.cs:1218-1284, App.cs:257-268, 403-412; ModsList.cs:112-114, 197, 260, 354, 389
- [x] WL Mod packs: new, edit, rename, ungroup, one switch
  Test: DialogTests, RealModsTests. Follows ModsView.cs:626-798
- [x] W A dropped pack of several mods becomes one named pack
  Test: InstallTests.

## Mods: installing

- [ ] WL Drop files or folders anywhere on the window; Install mod opens a file picker
  Screen: NoteTests (drop, also names in capitals), InstallTests, FileDialogTests (the dialog of Linux). Needs Windows: its own dialog.
- [ ] W Drop out of an archive program (WinRAR, 7-Zip): the files are kept while it deletes its own
  Screen: NoteTests (gone right after the drop), `forge-core-tests/DroppedFilesTests.cs` (names, folders, big files, nothing left, a disk without hard links).
  Needs Windows: which programs give real files, and the hard links there.
- [ ] W Drop out of Explorer's view into a zip: names and contents only, no files; unsafe names, too much of it and contents that cannot be read are refused, and it says so
  Screen: NoteTests (a made-up drop of that kind), `forge-core-tests/DroppedFilesTests.cs` (folders, names, limits, nothing left). Needs Windows: Explorer itself.
- [ ] WL .asi, .dll, .addon64, .zip, .rar, .7z, folders, outfit mods
  Screen: InstallTests (all but .rar and .7z). For .rar and .7z the core part is tested with the real programs (#212159, `forge-core-tests/ArchiveTests.cs`); the tests here run without one.
- [ ] WL Nioh 1 and Nioh 2 outfit mods (3DMigoto .ini with .vb and .ib) are converted and come in as an outfit, off; experimental (new)
  Test: `forge-core-tests/Nioh2Tests.cs` (all on made-up files). Not seen in the game yet.
- [x] WL Combo trials (.txt), by their content: into the trials folder of Combo Trials, never over a file; a broken or newer one, or a missing mod, is told; "Open trials folder" on the card (new)
  Test: InstallTests (both layouts), `forge-core-tests/TrialTests.cs` (format, names, refusals, a full folder), `test_shrine.py` TrialFormatTests (same rules as the mod's own headers).
- [x] W The result lists every note and refusal and closes by itself; the countdown waits under the mouse
  Test: NoteTests. Follows ModsView.cs:276-362; Window.xaml:1025-1039
- [x] WL A failed install puts everything back
  Test: InstallTests (every file and folder, both layouts).
- [x] WL Outfit addresses are converted; no file lands outside the game folder
  Test: InstallTests.
- [x] WL Auto-fix of ASI and dinput8 loaders, and the switch for it
  Test: InstallTests (on and off), ToolsPageTests, ShellTests (the switch).

## Settings

- [x] WL Every setting of every mod by section; search; numbers of settings
  Test: SettingsPageTests, KeysOnlyTests, SpeedTests. Follows SettingsView.cs:55-330
- [x] L Each setting is on one page: one that a mod's manifest names as its own is on the page of that mod, also when the catalog has it with Engine Fix
  Test: `forge-core-tests/SettingKindTests.cs` (all our mods as they are in the repo, both layouts).
- [x] L A change keeps the rights of the file (Linux), the end of every line, the BOM and letters that are not UTF-8; links are left alone
  Test: `forge-core-tests/SaveTests.cs` (ini, yaml, Nioh3Engine.ini, arm at start). Not tested: the menu key of SkillMod with old letters.
- [x] L SkillMod.yaml (and any mod's yaml) indented with tabs, or tabs and spaces: its settings are listed; a change and Reset touch the value alone, tabs stay
  Test: `forge-core-tests/SaveTests.cs` TabbedYamlTests.
- [x] WL Kinds: switch, number with slider, text, list, key; description, range, live or next launch
  Test: SettingsPageTests. Follows SettingsView.cs:563-818
- [x] WL A colour of a mod (`Type=color`): the shared colours in its list, a swatch of what it is now, and hue, saturation and brightness under it for "My own colour"
  Test: SettingsPageTests, `forge-core-tests/SettingKindTests.cs`.
- [x] W Slider for numbers in the ini of a third-party mod
  Test: SettingsPageTests.
- [x] L Such a number takes whatever is typed, also below, above and between the steps of the slider, and words; the slider stretches. Only a range a manifest or the catalog states limits it
  Test: SettingsPageTests, `forge-core-tests/PageTests.cs` (files compared: opening the page, saving another setting and Reset change no such value).
- [x] L The box shows the saved value at once (1,5 becomes 1.5), and a number set to 0 or 1 is not a switch at the next reading; a switch stays one. What decides: what the mod itself
  says (the settings file as shipped beside it, `<ini>.default`, with `; Type: number` where needed), then the
  first value, a line that is commented out, another value it had when Mod Forge saved it (shrine-defaults.json), and only then the value it has now
  Test: SettingsPageTests, `forge-core-tests/SettingKindTests.cs` (our inis as shipped with 0 and 1 everywhere, an older mod without `.default`, a foreign ini and yaml, SkillMod, a profile). Not known: a foreign setting
  first seen as 0 or 1 whose other value came and went without a save in Mod Forge; it is a switch. The old window with this is not tested here.
- [x] WL Reset one setting, reset section, reset page (both ask first); Advanced on or off
  Test: SettingsPageTests. No made-up mod has a section with advanced settings: for a section that part is not tested. SettingsView.cs:23-54, 636-662
- [x] L Reset writes the default as it is, without a step, a range or another word for on or off
  Test: `forge-core-tests/SettingKindTests.cs` (every setting of our mods, and odd ones of another mod).
- [x] WL A line when the mod is off or needs one that is off
  Test: SettingsPageTests.
- [x] W Section buttons on long pages; open the ini file
  Test: SettingsPageTests. That the right file is asked for is tested, not the program that opens it.
- [x] W Charts of a mod
  Test: SettingsPageTests. Follows SettingsView.cs:430-560
- [x] WL Comments, order and the words of a third-party ini stay as they were; writing is all or nothing
  Test: SettingsPageTests.
- [x] WL A change in the running game or another program is not overwritten
  Test: SettingsPageTests (read when the page or the window comes back; kept when the player changes something else meanwhile).

## Hotkeys

- [x] WL All keys and pad buttons by mod, also what an installed mod declares in its manifest; search by mod, action, key or "conflict"
  Test: ManifestHotkeyTests (core), HotkeysPageTests, KeysOnlyTests, SpeedTests. Follows KeybindsView.cs:178-385
- [x] WL Set a key by pressing it; cancel; turn off; keys that cannot be used are refused. Backspace turns off; for a mod that reads them there
  are "Use Backspace" and Ctrl, Shift or Alt alone
  Test: HotkeysPageTests. Follows KeybindsView.cs:103-175, 452-560 and linux/shrine_tk.py:1069-1150
- [x] WL Reset one, reset the keys of a mod, reset all
  Test: HotkeysPageTests. Follows KeybindsView.cs:71-81, 310-335, 430-600
- [x] WL Conflicts: list, jump to the other one, solve all by itself; number in the sidebar
  Test: HotkeysPageTests. Follows KeybindsView.cs:59-69, 83-101, 230-280, 606-616; Reveal.cs:78-86
- [x] WL Show the keys of disabled mods; tags "Mod off", "Feature off", "Changed", "Gamepad"
  Test: HotkeysPageTests. Follows KeybindsView.cs:45-52, 283-300, 595-625

## Saves

- [x] W Finds the save folder; slots with their account; open the folder
  Test: SavesPageTests (Linux; also without saves and without a game folder).
- [x] W Snapshots with a name; restore (with a backup first); delete; export as zip
  Test: SavesPageTests (files compared before and after, a No changes nothing; the question names the slots a restore removes, also 60 of them), FileDialogTests.
- [x] W Slots of the in-game save library; switch to one
  Test: SavesPageTests.
- [x] Keep the current save under a name; start a new, empty save; rename and delete named saves, never the one in use (new)
  Test: SavesPageTests; SaveLibraryTests and SaveNewTests in forge-core-tests; mod/saves/tests/test_forge_library.py (the game's own code takes what Mod Forge made).
- [x] Import a zip made with Export .zip; a save of another Steam account is said first (new)
  Test: SavesPageTests; SaveImportTests in forge-core-tests (broken, foreign and dangerous zips).
- [x] Saves stands under Hotkeys in the sidebar of the Mods page (new)
  Test: SavesPageTests, ShellTests (sound).
- [x] W Restore and switch are refused while the game runs; a snapshot can still be taken
  Test: SavesPageTests (also when the game starts while the question is open). Deleting a snapshot stays allowed, like today.
- [x] While a copy runs that is shown and the other actions wait (new)
  Test: SavesPageTests.

## Folders

- [x] WL Every folder and file the mods use, with what it is; open, copy path
  Test: FoldersPageTests (Linux; that the right path is opened is tested, not the file manager). On Linux the names have `/`.
- [x] W Browse files; refresh
  Test: FoldersPageTests; what Install mod does with the files: "Mods: installing".

## Tools

- [ ] WL Launch the game; Launch with Steam, the game directly (Windows) or an own program with arguments and folder
  Screen: ToolsPageTests, StartTests, CommandLineTests (Steam and an own program, up to what is started). Needs Windows: the game directly. Needs the real game: a real start.
- [x] L Own command takes `NAME=value` and adds the DLL override; the page shows the variables it sets
  Test: CommandLineTests, ToolsPageTests.
- [x] L The own program runs in a session of its own and writes nothing into our terminal; it goes on when Mod Forge or the terminal closes; one that cannot start is told
  Test: `forge-core-tests/MorePageTests.cs` (a script that is really started). Closing the terminal was tried by hand with the built program.
- [x] L Mods that clash are named at the launch button, and it says "Launch anyway"; it never blocks the launch
  Test: ShellTests (1280 x 800 and 1000 x 640, long names, with keys), Pictures, `forge-core-tests/MorePageTests.cs`. As shrine_tk.py:1945-1956.
- [x] WL Ends a running game after asking, then goes on
  Test: ShellTests (for an update that waits, and Launch with a game that hangs: cancel, end and start again, one that does not end). The game is made up; how a real one is asked to close is the core's (GameClose.cs).
- [x] WL While the game runs the launch button is "Stop Nioh 3": it asks, asks the game to close, and ends it when it does not
  Test: ShellTests, `forge-core-tests/GameButtonTests.cs` (every state). The game is made up.
- [x] WL Last launch: what loaded, what failed, crashes; details can be copied
  Test: ShellTests (one mod failed, copy), CommandLineTests (a crash).
- [x] W Launch vanilla and Restore mods, with the same journal and names as today
  Test: ShellTests.
- [x] W Copy the Steam launch option
  Test: ToolsPageTests (clipboard of the tests).
- [ ] W Updates of the mods and of Mod Forge: check, banner, changes text, install, dismiss, outcome after the restart
  Screen: ShellTests, ToolsPageTests (check, for both or for one line alone, both lines, changes, dismiss, the game in the way, the window closes for it), CommandLineTests (the outcome after the restart).
  Needs a real release: downloading and installing one here. For Mod Forge itself the core tests it with a server on this PC (`forge-core-tests/SelfUpdateTests.cs`).
- [x] L A start of the game through Mod Forge waits for nothing: no look for updates and no question, until the player turns that on. Never the Windows updater
  Test: CommandLineTests.
- [ ] W Check at start, check when the game starts, and the switches
  Screen: CommandLineTests (at the start of the game, and both switches), DialogTests, HookTests (the question), ToolsPageTests (the switches).
  Needs the internet: the check when the window opens. It is off in the tests, together with the entry in the menu of programs.
- [x] W Profiles: presets, save the current state, apply, edit, import, export, delete, restore defaults
  Test: ToolsPageTests.
- [x] W Health check
  Test: ToolsPageTests.
- [ ] W Support zip; freeze capture of 30 seconds
  Screen: ToolsPageTests (the zip; the capture with its progress and result, a page left meanwhile, a game that does not start). It has no cancel, like today. Needs the real game: what it sees there.
- [x] WL Report a problem: text, contact, what is sent, private data removed, sent or saved to disk; the switch for sharing data
  Test: ShellTests (text, counter, contact, category, sharing, what is included), SendTests (sent, an error, no site, sharing off; against a stand-in
  on this PC, offline: no user name, home folder, PC name or Steam id in what arrives).
- [x] L What is in a report as in the old Linux app: versions or build dates of all mods, Mod Forge's own crashes counted, the system with its Proton, `modforge-linux`; the summary also when
  the files are too big to go along. An account named like the distro: the line says what the system is built on instead
  Test: `forge-core-tests/ReportTests.cs`.
- [x] WL Source link
  Test: ShellTests.

## Uninstall (new)

- [x] WL Easy to find: at the end of the sidebar of every page, and in the More menu
  Test: UninstallTests (every page, 1280 x 800 and 1000 x 640).
- [x] WL Two ways: keep the settings, or everything; what goes, comes back and stays is listed before
  Test: UninstallTests (Linux, both layouts, files kept in a folder or in the trash).
- [x] WL A question first; a no changes nothing; it says what is in the way
  Test: UninstallTests.
- [x] WL Afterwards only its result and Close; nothing is written any more
  Test: UninstallTests.
- [x] WL One that was cut off is taken back at the next start
  Test: UninstallTests.
- [x] L What .NET unpacked for the program (`~/.net`) goes after it has ended; other programs' folders there stay
  Test: tests/uninstall-finished.sh, with the finished program.
- [x] W The same in `%TEMP%\.net`, and the helper that deletes the running program; shortcuts in the Start menu and on the desktop
  Test: tests/finished_windows.py, with the finished program.
- [x] WL Mod Forge goes on working when Setup or the updater replaces it while it is open
  Test: tests/finished_windows.py (Windows), tests/replace-finished.sh (Linux: Setup's own code puts the newer one there; the next start is that one, never half a file).
- [ ] W The real Recycle Bin (the demo and the tests use a made-up one, `ForgePlatform.TrashFolder`, or keep the files in a folder)
  Needs Windows.

## New in this app

- [x] Everything works with the keyboard alone, in reading order
  Test: KeysOnlyTests (the arrows and Tab reach everything on every page, in the More menu and in seven dialogs; Tab goes in reading order), ShellTests, UninstallTests, DialogTests.
- [ ] Everything works with a gamepad
  Screen: with the keys Steam Input sends, KeysOnlyTests, SavesPageTests, ToolsPageTests (from start to end). Needs a real controller; text is typed with Steam's own keyboard.
- [x] Fits 1280 x 800 (handheld) and 1920 x 1080
  Test: Pictures (every page looked at in both sizes), MenuTests (every menu inside the window at 1200 and 1280 x 800, scrolls at 1000 x 640).

## Still missing next to the two old apps

Only one function is not there: the web page of the old Linux app (`--web`, and as a fallback when no window can open). The user decides.

Built, but not proven here:

- Needs Windows: its file dialogs, the game started directly, sounds, the Start menu entry, the real Recycle Bin, move, snap and resize; a drop out of
  WinRAR, 7-Zip and the Explorer's own zip view; the old and the new app beside each other when the game starts.
- Needs the real game, a release or the internet: a real start, the freeze capture of a game that hangs, installing an update.
- Needs a real controller.

Different on purpose: the picture of `--shot` has the whole window in the size it opens with; `--tab` knows all pages.
