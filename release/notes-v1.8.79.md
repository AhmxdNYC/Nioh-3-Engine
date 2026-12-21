# v1.8.79

Fix: the 120 fps enemy Ki fix now turns on for every player. Everything from v1.8.78 is included.

- Fixed: 120 fps Ki fix (AI timers) now turns on for players whose game had no free fast thread slot (report 200)

Details:

- **AI timer fix for every PC:** on some PCs the game had already used all 64 fast thread slots, so the 120 fps Ki fix (AiTimer120 / AiStepReal) logged "not installed (no thread-local slot below 64)" and stayed off. Its per-thread data now lives in the mod's own thread-local block, so it no longer needs a free slot. No new setting.

Everything from v1.8.78 and earlier is included.

For a fresh installation use Nioh3-Setup.exe, Nioh3-Setup-Linux.pyz, or the full-install ZIP (includes the loader). The combined ZIP is an update payload; existing installs update through Nioh3Updater or the in-game Update page.
