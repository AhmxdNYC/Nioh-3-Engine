# Nioh 3 Engine / Mod Forge

**Free mods for Nioh 3 on PC: boss practice, new fight modes, combat meters, outfits, performance fixes, and a full mod manager built to run and manage other Nioh 3 mods too.**

[![Download for Windows](docs/images/download-windows.svg)](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/latest/download/Nioh3-Setup.exe)
[![Download for Linux, Steam Deck and ROG Ally](docs/images/download-linux.svg)](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/latest/download/Nioh3-Setup-Linux.pyz)

[**Website & Bug Reports**](https://nioh3-mod-feedback.vercel.app/) · [All Releases & Manual Zips](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/latest)

1. Close Nioh 3 and download the installer for your system.
2. **Windows:** double-click `Nioh3-Setup.exe`. **Linux:** run `python3 Nioh3-Setup-Linux.pyz`. It finds the game through Steam and backs up your saves first.
3. Start the game and press **F10**, or **Start three times** on a controller, to open the mod menu.

![Nioh 3 Mod Forge, the mod manager: a list of Nioh 3 mods with an on/off switch for each](docs/images/mod-forge-mods.png)

> **Play offline.** These mods are not tested in online co-op. This is an unofficial fan project; you need your own copy of Nioh 3 on Steam.

[Website](https://nioh3-mod-feedback.vercel.app/) · [Mod Forge](#mod-forge-the-nioh-3-mod-manager) · [Other mods support](#works-with-other-nioh-3-mods) · [All mods](#all-mods) · [Mod Combos](#mod-combos) · [Share with codes](#share-with-codes) · [Does it work for me?](#compatibility) · [Uninstall](#turn-off-or-uninstall) · [Help](#help) · [For developers](#for-developers)

## Mod Forge, the Nioh 3 mod manager

Mod Forge comes with the download and opens after the installation. It is the same program on Windows and Linux.

- **Install by dropping.** Drop a mod or an outfit on the window as you downloaded it: `.zip`, `.rar`, `.7z`, `.asi` or a folder.
- **One switch per mod or modpack.** Turn single mods or whole modpacks on and off at once.
- **Modpacks.** Drop in multi-mod archives or folders (including `pack.ini` / `modpack.ini`) and Mod Forge installs every mod with per-mod file tracking and groups them as one pack. You can also create, edit, rename, or ungroup your own custom modpacks, and packs show up neatly as grouped sub-tabs in the in-game mod menu.
- **Outfits.** Wear Nioh 3 outfit mods, or drop in Nioh 1 and Nioh 2 outfit mods and Mod Forge converts them automatically. Choose which body parts an outfit shows and share outfit loadouts with a code.
- **Settings and hotkeys.** Change them in one place. Keys used twice are shown.
- **Finds trouble.** Warns when mods get in each other's way or a loader file is wrong.
- **Saves and profiles.** Back up your saves with a name and get them back. Keep several sets of mods and settings.
- **Launch, stop, restore.** Start or stop the game, or play it once without mods.
- **Updates.** Looks for new versions and installs them when you say so.
- **Uninstall.** Removes the mods and lists first what goes and what stays.

**Nioh3AttackNames** ([`mod/attacknames/`](mod/attacknames/)): a live list of your attacks by name on the game picture
(Shift + O, off by default). By Zack7214; basic move names from Bonhomme's Nioh 3 Skill Mod, used with his permission.

**Nioh3HeavierMovement** ([`mod/heaviermove/`](mod/heaviermove/)): less floaty movement. Two sliders shorten the way up and
the way down of your jumps, two more make air attacks and long falls drop faster; jump height and enemies stay the game's own. "Animation speed" plays
everything you do slower or faster (50 - 150 %), "Turn speed" turns you faster while you run, walk or steer in the air, "Turn speed in attacks" at the start of an attack, "Hit stop" sets the short freeze of the few moves that have one, such as Deflect (0 - 200 %). All start at the game's own value. Never active online; the jump, fall and turn sliders also not while transformed.

**Nioh3SoftLock** ([`mod/softlock/`](mod/softlock/)): without lock-on, your attacks and martial arts turn to the enemy the stick points at, in the way of Ninja
Gaiden 1 to 3; stick let go they stay on the one your string is on, and a flick takes the next hit to somebody else. "Forward + button" is toward that enemy, as it is
while locked on. "Reach" sets how far an attack may carry you to somebody just out of reach (0 - 200 cm), "Turn frames" how fast you face him. The game's option to lock on after a hit does nothing meanwhile. The lock-on button, dodges, guard, bow
and guns stay the game's own. Items, talismans, ninjutsu and Guardian Spirit skills are aimed, but never carried. Never active online. Off until you turn it on; the first time you turn on Enemy Encounters (Shift + U), it is turned on with it.

Each mod works on its own; together they share one `dinput8.dll` loader and one menu.

**Do not install these mods together with Lyall's Nioh3Fix.** Both patch the same engine code (frame timing and menu
input), and the combination is not supported.

## What it looks like

![Nioh 3 with the mod menu, frame meter and overlays](docs/screenshots/in-game-overlays-and-menu.jpg)

A live capture from the 1.7.86 build (Windows, 2560x1440, 120 fps): the in-game **mod menu** open on *Display > Game HUD*
(right; every part of the game HUD has its own hide switch plus a master switch, here the whole HUD is hidden), the
**FPS / frame-time overlay** (top left: FPS, frame generation state, frame time, game speed factor), the **controller
display** (faint Xbox-style pad, top left), the **input display** (frame counts and pressed buttons, left), and the Training
**frame meter** (bottom: PLAYER and I-FR rows with startup / active / recovery frames and the colour legend).

### More of the mod menu

| | |
| Hotkeys | Outfits |
|---|---|
| ![Mod Forge hotkeys page: every Nioh 3 mod shortcut with a button to change it](docs/images/mod-forge-hotkeys.png) | ![Mod Forge outfits: drop Nioh 3, Nioh 2 or Nioh 1 outfit mods here](docs/images/mod-forge-outfits.png) |

### Works with other Nioh 3 mods

Mod Forge is built to manage community mods alongside our pack — including `.asi` plugins, Skill Mod, Cancel Mod, ReShade, OptiScaler, and outfit mods — without manual file renaming:

- **Drop and go (single mods & modpacks).** Drag in `.zip`, `.rar`, `.7z`, `.asi`, `.dll`, folders, or multi-mod packs (`pack.ini` / `modpack.ini`) and Mod Forge sorts files into the right spots automatically and tracks which files belong to each mod.
- **Automatic loader & DLL conflict fixes.** If two mods ship competing `dinput8.dll` / `dxgi.dll` / ASI loaders (for example ReShade, OptiScaler, Skill Mod, or Cancel Mod), Mod Forge keeps one ASI loader active, routes conflicting DLLs safely with reversible backups, and warns on feature clashes. (Auto-fix is on by default and can be toggled off.)
- **Live settings, hotkeys, and in-game menu tabs.** Community mods with `.ini` or `.yaml` configs are discovered automatically — giving them their own tab in the **in-game mod menu** and in **Mod Forge** so you can toggle them on/off, tweak settings live, reset defaults, and spot conflicting hotkeys in one place.
- **Outfit conversion & safe backups.** Drop in Nioh 3, Nioh 2, or Nioh 1 outfit mods; Mod Forge converts older outfits automatically, lets you toggle individual body parts, and restores original game files cleanly when disabled.
- **Never wiped by updates or uninstall.** Updating or removing our pack always leaves your other mods and saves untouched.

## All mods

Everything is in the main installer above — or grab a **standalone pack** or **single mod ZIP** below. Every standalone ZIP includes the loader (`dinput8.dll` + `Nioh3Engine.asi` + `Common/Core.dll`), the **F10** in-game mod menu, and all helper tools it needs, and updates automatically on every release.

### Download packs

| Pack | What's inside | Download |
|---|---|---|
| **Nioh 3 Engine Fix** | Engine Fix, Fast Loading & Asset Streaming, Frame Pacing & 120 FPS, Shader Optimizer & VRS, Diagnostics. | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Pack-EngineFix.zip) |
| **Engine Fix Side Mods** | All gameplay, combat, boss modes, meters, visual, and quality-of-life side mods in one pack. | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Pack-SideMods.zip) |
| **Boss Practice & Fight Modes** | Training, Boss Rush, Roguelike, Combo Trials, Carnage Select, Enemy Encounters, Jumpscare, Boss Insert. | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Pack-BossModes.zip) |
| **Combat Pack** | Soul Cores, Combat Flow, Heavier Movement. | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Pack-Combat.zip) |
| **Meters & Displays Pack** | Frame Meter, DPS Meter, Style Meter, Attack Names, Arts Proficiency HUD. | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Pack-Meters.zip) |
| **Visuals & Camera Pack** | Outfits, Combat Colors, Color Filters & Look, Weather & Time of Day, Camera Customization. | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Pack-Visuals.zip) |
| **Quality of Life Pack** | Saves, Less Waiting, Audio, Mod Combos. | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Pack-QoL.zip) |

