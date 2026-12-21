// depths_pool_test.cpp - human 2026-12-20: 'Depths: all floor bosses' pool / pick / fill (pure logic, offline).
// Builds a spawn table like the game's (0x1C rows): the 55 pool rows of 3.0.2 + rows the game's filter rejects.
#include "../../boss_rematch/depths_pool.h"
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

static int g_fail = 0, g_n = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static void Row(std::vector<uint8_t>& t, uint32_t chr, uint16_t key, uint8_t f12, uint8_t f13, uint8_t cls, uint32_t w2 = 0x11223344) {
    uint8_t r[dpool::kRowSize] = {};
    memcpy(r + 4, &chr, 4);
    memcpy(r + 8, &w2, 4);
    memcpy(r + 0x10, &key, 2);
    r[0x12] = f12;
    r[0x13] = f13;
    r[0x16] = cls;
    t.insert(t.end(), r, r + sizeof r);
}

int main() {
    std::vector<uint8_t> t;
    // rejected by the game's filter: soldiers (class 0), duelists (class 5), a class-6 row without flag bit 4
    Row(t, 0x7F4E0, 0x940A, 0x00, 0, 0);
    Row(t, 0xBD9D5, 0x6E97, 0x00, 0, 5);  // Yagyu Munenori: class 5, no bit 4
    Row(t, 0xC9D7F, 0x8DB6, 0x07, 0, 5);  // Fuma Kotaro: class 5
    Row(t, 0x12345, 0x1111, 0x03, 1, 6);  // class 6 but bit 4 clear
    const size_t firstPool = t.size() / dpool::kRowSize;
    uint32_t chr = 0x1000;
    for (const dpool::Name& n : dpool::kNames) Row(t, chr++, n.key, n.key == 0xE312 || n.key == 0xE31A ? 0x07 : 0x07, 1, 6);
    const uint32_t n = (uint32_t)(t.size() / dpool::kRowSize);

    // pool size: 55 rows, 50 bosses (Hiruko x3, Takeda / Yamagata / Onryoki x2)
    dpool::Pick p = dpool::PickFor(t.data(), n, 0x0123456);
    CHECK(p.rows == 55);
    CHECK(p.bosses == 50);
    CHECK(p.row >= (int)firstPool && p.row < (int)n);

    // deterministic: same seed -> same row
    for (uint32_t s = 1; s < 200; ++s) CHECK(dpool::PickFor(t.data(), n, s * 7919u).row == dpool::PickFor(t.data(), n, s * 7919u).row);

    // never a rejected row; every boss reachable; roughly even per boss
    std::map<std::string, int> per;
    std::set<int> rowsSeen;
    const int N = 200000;
    for (int i = 0; i < N; ++i) {
        const uint32_t seed = ((uint32_t)i * 2654435761u) & 0x0FFFFFFFu;
        const dpool::Pick q = dpool::PickFor(t.data(), n, seed);
        CHECK(q.row >= (int)firstPool);
        if (q.row < (int)firstPool) break;
        const uint8_t* r = t.data() + (size_t)q.row * dpool::kRowSize;
        uint16_t key;
        memcpy(&key, r + 0x10, 2);
        per[dpool::NameOf(key)]++;
        rowsSeen.insert(q.row);
    }
    CHECK(per.size() == 50);
    CHECK(rowsSeen.size() == 55);
    int lo = N, hi = 0;
    for (auto& kv : per) { lo = kv.second < lo ? kv.second : lo; hi = kv.second > hi ? kv.second : hi; }
    printf("per boss: min %d max %d (expected %d each)\n", lo, hi, N / 50);
    CHECK(lo > N / 50 * 85 / 100 && hi < N / 50 * 115 / 100);
    CHECK(per["Hiruko"] < N / 50 * 115 / 100);  // 3 rows, still 1 in 50

    // a key without a name counts as its own boss
    Row(t, 0x99999, 0xBEEF, 0x04, 1, 7);
    p = dpool::PickFor(t.data(), n + 1, 5);
    CHECK(p.rows == 56 && p.bosses == 51);

    // empty / no table
    CHECK(dpool::PickFor(nullptr, 10, 1).row == -1);
    CHECK(dpool::PickFor(t.data(), 4, 1).row == -1);  // only rejected rows
    CHECK(dpool::PickFor(t.data(), 4, 1).bosses == 0);

    // Fill: char, row+8, keep the arena stage, flag = row+0x13 & 1
    uint8_t out[12] = {0xAA, 0xAA, 0xAA, 0xAA, 0xBB, 0xBB, 0xBB, 0xBB, 0x6A, 0x00, 0x00, 0x00};
    const uint8_t* r = t.data() + firstPool * dpool::kRowSize;
    dpool::Fill(out, r);
    uint32_t c, w;
    memcpy(&c, out, 4);
    memcpy(&w, out + 4, 4);
    CHECK(c == 0x1000);
    CHECK(w == 0x11223344);
    CHECK(out[8] == 0x6A);
    CHECK(out[9] == 1);
    CHECK(out[10] == 0 && out[11] == 0);

    printf("depths_pool_test: %d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}
