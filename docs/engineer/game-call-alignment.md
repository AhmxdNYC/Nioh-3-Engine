# Buffers of ours that the game reads or writes: alignment

Checked on 2026-12-23 against game 3.00.02, source try/115 (1dc533ed1). Read only, no game run. Addresses only, no game code.

**Why.** Many game functions copy a struct with `movaps`. That instruction crashes when the pointer is not a multiple of 16. The compiler gives
our structs 4 or 8, unless we ask for more. Combo Trials crashed this way: `ct_show.h:82` gave 4F0ECC a pointer on 8.

**The rule.** A struct, array or buffer that goes to a game function is declared with `alignas(16)` / `__attribute__((aligned(16)))`, also when
today's game function does not need it. For a member, align the type or the member, not only the variable around it.

**In tests.** A stand-in that copies with `memcpy` takes any address, so it hides this fault. The first line of a stand-in for a function with an
aligned access is `GAME_ALIGNED(pointer, 16)` from `mod/shared/tests/game_aligned.h`. It ends the test with exit code 3.

| Stand-in | Game function (2.02) | Pointer |
|---|---|---|
| tools/trips/tests/trips_keepgear_test.c FakeRequest | 24BACD8 (2239600) MissionRequestById | arg4 |
| tools/trips/tests/trips_scroll_test.c FakeEmaki | 24BA984 (10DBED0) | arg4 |
| tools/trips/tests/trips_scroll_test.c FakeReturn | 24BADC0 (22396D8) | arg1 |
| tools/trips/tests/trips_scroll_test.c FakePos | 7371EC (1C27010) | arg2 |
| tools/trips/tests/trips_leave_test.c FakeWarp | 24BB110 (22399B8) | arg5 |
| combatcolors/tests/ap_fx_walk_test.c RbSpawnT | 660E00 (4CE90C) EffectCreate | arg5 |
| bossrush/tests/test_native_attempt.py NativeRights | 1C87640 (1CA52C4) RightsRequest | arg2 |
| combotrials/tests/ct_mod_test.cpp t_push | 4F0ECC | arg2, still to do: goes in with the fix of ct_show.h |

No test has a stand-in for these, so nothing checks their pointer: 1E23520 CreateDynamic, 6F6FB0, 4A7EF8, D325C (camera ray), 24BAAC0.
Every buffer they get is declared on 16 today.

**Result.** 104 places: 1 misaligned (ct_show.h:82), 102 safe, 1 open (training/boss_ai/boss_tree.h:37).

**What "safe" means.** With a guaranteed 16: safe whatever the function does with 16-byte accesses. With less: no aligned access was found in the
code that could be followed. Calls through pointers inside the game were not followed, so look at those rows again after a game update.
Large parts of the source were searched for the known call forms, not read line by line.

**Later (after the release).** A suite that does this on the game image: a list of our hand-overs with function pattern, argument and guaranteed
alignment. It fails when the function uses an aligned access on a weaker pointer, and skips where there is no image. The analysis tool exists on
PC2 (`alignarg.py`), it is not in the repo yet.

## The tables

Verdicts: MISALIGNED, OPEN (could not be followed), SAFE. `alignarg.py` follows a pointer argument through registers, stack slots and direct
calls and lists each aligned access; `dz.py` is a disassembler.

### A. Tools, common, input, Combo Trials, Training

Folders: mod/tools, mod/common, mod/input, mod/combotrials, mod/training, mod/Nioh3Training, mod/practice (tests/ skipped).
Addresses are 3.00.02 (2.02 in brackets, "-" = found by pattern). Offsets are hex. "aligned(16)" = the declaration guarantees 16.
"none found" = alignarg.py followed the argument and reported no aligned access to it.
Method check: `alignarg.py 4F0ECC` finds the known fault (first row), confirmed with dz.py.

