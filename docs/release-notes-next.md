# Release notes for the next version (draft)

Nothing here is published. `*` = in the code and tested outside the game, but not yet seen working in the real game.
"(2.0.28)" = the public 2.0.28 already had it.

## Before you update

- **Run Setup once.** The updater you have now cannot install this version. Download `Nioh3-Setup.exe` (Linux, Steam Deck, ROG Ally:
  `Nioh3-Setup-Linux.pyz`) and run it one time.
- **Settings start fresh.** Each mod now reads only its own settings file. Nothing is carried over. Share data is off until you turn it on.

## New

- **Boss Match is part of Boss Rush\***: the Boss Rush tab now starts with **One boss** or **A run**. One boss is everything Boss Match had, now also
  with a difficulty of its own, the HUD and your best times. A run is Boss Rush as before. Your Boss Match settings, lists and records are taken over
  once; the old files are kept in `Mods\BossRush\Old Boss Match`. If you had both turned off, Boss Rush stays off.
- **Boss rhythm (Beta) in Boss Practice\***: off by default. On, the practice boss fights as in Boss Rush's One boss, on Veteran, Demon or Nightmare. It
  waits while a boss stands still or repeats a move. Still being tuned.
- **69 more bosses in One boss\***: bosses no mission belongs to. You travel to their own place in the world, or to another boss's arena, and come
  back after. First made by Zack7214.
- **Deathblade, Boarhead and Feathered Demon and Shuten Doji in One boss\***: they only stand in the Battlefield of Carnage, so you start on their real
  floor. A win counts and is saved. First made by Zack7214.
- **Heavier Movement** (new mod): jumps and air attacks take less time, jump height stays the same; long falls and the double jump too.\*
  Four sliders, all at 0 = the game's own.
  Only you, not online, not while transformed.
- **Soft Lock** (new mod): without lock-on, your attacks go to the enemy the stick points at, and a flick between two hits goes on to somebody else.\* Off at first; the first time you turn on Enemy Encounters (Shift + U), Soft Lock is turned on with it.
  "Forward + button" martial arts are toward that enemy too. Reach, range and turn speed have sliders. Only you, not online, not while locked on.
- **Combat Flow** (new mod, takes the place of Extra Weapons):\*
  - Cancel: break off your attacks at any time with a dodge, Mist or a block. Each has its own switch, and all start off. F1 pauses it. Only
    you, not enemies. If you have the other Cancel mod (`cancel.asi`), turn one of the two off.
  - Guardian Spirit: speed of the whole attack, of the wind-up, and of what comes after the last hit (faster, or end it there). All off at first.
  - Extra Weapons as before, plus a third diamond in the game's own weapon display for your third weapon. It now works
    in every arena too (Boss Rush, Training, Boss run), not only at home. Not online, and not in a Roguelike run: you do not have your own weapons
    there. Your settings and weapons carry over.
- **Roguelike** (new mod): pick a class and clear room after room, until you die.\* After each room you choose a door: a weapon, a Martial Art, a
  ninjutsu or a card. The same run code gives the same run. Your own character and saves stay as they are. Not online or in co-op.
  Or play it as a **Boss run**: your own character and gear, bosses only, and a card after each boss.\* On the Mod Combos tab: a random weather for each fight (off by default), and the Style Meter's
  final score on the end card.
  Every room is in another arena, and after each act's boss you go to another map.\*
  Rooms can be wave fights: 48 set fights with 74 more kinds of enemies, where the next ones come while you still fight the first. They know where you are at
  once. From the second loop on, elites are of many kinds, and some rise again if you do not finish them in time; the door says so.\* (Wave fights by Hennadiy1.)
- **Mod Combos** (new mod): every bonus two mods give together, in one list, such as random weather in a Boss Rush.\* Turn all of them off, or
  just one, while you play. Both mods go on as before. What belongs to such a bonus is set there and nowhere else: Random weather in a Boss Rush, the rank
  colour at style rank S, the Style Meter's boss result card and its Soul core points. What you had set stays.
- **Attack Names** (new mod; 2.0.28): a list of your attacks by name while you fight. Off until you press Shift + O.
- **Training > Dojo practice**: enemy health, start health and "enemies don't die" for every enemy in the Dojo missions and in Training
  Practice. Off by default. Not online or in co-op.
