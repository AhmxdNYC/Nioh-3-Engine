# Nioh 3 Engine / Mod Forge

**Free mods for Nioh 3 on PC: boss practice, new fight modes, combat meters, outfits and performance fixes, all in one download with its own mod manager.**

[![Download for Windows](docs/images/download-windows.svg)](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/latest/download/Nioh3-Setup.exe)
[![Download for Linux, Steam Deck and ROG Ally](docs/images/download-linux.svg)](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/latest/download/Nioh3-Setup-Linux.pyz)

1. Close Nioh 3 and download the installer for your system.
2. **Windows:** double-click `Nioh3-Setup.exe`. **Linux:** run `python3 Nioh3-Setup-Linux.pyz`. It finds the game through Steam and backs up your saves first.
3. Start the game and press **F10**, or **Start three times** on a controller, to open the mod menu.

![Nioh 3 Mod Forge, the mod manager: a list of Nioh 3 mods with an on/off switch for each](docs/images/mod-forge-mods.png)

> **Play offline.** These mods are not tested in online co-op. This is an unofficial fan project; you need your own copy of Nioh 3 on Steam.

[Mod Forge](#mod-forge-the-nioh-3-mod-manager) · [All mods](#all-mods) · [Does it work for me?](#compatibility) · [Uninstall](#turn-off-or-uninstall) · [Help](#help) · [For developers](#for-developers)

## Mod Forge, the Nioh 3 mod manager

Mod Forge comes with the download and opens after the installation. It is the same program on Windows and Linux.

- **Install by dropping.** Drop a mod or an outfit on the window as you downloaded it: `.zip`, `.rar`, `.7z`, `.asi` or a folder.
- **One switch per mod.** Turn single mods or whole packs on and off.
- **Outfits.** Wear Nioh 3 outfit mods. Outfits made for Nioh 1 and Nioh 2 are converted (experimental). Choose which body parts an outfit shows.
- **Settings and hotkeys.** Change them in one place. Keys used twice are shown.
- **Finds trouble.** Warns when mods get in each other's way or a loader file is wrong.
- **Saves and profiles.** Back up your saves with a name and get them back. Keep several sets of mods and settings.
- **Launch, stop, restore.** Start or stop the game, or play it once without mods.
- **Updates.** Looks for new versions and installs them when you say so.
- **Uninstall.** Removes the mods and lists first what goes and what stays.

| Hotkeys | Outfits |
|---|---|
| ![Mod Forge hotkeys page: every Nioh 3 mod shortcut with a button to change it](docs/images/mod-forge-hotkeys.png) | ![Mod Forge outfits: drop Nioh 3, Nioh 2 or Nioh 1 outfit mods here](docs/images/mod-forge-outfits.png) |

## All mods

Everything is in the one download. Turn on what you want in Mod Forge or in the mod menu.

**New** = not in version 2.0.29. **Off** = changes nothing until you turn it on or pick a value.

### Boss practice and fight modes

| Mod | What it does | Note |
|---|---|---|
| **Training** | Practice lab, boss and enemy summons, move picker, freeze & frame-step, start again at once. | |
| **Boss Rush** | Fight one boss, or a run of bosses back to back, with difficulties and best times. | |
| **Roguelike** | Clear room after room until you die, or play a Boss run with a card after each boss. | New |
| **Combo Trials** | Record a combo, play it back step by step and share it as a small file. | New |
| **Carnage Select** | Start Battlefield of Carnage at the floor you want. Needs DLC 2. | |
| **Enemy Encounters** | Enemies that fight as a group, flank you and punish openings, with extra enemies and ambushes. | New, Off |
| **Jumpscare** | A small chance that a pack of bosses appears around you. | Off |

### Combat

| Mod | What it does | Note |
|---|---|---|
| **Soul Cores** | Use your soul core's yokai form. On from the start; you can switch it off for each core. | |
| **Combat Flow** | Break off your attacks with a dodge, Mist or a block (dodge and Mist are on from the start). Guardian Spirit attack speed. Extra Weapons: a third weapon for each style, off at first. | New |
| **Heavier Movement** | Less floaty jumps and falls. Also animation speed, turn speed and hit stop. | New, Off |

### Meters and displays

| Mod | What it does | Note |
|---|---|---|
| **Frame Meter** | Shows startup, active and recovery frames, as in a fighting game. | |
| **DPS Meter** | Shows your damage per second. | |
| **Style Meter** | Rates how you fight, with a result card after a boss. | |
| **Attack Names** | Lists your attacks by name as you do them. | Off |
| **Arts Proficiency HUD** | Shows your Arts Proficiency time and level. | Off |
| **Controller and input display** | Shows your pad and the buttons you pressed. Part of the mod menu. | Off |

### Looks

| Mod | What it does | Note |
|---|---|---|
| **Outfits** | Change your outfit mods inside the game, whole or piece by piece. On Linux not tested in the game yet. | |
| **Combat Colors** | Your own colours for slashes, Ki Pulse, martial arts and other effects. | New, Off |
| **Color Filters & Look** | Colour grading, tone, warmth and sharpness presets. | |
| **Weather & Time of Day** | Choose the weather and the time of day. | Off |
| **Camera Customization** | Distance, angle, field of view, floor margin and how hard lock-on turns the camera. | |
| **Hide HUD** | Hide the whole game HUD or single parts. Part of the mod menu. | Off |
| **Particle Reducer** | Fewer sparks, embers and smoke, so you see the fight better. | Off |

### Quality of life

| Mod | What it does | Note |
|---|---|---|
| **Saves** | Named copies of your save, and switching between them at the title screen. | |
| **Less Waiting** | Skip the start logos and the button press after a load; retry sooner after a defeat. | Off |
| **Mod Combos** | Turn the bonuses that two mods give together on or off. | New |

### Performance

| Mod | What it does | Note |
|---|---|---|
| **Nioh 3 Engine Fix** | Keeps the game at real speed when your processor can't hold the frame rate, and cuts wasted processor work. | |
| **Fast Loading & Asset Streaming** | Shorter loads on Linux and handhelds. Windows load times stay about the same. | |
| **Frame Pacing & 120 FPS** | Settings for even frames and the 120 fps mode. | |
| **Shader Optimizer & VRS** | Variable Rate Shading (VRS) and settings that trade picture quality for speed. | Off |

**What to expect:** more fps on some PCs and none on others. It depends on whether your processor or your graphics card is the limit. On a ROG Ally X (Linux, Proton), one of the loading fixes took the same load from 96.0 to 47.3 seconds, and from 98.9 to 50.1 in a second test. Both were done with an older version and not repeated on a current one. All results, also the bad ones: [benchmarks](docs/BENCHMARKS.md), [performance changes](docs/PERFORMANCE_CHANGES.md) and [the Nioh 3 performance guide](docs/NIOH_3_PERFORMANCE.md).

### Tools

| Tool | What it does | Note |
|---|---|---|
| **Mod menu** | All mods in one menu inside the game, for keyboard and controller. | |
| **Reports** | Send us a problem from the menu. Nothing is sent until you turn on "Share data". | Off |
| **Performance & Freeze Diagnostics** | Writes down details when the game freezes or crashes, for your report. | |
| **Boss Insert** | For modders: puts a boss into a mission. | Off |

## Compatibility

| | |
|---|---|
| **Game** | Nioh 3 on Steam, version **3.01.01** (DLC 2). Our code search is also tested on the files of 3.00.02, 3.00.01 and 2.02. A feature that doesn't find its place in another version stays off. |
| **Windows** | Tested on two PCs with AMD processors and AMD graphics cards. |
| **Linux** | Tested on a ROG Ally X (Bazzite, Proton). Steam Deck: should work, not tested by us. |
| **NVIDIA, Intel** | Not measured by us. See the [hardware from player reports](docs/NIOH_3_PERFORMANCE.md#hardware-from-player-reports). |
| **Online co-op** | **Not tested.** Many mods turn themselves off online, but not every one. Play offline. |
| **Other mods** | Don't use it together with Lyall's Nioh3Fix: both change the same game code. |
| **PS5** | Doesn't work. PC only. |

**Antivirus warning?** Our files are not signed, and they change the game's memory while it runs. Some antivirus programs flag that as a possible threat. Download only from this page. You can compare each file with `SHA256SUMS.txt` in the release, and all the source code is here. Windows may ask first because the installer is not signed: choose **More info**, then **Run anyway**. Smart App Control can block the mods without a message.

**Your files:** `Nioh3.exe` is never changed. Outfits and optional shaders do change game files; Mod Forge keeps the originals and puts them back.

## Turn off or uninstall

- **For a while:** close the game and run `Restore Vanilla Game.cmd` in the game folder (Linux: `restore-vanilla.sh`). `Put the mod back.cmd` turns the mods on again.
- **For good:** close the game, open Mod Forge and choose **Uninstall** at the end of the sidebar. Keep your settings for later, or remove everything of ours. It shows what goes and what stays, then asks.

Your saves, their backups and mods by others stay. Game files changed for outfits or shaders are put back. If you set a launch option in Steam, clear it yourself. Mod Forge doesn't start? [By hand](release/USER_GUIDE.md#uninstall).

## Help

- **Nothing happens in the game?** Look at [the problem table in the player guide](release/USER_GUIDE.md#problems).
- **Found a bug?** Use **Report** in the mod menu, or [open an issue](https://github.com/AhmxdNYC/Nioh-3-Engine/issues).
- **Installer doesn't work?** Get the zip for manual installation (Windows or Linux) from the [latest release](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/latest) and unpack it into the game folder, next to `Nioh3.exe`.
- **More fps for free:** turn **FPS dynamic adjustment** off in the game's settings, and turn on Resizable BAR if your PC has it. [How to](release/USER_GUIDE.md#in-game-settings-that-matter)

## For developers

All source code is here, with more than 16,000 named functions of the game's engine.

- [How it is built](docs/dev/ARCHITECTURE.md) and [setting up](docs/engineer/README.md)
- [Performance changes](docs/PERFORMANCE_CHANGES.md), [benchmarks](docs/BENCHMARKS.md) and [the Nioh 3 performance guide](docs/NIOH_3_PERFORMANCE.md)
- [Symbol database](symbols/) for Ghidra, IDA and x64dbg, and [research notes](research/)
- [How to help](CONTRIBUTING.md), [open work](TODO.md) and [what is left out here, and why](PUBLIC_EXCLUSIONS.md)

## Credits

Made by [AhmxdNYC](https://github.com/AhmxdNYC) with [Zack7214](https://github.com/Zack7214) (Carnage Select, Attack Names, boss features) and [Hennadiy1](https://github.com/Hennadiy1) (Enemy AI). Move names by Bonhomme, used with permission. The download includes the Ultimate ASI Loader by ThirteenAG.

This work builds on many other mods, tools and articles: [all credits](CREDITS.md).

Our code is under the [MIT license](LICENSE). No game files are included. Nioh 3 is a trademark of Koei Tecmo; this project is not connected with Koei Tecmo or Team Ninja.
