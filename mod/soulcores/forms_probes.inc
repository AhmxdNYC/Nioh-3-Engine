// forms_probes.inc - SC / seal probes, Tenshin input, spirit pin (bosslog.cpp 901-1252).
// Moved from Boss Rematch into Nioh3SoulCores.dll (tools plan S25). Part of forms.cpp's one translation unit: included inside
// namespace addon::bosslog (anonymous), same text as before.
// SC probe (same [Debug] InvLog switch): who runs while a soul core / item is used. Logs the first 4 args and up to 4 return addresses
// above the hook (a call chain; function starts via pdata) for EffectCreate (r8 = effect id), 1320F2C and 23CBF9C. 60 lines/s.
// Declared here so the log gate below can see them (the rest of the SealIdle state stays with SealIdleEnd).
std::atomic<int> g_scProbes{0};  // pc #56435 [Spirit] Probes: 0 = CoreProbe/SealProbe/TenshinInput/TenshinForm/ChrCreated not installed
std::atomic<int> g_sieLog{1};    // [Spirit] SealIdleLog (default 1). Shipped ini sets 0. ScLog + FH4perf log only when this or Probes is on.
PerSecCap g_scCap;  // shared by every HkSc<N>
template <int N>
void HkSc(uint64_t a, uint64_t b, uint64_t c, uint64_t d, const uint64_t* sp) {
    if (N == 4) {  // GSpiritWork 2916C5C: rcx = the spirit manager; keep it for `rm spirit status|spawn|pin`
        char np[64], rp[32];
        snprintf(np, sizeof(np), "spirit note %llX", (unsigned long long)a);
        addon::rematch::Command(np, rp, sizeof(rp));
    }
    if (N == 6 && CallerRva(sp) == 0x65ADA6) addon::rematch::SpiritSpawnNote(a, (uint32_t)b);  // #54000: first motion of a 65A8A8 chr spawn
    // EffectCreate (and the other ScLog names) fire about every frame once FormKey installs these hooks.
    // Shipped ini has Probes=0 and SealIdleLog=0, so the log stays off. The notes above still run.
    if (!g_scProbes.load() && !g_sieLog.load()) return;
    static const char* const kName[] = {"EffectCreate", "fn1320F2C", "fn23CBF9C", "GSpiritReq", "GSpiritWork", "AsyncLoad", "MotionReq"};
    const double t = Now();
    if (g_scCap.Over((int64_t)t, 60)) return;
    char via[200] = "";
    size_t vl = 0;
    int found = 0;
    for (int k = 0; k < 72 && found < 4; ++k) {
        const uint64_t v = StackArg(sp, k);
        if (!LooksLikeRet(v)) continue;
        vl += (size_t)snprintf(via + vl, sizeof(via) - vl, " +%llX(fn %X)", (unsigned long long)(v - g_base), FnStart(v));
        ++found;
    }
    Log("ScLog %s a=%llX b=%llX c=%llX(%u) d=%llX via%s t=%.3f", kName[N], (unsigned long long)a, (unsigned long long)b,
          (unsigned long long)c, (unsigned)c, (unsigned long long)d, vl ? via : " -", t);
}

// Core-form probe (pc #46959): B611BC / 29EF38 args + 0x40 bytes behind rcx/rdx/r8, so core 0xF vs 0x111 can be diffed in the log.
template <int N>
void HkCoreProbe(uint64_t a, uint64_t b, uint64_t c, uint64_t d, const uint64_t* sp) {
    static PerSecCap cap;
    if (cap.Over((int64_t)Now(), 20)) return;
    char via[200] = "";
    size_t vl = 0;
    int found = 0;
    for (int k = 0; k < 72 && found < 4; ++k) {
        const uint64_t v = StackArg(sp, k);
        if (!LooksLikeRet(v)) continue;
        vl += (size_t)snprintf(via + vl, sizeof(via) - vl, " +%llX(fn %X)", (unsigned long long)(v - g_base), FnStart(v));
        ++found;
    }
    char ha[0x40 * 3 + 4], hb[0x40 * 3 + 4], hc[0x40 * 3 + 4];
    Hex(ha, sizeof(ha), a, 0x40);
    Hex(hb, sizeof(hb), b, 0x40);
    Hex(hc, sizeof(hc), c, 0x40);
    const char* nm = N == 0 ? "B611BC" : "29EF38";
    Log("CoreProbe %s a=%llX b=%llX c=%llX d=%llX via%s t=%.3f", nm, (unsigned long long)a, (unsigned long long)b, (unsigned long long)c,
          (unsigned long long)d, vl ? via : " -", Now());
    Log("CoreProbe %s [a]=%s", nm, ha);
    Log("CoreProbe %s [b]=%s", nm, hb);
    Log("CoreProbe %s [c]=%s", nm, hc);
}

