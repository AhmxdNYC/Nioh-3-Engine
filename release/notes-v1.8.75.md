# v1.8.75

Hotfix: with the game's own frame generation (FSR) turned on, the mod's overlays and menu work again. Everything from Zack's v1.8.73 (boss keyboard shortcuts, boss HP / Ki numbers, Juggle Combo!, Dark Realm rows) and v1.8.74 (style rank colors, Classic rank colors toggle) is included.

- Frame generation on: overlays and mod menu work in gameplay, no flicker
- L3/R3 show as icons in the input display
- 120 fps cap: every character updates every frame
- Particle Amount v1 (experimental): 100/75/50% particles

Details:

- **Frame generation fix:** with the game's own FSR frame generation turned on, the mod only ran its overlay and menu while a game menu paused frame generation. The input display and fps overlay only showed in game menus, the mod menu barely opened, and the stick did nothing in the shrine menu. The mod now runs them on every real frame, so they work in gameplay too.
- **120 fps cap, full rate:** at the 120 fps cap the game used to switch into a half-rate mode where many characters' AI, status effects and action events only update every 2nd frame. That mode is now off by default, so every character updates every frame and every timer counts real time, like at 60 fps. It costs some CPU at the 120 cap. Your ini is switched to the new default once; to go back set `FullRate120 = 0` under `[General]` in Nioh3EngineFix.ini.
- **Overlay flicker with frame generation:** the overlays were drawn only on the real frames, not on the frames FSR frame generation adds in between, so they flickered. They are now drawn on every frame that reaches the screen.
- **Particle Amount (v1, experimental, needs debugging):** a new Extra performance row sets how many particles every effect emits: 100% (the game, default), 75% or 50%. Lower values thin out sparks, embers, smoke and hit effects; every effect still plays. Set `ParticleAmount` under `[ExtraPerf]` in Nioh3EngineFix.ini. Off (100) unless you change it.
- **Input display:** pressing a stick (L3 or R3) now shows its own icon in the input history.
- **Level sync (Boss Rematch):** the Level sync row keeps the v1.8.72 behaviour: your choice is written before a Boss Match loads, because the game does not re-apply level sync to a fight that is already loaded.

Everything from v1.8.74 and earlier is included.

For a fresh installation use Nioh3-Setup.exe, Nioh3-Setup-Linux.pyz, or the full-install ZIP (includes the loader). The combined ZIP is an update payload; existing installs update through Nioh3Updater or the in-game Update page.
