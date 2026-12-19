## v2.0.23 — the shader library now saves with DLSS / frame generation on

### Fixes
- Fixed the pipeline library (PL) never saving shaders when DLSS/frame generation or another D3D12 wrapper (ReShade, overlays) is active, so later launches load them instead of compiling.
- Includes everything from earlier versions.

### How to Install / Update
- **Existing Users (Mod Forge v2.0.0+):** Open **Nioh 3 Mod Forge** and click **Check updates** / **Update**.
- **Fresh Install (Windows):** Download and run **`Nioh3-Setup.exe`**.
- **Fresh Install (Linux / Steam Deck / ROG Ally):** Run `python3 Nioh3-Setup-Linux.pyz`.
- **Manual Zip:** Extract **`Nioh3-2.0.23-full-install.zip`** directly into your Nioh 3 game folder (next to `Nioh3.exe`).
