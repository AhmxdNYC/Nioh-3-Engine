// ef_gameopt_test.cpp - src/ef_gameopt_calc.h: the addresses in the game's option functions, the values a row may pick, and the waits
// before a press and a save reach the game. The code bytes below are made up from the instruction shapes; no game file is needed.
#include <cstdio>
#include <vector>
#include "../src/ef_gameopt_calc.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)
using namespace gameopt;

struct Image {
    std::vector<uint8_t> b = std::vector<uint8_t>(0x4000, 0xCC);
    static constexpr uint32_t kFg = 0x100, kMul = 0x200, kFps = 0x300, kSave = 0x400, kTable = 0x3000, kDirty = 0x3800;
    void Put(uint32_t at, std::vector<uint8_t> v) { std::memcpy(&b[at], v.data(), v.size()); }
    void Rel(uint32_t at, uint32_t end, uint32_t to) { const int32_t d = (int32_t)(to - end); std::memcpy(&b[at], &d, 4); }
    uint32_t Slot(int i) const { return kTable + 4u * (uint32_t)i; }
    Image() {
        Put(kFg + 8, {0xE8}); Rel(kFg + 9, kFg + 0xD, 0x500);
        Put(kFg + 0x13, {0x89, 0x1D}); Rel(kFg + 0x15, kFg + 0x19, Slot(54));
        Put(kFg + 0x49, {0x89, 0x0D}); Rel(kFg + 0x4B, kFg + 0x4F, Slot(3));
        Put(kMul + 8, {0xE8}); Rel(kMul + 9, kMul + 0xD, 0x600);
        Put(kMul + 0x13, {0x89, 0x15}); Rel(kMul + 0x15, kMul + 0x19, Slot(55));
        Put(kFps + 0x2B, {0x44, 0x89, 0x0D}); Rel(kFps + 0x2E, kFps + 0x32, Slot(9));
        Put(kSave + 4, {0x80, 0x3D}); Rel(kSave + 6, kSave + 0xB, kDirty);
        Put(kSave + 0x22, {0xE8}); Rel(kSave + 0x23, kSave + 0x27, 0x700);
        Put(kSave + 0x27, {0xC6, 0x05}); Rel(kSave + 0x29, kSave + 0x2E, kDirty);
    }
    bool Ok(Sites& s) const { return Derive(b.data(), (uint32_t)b.size(), kFg, kMul, kFps, kSave, s); }
};

int main() {
    {
        Image i;
        Sites s;
        CHECK(i.Ok(s));
        CHECK(s.canFrameGen == 0x500 && s.canMulti == 0x600 && s.saveConfig == 0x700 && s.dirty == Image::kDirty);
        CHECK(s.slot[kFrameGen] == i.Slot(54) && s.slot[kMulti] == i.Slot(55) && s.slot[kVsync] == i.Slot(3) && s.slot[kFpsCap] == i.Slot(9));
        CHECK(!Derive(i.b.data(), (uint32_t)i.b.size(), 0, Image::kMul, Image::kFps, Image::kSave, s));             // not found by pattern
        CHECK(!Derive(i.b.data(), (uint32_t)i.b.size(), 0x3FF0, Image::kMul, Image::kFps, Image::kSave, s));        // would read past the end
        { Image j; j.b[Image::kFg + 0x13] = 0x90; CHECK(!j.Ok(s)); }
        { Image j; j.Rel(Image::kMul + 0x15, Image::kMul + 0x19, j.Slot(56)); CHECK(!j.Ok(s)); }                    // not one table any more
        { Image j; j.Rel(Image::kSave + 0x29, Image::kSave + 0x2E, Image::kDirty + 1); CHECK(!j.Ok(s)); }
    }
    {  // the row's order Off, FSR, DLSS, XeSS; an AMD card has no DLSS
        const int fg[] = {0, 2, 1, 3};
        const unsigned amd = 1 | 4 | 8, nv = 1 | 2 | 4 | 8, fsr = 1 | 4;
        CHECK(Next(fg, 4, amd, 0, 1) == 2 && Next(fg, 4, amd, 2, 1) == 3 && Next(fg, 4, amd, 3, 1) == 3 && Next(fg, 4, amd, 3, -1) == 2);
        CHECK(Next(fg, 4, nv, 2, 1) == 1 && Next(fg, 4, nv, 0, -1) == 0);
        CHECK(Next(fg, 4, fsr, 2, 1) == 2 && Next(fg, 4, fsr, 2, 0) == 0 && Next(fg, 4, fsr, 0, 0) == 2);  // A goes round
        CHECK(Next(fg, 4, 0, 2, 0) == 2);
    }
    CHECK(!Due(true, 1000, 400, 0) && Due(true, 1100, 400, 0));                 // the row has to rest
    CHECK(!Due(true, 5000, 1000, 3000) && Due(true, 5500, 1000, 3000) && Due(false, 5000, 1000, 4900));
    CHECK(SaveStep(9000, 0, false, true, false, false) == Save::Wait);
    CHECK(SaveStep(10999, 1000, false, true, false, false) == Save::Wait && SaveStep(11000, 1000, false, true, false, false) == Save::Now);
    CHECK(SaveStep(11000, 1000, true, true, false, false) == Save::Wait);       // another switch is on its way
    CHECK(SaveStep(11000, 1000, false, true, true, false) == Save::Later && SaveStep(11000, 1000, false, false, false, false) == Save::Later);
    CHECK(SaveStep(11000, 1000, false, true, false, true) == Save::Never);
    CHECK(!strcmp(Name(kFrameGen, 2), "FSR") && !strcmp(Name(kMulti, 2), "4X") && !Name(kVsync, 2) && !Name(kFrameGen, -1));
    printf(g_fail ? "ef_gameopt_test: %d FAILED\n" : "ef_gameopt_test: ok\n", g_fail);
    return g_fail ? 1 : 0;
}
