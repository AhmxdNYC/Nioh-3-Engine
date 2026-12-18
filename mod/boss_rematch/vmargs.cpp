// vmargs.cpp - Nioh3BossRematch: script-native arg reader (addon::VmArgs, declared in addon.h).
// Its own unit so offline harnesses that compile rematch.cpp (tests/ui_harness.cpp) link the real reader, not a stub (ops #158972).
#include "common/addon.h"

#include <cstdint>

namespace addon {
// Script-native args (ctx = the native's call context): value + type tag (1 int, 2 float, 3 bool, 4 object) of each arg,
// up to maxn. Returns nargs, -1 = unreadable. POD only, reads nothing else. (Was bosslog ReadVmArgs + rematch LessonVmArgs.)
int VmArgs(uint64_t ctx, uint32_t* val, uint16_t* ty, int maxn) {
    __try {
        const uint64_t vm = *(const uint64_t*)(ctx + 8);
        const uint64_t x = *(const uint64_t*)(vm + 8);
        const int nargs = *(const uint16_t*)(x + 0xA6);
        const uint64_t stk = *(const uint64_t*)(vm + 0x20);
        const int top = *(const uint16_t*)stk;
        const uint64_t arr = *(const uint64_t*)(vm + 0x18);
        if (nargs > 32 || top < nargs) return -1;
        const int base = top - nargs;
        for (int i = 0; i < nargs && i < maxn; ++i) {
            val[i] = *(const uint32_t*)(arr + (uint64_t)(base + i) * 8);
            ty[i] = *(const uint16_t*)(arr + (uint64_t)(base + i) * 8 + 4);
        }
        return nargs;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
}  // namespace addon
