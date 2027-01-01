## v3.0.2 — Combat Flow: cancels are off until you turn them on

A small update for one mod. Your updater or Mod Forge installs it; you don't need Setup again. Mod Forge itself stays v3.0.0.

### Changed
- **Combat Flow: Dodge Cancel and Mist Cancel are now off until you turn them on.** This update turns them off once, also if you already had the mod. If you want them, turn them on again in the game with F10 > Combat Flow, or in Mod Forge on the Combat Flow page. After that they stay on.

### Fixed
- **Mist Cancel** (Ninja) now breaks off an attack on the ground right away, and only into Mist. Before, it also let other attacks, items, jumps and weapon swaps through.
  - You need some Ki left. An early Mist doesn't win back the attack's Ki.
  - A few moves, such as charge-ups, still wait for the game's own timing.
- **Block Cancel** now breaks off an attack into a guard or deflect, in both styles. Before, it started Mist (Ninja) or a Ki Pulse (Samurai).

### Notes
- If the old `cancel.asi` is installed, Combat Flow's cancels stay off until you remove it.
