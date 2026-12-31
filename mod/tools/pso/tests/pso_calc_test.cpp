// pso_calc_test.cpp - the Pso tool's pure parts (pso_calc.h) and the shared shader keys (common/pso_key_calc.h). No Windows.
#include "../pso_calc.h"
#include "../../../common/pso_key_calc.h"
#include <cstdio>
#include <cstring>
#include <vector>

static int g_fail = 0;
#define CHECK(c, msg)                                   \
    do {                                                \
        if (!(c)) { printf("FAIL %s\n", msg); ++g_fail; } \
    } while (0)

// A minimal DXBC container: header (32) + part offsets + parts.
static std::vector<uint8_t> Container(const char* prog, uint32_t ver, bool signedDigest, bool hash) {
    std::vector<uint8_t> b(32, 0);
    memcpy(b.data(), "DXBC", 4);
    if (signedDigest)
        for (int i = 0; i < 16; ++i) b[4 + i] = (uint8_t)(0x10 + i);
    const uint32_t parts = hash ? 2 : 1;
    memcpy(&b[28], &parts, 4);
    b.resize(32 + 4 * parts);
    auto addPart = [&](const char* fourcc, const std::vector<uint8_t>& body) {
        const uint32_t off = (uint32_t)b.size();
        b.insert(b.end(), fourcc, fourcc + 4);
        const uint32_t sz = (uint32_t)body.size();
        b.insert(b.end(), (const uint8_t*)&sz, (const uint8_t*)&sz + 4);
        b.insert(b.end(), body.begin(), body.end());
        return off;
    };
    std::vector<uint8_t> prg(16, 0);
    memcpy(prg.data(), &ver, 4);
    const uint32_t o0 = addPart(prog, prg);
    memcpy(&b[32], &o0, 4);
    if (hash) {
        std::vector<uint8_t> h(20, 0);
        for (int i = 0; i < 16; ++i) h[4 + i] = (uint8_t)(0xA0 + i);
        const uint32_t o1 = addPart("HASH", h);
        memcpy(&b[36], &o1, 4);
    }
    const uint32_t size = (uint32_t)b.size();
    memcpy(&b[24], &size, 4);
    return b;
}

