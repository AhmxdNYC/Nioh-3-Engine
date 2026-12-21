// gimerge_test.h - test seam of gimerge (rewrite M5 F11); only tests/gimerge_harness.cpp calls it.
#pragma once
#include <cstddef>
#include <cstdint>

namespace gimerge {

// ---- test seam (harness only; never called by the mod) ----
struct TestApi {
    void (*registerPso)(void* pso, const uint8_t digest[16]);
    void (*createCbv)(uint64_t va, uint32_t size);              // as CreateConstantBufferView on this thread
    void (*mapRange)(uint64_t va, void* cpu, uint64_t size);    // as Map of an upload buffer
    void (*setMode)(int probe, int merge, int qualify);
    uint64_t (*counter)(int which);  // 0 merged, 1 replayed, 2 held, 3 pairs ok, 4 pairs bad, 5 reuse conflicts, 6 armed
};
const TestApi& Test();

}  // namespace gimerge
