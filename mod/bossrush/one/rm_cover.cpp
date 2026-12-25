// rm_cover.cpp - the loading cover of a hosted start and the teleport's fast load.
#include "rm_cover.h"
#include "rm_say.h"
#include "rm_start.h"
#include "rm_rows.h"
#include "rm_attempt.h"
#include "rm_calls.h"
#include "rm_warp.h"
#include "rm_waves.h"
#include "rm_fight.h"
#include "rematch.h"

namespace addon {
namespace rematch {
namespace {
TfState g_tf;
}  // namespace
void TeleReset() { g_tf = TfState{}; }
// ---- ExecDirect parts (M12c #159939: split out of ExecDirect, same order, same text) ----
// ExecDirect (Fight now, Teleport): the TELEPORT fast load (#12444) for this row
void ExecDirectTeleportArm(int row, const Row& r, ULONGLONG t) {
    auto pick = [](const wchar_t* key, int setting) {  // our own key, else the Trips tool's
        const int v = IniInt(L"Rematch", key, -2);
        return v != -2 ? v : BrTripsSetting(setting);
    };
    g_tf.on = true;
    g_tf.row = row;
    g_tf.world = r.world;
    g_tf.t0 = t;
    g_tf.lsMs = pick(L"TeleportLoadingScreenEndMs", N3TRIPS_SET_LOADSCREEN_END_MS);
    g_tf.coverMs = pick(L"TeleportCoverReleaseMs", N3TRIPS_SET_COVER_RELEASE_MS);
    g_tf.gateMs = IniInt(L"Rematch", L"TeleportGateMs", 300);
    int st = -1;
    const int w = StageWorld(&st);
    Log("Rematch: TELEPORT fast load armed for %s (#12444): target world 0x%02X (now 0x%02X, stage %d), LoadingScreenEndMs %d, CoverReleaseMs %d, gate %d ms after landing",
        r.id, r.world & 0xFF, w & 0xFF, st, g_tf.lsMs, g_tf.coverMs, g_tf.gateMs);
}
namespace {
// Only presentation state is shared here. Never clear native attempt/recovery state.
SRWLOCK g_coverLock = SRWLOCK_INIT;
transition_cover::Model g_cover;
uint64_t g_coverNext=0, g_coverHostAt=0;
bool g_coverReadOk=false;
bool g_coverControl=false,g_coverAlgo=false,g_coverLife=false,g_coverPlayer=false;
uint64_t g_coverSampleAt=0;
bool CoverRead(void*,uint64_t address,void* out,size_t n){return Copy(out,address,n);}
static bool CoverRdAt(uint32_t v202Rva, void* out, size_t n, uint64_t* atOut = nullptr) {
    const uint32_t r = Grva(v202Rva);
    if (!r) return false;
    const uint64_t at = g_img.base + r;
    if (at < g_img.base || at + n > g_img.end || !Copy(out, at, n)) return false;
    if (atOut) *atOut = at;
    return true;
}
static uint64_t CoverRel32(uint64_t nextIp, const uint8_t* dispPtr) {
    int32_t d = 0;
    memcpy(&d, dispPtr, 4);
    return nextIp + (int64_t)d;
}
static bool CoverAnchorsDlc2() {
    // DLC2 / shifted-rel32 transition-cover anchor verification: checks every control/actor/life/player invariant
    // and extracts runtime globals/field offsets into transition_native_read::g_layout.
    transition_native_read::Layout lay{};
    const uintptr_t cm = Site("g:CharMgr"), pt = Site("g:PlayerTab");
    if (!cm || !pt || cm < g_img.base || pt < g_img.base) return false;
    lay.charMgrGlobal = (uint64_t)(cm - g_img.base);
    lay.playerTabGlobal = (uint64_t)(pt - g_img.base);
    uint8_t b[256] = {};
    uint64_t at = 0;
    // a0: mov rcx, [rip + disp32] -> control manager global
    if (!CoverRdAt(0x23AB184, b, 7, &at) || b[0] != 0x48 || b[1] != 0x8B || b[2] != 0x0D) return false;
    const uint64_t ctrlPtr = CoverRel32(at + 7, b + 3);
    if (ctrlPtr < g_img.base || ctrlPtr + 8 > g_img.end) return false;
    lay.controlGlobal = ctrlPtr - g_img.base;
    // a1..a6 (exact instruction bytes unchanged on DLC2)
    static const uint8_t a1[] = {0xB2,0x48}, a2[] = {0xC6,0x40,0x01,0x01}, a3[] = {0xC6,0x40,0x01,0x00};
    static const uint8_t a4[] = {0x38,0x50,0x08}, a5[] = {0x89,0x41,0x34};
    static const uint8_t a6[] = {0x48,0x8B,0x81,0xB0,0x03,0x00,0x00,0x48,0x85,0xC0,0x74,0x14,0x48,0x8B,0x40,0x50};
    if (!CoverRdAt(0x23AB18B, b, sizeof(a1)) || memcmp(b, a1, sizeof(a1)) ||
        !CoverRdAt(0x9DC710, b, sizeof(a2)) || memcmp(b, a2, sizeof(a2)) ||
        !CoverRdAt(0x563F1C, b, sizeof(a3)) || memcmp(b, a3, sizeof(a3)) ||
        !CoverRdAt(0x19D37F0, b, sizeof(a4)) || memcmp(b, a4, sizeof(a4)) ||
        !CoverRdAt(0x705B5D, b, sizeof(a5)) || memcmp(b, a5, sizeof(a5)) ||
        !CoverRdAt(0x486BE0, b, sizeof(a6)) || memcmp(b, a6, sizeof(a6))) return false;
    // a7: test rax,rax; jz +0xB; cmp dword ptr [rax + algoActiveOff], 1; sete al; ret
    static const uint8_t a7p[] = {0x48,0x85,0xC0,0x74,0x0B,0x83,0xB8};
    static const uint8_t a7s[] = {0x01,0x0F,0x94,0xC0,0xC3};
    if (!CoverRdAt(0x486BF0, b, 16) || memcmp(b, a7p, sizeof(a7p)) || memcmp(b + 11, a7s, sizeof(a7s))) return false;
    memcpy(&lay.algoActiveOff, b + 7, 4);
    if (lay.algoActiveOff != 0x1574u && lay.algoActiveOff != 0x15A4u) return false;
    // l0: exact player-dead check
    static const uint8_t l0[] = {0x48,0x85,0xC0,0x74,0x15,0x48,0x8B,0x80,0xA0,0x03,0x00,0x00,0x48,0x85,0xC0,0x74,0x09,0x83,0x78,0x48,0x01,0x0F,0x94,0x44,0x24,0x20};
    if (!CoverRdAt(0x23A9110, b, sizeof(l0)) || memcmp(b, l0, sizeof(l0))) return false;
    // l1: call PlayerCharacterGet -> verify g:PlayerTab load and extract slot0 offset
    if (!CoverRdAt(0x23A910B, b, 5, &at) || b[0] != 0xE8) return false;
    const uint64_t getPlayerFn = CoverRel32(at + 5, b + 1);
    uint8_t fp[36] = {};
    if (getPlayerFn < g_img.base || getPlayerFn + sizeof(fp) > g_img.end || !Copy(fp, getPlayerFn, sizeof(fp))) return false;
    if (fp[0] != 0x48 || fp[1] != 0x8B || fp[2] != 0x15 || CoverRel32(getPlayerFn + 7, fp + 3) != (uint64_t)pt ||
        fp[7] != 0x33 || fp[8] != 0xC0 || fp[9] != 0x48 || fp[10] != 0x85 || fp[11] != 0xD2 ||
        fp[12] != 0x74 || fp[14] != 0x83 || fp[15] != 0xF9 || fp[16] != 0x03 || fp[17] != 0x77 ||
        fp[19] != 0x48 || fp[20] != 0x63 || fp[21] != 0xC1) return false;
    if (fp[22] == 0x48 && fp[23] == 0x8D && fp[24] == 0x0C && fp[25] == 0x40 &&
        fp[26] == 0x48 && fp[27] == 0x8B && fp[28] == 0x84 && fp[29] == 0xCA) {
        memcpy(&lay.playerSlot0Off, fp + 30, 4);
    } else if (fp[22] == 0x48 && fp[23] == 0x05 && fp[28] == 0x48 && fp[29] == 0x8D && fp[30] == 0x04 && fp[31] == 0x40) {
        uint32_t idx = 0; memcpy(&idx, fp + 24, 4); lay.playerSlot0Off = idx * 0x18u;
    } else return false;
    if (lay.playerSlot0Off != 0xCDu * 0x18u && lay.playerSlot0Off != 0x1360u) return false;
    // l2: native DEAD predicate (DLC2 outlines the vtable+0xC0 condition calls to a shared helper and the 0x930FE0 tail)
    static const uint8_t l2_0[] = {0x40,0x53,0x48,0x83,0xEC,0x20,0x48,0x8B,0x81,0xA0,0x03,0x00,0x00,0x48,0x8B,0xD9,0x48,0x85,0xC0,0x74,0x5E,0x83,0x78,0x48,0x01,0x74,0x60,
                                   0x48,0x8B,0x89,0xB0,0x03,0x00,0x00,0xBA,0x35,0x00,0x00,0x00,0xE8};
    static const uint8_t l2_1[] = {0x84,0xC0,0x75,0x43,0x48,0x8B,0x8B,0xB0,0x03,0x00,0x00,0xBA,0xB0,0x00,0x00,0x00,0xE8};
    static const uint8_t l2_2[] = {0x84,0xC0,0x75,0x1E,0x48,0x8B,0x8B,0xB0,0x03,0x00,0x00,0xBA,0x2C,0x00,0x00,0x00,0xE8};
    static const uint8_t l2_3[] = {0x84,0xC0,0x75,0x21,0x83,0xBB};
    static const uint8_t l2_4[] = {0x01,0x7D,0x18,0x8B,0x03,0x83,0xE0,0xF0,0x3D,0xE0,0x0F,0x93,0x00,0x0F,0x84};
    static const uint8_t l2_5[] = {0x32,0xC0,0x48,0x83,0xC4,0x20,0x5B,0xC3,0xB0,0x01,0xEB,0xF6};
    if (!CoverRdAt(0x4892A8, b, 127, &at) ||
        memcmp(b, l2_0, sizeof(l2_0)) || memcmp(b + 44, l2_1, sizeof(l2_1)) ||
        memcmp(b + 65, l2_2, sizeof(l2_2)) || memcmp(b + 86, l2_3, sizeof(l2_3)) ||
        memcmp(b + 96, l2_4, sizeof(l2_4)) || memcmp(b + 115, l2_5, sizeof(l2_5))) return false;
    memcpy(&lay.deadCountOff, b + 92, 4);
    if (lay.deadCountOff != 0x8D4u && lay.deadCountOff != 0x8E8u) return false;
    const uint64_t h0 = CoverRel32(at + 44, b + 40), h1 = CoverRel32(at + 65, b + 61), h2 = CoverRel32(at + 86, b + 82);
    if (h0 != h1 || h0 != h2 || h0 < g_img.base || h0 + 27 > g_img.end) return false;
    static const uint8_t hWant[] = {0x40,0x53,0x48,0x83,0xEC,0x20,0x48,0x8B,0x49,0x08,0x33,0xDB,0x48,0x85,0xC9,0x74,0x26,0x48,0x8B,0x01,0x4C,0x8B,0x80,0xC0,0x00,0x00,0x00};
    uint8_t hb[27] = {}, tb[26] = {};
    if (!Copy(hb, h0, sizeof(hb)) || memcmp(hb, hWant, sizeof(hWant))) return false;
    const uint64_t tail = CoverRel32(at + 115, b + 111);
    static const uint8_t t0[] = {0x48,0x8B,0x8B,0xB0,0x03,0x00,0x00,0x48,0x85,0xC9,0x0F,0x84};
    static const uint8_t t1[] = {0x3D,0x52,0x4E,0x00,0x00};
    if (tail < g_img.base || tail + sizeof(tb) > g_img.end || !Copy(tb, tail, sizeof(tb)) ||
        memcmp(tb, t0, sizeof(t0)) || tb[16] != 0xE8 || memcmp(tb + 21, t1, sizeof(t1))) return false;
    // l3, l8 (exact)
    static const uint8_t l3[] = {0x4C,0x8B,0x81,0xE8,0x00,0x00,0x00};
    static const uint8_t l8[] = {0x48,0x8B,0x41,0x08,0x48,0x85,0xC0,0x74,0x1C,0x48,0x8B,0x80,0xE8,0x00,0x00,0x00,0x48,0x85,0xC0,0x74,0x10,0x48,0x83,0x78,0x20,0x00,0x74,0x09,0x48,0x8B,0x40,0x20,0x0F,0xB7,0x40,0x0C,0xC3,0x33,0xC0,0xC3};
    if (!CoverRdAt(0x2E9934, b, sizeof(l3)) || memcmp(b, l3, sizeof(l3)) ||
        !CoverRdAt(0x47FBC8, b, sizeof(l8)) || memcmp(b, l8, sizeof(l8))) return false;
    // l4..l7: condition handlers (verify exact shifts/fields and linked jump targets)
    uint64_t l4At = 0, l5At = 0, l6At = 0, l7At = 0;
    static const uint8_t l4s[] = {0xA8,0x00,0x00,0x00,0x48,0xC1,0xE8,0x2E,0xE9};
    if (!CoverRdAt(0x2EA1A3, b, 16, &l4At) || b[0] != 0x48 || b[1] != 0x8B || (b[2] != 0x86 && b[2] != 0x87) || memcmp(b + 3, l4s, sizeof(l4s))) return false;
    const uint64_t epilogue = CoverRel32(l4At + 16, b + 12);
    static const uint8_t l7p[] = {0x48,0xC1,0xE8,0x08,0xE9};
    if (!CoverRdAt(0x2E9C95, b, 9, &l7At) || memcmp(b, l7p, sizeof(l7p)) || CoverRel32(l7At + 9, b + 5) != epilogue) return false;
    static const uint8_t l5p[] = {0x8B,0x43,0x18,0xE9};
    if (!CoverRdAt(0x2EA447, b, 8, &l5At) || memcmp(b, l5p, sizeof(l5p)) || CoverRel32(l5At + 8, b + 4) != l7At) return false;
    static const uint8_t l6a[] = {0x18,0x01,0x00,0x00,0x48,0x85,0xC0,0x0F,0x84};
    static const uint8_t l6b[] = {0x48,0x8B,0x40,0x20,0x8B,0x40,0x18,0xE9};
    if (!CoverRdAt(0x2EB1CB, b, 28, &l6At) || b[0] != 0x48 || b[1] != 0x8B || (b[2] != 0x86 && b[2] != 0x87) ||
        memcmp(b + 3, l6a, sizeof(l6a)) || memcmp(b + 16, l6b, sizeof(l6b)) || CoverRel32(l6At + 28, b + 24) != l7At) return false;
    // l9: case 0x2C (0x29 + 3 steps) jumps to l4At
    if (!CoverRdAt(0x2EA0FA, b, 37, &at) ||
        b[0] != 0x41 || b[1] != 0x83 || b[2] != 0xE9 || b[3] != 0x29 || b[4] != 0x0F || b[5] != 0x84 ||
        b[10] != 0x44 || b[11] != 0x2B || b[12] != 0xCE || b[13] != 0x0F || b[14] != 0x84 ||
        b[19] != 0x44 || b[20] != 0x2B || b[21] != 0xCE || b[22] != 0x0F || b[23] != 0x84 ||
        b[28] != 0x44 || b[29] != 0x2B || b[30] != 0xCE || b[31] != 0x0F || b[32] != 0x84 ||
        CoverRel32(at + 37, b + 33) != l4At) return false;
    // l10: case 0x35 (0x33 + 2 steps) jumps to l5At
    if (!CoverRdAt(0x2EA351, b, 28, &at) ||
        b[0] != 0x41 || b[1] != 0x83 || b[2] != 0xE9 || b[3] != 0x33 || b[4] != 0x0F || b[5] != 0x84 ||
        b[10] != 0x44 || b[11] != 0x2B || b[12] != 0xCE || b[13] != 0x0F || b[14] != 0x84 ||
        b[19] != 0x44 || b[20] != 0x2B || b[21] != 0xCE || b[22] != 0x0F || b[23] != 0x84 ||
        CoverRel32(at + 28, b + 24) != l5At) return false;
    // l11: case 0xB0 jumps to l6At
    static const uint8_t l11p[] = {0xB8,0xB0,0x00,0x00,0x00,0x44,0x3B,0xC8,0x0F,0x8F};
    if (!CoverRdAt(0x2EB152, b, 20, &at) || memcmp(b, l11p, sizeof(l11p)) ||
        b[14] != 0x0F || b[15] != 0x84 || CoverRel32(at + 20, b + 16) != l6At) return false;
    transition_native_read::g_layout = lay;
    Log("Rematch: CoverAnchors matched DLC2 layout (ctrl=+0x%llX algo=+0x%X dead=+0x%X pslot=+0x%X)",
        (unsigned long long)lay.controlGlobal, lay.algoActiveOff, lay.deadCountOff, lay.playerSlot0Off);
    return true;
}
bool CoverAnchors() {
    struct Anchor{uint32_t rva;const char* bytes;size_t n;};
    const Anchor anchors[]={
        {0x23AB184,"\x48\x8B\x0D\xCD\x0B\x21\x02",7},
        {0x23AB18B,"\xB2\x48",2},{0x9DC710,"\xC6\x40\x01\x01",4},
        {0x563F1C,"\xC6\x40\x01\x00",4},{0x19D37F0,"\x38\x50\x08",3},
        {0x705B5D,"\x89\x41\x34",3},
        {0x486BE0,"\x48\x8B\x81\xB0\x03\x00\x00\x48\x85\xC0\x74\x14\x48\x8B\x40\x50",16},
        {0x486BF0,"\x48\x85\xC0\x74\x0B\x83\xB8\x74\x15\x00\x00\x01\x0F\x94\xC0\xC3",16}};
    // Pin the native DEAD predicate, supported default condition dispatch and character-ID getter.
    const Anchor lifeAnchors[]={
        {0x23A9110,"\x48\x85\xC0\x74\x15\x48\x8B\x80\xA0\x03\x00\x00\x48\x85\xC0\x74\x09\x83\x78\x48\x01\x0F\x94\x44\x24\x20",26},
        {0x23A910B,"\xE8\x04\x18\xE6\xFD",5},
        {0x4892A8,"\x40\x53\x48\x83\xEC\x20\x48\x8B\x81\xA0\x03\x00\x00\x48\x8B\xD9\x48\x85\xC0\x0F\x84\xB6\x00\x00\x00\x83\x78\x48\x01\x0F\x84\xA8\x00\x00\x00\x48\x8B\x81\xB0\x03\x00\x00\x48\x8B\x48\x08\x48\x85\xC9\x74\x16\x48\x8B\x01\xBA\x35\x00\x00\x00\xFF\x90\xC0\x00\x00\x00\x84\xC0\x0F\x85\x86\x00\x00\x00\x48\x8B\x83\xB0\x03\x00\x00\x48\x8B\x48\x08\x48\x85\xC9\x74\x12\x48\x8B\x01\xBA\xB0\x00\x00\x00\xFF\x90\xC0\x00\x00\x00\x84\xC0\x75\x2B\x48\x8B\x83\xB0\x03\x00\x00\x48\x8B\x48\x08\x48\x85\xC9\x74\x12\x48\x8B\x01\xBA\x2C\x00\x00\x00\xFF\x90\xC0\x00\x00\x00\x84\xC0\x75\x3E\x83\xBB\xD4\x08\x00\x00\x01\x7D\x35\x8B\x03\x83\xE0\xF0\x3D\xE0\x0F\x93\x00\x75\x2D\x48\x8B\x8B\xB0\x03\x00\x00\x48\x85\xC9\x74\x21\xE8\x6D\x68\xFF\xFF\x3D\x52\x4E\x00\x00\x75\x15\xBA\xAB\x07\x00\x00\x48\x8B\xCB\xE8\xB1\x73\xDF\xFF\x84\xC0\x74\x04\xB0\x01\xEB\x02\x32\xC0\x48\x83\xC4\x20\x5B\xC3",215},
        {0x2E9934,"\x4C\x8B\x81\xE8\x00\x00\x00",7},
        {0x2EA1A3,"\x48\x8B\x86\xA8\x00\x00\x00\x48\xC1\xE8\x2E\xE9\x85\xF9\xFF\xFF",16},
        {0x2EA447,"\x8B\x43\x18\xE9\x46\xF8\xFF\xFF",8},
        {0x2EB1CB,"\x48\x8B\x86\x18\x01\x00\x00\x48\x85\xC0\x0F\x84\x9F\xEF\xFF\xFF\x48\x8B\x40\x20\x8B\x40\x18\xE9\xAE\xEA\xFF\xFF",28},
        {0x2E9C95,"\x48\xC1\xE8\x08\xE9\x9A\xFE\xFF\xFF",9},
        {0x47FBC8,"\x48\x8B\x41\x08\x48\x85\xC0\x74\x1C\x48\x8B\x80\xE8\x00\x00\x00\x48\x85\xC0\x74\x10\x48\x83\x78\x20\x00\x74\x09\x48\x8B\x40\x20\x0F\xB7\x40\x0C\xC3\x33\xC0\xC3",40},
        {0x2EA0FA,"\x41\x83\xE9\x28\x0F\x84\x6F\x01\x00\x00\x45\x2B\xCE\x0F\x84\xE3\x00\x00\x00\x45\x2B\xCE\x0F\x84\xCF\x00\x00\x00\x45\x2B\xCE\x0F\x84\x94\x00\x00\x00\x45\x2B\xCE\x74\x7F",42},
        {0x2EA351,"\x41\x83\xE9\x32\x0F\x84\x10\x01\x00\x00\x45\x2B\xCE\x0F\x84\xFB\x00\x00\x00\x45\x2B\xCE\x0F\x84\xE2\x00\x00\x00\x45\x2B\xCE\x0F\x84\xD1\x00\x00\x00",37},
        {0x2EB152,"\x41\x81\xE9\xAC\x00\x00\x00\x0F\x84\xEB\x00\x00\x00\x45\x2B\xCE\x0F\x84\xCF\x00\x00\x00\x45\x2B\xCE\x0F\x84\x99\x00\x00\x00\x45\x2B\xCE\x74\x71\x45\x2B\xCE\x74\x50",41}};
    if(!g_img.base)return false;
    bool exact=true;
    for(const auto& a:lifeAnchors){char bytes[256];const uint32_t r=Grva(a.rva);const uint64_t at=g_img.base+r;
        if(!r||at<g_img.base||at+a.n>g_img.end||!Copy(bytes,at,a.n)||memcmp(bytes,a.bytes,a.n)){exact=false;break;}}
    if(exact)for(const auto& a:anchors){char bytes[16];const uint32_t r=Grva(a.rva);const uint64_t at=g_img.base+r;
        if(!r||at<g_img.base||at+a.n>g_img.end||!Copy(bytes,at,a.n)||memcmp(bytes,a.bytes,a.n)){exact=false;break;}}
    if(exact){transition_native_read::g_layout={};return true;}
    return CoverAnchorsDlc2();
}
}  // namespace
void CoverStart() {
    g_coverReadOk=CoverAnchors();
    Log("Rematch: transition readiness anchors %s",g_coverReadOk?"matched":"unavailable");
    if(!g_coverReadOk)PSkip_Off("BossRush","Rematch transition readiness anchors (loading cover)",nullptr);  // #163749
}
namespace {
struct CoverLock {
    bool held=TryAcquireSRWLockExclusive(&g_coverLock)!=FALSE;
    ~CoverLock(){if(held)ReleaseSRWLockExclusive(&g_coverLock);}
};
}  // namespace
bool CoverReady() { return g_coverReadOk; }
bool CoverBegin(int row,uint64_t* token) {
    CoverLock lock;if(!lock.held)return false;
    if(!g_coverReadOk)return false;
    const Row& r=Rows()[(size_t)row];
    if(r.missionId==0x1A5E && r.fightStart==5021112 && r.placement==5027806) {
        const Snap source=ReadSnap();
        if(!source.msOk || source.ms28==r.missionId) {
            Log("Rematch: covered dojo entry refused: leave the current dojo before starting a fresh encounter");
            return false;
        }
    }
    const bool started=g_cover.Begin(++g_coverNext,(uint32_t)row,r.missionId,r.fightStart,r.placement,Ms());
    if(started){g_coverHostAt=0;g_coverControl=g_coverAlgo=g_coverLife=g_coverPlayer=false;g_coverSampleAt=0;Log("Rematch: cover token=%llu phase=%u attempt=0 event=begin mission=0x%X start=%u placement=%u",g_cover.token,(unsigned)g_cover.phase,r.missionId,r.fightStart,r.placement);}
    if(started&&token)*token=g_cover.token;
    return started;
}
void CoverSaving(bool failed, ULONGLONG t) {
    static ULONGLONG last=0;
    const ULONGLONG gap=t-last;
    last=t;
    CoverLock lock;if(!lock.held||!g_cover.Active()||!g_cover.issued)return;
    if(failed)g_cover.End(transition_cover::Failed,"The game could not save first; nothing was started","The game could not save first. The boss fight was not started.");
    else if(gap<1000)g_cover.Wait(gap);
}
namespace {
// CoverTick helpers (split #164625)
static __forceinline bool CtStart(const Snap& s) {
    if(g_cover.phase==transition_cover::AwaitNative && !g_cover.issued) {
        Log("Rematch: cover token=%llu phase=%u attempt=0 event=present_ack",g_cover.token,(unsigned)g_cover.phase);
        if(RequestWord() || RequestPending()){g_cover.End(transition_cover::Failed,"Another request is pending; no transition request sent",g_cover.kNotStarted);return true;}
        // the menu this was picked in held the game until the cover came: its pause ends a moment later
        if((s.st[3]||s.st[4]) && Ms()-g_cover.requestedAt<2000)return true;
        if(const char* why=Gates(s,false)){
            static char say[120];snprintf(say,sizeof(say),"The boss fight was not started: %s.",why);
            g_cover.End(transition_cover::Failed,why,say);return true;
        }
        if(g_cover.PreplacedRoute() && (!s.msOk || s.ms28==g_cover.mission)) {
            g_cover.End(transition_cover::Failed,"Leave this dojo before starting another boss match","Leave this dojo before you start another boss fight.");return true;
        }
        if(g_cover.Issue(AttemptSeq()+1)){
            Log("Rematch: cover token=%llu phase=%u attempt=%llu event=native_post",g_cover.token,(unsigned)g_cover.phase,g_cover.attempt);
            Post(kReqFight,(int)g_cover.row,"presented hosted cover");
        }
    }
    return false;
}
}  // namespace
void CoverTick(const Snap& s, ULONGLONG) {
    CoverLock lock;if(!lock.held)return;
    // Tick's entry time can precede a concurrently accepted Present/Begin.
    // Sample after ownership of the cover state; genuine future stamps still fail.
    const ULONGLONG t=Ms();
    g_cover.Expire(t);
    if(g_cover.Active() && g_coverHostAt && (t<g_coverHostAt || t-g_coverHostAt>=1500))
        g_cover.End(transition_cover::Failed,"Cover renderer stale; native recovery remains owned");
    if(!g_cover.Active())return;
    if (CtStart(s)) return;
    if(g_cover.issued && Attempt().sequence==g_cover.attempt && FnNow()==kFnFail) {  // nothing left to wait for: show the game now, not at the limit
        g_cover.End(transition_cover::Failed,"Fight now failed; native recovery remains owned","This fight did not start. Leave it in the mod menu: Bosses, Boss Rush.");return;
    }
    const uint64_t playerBefore=PlayerChar();
    const auto player=transition_native_read::ReadPlayer(g_img.base,&CoverRead,nullptr);
    const auto control=transition_native_read::ReadControl(g_img.base,&CoverRead,nullptr);
    const auto actor=transition_native_read::ReadActor(g_img.base,g_cover.ActorPlacement(),&CoverRead,nullptr);
    const auto life=transition_native_read::ReadLife(g_img.base,g_cover.ActorPlacement(),actor,&CoverRead,nullptr);
    const Snap after=ReadSnap();
    const bool same=after.msOk&&s.msOk&&after.ms28==s.ms28&&after.ms14==s.ms14&&
        NativeGate(after)==nullptr&&after.player==s.player&&after.gm&&s.gm&&
        after.st[2]==s.st[2]&&after.st[3]==s.st[3]&&after.st[4]==s.st[4];
    const bool playerReady=player.known&&player.notDead&&player.live&&player.live==playerBefore&&player.live==PlayerChar();
    // A stable native DEAD result ends presentation immediately; missing/loading
    // player reads are not death, and this never cancels the native transaction.
    const bool playerKnown=player.known&&player.live&&player.live==playerBefore&&player.live==PlayerChar();
    g_cover.PlayerState(Attempt().sequence,
        g_coverReadOk&&same&&Attempt().evidence==aMatched&&Attempt().mission==g_cover.mission&&
        s.ms28==g_cover.mission&&s.ms14==g_cover.start,playerKnown,player.notDead);
    if(!g_cover.Active())return;
    const bool controlReady=g_coverReadOk&&same&&control.known&&control.clear&&playerReady;
    // Conservative passive inverse of the native DEAD predicate; unknown is not ready.
    const bool lifeReady=life.known&&life.notDead;
    const bool bossReady=g_coverReadOk&&same&&actor.known&&actor.present&&actor.algoReady&&lifeReady;
    g_coverPlayer=playerReady;g_coverControl=controlReady;g_coverAlgo=actor.known&&actor.present&&actor.algoReady;g_coverLife=lifeReady;g_coverSampleAt=t;
    if(!controlReady)g_cover.reason="Waiting for player control restrictions to clear";
    else if(!bossReady)g_cover.reason="Waiting for the requested boss to be ready";
    const bool hadPlacement=g_cover.placementEntry;
    g_cover.Observe(t,Attempt().sequence,Attempt().evidence==aMatched&&Attempt().mission==g_cover.mission,
        PhaseNow()==aQuarantined,NativeGate(s)==nullptr,
        s.msOk && s.ms28==g_cover.mission && s.ms14==g_cover.start,
        s.st[2]!=0,s.player,s.st[3]||s.st[4],fight::g_active!=0,controlReady,bossReady);
    if(!hadPlacement && g_cover.placementEntry)
        Log("Rematch: cover token=%llu attempt=%llu event=existing_actor mission=0x%X start=%u actor=%u",g_cover.token,g_cover.attempt,s.ms28,s.ms14,g_cover.observedPlacement);
}
void HkCoverCreate(uint64_t placement,uint64_t,uint64_t,uint64_t,const uint64_t*) {
    StagedBossSeen(placement);
    CoverLock lock;if(!lock.held)return;
    const Snap s=ReadSnap();
    if(s.msOk&&s.ms14==g_cover.start){
        const uint32_t before=g_cover.observedPlacement;
        g_cover.Entry(Attempt().sequence,s.ms28,(uint32_t)placement,false);
        if(g_cover.observedPlacement!=before)
            Log("Rematch: cover token=%llu attempt=%llu event=branch_actor mission=0x%X start=%u requested=%u actor=%u",g_cover.token,g_cover.attempt,s.ms28,s.ms14,g_cover.placement,g_cover.observedPlacement);
    }
}
void CoverFightBegan() {
    CoverLock lock; if(lock.held){const Snap s=ReadSnap();if(s.msOk&&s.ms14==g_cover.start)g_cover.Entry(Attempt().sequence,s.ms28,0,true);}
}
namespace {
// #12444 game thread: Teleport to arena fast load. Every load of the teleport (the mission load, then the load the boss gate starts) gets the
// lsfade treatment once the target world's stage streamer is ready (state 5) with a player: UiLoadingScreenEnd + BlackFadeIn after LoadingScreenEndMs.
// TfTick helpers (split #164464)
static __forceinline void TfWorldLog(const Snap& s, ULONGLONG t, int w, int stage) {
    if (w != g_tf.lastWorld || stage != g_tf.lastStage) {
        Log("Rematch: TELEPORT +%.1f s world 0x%02X stage %d (GAMESTATE[2] %u, player %d)", (double)(t - g_tf.t0) / 1000.0, w & 0xFF, stage, s.st[2], s.player ? 1 : 0);
        g_tf.lastWorld = w;
        g_tf.lastStage = stage;
    }
}
static __forceinline bool TfLoadEdge(const Snap& s, ULONGLONG t) {
    if (s.st[2] && !g_tf.inLoad) {
        g_tf.inLoad = true;
        g_tf.lsDone = false;
        g_tf.readyAt = 0;
        g_tf.loadAt = t;
        ++g_tf.loads;
        Log("Rematch: TELEPORT load #%d began +%.1f s", g_tf.loads, (double)(t - g_tf.t0) / 1000.0);
    } else if (!s.st[2] && g_tf.inLoad) {
        g_tf.inLoad = false;
        Log("Rematch: TELEPORT load #%d ended +%.1f s (%.1f s long%s)", g_tf.loads, (double)(t - g_tf.t0) / 1000.0, (double)(t - g_tf.loadAt) / 1000.0,
            g_tf.readyAt ? ", stage was ready before" : ", stage never ready inside it");
        return true;
    }
    return false;
}
static __forceinline void TfReadyLog(ULONGLONG t, bool ready, int w) {
    if (ready && !g_tf.readyAt) {
        g_tf.readyAt = t;
        Log("Rematch: TELEPORT load #%d ready +%.1f s (%.1f s into the load): world 0x%02X stage 5, player", g_tf.loads, (double)(t - g_tf.t0) / 1000.0,
            (double)(t - g_tf.loadAt) / 1000.0, w & 0xFF);
    }
}
static __forceinline void TfLsEnd(ULONGLONG t) {
    if (g_tf.lsMs >= 0 && !g_tf.lsDone && t - g_tf.readyAt >= (ULONGLONG)g_tf.lsMs) {
        g_tf.lsDone = true;
        const int rc = CallLoadingScreenEnd();
        Log("Rematch: TELEPORT LSEND load #%d +%.1f s: UiLoadingScreenEnd + BlackFadeIn(0, 30, 0) %s, %llu ms after ready (LoadingScreenEndMs %d)", g_tf.loads,
            (double)(t - g_tf.t0) / 1000.0, rc == 0 ? "called" : rc == 3 ? "skipped (game address not found on this build)" : "EXCEPTION", (unsigned long long)(t - g_tf.readyAt), g_tf.lsMs);
    }
}
}  // namespace
void TfTick(const Snap& s, ULONGLONG t) {
    if (!g_tf.on) return;
    const char* end = !FightOn() || StateNow() != kInReplay ? "the fight attempt ended"
                      : FnNow() == kFnPass                        ? "BossBattleMode started (Fight now PASS)"
                      : FnNow() == kFnFail                        ? "Fight now FAIL"
                      : t - g_tf.t0 > 300000                          ? "timeout 300 s"
                                                                      : nullptr;
    if (end && !(s.gm && s.st[2])) {
        Log("Rematch: TELEPORT fast load over +%.1f s: %s (%d loads)", (double)(t - g_tf.t0) / 1000.0, end, g_tf.loads);
        g_tf.on = false;
        return;
    }
    if (!s.gm) return;
    int stage = -1;
    const int w = StageWorld(&stage);
    TfWorldLog(s, t, w, stage);
    if (TfLoadEdge(s, t)) return;
    if (!g_tf.inLoad) return;
    const bool ready = s.player && stage == 5 && (g_tf.world < 0 || w == g_tf.world) && t - g_tf.loadAt >= 300;
    TfReadyLog(t, ready, w);
    if (!g_tf.readyAt) return;
    TfLsEnd(t);
    if (g_tf.coverMs >= 0 && t - g_tf.readyAt >= (ULONGLONG)g_tf.coverMs) {
        uint64_t gm = 0;
        if (Rd(at::GameMain(), gm) && gm) {
            __try {
                *(volatile uint8_t*)(gm + GameStateOff() + 2) = 0;
            } __except (EXCEPTION_EXECUTE_HANDLER) {
            }
            if (g_tf.covers++ < 3)
                Log("Rematch: TELEPORT COVER load #%d: GAMESTATE[2] cleared by hand %llu ms after ready (CoverReleaseMs %d)", g_tf.loads,
                    (unsigned long long)(t - g_tf.readyAt), g_tf.coverMs);
        }
    }
}

bool CoverSnapshot(CoverInfo& out) {
    CoverLock lock;if(!lock.held)return false;
    const uint64_t pump=LastTick();
    const uint64_t now=Ms();g_cover.Expire(now);
    if(g_cover.Active() && g_coverHostAt && (now<g_coverHostAt || now-g_coverHostAt>=1500))
        g_cover.End(transition_cover::Failed,"Cover renderer stale; native recovery remains owned");
    if(g_cover.Active() && g_cover.issued && (!pump || now<pump || now-pump>=1500))
        g_cover.End(transition_cover::Failed,"Native update owner stale; recovery remains owned");
    static uint64_t loggedToken=0;static uint32_t loggedPhase=0;
    if(loggedToken!=g_cover.token||loggedPhase!=(uint32_t)g_cover.phase){
        Log("Rematch: cover token=%llu phase=%u attempt=%llu event=phase reason=%s",g_cover.token,(unsigned)g_cover.phase,g_cover.attempt,g_cover.reason);
        loggedToken=g_cover.token;loggedPhase=(uint32_t)g_cover.phase;
    }
    out={};out.token=g_cover.token;out.deadline=g_cover.deadline;out.phase=g_cover.phase;
    snprintf(out.reason,sizeof(out.reason),"%s",g_cover.say);  // shown to the player: plain words only
    return true;
}
void CoverPresented(uint64_t token) {
    CoverLock lock;if(!lock.held||token!=g_cover.token||!g_cover.Active())return;
    const uint64_t now=Ms();g_cover.Expire(now);if(!g_cover.Active())return;
    g_coverHostAt=now;g_cover.Presented(token,now); // renderer callback: bounded state only, no logging/file I/O
}
void CoverCancel(uint64_t token) { CoverLock lock;if(lock.held)g_cover.Cancel(token); }
// ---- pipe commands (remote.cpp thread) ----
// Command parts (#160041): each body moved verbatim; Command returns right after the call as before.
// "cover": the cover-session record (CoverLock held)
void CmdCover(char* reply, size_t n) {
    CoverLock lock;if(!lock.held){snprintf(reply,n,"error cover busy");return;}
    snprintf(reply,n,"token=%llu phase=%u attempt=%llu mission=0x%X start=%u placement=%u presented=%d issued=%d bossEntry=%d placementEntry=%d deadline=%llu control=%d algo=%d life=%d playerAlive=%d sample=%llu row=%s observedActor=%u reason=%s",
        g_cover.token,(unsigned)g_cover.phase,g_cover.attempt,g_cover.mission,g_cover.start,g_cover.placement,
        (int)g_cover.presented,(int)g_cover.issued,(int)g_cover.bossEntry,(int)g_cover.placementEntry,g_cover.deadline,(int)g_coverControl,(int)g_coverAlgo,(int)g_coverLife,(int)g_coverPlayer,g_coverSampleAt,g_cover.row<Rows().size()?Rows()[g_cover.row].id:"-",g_cover.observedPlacement,g_cover.reason);
}

// ---- what other files may read ----
const TfState& TeleLoad() { return g_tf; }
}  // namespace rematch
}  // namespace addon
