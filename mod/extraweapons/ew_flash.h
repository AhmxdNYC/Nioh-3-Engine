// ew_flash.h - Flash Attack with weapon 3, game half (rules and credit: ew_flash_calc.h). Included by extra_weapons_game.h.
// Reads only: the player's current move and its skill word. The place is the game's own skill read (2.02: 35D1C3), found by byte pattern
// on every version; not found = no flash with weapon 3, everything else works as before.
#include "ew_flash_calc.h"

static volatile LONG g_ew_flOn = 1;  // [ExtraWeapons] DirectFlash: 0 = always the plain swap, and nothing here reads the game
static EwFlash g_ew_fl[2];        // game thread only
static uint32_t g_ew_flCur;       // the move the player is in now, followed every frame while the mod is on
static EwSkillAt g_ew_flAt;
static int g_ew_flReady;          // 0 not looked yet, 1 found, -1 not in this game version

static void EwFlashLoad(const char* ini) {
    for (int s = 0; s < 2; ++s) {
        char k[24], v[256]; snprintf(k, sizeof k, "Flash%s", kEwStyleKey[s]);
        EwFlashSeed(&g_ew_fl[s], s);
        GetPrivateProfileStringA("ExtraWeapons", k, "", v, sizeof v, ini);
        const int ok = EwFlashParse(v, &g_ew_fl[s]);
        Log("EXTRA WEAPONS: [ExtraWeapons] %s Flash Attack %s%s", kEwStyleKey[s], ok ? "seen, move:from moves " : "not seen yet (do one with the game's own swap first)", ok ? v : "");
    }
}
static void EwFlashSave(int s) {
    char k[24], v[256]; snprintf(k, sizeof k, "Flash%s", kEwStyleKey[s]);
    EwFlashFormat(&g_ew_fl[s], v, sizeof v);
    if (g_ew_ini[0] && v[0]) WritePrivateProfileStringA("ExtraWeapons", k, v, g_ew_ini);
}
static __attribute__((noinline)) int EwFlashFind(void) {
    if (!g_ew_flReady) {
        const uint32_t at = Grva(0x35D1C3); uint8_t c[EW_SKILL_CODE];
        g_ew_flReady = at && EwRd(B + at, c, sizeof c) && EwSkillAtOf(c, &g_ew_flAt) ? 1 : -1;
        if (g_ew_flReady < 0) Log("EXTRA WEAPONS: the skill of a move cannot be read in this game version: no Flash Attack with weapon 3, plain swaps as before");
    }
    return g_ew_flReady > 0;
}
static int EwSkillWord(uint64_t ctrl, uint32_t act, uint32_t* w) {  // only while the object still holds move `act`
    uint64_t p = 0, r = 0; uint32_t a = 0;
    return EwRd(ctrl + g_ew_flAt.move, &p, 8) && p >= 0x10000 && EwRd(p, &a, 4) && a == act && EwRd(p + g_ew_flAt.row, &r, 8) && r >= 0x10000 &&
           EwRd(r + g_ew_flAt.word, w, 4);
}
static int EwIsSwapAct(uint32_t a) {
    for (int s = 0; s < 2; ++s) for (int c = 0; c < 2; ++c) if (a == kEwSwapAct[s][c]) return 1;
    return 0;
}
static int EwIsFlashAct(uint32_t a) { return g_ew_flOn && a && ((g_ew_fl[0].seen && a == g_ew_fl[0].act) || (g_ew_fl[1].seen && a == g_ew_fl[1].act)); }
// Every frame while on (the mod and the switch). ours = the move the mod itself started (0 = none): that one teaches nothing.
static void EwFlashWatch(int on, uint32_t ours) {
    static uint64_t was; static int lines;
    uint64_t ctrl; uint32_t a = 0, w = 0; int32_t st = -1;
    if (!on || !g_ew_flOn || !EwFlashFind()) { g_ew_flCur = 0; return; }
    ctrl = EwPlayerCtrl();
    if (ctrl) { __try { a = IhReadAction(ctrl); } __except (EXCEPTION_EXECUTE_HANDLER) { a = 0; } }
    if (ctrl != was) { was = ctrl; g_ew_flCur = 0; }
    if (!a || a == g_ew_flCur) return;
    const uint32_t before = g_ew_flCur; g_ew_flCur = a;
    if (a == ours || !EwSkillWord(ctrl, a, &w) || !EwFlashSkill(w)) return;
    const uint64_t pc = EwPc();
    if (!pc || !EwRd(pc + 0x2470, &st, 4) || (st != 0 && st != 1)) return;
    const int r = EwFlashLearn(&g_ew_fl[st], a, before, EwIsSwapAct(before));
    if (r & (EWF_NEW | EWF_FROM)) EwFlashSave(st);
    if ((r || lines < 3) && lines < 200) {
        ++lines;
        Log("EXTRA WEAPONS: the game's %s Flash Attack: move %u (skill %X) from move %u%s%s", kEwStyleKey[st], a, w & 0xFFFF, before,
            r & EWF_FROM ? " - learned, Direct can flash from it" : "", r & EWF_REFUSED ? " - from a plain swap move, not learned" : "");
    }
}
