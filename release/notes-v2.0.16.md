## v2.0.16 — Faster starts, 120 FPS enemy fixes, shortcuts popup

### New
- **Shortcuts popup.** After updating, you'll be asked once whether to show the shortcuts note in the top-right corner: **Keep** or **Hide**. It appears at the title screen, or at your first pause if you skip the title, never during gameplay. This includes players who had turned the note off before. Press **F11**, or hold **View + D-pad Down** on a controller, to show or hide it at any time.
- **Faster game starts.** The saved shader pipeline library (PL) is now on by default and covers the game's whole start-up shader list. The first start after a graphics driver or game update builds it again, so that one start is not faster.

### Fixes
- **120 FPS enemy fixes now fully install on the current game versions.** The enemy approach-speed fix was being blocked and is now applied.
- **Linux "Launch with":** Steam-style launch lines now work, including `NAME=value` settings and `%command%`. The dinput8 override is added for you automatically.
- **Setup** now opens Mod Forge when it finishes.
- **Mod Forge accepts any mod file type now.** Drag-and-drop of the new Skill Mod v2.2 (including over v1.9) works.
- **Mod Forge's Skill Mod settings and keybinds** now edit the file Skill Mod v2.2 actually uses.
- **Outfit body masks:** Mod Forge now understands BodyPartMask v1.1 key-based masks, and you don't need the BodyPartMask plugin with Mod Forge.
- Includes everything from earlier versions.

### How to Install / Update
- **Existing Users (Mod Forge v2.0.0+):** Open **Nioh 3 Mod Forge** and click **Check updates** / **Update**.
- **Fresh Install (Windows):** Download and run **`Nioh3-Setup.exe`**.
- **Fresh Install (Linux / Steam Deck / ROG Ally):** Run `python3 Nioh3-Setup-Linux.pyz`.
- **Manual Zip:** Extract **`Nioh3-2.0.16-full-install.zip`** directly into your Nioh 3 game folder (next to `Nioh3.exe`).