// Seal-path probe (pc #53994): who queues the two chrs the Summoning Seal spawns (MotionReq C52/4E5C come from the queue flush
// 5BCBAC -> 65A8A8, so the requester is not on that stack). Deep chain (12 return addrs over 400 slots) + desc dump at: 65A8A8 chr spawn
// (rdx = desc: [0] id, [4] resolved id, +6C/+70 first motion), 68157C / 5BA648 queue insert (rcx / rdx = desc), 322468 / 3203EC item-use
// path that fires the gold-burst effect. 20 lines/s and 300 lines total per hook.
template <int N>
void HkSeal(uint64_t a, uint64_t b, uint64_t c, uint64_t d, const uint64_t* sp) {
    if (N == 0 && b > 0x10000) {  // #54190: desc[0] = chr id of this spawn, for [Spirit] FormKey
        uint32_t d0 = 0;
        if (Rd(b, d0)) FormKeySealDesc(d0);
    }
    if (!g_scProbes.load()) return;
    static const char* const kNm[] = {"ChrSpawn65A8A8", "SpawnReq68157C", "ListIns5BA648", "Item322468", "Item3203EC"};
    static PerSecCap cap;
    static std::atomic<int> total{0};
    if (cap.Over((int64_t)Now(), 20) || total.fetch_add(1) >= 300) return;
    char via[600] = "";
    size_t vl = 0;
    int found = 0;
    for (int k = 0; k < 400 && found < 12 && vl + 40 < sizeof(via); ++k) {
        const uint64_t v = StackArg(sp, k);
        if (!LooksLikeRet(v)) continue;
        vl += (size_t)snprintf(via + vl, sizeof(via) - vl, " +%llX(fn %X)", (unsigned long long)(v - g_base), FnStart(v));
        ++found;
    }
    Log("SealProbe %s a=%llX b=%llX c=%llX d=%llX via%s t=%.3f", kNm[N], (unsigned long long)a, (unsigned long long)b, (unsigned long long)c,
          (unsigned long long)d, vl ? via : " -", Now());
    const uint64_t desc = N == 0 || N == 2 ? b : N == 1 ? a : 0;
    char h[0x40 * 3 + 4];
    if (desc) {
        for (uint64_t off = 0; off < 0x120; off += 0x40) {
            Hex(h, sizeof(h), desc + off, 0x40);
            Log("SealProbe %s desc+%03llX=%s", kNm[N], (unsigned long long)off, h);
        }
    } else {
        Hex(h, sizeof(h), a, 0x40);
        Log("SealProbe %s [a]=%s", kNm[N], h);
        Hex(h, sizeof(h), b, 0x40);
        Log("SealProbe %s [b]=%s", kNm[N], h);
    }
}

