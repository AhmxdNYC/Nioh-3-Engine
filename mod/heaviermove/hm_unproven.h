// hm_unproven.h - THE ONE PLACE for everything about Heavier Movement that reading the game's code cannot prove. Everything else in this mod
// does not depend on these. A movement log of a game session (3.x, 120 steps a second) has answered some; the rest waits for the next one.
//
//  U1  ANSWERED. Standing, running and double jumps do not use the game's gravity: the action has "no gravity" on at every step, the vertical
//      speed stays 0, the height is in the animation. So the jump sliders (play speed) are for jumps, the fall sliders for the rest. An air
//      attack does use gravity (about 73 of its 107 steps). Real falls (a drop from a height) were not tried.
//  U2  HALF. The two leap bits (HM_LEAP_BITS) were clear in every logged step of jumps and air attacks. A leap at a target was not tried.
//  U3  ANSWERED. Gravity -0.3 and fall limit -32 per step; HmValuesOk refuses anything that is not below 0.
//  U4  OPEN. Is a long fall ever at the game's limit? By the values above only after about 1.8 s; the air attacks reached -8.1.
//  U5  OPEN. Are the slider ends right for play? 100 = twice the game's value is arithmetic, not a measured choice.
//  U6  ANSWERED. The height the game keeps for a move without gravity (bone 1) rises and falls with the jump: up about 125 cm, top after
//      about 340 ms. The first readings go from the ground to the standing height
//      (88 cm at once) and dip again, so only a drop after a rise in steps (HM_RISE) is the way down. The log now has the first readings.
//  U7  HALF. Which actions are jumps: the numbers below are the ones the logs showed (one weapon). Others may have more; the mod leaves those
//      alone and writes the number of every other air action without gravity into its log.
//  U8  HALF. The game takes the second jump and the air attack where the character is at that moment. The logs: 218.8 cm at the top of the
//      first jump, less by what he has already come down. A faster first jump is past its top sooner, so a second press at the same time
//      as before comes lower. Whether an earlier press is taken, and how the change of speed at the top looks, is open.
//  U9  HALF. Animation speed in the game: an attack took 1668 / 874 / 558 ms at 50 / 100 / 150, a dodge 828 / 409 / 275, a jump 1286 / 649 /
//      434. The running animation goes 1.5 times as fast at 150 as well, but he covered only 1.26 times the ground (215 / 451 / 569 cm/s). Why
//      is not known, so the texts say it. Open: a leap at a target still lands where it should, and 50 and 150 look right while transformed.
//  U10 ANSWERED. Turn speed, 3.x: 5 to 75 degrees of a turn took about 230 / 113 / 78 ms at 0 / 100 / 200, about 300 / 620 / 900 degrees per
//      second at the fastest, and about 1140 at 150 together with Animation speed 150. It counts in the air as well (action 25409 has the
//      mark, with 2 degrees per 1/60 s of its own). The mark is what HmTurnMove asks for; the game's speed is 5 degrees per 1/60 s unless
//      the action sets another one. The log writes the real turns.
//  U11 OPEN. Turn speed in attacks. By the code an attack (HM_ATTACK_BITS) has its own part of the turn step: toward the stick, or toward the
//      target the game has for him, by the same number as in a run. The action file of the sword sets that number: 0, 8, 12 or 18 degrees per
//      1/60 s or the usual 5, until a shared event (10001) near the hit that stops the turn. What 10001 sets is read off its use, its row is not
//      in the files we have. 0 stays 0 here whatever it is. Not seen in the game yet: how it feels and whether 200 is a good end.
//  U12 HALF. Hit stop. Plain hits have none in this game: every one tried had length 0. In the game, 3.x, five deflects with the sword
//      (actions 25507, 25510, 25511) froze the enemy seven times for 4 of 1/60 s, about 66 ms; the attacker stayed at 0. The action files
//      have 313 attack rows with 2 - 12 of 1/60 s among 30000 without. Open: how 0 and 200 look, and what comes back if the enemy never freezes. Only
//      the standing still is scaled, not a slowdown some attacks add after it.
#ifndef HM_UNPROVEN_H
#define HM_UNPROVEN_H
#include <stdint.h>

#define HM_UNPROVEN 1  // 0 once the log has answered U1 - U12; until then the mod's log says so at every start

#define HM_FALL_MAX 100  // U5: manifest.ini Max= of FallWeight, percent more gravity
#define HM_TOP_MAX 100   // U5: manifest.ini Max= of TopFallSpeed, percent over the game's limit

#define HM_ANIM_MIN 50   // U5: manifest.ini Min= / Max= of AnimationSpeed, percent of the game's play speed
#define HM_ANIM_MAX 150

#define HM_TURN_MAX 200  // U10: manifest.ini Max= of TurnSpeed, percent more turn speed
#define HM_ATTACK_TURN_MAX 200  // U11: manifest.ini Max= of AttackTurnSpeed, percent more turn speed
static inline int HmTurnMove(uint64_t flags) { return (flags >> 51 & 1) && !(flags >> 8 & 1); }  // U10: a move steered with the stick
static inline int HmTurnOk(float radPerStep) { return radPerStep > 0.f && radPerStep < 3.2f; }  // U10 (NaN = no)

#define HM_STOP_MAX 200  // U12: manifest.ini Max= of HitStop, percent of the game's hit stop

#define HM_JUMP_MAX 100  // U5: manifest.ini Max= of JumpRise and JumpFall, percent more play speed

#define HM_RISE 30.f     // U6: cm up from the lowest point before there can be a way down (the logged jumps rise 60 and more);
                         //     as much in a single step is the change to the standing height and not a rise
#define HM_EARLY 6       // U6: so many first readings go into the log
#define HM_DROP 2.f      // U6: cm below the highest point = the jump is on its way down (a small tremble at the top is not)
static inline int HmJumpAction(unsigned id) { return id == 2102 || id == 2109 || id == 25405 || id == 25408; }  // U7: jump, double jump, both with the weapon drawn

#define HM_LEAP_BITS 0x0C0000000000ull  // U2: bits 2A and 2B of the state bits at ctrl+1060

static inline int HmLeap(uint64_t stateBits) { return (stateBits & HM_LEAP_BITS) != 0; }             // U2
static inline int HmFalling(float v) { return v < 0.f; }                                             // U1, U3
static inline int HmValuesOk(float g, float cap) { return g < 0.f && g > -1e6f && cap < 0.f && cap > -1e6f; }  // U3 (NaN = no)
#endif
