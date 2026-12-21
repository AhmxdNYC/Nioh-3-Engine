# v1.8.71

PS5 controller haptics no longer spin a CPU core, a new Frame Gen option to queue one more real frame, and [ExtraPerf] Enabled = 0 now also turns a forced XHALF off.

- PS5 haptics no longer spin a CPU core (report #193)
- Frame Gen: queue 1 more real frame (off by default)
- ExtraPerf off also turns forced XHALF off
- New settings are added to your ini files automatically

Details:

- **PS5 controller haptics (report #193):** the DualSense haptic stream thread now waits about 1 ms per pass (high-resolution wait) instead of busy-looping a CPU core. The log shows its CPU use, real pause and loop period every 30 s.
- **Frame Gen queue:** a new Frame Gen menu row, "queue 1 more real frame" ([Patches] FgQueue = 1), lets the game queue one more real frame while FSR frame generation is on. On the ROG Ally this took real fps from 18 to 27.5 and lag from 109 to 68 ms with frame gen on. Off by default; the log shows "FgQueue: off" or "on".
- **ExtraPerf:** [ExtraPerf] Enabled = 0 now also turns a forced XHALF off.

Everything from v1.8.70 and earlier is included.

For a fresh installation use Nioh3-Setup.exe, Nioh3-Setup-Linux.pyz, or the full-install ZIP (includes the loader). The combined ZIP is an update payload; existing installs update through Nioh3Updater or the in-game Update page.