**New** = not in version 2.0.29. **Off** = changes nothing until you turn it on or pick a value.

### Boss practice and fight modes

| Mod | What it does | Note | Download |
|---|---|---|---|
| **Training** | Practice lab, boss and enemy summons, move picker, freeze & frame-step, start again at once. | | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Mod-Training.zip) |
| **Boss Rush** | Fight one boss, or a run of bosses back to back, with difficulties and best times. | | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Mod-BossRush.zip) |
| **Roguelike** | Clear room after room until you die, or play a Boss run with a card after each boss. | New | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Mod-Roguelike.zip) |
| **Combo Trials** | Record a combo, play it back step by step and share it with a code or small file. | New | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Mod-ComboTrials.zip) |
| **Carnage Select** | Start Battlefield of Carnage at the floor you want. Needs DLC 2. | | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Mod-Carnage.zip) |
| **Enemy Encounters** | Enemies that fight as a group, flank you and punish openings, with extra enemies and ambushes. | New, Off | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Mod-EnemyAI.zip) |
| **Jumpscare** | A small chance that a pack of bosses appears around you. | Off | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Mod-Jumpscare.zip) |

### Combat

| Mod | What it does | Note | Download |
|---|---|---|---|
| **Soul Cores** | Use your soul core's yokai form. On from the start; you can switch it off for each core. | | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Mod-SoulCores.zip) |
| **Combat Flow** | Break off your attacks with a dodge, Mist or a block (dodge and Mist are on from the start). Guardian Spirit attack speed. Extra Weapons: a third weapon for each style, off at first. | New | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Mod-CombatFlow.zip) |
| **Heavier Movement** | Less floaty jumps and falls. Also animation speed, turn speed and hit stop. | New, Off | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Mod-HeavierMovement.zip) |