| file:line | what is handed over, type, guaranteed alignment | game function 3.00.02 (2.02) | aligned accesses (address, offset) | verdict | note |
|---|---|---|---|---|---|
| combotrials/ct_show.h:82 | `&g_csh.st`, CtGameIn (0x58 bytes), member of a static struct: 8 | 4F0ECC (-) arg2, input history push | movaps [r8]: 4F0EE2 +0, 4F0EEA +10, 4F0EFB +20, 4F0F05 +30, 4F0F16 +40 | MISALIGNED | the known fault; all five read in dz.py. The +50 read is movsd |
| combotrials/ct_show.h:88 | `s = &g_csh.st`, 8 | 814CC8 (-) arg2, input object vtable slot 7 | none: 814D9C copies qwords only (814DB1, 814DBA) | SAFE | read by hand |
| combotrials/ct_show.h:96 | `&g_csh.st` written into the input object (+FB8), 8 | read by 321D9C (-), slot 48 | none: dwords +40..+4C (321E7C..321E87) | SAFE | pointer is set back to 0 right after the call. Slots 17 and 18, called inside, read only +9A0 / +9A2 (3963F0, 396400). No function that reads +FB8 is in slots 0-79 except 321D9C |
| combotrials/ct_show.h:151 | `&g_csh.vt[1]`, copied method table, uint64_t[]: 8 | vtable of the input object | qword reads by virtual calls | SAFE | |
| combotrials/ct_ghost.h:66-68 | `v` float[4], aligned(16), out | model instance vtable +88, +90, +98 | not needed | SAFE | guaranteed 16 |
| combotrials/ct_ghost.h:73-75 | `p`, `q`, `s` float[4], aligned(16) | model instance vtable +70, +78, +80 | not needed | SAFE | guaranteed 16 |
| combotrials/ct_ghost.h:106 | `none` uint64_t[3], stack: 8 | AC432C (-) arg6, then 3935B8 and 58E78 | none found | SAFE | 58E78 read by hand: qwords |
| common/player_put.h:32 | `p` float[4], aligned(16) | 7371EC (1C27010) arg2 | movaps 6F7063, 6F709D, 6F6F32, 6F7834 +0 | SAFE | guaranteed 16 |
| common/boss_gauge.h:75, 92 | `tmp` uint8_t[256], stack: 1 (16 by luck) | 358A18 (300F44) arg2, out object | none: qword writes +0..+30 | SAFE | |
| common/boss_gauge.h:76, 92 | the same `tmp` | 356D2C (5D1D8C) arg1 | none: qword reads | SAFE | read by hand |
| common/boss_spawn.h:104 | `const float* p` from three callers, all aligned(16): training_spawn.h:354, trips_place.h:84 (through ArenaSpawn), bosses_game.h:202 | 1E23520 (1C0C5E0) arg2, CreateDynamic | movaps 1E235E9 +0 | SAFE | the function needs 16; a new caller with a plain float[4] would be a fault |
| common/trip_save.h:55 | `&e0` uint32_t: 4 (only if the game passes no error pointer) | 5696E0 (target of the call at 5B6F37) arg5 | none found | SAFE | scalar; goes on to Windows calls through the import table |
| tools/trips/trips_guard.h:37 | `ctx` uint8_t[0x400], aligned(16) | script binding constructor 2262DDC and those of the other bindings | not needed | SAFE | guaranteed 16 |
| tools/trips/trips_guard.h:39 | `ctx + 0x110`: 16 | binding end function | not needed | SAFE | |
| tools/trips/trips_native.h:27 | `p` uint32_t[8], aligned(16) | 24BACD8 (2239600) arg4 | movaps 24BAD35 +0 | SAFE | guaranteed 16 |
| tools/trips/trips_return.h:87 | `prm` uint8_t[32], aligned(16) | 1E0C518 (1BF7D68) arg1 | none found | SAFE | |
| tools/trips/trips_return.h:92 | the same `prm` | 24BB110 (22399B8) arg5 | movaps 24BB168 +0 | SAFE | guaranteed 16 |
| tools/trips/trips_scroll_game.h:128 | `key` uint8_t[16] and `p` uint32_t[8], both aligned(16) | 24BA984 (10DBED0) arg2, arg4 | movaps 24BAA37 arg4 +0 | SAFE | guaranteed 16 |
| tools/trips/trips_scroll_game.h:249 | `p` uint32_t[8], aligned(16) | 24BADC0 (22396D8) arg1 | movaps 24BAE3F +0 | SAFE | guaranteed 16 |
| tools/trips/trips_xworld.h:43 | `&a`, `&b` uint32_t: 4 | 1F9F34 (2BE284) arg1, arg2 | none: dword writes | SAFE | read by hand |
| tools/trips/trips_xworld.h:228, 331 | `prm` uint8_t[32], aligned(16) | 1E0C518 (1BF7D68) arg1 | none found | SAFE | |
| tools/trips/trips_xworld.h:238, 337 | the same `prm` | 24BB110 (22399B8) arg5 | movaps 24BB168 +0 | SAFE | guaranteed 16 |
| tools/combat/combat_rush.h:258 | `pos` float[4], aligned(16) at the only caller (:309) | 72CB08 (-) arg3, MissionLevel | none found (depth 8) | SAFE | guaranteed 16 |
| tools/combat/combat_rush.h:272-274 | `buf` uint8_t[0x90], aligned(16) | 6F8930, 258568 (arg2), 6F887C (-) | none found | SAFE | guaranteed 16 |
| tools/bosses/bosses_game.h:93 | `g_bar.buf` uint64_t[64], member of a static struct: 8; returned to the game by the FindWrapper hook | callers of 637C4 (135B78) | none in all 512 direct callers (callees to depth 9; callers that return it on, two levels up) | SAFE | returned only for our own bar id, so only the boss gauge code gets it |
| tools/testkit/tour.cpp:304 | `req` uint8_t[0x80], alignas(16) (:590, :634) | 8C5AC8 (3B2528) arg1 | none found | SAFE | |
| tools/testkit/tour.cpp:312 | the same `req` | 24BA930 (22395AC) arg1 | none found | SAFE | |
| tools/testkit/tour.cpp:323 | `params` uint32_t[6], alignas(16) static | 24BACD8 (2239600) arg4 | movaps 24BAD35 +0 | SAFE | guaranteed 16 |
| training/aggro.h:92 | `m` float[16], aligned(16) | 5EDAA8 (5ECE50) arg1 | none found | SAFE | |
| training/aggro.h:275 | `p` float[4], aligned(16) | 6F6FB0 (669AB8) arg2 | movaps 6F7063, 6F709D, 6F6F32, 6F7834, 6F7851 +0 | SAFE | guaranteed 16 |
| training/aggro.h:276 | `m` float[16], aligned(16) | 5EDAA8 (5ECE50) arg1 | none found | SAFE | |
| training/training_arena.h:12 | `out` uint64_t[2]: 8; `&id`, `&m` uint32_t: 4 | AB0D98 (60C924) arg1-3 | none: qword / dword | SAFE | read by hand |
| training/training_arena.h:14 | `tmp` uint64_t[2]: 8 | 495C54 (60BE48) arg2 | none found | SAFE | the pair is moved as two qwords |
| training/training_arena.h:227 | `out` uint64_t[2]: 8; `&flag` uint8_t: 1 | 260995C (2386460) arg1, arg2 | none: qword writes | SAFE | read by hand |
| training/training_arena.h:229 | `tmp` uint64_t[2]: 8 | B53B0 (66BBF4) arg2 | none: 8D36EC copies two qwords | SAFE | read by hand |
| training/training_boss_mode.h:53 | `out` uint64_t[2]: 8; `&v` uint32_t: 4 | 1E02564 (E33410) arg1, arg2 | none: qword writes | SAFE | read by hand |
| training/training_boss_mode.h:55 | `tmp` uint64_t[2]: 8 | B53B0 (66BBF4) arg2 | none | SAFE | as above |
| training/training_loot.h:102 | `raw` LootIter (4 qwords), stack: 8 | list head 4E94C4 or 72C4F4 (-) arg1 | none found: qword writes | SAFE | chosen at run time; both checked |
| training/training_loot.h:103 | `it` LootIter: 8 | bind 898EE8 (-) arg1 | none found | SAFE | the pattern hits five functions with the same bytes |
| training/training_loot.h:106 | `it` LootIter: 8 | next 551AC8 (-) arg1 | none found | SAFE | the pattern hits three functions with the same bytes |
| tools/trips/trips_gate_box.h:128, 136 | `rd` uint8_t[0x140], aligned(16) | 63244 (1399B0) arg1 | none found | SAFE | |
| tools/trips/trips_gate_box.h:138 | `rd`, aligned(16); `&i0` uint32_t: 4 | 63290 (139904) arg1, arg2 | none: dwords | SAFE | read by hand |
| tools/trips/trips_gate.h:159, 167 | `pos` float[4], `mat` float[16], aligned(16) | 4A7EF8 (7D39E8) arg4, arg5 | movaps 4A7FEA arg4 +0; 4A7FF4, 4A7FF7, 4A8000, 4A8009 arg5 +0..+30 | SAFE | guaranteed 16 |
| tools/trips/trips_gate.h:179 | `fake` static uint8_t[0x100]: 1 | 4A7EF8 (7D39E8) arg1 | none: scalar reads +8..+64 | SAFE | read by hand; values are copied out, the pointer is not kept |
| training/training_spawn.h:172 | `g_fwbuf` static uint64_t[64]: 8, returned to the game | callers of 637C4 (135B78) | none, as for g_bar.buf | SAFE | |
| training/training_spawn.h:255 | `g_b2.buf` uint64_t[64], struct member: 8, returned to the game | callers of 637C4 (135B78) | none, as for g_bar.buf | SAFE | dormant (g_cfg_bi_two is always 0) |
| training/training_commands.h:67 | `p` float[4], aligned(16) | 1E23520 (1C0C5E0) arg2 | movaps 1E235E9 +0 | SAFE | debug command; guaranteed 16 |
| training/training_commands.h:277 | `prm` uint8_t[32], aligned(16) | 1E0C518 (1BF7D68) arg1 | none found | SAFE | debug command |
| training/training_commands.h:283 | the same `prm` | 24BB110 (22399B8) arg5 | movaps 24BB168 +0 | SAFE | debug command; guaranteed 16 |
| training/training_commands.h:309 | `p` uint32_t[8], aligned(16) | 24BACD8 (2239600) arg4 | movaps 24BAD35 +0 | SAFE | debug command; guaranteed 16 |
| training/boss_ai/boss_tree.h:182 | `p` BtPre, stack: 8, stream object with our own vtable | 5CF6E0 (257F68) arg2, tree parser | none: vtable qword reads, then our own functions | SAFE | |
| training/boss_ai/boss_tree.h:193 | `m` BtMem, stack: 8, the same | 5CF6E0 (257F68) arg2 | none | SAFE | |
| training/boss_ai/boss_tree.h:37 (from :176) | `head` uint8_t[16], stack: 1 | game stream, vtable slot 4 (read), 16 bytes | memory stream 5D005C (2588E4): memcpy C41680, no alignment needed | SAFE | the parser itself gives this read a buffer at 8 mod 16 (rbp-38, 5CF730) |
| training/boss_ai/boss_tree.h:37 (from :97) | `b->p + b->n`, inside a malloc block: 1 | game stream, vtable slot 4 (read), up to 4 MB | memory stream 5D005C: memcpy | OPEN | the parser is also called with the resource loader's stream ([obj+88], call at 156290); its class and read function were not identified. Only runs for a tree listed under [BossTree] Edit |

