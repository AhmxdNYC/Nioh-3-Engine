## v2.0.8 — Style meter fix after updating, boss hotkeys and Stone of Penance tools

### Fixes
- **Style meter (and the rest of Training) broken after updating to v2 (report #326).** A leftover v1.9 `.asi` next to the new mod files could keep the old version running, which reads the wrong memory on the current game patch. The loader now tells old from new by the build date inside the file, not the date the file was copied, and moves the old copies to `Nioh3-old-asi-backup\`.
- **Next game patches:** Training, Style Meter and the other modules keep the DLC2 memory layout on any game version from DLC2 on, instead of falling back to the old layout when the game updates.
- `Nioh3Engine.log` no longer drops lines when an antivirus scan holds the file for a moment.

### New (all OFF / unchanged until you use them)
- **Shift + =** turns boss HP / Ki numbers on or off, anywhere. The numbers now also show on the game's own boss bars (missions, Carnage / Depths). The same toggle is on **Combat & Practice > Player**.
- **Shift + 9 (Can't die)** now works everywhere you play (missions, open field, Carnage), not only in Training / Boss Matches. Refused online and in co-op.
- **Shift + Minus** puts every live Training boss at 1 HP, so the next hit finishes it.
- **Stone of Penance** row (**Combat & Practice > Player**): keeps the Stone you have in use at the +value you pick (Shogun 0-5, Enlightened 0-7, Nioh 0-9), and shows what that +value does to enemy HP, Ki and damage.
- **Boss result card** shows the Stone of Penance in use (for example "Enlightened +7"), small at the top. Label only: it never changes your score or grade. Saved best cards keep it.
- **Ki Pulse timing** trainer (**Combat & Practice > Player**): a bar shows where your Ki Pulse landed against the game's perfect window, your last 10 pulses and your perfect rate.
- **Boss Match gate:** "Fight again directly (faster)" reloads the same fight without the trip to the shrine; "Fight again after visiting the shrine" is the old way (the game saves there).

### How to Install / Update
- **Existing Users (Mod Forge v2.0.0+):** Open **Nioh 3 Mod Forge** and click **Check updates** / **Update**.
- **Fresh Install (Windows):** Download and run **`Nioh3-Setup.exe`**.
- **Fresh Install (Linux / Steam Deck / ROG Ally):** Run `python3 Nioh3-Setup-Linux.pyz`.
- **Manual Zip:** Extract **`Nioh3-2.0.8-full-install.zip`** directly into your Nioh 3 game folder (next to `Nioh3.exe`).
