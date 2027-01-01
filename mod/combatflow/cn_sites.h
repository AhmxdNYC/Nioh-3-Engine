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
// Only for Mist. An action without a move of its own (Mist's is one) is followed at once: its keys are asked for button and conditions, not
// for their time, and the first that fits gives the move. This is where, up to right behind the call of +128:
#define CN_NEXT "41 80 7E 19 FF 0F 84 ?? ?? ?? ?? 48 8B 07 49 8B D6 48 8B CF FF 90 20 01 00 00 84 C0 0F 84 ?? ?? ?? ?? 48 8B 07 49 8B D6 48 8B CF FF 90 28 01 00 00 84 C0"
#define CN_NEXT_RET 0x31    // from its start to where the call of +128 returns to
// the same function's start: controller +260 is the key that is started, kept in +290 while it follows
#define CN_FIRST "4A 8B 84 E7 90 02 00 00 4A 8B 8C E7 60 02 00 00 48 89 45 ?? 4A 89 8C E7 90 02 00 00"
// opens the Ki window: the move's row is move +20, its byte +124 how much of the Ki it costs can be won back; the Ki is character +3A0, +98
#define CN_OPENS "48 89 5C 24 08 57 48 83 EC 40 48 8B 81 E8 00 00 00 48 8B D9 0F 29 74 24 30 0F 29 7C 24 20 48 8B 50 20 48 85 D2 0F 84 ?? ?? ?? ?? 48 8B 81 E0 00 00 00 48 8B B8 A0 03 00 00 48 85 FF 0F 84 ?? ?? ?? ?? 80 BA 24 01 00 00 00 76 ?? 48 8D 8F 98 00 00 00 E8"
// "is there Ki to win back": +5C how much (from the moment an attack is paid until it is won back or lost), +74 and +7C the window's time
#define CN_POOL "F3 0F 10 41 5C 0F 57 C9 0F 2F C1 77 20 F3 0F 10 41 74 0F 2F C1 77 16 F3 0F 10 41 7C 0F 2F C1 77 0C 80 B9 83 00 00 00 00 75 03 32 C0 C3 B0 01 C3"
// wins it back: +14 is the Ki
#define CN_WIN "40 53 48 83 EC 20 48 8B D9 E8 ?? ?? ?? ?? F3 0F 58 43 14 48 8B CB 0F 28 C8 E8 ?? ?? ?? ?? 48 8B CB 48 83 C4 20 5B E9"
#define CN_STARTED 0x290    // controller: the key that is being started
#define CN_ROW 0x20         // move: its row
#define CN_ROW_BACK 0x124   // row: byte, how much of its Ki can be won back; 0 for everything that is no attack
#define CN_STATUS 0x3A0     // character: its status
#define CN_KI 0xAC          // status: +98 +14
#define CN_SLOT_KEEP 0xF0   // in the function table
#define CN_SLOT_COND 0x128
#define CN_SLOT_BUTTON 0x120
#define CN_MOVE 0xE8        // controller: the move that plays
#define CN_CHR 0xE0         // controller: its character
#endif
