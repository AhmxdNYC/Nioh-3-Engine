#include "screen.h"

#include <stdio.h>
#include <string.h>

#include "game.h"
#include "../shared/gamerva.h"
#include "logic.h"
#include "rt.h"
#include "../shared/pattern_skip.h"  // #163749

static const uintptr_t kMenuOpenA = 0x5A37D4;  /* UI screen open: [0x45C84A8+0x170] vfunc 0x100 && vfunc 0x48 */
static const uintptr_t kMenuOpenB = 0xD63C0;   /* UI screen open: vfunc 8 of [0x4758BA0] */
/* #65765: the shrine (Pray) menu's factory: mov r14,[menu manager] ... alloc 0x480 ... mov edx,<menu id> ; call menu ctor.
   The menu manager keeps every menu at [mgr + id*8]; the id and the manager global are read from this code at run time. */
static const uintptr_t kMenuShrineMake = 0x1125DB0;

/*
 * The two getters are the same ones EngineFix uses for "a game menu is open".
 */
static const uint8_t kMenuABytes[] = {
    0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x05, 0xC7, 0x4C, 0x02, 0x04, 0x48, 0x8B, 0x98, 0x70, 0x01,
    0x00, 0x00, 0x48, 0x85, 0xDB, 0x74, 0x1D, 0x48, 0x8B, 0x03, 0x48, 0x8B, 0xCB, 0xFF, 0x90, 0x00, 0x01, 0x00,
    0x00, 0x84, 0xC0, 0x74, 0x0D, 0x48, 0x8B, 0x03, 0x48, 0x8B, 0xCB, 0xFF, 0x50, 0x48, 0x84, 0xC0, 0x75, 0x08,
    0x32, 0xC0, 0x48, 0x83, 0xC4, 0x20, 0x5B, 0xC3, 0xB0, 0x01, 0xEB, 0xF6};
static const uint8_t kMenuBBytes[] = {0x48, 0x8B, 0x0D, 0xD9, 0x27, 0x68, 0x04, 0x48, 0x85, 0xC9, 0x74, 0x07,
                                      0x48, 0x8B, 0x01, 0x48, 0xFF, 0x60, 0x08, 0x32, 0xC0, 0xC3};
static int g_menuBytesOk = -1;
static int g_screenBad = 0;
static volatile int g_holdCam = 0;
static DWORD g_screenSince = 0;
static DWORD g_screenLast = 0;

static int g_screenFaults = 0;   /* faults in a row; the signal turns off only after kScreenFaultMax */
static int g_screenFaultLogs = 0;
enum { kScreenFaultMax = 40 };

static int CallGameBool(uint64_t fn) {
    __try {
        return reinterpret_cast<unsigned char (*)()>(fn)() != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (g_screenFaultLogs < 5) { ++g_screenFaultLogs; Log("game screen signal call faulted %08lX at +%llX (retrying)", GetExceptionCode(), (unsigned long long)fn); }
        if (++g_screenFaults >= kScreenFaultMax) g_screenBad = 1;
        return -1;
    }
}

/* 5A37D4 reads [G]+0x170 without a null check on G. G is still 0 just after the player appears (pc2 #65316),
   so read G and the screen object first and only call the getter when both exist. */
/* #65765 shrine menu: resolved once from the factory code; must use the same manager global as 5A37D4. */
static int g_shrineSt = -1;  /* -1 not tried, 0 off, 1 ready */
static uint64_t g_menuMgrG = 0;
static uint32_t g_shrineId = 0;
static uint8_t g_openSet[0x100];
static int g_openLogs = 0;
static int MenuAMatches(const uint8_t* a) {
    for (size_t i = 0; i < sizeof kMenuABytes; ++i) {
        if ((i >= 9 && i < 13) || (i >= 16 && i < 20)) continue;  // rip disp32 + manager slot offset (+0x170 v2.02, +0x190 DLC2)
        if (a[i] != kMenuABytes[i]) return 0;
    }
    uint32_t slotOff = 0;
    memcpy(&slotOff, a + 16, 4);
    return slotOff < 0x1000 && (slotOff & 7u) == 0;
}
static int MenuBMatches(const uint8_t* b) {
    for (size_t i = 0; i < sizeof kMenuBBytes; ++i) {
        if (i >= 3 && i < 7) continue;  // rip disp32
        if (b[i] != kMenuBBytes[i]) return 0;
    }
    return 1;
}
static void ShrineInit(uint64_t base, uint64_t fa) {
    uint8_t b[0x66];
    int32_t disp = 0;
    uint64_t g = 0, ga = 0;
    uint32_t id = 0;
    const uint32_t fRva = Grva(kMenuShrineMake);
    const uint64_t f = base + Grva(kMenuShrineMake);
    g_shrineSt = 0;
    if (!fRva || !Rd((uintptr_t)f, b, sizeof b) || !ShrineIdFromCode(b, f, &g, &id)) { Log("shrine menu signal: factory code not recognised, shrine keeps the camera offsets"); PSkip_Off("CamKiProbe", "shrine menu signal", nullptr); return; }  // #163749
    if (!Rd((uintptr_t)(fa + 9), &disp, sizeof disp)) return;
    ga = fa + 13 + (int64_t)disp;
    if (g && g != ga) { Log("shrine menu signal: menu manager differs (+%llX vs +%llX), off", (unsigned long long)(g - base), (unsigned long long)(ga - base)); PSkip_Off("CamKiProbe", "shrine menu signal", nullptr); return; }  // #163749
    g_menuMgrG = ga;
    g_shrineId = id;
    g_shrineSt = 1;
    Log("shrine menu signal ready: menu id 0x%X at manager +0x%X", id, id * 8);
}
static int MenuIdShown(uint64_t mgr, uint32_t id) {
    uint64_t obj = 0;
    uint32_t st = 0, v = 0;
    if (!Rd64(mgr + (uint64_t)id * 8, &obj) || obj < 0x10000) return 0;
    if (!Rd((uintptr_t)(obj + 0x18), &st, 4) || !Rd((uintptr_t)(obj + 0x2C), &v, 4)) return 0;
    return MenuShown(st, v);
}
/* 1 = shrine menu on screen. Also logs every change of the set of shown menu ids (diagnostic for sub-screens, capped). */
static int ShrineOpen(void) {
    uint64_t mgr = 0;
    int i, changed = 0, o = 0;
    const int kMenuMax = gamerva::IsDlc2() ? 0xF4 : 0xED;  // DLC2 layout (stamp >= 3.00.01): 0xF4 slots (160 menus); v2.02: 0xED
    char line[0xF4 * 4 + 8];
    if (g_shrineSt != 1 || !Rd64(g_menuMgrG, &mgr) || mgr < 0x10000) return 0;
    for (i = 1; i < kMenuMax; ++i) {
        const uint8_t on = (uint8_t)MenuIdShown(mgr, (uint32_t)i);
        if (on != g_openSet[i]) { g_openSet[i] = on; changed = 1; }
    }
    if (changed && g_openLogs < 400) {
        ++g_openLogs;
        for (i = 1; i < kMenuMax && o < (int)sizeof line - 6; ++i) if (g_openSet[i]) o += snprintf(line + o, sizeof line - o, " %X", i);
        line[o] = 0;
        Log("menus shown:%s", o ? line : " none");
    }
    return g_openSet[g_shrineId];
}

