// replaycuts.h - cheaper work on the thread that turns the game's draw list into D3D12 calls (the command thread).
//
// GCV: for every compute dispatch the game asks the graphics card's fence four times how far the card is (GetCompletedValue), only
// to know whether a place in a ring is free again. Each time reads memory the card keeps writing: 0.36 ms per frame measured on a
// 7600X with the camera still. A fence only grows, so a value read earlier that already says "free" stays right: the caves keep the
// highest value per fence and ask the card only when that one does not free the place. Every test comes out as in the game:
//   11AD18, 11A83D, 11B63A  `completed >= stamp`: the cave does the same test on the kept value, a "no" is always a fresh read.
//   11A754 + 11A782         the upload ring's allocator 118C38 takes the value. With an older value it hands out the same place or
//                           fails; before a failure counts, the card is asked and the allocator runs again.
// The game does the same itself for the draw calls (ctx+2510h), just not for compute.
// A kept fence holds one reference, so its address cannot come back as another fence.
#pragma once
#include "../ef_feature.h"

extern "C" {
void caveGcvA();
void caveGcvB();
void caveGcvD();
void caveGcvAlloc();
}

namespace replaycuts {

struct Settings {
    int gcv = 1;
};
extern Settings set;

using AllocFn = bool (*)(void* ring, uint64_t size, uint64_t stamp, uint64_t completed, void* out, uint64_t* needed);
extern AllocFn g_alloc;  // the game's 118C38

extern const ef::Feature kGCV;

}  // namespace replaycuts
