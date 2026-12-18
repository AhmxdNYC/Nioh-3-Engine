## v2.0.12 — Outfits tab, Particles settings, tab order, ASI loader clash fix

### New
- **Outfits tab.** Outfits now have their own top tab in the mod menu. Pick an outfit from your installed outfit mods and your character changes look right away, no restart needed.
  - **After updating, open Mod Forge once with the game closed.** Mod Forge re-bakes your outfits on that start. Until you do, the Outfits tab has nothing to offer.
  - **Each armor piece's look comes from the outfit mod you turned on last.** If two mods replace the same piece (for example, 2B Kaine and Moutan Peony both replace the Onmyo Hunting Garb), the one turned on last wins for that piece. Mixing pieces from different mods works fine.
- **Particles (QoL & Visuals → Particles).** Three settings in one place:
  - **Amount** thins out effects evenly for more fps, instead of dropping whole effects.
  - **Visibility** makes effects fainter.
  - **Size** makes effects smaller.
- **Choose your tab order.** On **Menu → Mod Menu** you can move any top tab earlier or later, hide tabs you don't use, or reset the order.
- **The menu reopens where you left it.** Closing and opening the menu brings you back to the same tab and row. The first open of a session starts on your first tab.
- **Loading times in reports.** Reports and crash reports now include your recent level load times. **If your loads are slow, send a report from the Report box right after a slow load.** For more detail, set `[Debug] AssetLog = 1` in the EngineFix settings before you play.

### Fixes
- **"Two ASI loaders" clash fixed automatically.** If a second ASI loader ended up in your game folder (for example after importing SkillMod), Mod Forge now turns the extra one off on its own when Auto-fix is on (Windows and Linux), and never adds a second loader itself. On Linux the clash notice also has a **Fix it** button.
- Includes everything from v2.0.7–v2.0.11.

### How to Install / Update
- **Existing Users (Mod Forge v2.0.0+):** Open **Nioh 3 Mod Forge** and click **Check updates** / **Update**. Then start Mod Forge once with the game closed so your outfits get re-baked.
- **Fresh Install (Windows):** Download and run **`Nioh3-Setup.exe`**.
- **Fresh Install (Linux / Steam Deck / ROG Ally):** Run `python3 Nioh3-Setup-Linux.pyz`.
- **Manual Zip:** Extract **`Nioh3-2.0.12-full-install.zip`** directly into your Nioh 3 game folder (next to `Nioh3.exe`).
