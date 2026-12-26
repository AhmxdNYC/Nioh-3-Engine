// trips_gate_box.h - the game's own "This will end the mission. Proceed?" at the Return object (trips_gate.h) and at the end of a mission that is
// a mod's fight. MOVED from Training (training_dialogs.h: h_reqret, h_endconf, h_pmdec*, h_dlgopen, h_cw2) and Boss Matches (rm_endbox.cpp).
// One place decides. A box that nobody's page replaces opens as always: with no holder, or no menu to draw its page, the game's way out stays.
#pragma once
static const char* TgSaid(int fight, int page, int r) { return fight ? "boss alive, nothing opened" : page ? "its page is already open / opening" : r == 2 ? "its page opened instead" : r > 0 ? "on the way home" : "nothing done"; }
// the end of a mod's mission: 1 = its page is there instead of the box, 0 = it cannot be, the box opens
static int TgMissionTake(const N3GateReq* q, const char* from) {
    if (TgMenuOpen() || TgOpening(GetTickCount())) return 1;
    if (TgUse(q) != 2) { static LONG n; if (InterlockedIncrement(&n) <= 20) Log("GATE: no menu for the page of %s: the game's own box opens (%s)", q->owner, from); return 0; }
    Log("GATE: end of mission 0x%X used (%s): the page of %s opens instead of the game's box", q->mission, from, q->owner);
    return 1;
}
static int TgAbandonedTake(const char* from) {
    if (!TgAbandoned()) return 0;
    const int r = TpReturnHome();
    Log("GATE: the Return object is nobody's any more (%s): back to where the trip began -> %d", from, r);
    return r != 0;
}
// the box of the object that stands: opens its page. *page = it was open / opening already
static int TgObjectUse(const N3GateReq* q, int* page) {
    *page = TgMenuOpen() || TgOpening(GetTickCount());
    if (TgFightOn(q) || *page) return -1;
    g_tg.tIn = 0; g_tg.left = 0;
    return TgUse(q);
}

