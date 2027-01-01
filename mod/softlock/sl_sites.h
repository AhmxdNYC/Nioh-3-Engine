// sl_sites.h - the places in the game's code this mod needs, as byte patterns (no game address anywhere in this mod). Each must match exactly once in the
// executable sections. The ?? are branch targets and distances to globals; every field offset the mod uses is written out, so a game version that moved one
// does not match and the mod stays off. Checked on the game dumps by tests/sl_patterns_test.py.
//
// How the game aims an attack (3.01.01, read in its code):
//   the turn step (controller, body), once per character and step: an attack turns toward the stick, or toward the enemy he is locked on to, by body+138
//     radians per 1/60 s times controller+40, until an event near the hit sets that to 0.
//   the start of a move (controller, body): some moves face the stick at once, some the enemy: the locked one, else the last one he hit.
//   "is this input there" (controller, key): a direction in it is measured against his front, body+A4 plus controller+310.
//   "forward / back + button" of the control layout is measured against one angle the input system keeps (+618). Once a frame the game puts it there:
//     his front, or while he is locked on the direction to that enemy. That is all "forward" means to a martial art.
//   a body has one extra way to go in the next step (+170): added once, through the same collision as walking, then cleared.
// The mod gives each of these the direction to its target for the length of the game's own call and puts back what was there.
#ifndef SL_SITES_H
#define SL_SITES_H
typedef struct { const char* name; const char* pat; } SlSite;
enum { SLS_TURN, SLS_YAW, SLS_ATTACK, SLS_STICK, SLS_START, SLS_KEY, SLS_FACE, SLS_QUIET, SLS_PRESS, SLS_FRONT, SLS_IDS, SLS_STICKAT, SLS_STATE, SLS_MUST, SLS_ONCE = SLS_MUST, SLS_RAY, SLS_FWD, SLS_FWD1, SLS_FWD2, SLS_NOLOCK, SLS_HITLOCK, SLS_SHOT, SLS_SHOTLOCK, SLS_EVENTS, SLS_AIM, SLS_N };
static const SlSite kSlSites[SLS_N] = {
    // the turn step, from its 8th byte on, so a hook of another mod on its head does not hide it
    {"turn", "55 56 57 41 54 41 55 41 56 41 57 48 8D A8 B8 FE FF FF 48 81 EC 10 02 00 00 0F 29 70 B8 0F 29 78 A8 44 0F 29 40 98 44 0F 29 48 88 44 0F 29 90 78 FF FF FF 44 0F 29 98 68 FF FF FF 44 0F 29 A0 58 FF FF FF 44 0F 29 A8 48 FF FF FF 44 0F 29 B0 38 FF FF FF 44 0F 29 B8 28 FF FF FF 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 45 60 48 8B 81 E8 00 00 00 33 DB 48 8B F2 48 8B F9 48 85 C0 0F 84 ?? ?? ?? ??"},
    // his front: body+A4 plus controller+310, body = controller+A0, else +20
    {"yaw", "48 8B 81 A0 00 00 00 4C 89 7C 24 58 48 85 C0 74 ?? 48 8B C8 EB ?? 48 8B 49 20 F3 44 0F 10 99 A4 00 00 00 F3 44 0F 58 9F 10 03 00 00"},
    // the part for attacks: body+138 times controller+40
    {"attack", "48 B8 00 00 00 20 00 FF 01 00 49 85 07 74 0F F3 0F 10 B6 38 01 00 00 F3 0F 59 77 40 EB C4"},
    // the stick is asked of the input object at controller+18, else +10
    {"stick", "F3 0F 59 77 40 48 8B 4F 18 F3 41 0F 59 F2 48 85 C9 75 ?? 48 8B 4F 10 48 8B 01 FF 50 40 0F 28 C8 0F 28 D6 41 0F 28 C3 E8"},
    // the start of a move, from its 8th byte on: the new move = [controller+E8]+20
    {"start", "48 89 70 10 48 89 78 18 41 56 48 83 EC 60 0F 29 70 E8 4C 8B F2 0F 29 78 D8 48 8B F9 44 0F 29 40 C8 44 0F 29 48 B8 48 8B 81 E8 00 00 00 48 85 C0 0F 84 ?? ?? ?? ?? 48 8B 48 20 48 8B 87 18 01 00 00"},
    // in it: the key that started the move = controller+260
    {"key", "48 8B 87 60 02 00 00 F3 44 0F 10 0D ?? ?? ?? ?? 48 8B 48 48 48 0F BA E1 10 73"},
    // in it: where a character is = +110 and +118
    {"face", "F3 0F 10 81 10 01 00 00 F3 0F 10 89 18 01 00 00 F3 0F 5C 80 10 01 00 00 F3 0F 5C 88 18 01 00 00 E8 ?? ?? ?? ?? 0F 28 C8 49 8B CE E8"},
    // whom he faces: the lock-on object = controller+8, the locked enemy's handle at +38 in it (0F = none), else the last one he hit at +48
    {"quiet", "57 48 83 EC 20 48 8B 59 08 48 8B F9 48 8B CB E8 ?? ?? ?? ?? 84 C0 75 1D 48 8B 53 48 48 85 D2 75 0D 33 C0 48 8B 5C 24 30 48 83 C4 20 5F C3 F6 02 0F 75 EE EB 1B 48 8D 4B 38 E8"},
    // is this input there (controller, key)
    {"press", "55 56 57 41 54 41 55 41 56 41 57 48 8B EC 48 83 EC 70 48 8B DA 48 8B F1 48 8B 91 E0 00 00 00 48 85 D2 0F 84 ?? ?? ?? ?? 4C 8B AA B0 03 00 00"},
    // in it: his front again
    {"front", "48 8B 81 A0 00 00 00 48 85 C0 75 04 48 8B 41 20 F3 0F 10 98 A4 00 00 00 33 FF F3 0F 58 99 10 03 00 00"},
    // in it: the up to three inputs of a key = +10, +12, +14
    {"ids", "8A 43 16 0F B7 4B 10 EB 15 41 3B FC 75 09 8A 43 17 0F B7 4B 12 EB 07 8A 43 18 0F B7 4B 14"},
    // the input object keeps where the stick points: +18
    {"stickat", "8B 41 18 F3 0F 11 49 18 89 81 A0 00 00 00 C3"},
    // is state n on (controller, n): the same table as the rest, +C0. In the gravity step: state 2 = in the air
    {"state", "48 8B 03 BA 02 00 00 00 48 8B CB FF 90 C0 00 00 00 41 BE 1D 00 00 00"},
    // from here on each part only switches off its own setting
    // the move step adds body+170 to this step's way and clears it
    {"once", "0F 10 87 70 01 00 00 48 8B 07 48 8D 55 90 48 8B CF F3 0F 7F 45 90 FF 50 40 E8 ?? ?? ?? ?? 48 8B CE 0F 28 00 F3 0F 7F 87 70 01 00 00"},
    // the stage's line test, from the game's own "put this onto the ground"
    {"ray", "48 83 64 24 38 00 48 8D 45 27 48 8B 0D ?? ?? ?? ?? 4C 8D 4D 47 C6 44 24 30 01 4C 8D 45 37 48 C7 44 24 28 13 40 00 00 48 8D 55 17 48 89 44 24 20 E8 ?? ?? ?? ??"},
    // what "forward" is measured against, from its 8th byte on, and in it the two places that write +618
    {"forward", "48 89 68 10 48 89 70 18 48 89 78 20 41 56 48 83 EC 30 48 8D 99 20 06 00 00 48 8B F9 48 8B CB E8"},
    {"forward1", "F3 0F 11 87 18 06 00 00 40 88 AF 1C 06 00 00 48 8B AE B0 03 00 00 48 85 ED 74 ?? 48 8B CD E8"},
    {"forward2", "F3 0F 5C 8E 18 01 00 00 F3 0F 5C 86 10 01 00 00 E8 ?? ?? ?? ?? F3 0F 11 87 18 06 00 00 EB"},
    // the script switch "cannot be locked on to": the fourth of a row of small setters
    {"nolock", "C2 00 00 CC CC CC CC CC CC CC CC CC CC CC CC CC 0F B6 41 08 88 82 ?? ?? 00 00 C3 CC CC CC CC CC 0F B6 41 08 88 82 ?? ?? 00 00 C3 CC CC CC CC CC 0F B6 41 08 88 82 ?? ?? 00 00 C3 CC CC CC CC CC 0F B6 41 08 88 82 ?? ?? 00 00 C3"},
    // the game's option "lock on after a hit": only for the player himself (+AB94 = 0), if the option (+26) is on and a call says the camera may lock on, it locks on to the
    // one he has just hit. The call is what the mod answers. The lock-on button does not come by here.
    {"hitlock", "44 39 A8 94 AB 00 00 75 ?? 48 8B 05 ?? ?? ?? ?? 44 38 68 26 74 ?? E8 ?? ?? ?? ?? 84 C0 74 ?? E8 ?? ?? ?? ?? 84 C0 75 ?? 48 8B CF E8 ?? ?? ?? ?? 48 8B F0 48 85 C0 74 ?? 48 8B D0 E8"},
    // something thrown or cast is made: whom does it go to? The call (shot, kind) answers with a character or nobody; kind 1 = the one its owner is locked on to
    {"shot", "8B D6 48 8B CF E8 ?? ?? ?? ?? 48 8B D8 48 85 C0 74 ?? 48 8B D0 48 8B CF E8 ?? ?? ?? ?? F6 03 0F"},
    // in the called function, the part of kind 1: only if the shot asks for it (shot+1C9), and only if somebody is locked on
    {"shotlock", "80 BB ?? ?? 00 00 00 0F 84 ?? ?? ?? ?? 48 8B 59 40 48 85 DB 0F 84 ?? ?? ?? ?? 48 8B CB E8 ?? ?? ?? ?? 84 C0 0F 84 ?? ?? ?? ?? 48 8D 4B 38 E8"},
    // what a move does at its frames (controller, event): among much else it makes the things he throws and casts, and sends him on a leap or a dash to the enemy he is locked on to
    {"events", "48 89 5C 24 18 55 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 ?? ?? FF FF B8 ?? ?? 00 00 E8 ?? ?? ?? ?? 48 2B E0 0F 29 B4 24 ?? ?? 00 00 0F 29 BC 24 ?? ?? 00 00 44 0F 29 84 24 ?? ?? 00 00 44 0F 29 8C 24 ?? ?? 00 00 44 0F 29 94 24 ?? ?? 00 00 44 0F 29 9C 24 ?? ?? 00 00 44 0F 29 A4 24 ?? ?? 00 00 44 0F 29 AC 24 ?? ?? 00 00 44 0F 29 B4 24 ?? ?? 00 00 44 0F 29 BC 24 ?? ?? 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 85 ?? ?? 00 00 48 8B 42 08 4C 8B F1"},
    // where a thrown or cast thing flies (controller, shot), behind its first test "is there one": at the enemy he is locked on to, up or down, else level
    {"aim", "48 89 5C 24 08 48 89 74 24 10 48 89 7C 24 18 55 41 56 41 57 48 8B EC 48 83 EC 40 48 8B DA C7 82 90 03 00 00 01 00 00 00"},
};
#define SL_HEAD5 5            // bytes of events and aim that are replaced: their first instruction
#define SL_AT_SHOT 5          // in its pattern: the call
#define SL_AT_SHOTFLAG 2      // in its pattern: where the offset stands
#define SL_AT_SHOTLOCK 0x3AF  // from the start of the called function
#define SL_AT_SHOTOWN 0x26    // in the called function: the call "whose is it" (shot)
#define SL_HEAD 7             // bytes of turn, start and forward before their pattern: mov rax,rsp; mov [rax+..],rbx
#define SL_PRESS_HEAD 5       // of press: mov [rsp+10],rbx
#define SL_AT_YAW 0x8C        // distances from the start of the function they are in
#define SL_AT_ATTACK 0xABC
#define SL_AT_STICK 0x861
#define SL_AT_KEY 0x149
#define SL_AT_FACE 0x4AE
#define SL_AT_FRONT 0x78
#define SL_AT_IDS 0xBE
#define SL_AT_FWD1 0xD1
#define SL_AT_FWD2 0x13A
#define SL_AT_ISLOCKED 0x0F   // in the pattern of quiet: the call "is somebody locked on" (lock-on object)
#define SL_AT_HITLOCK 22      // in its pattern: the call
#define SL_AT_NOLOCK 70       // in its pattern: where the offset stands
// the controller's function table: found by the three of them in it
#define SL_SLOT_TURN 0x60
#define SL_SLOT_STATE 0xC0
#define SL_SLOT_PRESS 0x120
#define SL_SLOT_START 0x148
#endif
