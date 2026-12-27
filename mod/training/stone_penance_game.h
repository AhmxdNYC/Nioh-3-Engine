// stone_penance_game.h (Nioh3Training) - human 2026-12-17: "Stone of Penance +value" row (mod menu Player > Player Training Tools).
// OFF by default: [StoneOfPenance] Shogun / Enlightened / Nioh = -1 (one saved pick per Stone, since each Journey has its own Stone:
// Shogun's Stone 0-5, Enlightened 0-7, Stone of the Nioh 0-9 (Nioh's Journey, needs both DLCs)).
// What it does: while a Stone is IN USE (you traded for it at a shrine), keep its +value at your pick, the same edit the game's own
// shrine picker makes (fn 241E534 at RVA 0x241E534): +value, Penitence back to 0 (the game restarts the bar when you re-apply the
// Stone), +0x7396 = (+value != 0). Any +value 0 .. the Stone's own cap (5 / 7 / 9; human 2026-12-17 asked for levels above the record),
// but only for the Stone in use: no Stone, no DLC, no record is created or raised. Does nothing when no Stone is in use.
// Writes only those three fields; never inputs, boss AI / HP / Ki code (the game itself applies the Stone's multipliers).
// Saved in your save file the same way as a shrine pick (the game saves it). Carnage turns the Stone off by itself (fine).
#include "stone_penance_read.h"  // SopState / SopRead / SopCardNow (read only; also built into Nioh3StyleMeter.dll for the card label)
static volatile LONG g_sop_v[SOP_KINDS] = {SOP_OFF, SOP_OFF, SOP_OFF}, g_sop_thread;
static char g_sop_ini[MAX_PATH];
static const char* const k_sop_key[SOP_KINDS] = {"Shogun", "Enlightened", "Nioh"};
static __attribute__((noinline)) int SopWrite(uint64_t st, int v) {
    const int sh = SopShift();  // human 2026-12-25: same block shift as SopRead (build 0x6B2D0427 moved it +0x10)
    if (sh < 0) return 0;
    __try {
        uint8_t* b = (uint8_t*)(uintptr_t)st + sh;
        *(volatile int32_t*)(b + 0x738C) = v;      // +value (fn 241E534 at RVA 241E645)
        *(volatile uint32_t*)(b + 0x7390) = 0;     // Penitence restarts, as when the Stone is applied at a shrine (fn 23FD014)
        *(volatile uint8_t*)(b + 0x7396) = v != 0; // the shrine sets this when the +value is not 0 (Penitence fill rate, read at RVA 241D54E)
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return 1;
}
static int SopChosen(int kind) { const int i = SopKindIndex(kind); return i < 0 ? SOP_OFF : (int)g_sop_v[i]; }
static void SopApply(const char* why) {
    SopState s;
    if (!SopRead(&s)) return;
    const int t = SopTarget(s.on, s.kind, s.cur, s.record, SopChosen(s.kind));
    if (t < 0) return;
    if (SopWrite(s.st, t))
        Log("STONE OF PENANCE: %s Stone +%d -> +%d (%s; your pick %d, record +%d, Penitence %d -> 0)", SopKindName(s.kind), s.cur, t, why, SopChosen(s.kind), s.record, s.pen);
}
static DWORD WINAPI SopThread(LPVOID p) {
    (void)p;
    for (;;) {
        Sleep(500);
        if (g_sop_v[0] == SOP_OFF && g_sop_v[1] == SOP_OFF && g_sop_v[2] == SOP_OFF) continue;
        SopApply("keeps your pick");
    }
}
static void SopStartThread(void) {
    if (!g_sop_thread && InterlockedExchange(&g_sop_thread, 1) == 0) { HANDLE th = CreateThread(0, 0, SopThread, 0, 0, 0); if (th) CloseHandle(th); else Log("STONE OF PENANCE: thread failed (%lu)", GetLastError()); }
}
static void SopLoadIni(const char* ini) {
    snprintf(g_sop_ini, sizeof g_sop_ini, "%s", ini);
    int any = 0;
    for (int i = 0; i < SOP_KINDS; ++i) {
        int v = (int)GetPrivateProfileIntA("StoneOfPenance", k_sop_key[i], SOP_OFF, ini);
        if (v < SOP_OFF || v > SopKindMax(i + 2)) v = SOP_OFF;
        g_sop_v[i] = v; any |= v != SOP_OFF;
    }
    Log("STONE OF PENANCE: [StoneOfPenance] Shogun %d, Enlightened %d, Nioh %d (-1 = off, the game's own pick)", (int)g_sop_v[0], (int)g_sop_v[1], (int)g_sop_v[2]);
    if (any) SopStartThread();
}
// out[0] Stone in use (0/1), [1] kind (2/3/4, -1 unknown), [2] +value now, [3] record, [4] your pick for this Stone (-1 off),
// [5] highest pick allowed (-1 = none). Returns 1 when the game state was read, 0 = not readable (title screen / loading / other build).
N3T_API int Nioh3Training_SopInfo(int* out) {
    SopState s;
    const int ok = SopRead(&s);
    if (out) {
        out[0] = ok ? s.on : 0; out[1] = ok ? s.kind : -1; out[2] = ok ? s.cur : 0; out[3] = ok ? s.record : 0;
        out[4] = ok ? SopChosen(s.kind) : SOP_OFF; out[5] = ok && s.on ? SopLegalMax(s.kind, s.record, s.cur) : -1;
    }
    return ok;
}
// Left (-1) / Right (+1) / A (0) on the row: steps the pick for the Stone in use (OFF, +0 .. allowed), saves it, applies it now.
// Returns the new pick (-1 = OFF), or -2 = no Stone in use (nothing changed).
N3T_API int Nioh3Training_SopStep(int dir) {
    SopState s;
    if (!SopRead(&s) || !s.on || SopKindIndex(s.kind) < 0) return -2;
    const int i = SopKindIndex(s.kind);
    const int v = SopStep((int)g_sop_v[i], dir, SopLegalMax(s.kind, s.record, s.cur));
    g_sop_v[i] = v;
    if (g_sop_ini[0]) { char b[8]; snprintf(b, sizeof b, "%d", v); WritePrivateProfileStringA("StoneOfPenance", k_sop_key[i], b, g_sop_ini); }
    Log("STONE OF PENANCE: menu %s Stone pick -> %d", SopKindName(s.kind), v);
    if (v != SOP_OFF) { SopApply("menu"); SopStartThread(); }
    return v;
}

// ---- What the picked +value does (display only; reads the game's own Stone table, writes nothing) ----
// GameData = [exe+0x48EB620]; table object = [GameData+0xA70]: +0x18 / +0x20 = begin / end of an array of row pointers (fn E9E2B8);
// row: u32 +0 +value, floats +0x04 HP, +0x08 attack, +0x0C / +0x10 Ki, u16 +0x124 group key. 1 = row found.
static __attribute__((noinline)) int SopReadRow(unsigned key, int v, float out[4]) {
    uint64_t gd = 0, tb = 0, beg = 0, end = 0;
    if (!key || !GrRd64(Grva(0x48EB620), &gd) || !gd || !Rd64((uintptr_t)gd + 0xA70, &tb) || !tb) return 0;
    if (!Rd64((uintptr_t)tb + 0x18, &beg) || !Rd64((uintptr_t)tb + 0x20, &end) || !beg || end < beg || end - beg > 8 * 512) return 0;
    __try {
        for (uint64_t p = beg; p < end; p += 8) {
            const uint8_t* r = *(const uint8_t* const*)(uintptr_t)p;
            if (!r || *(const volatile uint16_t*)(r + 0x124) != key || *(const volatile uint32_t*)r != (uint32_t)v) continue;
            for (int i = 0; i < 4; ++i) out[i] = *(const volatile float*)(r + 4 + 4 * i);
            return 1;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return 0;
}
// The effect line for the row: v >= 0 = that +value of the Stone in use; v = -1 = OFF: the +value in use now ("game's own setting").
// Returns 1 with a line, 0 = no Stone in use / not readable (buf empty).
N3T_API int Nioh3Training_SopEffect(int v, char* buf, int n) {
    SopState s;
    if (!buf || n <= 0) return 0;
    buf[0] = 0;
    if (!SopRead(&s) || !s.on || SopKindIndex(s.kind) < 0) return 0;
    const int show = v < 0 ? s.cur : v;
    float b[4], e[4];
    const int hb = SopReadRow(SopGroupKey(s.kind, 1), show, b), he = SopReadRow(SopGroupKey(s.kind, 0), show, e);
    char line[320];
    SopFormatEffect(line, sizeof line, show, hb, b, he, e);
    if (v < 0) snprintf(buf, n, "OFF = game's own setting. Stone now %s", line);
    else snprintf(buf, n, "%s", line);
    return 1;
}

