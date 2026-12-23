# Nioh3EngineFix - user guide

Engine fixes for **Nioh 3 (Steam)**. Each patch turns on only when its own bytes are in that game file. Everything is applied in the game's memory while it runs; no game file is
changed except the optional shadow shader below. Close the game and the mod is gone. On any other game version the mod
checks the build and does nothing.

## What is in the zip
| file | what |
|---|---|
| `dinput8.dll` | Ultimate ASI Loader (loads `.asi` mods; the same loader Lyall's Nioh3Fix ships - keep only one copy) |
| `Nioh3EngineFix.asi` | the mod |
| `Nioh3EngineFix.ini` | settings for every device; `1` = on, `0` = off, `-1` = auto by OS (chosen at startup) |
| `Nioh3Menu.dll` | the mod menu (F10) and the overlay, in `Mods\Tools\Menu` |
| `Nioh3Menu.ini` | settings of the menu and the overlay, beside `Nioh3Menu.dll` |
| `optional\shader_dx12\0x0104840c.file` | faster shadow shader (GHDM), same picture (see "Optional shaders") |
| `optional\shader_dx12\0xa9910db8.file` | faster fog shader (fogpar), same picture (see "Optional shaders") |
| `README.md` | this guide; `README-MOD.md` full option reference; `SHA256SUMS.txt` checksums; `PROFILE.txt` what this device profile changes and why |

There is one zip for everything: any Windows PC, and any Linux device running the game under Proton (Steam Deck, ROG Ally on
Bazzite/SteamOS, Linux desktops, other handhelds). The mod detects Windows vs Wine/Proton at startup; the few settings whose
best value differs by OS are `-1` (auto) in the ini, and the log lists what each one resolved to. `PROFILE.txt` says what
each default is and where it was measured. Handheld-only extras (e.g. `WorkerCap = 10`) are off by default and listed there.

## Install - Windows PC
1. Steam -> right-click Nioh 3 -> Manage -> Browse local files (the folder with `Nioh3.exe`).
2. Close the game. Extract this ZIP into a separate download folder. With Python 3.9+ installed, run from that folder:
   `Install-Mod.cmd --game-dir "C:\path\to\Nioh3"`
   This backs up the current `%LOCALAPPDATA%\KoeiTecmo\NIOH3` tree before installing. Use `--save-root "path"` if your saves are elsewhere.
3. Start the game. After about 3 s of rendering a status popup says `Nioh 3 Engine Fix v... - Active`, or how many fixes are
   active when some were skipped. With Engine Fix off this line is missing and the rest of the popup still shows.
4. Windows Smart App Control may block unsigned DLLs. If nothing shows and there is no `Nioh3EngineFix.log`, that is the
   likely cause.

## Install - ROG Ally / Steam Deck (Proton)
1. Desktop Mode -> Steam -> Nioh 3 -> Manage -> Browse local files.
2. Close the game and extract the ZIP elsewhere. With Python 3.9+ installed, run:
   `sh install-mod.sh --game-dir "/path/to/Nioh3" --proton-prefix "/path/to/steamapps/compatdata/APPID/pfx"`
   Supply the game's actual prefix, or `--save-root "/path/to/KoeiTecmo/NIOH3"`. No prefix/account is guessed.
3. Steam -> Nioh 3 -> Properties -> Launch options: `WINEDLLOVERRIDES="dinput8=n,b" %command%`
   (without it Proton ignores the loader and the mod never runs).
4. Change frame generation in the game's Options. The mod shows its status and never changes or restores the game's settings; Save to ini saves only mod choices.

### Automatic backups on installation and update

Use the same installer command for updates. Before replacing any mod file, it creates a new UTC-timestamped backup in
`NIOH3-mod-backups` beside the save root, copies every save file, verifies SHA256 hashes and rechecks that the source did not
change. The printed backup directory contains `saves/`, previous mod files and `receipt.json`. Use `--backup-root "path"` to
choose another directory outside the game/save/package folders. Existing INIs are preserved. Optional shaders are not installed.

A missing/empty save directory, running game, incomplete backup or checksum mismatch stops installation. Backups are never
reused, automatically deleted or automatically restored. If installation fails after a mod replacement, only this installer's
unchanged replacement files are rolled back; conflicting files are left alone and marked for review in the receipt. An interrupted
process, conflicting rollback, game starting mid-install or failed final receipt can leave `.nioh3-mod-install.lock` in the game
directory: inspect its receipt and finish recovery before removing that lock. Loaded mod files are not rolled back while the game is running.
For manual save recovery, close the game, preserve your current saves separately, then copy the chosen backup's `saves/` contents
to the receipt's `save_source` directory. Older backups are never silently restored over newer progress.

Downloading a ZIP cannot read or back up local saves. Automatic protection applies when this installer activates an install/update;
manual drag-and-drop, third-party mod managers, optional shader copying and already-installed releases bypass it. Keep the game
closed and avoid starting it or syncing/changing saves during installation; the checks do not suspend Steam Cloud or lock the game process.
The installer does not change Steam settings, launch the game or modify `Nioh3.exe`.

### Automatic backups on installation and update

Use the same installer command for updates. Before replacing any mod file, it creates a new UTC-timestamped backup in
`NIOH3-mod-backups` beside the save root, copies every save file, verifies SHA256 hashes and rechecks that the source did not
change. The printed backup directory contains `saves/`, previous mod files and `receipt.json`. Use `--backup-root "path"` to
choose another directory outside the game/save/package folders. Existing INIs are preserved. Optional shaders are not installed.

A missing/empty save directory, running game, incomplete backup or checksum mismatch stops installation. Backups are never
reused, automatically deleted or automatically restored. If installation fails after a mod replacement, only this installer's
unchanged replacement files are rolled back; conflicting files are left alone and marked for review in the receipt. An interrupted
process, conflicting rollback, game starting mid-install or failed final receipt can leave `.nioh3-mod-install.lock` in the game
directory: inspect its receipt and finish recovery before removing that lock. Loaded mod files are not rolled back while the game is running.
For manual save recovery, close the game, preserve your current saves separately, then copy the chosen backup's `saves/` contents
to the receipt's `save_source` directory. Older backups are never silently restored over newer progress.

Downloading a ZIP cannot read or back up local saves. Automatic protection applies when this installer activates an install/update;
manual drag-and-drop, third-party mod managers, optional shader copying and already-installed releases bypass it. Keep the game
closed and avoid starting it or syncing/changing saves during installation; the checks do not suspend Steam Cloud or lock the game process.
The installer does not change Steam settings, launch the game or modify `Nioh3.exe`.

## In-game settings that matter
- Set **"FPS dynamic adjustment" OFF** (the mod's frame-timing fix needs it; a warning shows when it is on).
- Pick an FPS cap you can mostly hold (Ally: 30 or 60; PC: 60 or 120). With the mod the game runs at real speed below
  the cap (no slow motion).
- **Online co-op:** the frame-timing fix (`[Patches] VRR`) was tested offline only. By default (`VRROnline = -1`, auto) the mod pauses it by itself while you are in an online session and brings it back afterwards, so you do not need to change anything. If you want it never active online, set `VRROnline = 0`. Online co-op itself is still untested.

## Biggest free fps boost: Resizable BAR
If your PC has a desktop graphics card and **Resizable BAR** (AMD calls it **Smart Access Memory**, SAM) is off, the game
reads a lot of its per-frame data from system RAM over PCIe instead of from the card's own memory. Turning it on is a
BIOS setting, costs nothing and is the largest single gain we measured on a mid-range PC: on an **RX 6650 XT** (Ryzen 5
5600X, 1080p HIGH) the GPU time per frame at the same spot went from **32.5 ms to 24.0 ms (-26 %, about +35 % fps)**; the
40-100x slowdowns of the meshlet culling and volumetric-cloud passes disappeared. The mod checks this once at startup and,
if it is off, shows a one-time notice (log line `RB:`; `[General] ReBarNotice = 0` turns the check off).

How to turn it on (wording differs per board maker; check your motherboard manual):
1. Update the motherboard BIOS and the graphics driver if they are old (ReBAR needs Ryzen 3000 / Intel 10th gen or newer,
   a 400/500-series AMD or 400-series Intel board or newer, and an RX 5000 / RTX 30 / Arc or newer graphics card).
2. In the BIOS: **Above 4G Decoding = Enabled**, then **Re-Size BAR Support = Enabled** (or Auto). On AMD boards it may be
   called "Smart Access Memory".
3. **CSM (Compatibility Support Module) = Disabled** (ReBAR needs UEFI boot; Windows must be installed in UEFI/GPT mode -
   check with `msinfo32` -> "BIOS Mode: UEFI" before you switch CSM off, or Windows will not boot).
4. Save, boot Windows. AMD: Adrenalin -> Performance -> Tuning -> Smart Access Memory should now say enabled. NVIDIA / Intel:
   GPU-Z -> "Resizable BAR: Enabled". The mod's log then says `RB: ... UPLOAD heaps in VRAM`.

Handhelds and APUs (ROG Ally, Steam Deck) share memory with the processor; this does not apply to them.

## Mod menu and overlay
- Open: **F10**, **Esc three times**, or **triple-tap Start** on a pad. D-pad/stick to move, Left/Right to change, A to
  toggle, B or Y to close. The game ignores the pad while the menu is open.
- Every live fix can be switched on/off; rows marked `* restart` apply on the next launch. **Save to ini** keeps choices.
- Top-left overlay: fps, frame-generation fps, frame time and game speed (1.00x = real time). Turn off with
  `[Overlay] FpsCounter = 0`; startup popup with `[General] StartupPopup = 0` (both in `Nioh3Menu.ini`).
- Loads: turn on "Skip load tip screen" in the mod menu (or `[General] AutoContinueLoad = 1` in `Nioh3SkipLoadPrompt.ini`) and the "press button" tip page closes by itself when the load is done. Off by default (it only
  saves the press).
- Attack names: **Shift + O**, or "Show attack names" on the Attack Names tab, lists your attacks by name as you do them (gold = martial
  art, purple = Transformed Art, white = basic move). It is part of the game picture, so recordings show it. Size, place, lines and time
  are on the same tab; the key is `[AttackNames] HotKey` in `Nioh3AttackNames.ini`. By Zack7214, move names by Bonhomme.
- Less floaty: on the Heavier Movement tab, "Jump rise speed" and "Jump fall speed" make a jump take less time (same height); "Fall weight" and
  "Top fall speed" make air attacks and long falls drop faster. 0 = the game's own, the default. Off online and while transformed.
  "Animation speed" (50 - 150 %, 100 = normal) plays everything you do slower or faster: attacks, dodges, running, turning, jumps. "Turn speed" (0 - 200 %) turns you
  faster while you run, walk or steer in the air, "Turn speed in attacks" (0 - 200 %) at the start of an attack, until the game stops the turn. "Hit stop" (0 - 200 %,
  100 = normal) is how long fighters stand still on the few moves that have such a freeze, for example Deflect with the sword; most hits have none. Off online.

## Optional shaders (same picture, less GPU time)
Two replacement shader files are included. Both give the same picture; they do the same work with less GPU time. Measured on the ROG Ally: the shadow shader (`0x0104840c`, GHDM) ~+0.5 % at normal presets (precise re-test; older multi-launch tests showed +6.4 to +8.7 % at MAX) - fps at MAX; the fog shader (`0xa9910db8`, fogpar) a further +0.15 to +0.30 fps. On the RX 9070 PC the shadow shader gave about +3 %; the fog shader has not been measured on a PC yet. They are independent: use one or both. With the game closed:
1. In the game folder open `shader_dx12\` and **copy the original `0x0104840c.file` and `0xa9910db8.file` somewhere safe**.
2. Copy the files from `optional\shader_dx12\` over them.
3. Undo: put the originals back, or Steam -> Properties -> Installed Files -> Verify integrity.

## Is it working?
`Nioh3EngineFix.log` appears next to the mod after the first launch. Each fix is listed as `applied` or `SKIPPED` with the
reason. Every 30 s it prints `stats` lines. Send this log with any report;
for a problem with the menu or the overlay also send `Mods\Tools\Menu\Nioh3Menu.log`.

## Problems
| symptom | do this |
|---|---|
| no popup, no log | PC: Smart App Control / antivirus blocked the DLL. Proton: launch option missing. Wrong game version (log says so) |
| crash or freeze | set the last fix you changed back to `0`, or `[General] Enabled = 0` to rule the mod out; send the log |
| slow motion or judder below the cap | "FPS dynamic adjustment" is ON in the game options |
| a fix row says `REFUSED` | it needs another fix on (the menu text says which) |
| visual glitch | turn the newest experimental row off in the menu, note which one, report it |

## Turn the mod off / back on (normal game)
- In game: Mod menu first page > `Reverse Mods`, press A twice. The next start is the normal game; saves and settings stay.
  Press it twice again (before starting the game without the mod) to put it back.
- Windows, game closed: double-click `Restore Vanilla Game.cmd` in the game folder; `Put the mod back.cmd` turns it on again.
- Linux / Steam Deck, game closed: run `sh restore-vanilla.sh` in the game folder; `sh put-mod-back.sh` turns it on again.

## Uninstall
Close the game, open Mod Forge and choose **More > Uninstall...**. It first shows what goes, what comes back and what stays, and then asks.
- **Remove our mods, keep my settings**: settings, records and outfits stay in the game folder; a new install uses them again.
- **Remove everything of ours**: those go too.

Your saves, their backups and mods of other authors are never touched. Original game files that Mod Forge changed (outfits, shaders) are put
back and checked first. If a saved original is missing, nothing is removed and Mod Forge asks you to run Steam > Nioh 3 > Properties >
Installed Files > **Verify integrity of game files** first; then try again. The removed files go to the Recycle Bin, or stay in a folder
`Nioh3 mods removed <date>` in the game folder. `dinput8.dll` stays when another mod needs it. If you typed a launch option for the mod in Steam, clear it yourself.
If you copied the optional shaders by hand, verify the game files in Steam.

Mod Forge does not start? Run `Nioh3-Setup` again and then uninstall. Or by hand: verify the game files in Steam, then delete
`Nioh3Engine.asi`, the `Nioh3Engine` folder and, unless another mod needs it, `dinput8.dll`. Your own settings, outfits and any mods of others in `Nioh3Engine` go with that folder.

## More
Full option reference: `README-MOD.md` (in the zip). What was measured on which device and why: the project README.