static int ScreenOpenA(uint64_t fa) {
    int32_t disp = 0;
    uint32_t slotOff = 0;
    uint64_t g = 0, scr = 0;
    if (!Rd((uintptr_t)(fa + 9), &disp, sizeof disp)) return 0;
    if (!Rd((uintptr_t)(fa + 16), &slotOff, sizeof slotOff) || slotOff >= 0x1000) return 0;
    if (!Rd64(fa + 13 + (int64_t)disp, &g) || g < 0x10000) return 0;
    if (!Rd64(g + slotOff, &scr) || scr < 0x10000) return 0;
    return CallGameBool(fa);
}

void PollScreen(uint64_t base) {
    DWORD t;
    int raw, hold;
    uint64_t fa, fb;
    if (!base || g_screenBad) return;
    if (g_menuBytesOk < 0) {
        uint8_t a[sizeof kMenuABytes], b[sizeof kMenuBBytes];
        uint64_t actor = 0;
        float pos[4] = {0, 0, 0, 0};
        const uint32_t raRva = Grva(kMenuOpenA), rbRva = Grva(kMenuOpenB);
        fa = base + Grva(kMenuOpenA);
        fb = base + Grva(kMenuOpenB);
        if (raRva && rbRva && Rd((uintptr_t)fa, a, sizeof a) && Rd((uintptr_t)fb, b, sizeof b)
            && MenuAMatches(a) && MenuBMatches(b)) {
            g_menuBytesOk = 1;
            Log("game screen signal ready (menus release the camera)");
        } else if (Player(base, &actor, pos)) {
            g_menuBytesOk = 0;
            Log("game screen signal bytes differ, camera stays on in menus");
            PSkip_Off("CamKiProbe", "game screen signal", nullptr);  // #163749
        } else {
            return;
        }
    }
    if (!g_menuBytesOk) return;
    t = GetTickCount();
    fa = base + Grva(kMenuOpenA);
    fb = base + Grva(kMenuOpenB);
    {
        const int ra = ScreenOpenA(fa);
        const int rb = ra > 0 ? 0 : CallGameBool(fb);
        int rs;
        if (g_shrineSt < 0) ShrineInit(base, fa);
        rs = ShrineOpen();
        if (ra < 0 || rb < 0) {
            if (g_screenBad) {
                Log("game screen signal faulted %d times in a row, camera stays on in menus", kScreenFaultMax);
                g_holdCam = 0;
            }
            return;  /* keep the last state for this poll */
        }
        g_screenFaults = 0;
        raw = ra > 0 || rb > 0 || rs > 0;
    }
    if (raw) {
        if (!g_screenSince) g_screenSince = t ? t : 1;
        g_screenLast = t;
    } else {
        g_screenSince = 0;
    }
    hold = (g_screenSince && (DWORD)(t - g_screenSince) >= 120) || (g_holdCam && g_screenLast && (DWORD)(t - g_screenLast) < 150);
    if (hold != g_holdCam) {
        g_holdCam = hold;
        Log("camera offsets %s", hold ? (g_shrineSt == 1 && g_openSet[g_shrineId] ? "released (shrine menu)" : "released (menu / appearance / photo)") : "back");
    }
}
int ScreenHold(void) { return g_holdCam; }
