// tr_pages_bridge.h - the C side of Training's menu tabs (menu/training_pages.cpp). Included once, at the end of src/training.c:
// small extern "C" functions the C++ pages call for Training state that has no export (log, DLC reads, the stuck-arena read).
// Not exported from the DLL (no dllexport).
void TrPagesLog(const char* fmt, ...) {
    char b[1024];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    Log("%s", b);
}
int TrPagesMissionEra(uint32_t id) { return TrMissionEra(id); }  // -1 unknown; 8 Keian (DLC1), 9 Shimabara (DLC2)
int TrPagesOwnsDlc(int bit) { return TrOwnsDlcBit(bit); }        // 1 owned, 0 not, -1 unreadable
const char* TrPagesDir(void) { return g_dir; }                    // this module's folder (no trailing backslash)
// 'End stuck arena session' is offered while the native boss mode is on with no mission running and no Training session: a save made
// inside a Fight-now arena reloaded there (user 20261018), or a Boss Match arena whose boss is gone. Same reads as LeaveTick.
int TrPagesStuckArena(void) {
    const uint32_t bbmOff = TrIsDlc2() ? 0x26C2u : 0x26AAu;
    uint64_t cm = CharMgr(), c0 = 0;
    uint8_t bbm = 0;
    uint32_t mis = 0, mode = 0; uint8_t jr = 0;
    if (!cm || !Rd64(cm, &c0) || !c0) return 0;
    __try { bbm = *(volatile uint8_t*)(c0 + bbmOff); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    MsRead(&mis, &jr, &mode);
    return bbm && !mis && !g_tr.active;
}
// 2.0.28: Carnage start (its game reads, pattern scan and SEH game calls) is its own mod now: Carnage Select (mod/carnage).
