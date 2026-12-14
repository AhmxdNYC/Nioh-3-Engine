# DLC2 readiness: how each mod finds the game, and what a new Nioh3.exe does to it (TASK #194914)

2026-12-14, cx-pc/0. Offline only (no game). Source = public main 4ef02130 (v1.9.14). Branch cxpc0/dlc2check-194914.

## How a new exe is handled (all four mods)
- `mod/shared/known_build.h` classifies the exe (PE stamp 6AA7C106 + SizeOfImage, or the Steamless twin by .text hash).
  DLC2 will almost surely change the stamp -> **unknown build** -> every address goes through the pattern path below.
  (If DLC2 ships data only and keeps the exe, nothing changes.)
- `Grva(rva)` (gamerva.h/.cpp in each mod; Training's is C): rvas.json entry -> unique byte pattern in the executable sections
  -> address on this build; **0** when the pattern is missing, matches twice, the entry is kind `none`, or the RVA is not in
  rvas.json. A 0 must be handled by the caller (base + 0 = PE header).
- EngineFix `patches.json` sites: unique pattern + the original bytes must be at the site, else the group is skipped with a
  Report line (`SiteOff` / `PSkip_NoteGroup`). `deps` (original code a cave reproduces) are compared at the **v2.02 RVA only**:
  a moved dep keeps its group off (safe; feature lost until re-derived).
- BossRematch `Site()` (sites.json): unique pattern, script natives by NAME through the game's native table + head bytes;
  a group installs only when EVERY site of the group resolved (`GroupOk`).
- Raw base + RVA uses outside the tables: 50 (EF loadstats/ossprobe/uimirror, CamKi LockGate); all sit behind a known-build
  return or a byte compare (audited), so they turn off on a new exe.
- Struct offsets / vtable slot indices are not pattern-checkable; only an in-game run on the new exe covers them.

## Tool: tools/dlc2check/dlc2check.py
`py -I tools/dlc2check/dlc2check.py --dump NEW.dump.exe --exe NEW/Nioh3.exe --asi <dir with the 4 .asi>`
does offline what the mods do at startup on an unknown build and prints FOUND / MOVED / MISSING / AMBIG / BYTES / NOPAT / FIXED
per entry (1507 entries). `--simulate-patch` is its self-test (16-byte .text shift: every entry after the cut must be MOVED).
Baseline D:/nioh3-re/exe-baseline-pre-dlc2-e22c4a63 (exe e22c4a63, dump f6e5640e matches it: stamp, 8 sections, .pdata + .rsrc
bytes equal): see the RESULT for numbers.

## Findings (audit by three reviewers, each item confirmed in code by the fixer before changing it)
Counts and per-item fixes are in the commit message and the RESULT. Classes:
- HIGH (could write / hook / call a wrong address on a new exe): two lookups of related addresses that were never compared
  (a verified site plus a separately pattern-found resume / branch target), and Grva results used with no 0 check on
  threads without SEH. Fix rule: derive the dependent address from the verified one, or check 0 -> skip + one Report line.
- BossRematch SC group: 5 soul-core probe patterns matched 2+ times even on v2.02 (twin functions; the generator counted
  non-overlapping matches, the runtime counts overlapping ones). On ANY new exe `GroupOk("SC")` would fail and FormKey /
  soul-core forms turn off. Patterns lengthened; derive_sites.py count() now counts overlapping matches like the runtime.
  ScProbe_AsyncLoad sits in a chain of identical thunks: its unique pattern spans 3 thunks (118 bytes), so it is fragile.
- Not changed, for the lead: EF experimental groups install on unknown builds when their site bytes match (dllmain says
  "known not required"; patches.json _comment_exp says "known build only"). Caves rely on offsets outside the site bytes.
  Decide: gate them on `known` or give each such group deps resolved through Grva.
- Lost-on-new-exe (safe, no crash): EF deps groups, EF padguard (kind none), Training GaugeForceHide row clear (kind none),
  42 BossRematch call retargets at fixed v2.02 RVAs (E8 + exact callee check; always off on a new exe; not in rvas.json),
  CamKi LockOnStrength gate 0x2AC086 (not in rvas.json).

## DLC2 day plan
1. Dump the new exe while it runs (same dumper as re/Nioh3.dump.exe), run dlc2check with --exe and --asi.
2. MOVED = followed automatically. MISSING / AMBIG / BYTES = rerun gen_rvas.py / derive_sites.py / derive_patterns on the new
   dump for those entries, rebuild, rerun dlc2check until PASS (--allow-moved if the tables were not regenerated).
3. Boot + one fight on the new exe with the Report box open: every "skipped, pattern not found" line is a feature off.
