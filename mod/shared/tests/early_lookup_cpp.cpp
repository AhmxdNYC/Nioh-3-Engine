// early_lookup_cpp.cpp - a lookup made while the game code is still encrypted is not remembered as a miss (gamerva_impl.h, C++ mods)
#include <cstdint>
namespace gamerva::rvas {  // a table of its own, in the layout of every C++ mod's rvas_gen.h; made-up code bytes
constexpr uint32_t kBuildTimestamp = 0x6AA7C106, kBuildSizeOfImage = 0x52FB000;
enum Kind : uint8_t { kCode, kGlobal, kIat, kNone };
struct Def {
    uint32_t rva;
    Kind kind;
    const char* pattern;
    int16_t offset;
    uint32_t anchor;
    uint8_t dispOff, insnLen;
    int32_t addend;
    const char* iat;
};
constexpr Def kDefs[] = {
    {0x0800, kCode, "48 89 5C 24 18 57 48 83 EC 23 48 8B F9 0F B7 DA 48 8B 0D ?? ?? ?? ??", 0, 0, 0, 0, 0, ""},  // step 8
    {0x1000, kCode, "48 8B C4 48 89 58 11 55 56 57 41 54 41 55 41 56 41 57 48 8D A8 11", 0, 0, 0, 0, 0, ""},
    {0x2000, kCode, "48 83 EC 21 48 8B 0D ?? ?? ?? ?? 48 85 C9 74 1C 48 81 C1 90 15 E9", 11, 0, 0, 0, 0, ""},
    {0x3000, kCode, "40 53 48 83 EC 32 8B DA 45 33 C0 F0 0F B1 31 A8 01 74 2A 48 8B D9", 0, 0, 0, 0, 0, ""},
    {0x4000, kCode, "4C 8B 41 18 45 33 C9 49 8B C8 49 8B 40 08 EB 04 48 8B 40 10 44 38", 0, 0, 0, 0, 0, ""},
    {0x5000, kCode, "E8 ?? ?? ?? ?? 4C 8D 44 24 43 48 8B D3 48 8B CF E8 ?? ?? ?? ?? 33 DB", 5, 0, 0, 0, 0, ""},
    {0x6000, kCode, "41 0F B6 87 0D 01 17 19 84 C0 0F 84 ?? ?? ?? ?? 49 8B 87 B8 48 8B", 0, 0, 0, 0, 0, ""},
    {0x7000, kCode, "44 8B CA 45 8B D8 33 D2 33 C0 F0 0F B1 11 75 F3 48 83 C4 28 C3 CC", 0, 0, 0, 0, 0, ""},
    {0x8000, kCode, "49 8B 04 36 48 85 C0 74 42 48 8B 48 68 48 85 C9 74 39 4C 8B 05 7D", 0, 0, 0, 0, 0, ""},
};
constexpr int kCount = (int)(sizeof(kDefs) / sizeof(kDefs[0]));
#define GAMERVA_HAS_OLDER 1
constexpr Def kOlder[] = {
    {0x0800, kCode, "55 48 8B EC 48 83 EC 27 0F B7 DA 48 8B F9 E8 ?? ?? ?? ?? 48 8B 0D", 4, 0, 0, 0, 0, ""},
};
}  // namespace gamerva::rvas
#define GAMERVA_MOD_NAME "Test"
#include "../gamerva_impl.h"
#define LOOKUP(r) Grva(r)
#define VERIFY() (void)gamerva::Verify()
#define SCANS() (LONG) gamerva::g_scans.load()
#define COUNT gamerva::rvas::kCount
#define STEP 1
#define IS_CODE(i) (gamerva::rvas::kDefs[i].kind == gamerva::rvas::kCode)
#define PATTERN(i) gamerva::rvas::kDefs[i].pattern
#define OFFSET(i) gamerva::rvas::kDefs[i].offset
#define RVA(i) gamerva::rvas::kDefs[i].rva
#define OLDER_ROW 0
#define OLDER_PATTERN gamerva::rvas::kOlder[0].pattern
#define OLDER_OFFSET gamerva::rvas::kOlder[0].offset
static void Reset(uintptr_t b) {
    for (auto& c : gamerva::g_cache) c = 0;
    for (auto& m : gamerva::g_miss) m = 0;
    gamerva::g_settled = false;
    gamerva::g_sampleTick = 0;
    gamerva::g_sampleSince = 0;
    gamerva::g_sampleId = 0;
    gamerva::g_exec.clear();
    gamerva::Init(b, false, nullptr);
}
#define RESET(b) Reset(b)
#include "early_lookup_body.h"
int main() { return Body("early_lookup_cpp"); }