#### Folders fully read / not finished

- combotrials, common, input, practice, training, Nioh3Training (src, plug): every place found by reading and by the searches below was followed. input, practice and Nioh3Training hand over no own buffer.
- Not every file was read line by line. Large files and most of tools/ (menu, menuui, present, pso, probe, ktgl, gamestate, reports, frames, hits code) were covered by search only: GrFn / Grva calls, casts to function pointers, calls to hook originals, `(uint64_t)&...` and pointer writes. A call hidden in a macro or a typedef the search does not know could be missed.
- No .asm files in these folders.
- Open: the resource loader's stream (last table row).
- Limits of the walk: indirect calls inside the game are not followed. Rows whose buffer has guaranteed 16 do not depend on that; only a 32-byte aligned access would matter, and none was reported.
- training_commands.h:318 ("call" debug command) passes numbers typed by the user to any address: not judged.

### B. Engine Fix, performance, shared, engine

Folders: mod/perf, mod/Nioh3EngineFix, mod/shared, mod/framepacing, mod/fps120, mod/streaming, mod/loading, mod/crash_guards, mod/diagnostics, mod/overlay, mod/n3engine.
Counts: MISALIGNED 0, LUCK 0, OPEN 0, SAFE 20. Addresses are 3.00.02 RVAs, (2.02) in brackets. Offsets are into our buffer.

