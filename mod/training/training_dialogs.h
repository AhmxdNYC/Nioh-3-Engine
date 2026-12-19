#include "../shared/n3modules.h"  // N3ModA/W: module .dll first, then the layout-1 root .asi (TASK #197037)
static void h_reqret(const uint32_t* p, uint8_t f) {
    void* ra = __builtin_return_address(0);
    if (g_en.confirmed) {
        Log("ENTER native exit: mission=0x%X route=%d; clean Training session and pass through MissionRequestReturn", g_en.row ? g_en.row->mission : 0, g_en.route);
        g_en.active = 0; g_en.confirmed = 0; g_en.route = 0;
        g_sp.active = 0; g_vf.active = 0; g_vf.respawnAt = 0;
        if (g_tr.active) TrainStop("native mission exit");
        else FightFinish(PlayerDeadNow() ? FL_LOSS : FL_QUIT);
        g_gate.up = g_gate.session = g_gate.tried = 0;
        g_gate_again = 0; g_rh.want = 0; g_home.valid = 0;
        if (p_osdMask) p_osdMask(0, 0);
        o_reqret(p, f);
        return;
    }
    {   // 2.0.16-test10: a post-clear Return object left standing in a rush arena reused in place (no load): not a mission end mid-rush
        float q[4]; float d = -1.0f;
        if (g_rf.gateWorld && PlayerPos(q)) { const float mx = q[0] - g_rf.gatePos[0], mz = q[2] - g_rf.gatePos[2]; d = sqrtf(mx * mx + mz * mz); }
        if (RushGateSwallow(g_tr.active && g_rf.session, g_rf.gateWorld, CurWorld(), d)) {
            Log("GATE: MissionRequestReturn (caller +%llX) at the post-clear Return object during a Boss Rush fight: ignored", (unsigned long long)((uintptr_t)ra - B));
            return;
        }
    }
    if (!g_en.confirmed && g_cfg_gate && g_gate.up && g_tr.active && !g_rh.active) {
        if (GateBossAlive() && !g_cfg_gate_always) { Log("GATE: MissionRequestReturn from %p while the boss is alive: ignored (gate is inactive during a fight)", (void*)((uintptr_t)ra - B)); return; }        int r = GateUse(); Log("GATE: MissionRequestReturn (caller +%llX) diverted to the gate choice -> %d", (unsigned long long)((uintptr_t)ra - B), r); return;
    }
    o_reqret(p, f);
}
// #9909 (mark_025821_305_freeze.jpg: our gate page AND the native 'This will end the mission. Proceed?' Yes/No at once): the input mask only hides
// the XInput face buttons, so any other way the game sees an interact (keyboard, a pad read outside XInputGetState, an A already latched) still opened
// the native box. Game-side fix, independent of the input path: the box is built by EndMissionConfirmOpen 12A1F80(ctx, action) for action 0x2613
// (text 0x3E0C230 'This will end the mission. Proceed?' / 0x3C96C71 'You are about to abandon the mission...', Yes 0x3DB0E79 / No 0x3CD8F47, opened
// through the choice box 2806FD4; callers 1EC0E10 (passes 0x2613), 282FE6C / 2834370 (gadget action from the record)). While our Return gate is up
// in a training session the 0x2613 request is swallowed (the box never opens) and our gate page opens instead (unless it is already open or the
// boss is alive). [Return] ReturnGateBlockNativePrompt (default 1; 0 = old behaviour). Other actions (0x536 / 0x196D / 0x359E / 0x4A55 / 0x576B /
// 0x604E) are untouched; the pause menu's own end-mission entries (1DAE4E0 / 1DB58B0) are handled by #10020 below.
typedef uint64_t (*EndConfFn)(void*, int);
static EndConfFn o_endconf; static int g_cfg_gate_block = 1; static volatile LONG g_endconf_n;
// #78735: a live Waves row owns the scroll's end object, the same box a Boss Match row owns.
static int ScrollGateLive(void) {
    static int (*f)(void); static int tried;
    if (!tried) { HMODULE rm = N3ModA("Nioh3BossRematch"); if (rm) { f = (int (*)(void))GetProcAddress(rm, "Nioh3BossRematch_WavesGate"); tried = 1; } }
    return f ? f() : 0;
}
static uint64_t h_endconf(void* ctx, int action) {
    if (action == 0x2613 && g_cfg_gate_block && g_cfg_gate && (Nioh3Training_NativeGateMission() || ScrollGateLive())) {
        if (!GateMenuOpen() && (!g_gate_tUse || GetTickCount() - g_gate_tUse >= 1500)) GateUse();
        Log("GATE: native Boss Match end-mission action replaced by our gate page");
        return 0;
    }
    int nearGate = 0;  // #9983: the box opened by itself near the gate with no 0x2613 call logged -> the gate record's own action id differs; any action while the player is at the gate counts
    if (action != 0x2613 && g_cfg_gate_block && !g_en.confirmed && g_cfg_gate && g_gate.up && g_tr.active && !g_rh.active) { float q[4]; if (PlayerPos(q)) { float mx = q[0] - g_gate.pos[0], mz = q[2] - g_gate.pos[2]; nearGate = sqrtf(mx * mx + mz * mz) < 600.0f; } }
    if ((action == 0x2613 || nearGate) && g_cfg_gate_block && !g_en.confirmed && g_cfg_gate && g_gate.up && g_tr.active && !g_rh.active) {
        void* ra = __builtin_return_address(0); LONG n = InterlockedIncrement(&g_endconf_n);
        int boss = GateBossAlive() && !g_cfg_gate_always, page = GateMenuOpen(), r = -1;  // #13255: with ReturnGateAlways a fight does not block our page
        if (!boss && !page) { g_gate.tIn = 0; g_gate.left = 0; r = GateUse(); }
        if (n <= 50) { float q[4]; float d = -1.0f; if (PlayerPos(q)) { float mx = q[0] - g_gate.pos[0], mz = q[2] - g_gate.pos[2]; d = sqrtf(mx * mx + mz * mz); }
            Log("GATE: native end-mission prompt (action 0x%X, caller +%llX, player %.0f u from the gate) blocked #%ld: %s", (unsigned)action, (unsigned long long)((uintptr_t)ra - B), d, n,
                boss ? "boss alive, nothing opened" : page ? "our gate page already open" : r >= 0 ? "our gate page opened instead" : "?"); }
        return 0;
    }
    if (g_cfg_gate && g_gate.up) { DWORD tn = GetTickCount(); g_gate_nat_t = tn ? tn : 1; }  // #13796 safety net
    if (g_cfg_gate && g_gate.up) { static LONG nO; if (InterlockedIncrement(&nO) <= 40) Log("GATE diag (#9978): EndMissionConfirmOpen action 0x%X NOT blocked (caller +%llX, tr.active %d, rh.active %d, block %d) - this opens a native box while our gate is up", action, (unsigned long long)((uintptr_t)__builtin_return_address(0) - B), g_tr.active, g_rh.active, g_cfg_gate_block); }
    return o_endconf(ctx, action);
}
// #10020 (mark_033810_846_freeze.jpg, log 03:37:28-03:38:10: the 'This will end the mission. Proceed?' box opened near the gate, h_endconf never logged, not even
// its diag): static RE, text 0x3E0C230 is loaded in only three functions: 12A1F80 (hooked above) and the pause menu's two 'decide' handlers PauseMenuDecide
// 1DAE4E0 (reached from the vtable slot 1DB8920 when the cursor row changed) and 1DB58B0 (vtable slot, row read through menu+0x3C0 vfunc +0x70). Both: state
// menu+0x3C8 == 1, menu+0x3E8 / +0x404 clear, entry id = ((int*)menu+0x3D0)[row]; id 3 = end mission -> Yes/No through the choice box 2806FD4 (short text
// 0x3E0C230 or 0x3C96C71 'abandon'). So the box came from the pause menu path, not from the gadget. While our gate is up in a training session and the
// player is within 600 u of it, entry 3 is swallowed (menu state untouched, no box) and our gate page opens instead. Other entries run natively.
typedef void (*PmDecideFn)(void*);
static PmDecideFn o_pmdec1, o_pmdec2; static volatile LONG g_pmdec_n;
static __attribute__((noinline)) int PmDecideSwallow(void* m, int viaVfunc, void* ra, const char* which) {
    if (!(g_cfg_gate_block && !g_en.confirmed && g_cfg_gate && g_gate.up && g_tr.active && !g_rh.active)) return 0;
    float q[4], d; if (!PlayerPos(q)) return 0;
    { float mx = q[0] - g_gate.pos[0], mz = q[2] - g_gate.pos[2]; d = sqrtf(mx * mx + mz * mz); } if (d >= 600.0f) return 0;
    int id = -1;
    __try { uint8_t* p = (uint8_t*)m; const uint32_t pm = TrIsDlc2() ? 4u : 0u;
        if (*(int*)(p + 0x3C8) != 1 || *(uint8_t*)(p + 0x3E8) || *(uint8_t*)(p + 0x404u + pm)) return 0;
        int row = *(int*)(p + 0x3FCu + pm);
        if (viaVfunc) { void* lst = *(void**)(p + 0x3C0); if (!lst) return 0; row = ((int (*)(void*))(*(void***)lst)[0x70 / 8])(lst); }
        int* ids = *(int**)(p + 0x3D0); if (!ids || row < 0) return 0; id = ids[row];
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    if (id != 3) return 0;
    LONG n = InterlockedIncrement(&g_pmdec_n); int boss = GateBossAlive() && !g_cfg_gate_always, page = GateMenuOpen(), r = -1;  // #13255
    if (!boss && !page) { g_gate.tIn = 0; g_gate.left = 0; r = GateUse(); }
    if (n <= 50) Log("GATE: native end-mission prompt from the pause menu (%s, entry 3, caller +%llX, player %.0f u from the gate) blocked #%ld: %s", which,
        (unsigned long long)((uintptr_t)ra - B), d, n, boss ? "boss alive, nothing opened" : page ? "our gate page already open" : r >= 0 ? "our gate page opened instead" : "?");
    return 1;
}
static void h_pmdec1(void* m) { if (PmDecideSwallow(m, 0, __builtin_return_address(0), "PauseMenuDecide 1DAE4E0")) return; o_pmdec1(m); }
static void h_pmdec2(void* m) { if (PmDecideSwallow(m, 1, __builtin_return_address(0), "PauseMenuDecide 1DB58B0")) return; o_pmdec2(m); }
// #10022 (user #10021/#10022: the box still opened after cdbb866/ae25528, no h_endconf line): lowest common chokepoint. Every Yes/No box in the game is
// opened by DialogOpen 348274(mgr = [g+0x6C8], std::wstring text BY VALUE, a3 (dtor 705218), a4 (dtor 7073FC), u128* hashes, int, u8); its only 3 callers
// are YesNoBox 347FE8 (30 callers, generic Yes 0x3DB0E79 / No 0x3CD8F47), ChoiceBox 2806FD4 (EndMissionConfirmOpen 12A1F80, PauseMenuDecide 1DAE4E0 /
// 1DB58B0, ...) and 2807094. Text 0x3E0C230 'This will end the mission. Proceed?' / 0x3C96C71 'You are about to abandon the mission' is only loaded in
// 12A1F80 / 1DAE4E0 / 1DB58B0, but a data-driven path would still pass through 348274, so the box is matched here by its TEXT (localized strings of
// those ids via TextGetById 5A4B04, prefix match; plus 'end the mission' / 'abandon the mission' in the English text). While our gate is up in a training
// session and (player < 600 u from the gate, or our gate page is open, or it was requested < 1500 ms ago) the box is dropped: the by-value args are
// destroyed exactly as 348274's own epilogue does (310C18 text, 705218 a3, 7073FC a4) and nothing opens. Every DialogOpen while the gate is up is logged
// (text, blocked or not, 5-frame stack as module offsets) so the real route shows in the log. [Return] ReturnGateBlockDialog (default 1).
typedef void (*DlgOpenFn)(void*, void*, void*, void*, void*, int, uint8_t);
static DlgOpenFn o_dlgopen; static int g_cfg_gate_dlg = 1; static volatile LONG g_dlg_n, g_dlg_blk;
static const wchar_t* WsData(const uint8_t* ws) { uint64_t cap = *(const uint64_t*)(ws + 0x18); return cap >= 8 ? *(const wchar_t* const*)ws : (const wchar_t*)ws; }
static int WsPrefix(const wchar_t* s, const wchar_t* p) { if (!s || !p || !*p) return 0; for (; *p; ++s, ++p) if (*s != *p) return 0; return 1; }
static int WsHasA(const wchar_t* s, const char* a) {  // ASCII case-insensitive substring
    if (!s) return 0; size_t n = strlen(a);
    for (int i = 0; s[i] && i < 512; ++i) { size_t k = 0; while (k < n && s[i + k] && (s[i + k] | 0x20) == (wchar_t)(a[k] | 0x20)) ++k; if (k == n) return 1; }
    return 0;
}
static __attribute__((noinline)) void h_dlgopen(void* mgr, void* text, void* a3, void* a4, void* a5, int a6, uint8_t a7) {
    if (g_cfg_gate_dlg && !g_en.confirmed && g_cfg_gate && g_gate.up && g_tr.active && !g_rh.active && text) {
        const wchar_t* s = 0; int endm = 0;
        __try { s = WsData((const uint8_t*)text);
            static const uint32_t ids[3] = {0x3E0C230, 0x3C96C71, 0x26AC231};
            for (int i = 0; i < 3 && !endm; ++i) { const wchar_t* t = ((const wchar_t* (*)(uint32_t))(B + Grva(0x5A4B04)))(ids[i]); endm = WsPrefix(s, t); }
            if (!endm) endm = WsHasA(s, "end the mission") || WsHasA(s, "abandon the mission");
        } __except (EXCEPTION_EXECUTE_HANDLER) { s = 0; endm = 0; }
        DWORD now = GetTickCount(); float q[4], d = -1.0f; if (PlayerPos(q)) { float mx = q[0] - g_gate.pos[0], mz = q[2] - g_gate.pos[2]; d = sqrtf(mx * mx + mz * mz); }
        int page = GateMenuOpen(), recent = g_gate_tUse && now - g_gate_tUse < 1500, nearG = d >= 0.0f && d < 600.0f;
        int block = endm && (nearG || page || recent);
        void* fr[6] = {0}; USHORT k = RtlCaptureStackBackTrace(1, 6, fr, 0); char st[160] = ""; size_t L = 0;
        for (USHORT i = 0; i < k && L < sizeof st - 20; ++i) { uintptr_t a = (uintptr_t)fr[i]; L += (size_t)snprintf(st + L, sizeof st - L, "%s%llX", i ? " < " : "", (unsigned long long)(a >= B && a - B < 0x6000000 ? a - B : a)); }
        char tx[72] = "?"; if (s) { __try { int i = 0; for (; s[i] && i < 70; ++i) tx[i] = s[i] < 0x80 && s[i] >= 0x20 ? (char)s[i] : '.'; tx[i] = 0; } __except (EXCEPTION_EXECUTE_HANDLER) { strcpy(tx, "?"); } }
        LONG n = InterlockedIncrement(&g_dlg_n);
        if (block) {
            int boss = GateBossAlive() && !g_cfg_gate_always, r = -1; LONG nb = InterlockedIncrement(&g_dlg_blk);  // #13255
            if (!boss && !page && !recent) { g_gate.tIn = 0; g_gate.left = 0; r = GateUse(); }
            if (nb <= 60) Log("GATE: native end-mission box at DialogOpen 348274 BLOCKED #%ld ('%s', player %.0f u from the gate, page %d, page requested %lu ms ago, stack %s): %s", nb, tx, d, page,
                g_gate_tUse ? now - g_gate_tUse : 0, st, boss ? "boss alive, nothing opened" : page || recent ? "our gate page already open/opening" : r >= 0 ? "our gate page opened instead" : "?");
            __try { ((void (*)(void*))(B + Grva(0x310C18)))(text); ((void (*)(void*))(B + Grva(0x705218)))(a3); ((void (*)(void*))(B + Grva(0x7073FC)))(a4); }
            __except (EXCEPTION_EXECUTE_HANDLER) { Log("GATE: DialogOpen drop: arg destructor faulted %08lX", GetExceptionCode()); }
            return;
        }
        g_gate_nat_t = now ? now : 1;  // #13796 safety net: a native box is opening while our gate is up
        if (n <= 60) Log("GATE diag (#10022): DialogOpen 348274 NOT blocked ('%s', end-mission text %d, player %.0f u from the gate, page %d, stack %s)", tx, endm, d, page, st);
    }
    o_dlgopen(mgr, text, a3, a4, a5, a6, a7);
}
// notes/native-endmission-box-source.md (static RE, pc/native-box-source): the hooks above never fired because the box at the Return object is opened by
// the clear gadget's own SCRIPT (archive_16 G_CLEAR_GADGET: SubID 10/11/12 -> UI::OpenCommonWindowTwoButton(text 0x3E0C230 / variant 0x3E8D85E)),
// gadget-script native 0x23F8CC0(ctx) -> CommonWindowOpen 2806F80 -> DialogShow 348B90 (not 348274). Native body: reader 1399B0(rd, ctx);
// result global 0x44BAE44 = -1; arg i via 139904(rd, &i) (arg0 = text id); returns *(u16*)(rd+0x10C). The script then waits on UI::IsOpenCommonWindow and
// reads UI::GetButtonNumLastCommonWindow (= 0x44BAE44): 0 = Yes -> mission end, anything else -> back to its interaction wait. So while our gate is up,
// for the end-mission text from the gate gadget (current gadget [0x45BA228], type check 3624D4, SubID +0x110 == g_gate.id, or player < 600 u from the
// gate) the box is not opened, the result is set to -1 ('no button'), our gate page opens instead, and the native returns 0 values like the original.
// [Return] ReturnGateHookScriptBox (default 1).
typedef uint64_t (*Cw2Fn)(void*);
static Cw2Fn o_cw2; static int g_cfg_gate_cw2 = 1; static volatile LONG g_cw2_n;
// #91781 (blank Dojo 'Conclude Duel' box, pc/1 #91274): the arg reader 1399B0 -> 13BDB0 POPS the native's args (13BFC5: [vm+0x20] top -= argc,
// vm = [ctx+8]). Peeking and then calling o_cw2 made the original read the 4 slots below its args -> TextGetById(garbage) -> blank title and Yes/No
// rows on every passed-through box (duel 65585054, fight 65930289, not-ours end-mission) and a 4-slot short script stack. Cw2Peek now puts the top
// back; only the blocked path consumes the args once (Cw2Pop), exactly like the native would.
static uint64_t* Cw2Top(void* ctx) { uint64_t vm = *(uint64_t*)((uint8_t*)ctx + 8); return vm ? *(uint64_t**)(vm + 0x20) : 0; }
static void Cw2Pop(void* ctx) {
    __try { __attribute__((aligned(16))) uint8_t rd[0x140]; memset(rd, 0, sizeof rd); ((void* (*)(void*, void*))(B + Grva(0x1399B0)))(rd, ctx); }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
}
static __attribute__((noinline)) int Cw2Peek(void* ctx, uint32_t* text, uint32_t* sub, uint64_t* cur, uint16_t* nret) {
    uint64_t* topp = 0; uint64_t t0 = 0;
    __try { topp = Cw2Top(ctx); if (!topp) return 0; t0 = *topp; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    if (!Grva(0x45BA228) || !Grva(0x1399B0) || !Grva(0x139904) || !Grva(0x3624D4)) return 0;  // #194914: not on this build (B + 0 = PE header)
    int ok = 0;
    __try {
        __attribute__((aligned(16))) uint8_t rd[0x140]; memset(rd, 0, sizeof rd);
        ((void* (*)(void*, void*))(B + Grva(0x1399B0)))(rd, ctx);
        uint32_t i0 = 0; *text = ((uint32_t (*)(void*, uint32_t*))(B + Grva(0x139904)))(rd, &i0);
        *nret = *(uint16_t*)(rd + 0x10C);
        *cur = *(uint64_t*)(B + Grva(0x45BA228));
        uint64_t g = ((uint64_t (*)(uint64_t))(B + Grva(0x3624D4)))(*cur);
        *sub = g ? *(uint32_t*)(g + 0x110) : 0xFFFFFFFFu;
        ok = 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
    __try { *topp = t0; } __except (EXCEPTION_EXECUTE_HANDLER) {}  // never consume: the original (or Cw2Pop) reads the args itself
    return ok;
}
static __attribute__((noinline)) uint64_t h_cw2(void* ctx) {
    const int scroll = ScrollGateLive();
    const int native = Nioh3Training_NativeGateMission() != 0 || scroll;
    if (scroll) { uint32_t tx = 0, sb = 0; uint64_t cu = 0; uint16_t nr = 0; static LONG nd; if (Cw2Peek(ctx, &tx, &sb, &cu, &nr) && tx != 0x3E0C230 && tx != 0x3E8D85E && InterlockedIncrement(&nd) <= 20) Log("GATE diag: scroll box text 0x%X not caught (gadget %p sub %u)", tx, (void*)cu, sb); }
    if (g_cfg_gate_cw2 && g_cfg_gate && !g_rh.active && (native || (!g_en.confirmed && g_gate.up && g_tr.active))) {
        uint32_t text = 0, sub = 0xFFFFFFFFu; uint64_t cur = 0; uint16_t nret = 0;
        if (Cw2Peek(ctx, &text, &sub, &cur, &nret) && (text == 0x3E0C230 || text == 0x3E8D85E)) {
            float q[4], d = -1.0f; if (PlayerPos(q)) { float mx = q[0] - g_gate.pos[0], mz = q[2] - g_gate.pos[2]; d = sqrtf(mx * mx + mz * mz); }
            int ours = (native && cur && sub != 0xFFFFFFFFu) || (!native && (sub == g_gate.id || (d >= 0.0f && d < 600.0f)));
            LONG n = InterlockedIncrement(&g_cw2_n);
            if (ours) {
                DWORD now = GetTickCount();
                int boss = !native && GateBossAlive() && !g_cfg_gate_always, page = GateMenuOpen(), recent = g_gate_tUse && now - g_gate_tUse < 1500, r = -1;
                if (!boss && !page && !recent) { g_gate.tIn = 0; g_gate.left = 0; r = GateUse(); }
                *(volatile int32_t*)(B + Grva(0x44BAE44)) = -1;  // GetButtonNumLastCommonWindow: no button -> the script re-arms its interaction
                if (n <= 60) Log("GATE: script end-mission box (OpenCommonWindowTwoButton 23F8CC0, text 0x%X, gadget %p sub %u, gate id %u, player %.0f u) BLOCKED #%ld: %s", text,
                    (void*)cur, sub, g_gate.id, d, n, boss ? "boss alive, nothing opened" : page || recent ? "our gate page already open/opening" : r >= 0 ? "our gate page opened instead" : "?");
                Cw2Pop(ctx);  // the native's own arg read: the script stack drops the 4 args once
                return nret;
            }
            g_gate_nat_t = GetTickCount() | 1;  // safety net: a native box is opening while our gate is up
            if (n <= 60) Log("GATE diag: script end-mission box NOT blocked (text 0x%X, gadget %p sub %u, gate id %u, player %.0f u from the gate)", text, (void*)cur, sub, g_gate.id, d);
        }
    }
    return o_cw2(ctx);
}
// user #6781: temporary gold boss Ki bar. Boss gauge Ki row: BossGaugeRowsUpdate 1D21EF8 calls KiBarStyle 5D4434(charParam) at 1D220C1 -> KiRowWidget 235F9A4 ->
// KiWidgetAnimate 235F40C plays bar style anim 0x20 (style 1) or 0x21 (style 0). The colour itself lives in the layout's VertexColor FCurves (no direct colour field
// found statically). This call-site hook only stamps 'boss Ki row drawn now' (native style kept); the tint itself is GoldQuad below (UiQuadBuild vertex colours).
static int g_cfg_goldki = 1; static volatile DWORD g_ki_seen; static int g_gold_hooked;
// #31 (reports-triage-79081): a garbage charParam (0x9000057B1) faulted inside KiBarStyle at [rcx+0x80]. Guard: reject non-canonical/low pointers and
// catch a fault in the native call; then keep the last good style (or 0) so the HUD row still draws and the game does not crash.
static volatile LONG g_ki_bad; static uint8_t g_ki_last;
