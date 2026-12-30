# Investigation: "Boss Match boss feels like it has multiplied HP" (2026-12-20, 2.0.28)

**Status: not a mod bug on current evidence. A vanilla A/B test is still pending to confirm it.**

## Report
On 2.0.28, in a Boss Rematch "Fight now" against Minamoto no Yoritomo (R7B35), the boss felt like it had far more HP than usual, or like the player was doing much less damage. The player remembers killing him much faster in Boss Matches before.

## Findings
| Check | Result |
|---|---|
| Boss max HP in Boss Match (mission replay), 2.0.28 | 51712, constant from spawn to kill |
| Same fight on older builds (2.0.27, 12-18/19) | 51712 |
| Same fight in November, old game build v2.02 | 51712 |
| Yoritomo summoned by Training on the DLC2 game | 45692 (about 13% less than the mission version) |
| Player hits on him, DLC2 game (Dec to today, any mod version, summon or replay) | about 210-230 per hit, max about 1236 |
| Player hits on him, old game v2.02 (Nov) | max about 3600-4400 |
| Real fight with AI on, Nov 4 06:32 (v2.02) | about 107 HP/s |
| Real fight with AI on, today (2.0.28) | about 180 HP/s, killed in 288 s |
| Summon fight with AI on, Nov 4 13:21 (v2.02) | killed in about 84 s |

## Ruled out (code + logs, file:line in the commits referenced below)
- **Combat tool** (`mod/tools/combat`):
  - Boss Rush modifiers (HP or damage scale) only apply while a Boss Rush run holds a lease (`combat_rush.h:519`, `:540`). None was active.
  - `combat_hits.h:69-71` logs every hit whose damage it changes; none were logged.
- **Damage-path hooks pass values through unchanged.** Each was checked against the DLC2 dump disassembly:
  - 329890 HP damage: `(rcx, edx int dmg, r8b, r9b)`; the float is converted to int before the call.
  - 329E9D Ki damage: float in xmm1, preserved.
  - 1D220C1 / 1CD7CD are the Ki bar only. 134E68 was not installed.
  - EngineFix has no patch on the damage code.
- **Training Ki-break fixes:**
  - They only run with `KiBreakNoFinisher = 1`; it was 0 here.
  - They were also live in November, when hits were large.
  - The breaks seen today are native.
- **Settings:**
  - `DamageDealtPct` was 100 in every period.
  - The 2.0.28 ini migrations moved only Style Meter / Frame Meter keys.
  - Soul Cores damage keys kept.
- **Spawn method:**
  - Fight now has used the native mission replay since 12-13 (v1.9.10, `training_native_entry.h:78`).
  - Training-summoned and replayed bosses took the same per-hit damage on the DLC2 game.
- **November "fast kills":**
  - Some were Training Idle-stance / Drill sessions with the boss AI off.
  - The real AI-on summon kill (13:21) ran on the old game build v2.02.

## Conclusion
Per-hit damage on bosses dropped about 3-4x between game v2.02 (November) and the DLC2 game (3.00.x, `TimeDateStamp 0x6B223E95`). It has stayed the same across every mod version and spawn path since. Most likely a game-side change in the 3.00 update (damage formula, boss defence, or something the player's build depends on), not caused by our mods.

## Open
- [ ] **Vanilla A/B:** loader disabled (rename `dinput8.dll`), fight the same boss through the game's own Battle Scroll, then compare time to kill or hits per bar segment with a 2.0.28 Boss Match.
- [ ] Check the official 3.00.01 patch notes' combat / balance section for the player's weapon and set bonus.
- [ ] Optional: a Boss Rematch spawn choice, "Real mission (default) / Quick summon", since the summon has about 13% less HP.

## Related fixes from the same session
- `8c80b0168` (private) / `ae2f6ab7` (public `arch-2.0.28`): `-mcx16` for every Zig x86_64 module. Without it, `HcSwap`'s 16-byte compare-exchange fell back to compiler_rt and crashed (Bosses tool, Soul Cores) at startup.