Tool check: `alignarg.py 4F0ECC` reports the known fault (4F0EE2, 4F0EEA, 4F0EFB, 4F0F05, 4F0F16, arg2).

| file:line | handed over, type, guaranteed alignment | game function 3.00.02 (2.02) | aligned accesses found | verdict | note |
|---|---|---|---|---|---|
| mod/perf/dxb_batches.cpp:291-292 | `CopyDesc desc{}` stack, 28h bytes, align 8 (rdx, out) | virtual `[vtbl+58h]` of the copy item: 8629C -> 86374, item vtable 3C053C0 (hooked function 8618C = 7F6574) | none: qword stores +0 (863AD), +8 (863B4), dword +10 (863BF), qword +18 (863D5), +20 (863E7) | SAFE | Writes exactly 28h bytes. The virtual call was resolved by scan, not by a run: of the 5632 vtables that have a +58h and a +90h entry, 3C053C0 is the only one found whose +58h writes this layout; its +90h (86684) also takes the arguments 86618 passes to the same list's items. Two other functions of the same shape do use `movaps [rdx]` (6098B0, 609350) and write 30h bytes, but they cannot be this item: table 3BFB250 ends at +60h (no +90h), and 609350 sits at +A0h of table 3BFB2B0, not at +58h. |
| mod/perf/dxb_batches.cpp:43-44 | `uint32_t rect[4]` stack, align 4 (r8, out) | 1133BC (via 111A90+5Fh = 4591DC) | none: `movdqu [r8]` 1133DC, dword stores in 835760 | SAFE | |
| mod/perf/poolopt.cpp:486-495 | `PoolParams copy` stack, 58h, align 8 (rdx) | 3580420 (32474BC) -> 35896A8, 35889F4, 3588CDC, 3589B5C, 3589364, 3589938 | none: dword/qword/byte reads | SAFE | 3589364 (name formatting) by alignarg only, rest also read by hand |
| mod/perf/poolopt.cpp:528,560 | `PoolParams copy` stack, 58h, align 8 (rdx) | 3580528 (32475C4), same chain | none | SAFE | |
| mod/perf/poolopt.cpp:605,663 | `PoolParams copy` stack, 58h, align 8 (r8) | 3589938 (3250F88) | none: reads +4,+8,+20,+24,+28,+30,+38 | SAFE | |
| mod/perf/poolopt.cpp:655,679 | `g_ccd0Ids` ULONG[256] global, align 4, pointer written into the copied structs | 3589A8B and 323EF78 | none | SAFE | Both only pass it to a Windows import (thread CPU sets) |
| mod/perf/poolopt.cpp:671-675, 677-682 | `SynDispCfg copy` stack, 38h, align 8 (r9) | 323EEA0 (2EECF9C) | none: reads +0,+4,+8,+10,+14,+18,+20,+28 | SAFE | |
| mod/perf/poolopt.cpp:718-722 | `CacheThreadDesc copy` stack, 18h, align 8 (rdx) | 3241E80 (2EF00F8) | none: reads +0,+8,+C,+10 | SAFE | |
| mod/Nioh3EngineFix/src/caves.asm:1266 | `lat_cap` DQ global (:1183), align 16 (+10h of a 64-aligned segment) (rdx) | 4C497C (86C040) -> 4C4B88 | none | SAFE | 8-byte timeout |
| mod/framepacing/frameoverlap.cpp:630-631 | `uint64_t item[2]` stack, align 8 (rdx) | E83B4 (25426C) | none: `movups xmm0,[rdx]` E83BE | SAFE | |
| mod/framepacing/frameoverlap.cpp:664-665 | `uint64_t item2[2]` stack, align 8 (rdx) | E83B4 (25426C) | none: same | SAFE | |
| mod/framepacing/frameoverlap.cpp:643-656 | `&g_rec[N&3]` (FrameRec global, align 8) written into the command stream, token 8Fh | token dispatcher | none | SAFE | Handed back to our own TailFn as an opaque pointer. Token handler taken from the source comments and its use, not disassembled separately |
| mod/fps120/charhelp.cpp:41-45 | `uint8_t flag` stack, align 1 (r8) | 9B540 (403A0) -> 9B990 | none | SAFE | |
| mod/perf/uimirror.cpp:81,91 | `g_scratch` VirtualAlloc, page aligned, returned through `*pp` | caller at 47044F (1CD74A) writes it, map call 9303C | not needed | SAFE | |
| mod/perf/cbvstage.cpp:297-298 | `g_sys` (mapped 64 KB aligned buffer) in SynCtx+B28 ring | constant-buffer ring writers | not needed | SAFE | ring[3] is a GPU address, not memory the CPU reads |
| mod/perf/fwarp.cpp:300 | `&g_warpCtxMagic` uint32 global, align 4, in the FFX desc +20h | 3A90FA4/3A90FAC (377E14C) | none | SAFE | Only passed back to our WarpFgPresent |
| mod/crash_guards/padguard_cave.h:160,181 | scratch value 40h bytes at page+900h / page+B00h, align 256, returned in rax | callers of at(): 215C44 (431690), 2164B0 (431E6C) | not needed (at least 16) | SAFE | |
| mod/Nioh3EngineFix/src/ef_patch.cpp:138-140 (NearData) | ticks120, ticks60, r1Timeout; near page, align 4 | patched rip-relative operands | none: dword reads | SAFE | |
| mod/streaming/openfiles.cpp (g_s, page+1000h) | `Shared`, page aligned | none directly: read by our replacement of the check at 5CAAF8 (2E0858) | not needed | SAFE | Listed because game code runs through it |
| several (gimerge, gpuopt, mirrorhooks, psojournal*, replayprof, iatshim, fcap, padlat, frameoverlap, fhlinger, tilestats, gpu_uploadheap, memstats) | our function pointers in the game's / D3D's own table slots | indirect calls | 8-byte load | SAFE | No buffer of ours; one row for all |

