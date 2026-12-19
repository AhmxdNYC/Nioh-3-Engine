## v2.0.21 — older game builds get the full fix set, better freeze reports, End Nioh 3 button

### Changes
- **Six EngineFix features now work on older game builds.** On 3.00.01 and any build other than 3.00.02, the renderer drain (RD), present-queue drain (PD), async compute slots (AS), present wait (W6), waitable-handle leak fix (WL) and display-reset probe (RS) used to switch themselves off. They now find their game code by pattern on every build. Fourteen other safety checks also look up the right code for your build now, instead of comparing against 3.00.02 addresses.
- **Mod Forge: "game still running" is accurate.** Mod Forge now checks for a real, live Nioh3.exe, so Steam/Proton helpers, leftover handles or a crashed game no longer block updates or Launch. When the game really is running, Mod Forge shows its process IDs and an **End Nioh 3** button (asks first). Windows and Linux.
- **Freeze reports survive Alt+F4.** EngineFix keeps the previous session's log as `Nioh3EngineFix-prev.log`, and reports include its key and freeze lines, so a hang you closed with Alt+F4 still shows up in the next report.
- **No more false freezes with frame generation.** With FSR frame generation on, the freeze counter could count normal gameplay as long freezes. It now reads frames from the frame-generation path too.
- **More detail on freezes.** Freeze (STALL) lines now sample where the busiest thread is spinning.

### Fixes
- Includes everything from earlier versions.

### How to Install / Update
- **Existing Users (Mod Forge v2.0.0+):** Open **Nioh 3 Mod Forge** and click **Check updates** / **Update**.
- **Fresh Install (Windows):** Download and run **`Nioh3-Setup.exe`**.
- **Fresh Install (Linux / Steam Deck / ROG Ally):** Run `python3 Nioh3-Setup-Linux.pyz`.
- **Manual Zip:** Extract **`Nioh3-2.0.21-full-install.zip`** directly into your Nioh 3 game folder (next to `Nioh3.exe`).
