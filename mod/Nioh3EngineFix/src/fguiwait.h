#pragma once
// FgUiWait (#170894, opt-in diagnostic, default 0). With in-game FSR frame generation the FSR FG proxy's Present
// (0x3774C24) starts with gameQueue->Wait(CompositionFence, framesSent) (call at 0x3774CCA, value = sc+0xFD8 read at
// entry): the game queue may not run anything after this Present until the presenter thread has composited the
// previous pair's REAL frame. The presenter submits that composite only after pacing the generated frame (QPC spin to
// prev present + half the frame interval), so the game's next frame waits on CPU pacing. Under Proton the wait is
// resolved in vkd3d's queue thread ("WAIT BEFORE SIGNAL"): Ally FG fight trace #167903 (qp167867), 174 s, 28.9 real
// fps: the game DIRECT queue thread sat blocked 258 ms/s (8.9 ms per real frame) until the presenter thread signalled;
// FG off has no such wait. The wait guards the single internal UI copy (sc+0xFA0, rewritten by copyUiResource 0x37755BC
// right after it) until the previous composite read it.
// sub = 2 makes the game queue wait for the composite one Present older (framesSent counts generated + real, 2 per
// Present), so it no longer waits on pacing. Cost: the UI copy for the newest frame may land while the previous real
// frame is still being composited (UI one frame early on that frame). Only valid with FgAsync = 0 (interpolation on the
// game queue keeps its inputs ordered); dllmain refuses it with FgAsync = 1.
#include <cstdint>

namespace fguiwait {

// CompositionFence value the game queue waits for. sub 0 = stock; never below 0 (0 is always reached).
inline uint64_t WaitValue(uint64_t framesSent, uint64_t sub) { return framesSent >= sub ? framesSent - sub : 0; }

// The patched site replaces `mov rax,[rcx]; call [rax+78h]` (ID3D12CommandQueue::Wait, vtable slot 15) with a call
// here: rcx = game queue, rdx = CompositionFence, r8 = framesSent, exactly as the stock call had them.
using WaitFn = long(__stdcall*)(void* queue, void* fence, uint64_t value);
inline long CallQueueWait(void* queue, void* fence, uint64_t framesSent, uint64_t sub) {
    void** vt = *reinterpret_cast<void***>(queue);
    return reinterpret_cast<WaitFn>(vt[15])(queue, fence, WaitValue(framesSent, sub));
}

}  // namespace fguiwait
