## v3.0.4 — On/off keys for mods, and switches against late houses

Your updater or Mod Forge installs it; you don't need Setup again. Mod Forge gets a new version too, so it shows the new switches.

### New
- **Houses and props that appear late**: three new switches to try, all off (Mod Forge, "Late houses"). They may help on some PCs; please tell us. The log now also shows how long the graphics driver takes for texture updates.
  - **Load more at once**: 16 or 24 houses and props at a time while you play, instead of the game's 10.
  - **Group texture updates**: they go to the graphics driver in groups instead of one by one.
  - **Near ones first**: this was "Prioritize nearby props when loading". It pushed houses and props further back the longer you played; that is fixed.
- **On/off key for your mods**: every mod that can be switched while the game runs can have its own key now. Set it in Mod Forge under Hotkeys; they are all empty at first. Mod Forge warns you if a key is already used.
- **Shortcuts switch their mod on**: press a mod's own shortcut while the mod is off, and it turns on. If a mod can only start with the game, a note says so.
- **Style Meter**: Shift + L turns it on and off. By Zack7214.
- **Camera Customization**: Shift + Y zooms the camera out and back: to the distance you set, or by 300 if you have none. It also turns Camera Customization on if it was off. By Zack7214.
- **Camera Customization** can now be switched on and off during the game.

### Fixed
- **Reports**: every mod gets its share of the log lines now. Before, a few mods with a lot of text took nearly all of them. If a report is too long, the enemies' decision lines are shortened first and no longer your settings.
- **Report box**: with "Share data" off it said that a copy is kept. It keeps none, and no longer says so.