### Meters and displays

| Mod | What it does | Note | Download |
|---|---|---|---|
| **Frame Meter** | Shows startup, active and recovery frames, as in a fighting game. | | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Mod-FrameMeter.zip) |
| **DPS Meter** | Shows your damage per second. | | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Mod-DpsMeter.zip) |
| **Style Meter** | Rates how you fight, with a result card after a boss. | | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Mod-StyleMeter.zip) |
| **Attack Names** | Lists your attacks by name as you do them. | Off | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Mod-AttackNames.zip) |
| **Arts Proficiency HUD** | Shows your Arts Proficiency time and level. | Off | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Mod-ArtsProficiency.zip) |
| **Controller and input display** | Shows your pad and the buttons you pressed. Part of the mod menu. | Off | Included in every ZIP |

### Looks

| Mod | What it does | Note | Download |
|---|---|---|---|
| **Outfits** | Change your outfit mods inside the game, whole or piece by piece. On Linux not tested in the game yet. | | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Mod-Outfits.zip) |
| **Combat Colors** | Your own colours for slashes, Ki Pulse, martial arts and other effects. | New, Off | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Mod-CombatColors.zip) |
| **Color Filters & Look** | Colour grading, tone, warmth and sharpness presets. | | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Mod-ColorFilters.zip) |
| **Weather & Time of Day** | Choose the weather and the time of day. | Off | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Mod-Weather.zip) |
| **Camera Customization** | Distance, angle, field of view, floor margin and how hard lock-on turns the camera. | | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Mod-CamKi.zip) |
| **Hide HUD** | Hide the whole game HUD or single parts. Part of the mod menu. | Off | Included in every ZIP |
| **Particle Reducer** | Fewer sparks, embers and smoke, so you see the fight better. | Off | Included in Engine Fix |

### Quality of life