#### Stack alignment at calls from our caves and generated code into game functions
All calls checked by hand: rsp is 16-aligned at each one. No fault found.
- .asm: extraperf (caveGiScale, caveMeshLod, caveRenderDims, caveSmallObj, cavePropDist), pmode (caveRs), samelook (caveVsmaBind, caveRco), streamspin_caves (caveMlm, caveTsqReq, caveTsqSync, caveUtm, caveTsmStep), caves.asm (all caves that call), devresetguard, coreguard null path, jt, ossprobe, replayprof, gpuopt_thunks.
- Generated: hookpatch KeepR10R11Thunk, assetlog LookupThunk, bootnotice T2, aitimer120, groupthink120, ptstart, thrsched_fpw, proporder, dxb RtBatch stub, fnprobe_core SLOW thunk (8 pushes + 98h). The other thunks are plain jumps with rsp unchanged.

#### Coverage
Files that call, hook or patch game code were read. Also read last: assertguard, resinfoguard, resetlog, aichainguard, loadphases, openfiles, dg_sites (no buffer of ours handed over).
Not read line by line, only searched for calls through function pointers, pointer writes into game memory, table patches and generated code (no hit without a row above):
- diagnostics: gpuprof, perfsnap, memstats, bkstats, vfxstats, hitchlog, hitchwho, sp, jt.cpp, livectl, mpccheck, dxgidiag, dg_feed, dg_sink, padlat, and the *_calc / *_core headers
- framepacing: thrsched, thrsched_rtp, thrsched_flp, pmode.cpp, framepacing.cpp
- perf: *_calc.h, fwarp_stats, gpuopt_status
- overlay and shared: drawing, ini, manifest and calc headers
- patches.json: only the entries that redirect data (NearData)
tests/ skipped.