int main() {
    // ---- keys ----
    {
        auto c = Container("SHEX", 5u << 16, true, false);
        psokey::BlobInfo bi;
        CHECK(psokey::ParseBlob(c.data(), c.size(), bi), "a signed SM5 cs parses");
        CHECK(bi.stage == 5 && !bi.dxil && !bi.key.fnv && !bi.hasHash && bi.size == c.size(), "stage cs, DXBC, digest key");
        char kn[40];
        psokey::KeyName(bi.key, kn);
        CHECK(!strcmp(kn, "101112131415161718191a1b1c1d1e1f"), "digest name = the 16 bytes after DXBC");
        psokey::Key k;
        CHECK(psokey::ParseKeyName(kn, strlen(kn), k) && k == bi.key, "name round-trips (char)");
        const wchar_t* wn = L"101112131415161718191A1B1C1D1E1F";
        CHECK(psokey::ParseKeyName(wn, wcslen(wn), k) && k == bi.key, "upper-case wide name parses to the same key");
        CHECK(!psokey::ParseKeyName("1011", 4, k) && !psokey::ParseKeyName("x0000000000000000", 17, k), "bad names refused");
    }
    {
        auto c = Container("DXIL", 0u << 16, false, true);
        psokey::BlobInfo bi;
        CHECK(psokey::ParseBlob(c.data(), c.size(), bi), "an unsigned DXIL ps parses");
        CHECK(bi.stage == 0 && bi.dxil && bi.key.fnv == 1 && bi.hasHash, "unsigned: FNV key, HASH part seen");
        char kn[40];
        psokey::KeyName(bi.key, kn);
        CHECK(kn[0] == 'f' && strlen(kn) == 17, "FNV name f + 16 hex");
        psokey::Key k;
        CHECK(psokey::ParseKeyName(kn, 17, k) && k == bi.key, "FNV name round-trips");
        CHECK(!strcmp(psokey::StageName(bi.stage), "ps") && !strcmp(psokey::StageName(99), "??"), "stage names");
    }
    {
        auto c = Container("SHEX", 5u << 16, true, false);
        psokey::BlobInfo bi;
        CHECK(!psokey::ParseBlob(c.data(), 20, bi), "short buffer refused");
        c[0] = 'X';
        CHECK(!psokey::ParseBlob(c.data(), c.size(), bi), "no DXBC magic refused");
        CHECK(psokey::StreamShaderType(1) && psokey::StreamShaderType(25) && !psokey::StreamShaderType(0) && !psokey::StreamShaderType(7),
              "stream shader subobject types");
    }
    // ---- pointer table ----
    {
        constexpr uint32_t kTab = 16;
        uintptr_t tab[kTab] = {};
        auto key = [&](uint32_t i) { return tab[i]; };
        bool found = true;
        const int a = psocalc::PtrFind<kTab>(0x1000, key, found);
        CHECK(a >= 0 && !found, "empty table: a free slot");
        tab[a] = 0x1000;
        CHECK(psocalc::PtrFind<kTab>(0x1000, key, found) == a && found, "filed pointer is found in its slot");
        for (uint32_t i = 0; i < kTab; ++i) if (!tab[i]) tab[i] = 0x9990 + i * 16;
        CHECK(psocalc::PtrFind<kTab>(0x777770, key, found) == -1 && !found, "full table: -1");
    }
    // ---- set hash ----
    {
        uint8_t st[2] = {1, 0};
        uint64_t k[2][3] = {{1, 2, 0}, {3, 4, 0}};
        const uint64_t h1 = psocalc::SetHash(2, st, k);
        uint8_t st2[2] = {0, 1};
        uint64_t k2[2][3] = {{3, 4, 0}, {1, 2, 0}};
        CHECK(h1 == psocalc::SetHash(2, st, k), "set hash is stable");
        CHECK(h1 != psocalc::SetHash(2, st2, k2), "set hash depends on the order");
        CHECK(h1 != psocalc::SetHash(1, st, k), "set hash depends on the count");
    }
    // ---- observer order ----
    {
        int orders[5] = {10, 20, 20, 40};
        auto at = [&](int i) { return orders[i]; };
        CHECK(psocalc::InsertAt(4, 50, at) == 4, "highest order goes last");
        CHECK(psocalc::InsertAt(4, 20, at) == 3, "a tie goes after the earlier registrations");
        CHECK(psocalc::InsertAt(4, 5, at) == 0, "lowest order goes first");
        CHECK(psocalc::InsertAt(0, 5, at) == 0, "empty list");
    }
    // ---- routes ----
    {
        psocalc::Routes r;
        CHECK(psocalc::RouteSet(r, "ColorFilters", true) == 1, "first route on");
        CHECK(psocalc::RouteSet(r, "colorfilters", true) == 1, "same owner (any case) is one route");
        CHECK(psocalc::RouteSet(r, "EngineFix", true) == 2, "second owner on");
        CHECK(psocalc::RouteSet(r, "COLORFILTERS", false) == 1, "one off, the other stays");
        CHECK(psocalc::RouteSet(r, "EngineFix", false) == 0, "all off");
        CHECK(psocalc::RouteSet(r, "", true) == -1 && psocalc::RouteSet(r, nullptr, true) == -1, "no owner refused");
        for (int i = 0; i < psocalc::kRouteMax; ++i) {
            char n[8];
            snprintf(n, sizeof n, "o%d", i);
            psocalc::RouteSet(r, n, false);
        }
        CHECK(psocalc::RouteSet(r, "onemore", true) == -1, "a full route table refuses a new owner");
    }
    // ---- pick ----
    {
        CHECK(psocalc::Pick(1, 2, 1, 1) == 2 && psocalc::Pick(1, 2, 0, 1) == 1, "pol 1: twin while the gate is on");
        CHECK(psocalc::Pick(1, 2, 0, 0) == 2 && psocalc::Pick(1, 2, 7, 0) == 1, "pol 0: twin while the gate is off");
        CHECK(psocalc::Pick(1, 0, 1, 1) == 1, "no twin yet: the game's PSO");
    }
    printf("pso_calc_test: %s (%d failed)\n", g_fail ? "FAIL" : "OK", g_fail);
    return g_fail ? 1 : 0;
}
