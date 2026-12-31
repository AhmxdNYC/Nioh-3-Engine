// gamestate_sites.h - the game code the GameState tool reads, as byte patterns only (no game address anywhere in this tool). Each
// must match exactly once in the executable sections; every ?? is a displacement. Checked on the game dumps by
// tests/gamestate_patterns_test.py, which reads this table.
#ifndef N3_GAMESTATE_SITES_H
#define N3_GAMESTATE_SITES_H

enum { GSS_MAIN, GSS_STOP, GSS_FRAME, GSS_MENU_A, GSS_MENU_B, GSS_CTL, GSS_CTL2, GSS_BLK_SET, GSS_BLK_ADD, GSS_BLK_GATE, GSS_BLK_GATE2, GSS_N };

typedef struct { const char* name; const char* pat; } GsSite;
static const GsSite kGsSites[GSS_N] = {
    // mov rdx,[GameMain]; xor eax,eax; test rdx,rdx; je; mov eax,[rdx+disp32]
    {"main", "48 8B 15 ?? ?? ?? ?? 33 C0 48 85 D2 74 06 8B 82 ?? ?? 00 00"},
    // frame time setup: cmp byte [G+pauseB],0; je; and [G+scale],0; xorps; cmp byte [G+pauseA],0; je; and [G+scale],0; xorps
    {"stop", "80 BF ?? ?? 00 00 00 74 0A 83 A7 ?? ?? 00 00 00 0F 57 D2 80 BF ?? ?? 00 00 00 74 0A 83 A7 ?? ?? 00 00 00 0F 57 D2"},
    // the game update: add [G+frames],r12d, then its epilogue
    {"frame", "44 01 A7 ?? ?? 00 00 48 8B 5C 24 48 48 8B 6C 24 50 48 8B 74 24 58 48 83 C4 20 41 5E 41 5C 5F C3"},
    // the two getters the game ORs to pause its own frame generation: "a menu is open"
    {"menu_a", "40 53 48 83 EC 20 48 8B 05 ?? ?? ?? ?? 48 8B 98 ?? ?? 00 00 48 85 DB 74 1D 48 8B 03 48 8B CB FF 90 00 01 00 00 84 C0 74 0D 48 8B 03 48 8B CB FF 50 48 84 C0 75 08 32 C0 48 83 C4 20 5B C3 B0 01 EB F6"},
    {"menu_b", "48 8B 0D ?? ?? ?? ?? 48 85 C9 74 07 48 8B 01 48 FF 60 08 32 C0 C3 CC CC 48 8B 0D ??"},
    // the game's own control-off getter ([mgr]+0x34 & 1) and a second loader of the same manager
    {"control", "48 8B 05 ?? ?? ?? ?? 48 85 C0 74 06 8A 40 34 24 01 C3 C3 CC"},
    {"control2", "48 8B 0D ?? ?? ?? ?? B2 0C 84 C0 74 07 E8 ?? ??"},
    // SetInputBlock ([input manager]+0x4E0), the list it fills (+0xF0..+0xF8) and the key gate that tests it (either register form)
    {"block_set", "8B C1 44 8B C2 48 8B 0D ?? ?? ?? ?? 8B D0 48 81 C1 E0 04 00 00 E9"},
    {"block_add", "40 53 48 83 EC 20 4C 8D 91 F0 00 00 00 8B DA 4C 8B C9"},
    {"block_gate", "48 8B 81 F8 00 00 00 4C 8B C1 48 39 81 F0 00 00 00"},
    {"block_gate_old", "48 8B 81 F8 00 00 00 48 8B F9 48 39 81 F0 00 00 00"},
};
#endif
