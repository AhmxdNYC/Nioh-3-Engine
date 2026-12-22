// carnage_read.h - Carnage Select's guarded game access (Nioh3Carnage.dll), the part Training's C side (menu/tr_pages_bridge.h) gave
// the rows before 2.0.28: SEH-guarded reads, the byte-pattern scan (common/gamerva.h), the SEH-guarded game calls, DLC ownership
// (common/dlc_read.h), the toast and "why a start must wait". No other mod is looked up: Training's session state comes as Core
// ctx keys (shared/session_ctx.h). Included by carnage.cpp inside namespace carnage, before carnage_game.h.
std::atomic<bool> g_grReady{false};  // the worker ran GrVerify (.text decrypted): game reads and scans are safe from here on
const char* g_codeWhy = nullptr;  // why the start may miss an address (set before g_grReady); null = the code was unpacked
bool CwRd(uint64_t a, void* d, size_t n) { return a >= 0x10000 && GameRead(a, d, n) != 0; }  // SEH-guarded read (common/game_read.h)
// Exactly one match of pat in the exe's executable sections (common/gamerva.h GrScan), else 0.
uintptr_t CwScan(const char* pat) {
    GrPat p;
    const uint8_t* hit = nullptr;
    return GrParse(pat, &p) && GrScan(&p, &hit) == 1 ? (uintptr_t)hit : 0;
}
// SEH-guarded game calls (no C++ objects in these frames: this DLL is built with -fasync-exceptions, as Boss Rush).
__attribute__((noinline)) int CarnageTemplateCall(uintptr_t fn, uint32_t seed, int floor) {  // game thread; -1 = fault
    if (!fn) return -1;
    __try { return ((uint8_t (*)(uint32_t, uint8_t, uint8_t))fn)(seed, (uint8_t)floor, 0); } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
__attribute__((noinline)) int CarnageRequestCall(uintptr_t fn, uint8_t* blk, const uint32_t* params) {  // game thread; 1 = fault
    if (!fn) return 1;
    __try { ((void (*)(uint8_t*, uint8_t, uint32_t, const uint32_t*))fn)(blk, 0, 0, params); return 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return 1; }
}
// 1 owned, 0 not, -1 unreadable (common/dlc_read.h, the game's own DLC check found by pattern). Bit 8 = DLC1, bit 9 = DLC2.
int OwnsDlcBit(int bit) { return g_grReady.load() ? N3OwnsDlcBit(bit) : -1; }
// ---- toasts: the tab's toast line (page_kit) and, with the menu closed, the overlay's toast (shared/abi/overlay_abi.h) ----
void CwToast(uint32_t color, int ms, const char* fmt, ...) {
    char b[160];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    pk::ToastF(color, (ULONGLONG)ms, "%s", b);
    const N3OverlayApi* ov = (const N3OverlayApi*)MtSvc(N3_OVERLAY_SVC, 1);
    if (ov && N3_SVC_HAS(ov, N3OverlayApi, toast) && ov->toast && !MtMenuOpen()) ov->toast(b, color, ms < 500 ? 500 : ms > 15000 ? 15000 : ms);
    Log("Carnage: toast: %s", b);
}
// nullptr = a mission request may be made now (game thread). Training's session state comes as Core ctx keys (shared/session_ctx.h):
// Training off or absent reads as "no session".
const char* CarnageWhy() {
    if (N3OnlineRead() == 1) return "online play";
    if (N3EventScene()) return "an event scene is playing";
    if (!PlayerChar()) return "no save loaded";
    if (g_mt_core && g_mt_core->ctx_get) {
        int mode = -1, active = -1;
        N3SessRead(g_mt_core->ctx_get(N3CTX_TR_BEAT, 0), g_mt_core->ctx_get(N3CTX_SESSION_MODE, 0), g_mt_core->ctx_get(N3CTX_TR_ACTIVE, 0), GetTickCount64(), &mode, &active);
        if (active > 0 && (active & 1)) return "a Training session is running (end it first)";
    }
    return nullptr;
}
