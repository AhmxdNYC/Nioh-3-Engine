// cn_sites.h - the places in the game's code this mod needs, as byte patterns (no game address anywhere in this mod). Each must match
// exactly once. The ?? are branch targets and distances. Checked on the game dumps by tests/cn_patterns_test.py.
//
// How the game does it. While a move plays, the game goes through the move's keys once per step ("this key may start action N from time A to
// time B"). For a key whose time has come it asks the character's controller, through its function table:
//   +120  is the button pressed?
//   +128  are the key's conditions met? Up to five of them; "past the point where this attack can be cancelled" is one
//   +F0   only for a key of kind 2: keep it for later. Answers 0, and nothing starts in this step
// This mod answers for +128 (yes, when only the time is missing) and +F0 (start now). All characters share the one table, so its answers count only for the player, only
// when the key scan is the caller, and only for the actions that are switched on. Everything else gets the game's own answer.
#ifndef CN_SITES_H
#define CN_SITES_H
// in the key scan, from 14 bytes after the first place to right before the second: what the two places do not cover, so a mod that has
// changed them does not hide the scan
#define CN_SCAN_AT 0x0E
#define CN_SCAN "48 8B 06 BA 15 01 00 00 48 8B CE FF 90 C0 00 00 00 84 C0 74 4D 0F B6 5D 39 48 8B D5 48 8B CE E8 ?? ?? ?? ?? 48 8D 8E 78 01 00 00 8B D0 44 8D 4B FF 4C 8D 44 24 24 E8 ?? ?? ?? ?? 48 85 C0 74 61 48 8B 40 20 48 85 C0 74 58 48 B9 00 00 00 00 00 00 00 04 48 85 88 10 01 00 00 75 06 83 78 20 FF 75 3F 48 8B 06 BA 0A 01 00 00 48 8B CE FF 90 C0 00 00 00 84 C0 74 06 F6 45 48 40 74 24"
// the function at +128 (controller, key): the key's conditions
#define CN_COND "48 8B C4 48 89 58 08 48 89 68 10 48 89 70 18 48 89 78 20 41 54 41 56 41 57 48 83 EC 20 45 33 E4 48 8B EA 4C 8B F9 44 39 62 3C 7E 18 48 8B 01 41 B0 01 0F B7 52 3C FF 90 D0 00 00 00"
// the function at +F0 (controller, key, slot): keeps the key for later
#define CN_KEEP "41 0F B6 C0 48 89 94 C1 58 07 00 00 83 B9 ?? ?? 00 00 04 74 07 C6 81 ?? ?? 00 00 01 48 0F BA AC C1 A8 00 00 00 0F 33 C0 C3"
// who calls the key scan: the move whose keys it reads is controller +E8 (+F0 for the second track), and its first number is the action
#define CN_MOVES "48 8B 94 FB E8 00 00 00 44 8A CF 0F 28 D0 48 8B CB E8"
#define CN_SLOT_KEEP 0xF0   // in the function table
#define CN_SLOT_COND 0x128
#define CN_SLOT_BUTTON 0x120
#define CN_MOVE 0xE8        // controller: the move that plays
#define CN_CHR 0xE0         // controller: its character
#endif