- **Training > Player stats: Arts Proficiency always full, and never ends\***: two switches for practice. The gauge stays full and the weapon
  can glow without a fight, and Arts Proficiency can start without one. Once started, it does not run out of time. Off by default. Not in
  Boss Rush, not online.
- **Training > Every boss by name**: every named boss in one list, with filters and favorites. Add any of them beside you.\* Bosses with the same name
  show their number, weapon and health. Not online or in co-op.
- **Regular enemies** (new menu page of Training): soldiers, yokai and every other enemy that is not a boss, one to five at once, 16 together, as normal
  enemies or as training partners.\* Enemy Encounters plays them like all others while it is on. Not online or in co-op.
- **Training: a boss's moves by his state\***: moves his AI never uses are gone from the list. On a boss's page, "Moves of" shows only the attacks he uses
  normally, in his Dark Realm or at low health. Pick one there to repeat and he goes into that state first; in his Dark Realm he stays in it while he repeats.
  The row is there once two states are known. Most bosses have only one so far, and the list learns as you fight. First made by Zack7214.
- **Training: the moves of the boss you fight on Shift + M\***: opens his page in the menu; pick a move and he repeats it. Also in the game's own boss fights.
  Off by default (Active bosses, last option). Not online, not in Boss Rush or Roguelike. First made by Zack7214.
- **Training > Train in a boss arena: empty arenas\***: the 20 Picture Scroll arenas are in the list, with no one in them. The new first row
  switches between "the boss waits there" and "No boss", for the boss arenas where that is possible. The game saves before
  you go to a scroll arena, and then not until you are back; "Return to where I was" takes you out. Items, XP and Amrita you gain or lose there
  stay that way.
- **One boss: your save\***: the game saves before a fight starts, so nothing you did since the last save can be lost in there. If it cannot
  save, the match does not start and says so. The next boss and "Fight again" inside a fight start at once, as before. After going to the
  title screen from a match, the save you load next is written as always.
- **Journey for one boss\*** (2.0.28): start a fight on any Journey your save has unlocked.
- **Carnage Select: all floor bosses in the Depths\*** (2.0.28): the Floor Boss can be any of 50 bosses. Off by default, not online.
- **Camera: Lock-on strength**: how hard lock-on turns the camera, weaker or up to three times as strong. 0 = the game's own. The old
  lock-on row is now called "Camera in grabs / finishers", because that is all it changes.
- **Boss Rush: slower, faster, a lot faster\***: on the raised difficulties the boss fights in long stretches of one speed, 6 to 13 seconds each, with short
  normal ones between. What he does is his own. The speed never changes inside an attack, and he never does the same attack three times in a row.
- **Boss Rush: green is your opening\***: every few seconds he pauses after a blow, often in the middle of an attack
  of several blows, then finishes it. His Ki bar turns green and runs out as the pause does. His next
  blow never lands sooner than a second after it began. Purple means he left an attack early and the next one is coming.
- **Boss Rush: new difficulties\***: Default is the plain game. Veteran, Demon and Nightmare keep the game's own boss health and have 50 / 85 / 105 % more boss damage and
  50 % more boss Ki. Higher up he is faster, plays "a lot faster" more often, leaves attacks early more often, now and then two in a row, and presses harder under 40 % health. Every fight opens calmly. Your openings
  are the same on all three. Older best times are kept and marked "older difficulty"; new runs start new ones. Default's go on.
- **Boss Rush: clearer Ki bar colours\***: orange faster, ice blue slower, red overdrive. The empty part of the bar takes the
  colour too. During an attack the bar already shifts smoothly towards the colour of the next one.
- **Boss Rush: Random weather\***: each fight of a run gets another weather. Off by default. Your own weather comes back when the run ends.
- **Combat Colors** (new mod): your own colours for your combat effects. Pick a ready colour, make one with three sliders, or pick RGB: it runs through all colours. All off at first.
- **Boss Rush: the cards are now Roguelike's Boss run\***: Boss Rush is bosses, difficulty and arena only. For a card after each boss, open Roguelike and set "How to play" to Boss run. Set it up there once. Your old Boss Rush records stay.
- **Boss Rush: Run picks is now called Roguelike\***: after each boss you choose a card that changes the run, with your own character and bosses only. Records and settings stay.
  The card Thick Hide and elite fights now give the boss more Ki (20 / 40 %) instead of more health, which most bosses never got.