| Mod | What it does | Note | Download |
|---|---|---|---|
| **Saves** | Named copies of your save, and switching between them at the title screen. | | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Mod-Saves.zip) |
| **Less Waiting** | Skip the start logos and the button press after a load; retry sooner after a defeat. | Off | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Mod-SkipLoadPrompt.zip) |
| **Audio** | Custom audio options and sound hooks. | | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Mod-Audio.zip) |
| **Mod Combos** | Turn the bonuses that two mods give together on or off. | New | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Mod-ModCombos.zip) |

### Performance

| Mod | What it does | Note | Download |
|---|---|---|---|
| **Nioh 3 Engine Fix** | Keeps the game at real speed when your processor can't hold the frame rate, and cuts wasted processor work. | | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Mod-EngineFix.zip) |
| **Fast Loading & Asset Streaming** | Shorter loads on Linux and handhelds. Windows load times stay about the same. | | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Mod-Streaming.zip) |
| **Frame Pacing & 120 FPS** | Settings for even frames and the 120 fps mode. | | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Mod-FramePacing.zip) |
| **Shader Optimizer & VRS** | Variable Rate Shading (VRS) and settings that trade picture quality for speed. | Off | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Mod-FpsShaders.zip) |

**What to expect:** more fps on some PCs and none on others. It depends on whether your processor or your graphics card is the limit. On a ROG Ally X (Linux, Proton), one of the loading fixes took the same load from 96.0 to 47.3 seconds, and from 98.9 to 50.1 in a second test. Both were done with an older version and not repeated on a current one. All results, also the bad ones: [benchmarks](docs/BENCHMARKS.md), [performance changes](docs/PERFORMANCE_CHANGES.md) and [the Nioh 3 performance guide](docs/NIOH_3_PERFORMANCE.md).

### Tools