// ally #54196: log only. 65A8A8 calls 2BFA04 (new chr, rbx) and then 3578E0(chr, desc+0x10) at 65A992, so 3578E0 entered from 65A997 is the
// first point after the chr exists. 65B2C0(desc[0]) is not a model lookup: it hands out a free chr handle id in 0x1388..0x2326 (unique key id<<4
// in mgr+B98), kept in 65A8A8's local [rsp+0x64] (= entry sp+8+0x64 here). Logs desc[0], that id, the chr's model slot [chr+0x50]+8+idx*8
// (idx [M+0xA0]) and the player's, so pc can see whether the new chr already shares the player's model at creation.
uint32_t FkPlayerSlot0Off();
void HkChrCreated(uint64_t a, uint64_t b, uint64_t, uint64_t, const uint64_t* sp) {
    if (StackArg(sp, 0) - g_base != 0x65A997) return;
    static std::atomic<int> n{0};
    if (n.fetch_add(1) >= 60) return;
    const uint64_t desc = b - 0x10, frame = (uint64_t)sp + 8;
    uint32_t id0 = 0, id4 = 0, hid = 0, m6c = 0;
    Rd(desc, id0); Rd(desc + 4, id4); Rd(frame + 0x64, hid); Rd(desc + 0x6C, m6c);
    auto slot = [](uint64_t chr, uint64_t& M, uint32_t& idx, uint64_t& m0, uint64_t& m1, uint64_t& act) {
        M = 0; idx = 0; m0 = m1 = act = 0;
        if (!chr || !Rd(chr + 0x50, M) || !M) return;
        Rd(M + 0xA0, idx); Rd(M + 8, m0); Rd(M + 0x10, m1);
        if (idx <= 7) Rd(M + 8 + (uint64_t)idx * 8, act);
    };
    uint64_t cM, c0, c1, ca, pM, p0, p1, pa;
    uint32_t ci, pi;
    slot(a, cM, ci, c0, c1, ca);
    uint64_t pt = 0, pch = 0;  // PlayerCharacterGet(0) = [[g:PlayerTab] + slot0Off]
    if (const uint64_t g = (uint64_t)Site("g:PlayerTab")) { if (Rd(g, pt) && pt) Rd(pt + FkPlayerSlot0Off(), pch); }
    slot(pch, pM, pi, p0, p1, pa);
    Log("ChrCreated 65A8A8 desc[0]=%X desc[4]=%X id65B2C0=%X motion=%X chr=%llX M=%llX idx=%u slot=%llX m0=%llX m1=%llX | player chr=%llX M=%llX idx=%u "
        "slot=%llX m0=%llX m1=%llX same=%d t=%.3f",
        id0, id4, hid, m6c, (unsigned long long)a, (unsigned long long)cM, ci, (unsigned long long)ca, (unsigned long long)c0, (unsigned long long)c1,
        (unsigned long long)pch, (unsigned long long)pM, pi, (unsigned long long)pa, (unsigned long long)p0, (unsigned long long)p1, ca && ca == pa, Now());
}