- **Boss Rush: Random weather\***: each fight of a run gets another weather, set once you stand in the arena. Off by default, on the Mod Combos tab. Your own weather comes back when the run ends.
- **Weather**: Rain and Storm bring rain to snowy places too. Before, they left the cold as it was.\*
- **Combat Colors** (new mod): your own colours for your combat effects. Pick a ready colour or make one with three sliders. All off at first.
  - Arts: the burst when the Arts Proficiency gauge fills, the glow of your weapon and the light around it, the flash when it starts,
    your slashes while it is active, and the stance display at the bottom right.\*
  - Ki Pulse: sparks, flash, its light and the sign before it.
  - Perfect Ki Pulse: the same colour as the Ki Pulse, or its own.\*
  - Shockwave: the wave of your heavy attacks.\*
  - Slash: what your weapon draws when you attack, with every weapon. One colour for Samurai, one for Ninja.\*
  - After image: the copies of your character that stay behind for a moment in some moves. One colour for Samurai, one for Ninja.\*
  - Martial Arts: everything a martial art shows, with every weapon, Samurai and Ninja: its own colour,
    size, how long it lasts, and an outline with its own colour.\*
  - Guardian Spirit attack: the attack that uses the Spirit gauge, Samurai and Ninja, with the same settings as Martial Arts.\*
  - Talisman: your weapon while a Fire, Water, Lightning or Wind Talisman is on it, and what you throw or shoot with a talisman: colour, size, thickness and outline.\*
  - Hand glow: a round glow on your right hand, your left hand or both, with colour, size and outline. Off by default.\*
  - Rank colour from style rank S: with Style Meter on, everything in this mod takes the colour of your rank from rank S on, and your
    weapon gets the glow and flashes of Arts Proficiency. Only the look, no bonus.\*
  - RGB at style rank S (on the Mod Combos tab, off at first): with Style Meter on, everything in this mod runs through all colours from rank S on, and your weapon gets the glow and
    flashes of Arts Proficiency. Only the look, no bonus.\*
  - Arts Proficiency keeps its info panel. The two mods do not need each other.
- **Overlays hide while the mod menu is open\***: meters, trainers, result cards, the FPS counter, controller and input display. They are
  back when you close it. On a mod's own page its overlays stay, so you see what you move. Off: Display > Hide overlays in the mod menu.
- **Combat Flow, Extra Weapons: Flash Attack with weapon 3\*** (2.0.28) under Control Direct. It learns the move the first time you do a normal Flash Attack.
- **Props that load late\***: two new settings, both off because no gain is proven yet. "Load near props first" (Optimize > CPU, and Mod
  Forge): what is close to you loads before what is far away. "Open file limit" (Mod Forge): the game may keep more than 64 of its files
  open, only when it has room for them.
- **Two settings now in the game menu too**: "Overlay brightness" on Overlays > FPS, and "Upper FPS cap" on Optimize > Game.
- **Combo Trials: share a combo as a code\***: "Copy code" on a trial puts it on the clipboard as a short text for any chat, "Paste code" shows what it
  is before you save it. Nothing you have is overwritten. The ghost is not in the code; to share it too, send the files.
- **Codes for more things\***: copy one, send it, and paste one you got. You always see what is in it first, and what you have is never lost.
  Boss Rush > A run > "Saved runs and codes": bosses, arena, difficulty, modifiers and Fight options; you can now also keep runs under a name.
  Roguelike > "Copy or paste a setup": how to play, class, start weapons, difficulty and run code, or a whole Boss run; the end card has "Copy code"
  too, with how far you came. Combat Colors > "My looks and codes": keep looks, copy them, see what one changes.
- **The mod menu is sorted anew\***: one tab **Modes** has Boss Rush, Roguelike, Training, Carnage Select and Enemy AI, each with its switch. "HUD & Meters" is now
  **Overlays**, and Style Meter is under Combat & Gameplay. Mod Forge shows the same groups. Your own order of the tabs and the ones you had hidden stay.
  Mods by other people can bring a group and pages of their own.
