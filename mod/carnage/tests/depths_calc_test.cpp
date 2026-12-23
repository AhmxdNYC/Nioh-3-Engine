// depths_calc_test.cpp - 'Depths: all floor bosses' (depths_calc.h): the pool, the pick, the struct, the caller scan, when it may act.
// The spawn table is built like the game's: the 55 pool rows of 3.00.02 after rows the game's own filter rejects.
#include <stdio.h>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "../depths_calc.h"

static int g_n = 0, g_bad = 0;
#define CHECK(c, what) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL %s (line %d)\n", what, __LINE__); } } while (0)

static void Row(std::vector<uint8_t>& t, uint32_t chr, uint16_t key, uint8_t f12, uint8_t f13, uint8_t cls) {
    uint8_t r[carn::kSpawnRow] = {};
    const uint32_t w = 0x11223344;
    memcpy(r + 4, &chr, 4); memcpy(r + 8, &w, 4); memcpy(r + 0x10, &key, 2);
    r[0x12] = f12; r[0x13] = f13; r[0x16] = cls;
    t.insert(t.end(), r, r + sizeof r);
}

int main() {
    using namespace carn;
    std::vector<uint8_t> t;
    Row(t, 0x7F4E0, 0x940A, 0, 0, 0);     // a soldier
    Row(t, 0xC9D7F, 0x8DB6, 7, 0, 5);     // a duelist: class 5
    Row(t, 0x12345, 0x1111, 3, 1, 6);     // class 6 without bit 4
    Row(t, 0, 0x2222, 4, 1, 6);           // no character
    const int first = (int)(t.size() / kSpawnRow);
    uint32_t chr = 0x1000;
    for (const BossName& n : kBossNames) Row(t, chr++, n.key, 7, 1, 6);
    const uint32_t n = (uint32_t)(t.size() / kSpawnRow);
    PoolPick p = PickBoss(t.data(), n, 0x123456);
    CHECK(p.rows == 55 && p.bosses == 50, "55 rows, 50 bosses");
    std::map<std::string, int> per;
    std::set<int> rows;
    const int N = 200000;
    bool inPool = true, steady = true;
    for (int i = 0; i < N; ++i) {
        const uint32_t seed = ((uint32_t)i * 2654435761u) & 0x0FFFFFFFu;
        const PoolPick q = PickBoss(t.data(), n, seed);
        if (q.row < first) { inPool = false; break; }
        if (i < 200) steady = steady && PickBoss(t.data(), n, seed).row == q.row;
        per[BossOf(RowKey(t.data() + (size_t)q.row * kSpawnRow))]++;
        rows.insert(q.row);
    }
    CHECK(inPool, "never a row the game rejects");
    CHECK(steady, "the same seed gives the same boss");
    CHECK(per.size() == 50 && rows.size() == 55, "every boss and every row can come");
    bool even = true;
    for (auto& kv : per) even = even && kv.second > N / 50 * 85 / 100 && kv.second < N / 50 * 115 / 100;
    CHECK(even, "each boss as likely as the next, also one with three rows");
    Row(t, 0x99999, 0xBEEF, 4, 1, 7);
    Row(t, 0x99999, 0xBEF0, 4, 1, 7);
    Row(t, 0x99998, 0xBEF1, 4, 1, 7);
    p = PickBoss(t.data(), n + 3, 5);
    CHECK(p.rows == 58 && p.bosses == 52, "unknown keys: one boss per character");
    CHECK(PickBoss(nullptr, 10, 1).row == -1 && PickBoss(t.data(), 0, 1).row == -1 && PickBoss(t.data(), 5000, 1).row == -1, "no table / a silly count: no pick");
    CHECK(PickBoss(t.data(), (uint32_t)first, 1).row == -1 && PickBoss(t.data(), (uint32_t)first, 1).bosses == 0, "only rejected rows: no pick");
    { std::vector<uint8_t> big; for (int i = 0; i < 400; ++i) Row(big, 0x2000u + (uint32_t)i, (uint16_t)(0x100 + i), 4, 0, 7);
      const PoolPick q = PickBoss(big.data(), 400, 77); CHECK(q.rows == kMaxPool && q.row >= 0 && q.row < kMaxPool, "a bigger table than we keep"); }
    uint8_t out[12] = {0xAA, 0xAA, 0xAA, 0xAA, 0xBB, 0xBB, 0xBB, 0xBB, 0x6A, 0, 0xCC, 0xDD};
    FillBoss(out, t.data() + (size_t)first * kSpawnRow);
    uint32_t c, w;
    memcpy(&c, out, 4); memcpy(&w, out + 4, 4);
    CHECK(c == 0x1000 && w == 0x11223344 && out[8] == 0x6A && out[9] == 1 && out[10] == 0xCC && out[11] == 0xDD, "the struct as the game fills it, arena kept");
    // callers: two calls to fn, one elsewhere, one cut off at the end
    { uint8_t code[64]; memset(code, 0x90, sizeof code); const uintptr_t at = 0x140001000ull, fn = at + 0x500;
      const auto call = [&](int i, uintptr_t to) { const int32_t r = (int32_t)(to - (at + (uintptr_t)i + 5)); code[i] = 0xE8; if (i + 5 <= 64) memcpy(code + i + 1, &r, 4); };
      call(3, fn); call(20, fn + 1); call(40, fn); code[62] = 0xE8;
      uintptr_t o[2] = {};
      CHECK(CallersOf(code, sizeof code, at, fn, o, 2) == 2 && o[0] == at + 3 && o[1] == at + 40, "both callers");
      CHECK(CallersOf(code, sizeof code, at, fn, o, 1) == 2 && CallersOf(code, 4, at, fn, o, 2) == 0 && CallersOf(code, 0, at, fn, o, 2) == 0, "counts past the room, never reads past the end"); }
    // when: only a Depths floor, everything confirmed
    CHECK(SwapOk(2, true, true, true, true), "Depths, on, both DLCs, offline");
    CHECK(!SwapOk(1, true, true, true, true) && !SwapOk(0, true, true, true, true) && !SwapOk(3, true, true, true, true), "floors 1-20 stay the game's");
    CHECK(!SwapOk(2, false, true, true, true) && !SwapOk(2, true, false, true, true) && !SwapOk(2, true, true, false, true) && !SwapOk(2, true, true, true, false), "row off, mod off, no DLC, online: the game's boss");
    printf("depths_calc_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad ? 1 : 0;
}
