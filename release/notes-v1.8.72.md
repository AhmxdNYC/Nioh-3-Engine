# v1.8.72

Fixes the start-up crash some players got after changing the button layout, makes the hold-attack fix work for your own character again, and turns on frame generation's "queue 1 more real frame" by default.

- Frame gen: queue 1 more real frame now on by default (Ally input lag 109 -> 68 ms, real fps 19 -> 31)
- Fixed: crash after changing buttons (report #51, #87, #88)
- Fixed: hold-attack fix and enemy timers (report #194)

Details:

- **Frame generation:** "queue 1 more real frame" (in the Frame Gen menu) is now on by default. On the ROG Ally with frame generation on, input lag went from 109 to 68 ms and real fps from 19 to 31. You can still turn it off in the menu.
- **Frame generation, more:** the game now starts its next real frame sooner (about 2% more fps on ROG Ally). A new option lets the in-between frame be drawn alongside the next real frame (off by default, same picture). On Linux and handhelds the CPU no longer busy-waits for frame generation, which leaves more power for the GPU.
- **Graphics-limited PCs:** some small effect work now runs alongside the main drawing (about 2% more fps on an RX 6650 XT), and the game does a bit less CPU work each frame when updating which parts of the world are visible.
- **Updating keeps these speedups on** even if your settings file was made by an older version; you can still turn each one off.
- **Crash fix (report #51, #87, #88):** the game no longer crashes at start-up, after loading a save or after changing the button layout. It read its button tables while rebuilding them.
- **Title screen crash:** fixed a rare crash when the game reads controller input before a controller is fully set up.
- **Hold-attack fix:** works for your own character again. Since v1.8.66 it had quietly turned itself off for the player, so held attacks could come out late.
- **Enemy timers (report #194):** timers like how long a boss stays out of Ki now run at normal speed with the 120 fps cap even when your game runs below 120 fps.
- **More logging for report #193:** the game log now checks the PC's clock and timer health, to find why one setup gets different timing than others.
- **Crash reports:** when a crash also pops up an error box, the report is no longer overwritten. Bug and crash reports also say which parts of the game keep the CPU busiest and how many things the game draws per frame.
- **Game updates:** if a game update moves a part of the game a fix depends on, that one fix now turns itself off safely and says so in the log.
- **Training style meter:** its controller and keyboard checks use less CPU (on by default).

Everything from v1.8.71 and earlier is included.

For a fresh installation use Nioh3-Setup.exe, Nioh3-Setup-Linux.pyz, or the full-install ZIP (includes the loader). The combined ZIP is an update payload; existing installs update through Nioh3Updater or the in-game Update page.