### C. All other mods

Paths are under mod/. Addresses: 3.00.02 (2.02). "none" = alignarg.py printed no aligned access for that argument.
All buffers marked 16 are declared alignas(16) / _Alignas(16) / aligned(16), so they are SAFE by declaration whatever the callee does with a 16-byte access; no 32-byte aligned access was printed for any of them.

| file:line | what is handed over, guaranteed alignment | game function 3.00.02 (2.02) | aligned accesses found | verdict | note |
|---|---|---|---|---|---|
| bossrush/one/hooks.cpp:156 | arg1 `uint8_t ctx[0x400]`, 16 | script native's argument reader, per native, e.g. 631CC, 63244 (139938) | none on 631CC and 63244 | SAFE | reader is parsed at run time; the natives' own ctx is on their stack too |
| bossrush/one/hooks.cpp:159 | arg1 `ctx + 0x110`, 16 | script native's result writer, e.g. 12223E0 | none on 12223E0 | SAFE | 0x110 keeps the 16; aligned by declaration |
| bossrush/one/rm_calls.cpp:50 (from rm_level.cpp:26,28) | arg1 `uint8_t hdr[16]`, 16, passed as an integer; +8 holds a game pointer | MissionClearedGetSlot 6F0BC0 (702B64) | none | SAFE | |
| bossrush/one/rm_calls.cpp:61 | arg4 `uint32_t p[8]`, 16 | MissionRequestById 24BACD8 (2239600) | 24BAD35 movaps [r14], arg4+0 | SAFE | |
| bossrush/one/rm_calls.cpp:100 | arg1 `uint32_t p[8]`, 16 | MissionRequestReturn 24BADC0 (22396D8) | 24BAE3F movaps [rsi], arg1+0 | SAFE | |
| bossrush/one/rm_fight.cpp:492 | arg2 `uint8_t key[16]`, 16 | RightsRequest 1C87640 (1CA52C4) | 1C87644 movaps [rdx], arg2+0 | SAFE | |
| bossrush/one/rm_scroll.cpp:159 | arg1 `uint8_t desc[0x200]`, 16 | item record build 34694C (54CCD0) | none | SAFE | |
| bossrush/one/rm_scroll.cpp:163 | arg2 `out[0x200]`, arg3 `desc[0x200]`, both 16 | InventoryAddItem 582204 (54D324) | none | SAFE | |
| bossrush/one/rm_warp.cpp:46 | arg2 `float pos[4]`, 16 | CharacterSetPositionYaw 7371EC (1C27010) | 6F6F32, 6F7063, 6F709D, 6F7834, 6F7851, all arg2+0 | SAFE | |
| bossrush/one/rm_attempt.cpp:141 (common/trip_save.h:54) | arg5 `&e0`, uint32_t, 4; only when the game passed no err pointer | SaveFileWriteAtomic 5696E0 (5B7BB4) | none; 569720, 569775, 5697CE, 5697F0, 5698D3 are 4-byte writes | SAFE | the other arguments are the game's own |
| camki/camera.cpp:372 (buffers :382) | args 2-5 `float s, e, hit, nrm[4]`, 16 | world ray D325C (19BB08) | 589541 movaps [rax], arg2+0 | SAFE | arg5 not followed to the end by the tool |
| carnage/carnage_read.h:21 (buffers carnage_game.h:131,133) | arg1 `uint8_t blk[16]`, arg4 `uint32_t p[8]`, both 16 | CarnageRequest 24BAAC0 (found by pattern) | 24BAC42 movaps [rax], arg4+0 | SAFE | |
| combatcolors/cc_after_image.h:26-34 | returned to the game: `static uint8_t g_ai_row[126][0x3C]`, 1 (rows are 0x3C apart, so most rows are not on 16) | hook of the row lookup 160E5C; reader is the drawing 86CA18, after the call at 86CB07 | none; 86CB14..86CB72 read row +28..+38 with movss / mov, 4 bytes each | SAFE | needs 4 at most. The only other caller (160B9B) takes the kind from the object (+678) and reads its row with movss / mov, 4 bytes each (160BAC, 160CCE..160DCD) |
| combatcolors/cc_rainbow.h:104 | arg1 `uint8_t j[0x60]`, 16 | joint record init 30E464 (48E97C) | none | SAFE | |
| combatcolors/cc_rainbow.h:104 | arg2 `uint32_t handle[4]`, 4 | EffectCreate 660E00 (4CE90C) | none; 660EB1, 660F43, 661012, 661684, 66199B are 4-byte writes at +0 | SAFE | pointer also kept at [rbp-78], reloads at 661A50, 661AEA, 661BD9 |
| combatcolors/cc_rainbow.h:104 | arg4 `static float same[16]`, arg5 `j[0x60]`, both 16 | EffectCreate 660E00 (4CE90C) | 12836C..128392 movaps, arg5+0..+50 | SAFE | |
| jumpscare/jumpscare_game.h:85 | args 2-5 `float f, t, hit, nrm[4]`, 16 | world ray D325C (19BB08) | 589541, arg2+0 | SAFE | |
| jumpscare/jumpscare_game.h:189,191 | `float p[4]`, 16, to CreateBossTeam | CreateDynamic 1E23520 (1C0C5E0), called in common/boss_spawn.h | not run here | SAFE | aligned by declaration; the call itself belongs to the mod/common audit |
| soul_cores/soul_core_swap_game.h:136 | arg1 `uint8_t desc[0x200]`, 16 | 34694C (54CCD0) | none | SAFE | |
| soul_cores/soul_core_swap_game.h:137 | arg2 `outb[0x200]`, arg3 `desc[0x200]`, both 16 | 582204 (54D324) | none | SAFE | |
| soulcores/forms_air.inc:716 | args 2-5 `float from, to, hit, nrm[4]`, 16 | world ray D325C (19BB08) | 589541, arg2+0 | SAFE | |
| soulcores/forms_body.inc:639 (buffers :647) | args 3,4 `float mn[4], mx[4]`, 16 | model bounds 125180 (72730), through the vtable | none direct; both go on to the indirect call at 1251CC | SAFE | aligned by declaration |
| soulcores/forms_face.inc:910 | arg2 `float p[4]`, 16 | 6F6FB0 (669AB8) | 6F6F32, 6F7063, 6F709D, 6F7834, 6F7851, all arg2+0 | SAFE | |
| soulcores/forms_hits.inc:341 | arg1 `uint8_t P[0x60]`, 16 | 30E464 (48E97C) | none | SAFE | |
| soulcores/forms_hits.inc:343 | arg2 `out[0x20]`, arg4 `P[0x60]`, both 16 | 67E9C8 (2C6CE0) | none printed; it calls 660E00 | SAFE | aligned by declaration |
| soulcores/forms_hits.inc:821 | arg2 `int handle`, 4 | 99FBE8 (2A10B4) | none; 99FC4F is a 4-byte write | SAFE | the only use of the pointer |
| soulcores/forms_hits.inc:904 | arg2 `out[0x20]`, arg4 or arg5 `blk[0x60]`, all 16 | EffectCreate 660E00 (4CE90C) | 12836C..128392, arg5+0..+50 | SAFE | |
| soulcores/forms_steer.inc:82 | arg2 `float p[4]`, 16 | CharacterSetPositionYaw 7371EC (1C27010) | as rm_warp.cpp:46 | SAFE | |
| soulcores/sc_commands.cpp:132 (from :500, `pos` :499) | arg2 `float pos[4]`, 16 | spirit spawn 2B5E244 (2916C5C) | none | SAFE | |
| soulcores/sc_commands.cpp:198 (from :517, :521, `pos` :516, :520) | arg2 `float pos[4]`, 16 | CharacterSetPositionYaw 7371EC (1C27010) | as rm_warp.cpp:46 | SAFE | |

