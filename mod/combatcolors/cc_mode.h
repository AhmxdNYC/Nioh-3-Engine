// cc_mode.h - the player's mode: Samurai or Ninja. The colours of the slash and of the after image are picked per mode.
// The game's weapon table is there twice, one per mode; every reader of it asks a number of the character which one is in use (3.00.02:
// character + A96C, 0 = the first, Samurai; 1 = the other, Ninja). We take the place from one of those readers, by pattern.
// Checked against the game's logs of 12-23: over 8 changes of mode each slash was seen in one mode only (10060, 10064, 10100, 10123 / 10133 in
// Samurai, 10140, 10233 / 10243 in Ninja), so the number is right at the start of a slash. Needs Log, B, Grva. Included by ap_fx_game.h.
#ifndef N3_CC_MODE_H
#define N3_CC_MODE_H
enum { CC_SAMURAI = 0, CC_NINJA = 1, CC_MODES = 2 };
static uint32_t g_cc_mode;  // offset in the character, 0 = not found
static void CcModeFind(void) {  // game thread, once
    static int done; if (done) return;
    done = 1;
    const uint32_t r = Grva(0x53FFC); int32_t d = 0;  // test rax,rax / je / cmp dword [rbx + d], 0
    if (r) memcpy(&d, (const void*)(B + r + 7), 4);
    if (d > 0 && d < 0x20000) g_cc_mode = (uint32_t)d;
    if (g_cc_mode) Log("SAMURAI / NINJA: found (character +%X)", g_cc_mode);
    else Log("SAMURAI / NINJA: the mode is not found on this game version: slash and after image keep the game's colours");
}
static int CcMode(uint64_t me) {  // any game thread; -1 = not known: the caller leaves the game's colour
    int32_t v = -1;
    if (me && g_cc_mode) { __try { v = *(const volatile int32_t*)(uintptr_t)(me + g_cc_mode); } __except (EXCEPTION_EXECUTE_HANDLER) { v = -1; } }
    return v == CC_SAMURAI || v == CC_NINJA ? v : -1;
}
#endif
