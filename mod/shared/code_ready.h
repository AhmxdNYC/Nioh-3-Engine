// code_ready.h - is the game's code unpacked yet? The one place in the mods that waits for it (tests: every mod's tests/run_code_ready.py,
// shared/tests/_code_ready.py). C and C++. C mods on common/gamerva.h call GrWaitCode (common/code_wait.h), C++ mods codeready::Wait below.
// The Steam wrapper unpacks .text after our DLLs load, and after GrVerify / gamerva::Verify() an address that was not found stays lost
// for the session. So a mod looks at several spots spread over the code and starts when it has seen all of them. No game call.
#pragma once
#include <stdint.h>

#define N3CR_SPOTS 3
#define N3CR_ONE_GONE_MS 3000u
#define N3CR_GIVE_UP_MS 60000u  // not one spot: like EngineFix's [General] DecryptWaitSeconds default
#define N3CR_SETTLE_MS 200u     // let the unpacker finish whatever it does after the last byte
#define N3CR_POLL_MS 250u

// The spots of every mod but Streaming (st_gamerva.cpp: its own three) and Engine Fix (bootwait.cpp: its own last one), which share
// the rule. The first lies below and the last above every address these mods look up, so an unpacker that works through the code in
// either direction has passed all of them once both ends read right; the middle one, just above Group Think's code, is for one that
// works in parts. No spot is code that a mod changes (a changed spot would never match again): the middle of a function no pattern of
// ours names, without a call that could be redirected. 3.00.02 / 3.00.01 / 2.02:
#define N3CR_SPOT_LOW  "48 8B 84 24 98 00 00 00 4C 8B CF 44 8B C6 48 89 44 24 38 0F B6 84 24 90 00 00 00"  // F548 / F548 / F548
#define N3CR_SPOT_MID  "F3 0F 11 44 24 30 0F 57 C0 F3 0F 11 4C 24 34 F3 0F 11 54 24 38 48 83 B9 90 00 00 00 00"  // 266C3B4 / 266AE1C / 23EA170
#define N3CR_SPOT_HIGH "48 8B 41 08 48 85 C0 74 7B 4C 8B 50 28 4D 85 D2 74 72 49 8B 41 28 8B 90 80 00 00 00"  // 3A1F9F8 / 3A1E460 / 370C5B8
static const char* const n3cr_spots[N3CR_SPOTS] = {N3CR_SPOT_LOW, N3CR_SPOT_MID, N3CR_SPOT_HIGH};

// found of total check spots hold their code, for msSinceFirst since the first one did.
// One spot may be gone on another game version: 3 s after the first one the rest of the code is there too.
static inline int N3CrReady(int found, int total, uint32_t msSinceFirst) { return found > 0 && (found >= total || msSinceFirst >= N3CR_ONE_GONE_MS); }
// why an address may be missing now; null = the code is unpacked, so the reason is the address itself
static inline const char* N3CrWhy(int found) {
    return found >= N3CR_SPOTS ? 0 : found ? "another game version, or code not unpacked yet" : "code not unpacked yet";
}
// find(pattern): is it in the code exactly once? now(): ms. A spot that was seen once is not looked for again.
// giveUpMs: how long to wait when not one spot shows up. Returns how many spots were found; 0 = gave up.
static inline int N3CrWait(int (*find)(void*, const char*), uint32_t (*now)(void*), void (*pause)(void*, uint32_t), void* ctx, uint32_t giveUpMs) {
    int seen[N3CR_SPOTS] = {0};
    int found = 0;
    uint32_t first = 0;
    const uint32_t t0 = now(ctx);
    for (;;) {
        const int before = found;
        for (int i = 0; i < N3CR_SPOTS; ++i)
            if (!seen[i] && find(ctx, n3cr_spots[i])) seen[i] = 1, ++found;
        const uint32_t t = now(ctx);
        if (!before && found) first = t;
        if (N3CrReady(found, N3CR_SPOTS, t - first)) break;
        if (!found && t - t0 > giveUpMs) return 0;
        pause(ctx, N3CR_POLL_MS);
    }
    pause(ctx, N3CR_SETTLE_MS);
    return found;
}

#ifdef __cplusplus
namespace codeready {

constexpr uint32_t kGiveUpMs = N3CR_GIVE_UP_MS;
constexpr uint32_t kSettleMs = N3CR_SETTLE_MS;
constexpr uint32_t kPollMs = N3CR_POLL_MS;
constexpr int kSpotN = N3CR_SPOTS;
constexpr const char* kSpots[kSpotN] = {N3CR_SPOT_LOW, N3CR_SPOT_MID, N3CR_SPOT_HIGH};  // for a mod with a wait loop of its own (Engine Fix)
inline bool CodeReady(int found, int total, uint32_t msSinceFirst) { return N3CrReady(found, total, msSinceFirst) != 0; }

struct Result {
    int found;  // of kSpotN; 0 = gave up
    bool All() const { return found >= kSpotN; }
    const char* Why() const { return N3CrWhy(found); }
};

// N3CrWait with lambdas: find(pattern), now(), pause(ms)
template <class Find, class Now, class Pause>
Result Wait(Find find, Now now, Pause pause, uint32_t giveUpMs = kGiveUpMs) {
    struct Ctx {
        Find& find;
        Now& now;
        Pause& pause;
    } c{find, now, pause};
    return {N3CrWait([](void* p, const char* s) -> int { return static_cast<Ctx*>(p)->find(s) ? 1 : 0; },
                     [](void* p) -> uint32_t { return static_cast<Ctx*>(p)->now(); },
                     [](void* p, uint32_t ms) { static_cast<Ctx*>(p)->pause(ms); }, &c, giveUpMs)};
}

}  // namespace codeready
#endif