Counts: MISALIGNED 0, LUCK 0, SAFE 30, OPEN 0.

#### How it was searched
Every source file outside tests/ was searched (not read line by line) for: calls through casts, typedefs and `using` types; calls of hook originals; GrFn / GameAt / Grva calls; pointers to our data written into game memory or cast to an integer; .asm and `__asm__`. The hits were read in context.

Folders searched: artsproficiency, attacknames, boss_numbers, boss_rematch, boss_vitals, bossinsert, bossrush, camki, carnage, colorfilters, combatcolors, dpsmeter, enemyai, extraweapons, fpsshader, frame_meter, framemeter, heaviermove, jumpscare, negki_meter, outfits, playerlog, saves, settings, skiploadprompt, soul_cores, soulcores, style_meter, stylemeter, tokoyamiwatch, weather; controller_features.h, menu_navigation.h, rematch_menu_bridge.h. Nioh3BossRematch and Nioh3CamKiProbe hold no C++ source of their own.

#### Not finished
- No folder was read line by line, so a call form the searches do not match could be missing (one, rm_level.cpp:28, was found only by the last search).
- Helpers in mod/common that these folders call (boss_spawn.h and others) belong to the other audit.
- soulcores/sc_commands.cpp SpiritRawCall calls any address with numbers typed in the developer pipe; it hands over no buffer of ours by itself.
