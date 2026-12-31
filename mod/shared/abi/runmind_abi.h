// runmind_abi.h - the Combat tool's service "runmind": how the normal enemies of an endless run are to think. C and C++. Types only.
// The run leaves its wish with want(); the mod that can play enemies that way reads it with get() and says with here() that it is there and whether it plays them.
// The two never meet: neither learns the other's name. No wish = nothing changes. A service of its own and not a field of "combat", so an older or newer "combat" has nothing to do with it.
#ifndef N3_RUNMIND_ABI_H
#define N3_RUNMIND_ABI_H
#include "n3svc.h"

#define N3_RUNMIND_SVC "runmind"
#define N3_RUNMIND_VERSION 1
#define N3_RUNMIND_LEASE_MS 3000

typedef struct N3RunMind {
    uint32_t size;        // sizeof(N3RunMind)
    int32_t on;           // 1 = they fight smarter, 0 = as the game made them, whatever the player set elsewhere
    int32_t attackers;    // most that attack at the same time, 1..8
    int32_t attackersBig; // the same in a big fight (8 or more), >= attackers
    int32_t ratePct;      // attack rate on top of the player's settings, 50..200
    int32_t bossRhythm;   // get() fills it: 1 = the boss up now has a rhythm of his own (Combat mods_set), so keep out of his fight. want() ignores it
} N3RunMind;

// here() / state()
#define N3RM_CANNOT (-1)  // it is there, but not on this game version
#define N3RM_NONE 0       // nobody can play them
#define N3RM_READY 1      // it is there
#define N3RM_RUNS 2       // it plays the enemies right now, attack turns included

typedef struct N3RunMindApi {
    N3SvcHeader hdr;  // N3_SVC_HDR(N3RunMindApi, N3_RUNMIND_VERSION)
    // Any thread. Say it again every second (N3_RUNMIND_LEASE_MS); NULL = the run is over. 1 = taken, 0 = bad numbers or another run's wish is live
    int (*want)(const char* owner, const N3RunMind* m);
    int (*get)(N3RunMind* out);  // any thread; the caller sets size. 1 = a run is on and this is its wish
    int (*here)(const char* owner, int state);  // any thread, every second as well: N3RM_*. N3RM_CANNOT stays without being said again
    int (*state)(void);          // any thread: N3RM_*
} N3RunMindApi;
N3_SVC_ASSERT_HDR(N3RunMindApi);
#endif
