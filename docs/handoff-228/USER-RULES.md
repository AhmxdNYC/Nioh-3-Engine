# User rules: check EVERY commit against these before it is integrated

1. Mod Forge decides which mods load. The in-game Mods page is the only on/off switch for a mod; it is synced with Forge and works live.
2. Each mod's settings live in its OWN tab. No mod hosts another mod's settings page, and there are no combined sections (no "Meters" section).
3. A mod must not depend on an unrelated mod. Style, DPS and Frame Meter work with Training and Boss Rematch off. Requires= is only for a true need.
4. Combos are only gameplay or visual bonuses between mods (e.g. Style Meter + Boss Rush gives a final score on the clear card). A settings page is never a combo.
5. Any build: every feature finds its code by byte pattern on any game version. No build gates.
6. Fixes are vendor-neutral (NVIDIA, AMD and Intel).
7. No guessing: cite log lines and file:line.
8. Architecture: small modules, pure logic in *_calc.h with tests, reuse instead of duplicating.
9. Never put player data in the public repo, not even redacted.
10. Third-party mod issues are not ours. Outfit mods are the exception.
11. 2.0.28 is the ONE release and includes the whole tools refactor (no 2.0.29). Do not publish until the user says so. In-game testing happens once at the end, after all code lands. D: has space again (~300 GB free), so big builds and worktrees may use D:.
12. Changing one mod must never require rebuilding or re-shipping another mod (e.g. a Boss Rush change rebuilds only Boss Rematch, never Training). Shared capabilities are TOOLS behind stable, versioned interfaces that any mod uses, not features owned by one mod.
13. Layers: tools (hidden; any mod uses them), then mods, then mod packs. Turning a mod off never affects another mod, even inside the same pack. Turning a pack off never affects another pack or mod outside it. The ONLY cross-mod effect allowed is a combo bonus appearing or disappearing; nothing ever breaks.
