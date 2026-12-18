## v2.0.7 — Outfit mods just work, and a Report button in Mod Forge

### Outfit / skin mods
- **Drag any outfit mod into Nioh 3 Mod Forge and turn it On.** Mods made for the Nioh 3 mod manager (with a `nioh3modmanifest.json`) now install as they are meant to.
- **Body showing through outfits is fixed.** Outfits that come with a `BodyPartMask.ini` now hide (or show) the right body parts in game. Mod Forge works out which armor the outfit replaces, so masks made before the December update still land on the right armor.
- **"Replaces: …" line.** Each outfit shows which armor it replaces (for example "Onmyo Hunting Garb (F)"). Equip that armor in game to see the outfit.
- **Options dropdowns.** Outfits with choices (pants or no pants, shoes, skirt length…) get a dropdown on their row. Changing it re-applies the outfit right away.
- **More texture types.** Outfits using `.g1ts` textures now work.
- **Two outfits for the same armor:** the one you turned On last is used, and its row says so. Turn one Off if the mix looks wrong.
- Mod Forge now tells you when an outfit has files it could not use, instead of skipping them silently.
- Body hiding and option dropdowns are in the Windows Mod Forge; the Linux Mod Forge does not have them yet.
- Safe after game patches: if a Nioh 3 update changes the game files, the body-hiding part is paused automatically until you open Mod Forge again, which rebuilds it. Vanilla mode and turning outfits Off remove it completely.

### New Report window
- The **Report** button in Mod Forge now opens a window: pick what it is about, type what went wrong, optionally leave a Discord/Nexus name, and press **Send**. It goes to the same place as the Report box in the in-game mod menu, with logs attached (your Windows user name, PC name and Steam id are removed). You see "Sent. Thank you!" with a reference, or why it could not be sent (a copy is kept in `Nioh3Reports\`).

### How to Install / Update
- **Existing Users (Mod Forge v2.0.0+):** Open **Nioh 3 Mod Forge** and click **Check updates** / **Update**.
- **Fresh Install (Windows):** Download and run **`Nioh3-Setup.exe`**.
- **Fresh Install (Linux / Steam Deck / ROG Ally):** Run `python3 Nioh3-Setup-Linux.pyz`.
- **Manual Zip:** Extract **`Nioh3-2.0.7-full-install.zip`** directly into your Nioh 3 game folder (next to `Nioh3.exe`).