// Tenshin input: the game's local input path 2E6C34 (state = rcx; input-command word [state+0x1068], bit 0xE = NIOH_TENSHIN). TenshinGo() arms a
// one-shot: the next call gets the bit OR-ed in before the original runs, so the game's own path starts the form (Begin + activation motion).
std::atomic<int> g_tenGo{0};
std::atomic<uint32_t> g_tenForm{0};  // `rm tenshin form <hex>`: written to [state+0xA68] right before bit 0xE is OR'd (0 = leave)
std::atomic<uint32_t> g_tenSetForm{0};  // `rm tenshin setform <hex>`: game SetForm 0x74C2FC(state,id)+0x74C128(state,id) before bit 0xE (ally #47284)
std::atomic<uint64_t> g_tenState{0};
std::atomic<uint32_t> g_tenMove{0};  // `rm tenshin move <hex>`: game 0x66C4A8(state, id, 0, 0.0f) once on the next input state (soulcore-A experiment 2)
// 842FAC body (after its zero check): rcx = player data, edx = spirit id, r8b = active flag. The Tenshin Begin path passes the EQUIPPED id here.
void HkSpiritActive(uint64_t a, uint64_t b, uint64_t c, uint64_t, const uint64_t* sp) {
    Log("SpiritActive: pd=%llX id=%u(0x%X) flag=%u caller=+%llX t=%.3f", (unsigned long long)a, (unsigned)(uint32_t)b, (unsigned)(uint32_t)b,
          (unsigned)(c & 0xFF), (unsigned long long)(StackArg(sp, 0) - g_base), Now());
}
// Tenshin request (ally #47009): bit 0xE of [state+0x1068] = request id 0x4E in the bitset at state+0x1060, set by fc1a20(bits, id, 1) only inside
// 0x786C84 (at 0x786DA9) when the gauge/stock gates pass. The hook logs the caller + args + pad so the real binding shows up in the log.
std::atomic<int> g_tenReq{0};
WORD PadButtons(BYTE* lt, BYTE* rt) {
    using XGet = DWORD(WINAPI*)(DWORD, void*);
    static XGet xget = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        static const wchar_t* const kXi[] = {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll"};
        for (const wchar_t* dll : kXi)
            if (HMODULE m = GetModuleHandleW(dll)) { if (ControllerFeaturesOn()) xget = (XGet)GetProcAddress(m, "XInputGetState"); if (xget) break; }
    }
    if (lt) *lt = 0;
    if (rt) *rt = 0;
    if (!xget) return 0;
    struct { DWORD pkt; WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; } st = {};
    for (DWORD u = 0; u < 4; ++u)
        if (xget(u, &st) == 0) {
            if (lt) *lt = st.lt;
            if (rt) *rt = st.rt;
            return st.buttons;
        }
    return 0;
}
int TenshinReqCall(uint64_t bits) {
    const uint64_t fn = GameAt(Grva(0xFC1A20));
    if (!fn) { PSkip_Off("SoulCores", "Tenshin request call FC1A20 (game address not found)", nullptr); return 1; }  // #anybuild
    __try {
        ((void (*)(uint64_t, uint64_t, uint8_t))fn)(bits, 0x4E, 1);
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 1;
    }
}
std::atomic<uint32_t> g_fh4HideOff{0xB440}, g_fh4BlendOff{0xB444};
std::atomic<int> g_tenBody{0};  // `rm tenshin body <1|2|3>`: after go, log B440/[[st+50]+A0]/[[st+50]+10]; 2 also zeroes B440, 3 also sets slot A0=1 (ally #52022)
int g_tenBodyTick = 0;
int g_tenSfRet = 0;  // al returned by the last TenshinSetFormCall
int TenshinSetFormCall(uint64_t st, uint32_t id, int which) {
    const uint64_t fn = which ? GameAt(Grva(0x74C128)) : GameAt(Grva(kSetFormFn));
    if (!fn) { PSkip_Off("SoulCores", "Tenshin SetForm call (game address not found)", nullptr); return 1; }  // #anybuild
    __try {
        g_tenSfRet = ((uint8_t(*)(uint64_t, uint32_t))fn)(st, id);
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 1;
    }
}
int TenshinMoveCall(uint64_t st, uint32_t id) {
    const uintptr_t fn = GFn(Grva(0x66C4A8), "Tenshin move call 66C4A8 (game address not found)");
    if (!fn) return 1;
    __try {
        ((void (*)(uint64_t, uint32_t, uint32_t, float))fn)(st, id, 0, 0.0f);
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 1;
    }
}
void* (*g_itemDefOrig)(void*, uint64_t) = nullptr;
// call site 0x74C27F in RefreshForm 0x74C1DC: itemdef lookup for the equipped core; form id = [def+0x58] (ally #47284, pc2 #47448)
void* HkItemDefForm(void* tbl, uint64_t id) {
    void* r = g_itemDefOrig(tbl, id);
    uint32_t f = 0xFFFFFFFF;
    __try { if (r) f = *(uint32_t*)((uint8_t*)r + 0x58); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (const uint32_t fm = g_tenForm.load()) {  // 74C1DC runs inside 2E6C34 AFTER our A68 write and overwrites it from [def+0x58]: force the def's form id instead
        N3Page pg = {};
        __try { if (r && f != fm) { if (N3PageOpen(&pg, (uint8_t*)r + 0x58, 4, PAGE_READWRITE)) { *(uint32_t*)((uint8_t*)r + 0x58) = fm; N3PageClose(&pg); } Log("TenshinForm: itemdef %p form %X -> %X (forced)", r, f, fm); f = fm; } } __except (EXCEPTION_EXECUTE_HANDLER) { N3PageClose(&pg); }
    }
    Log("TenshinForm: RefreshForm itemid=%u (0x%X) itemdef=%p form[+58]=0x%X", (unsigned)(id & 0xFFFF), (unsigned)(id & 0xFFFF), r, f);
    return r;
}
void HkTenshinReq(uint64_t a, uint64_t b, uint64_t c, uint64_t, const uint64_t* sp) {
    static PerSecCap cap;
    if (cap.Over((int64_t)Now(), 30)) return;
    BYTE lt = 0, rt = 0;
    const WORD bt = PadButtons(&lt, &rt);
    Log("TenReq 786C84: ctrl=%llX edx=%u(0x%X) r8=%llX ra=+%llX(fn %X) pad=%04X lt=%u rt=%u t=%.3f", (unsigned long long)a, (unsigned)(uint32_t)b,
          (unsigned)(uint32_t)b, (unsigned long long)c, (unsigned long long)(StackArg(sp, 0) - g_base), FnStart(StackArg(sp, 0)), bt, lt, rt, Now());
}
// real-button trigger: hold L3 + R3 (both stick clicks), rising edge -> fill the gauge and arm the input bit
void TenPadTriggerTick() {
    using XGet = DWORD(WINAPI*)(DWORD, void*);
    static XGet xget = nullptr;
    static bool tried = false;
    static bool wasDown = false;
    if (!tried) {
        tried = true;
        static const wchar_t* const kXi[] = {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll"};
        for (const wchar_t* dll : kXi) {
            if (HMODULE m = GetModuleHandleW(dll)) { if (ControllerFeaturesOn()) xget = (XGet)GetProcAddress(m, "XInputGetState"); if (xget) break; }
        }
    }
    if (xget) {
        struct { DWORD pkt; WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; } st = {};
        bool down = false;
        for (DWORD u = 0; u < 4 && !down; ++u)
            if (xget(u, &st) == 0) down = (st.buttons & 0x0040) && (st.buttons & 0x0080);
        if (down && !wasDown) {
            char rp[128];
            addon::rematch::Command("tenshin fill", rp, sizeof(rp));
            g_tenGo.store(24);
            Log("TenshinInput: L3+R3 pressed -> fill %s + go", rp);
        }
        wasDown = down;
    }
}
// find the real binding: log the pad whenever bit 0xE of the input word turns on without us arming it; Y+B (rising edge) / `rm tenshin req` requests 0x4E
void TenBindTick(uint64_t a) {
    static bool wasSet = false, wasYB = false;
    uint32_t w0 = 0;
    const bool ours = g_tenGo.load() > 0;
    if (Rd(a + 0x1068, w0)) {
        const bool set = (w0 & 0x4000) != 0;
        if (set && !wasSet && !ours) {
            BYTE lt = 0, rt = 0;
            const WORD bt = PadButtons(&lt, &rt);
            Log("TenshinInput: NATURAL bit 0xE state=%llX word=%08X pad=%04X lt=%u rt=%u", (unsigned long long)a, w0, bt, lt, rt);
        }
        wasSet = set;
    }
    const WORD bt2 = PadButtons(nullptr, nullptr);
    const bool yb = (bt2 & 0x8000) && (bt2 & 0x2000);
    if (yb && !wasYB) { g_tenReq.store(1); Log("TenshinInput: Y+B pressed -> request 0x4E"); }
    wasYB = yb;
    if (g_tenReq.exchange(0)) {
        char rp[128];
        addon::rematch::Command("tenshin fill", rp, sizeof(rp));
        const int rc = TenshinReqCall(a + 0x1060);
        uint32_t w1 = 0;
        Rd(a + 0x1068, w1);
        Log("TenshinInput: fc1a20(state+0x1060,0x4E,1) rc=%d word %08X->%08X fill=%s", rc, w0, w1, rp);
    }
}
// spirit pin: keep the spawned guardian-spirit chr on the player (no-op unless `rm spirit pin`)
void TenSpiritPinTick() {
    static int n = 0;
    if ((++n & 3) == 0) {
        char rp[200];
        addon::rematch::Command("spirit tick", rp, sizeof(rp));
    }
}
void TenBodyTick(uint64_t a) {
    if (const int bm = g_tenBody.load()) {
        if (g_tenBodyTick++ < 240) {
            uint8_t b = 0xFF, a0 = 0xFF;
            uint64_t p50 = 0, q10 = 0;
            const uint32_t ho = g_fh4HideOff.load();
            Rd(a + ho, b);
            Rd(a + 0x50, p50);
            if (p50) { Rd(p50 + 0x10, q10); Rd(p50 + 0xA0, a0); }
            if (bm >= 2 && b) { uint8_t z = 0; WrBytes(a + ho, &z, 1); }
            if (bm >= 3 && p50 && a0 != 1) { uint8_t one = 1; WrBytes(p50 + 0xA0, &one, 1); }
            if ((g_tenBodyTick % 6) == 1) Log("TenshinBody[%d] t=%d B440=%u slotA0=%u [[st+50]+10]=%llX", bm, g_tenBodyTick, (unsigned)b, (unsigned)a0, (unsigned long long)q10);
        }
    }
}
void TenMoveTick(uint64_t a) {
    if (const uint32_t mv = g_tenMove.exchange(0)) {
        uint8_t b0 = 0xFF, b1 = 0xFF;
        uint64_t p50 = 0, q10 = 0;
        const uint32_t ho = g_fh4HideOff.load();
        Rd(a + ho, b0);
        Rd(a + 0x50, p50);
        if (p50) Rd(p50 + 0x10, q10);
        const int rc = TenshinMoveCall(a, mv);
        Rd(a + ho, b1);
        uint64_t q10b = 0;
        if (p50) Rd(p50 + 0x10, q10b);
        Log("TenshinMove: 66C4A8(state=%llX, %X) rc=%d state+B440 %u->%u [[state+50]+10] %llX->%llX", (unsigned long long)a, mv, rc, (unsigned)b0, (unsigned)b1,
            (unsigned long long)q10, (unsigned long long)q10b);
    }
}
void TenGoTick(uint64_t a) {
    if (g_tenGo.load() > 0 && g_tenGo.fetch_sub(1) > 0) {
        uint32_t w = 0;
        if (Rd(a + 0x1068, w)) {
            uint32_t a68 = 0;
            Rd(a + 0xA68, a68);
            const uint32_t fm = g_tenForm.load();
            if (fm) WrU32(a + 0xA68, fm);
            const uint32_t sf = g_tenSetForm.load();
            if (sf) {
                uint64_t t1d8a = 0, t1d8b = 0;
                Rd(a + 0x1D8, t1d8a);
                WrU32(a + 0xA68, 0);  // 74C608 returns early (al=0, no pack install) when the new id == [state+A68] (opus RE, pc #47700)
                const int r1 = TenshinSetFormCall(a, sf, 0);
                const int ret1 = g_tenSfRet & 0xFF;
                const int r2 = TenshinSetFormCall(a, sf, 1);
                uint32_t a68b = 0;
                Rd(a + 0xA68, a68b);
                Rd(a + 0x1D8, t1d8b);
                Log("TenshinInput: SetForm(%X) 74C2FC fault=%d ret=%d 74C128 fault=%d A68 %X -> %X state+1D8 %llX -> %llX", sf, r1, ret1, r2, a68, a68b, (unsigned long long)t1d8a,
                    (unsigned long long)t1d8b);
            }
            Log("TenshinInput: A68 state=%llX %X -> %X", (unsigned long long)a, a68, fm ? fm : a68);
            WrU32(a + 0x1068, w | 0x4000);
            Log("TenshinInput: bit 0xE set state=%llX word %08X->%08X", (unsigned long long)a, w, w | 0x4000);
        }
    }
}
void HkTenshinInput(uint64_t a, uint64_t, uint64_t, uint64_t, const uint64_t*) {
    if (g_tenState.exchange(a) != a) Log("TenshinInput: state=%llX", (unsigned long long)a);
    TenPadTriggerTick();
    TenBindTick(a);
    TenSpiritPinTick();
    TenBodyTick(a);
    TenMoveTick(a);
    TenGoTick(a);
}

