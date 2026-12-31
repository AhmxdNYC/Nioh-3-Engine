// vrr_start_calc.h - when the variable-dt frame timing (VRR) runs. Pure: no Windows, no game. Used by vrr.cpp.
//   ready  = somebody paces the frames (the Present tool's key N3CTX_PRESENT_PACED, shared/abi/present_abi.h)
//   saved  = [Patches] VRR in EngineFix's ini, or the menu row flipped since
//   online = [Patches] VRROnline: 0 = forced off, 1 = forced on (online state ignored), -1 = auto (off while online)
#pragma once

namespace vrrstart {

// Both are needed: nobody paces the frames = stock timing whatever the ini says.
inline bool UserEnable(bool ready, bool saved) { return ready && saved; }

enum class Mode { NotReady, ForcedOff, ForcedOn, Watch };
inline Mode StartMode(bool ready, int online) {
    if (!ready) return Mode::NotReady;
    return online == 0 ? Mode::ForcedOff : online == 1 ? Mode::ForcedOn : Mode::Watch;
}
// The switch value at startup (before the first online poll).
inline bool StartEnable(bool ready, bool saved, int online) {
    return UserEnable(ready, saved) && StartMode(ready, online) != Mode::ForcedOff;
}

// Online guard (VRROnline = -1), one poll every 100 ms: off at the first online poll, back only after 5 s of clean polls
// (a flicker must not re-arm mid-session). "Back" restores the player's saved choice, never plain "on".
constexpr int kPollsToRearm = 50;
enum class Act { None, Suspend, Restore };
struct Guard {
    bool suspended = false;
    int clean = 0;
    Act Poll(bool online) {
        if (online) {
            clean = 0;
            if (suspended) return Act::None;
            suspended = true;
            return Act::Suspend;
        }
        if (!suspended || ++clean < kPollsToRearm) return Act::None;
        suspended = false;
        return Act::Restore;
    }
};

}  // namespace vrrstart
