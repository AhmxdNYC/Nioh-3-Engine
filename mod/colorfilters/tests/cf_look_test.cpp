// cf_look_test: the drawer's pure rules (cf_look_calc.h): when it arms, the grade it patches in (same values the old
// psoswap LookApply built from the "colorfilters" service), twin reuse, and the stream walk.
#include "../cf_look_calc.h"
#include <cstdio>
#include <vector>
using namespace cflook;
static int fails = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); ++fails; } } while (0)

// one pointer-aligned { type; inner } record
static void Put(std::vector<uint8_t>& s, uint32_t type, const void* inner, size_t isz, size_t ial) {
    size_t pos = s.size();
    s.resize(pos + 4);
    std::memcpy(s.data() + pos, &type, 4);
    size_t at = (s.size() + ial - 1) & ~(ial - 1);
    s.resize(at + isz);
    std::memcpy(s.data() + at, inner, isz);
    s.resize((s.size() + sizeof(void*) - 1) & ~(sizeof(void*) - 1));
}

int main() {
    // arming (regression #194439)
    colorgrade::Settings off;
    CHECK(!ShouldArm(0, off));
    CHECK(ShouldArm(1, off));
    colorgrade::Settings vivid; vivid.filter = colorgrade::kVivid;
    CHECK(ShouldArm(0, vivid));
    colorgrade::Settings sharpOnly; sharpOnly.sharpen = 30;
    CHECK(ShouldArm(0, sharpOnly));

    // grade: Off -> not on, neutral; Vivid + sharpen
    bool on = true;
    dxbcpatch::Grade g = PatchGrade(off, &on);
    CHECK(!on && g.sat == 1.0f && g.contrast == 1.0f && g.sharp == 0.0f);
    colorgrade::Settings v = vivid; v.sharpen = 50; v.saturation = 10;
    g = PatchGrade(v, &on);
    CHECK(on && g.sat > 1.37f && g.sat < 1.38f && g.contrast == 1.08f && g.black == 0.01f && g.sharp == 0.5f);
    colorgrade::Settings wild; wild.filter = 99; wild.sharpen = 500;  // sanitized like the service's sanitize()
    g = PatchGrade(wild, &on);
    CHECK(on && g.sharp == 1.0f);

    // twin reuse per grade
    dxbcpatch::Grade arr[3];
    arr[1].sat = 2.0f;
    dxbcpatch::Grade q; q.sat = 2.0f;
    CHECK(FindTwin(arr, 3, q) == 1);
    CHECK(FindTwin(arr, 3, dxbcpatch::Grade{}) == 0);
    q.sat = 3.0f;
    CHECK(FindTwin(arr, 3, q) == -1);
    CHECK(FindTwin(arr, 0, arr[0]) == -1);

    // stream walk: root sig, VS, PS, cached PSO
    std::vector<uint8_t> s;
    void* rs = (void*)0x1234;
    D3D12_SHADER_BYTECODE vs{(void*)0x10, 100}, ps{(void*)0x20, 200};
    D3D12_CACHED_PIPELINE_STATE cp{};
    Put(s, kSubRootSig, &rs, sizeof rs, alignof(void*));
    Put(s, 1, &vs, sizeof vs, alignof(D3D12_SHADER_BYTECODE));
    Put(s, kSubPs, &ps, sizeof ps, alignof(D3D12_SHADER_BYTECODE));
    Put(s, kSubCachedPso, &cp, sizeof cp, alignof(D3D12_CACHED_PIPELINE_STATE));
    const size_t psAt = FindPs(s.data(), s.size());
    CHECK(psAt != SIZE_MAX);
    if (psAt != SIZE_MAX) {
        D3D12_SHADER_BYTECODE got;
        std::memcpy(&got, s.data() + psAt, sizeof got);
        CHECK(got.pShaderBytecode == (void*)0x20 && got.BytecodeLength == 200);
    }
    int n = 0, shaders = 0;
    CHECK(WalkStream(s.data(), s.size(), [&](uint32_t t, size_t) { ++n; shaders += IsShaderSub(t); return true; }));
    CHECK(n == 4 && shaders == 2);
    // stop early -> false
    CHECK(!WalkStream(s.data(), s.size(), [&](uint32_t t, size_t) { return t != kSubPs; }));
    // no PS
    std::vector<uint8_t> s2;
    Put(s2, 1, &vs, sizeof vs, alignof(D3D12_SHADER_BYTECODE));
    CHECK(FindPs(s2.data(), s2.size()) == SIZE_MAX);
    // unknown subobject type / truncated -> not walkable
    std::vector<uint8_t> s3 = s;
    uint32_t bad = 200;
    std::memcpy(s3.data(), &bad, 4);
    CHECK(FindPs(s3.data(), s3.size()) == SIZE_MAX);
    CHECK(FindPs(s.data(), s.size() - 8) == SIZE_MAX);

    if (fails) { std::printf("cf_look_test: %d failure(s)\n", fails); return 1; }
    std::printf("cf_look_test: OK\n");
    return 0;
}
