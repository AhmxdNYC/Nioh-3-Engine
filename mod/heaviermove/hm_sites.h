// hm_sites.h - the places in the game's code this mod needs, as byte patterns (no game address anywhere in this mod). Each must match
// exactly once in the executable sections. The ?? are branch targets and distances to globals; every field offset the mod uses is written
// out, so a game version that moved one does not match and the mod stays off. Checked on the game dumps by tests/hm_patterns_test.py.
#ifndef HM_SITES_H
#define HM_SITES_H
enum { HMS_GRAVITY, HMS_ADD, HMS_LIMIT, HMS_LEAP1, HMS_LEAP2, HMS_FORM, HMS_RATE, HMS_PLAY, HMS_PUSH, HMS_HEIGHT, HMS_ACTION, HMS_MUST, HMS_HIT = HMS_MUST, HMS_FREEZE_A, HMS_FREEZE_B, HMS_N };  // from HMS_MUST on: only for Hit stop, the rest works without
enum { HMT_TURN, HMT_YAW, HMT_MOVE, HMT_SPEED, HMT_STICK, HMT_ATTACK, HMT_N };  // the turn sliders; without them only those two are off, without the last one only Turn speed in attacks
typedef struct { const char* name; const char* pat; } HmSite;
static const HmSite kHmSites[HMS_N] = {
    // the gravity step (body, step, may fall at twice the limit), from its 8th byte on, so a hook of another mod on its head does not hide it:
    // vertical speed = [body+14], character = [body+180], its controller = [character+3B0]
    {"gravity", "57 48 83 EC 50 0F 29 70 E8 41 8A F8 0F 29 78 D8 48 8B D9 0F 57 FF 44 0F 29 40 C8 0F 2F 79 14 44 0F 28 C1 76 ?? E8 ?? ?? ?? ?? 48 8B 03 48 8B CB 0F 28 F0 FF 90 88 00 00 00 0F 2F C6 72 ?? 48 8B 83 80 01 00 00 BA 28 01 00 00 48 8B 88 B0 03 00 00 E8"},
    // further down in it: speed + parameter 98FC * step, through the parameter table and its lookup, to the limiter
    {"add", "44 0F 2F C7 76 ?? 48 8B 0D ?? ?? ?? ?? BA FC 98 00 00 48 8B 89 30 02 00 00 E8 ?? ?? ?? ?? F3 41 0F 59 C0 44 8A C7 48 8B CB F3 0F 58 43 14 0F 28 C8 E8"},
    // in the limiter: parameter C41C is the lower limit
    {"limit", "BA 1C C4 00 00 48 8B CB F3 0F 11 44 24 40 E8 ?? ?? ?? ?? F3 0F 59 C1 4C 8D 44 24 40 48 8D 54 24 30 48 8D 4C 24 38 F3 0F 11 44 24 30 E8 ?? ?? ?? ?? 48 8B 5C 24 48 8B 08 89 4F 14"},
    // the two "leap at a target" handlers set bit 2B / 2A of the state bits at ctrl+1060
    {"leap1", "BE 01 00 00 00 49 8D 8E 60 10 00 00 44 8A C6 F3 0F 11 70 18 8D 56 2A E8"},
    {"leap2", "BE 01 00 00 00 49 8D 8E 60 10 00 00 44 8A C6 8D 56 29 E8"},
    // transformed: bit 2 of the byte at status+188
    {"form", "48 8B 41 08 F6 80 88 01 00 00 02 74 ?? 48 63 81 18 02 00 00 83 F8 04 74"},
    // jumps. One factor of a character's play speed (controller), from its 8th byte on; only the game's play speed function calls it
    {"rate", "48 89 70 10 57 48 83 EC 40 0F 29 70 E8 48 8B D9 48 8B 89 E0 00 00 00 F3 0F 10 35 ?? ?? ?? ?? 0F 29 78 D8 48 8B B1 A0 03 00 00"},
    // hands a play speed to the animation (animation, speed, layer): where the animation keeps it, layer 0 four times, the others 90 apart
    {"play", "45 84 C0 74 ?? 41 FE C8 41 0F B6 C0 48 8D 14 C0 48 03 D2 F3 0F 11 8C D1 E8 0D 00 00 C3 F3 0F 11 89 C4 10 00 00 F3 0F 11 89 70 11 00 00 F3 0F 11 89 A8 0B 00 00 F3 0F 11 89 24 03 00 00 C3"},
    // the game doing that: animation = [character+40]
    {"push", "48 8B 8F E0 00 00 00 44 8A C5 0F 28 C8 48 8B 49 40 E8"},
    // a move without gravity (bit 32 of the action's first flags): its height is bone 1 of the picture, kept at body+18C each step
    {"height", "48 85 06 74 ?? 48 8B 07 48 8B CF 0F 57 FF FF 90 88 00 00 00 48 8B 8B E0 00 00 00 48 8D 54 24 30 0F 28 DE C6 44 24 20 00 41 B8 01 00 00 00 44 0F 28 D8 E8 ?? ?? ?? ?? F3 0F 10 54 24 34 0F 28 CA F3 41 0F 5C CB 41 0F 2F C9 73 ?? 41 0F 28 D3 F3 0F 10 87 8C 01 00 00"},
    // the action a controller is in: [[controller+E8]+20], its number at +0C
    {"action", "48 8B 80 E8 00 00 00 48 85 C0 74 0E 48 39 58 20 74 08 48 8B 40 20 0F B7 58 0C 8B C3 48 83 C4 20 5B C3"},
    // hit stop: once per hit (hit). Row of the attack = [hit+190]: who freezes at +22 (0 the one who is hit, 1 the attacker, 2 both), how long
    // at +24 (FFFF = not at all); from its 6th byte on. Then the same again from the hit itself, see HM_HIT_OWN
    {"hit", "57 48 83 EC 20 48 8B D9 E8 ?? ?? ?? ?? 33 FF 84 C0 0F 84 ?? ?? ?? ?? 4C 8B 91 90 01 00 00 41 8A 4A 22 80 F9 02 77 ?? B8 FF FF 00 00 66 41 39 42 24 74 ?? 41 0F B7 42 24 FE C9 66 0F 6E D0 0F 5B D2 80 F9 01 77 ?? 48 8B CB E8 ?? ?? ?? ?? 48 85 C0 74 ?? 48 8B CB E8 ?? ?? ?? ?? 48 8B C8 0F 57 C9 E8 ?? ?? ?? ?? 4C 8B 93 90 01 00 00 41 F6 42 22 FD 75 ?? 48 8B CB E8 ?? ?? ?? ?? 48 8B C8 0F 57 C9 E8"},
    // it calls these two: controller+490 = the attacker's freeze, controller+488 = the freeze of the one who is hit, in 1/60 s
    {"freezeA", "0F 57 C0 0F 2F C1 73 03 0F 28 C1 F3 0F 11 81 94 04 00 00 F3 0F 11 91 90 04 00 00 C3"},
    {"freezeB", "0F 57 C0 0F 2F C1 73 03 0F 28 C1 F3 0F 11 81 8C 04 00 00 F3 0F 11 91 88 04 00 00 C3"},
};
// Only for the test: the one call of "rate". Character = [controller+E0], his data row = [character+E8]; with bit 0x2000000 at +70 in it the
// call gets the controller of his owner instead of his own, which stays in rbx. The mod does not need this place (HmWhose checks rbx itself).
#define HM_OWNER_CALL "E0 00 00 00 ?? 8B ?? E8 00 00 00 48 85 C0 74 ?? F7 40 70 00 00 00 02 74 ?? ?? 8B ?? E8 ?? ?? ?? ?? ?? 3B ?? 74 ?? 48 8B 80 B0 03 00 00 48 85 C0 74 ?? 48 8B 48 08 48 85 C9 75 ?? 48 8B CB E8"
#define HM_OWNER_CALL_AT 62  // the last byte of it
// The turn step (controller, body), once per character and step: it turns the body toward the stick or the enemy he is locked on to.
static const HmSite kHmTurn[HMT_N] = {
    // from its 8th byte on. The body is the second argument
    {"turn", "55 56 57 41 54 41 55 41 56 41 57 48 8D A8 B8 FE FF FF 48 81 EC 10 02 00 00 0F 29 70 B8 0F 29 78 A8 44 0F 29 40 98 44 0F 29 48 88 44 0F 29 90 78 FF FF FF 44 0F 29 98 68 FF FF FF 44 0F 29 A0 58 FF FF FF 44 0F 29 A8 48 FF FF FF 44 0F 29 B0 38 FF FF FF 44 0F 29 B8 28 FF FF FF 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 45 60 48 8B 81 E8 00 00 00 33 DB 48 8B F2 48 8B F9 48 85 C0 0F 84 ?? ?? ?? ??"},
    // which way he looks: body+A4 (radians)
    {"turnyaw", "48 8B 81 A0 00 00 00 4C 89 7C 24 58 48 85 C0 74 ?? 48 8B C8 EB ?? 48 8B 49 20 F3 44 0F 10 99 A4 00 00 00 F3 44 0F 58 9F 10 03 00 00 48 85 C0 75 ?? 48 8B 47 20"},
    // the part for a move that is steered with the stick: bit 51 of the action's first flags set and bit 8 not
    {"turnmove", "49 8B 0F 48 B8 00 00 00 00 00 00 08 00 48 23 C8 0F 84 ?? ?? ?? ?? 49 F7 07 00 01 00 00 0F 85 ?? ?? ?? ??"},
    // the turn speed at body+138, radians per 1/60 s; the one at +13C follows it step by step
    {"turnspeed", "F3 44 0F 10 86 38 01 00 00 F3 0F 10 B6 3C 01 00 00 74 ?? BA 28 15 00 00"},
    // times the character's own time step at controller+40 (with his play speed in it), toward the way the stick points
    {"turnstick", "F3 0F 59 77 40 48 8B 4F 18 F3 41 0F 59 F2 48 85 C9 75 ?? 48 8B 4F 10 48 8B 01 FF 50 40 0F 28 C8 0F 28 D6 41 0F 28 C3 E8 ?? ?? ?? ??"},
    // the part for attacks: any of the bits HM_ATTACK_BITS (hm_calc.h) in the action's first flags, body+138 times controller+40, toward the stick
    {"turnattack", "48 B8 00 00 00 20 00 FF 01 00 49 85 07 74 0F F3 0F 10 B6 38 01 00 00 F3 0F 59 77 40 EB C4"},
};
#define HM_TURN_YAW 0x8C     // where the others are in the turn step
#define HM_TURN_MOVE 0x72C
#define HM_TURN_SPEED 0x757
#define HM_TURN_STICK 0x861
#define HM_TURN_ATTACK 0xABC
#define HM_HEAD 7            // bytes of the gravity step and of "rate" before the pattern: mov rax,rsp; mov [rax+8],rbx
#define HM_HIT_HEAD 5        // bytes of "hit" before the pattern: mov [rsp+8],rbx. The rest is counted from the start of the function:
#define HM_HIT_COUNTS 0x0D   // call: does this hit count
#define HM_HIT_A 0x4E        // call: the attacker's controller (can be none), then the freeze of the attacker
#define HM_HIT_FREEZE_A 0x66
#define HM_HIT_B 0x7C        // call: the controller of the one who is hit, then his freeze
#define HM_HIT_FREEZE_B 0x87
#define HM_HIT_OWN 0x8C      // mov r10d,[hit+who]; cmp r10d,2; ja; movss xmm2,[hit+time]: read there, the place differs between versions
#define HM_PUSH_CALL 17      // in "push": the call of "play"
#define HM_ADD_AT 0x8E       // where "add" is in the gravity step, "limit" in the limiter
#define HM_LIMIT_AT 0x60
#define HM_ADD_TABLE 9       // in "add": distance to the parameter table, the lookup call, the limiter call
#define HM_ADD_LOOKUP 25
#define HM_ADD_LIMITER 49
#define HM_P_GRAVITY 0x98FCu
#define HM_P_LIMIT 0xC41Cu
#endif
