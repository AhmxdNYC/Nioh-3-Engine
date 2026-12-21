## v2.0.2 — Anti-Slop UI/UX Polish, Community Mod Multi-Config (`SkillConfig`) & Reference Charts Viewer

### Highlights
- **UI/UX Polish Pass (Mod Forge & In-Game Menu/Overlays)** *(Warm Dark Graphite direction inspired by `unslop` by `@heydamir`, CC BY 4.0)*:
  - **Nioh 3 Mod Forge (Windows & Linux/SteamOS Web UI):**
    - Replaced bright white primary buttons with a cohesive **Forged Amber gold** `Launch Nioh 3` CTA matching the header crest and active tab underline.
    - Upgraded all `On`/`Off` toggles across Mods, Settings, and Tools into real sliding pill switches, joined the `All | Active | Off` filter bar, compacted the Drop Zone and In-Game Mod Menu strip, and moved `Details` inline with the footer to show more mods above the fold.
    - Flattened the Settings header onto the canvas, hid raw `[Section] Key` clutter unless `Advanced: On` is toggled (still available on hover tooltip), demoted `NEXT LAUNCH` pills to quiet inline labels shown only while the game is running, and fixed sidebar truncation (`Extra performance`).
    - Flattened the Keybinds conflict banner into single-layer hairline rows, moved the INI path once to each mod group header, made keycaps clickable to rebind, and aligned the `Off` column cleanly.
    - Flattened nested cards in Tools and Saves into hairline-separated rows, removed redundant navigation cards and instruction loops, and replaced native white Windows popups in Saves with dark confirm dialogs.
  - **In-Game Mod Menu (`F10` / `Esc ×3` / `Start ×3`) & Text Overlays:**
    - Stripped redundant ASCII brackets from active Pack Tabs, Sub-Tabs, and `ON`/`OFF` graphic pills, and separated Row 2 Sub-Tabs into a quieter underline tier.
    - Fixed Warm Dark Graphite palette leaks across section headers, loading cover screens, and the Report Box (full 4-sided rounded frame + vertical caret + modality-aware footer).
    - Unified row height and alignment across flat and hosted pages, added a matching 2px scrollbar to all flat pages, and scoped `Stats/s` telemetry strictly to performance/diagnostics pages.
    - Streamlined the FPS counter (`FPS: 60` without `| FG: off` noise; `FPS: 60 -> 120 (FG)` when active), condensed the startup toast into 3 clean lines, and made the top-right corner reminder modality-aware. *(Style Meter, DPS Meter, Frame Meter, and Controller Overlay visuals remain unchanged.)*
- **Generic Multi-Config & Reference Charts Viewer for Community Mods (In-Game + Mod Forge):**
  - Community mods with multiple configs and PNG reference charts (such as `Nioh3SkillMod` with `SkillMod.yaml`, `SkillConfig_v*.yaml`, and move/skill chart PNGs) are now discovered automatically in both the **In-Game Mod Menu** and **Nioh 3 Mod Forge** (Windows & Linux).
  - Supports multi-section YAML hex-catalog dropdowns with section filter pills/cycling (`Sword`, `Dual Swords`, etc.) and a built-in **Charts** viewer (`Fit` / `100%` / `125%` / `150%` zoom, vertical scroll, and Beside Menu / Center Large placement in-game).
- **Live Update Detection & Relaunch Fix:**
  - Fixed live version detection reading `Nioh3EngineFix.log` while `Nioh3.exe` is running (`FileShare.ReadWrite`), refreshed the `Update & Relaunch` prompt to Warm Dark Graphite, and added a clean process termination fallback on relaunch.

### How to Install / Update
- **Existing Users (Mod Forge v2.0.0+):** Open **Nioh 3 Mod Forge** and click **Check updates** / **Update** (updates both Mod Forge and the Mod Suite cleanly while preserving all your `.ini` settings).
- **Fresh Install (Windows):** Download and run **`Nioh3-Setup.exe`** (installs Rewrite v2.0.2 + Nioh 3 Mod Forge + Ultimate ASI Loader automatically).
- **Fresh Install (Linux / Steam Deck / ROG Ally):** Run `python3 Nioh3-Setup-Linux.pyz`.
- **Manual Zip:** Extract **`Nioh3-2.0.2-full-install.zip`** directly into your Nioh 3 game folder (next to `Nioh3.exe`).
