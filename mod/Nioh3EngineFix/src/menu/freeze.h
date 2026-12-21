// ---- engine reads -------------------------------------------------------------------------------------------------------
template <class T>
bool Rd(const void* p, T& out) {
    if (!p) return false;
    __try {
        out = *static_cast<const volatile T*>(p);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// ---- freeze while the menu is open --------------------------------------------------------------------------------------
// The game's own pause raises request counters in the latched stop-flag block (notes\osd-design.md 10.5): G+0x590+4*i feeds the byte
// G+0x588+i, and FrameDtSetup zeroes the game time scale for 58B (i=3, counter G+0x59C, the same dword 0x10FD6E0 inc/decs) and 58C.
// The mod adds one request to the 58B counter while g_open && FreezeGame and takes exactly that one back, so the count it held is
// returned even when the menu is closed from another thread, a hook faults, the overlay dies, or the DLL is unloaded.
inline uint32_t OffFreezeCounter() { return gamerva::IsDlc2() ? (0x598u + 4u * 3u) : (0x590u + 4u * 3u); }  // 0x59C v2.02, 0x5A4 DLC2
volatile LONG g_freezeBusy = 0;
uintptr_t g_freezeCounter = 0;  // address of the counter we incremented; 0 = nothing held (guarded by g_freezeBusy)

// Training's menu-pause thread stamps training.menu_pause (shared/session_ctx.h; 2.0.28 layers audit: no Training export).
// Missing Training, no v4 Core or a stale sample must never freeze an empty scene.
int (*g_menuPauseAllowed)() = nullptr;  // offline tests only (menu_anybuild_test): overrides the ctx read
bool BossPauseAllowed() {
    if (g_menuPauseAllowed) return g_menuPauseAllowed() > 0;
    return N3SessStampLive(CoreCtxGet(N3CTX_TR_MENU_PAUSE), GetTickCount64(), N3SESS_MENU_PAUSE_MS) != 0;
}
void SyncFreezeLocked() {
    const bool want = g_open && !g_disabled && g_cfg.freezeGame && g_anyb.freeze && g_host.base && BossPauseAllowed();
    if (want == (g_freezeCounter != 0)) return;
    __try {
        if (want) {
            uint64_t gp = 0;
            if (!Rd(g_host.base + Grva(kRvaFrameMgrPtr), gp) || gp < 0x10000) return;
            volatile LONG* c = reinterpret_cast<volatile LONG*>((uintptr_t)gp + OffFreezeCounter());
            if (*c < 0 || *c > 1000) return;  // not a sane counter: leave the game alone
            InterlockedIncrement(c);
            g_freezeCounter = (uintptr_t)c;
            g_stopTick = GetTickCount64();  // GH #238
            MLOG("freeze: game time stopped (58B request +1 -> %ld)", (long)*c);
        } else {
            volatile LONG* c = reinterpret_cast<volatile LONG*>(g_freezeCounter);
            g_freezeCounter = 0;
            g_stopTick = 0;  // GH #238: game time runs again
            LONG cur = *c;
            while (cur > 0) {  // the game floors at 0 too; never go negative
                const LONG seen = InterlockedCompareExchange(c, cur - 1, cur);
                if (seen == cur) break;
                cur = seen;
            }
            MLOG("freeze: game time resumed (58B request -> %ld)", (long)*c);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_freezeCounter = 0;  // the block vanished: nothing left to give back
        g_stopTick = 0;
    }
}

void SyncFreeze() {
    if (InterlockedCompareExchange(&g_freezeBusy, 1, 0) != 0) return;  // another thread is syncing; the next call re-checks
    SyncFreezeLocked();
    InterlockedExchange(&g_freezeBusy, 0);
}

bool BytesAtOff(uint32_t rva, ptrdiff_t off, const uint8_t* b, size_t n) {
    const uint32_t r = Grva(rva);
    if (!r) return false;
    __try {
        return memcmp(g_host.base + r + off, b, n) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool BytesAt(uint32_t rva, const uint8_t* b, size_t n) { return BytesAtOff(rva, 0, b, n); }
// GH #331: like BytesAt, but the disp32 at dispOff may differ per game build; it must point at the global wantRva (resolved for
// this build, the same rvas.json global the reads use) or, with wantRva 0, into the image's .data section.
bool DataSection(uintptr_t& lo, uintptr_t& hi) {
    lo = hi = 0;
    __try {
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(g_host.base);
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(g_host.base + dos->e_lfanew);
        const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
        for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i)
            if (!memcmp(sec[i].Name, ".data\0\0", 8)) {
                lo = (uintptr_t)g_host.base + sec[i].VirtualAddress;
                hi = lo + sec[i].Misc.VirtualSize;
                return true;
            }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return false;
}
bool RipSigAt(uint32_t rva, const uint8_t* b, size_t n, size_t dispOff, uint32_t wantRva) {
    const uint32_t r = Grva(rva);
    if (!r) return false;
    uintptr_t target = 0, want = 0, lo = 0, hi = 0;
    if (wantRva) {
        const uint32_t w = Grva(wantRva);
        if (!w) return false;
        want = (uintptr_t)g_host.base + w;
    } else if (!DataSection(lo, hi)) {
        return false;
    }
    __try {
        if (!ripsig::Match(g_host.base + r, b, n, dispOff, dispOff + 4, target)) return false;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return ripsig::TargetOk(target, want, lo, hi);
}
