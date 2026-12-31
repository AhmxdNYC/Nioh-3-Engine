// fgopts.h - FSR frame generation: copy-job guard, one more queued frame, async compute, composite wait (FGC, FGQ, FGA, FGU).
#pragma once
#include "../ef_feature.h"

extern "C" {
void caveFgQueue();
// 1.7.44 FSR FG under Proton (notesg-proton-fix.md): FGC copy-job null guard, FGP FG pause switch
void caveFgcSrc();
void caveFgcDst();
}

namespace fgopts {

// [Patches] / [Tuning] values as resolved at start (tests/golden_config.cpp checks every field by name)
struct Settings {
    int fga = 0;  // #167320 FSR frame generation: FgAsync (frame interpolation on the FI proxy's async compute queue, not after the game frame on the game queue). Opt-in
    int fgu = 0;  // #170894 FSR frame generation: FgUiWait (game queue waits for the composite one Present older). Opt-in diagnostic, needs FgAsync 0
    int fgq = 1;  // #165005 FSR frame generation: FgQueue (extra real frames the game may queue). Default 1 since 1.8.72 (human #172592; was opt-in per #165815; Ally boss A/B #165789)
    // Legacy FrameGenToggle=3 retains only the independent Proton FGC crash guard.
    int fgc = 0, fgToggle = 0;
};
extern Settings set;

extern const ef::Feature kFGC, kFGQ, kFGA, kFGU;

long UiWait(void* queue, void* fence, uint64_t framesSent);  // body of the FGU1 call (dllmain.cpp caveFgUiWait)

}  // namespace fgopts
