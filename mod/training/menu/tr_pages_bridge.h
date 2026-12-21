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
// Carnage start (Player tab, menu/tr_carnage.h): the mission state for the reached floor, DLC2 layout, and why a start must wait.
uint64_t TrPagesMissionMgr(void) { const uint32_t r = Grva(0x47514D0); return r ? (uint64_t)(B + r) : 0; }
int TrPagesDlc2(void) { return TrIsDlc2(); }
const char* TrPagesCarnageWhy(void) {  // nullptr = a mission request may be made now (game thread)
    if (N3OnlineRead() == 1) return "online play";
    if (N3EventScene()) return "an event scene is playing";
    if (!PlayerChar()) return "no save loaded";
    if (g_tr.active) return "a Training session is running (end it first)";
    return 0;
}
void TrPagesGameTick(void);  // menu/training_pages.cpp: game-thread work the menu asked for (Carnage start)
// SEH-guarded helpers for the C++ pages (this file is built with -fasync-exceptions, so a faulting plain load is caught too).
__attribute__((noinline)) int TrPagesRd(uint64_t a, void* d, size_t n) {
    if (a < 0x10000) return 0;
    __try { memcpy(d, (const void*)(uintptr_t)a, n); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
// Exactly one match of pat ("48 8B ?? ..") in the exe's executable sections, else 0 (Carnage start: CarnageRequest / CarnageTemplate /
// the mission queue load; any build).
__attribute__((noinline)) uint64_t TrPagesScan(const char* pat) {
    uint8_t b[128], m[128];
    size_t n = 0;
    for (const char* c = pat; *c && n < sizeof b;) {
        while (*c == ' ') ++c;
        if (!*c) break;
        if (*c == '?') { b[n] = 0; m[n++] = 0; c += 2; }
        else { char h[3] = {c[0], c[1], 0}; b[n] = (uint8_t)strtoul(h, 0, 16); m[n++] = 1; c += 2; }
    }
    const uintptr_t base = (uintptr_t)GetModuleHandleW(0);
    uintptr_t hit = 0;
    int hits = 0;
    if (!n) return 0;
    __try {
        const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)base;
        const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)(base + dos->e_lfanew);
        const IMAGE_SECTION_HEADER* sh = IMAGE_FIRST_SECTION(nt);
        for (int s = 0; s < nt->FileHeader.NumberOfSections && hits < 2; ++s) {
            if (!(sh[s].Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
            const uint8_t* p = (const uint8_t*)(base + sh[s].VirtualAddress);
            const size_t len = sh[s].Misc.VirtualSize;
            for (size_t i = 0; i + n <= len && hits < 2; ++i) {
                if (p[i] != b[0]) continue;
                size_t k = 1;
                while (k < n && (!m[k] || p[i + k] == b[k])) ++k;
                if (k == n) { hit = (uintptr_t)(p + i); ++hits; }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
    return hits == 1 ? hit : 0;
}
__attribute__((noinline)) int TrPagesCarnageTemplate(uint64_t fn, uint32_t seed, int floor) {  // game thread; -1 = fault
    if (!fn) return -1;
    __try { return ((uint8_t (*)(uint32_t, uint8_t, uint8_t))(uintptr_t)fn)(seed, (uint8_t)floor, 0); } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
__attribute__((noinline)) int TrPagesCarnageCall(uint64_t fn, uint8_t* blk, const uint32_t* params) {  // game thread; 1 = fault
    if (!fn) return 1;
    __try { ((void (*)(uint8_t*, uint8_t, uint32_t, const uint32_t*))(uintptr_t)fn)(blk, 0, 0, params); return 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return 1; }
}