- **HUD layout\***, a new page under Overlays: the place, size and on / off state of every meter and HUD part as one code. It fits any
  resolution, shows what it changes, and has Undo.
- **Fight options as a code\***: "Copy code" and "Paste code" at the end of the page, in Boss Practice, Boss Rush and Roguelike. You see what changes
  before you use it, and one undo for all three modes.
- **Mod Forge: outfits as a code\***: in the three-dot menu of Modded Outfits. It has the outfits that are on, their options and body parts, no files.
  A pasted one shows what goes on and names the outfits you do not have. Undo brings yours back. (Windows and Linux.)
- **Combo Trials: share your combos\***: drop the trial files a friend sent you on Mod Forge, or pick them with Install mod. They are in the
  game at once, no restart. Your own files are one click away: "Open trials folder" on the Combo Trials card. A broken file, or one from a
  newer version, is refused and Mod Forge says why; nothing you have is ever replaced. (Windows and Linux.)
- **Less waiting at screens**: two new switches under QoL & Visuals > QoL, next to "Skip load tip screen", both off by default. "Skip start logos":
  no company logos and notices at the start, about 10 seconds sooner at the title. It does not change loading times or FPS. "Shorter
  defeat screen": you can retry about 1.5 seconds sooner after your own defeat, the screen still fades in as usual. Not online.
- **Shorter end of loads\***: a new setting, off because it is not proven in the game yet. You can move about 1.2 seconds sooner after a load,
  not online.
- **Mod Forge: Stop Nioh 3\***: while the game runs, the Launch button stops it. It asks first, because progress since your last save is
  lost. The game is asked to close, and only ended when it does not. (Windows, and the new Mod Forge.)

## Fixed

- **Bosses your game version does not have\*** are grey in every boss list and say "Not in this game version"; Boss Rush leaves them out. A boss
  that could not be summoned in training now says so on screen.
- **Training: "Train in a boss arena" and "Train here" are always there\***, also after a Boss Rush or while you stand in an arena. Pick one
  and it replaces what is there. Only during a Boss Rush or boss fight they are grey and say why. They are on the Return object's page too,
  and the menu opens on Active bosses once the boss has arrived.
- Infinite health and Can't die: no more falling down as if dead after a hit that would have killed you. (2.0.28)
- Bosses you already removed no longer block new ones. (2.0.28)
- Boss fights: the game could crash when you were beaten and the boss was removed or the fight restarted at once (auto retry).*
- Boss Rush: the end of a run is a clean end.* The result card closes by itself after 12 seconds or as soon as something new begins, "Fight again"
  starts the run over, End run takes the boss away, and leaving the arena ends the run. The Return object stands on the floor, and only A
  right at it opens its menu.
- One boss: Yamagata and Okita start where their fight begins, so the boss comes at once.*
- Soul Cores: "Soul core damage" and "Soul core transform damage" are on its own tab now and work without Training.* Set them there again if
  you had changed them. "Infinite soul cores" stays in Training and works with every soul core use.*
- Soul Cores: the crouch cancel after an aerial works again.* (2.0.28)
- Soul Cores: a crouch right after a soul core press no longer cancels the transformation ("Crouch cancel window" is gone).* The crouch cancel trainer stays.
- Soul Cores: the `SealDefer` setting works on game version 3.00 again.*
- Style Meter: every soul core you use in a fight gives its points exactly once, also with infinite soul cores on. Selling one, or using
  another item right after it, no longer counts.*
- Menu: long lists can be scrolled to the end again.
- **Fight options: one page for every boss mode\***: Boss Practice, Boss Rush and Roguelike's Boss run each have one row "Fight options", and all open the same page with the same values:
  final blow, no grapple in Ki break, boss loot, death animation, infinite health and Ki, your damage, boss damage, HP / Ki numbers, Dark Realm for the whole fight. What you had set stays.
  Boss loot and No grapple now count in Boss Rush too; before, they were switched off there. Needs Training turned on.
