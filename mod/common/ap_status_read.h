// ap_status_read.h - is the game's own lookup of the Arts Proficiency status (357818(char, 0x36D8)) the code we know? Used by the tracker
// (ap_tracker.h: Arts Proficiency panel, style meter) and by Combat Colors. Reads only. Needs B, Log, Grva.
#ifndef N3_AP_STATUS_READ_H
#define N3_AP_STATUS_READ_H
static int g_ap_ok = -1;                                          // -1 not checked, 1 game code as expected, 0 differs (tracking off)
static int ApCodeOk(void) {
    if (g_ap_ok >= 0) return g_ap_ok;
    static const uint8_t look_v202[] = {0x48, 0x8B, 0x89, 0xA0, 0x03, 0x00, 0x00, 0x48, 0x85, 0xC9, 0x74, 0x0C, 0x48, 0x81, 0xC1, 0x00, 0x33, 0x00, 0x00, 0xE9};
    static const uint8_t look_dlc2[] = {0x48, 0x8B, 0x89, 0xA0, 0x03, 0x00, 0x00, 0x48, 0x85, 0xC9, 0x74, 0x0C, 0x48, 0x81, 0xC1, 0x40, 0x34, 0x00, 0x00, 0xE9};
    const uint32_t r = Grva(0x357818); int ok = 0;
    if (r) { __try { const void* p = (const void*)(B + r); ok = !memcmp(p, look_v202, sizeof look_v202) || !memcmp(p, look_dlc2, sizeof look_dlc2); } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; } }
    g_ap_ok = ok;
    Log("ARTS PROFICIENCY: %s", ok ? "game code as expected, tracking on" : "game code differs (357818): tracking off");
    return ok;
}
#endif
