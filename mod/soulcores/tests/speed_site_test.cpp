// speed_site_test.cpp - ComputeMotionSpeed 134E68 hooked by both the Combat tool (its head) and Soul Cores (the calls to it), in both load
// orders, on a fake game image: the real pattern resolver (sc_gamerva.cpp, unknown build), the real head hook (hookchain.h HcChainHead over
// 7 bytes, as combat_speed.h) and speed_site.h. Every caller must get game speed x Combat x Soul Cores.
#include <cstdio>
#include <cstdlib>

#include "../speed_site.h"
#include "../../shared/gamerva.h"

static int g_fail;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

typedef float (*SpeedFn)(uint64_t, uint8_t, uint8_t);
constexpr uint32_t kSize = 0x10000, kText = 0x1000, kFn = 0x2340, kCalls = 0x3000, kThunk = 0x8000, kPdata = 0xF000;
constexpr int kN = 14;
static uint8_t* g_img;
static SpeedFn g_combatOrig, g_scOrig;
static float CombatDetour(uint64_t c, uint8_t l, uint8_t f) { return g_combatOrig(c, l, f) * 3.f; }
static float SoulDetour(uint64_t c, uint8_t l, uint8_t f) { return g_scOrig(c, l, f) * 8.f; }
static void Log(const char*, ...) {}

static void AbsJump(uint8_t* at, const void* to) {
    const uint8_t j[6] = {0xFF, 0x25, 0, 0, 0, 0};
    memcpy(at, j, 6); memcpy(at + 6, &to, 8);
}
static void Image() {  // PE header, the speed function (stock prologue, returns 2.0), kN callers
    g_img = (uint8_t*)VirtualAlloc(nullptr, kSize, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!g_img) exit(2);
    auto* dos = (IMAGE_DOS_HEADER*)g_img; dos->e_magic = IMAGE_DOS_SIGNATURE; dos->e_lfanew = 0x80;
    auto* nt = (IMAGE_NT_HEADERS64*)(g_img + 0x80);
    nt->Signature = IMAGE_NT_SIGNATURE; nt->FileHeader.NumberOfSections = 1; nt->FileHeader.TimeDateStamp = 0x6B200000;
    nt->FileHeader.SizeOfOptionalHeader = sizeof nt->OptionalHeader; nt->OptionalHeader.SizeOfImage = kSize;
    auto* s = IMAGE_FIRST_SECTION(nt); s->VirtualAddress = kText; s->Misc.VirtualSize = kPdata - kText;
    s->Characteristics = IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_READ;
    uint8_t* p = g_img + kFn;
    memcpy(p, speedsite::kStock, speedsite::kLen); p += speedsite::kLen;
    static const uint8_t end[] = {0xB8, 0, 0, 0, 0x40, 0x66, 0x0F, 0x6E, 0xC0,  // mov eax,2.0f ; movd xmm0,eax
        0x0F, 0x28, 0x74, 0x24, 0x30, 0x48, 0x8B, 0x5C, 0x24, 0x60, 0x48, 0x8B, 0x6C, 0x24, 0x68, 0x48, 0x8B, 0x74, 0x24, 0x70, 0x48, 0x8B, 0x7C, 0x24, 0x78,
        0x48, 0x83, 0xC4, 0x40, 0x41, 0x5F, 0x41, 0x5E, 0x41, 0x5C, 0xC3};
    memcpy(p, end, sizeof end);
    for (int i = 0; i < kN; ++i) {  // sub rsp,28h ; call fn ; add rsp,28h ; ret
        uint8_t* c = g_img + kCalls + i * 32;
        const uint8_t a[4] = {0x48, 0x83, 0xEC, 0x28}, z[5] = {0x48, 0x83, 0xC4, 0x28, 0xC3};
        memcpy(c, a, 4); HcRel32(c + 4, (uintptr_t)g_img + kFn, 0xE8, c + 4); memcpy(c + 9, z, 5);
    }
    static RUNTIME_FUNCTION rf[4]; static int k;  // one .pdata function over the callers
    rf[k] = {}; rf[k].BeginAddress = kCalls; rf[k].EndAddress = kCalls + kN * 32; rf[k].UnwindData = kPdata;
    g_img[kPdata] = 1;
    RtlAddFunctionTable(&rf[k++], 1, (DWORD64)g_img);
}
static void Back(void*, const uint8_t* head, int chained, uintptr_t prev) {
    uint8_t* t = g_img + kThunk + 64;
    g_combatOrig = (SpeedFn)t;
    if (!chained) { memcpy(t, head, 7); t += 7; prev = (uintptr_t)g_img + kFn + 7; }
    AbsJump(t, (void*)prev);
}
static void CombatHook() {  // the Combat tool's install
    AbsJump(g_img + kThunk, (void*)&CombatDetour);
    int chained = 0; uintptr_t prev = 0;
    CHECK(HcChainHead(g_img + kFn, speedsite::kStock, 7, (uintptr_t)g_img + kThunk, Back, nullptr, &chained, &prev) == HC_OK && !chained);
}
static bool SoulCoresHook() {  // FormsInit + FastThrowInstall
    gamerva::ResolveAs(0x134E68, speedsite::kHeadlessPattern);
    const uint32_t rva = Grva(0x134E68);
    CHECK(rva == kFn);
    if (rva != kFn || !speedsite::IsSpeedFn(g_img + rva, g_img + rva)) return false;
    const std::vector<uint32_t> sites = speedsite::Callers((uint64_t)g_img, rva);
    CHECK(sites.size() == (size_t)kN);
    g_scOrig = (SpeedFn)(g_img + rva);
    AbsJump(g_img + kThunk + 128, (void*)&SoulDetour);
    for (uint32_t s : sites) HcRel32(g_img + s, (uintptr_t)g_img + kThunk + 128, 0xE8, g_img + s);
    return true;
}
static bool All(float want) {
    for (int i = 0; i < kN; ++i)
        if (((SpeedFn)(g_img + kCalls + i * 32))(0, 0, 0) != want) return false;
    return true;
}

int main(int argc, char** argv) {
    // one order per process: the resolver keeps its answers for the session
    if (argc < 2) {
        char me[MAX_PATH], cmd[MAX_PATH + 16]; GetModuleFileNameA(nullptr, me, MAX_PATH);
        int bad = 0;
        for (const char* o : {"combat", "soul"}) { snprintf(cmd, sizeof cmd, "\"\"%s\" %s\"", me, o); bad |= system(cmd); }
        return bad ? 1 : 0;
    }
    Image();
    gamerva::Init((uintptr_t)g_img, false, Log);
    CHECK(All(2.f));
    if (argv[1][0] == 'c') { CombatHook(); CHECK(All(6.f)); CHECK(SoulCoresHook()); }
    else { CHECK(SoulCoresHook()); CHECK(All(16.f)); CombatHook(); }
    CHECK(All(48.f));
    // what is not the speed function stays refused: code after the head that differs, a head that is no jump
    uint8_t b[speedsite::kLen]; memcpy(b, speedsite::kStock, sizeof b);
    CHECK(speedsite::IsSpeedFn(b, b));
    b[20] ^= 1; CHECK(!speedsite::IsSpeedFn(b, b)); b[20] ^= 1;
    b[0] = 0x90; CHECK(!speedsite::IsSpeedFn(b, b));
    printf("speed_site_test %s first: %s\n", argv[1], g_fail ? "FAILED" : "ok");
    return g_fail != 0;
}
