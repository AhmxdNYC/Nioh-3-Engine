// occlmemo_harness.cpp - the memo table only (src/occlmemo_core.h). Not a game test.
#include <cstdio>
#include <cstring>

#include "../src/occlmemo_core.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); g_fail++; } } while (0)

static occlmemo::Key KeyAt(float x, float z) {
    occlmemo::Key k{};
    k.start[0] = x;
    k.start[1] = 1.f;
    k.start[2] = z;
    k.end[0] = x;
    k.end[1] = 0.f;
    k.end[2] = z + 4.f;
    k.flags0 = 0x11;
    k.flags1 = 0x22;
    k.param = 1.5f;
    k.mode = 1;
    return k;
}

static occlmemo::Finger Fin(uint32_t n, uint64_t ptr) {
    occlmemo::Finger f{};
    f.count = n;
    if (n && n <= occlmemo::kMaxHits) {
        f.ptrs[0] = ptr;
        f.a[0][0] = (uint8_t)ptr;
        f.b[0][1] = 7;
    }
    return f;
}

int main() {
    occlmemo::Slot slots[occlmemo::kSlots]{};
    occlmemo::Stats st{};
    const occlmemo::Key k = KeyAt(3.f, 9.f);
    const occlmemo::Finger a = Fin(2, 0xABC);
    CHECK(occlmemo::Store(slots, st, k, a) == occlmemo::Note::Miss);
    CHECK(st.miss == 1 && st.repeat == 0 && st.mismatch == 0);
    CHECK(occlmemo::Store(slots, st, k, a) == occlmemo::Note::Repeat);
    CHECK(st.repeat == 1);
    const occlmemo::Finger b = Fin(1, 0xDEF);
    CHECK(occlmemo::Store(slots, st, k, b) == occlmemo::Note::Mismatch);
    CHECK(st.mismatch == 1);
    CHECK(occlmemo::Store(slots, st, k, b) == occlmemo::Note::Repeat);
    CHECK(st.repeat == 2);

    occlmemo::Finger out{};
    CHECK(!occlmemo::LookupSkip(slots, k, 1, &out));
    CHECK(occlmemo::LookupSkip(slots, k, 0, &out));
    CHECK(out.count == 1 && out.ptrs[0] == 0xDEF);

    const occlmemo::Key other = KeyAt(8.f, 1.f);
    CHECK(occlmemo::Store(slots, st, other, a) == occlmemo::Note::Miss);
    CHECK(!occlmemo::LookupSkip(slots, other, 1, &out));

    occlmemo::Finger big{};
    big.count = 17;
    const uint64_t missBefore = st.miss;
    CHECK(occlmemo::Store(slots, st, k, big) == occlmemo::Note::Bad);
    CHECK(st.bad == 1 && st.miss == missBefore);
    CHECK(occlmemo::LookupSkip(slots, k, 0, &out) && out.count == 1);

    if (g_fail) {
        std::printf("%d FAILED\n", g_fail);
        return 1;
    }
    std::printf("ALL PASSED\n");
    return 0;
}
