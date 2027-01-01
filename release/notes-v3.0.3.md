## v3.0.3 — Save library in Mod Forge, faster shrine travel, small fixes

Your updater or Mod Forge installs it; you don't need Setup again. Mod Forge gets a new version too.

### New
- **Mod Forge, Saves page**: keep your save under a name, start a new empty save, rename and delete saves, and import backups you exported. Your current save is always kept first. Saves is also on the start page now, right under Hotkeys.

### Fixed
- **The game could close by itself about 15 seconds into a slow start** (#377): the fix for how the game keeps its controller list now goes in first, not last.
- **Mod Forge**: if an update closed it while it was asking whether to share crash and bug data, it counted that as "No". Now it asks again at the next start.
- **Training, Shift + 2**: it now also stops a move or combo that you picked in the menu, when the boss has not attacked by himself yet.
- **FPS counter**: XeSS's generated frames are counted now. Before, it showed only the game's own frames and "FG off".

### Changed
- **Fast travel to a shrine is faster**: about 1.5 seconds on our test PC.
- **Saves tab in the mod menu**: it is always there now. With a character loaded it tells you to go back to the title screen.
- **When the game fails to start** ("Failed to initialize"): the log and the report now say at which step. If the graphics card refuses memory that the "Use fast GPU memory (Resizable BAR)" option asked for, the mod asks again the game's own way. This is a safeguard; the cause of the reported failures is not known yet.
- **Houses and props that appear late**: the log now shows what was late and at which step, so we can find the cause. Nothing to turn on.
- **Overlay with XeSS frame generation**: two safeguards, against an overlay that shows on every second frame only and against a frozen picture when another overlay hooks the same place.
- **Weather**: reports now contain its settings.
- **Share codes**: a copied code now comes with a few plain words that say what it is and how to use it. Copy and paste the whole message. Old codes still work, and 3.0.0 to 3.0.2 can read the new messages.
- **Outfit codes** say plainly that there are no outfit files in them: you need the outfits installed already. If you don't have some, Mod Forge names them.
