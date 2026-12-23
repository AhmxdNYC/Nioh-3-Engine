// rm_calls.cpp - the game functions Boss Rematch calls: replay menu, cleared check, mission request and return, Picture Scroll request.
#include "rm_calls.h"
#include "rm_start.h"

namespace addon {
namespace rematch {
namespace {
// ---- game calls (game thread only) ----
uint32_t ReplayMenuOff() {
    uint8_t b[7] = {};
    uint32_t disp = 0;
    // MenuOpenMissionReplay +0xE: mov rcx, [rax + disp32] (48 8B 88 <disp32>: 0x4E0 on v2.02, 0x500 on DLC2)
    if (at::OpenReplay() && Copy(b, at::OpenReplay() + 0xE, sizeof(b)) && b[0] == 0x48 && b[1] == 0x8B && b[2] == 0x88) {
        memcpy(&disp, b + 3, 4);
        if (disp >= 0x100u && disp <= 0x2000u) return disp;
    }
    return ReplayMenuSlotOff();
}
}  // namespace
int ReplayMenuBusy() {
    __try {
        const uint64_t mm = *(const volatile uint64_t*)at::MenuMgr();
        if (!mm) return -1;
        const uint64_t menu = *(const volatile uint64_t*)(mm + ReplayMenuOff());
        if (!menu) return -2;
        const uint64_t vt = *(const volatile uint64_t*)menu;
        if (vt < g_img.base || vt >= g_img.end) return -3;
        const uint64_t f48 = *(const volatile uint64_t*)(vt + 0x48);
        if (f48 < g_img.base || f48 >= g_img.end) return -3;
        return (((uint8_t(*)(uint64_t))f48)(menu) & 0xFF) != 0 ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -5;
    }
}
int CallOpenReplay() {
    const int busy = ReplayMenuBusy();
    if (busy < 0) return -busy;
    if (busy) return 4;
    if (!at::OpenReplay()) return 5;  // #anybuild: site not resolved on this build - no call
    __try {
        ((void (*)(uint64_t, uint32_t, uint8_t))at::OpenReplay())(0, 0, 6);
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 5;
    }
}
bool CallCleared(uint64_t db, uint32_t id, uint8_t& out) {
    if (!at::MissionCleared()) return false;  // #anybuild: site not resolved on this build - no call
    __try {
        out = (uint8_t)(((uint64_t(*)(uint64_t, uint32_t))at::MissionCleared())(db, id) & 0xFF);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
// start = 0: the mission's default start point (the shrine replay); else the start point the request carries in +0xC (Fight now)
int CallRequestById(uint16_t id, uint8_t slot, uint32_t start) {
    alignas(16) uint32_t p[8] = {0x101, 0x1000000, 0x10100, 0, 0, 0, 0, 0};  // movaps [r9] (2239660): 16-byte aligned
    if (!at::RequestById()) return 1;  // #anybuild: site not resolved on this build - no call
    __try {
        ((void (*)(uint32_t, uint8_t, uint32_t, const uint32_t*))at::RequestById())(id, slot, start, p);
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 1;
    }
}

// #12444 teleport fast load: the same two native calls Nioh3Training's [ArenaSwap] LoadingScreenEndMs (lsfade, #9182) makes for a cross-world Fight now
// (UiLoadingScreenEnd 3B1B6C closes the loading-screen widget; BlackFadeIn 345508(0, 30, 0) lifts the black fader that seq 0x12 would lift later). Game thread.
int CallLoadingScreenEnd() {
    if (!g_img.base) return 2;
    if (!Grva(0x3B1B6C) || !Grva(0x345508)) {  // TASK #194914: not on this build (g_img.base + 0 = PE header): neither call
        PSkip_Off("BossRematch", "Teleport LoadingScreenEnd (3B1B6C/345508)", "TeleportLoadingScreenEndMs");
        return 3;
    }
    __try {
        ((void (*)())(GameAt(Grva(0x3B1B6C))))();
        ((void (*)(uint32_t, float, float))(GameAt(Grva(0x345508))))(0, 30.0f, 0.0f);
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 1;
    }
}
int StageWorld(int* stage) {  // StageMgr [45B9E58]: +0x500 current world, +0x889 streamer state (5 = ready), as Nioh3Training CurWorld/StageState
    uint64_t sm = 0;
    uint8_t w = 0, st = 0;
    if (!g_img.base || !Rd(GameAt(Grva(0x45B9E58)), sm) || !sm || !Rd(sm + 0x500, w) || !Rd(sm + 0x889, st)) { *stage = -1; return -1; }
    *stage = st;
    return w;
}
// start 0 lets EmakiMissionRequest use the record it resolved, or the mission default (17000009) when the lookup misses.
// A nonzero start is kept even when the lookup misses (0x10DBED0: param_3 == 0 is the only path that substitutes the default).
int CallEmakiRequest(uint64_t ref, const uint8_t* key12, uint32_t start) {
    alignas(16) uint32_t p[8] = {0x101, 0x1000000, 0x10100, 0, 0, 0, 0, 0};  // movaps [params] (10DC0CD): 16-byte aligned
    alignas(16) uint8_t k[16] = {};
    memcpy(k, key12, 12);
    if (!at::EmakiRequest()) return 1;  // #anybuild: site not resolved on this build - no call
    __try {
        ((void (*)(uint64_t, const uint8_t*, uint32_t, const uint32_t*))at::EmakiRequest())(ref, k, start, p);
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 1;
    }
}

// pipe 'exit' (the self-test): leave the mission the way the mission menu's leave does
int CallReturn() {
    alignas(16) uint32_t p[8] = {0x101, 0x1000000, 0x10100, 0, 0, 0, 0, 0};  // 1BF7D68's defaults; movaps [rcx] at 2239757
    if (!at::RequestReturn()) return 1;  // #anybuild: site not resolved on this build - no call
    __try {
        ((void (*)(const uint32_t*, uint8_t))at::RequestReturn())(p, 1);
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 1;
    }
}
}  // namespace rematch
}  // namespace addon