| Tool | What it does | Note | Download |
|---|---|---|---|
| **Mod menu** | All mods in one menu inside the game, for keyboard and controller. | | Included in every ZIP |
| **Reports** | Send us a problem from the menu. Nothing is sent until you turn on "Share data". | Off | Included in every ZIP |
| **Performance & Freeze Diagnostics** | Writes down details when the game freezes or crashes, for your report. | | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Mod-Diagnostics.zip) |
| **Boss Insert** | For modders: puts a boss into a mission. | Off | [ZIP](https://github.com/AhmxdNYC/Nioh-3-Engine/releases/download/mods-latest/Nioh3-Mod-BossInsert.zip) |

### Mod Combos

Turn on two mods that work together and you unlock optional cross-mod bonuses. Every combo has its own toggle (and settings, if any) under the **Mod Combos** tab in the game menu and in Mod Forge:

| Mods | Bonus |
|---|---|
| **Boss Rush + Weather & Time of Day** | Random weather for each fight of a run. |
| **Boss Rush + Style Meter** | Style rank card after a boss fight and final score after a run. |
| **Combat Colors + Style Meter** | Slash colors shift with your style rank from S and up (Martial Arts and Spirit attacks keep your custom color). |
| **Camera Customization + Soul Cores** | Camera adjusts to follow large Soul Core forms. |
| **Style Meter + Soul Cores** | Style points for the yokai forms triggered by Soul Cores. |
| **Roguelike + Enemy Encounters** | Smarter enemies in a Full run. |
| **Roguelike + Weather & Time of Day** | Random weather for each fight of a Boss run. |
| **Roguelike + Style Meter** | Final style score and rank on the Boss run end card. |

### Share with codes

Share setups with friends by copying a short text code to your clipboard and pasting it in. If you paste a code in the wrong place, the menu or Mod Forge tells you which mod it belongs to and where to paste it:

| What you can share | Where to copy / paste |
|---|---|
| **Boss Rush runs** | In game: *Boss Rush → A run → Saved runs and codes* |
| **Combo Trials** | In game: *Combo Trials → Play a trial* (or share the `.trial` file) |
| **Roguelike setups** | In game: *Roguelike → Copy or paste a setup* |
| **Fight options** | In game: *Fight options* in Training, Boss Rush or Roguelike |
| **Enemy Encounters** | In game: *Enemy Encounters → Advanced → Enter a code* |
| **Combat Colors** | In game: *Combat Colors → My looks and codes* |
| **HUD layouts** | In game: *HUD layout* in the mod menu |
| **Outfits** | Mod Forge: *Mods → Modded Outfits → Copy / Paste outfits code* (includes one-click undo) |

## Compatibility

| | |
|---|---|
| **Game** | Nioh 3 on Steam, version **3.01.01** (DLC 2). Our code search is also tested on the files of 3.00.02, 3.00.01 and 2.02. A feature that doesn't find its place in another version stays off. |
| **Windows** | Tested on two PCs with AMD processors and AMD graphics cards. |
| **Linux** | Tested on a ROG Ally X (Bazzite, Proton). Steam Deck: should work, not tested by us. |
| **NVIDIA, Intel** | Not measured by us. See the [hardware from player reports](docs/NIOH_3_PERFORMANCE.md#hardware-from-player-reports). |
| **Online co-op** | **Not tested.** Many mods turn themselves off online, but not every one. Play offline. |
| **Other mods** | Avoid combining with other mods that patch the same engine code, framerate caps, or loader hooks. Mod Forge checks for common file clashes and keeps one ASI loader active. |
| **PS5** | Doesn't work. PC only. |

**Antivirus warning?** Our files are not signed, and they change the game's memory while it runs. Some antivirus programs flag that as a possible threat. Download only from this page. You can compare each file with `SHA256SUMS.txt` in the release, and all the source code is here. Windows may ask first because the installer is not signed: choose **More info**, then **Run anyway**. Smart App Control can block the mods without a message.

**Your files:** `Nioh3.exe` is never changed. Outfits and optional shaders do change game files; Mod Forge keeps the originals and puts them back.

## Turn off or uninstall

- **For a while (inside Mod Forge):** open **More → Disable all mods** to switch everything off and remember what was enabled, or **More → Launch Vanilla** to play once without mods (**More → Restore Mods** brings them back).
- **For a while (without Mod Forge):** in game, trigger **Reverse Mods** twice in the mod menu, or close the game and run `Restore Vanilla Game.cmd` in `Nioh3Engine` (Linux: `restore-vanilla.sh`). `Put the mod back.cmd` (`put-mod-back.sh`) turns the mods on again.
- **Uninstall completely:** close the game, open Mod Forge and choose **Uninstall** at the bottom of the sidebar (or **More → Uninstall...**). It works even if the mods or their files are broken. Pick **Remove our mods, keep my settings** (keeps your settings, records and outfits for a future install) or **Remove everything of ours**. Mod Forge previews everything that goes away, what game files come back and what stays before asking you to confirm, and sends removed files to the Recycle Bin / Trash (or a `Nioh3 mods removed <date>` folder).

Your saves, their backups and mods by others are never touched. Game files changed for outfits or shaders are restored automatically (if a saved original is missing, Mod Forge asks you to verify game files in Steam first). If you set a launch option in Steam, clear it yourself. Mod Forge doesn't start? Run the installer again and uninstall from it, or remove it [by hand](release/USER_GUIDE.md#uninstall).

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

Made by [AhmxdNYC](https://github.com/AhmxdNYC) with [Zack7214](https://github.com/Zack7214) (Carnage Select, Attack Names, boss features) and [Hennadiy1](https://github.com/Hennadiy1) (Enemy Encounters). Move names from [Nioh 3 Skill Mod](https://www.nexusmods.com/nioh3/mods/185) by Bonhomme, used with permission.

Included and third-party open-source projects:

- **[Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader)** by [ThirteenAG](https://github.com/ThirteenAG) (MIT) — loads `.asi` mods (`dinput8.dll`).
- **[Avalonia UI](https://github.com/AvaloniaUI/Avalonia)** (MIT) — powers Mod Forge on Windows and Linux.
- **[libdeflate](https://github.com/ebiggers/libdeflate)** by [Eric Biggers](https://github.com/ebiggers) (MIT) — fast decompression for Fast Loading & Asset Streaming.
- **[stb](https://github.com/nothings/stb)** (`stb_truetype`, `stb_image`, `stb_image_write`, public domain / MIT) — text and image rendering in the in-game menu.
- **[Selawik](https://github.com/microsoft/Selawik)** by Microsoft (SIL OFL 1.1) — in-game menu font.
- Controller overlay artwork by skyqyzm (MIT).

This work builds on many other mods, tools and articles: [all credits](CREDITS.md).

Our code is under the [MIT license](LICENSE). No game files are included. Nioh 3 is a trademark of Koei Tecmo; this project is not connected with Koei Tecmo or Team Ninja.