- **Training: the player and boss pages say where each setting counts\***, and "Reset to defaults" names what it leaves alone. The boss page is now "Boss Ki".
- **Boss Rush: tidier difficulty values\***: faster, slower and overdrive attacks are plain On / Off, two rows that did nothing are gone, and the texts are in plain words. Your own values stay.
- **Training: Player settings is a main entry now\***, third after Boss Practice and Combo Trials: infinite health, Ki, damage and speed.
- Menu: LT / RT reach every page again, also Player.*
- Training switched off on the Mods page now also stops infinite health, for you and for bosses.*
- Result cards: A and the D-pad no longer also act in the game while a card is open.*
- A crash writes one crash file, not one every second.*
- Menu: when the settings file cannot be written (read-only), a preset now ends with one message instead of saving again and again.*
- If the mod menu cannot start, a message box now tells you.*
- World shading costs less processor time, and no longer fills the log.*
- The shaders the mod has learned stay after a game update and after a clean install.*
- "Local VRAM upload heap (ReBAR)" no longer stops for good after 1 GB: memory the game has freed is no longer counted.*
- "Skip combat post-filter" is gone, also from the three Handheld presets. It never did what it said, and repaired it saved less than 0.5 %.*

## Changed

- **Boss Rush and Training are separate mods now\***: each works complete on its own, and neither has rows that lead to the other any
  more. The "Train" rows are gone from the boss list: use "Train in a boss arena" on the Training page. At the end of a fight you only see
  the menu of the mod the fight belongs to. "Fight now" always loads the mission.
- **Shift shortcuts\***: a key you press together with Shift for one of our shortcuts no longer reaches the game. Shift + 1 no longer also
  uses a healing item.
- **DLC bosses, enemies and arenas need the DLC\***: also in Jumpscare, Enemy AI, Roguelike, One boss and Training's "Add an enemy", and for the three
  Edo Picture Scrolls (DLC 1). If you own both DLCs, nothing changes.
- **Shift + 9** turns Can't die or Infinite health off, and the one you used last back on.*
- **Practice: F9** freezes the fight, **F6** moves it one frame. Both are on the Hotkeys page.
- **Camera: F7 and F8 are off by default.** They are only for bug hunting. You can set keys for them again.
- The gold line at the side of the selected row in the menu is gone. The row keeps its highlight.
- The Hotkeys page now also shows the shortcuts of the single mods.
- "Fix hit slow-mo" is now called **Fix slow-mo in moves**, because that is what it does: below the fps cap, the slow part of some moves
  lasts its normal time. It works as before.

- **Roguelike, the full run: many more enemies.** About 9 in the first room, 14 to 20 in the first act and up to 30 later. They come in waves, the next one while the last few of the wave before still stand. Most of them are weak and quick. The wave fights by Hennadiy1 are now the normal room, from the first one on. Elites do not come alone, and every boss calls for help at half health. The door says how many enemies and how many waves wait.
- **Roguelike, the full run: harder on every difficulty.** Damage starts at 120 % on Default and grows with every room and every act. Several enemies attack at the same time: three on Default and Veteran, four on Demon and Nightmare, one more from act 3 on. In exchange each normal room gives an Elixir, an elite two and a boss three. On Default and Veteran no single hit of a normal enemy kills you from full health.
- **Roguelike, the full run: you learn your moves one by one.** A weapon starts with three Martial Arts, one for each stance. Every second or third room teaches a new one, a different one behind each door, and says how to do it. In a fight its buttons are shown big until you have hit with it twice. The moves on the screen show only what works in your stance, and what follows right now lights up.
- **Roguelike, the full run: 81 bosses.** 44 of them wait at the end of an act, easier ones first; 37 smaller ones stand behind one door in every act, for two rewards. From act 3 on two bosses can come at once.
- **Boss rhythm (Beta)**, a new option of Roguelike for the full run and the Boss run, off at first: bosses fight in Boss Rush's rhythm, with faster and slower stretches and openings to use. Off, they fight with their own moves at one steady speed. Records with and without it are kept apart; your old ones count as with it. Boss Rush and One boss keep the rhythm as part of the difficulty.

## Only if the new Mod Forge ships (not decided; the switch is on "old")

- **Mod Forge is a new program\***, the same on Windows and Linux.
- It can uninstall the mods, and installs a mod when you drop its zip on it.
- Linux has a zip of its own, `Nioh3-<version>-linux.zip`. The zip for manual installation is called `Nioh3-<version>-manual-setup.zip` and is for Windows.
