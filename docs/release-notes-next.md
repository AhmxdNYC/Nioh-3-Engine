# Release notes for the next version (draft)

Nothing here is published. `*` = in the code and tested outside the game, but not yet seen working in the real game.
"(2.0.28)" = the public 2.0.28 already had it.

## Before you update

- **Run Setup once.** The updater you have now cannot install this version. Download `Nioh3-Setup.exe` (Linux, Steam Deck, ROG Ally:
  `Nioh3-Setup-Linux.pyz`) and run it one time.
- **Settings start fresh.** Each mod now reads only its own settings file. Nothing is carried over. Share data is off until you turn it on.

## New

- **Heavier Movement** (new mod): jumps and air attacks take less time, jump height stays the same; long falls and the double jump too.\*
  Four sliders, all at 0 = the game's own.
  Only you, not online, not while transformed.
- **Attack Names** (new mod; 2.0.28): a list of your attacks by name while you fight. Off until you press Shift + O.
- **Training > Dojo practice**: enemy health, start health and "enemies don't die" for every enemy in the Dojo missions and in Training
  Practice. Off by default. Not online or in co-op.
- **Training > Add an enemy**: every named enemy and boss in one list, with filters and favorites. Bosses can be added. Regular enemies
  are listed but cannot be added yet unless you turn it on in `Nioh3Training.ini` (`SummonRegular = 1`).\* Not online or in co-op.
- **Boss Match difficulty\*** (2.0.28): start a Boss Match on any Journey your save has unlocked.
- **Carnage Select: all floor bosses in the Depths\*** (2.0.28): the Floor Boss can be any of 50 bosses. Off by default, not online.
- **Camera: Lock-on strength**: how hard lock-on turns the camera, weaker or up to three times as strong. 0 = the game's own. The old
  lock-on row is now called "Camera in grabs / finishers", because that is all it changes.
- **Arts Proficiency: Ki colour**: your own colour for the burst when the gauge fills. Off by default. Only that burst so far.
- **Extra Weapons: Flash Attack with weapon 3\*** (2.0.28) under Control Direct. It learns the move the first time you do a normal Flash Attack.

## Fixed

- Infinite health and Can't die: no more falling down as if dead after a hit that would have killed you. (2.0.28)
- Bosses you already removed no longer block new ones. (2.0.28)
- Boss Match: Yamagata and Okita start where their fight begins, so the boss comes at once.*
- Soul Cores: the crouch cancel after an aerial works again.* (2.0.28)
- Soul Cores: the `SealDefer` setting works on game version 3.00 again.*
- Menu: long lists can be scrolled to the end again.
- Menu: LT / RT reach every page again, also Player.*
- Training switched off on the Mods page now also stops infinite health, for you and for bosses.*
- Result cards: A and the D-pad no longer also act in the game while a card is open.*
- A crash writes one crash file, not one every second.*
- Menu: when the settings file cannot be written (read-only), a preset now ends with one message instead of saving again and again.*
- If the mod menu cannot start, a message box now tells you.*

## Changed

- **Shift shortcuts\***: a key you press together with Shift for one of our shortcuts no longer reaches the game. Shift + 1 no longer also
  uses a healing item.
- **Shift + 9** turns Can't die or Infinite health off, and the one you used last back on.*
- **Practice: F9** freezes the fight, **F6** moves it one frame. Both are on the Hotkeys page.
- **Camera: F7 and F8 are off by default.** They are only for bug hunting. You can set keys for them again.
- The Hotkeys page now also shows the shortcuts of the single mods.
- "Fix hit slow-mo" is now called **Fix slow-mo in moves**, because that is what it does: below the fps cap, the slow part of some moves
  lasts its normal time. It works as before.

## Only if the new Mod Forge ships (not decided; the switch is on "old")

- **Mod Forge is a new program\***, the same on Windows and Linux.
- It can uninstall the mods, and installs a mod when you drop its zip on it.
- Linux has a zip of its own, `Nioh3-<version>-linux.zip`. The full-install zip is for Windows.