typedef void (*ReqRetFn)(const uint32_t*, uint8_t);
static ReqRetFn o_tg_reqret;
static void h_tg_reqret(const uint32_t* p, uint8_t f) {  // MissionRequestReturn 22396D8
    const uintptr_t ra = (uintptr_t)__builtin_return_address(0) - B; N3GateReq q;
    if (TH(MissionExit) && g_th.MissionExit()) { o_tg_reqret(p, f); return; }  // a mission of Training's: its real end
    if (TgRushOld()) { Log("GATE: MissionRequestReturn (caller +%llX) at the post-clear Return object during a Boss Rush fight: ignored", (unsigned long long)ra); return; }
    if (TgObject(&q)) {
        if (TgFightOn(&q)) { Log("GATE: MissionRequestReturn (caller +%llX) while the boss is alive: ignored (gate is inactive during a fight)", (unsigned long long)ra); return; }
        const int r = TgUse(&q); Log("GATE: MissionRequestReturn (caller +%llX) diverted to the gate choice -> %d", (unsigned long long)ra, r); return;
    }
    if (TgAbandonedTake("the game's mission return")) return;
    o_tg_reqret(p, f);
}
// #9909: the box is built by EndMissionConfirmOpen 12A1F80(ctx, action) for action 0x2613; other actions (0x536 / 0x196D / 0x359E / 0x4A55 / 0x576B /
// 0x604E) are untouched, but at the object any action counts (#9983: its record's own action id can differ).
typedef uint64_t (*EndConfFn)(void*, int);
static EndConfFn o_tg_endconf;
static uint64_t h_tg_endconf(void* ctx, int action) {
    const uintptr_t ra = (uintptr_t)__builtin_return_address(0) - B; N3GateReq q; static LONG n;
    if (action == 0x2613) {
        if (TgMission(&q)) return TgMissionTake(&q, "object") ? 0 : o_tg_endconf(ctx, action);
        if (TgAwayHere()) { Log("GATE: native end-mission prompt at the Return object while an enemy is there: dropped"); return 0; }
        if (TgRushOld()) { Log("GATE: native end-mission prompt at an earlier run's Return object: dropped"); return 0; }
        if (TgAbandonedTake("object")) return 0;
    }
    if (!TgObject(&q)) return o_tg_endconf(ctx, action);
    if (g_tgc.block && (action == 0x2613 || TgNear(g_tg.pos))) {
        int page; const int r = TgObjectUse(&q, &page);
        if (InterlockedIncrement(&n) <= 50) Log("GATE: native end-mission prompt (action 0x%X, caller +%llX, player %.0f u from the gate) blocked #%ld: %s", (unsigned)action, (unsigned long long)ra, TgDist(g_tg.pos), n, TgSaid(TgFightOn(&q), page, r));
        return 0;
    }
    g_tg_native = TgStamp(GetTickCount());  // #13796 safety net
    if (InterlockedIncrement(&n) <= 50) Log("GATE diag (#9978): EndMissionConfirmOpen action 0x%X NOT blocked (caller +%llX, block %d) - this opens a native box while our gate is up", action, (unsigned long long)ra, g_tgc.block);
    return o_tg_endconf(ctx, action);
}
// #10020: the pause menu's two 'decide' handlers PauseMenuDecide 1DAE4E0 / 1DB58B0. Both: state menu+0x3C8 == 1, menu+0x3E8 / +0x404 clear, entry id =
// ((int*)menu+0x3D0)[row]; id 3 = end mission. While the player is within 600 u of the object, entry 3 opens the page instead; the rest runs natively.
typedef void (*PmDecideFn)(void*);
static PmDecideFn o_tg_pmdec1, o_tg_pmdec2;
static __attribute__((noinline)) int TgPauseSwallow(void* m, int viaVfunc, uintptr_t ra, const char* which) {
    N3GateReq q; static LONG n; int id = -1;
    if (!g_tgc.block || !TgObject(&q) || !TgNear(g_tg.pos)) return 0;
    __try { uint8_t* p = (uint8_t*)m; const uint32_t pm = TrIsDlc2() ? 4u : 0u;
        if (*(int*)(p + 0x3C8) != 1 || *(uint8_t*)(p + 0x3E8) || *(uint8_t*)(p + 0x404u + pm)) return 0;
        int row = *(int*)(p + 0x3FCu + pm);
        if (viaVfunc) { void* lst = *(void**)(p + 0x3C0); if (!lst) return 0; row = ((int (*)(void*))(*(void***)lst)[0x70 / 8])(lst); }
        int* ids = *(int**)(p + 0x3D0); if (!ids || row < 0) return 0; id = ids[row];
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    if (id != 3) return 0;
    int page; const int r = TgObjectUse(&q, &page);
    if (InterlockedIncrement(&n) <= 50) Log("GATE: native end-mission prompt from the pause menu (%s, entry 3, caller +%llX, player %.0f u from the gate) blocked #%ld: %s", which, (unsigned long long)ra, TgDist(g_tg.pos), n, TgSaid(TgFightOn(&q), page, r));
    return 1;
}
static void h_tg_pmdec1(void* m) { if (TgPauseSwallow(m, 0, (uintptr_t)__builtin_return_address(0) - B, "PauseMenuDecide 1DAE4E0")) return; o_tg_pmdec1(m); }
static void h_tg_pmdec2(void* m) { if (TgPauseSwallow(m, 1, (uintptr_t)__builtin_return_address(0) - B, "PauseMenuDecide 1DB58B0")) return; o_tg_pmdec2(m); }
// #10022: every Yes/No box goes through DialogOpen 348274(mgr, std::wstring text BY VALUE, a3 (dtor 705218), a4 (dtor 7073FC), u128* hashes, int, u8). The
// end-mission box is known by its text (localized strings of those ids, prefix match; plus the English words). A dropped box's by-value args are destroyed
// exactly as 348274's own epilogue does (310C18 text, 705218 a3, 7073FC a4).
typedef void (*DlgOpenFn)(void*, void*, void*, void*, void*, int, uint8_t);
static DlgOpenFn o_tg_dlgopen;
static const wchar_t* TgWsData(const uint8_t* ws) { uint64_t cap = *(const uint64_t*)(ws + 0x18); return cap >= 8 ? *(const wchar_t* const*)ws : (const wchar_t*)ws; }
static int TgWsPrefix(const wchar_t* s, const wchar_t* p) { if (!s || !p || !*p) return 0; for (; *p; ++s, ++p) if (*s != *p) return 0; return 1; }
static int TgWsHasA(const wchar_t* s, const char* a) {  // ASCII case-insensitive substring
    if (!s) return 0;
    const size_t n = strlen(a);
    for (int i = 0; s[i] && i < 512; ++i) { size_t k = 0; while (k < n && s[i + k] && (s[i + k] | 0x20) == (wchar_t)(a[k] | 0x20)) ++k; if (k == n) return 1; }
    return 0;
}
static __attribute__((noinline)) void h_tg_dlgopen(void* mgr, void* text, void* a3, void* a4, void* a5, int a6, uint8_t a7) {
    N3GateReq q;
    if (g_tgc.block && g_tgc.dialog && text && TgObject(&q)) {
        const wchar_t* s = 0; int endm = 0; static LONG nAll, nBlk;
        __try { s = TgWsData((const uint8_t*)text);
            static const uint32_t ids[3] = {0x3E0C230, 0x3C96C71, 0x26AC231};
            for (int i = 0; i < 3 && !endm; ++i) { const wchar_t* t = ((const wchar_t* (*)(uint32_t))GrFn(0x5A4B04))(ids[i]); endm = TgWsPrefix(s, t); }
            if (!endm) endm = TgWsHasA(s, "end the mission") || TgWsHasA(s, "abandon the mission");
        } __except (EXCEPTION_EXECUTE_HANDLER) { s = 0; endm = 0; }
        const DWORD now = GetTickCount(); const float d = TgDist(g_tg.pos);
        const int block = endm && (TgNear(g_tg.pos) || TgMenuOpen() || TgOpening(now));
        void* fr[6] = {0}; USHORT k = RtlCaptureStackBackTrace(1, 6, fr, 0); char st[160] = ""; size_t L = 0;
        for (USHORT i = 0; i < k && L < sizeof st - 20; ++i) { uintptr_t a = (uintptr_t)fr[i]; L += (size_t)snprintf(st + L, sizeof st - L, "%s%llX", i ? " < " : "", (unsigned long long)(a >= B && a - B < 0x6000000 ? a - B : a)); }
        char tx[72] = "?"; if (s) { __try { int i = 0; for (; s[i] && i < 70; ++i) tx[i] = s[i] < 0x80 && s[i] >= 0x20 ? (char)s[i] : '.'; tx[i] = 0; } __except (EXCEPTION_EXECUTE_HANDLER) { strcpy(tx, "?"); } }
        if (block) {
            int page; const int r = TgObjectUse(&q, &page);
            if (InterlockedIncrement(&nBlk) <= 60) Log("GATE: native end-mission box at DialogOpen 348274 BLOCKED #%ld ('%s', player %.0f u from the gate, stack %s): %s", nBlk, tx, d, st, TgSaid(TgFightOn(&q), page, r));
            __try { ((void (*)(void*))GrFn(0x310C18))(text); ((void (*)(void*))GrFn(0x705218))(a3); ((void (*)(void*))GrFn(0x7073FC))(a4); }
            __except (EXCEPTION_EXECUTE_HANDLER) { Log("GATE: DialogOpen drop: arg destructor faulted %08lX", GetExceptionCode()); }
            return;
        }
        g_tg_native = TgStamp(now);  // #13796 safety net: a native box is opening while our gate is up
        if (InterlockedIncrement(&nAll) <= 60) Log("GATE diag (#10022): DialogOpen 348274 NOT blocked ('%s', end-mission text %d, player %.0f u from the gate, stack %s)", tx, endm, d, st);
    }
    o_tg_dlgopen(mgr, text, a3, a4, a5, a6, a7);
}
// The box at the clear gadget is opened by the gadget's own SCRIPT (archive_16 G_CLEAR_GADGET: UI::OpenCommonWindowTwoButton, text 0x3E0C230 / variant
// 0x3E8D85E), native 23F8CC0(ctx) -> CommonWindowOpen 2806F80. The script then reads UI::GetButtonNumLastCommonWindow (44BAE44): 0 = Yes -> mission end,
// anything else -> back to waiting for the player. So the box is not opened, the result is -1 ('no button'), and the native's return count is given back.
// #91781: the arg reader 1399B0 POPS the native's args ([[ctx+8]+0x20]): a peek puts the top back, only a blocked box consumes them once.
typedef uint64_t (*Cw2Fn)(void*);
static Cw2Fn o_tg_cw2;
static uint64_t* TgVmTop(void* ctx) { uint64_t vm = *(uint64_t*)((uint8_t*)ctx + 8); return vm ? *(uint64_t**)(vm + 0x20) : 0; }
static void TgVmPop(void* ctx) {
    __try { __attribute__((aligned(16))) uint8_t rd[0x140]; memset(rd, 0, sizeof rd); ((void* (*)(void*, void*))GrFn(0x1399B0))(rd, ctx); }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
}
static __attribute__((noinline)) int TgVmPeek(void* ctx, uint32_t* text, uint32_t* sub, uint64_t* cur, uint16_t* nret) {
    uint64_t* topp = 0; uint64_t t0 = 0; int ok = 0;
    if (!Grva(0x1399B0) || !Grva(0x139904)) return 0;  // #194914: not on this build (B + 0 = PE header)
    __try { topp = TgVmTop(ctx); if (!topp) return 0; t0 = *topp; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    __try {
        __attribute__((aligned(16))) uint8_t rd[0x140]; memset(rd, 0, sizeof rd);
        ((void* (*)(void*, void*))GrFn(0x1399B0))(rd, ctx);
        uint32_t i0 = 0; *text = ((uint32_t (*)(void*, uint32_t*))GrFn(0x139904))(rd, &i0);
        *nret = *(uint16_t*)(rd + 0x10C);
        ok = 1;
        if (Grva(0x45BA228) && Grva(0x3624D4)) {  // which gadget runs the script
            *cur = *(uint64_t*)(B + Grva(0x45BA228));
            uint64_t g = ((uint64_t (*)(uint64_t))GrFn(0x3624D4))(*cur);
            if (g) *sub = *(uint32_t*)(g + 0x110);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    __try { *topp = t0; } __except (EXCEPTION_EXECUTE_HANDLER) {}  // never consume: the original (or TgVmPop) reads the args itself
    return ok;
}
static __attribute__((noinline)) uint64_t h_tg_cw2(void* ctx) {
    N3GateReq q; memset(&q, 0, sizeof q);
    const int mission = TgMission(&q) && !(q.flags & N3GATE_F_KEEP_SCRIPT), away = !mission && TgAwayHere(), old = !mission && !away && TgRushOld();
    const int object = !mission && !away && !old && g_tgc.block && g_tgc.script && TgObject(&q), lone = !mission && !away && !old && !object && TgAbandoned();
    uint32_t text = 0, sub = 0xFFFFFFFFu; uint64_t cur = 0; uint16_t nret = 0; static LONG n;
    if (!(mission || away || old || object || lone) || !TgVmPeek(ctx, &text, &sub, &cur, &nret) || (text != 0x3E0C230 && text != 0x3E8D85E)) return o_tg_cw2(ctx);
    const float d = object ? TgDist(g_tg.pos) : -1.0f;
    const char* said = away ? "dropped (an enemy is there)" : "dropped (an earlier run's object)";
    if (mission) { if (!TgMissionTake(&q, "script")) return o_tg_cw2(ctx); said = "its page instead"; }
    else if (lone) { if (!TgAbandonedTake("script")) return o_tg_cw2(ctx); said = "on the way home"; }
    else if (object) {
        if (sub != g_tg.id && !TgNear(g_tg.pos)) {
            g_tg_native = TgStamp(GetTickCount());  // safety net: a native box is opening while our gate is up
            if (InterlockedIncrement(&n) <= 60) Log("GATE diag: script end-mission box NOT blocked (text 0x%X, gadget %p sub %u, gate id %u, player %.0f u from the gate)", text, (void*)cur, sub, g_tg.id, d);
            return o_tg_cw2(ctx);
        }
        int page; const int r = TgObjectUse(&q, &page); said = TgSaid(TgFightOn(&q), page, r);
    }
    *(volatile int32_t*)(B + Grva(0x44BAE44)) = -1;  // GetButtonNumLastCommonWindow: no button -> the script re-arms its interaction
    if (InterlockedIncrement(&n) <= 60) Log("GATE: script end-mission box (OpenCommonWindowTwoButton 23F8CC0, text 0x%X, gadget %p sub %u, gate id %u, player %.0f u) BLOCKED #%ld: %s", text, (void*)cur, sub, g_tg.id, d, n, said);
    TgVmPop(ctx);  // the native's own arg read: the script stack drops the 4 args once
    return nret;
}

static void TgHooked(int ok, const char* what) {
    if (ok) { Log("hook %s ok (Return object)", what); return; }
    char f[96]; snprintf(f, sizeof f, "hook %s", what);
    Log("hook %s: not found or prologue mismatch, not hooked", what); PSkip_Off("Trips", f, "the Return object's page");  // #163749
}
static void TgHooks(void) {  // the tool's worker, once
    static const uint8_t rrp[15] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x68, 0x10, 0x48, 0x89, 0x70, 0x18};
    static const uint8_t ecp[15] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10, 0x48, 0x89, 0x70, 0x18, 0x48, 0x89, 0x78, 0x20};  // 12A1F80 v2.02 & 23F8CC0
    static const uint8_t ecp_dlc2[15] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10, 0x48, 0x89, 0x70, 0x18, 0x4C, 0x89, 0x70, 0x20};  // 12A1F80 DLC2 (saves r14 instead of rdi)
    static const uint8_t pmp[14] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x55, 0x48, 0x8D, 0xAC, 0x24, 0xE0, 0xFE, 0xFF, 0xFF};
    static const uint8_t dop[16] = {0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0x6C, 0x24, 0x90};
    int ch = 0, rc = 0;
    TgHooked(HOOK_IF(o_tg_reqret, 0x22396D8, rrp, 15, 15, h_tg_reqret), "MissionRequestReturn 22396D8");
    TgHooked(HookChainIf((void**)&o_tg_endconf, 0x12A1F80, ecp, 15, 7, (void*)h_tg_endconf, &ch, &rc) ||
             HookChainIf((void**)&o_tg_endconf, 0x12A1F80, ecp_dlc2, 15, 7, (void*)h_tg_endconf, &ch, &rc), "EndMissionConfirmOpen 12A1F80");
    TgHooked(HOOK_IF(o_tg_pmdec1, 0x1DAE4E0, pmp, 14, 14, h_tg_pmdec1), "PauseMenuDecide 1DAE4E0");
    TgHooked(HOOK_IF(o_tg_pmdec2, 0x1DB58B0, pmp, 14, 14, h_tg_pmdec2), "PauseMenuDecide 1DB58B0");
    TgHooked(Grva(0x5A4B04) && Grva(0x310C18) && Grva(0x705218) && Grva(0x7073FC) && HOOK_IF(o_tg_dlgopen, 0x348274, dop, 16, 16, h_tg_dlgopen), "DialogOpen 348274");
    TgHooked(Grva(0x44BAE44) && HookChainIf((void**)&o_tg_cw2, 0x23F8CC0, ecp, 15, 7, (void*)h_tg_cw2, &ch, &rc), "OpenCommonWindowTwoButton 23F8CC0");
    static const uint8_t hop[8] = {0x8B, 0x91, 0xB0, 0x00, 0x00, 0x00, 0x85, 0xD2};  // mov edx, [rcx+B0h]; test edx, edx
    const int one = HookChainIf((void**)&g_tg_pressNext, 0x2251A78, hop, 8, 6, (void*)TgPressAsk, &ch, &rc);
    Log(one ? "GATE: one press is enough at the Return object" : "GATE: the time to hold the button was not found on this game version: the Return object needs the game's own hold");
}
