# PORT_V3 - porting the mod to game v3.00.01 (written 2026-12-16 11:50)

## State
- Nioh3.exe v3.00.01 (stamp 6B1FC343, SizeOfImage 0x567A000). .text is encrypted on disk; a decrypted image was dumped by Training d48 (DumpExe) to `Nioh3_v6B1FC343_image.bin` (+ .txt with base 0x7FF6E70E0000). Known gaps in that dump: first 0x10000 bytes (headers + first 60 KB of .text), last 0xD91B of .text, and parts of .data. Re-dump with page-wise chunks if those are needed.
- The old v2.02 dump `Nioh3_text_dump.bin` was taken with mod hooks live: some sites hold `48 B8 imm64; FF E0` stubs (e.g. 0x135B78, 0x60BE48, 0x1C0C5E0). Use rvas.json patterns for those.
- Training currently idles on this build (`AllowUnknownBuild=0`): nothing hooked, nothing written. This is deliberate until the port is verified.

## Findings
- Code was re-laid out: only ~17% of functions match byte-for-byte; most moved by large distances. Function counts are nearly equal (156.7k old vs 158.1k new), so it is the same program, rebuilt.
- The old runtime pattern resolver (rvas.json) was landing on WRONG functions in places (unique in v2.02 is not unique in v3). Hooks that passed their prologue check may still sit on the wrong function. This is the likely reason the mod read garbage (player pointer, 0 enemies) in the 11:03 session.
- Struct layouts changed: in ~79 aligned function pairs, 26% of memory displacements differ (examples: group-AI object +0x3B6 -> +0x3BB, +0xFA4 -> +0xFBC, +0x2C0 -> +0x2D0, +0x14C -> +0x150). Every literal struct offset in the mod therefore has to be re-checked per struct; a blind address port is unsafe.
- Function matching works: GROUPAI function old 0x275670 -> new 0x5F5980 is confirmed by side-by-side disassembly (same code, shifted offsets).

## Tools (outputs/port_v3, copy in repo research/port_v3)
port.py (masked byte search), anchors_lib.py (unique function-start keys), gram3.py (instruction n-gram index of the new image), match4.py (old function -> new function by n-gram vote + sequence-similarity check; writes match4.json), offs.py (displacement translation histogram -> offset_hist.json).
Result for the 274 addresses the mod uses: 40 matched with similarity >= 0.8, 47 with 0.6-0.8, the rest low/unmatched (changed or hooked in the old dump).

## Plan (in order, each step needs one game launch to verify)
1. Player/enemy access: re-derive root globals and the chr/ctrl/AI struct offsets (chr+0x3B0 -> ctrl, ctrl+0x9FC/0xA00 gestures, HP, position, enemy list) from the new code. Without this nothing else can read.
2. Add a per-build translation table to Grva (known-ported build 6B1FC343) so addresses are exact, not pattern-guessed; refuse a site whose function similarity is below threshold.
3. Port AI hooks: group AI (0x2757A8), aggression, flank, pressure, reactions, ReadPunish, elites/adds spawn path.
4. Port logging: GEST, CURSE (needs 0x78CE2C effect test and 0x3EFB90 ApplyBuff), BUFF, PICK.
5. Test session (runbook), cursed enemy observation.
