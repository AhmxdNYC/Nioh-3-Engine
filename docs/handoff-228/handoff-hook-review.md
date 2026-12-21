# Hook review handoff (partial, stopped by user order) - release/2.0.28-stack vs v2.0.27

## Confirmed
1. CamKi POSTFX never installs when EngineFix RCO is active (default). HIGH
   - mod/camki/cam_post_calc.h:26-29: kPat requires `FF 90 B8 04 00 00` at site+0x14.
   - EngineFix RCO1 (mod/Nioh3EngineFix/src/patches_gen.h:408/788; dllmain.cpp:3546) rewrites exactly those 6 bytes to E8 rel32+90
     whenever samelook::RcoIni() || extraperf::Wanted(); [ExtraPerf] Enabled defaults to 1 (mod/perf/extraperf.cpp:303).
   - EngineFix patches at startup; CamKi scans later (CamPostTick) -> FindUnique misses -> "pattern not found", Camera effects off unavailable.
   - cam_post.cpp:5-7 header says the ranges are separate, but the FIND pattern covers EngineFix's range. Regression: XPOST moved out of EngineFix in 2.0.28.
   - Fix: wildcard kPat[20..25] (or accept E8 ?? ?? ?? ?? 90).

## Plausible (lower)
2. Combat decide-frame install race: mod/tools/combat/combat_decide.h:308-345 EaInstallEx checks g_ea_state non-atomically.
   Callers on different threads: CbReadyThread (combat.c:140), CbDecideInstall from Enemy AI (combat_rush.h:150), CbEaArm from the tick (combat_rush.h:140).
   Two concurrent calls both pass the stock memcmp, both claim (same owner "Combat" -> ok), both memcpy 7/8-byte patches (EaPatchOne, non-atomic) -> torn rel32 possible. Use InterlockedCompareExchange on g_ea_state like CbSpdInstall.
3. Combat 134E68 entry hook (combat_speed.h, E9 over 7 bytes) breaks later 134E68 pattern lookups: common/rvas_gen.h:39 and soulcores sc_rvas_gen.h:38 patterns start at the function head;
   SoulCores FastThrow (forms_air.inc:326-328) also memcmps 19 stock bytes. If Combat hooks first (e.g. Boss Rush speed, combat_rush.h:555), FastThrow turns off. Was checking FastThrowInstall timing (forms_api.inc:480) when stopped. Same issue existed with Training's v2.0.27 HOOK_SET, so partly pre-existing.

## Checked, no bug
- 329890 / 329E9D / 1D220C1 / 1CD7CD / decide sites / 134E68: only Combat patches them now; Training/practice/meters copies are gone. Byte-checked + claimed.
- 3B3A28 / 3A0534: only Trips (HOOK_IF, byte-checked); Training no longer installs. Tick slots go through DrHost.TickRegister (fine).
- 56529C: Core claims + chains; Training/Trips/Bosses/Jumpscare use HcChainCall (chain-correct).
- 2239600: Training HookChainIf, BossRematch chain-correct.
- 135B78: Bosses tool claims + HookChainIf; Training uses fw_add, and only falls back to HOOK_IF (movabs form, which HcForeignJump recognizes) when there is no tool -> chains either way.
- Frames tool 2B4A3C+9 / 2362ED7: byte-checked + claimed; framemeter has no copy.
- EnemyAI boss_ai_cd.h, BossInsert probes, SoulCores sc_hooks/AttackCancel/FormBlockPad: byte-checked, no overlapping owner found.
- 4CE90C: framemeter KIFX and SoulCores EffectCreate are both chain-correct.
- No module unhooks (never-unhook design).
- Note: mod/Nioh3Training/src/training.c IS compiled (93-line shim including mod/training/*). Only the other files in src/ are dead.
