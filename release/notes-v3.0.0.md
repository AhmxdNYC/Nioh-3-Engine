## v3.0.0 — New mod menu, new Mod Forge, new mods

- **New mod menu and new Mod Forge.** The menu (F10) has one tab per kind of mod and a search. Mod Forge is a new program, the same on Windows and Linux, and can also uninstall the mods.
- **Boss Rush** now has single boss rematches too: 69 more bosses that no mission has, a difficulty for each fight, best times, saved runs and codes to share.
- **Combo Trials**: record your own combos, practice them step by step and share them as a code or a file.
- **Four more new mods**: Combat Flow (cancels, a third weapon, faster Guardian Spirit attacks), Combat Colors, Heavier Movement and Attack Names.
- **Every mod works on its own now.** Install only the ones you want, or a Modpack. Mod Combos lists the bonuses two mods give together, and you can turn each one off.

**Before you update:** run Setup once. Your old updater can't install this version. Setup moves the old version away by itself; your saves, outfits and other people's mods stay. Settings start fresh.

Mod Forge is a new program in this version. If your Mod Forge says "Forge download failed: Downloaded update exceeds 32 MB safety limit", download Nioh3-Setup.exe or Nioh3ModForge.exe from this page (Linux: Nioh3-Setup-Linux.pyz or Nioh3ModForge-Linux). To install by hand on Linux, take the zip that ends in -linux.zip; the manual-setup zip is for Windows.

### New
- **Boss Rush difficulties**: Default is the plain game. On Veteran, Demon and Nightmare the boss changes between slower, normal and faster stretches, and his Ki bar shows which one is on. Green is your opening. You can change every value, also during a fight.
- **Boss Rush: random weather** for each fight of a run, on the Mod Combos tab. Off at first.
- **Training**: go to boss arenas, also empty ones, add any enemy or boss beside you, let a boss repeat one move, and set enemy health in the Dojo missions. There are switches for infinite health and Ki and for Arts Proficiency that never ends. Offline only.
- **From v2.0.30, by Zack7214:**
  - **Combo repeat**: a boss plays his whole combo by himself, again and again. Rodrigo's combos are on his Move chains page. **Shift + 2** repeats a boss's whole last chain; press it again within 2 seconds for the one before, later to turn it off.
  - **Rodrigo's fire phase**: its moves have their own filter on his Move list page, with a row to start the phase now. Shift + M opens the page once you turn on Quick Move-List Hotkey (Active bosses).
  - **Start before the boss gate**: begin 3 m outside the gate and walk in. 14 bosses have such a place, once you have beaten them; the others start at the shrine. Off at first.
  - **Shift + P** starts a fight again right away. Outside a fight it turns Instant Retry on or off.
  - **Shift + J**: your damage x100, on or off. Offline only, off at every game start; the Style Meter pauses meanwhile.
  - **Normal death in boss fights**, on the Fight options page: on, you die as in the game and wake at the shrine. Off at first: in Training the round starts again in the arena.
- **Combat Flow**: break off your attacks with a dodge, Mist or a block, each with its own switch. A third weapon for each style shows as a third diamond in the game's own display.
- **Combat Colors**: your own colours for slashes, Ki Pulse, Martial Arts, Guardian Spirit attacks, talismans, after images and more. All off at first.
- **Heavier Movement**: jumps and air attacks take less time, the jump height stays. All sliders start at the game's own values.
- **Audio & Live Music**: play any boss theme while you play, and turn installed music mods on and off.
- **Carnage Select**: the Floor Boss in the Depths can be any of 50 bosses. Off at first.
- **Fight options** are one page for Boss Rush and Training: final blow, boss loot, damage, numbers and more. They can be shared as a code, like HUD layouts, outfits and colours.
- **Less Waiting**: skip the start logos, the button prompt after a load, and part of the defeat screen. All off at first.
- **Overlays hide while a menu is open**, and one page moves and sizes all of them.
- **Camera**: how hard lock-on turns the camera has its own setting.
- **Mod Forge** can stop the game, adds Combo Trials you drop on it, and keeps a mod removed when you removed it.

### Fixed
- Works on game version 3.01.01.
- Beating or restarting a boss fight right after your defeat could crash the game.
- Infinite health and Can't die: no more falling down as if dead after a hit that would have killed you.
- Style Meter: Burst Counters against red attacks that can be blocked count as Burst Counters (Zack7214).
- Repeat move: the delay counts from the real end of the move and is 2 seconds at first; a delay you set stays (Zack7214).
- A boss the mod lost after a new round is picked up again (Zack7214).
- Dying in a Boss Rush fight no longer costs your Amrita.
- Soul core damage and transform damage work without Training and have their own tab.
- Bosses your game version does not have are grey in every list and say why.
- A crash writes one crash file, not one every second.

### Notes
- At the first start you are asked once, in the game or in Mod Forge, whether crash and bug data may be shared. Nothing is sent before you say yes, and closing the question means no. Reports are public on GitHub; the zip with your logs stays private. You can change it at any time.
- Not in this version: Roguelike and Enemy Encounters. They are still in the works.
- Two options of v2.0.29 are not in this version: NativeBossRoutes and the Depths test boss row.
- Play offline. Bosses, enemies and arenas of a DLC need that DLC.

### Which file?

**Windows:** `Nioh3-Setup.exe`<br>
**Linux, Steam Deck, ROG Ally:** `Nioh3-Setup-Linux.pyz`<br>
**Installer doesn't work:** `Nioh3-3.0.0-manual-setup.zip` (Windows) or `Nioh3-3.0.0-linux.zip` (Linux), unpacked next to `Nioh3.exe`<br>
**Single mod or pack only:** [Individual Mods & Packs](https://github.com/AhmxdNYC/Nioh-3-Engine-Mod-Forge/releases/tag/mods-latest)

Close the game, run the file, start the game, press **F10**.
