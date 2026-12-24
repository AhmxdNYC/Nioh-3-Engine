// depths_soak_test.cpp - human 2026-12-21 'Depths test boss' row - pool list, seed search per boss, check verdict (pure logic).
#include "../../boss_rematch/depths_pool.h"
#include "../../boss_rematch/depths_soak.h"
#include <cstdio>
#include <cstring>
#include <vector>

static int g_fail = 0, g_n = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static void Row(std::vector<uint8_t>& t, uint32_t chr, uint16_t key, uint8_t f12, uint8_t cls) {
    uint8_t r[dpool::kRowSize] = {};
    memcpy(r + 4, &chr, 4);
    memcpy(r + 0x10, &key, 2);
    r[0x12] = f12;
    r[0x13] = 1;
    r[0x16] = cls;
    t.insert(t.end(), r, r + sizeof r);
}

int main() {
    std::vector<uint8_t> t;
    Row(t, 0x7F4E0, 0x940A, 0x00, 0);  // soldier: not in the pool
    Row(t, 0xBD9D5, 0x6E97, 0x00, 5);  // duelist: not in the pool
    uint32_t chr = 0x1000;
    for (const dpool::Name& nm : dpool::kNames) Row(t, chr++, nm.key, 0x07, 6);
    Row(t, 0x99999, 0xEEEE, 0x07, 6);  // a key the name list does not know (a later patch): its own boss
    const uint32_t n = (uint32_t)(t.size() / dpool::kRowSize);

    dpool::Fam fam[96];
    const int nf = dpool::Families(t.data(), n, fam, 96);
    CHECK(nf == 51);  // 50 named bosses + the unknown key
    for (int a = 0; a < nf; ++a)
        for (int b = 0; b < a; ++b) CHECK(!(fam[a].name && fam[b].name && !strcmp(fam[a].name, fam[b].name)));

    // every boss gets a seed, and that seed's pick IS that boss (any of its rows)
    for (int k = 0; k < nf; ++k) {
        uint32_t c = 0;
        uint16_t key = 0;
        const uint32_t s = dpool::SeedFor(t.data(), n, fam[k], 0x1234567u + (uint32_t)k, 20000, &c, &key);
        CHECK(s != 0);
        CHECK((s & 0x0FFFFFFFu) == s && (s & 0xFFFF) != 0);
        dpool::Fam got;
        uint32_t c2 = 0;
        uint16_t k2 = 0;
        CHECK(dpool::PickFam(t.data(), n, s, got, c2, k2));
        CHECK(dpool::SameFam(fam[k], got.name, got.chr));
        CHECK(c2 == c && k2 == key);
        if (fam[k].name) CHECK(dpool::NameOf(key) && !strcmp(dpool::NameOf(key), fam[k].name));
        else CHECK(c == 0x99999);
    }
    // an empty / rejected-only table: no families, no seed
    std::vector<uint8_t> bad;
    Row(bad, 0x1, 0x940A, 0x00, 0);
    CHECK(dpool::Families(bad.data(), 1, fam, 96) == 0);
    CHECK(dpool::SeedFor(bad.data(), 1, dpool::Fam{"Nue", 0}, 1, 100) == 0);

    // floors: always Depths 21..100
    for (int i = 0; i < 500; ++i) CHECK(dsoak::Floor(i) >= 21 && dsoak::Floor(i) <= 100);

    // verdict
    uint32_t seen[16] = {};
    dsoak::Obs o;
    o.swapped = 1;
    o.found = 1;
    o.got = 7;
    for (int i = 0; i < 32; ++i) dsoak::Add(o, 5000, 100.f - (float)(i % 3), 900.f, i < 10 ? 0x10u : 0x20u, seen, 16, 1);
    CHECK(o.acts == 2 && o.samples == 32);
    CHECK(dsoak::Verdict(7, o) == nullptr);
    CHECK(dsoak::Verdict(8, o) != nullptr);  // a different boss
    { dsoak::Obs b = o; b.swapped = 0; CHECK(dsoak::Verdict(7, b) && strstr(dsoak::Verdict(7, b), "hook")); }
    { dsoak::Obs b = o; b.found = 0; CHECK(dsoak::Verdict(7, b) && strstr(dsoak::Verdict(7, b), "no boss")); }
    { dsoak::Obs b = o; b.yMin = b.y0 - 5000.f; CHECK(dsoak::Verdict(7, b) && strstr(dsoak::Verdict(7, b), "fell")); }
    { dsoak::Obs b = o; b.dist = 20000.f; CHECK(dsoak::Verdict(7, b) && strstr(dsoak::Verdict(7, b), "far")); }
    { dsoak::Obs b = o; b.acts = 1; CHECK(dsoak::Verdict(7, b) && strstr(dsoak::Verdict(7, b), "AI")); }
    { dsoak::Obs b = o; b.hp = 0; CHECK(dsoak::Verdict(7, b) && strstr(dsoak::Verdict(7, b), "HP")); }
    { dsoak::Obs b = o; b.playerOk = 0; CHECK(dsoak::Verdict(7, b) && strstr(dsoak::Verdict(7, b), "player")); }
    { dsoak::Obs b; uint32_t sn[16] = {}; dsoak::Add(b, 1, 0.f, 0.f, 0xFFFFFFFFu, sn, 16, 1); CHECK(b.acts == 0); }

    printf("depths_soak_test: %d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}
