// forms_second_press.inc - the second press of a transformation core ([SecondPress], default OFF). Rules: second_press.h (pure, tested).
// Part of forms.cpp's one translation unit, inside namespace addon::bosslog (anonymous). Game thread only, unless a line says otherwise.
//   Before the last hit of the yokai's own attack a window is open, shown by a light around the yokai (second_press_glow.h) in the colour of the
//   style the player is in. Pressing the same soul core button in it, once per use:
//   Samurai: the way to that hit is slowed (SealRateMul), the hit and what follows it deal more (ScSecondPressPct). The form ends as always.
//   Ninja:   the form ends at once (Fh4EndForm, reason second-press-ninja), the yokai (g_spRel) lands the hit alone and leaves as after a form.
// Where the last hit is comes from the live action file, read as the form starts, in every use anew. Nothing is stored between two uses.
// Off, or no press: every function here returns before it touches anything (one exception: a hit too early to react to is slowed, sp::SHORT).
struct SpState {
    uint64_t seal = 0, who = 0; double capT = -1; uint32_t core = 0;  // who = the actor whose action holds the last hit: the yokai, or its helper
    bool wanted = false, haveRun = false;   // the core is in [SecondPress] Cores and its action file was read; its attack has begun
    std::vector<sp::Act> acts; std::vector<float> clip; std::set<uint64_t> tried;  // clip = per action the last frame of its clip, seen in this use
    sp::Chain run; sp::Plan plan; sp::Window win; sp::Hold hold;
    uint32_t lastAct = 0xFFFFFFFF; int at = -1, press = sp::NONE;
    double t0 = 0, tickT = 0, actT = 0, openT = 0, pressT = 0, hitT = 0; float f = 0, fps = 96.f, planFps = 0, rate = 1, left = 0;
    int bursts0 = 0;
};
SpState g_sp;
sp::Cfg g_spCfg;
float g_spRgb[2][3] = {}, g_spGlowPct = 100, g_spSharp = 2;  // [0] Samurai, [1] Ninja
uint32_t g_spCore[32]; int g_spCoreN = 0;  // [SecondPress] Cores, 0 = every core
struct SpRelease { SdhLiveTab tab; std::vector<uint64_t> parts; std::set<uint64_t> own; uint64_t player = 0, who = 0; uint32_t core = 0; double pressT = 0, relT = 0, doneT = 0; bool placed = false, freeSaid = false; };
SpRelease g_spOut;
std::atomic<int> g_spHits{0}, g_spLoss{0};  // of this use: hits, HP taken
// The check over all cores (tools/soulcore/second_press_check.py, [SecondPress] Check = 1): what one use did. mode 0 no press, 1 Samurai, 2 Ninja.
struct SpCheck { std::atomic<int> on{0}, mode{0}, opened{0}, pressed{0}, began{0}, over{0}, free{0}, windowMs{0}, kase{-1}, core{0}, hitsAfter{0}, lossAfter{0}, bursts{0}, planHits{0}, slowPct{100}; std::atomic<bool> hitCame{false}; };
SpCheck g_spChk;

static float SpIniF(const wchar_t* key, int def, int lo, int hi) { return (float)(std::clamp)(IniInt(L"SecondPress", key, def), lo, hi); }
static void SpIniRgb(const wchar_t* key, unsigned def, float* v) {
    wchar_t w[16] = {}; char c[16] = {}; GetPrivateProfileStringW(L"SecondPress", key, L"", w, 16, IniPath());
    for (int i = 0; i < 15 && w[i]; ++i) c[i] = w[i] < 128 ? (char)w[i] : '?';
    sp::Rgb(c, def, v);
}
static void SpLoadCfg() {  // at every form start while ON, so an edit of the ini works from the next use
    sp::Cfg c;
    c.on = g_spOn.load(); c.glow = IniInt(L"SecondPress", L"Glow", 1) != 0;
    c.minOpenMs = (int)SpIniF(L"WindowMinOpenMs", 250, 0, 5000); c.closeMs = (int)SpIniF(L"WindowCloseMs", 150, 0, 5000);
    c.roomMs = (int)SpIniF(L"WindowRoomMs", 500, 0, 5000); c.wantMs = (int)SpIniF(L"WindowLeastMs", 350, 0, 2000);
    c.minPct = (int)SpIniF(L"SlowestPct", 40, 20, 100); c.holdMs = (int)SpIniF(L"SamuraiHoldMs", 350, 0, 1500);
    c.damagePct = (int)SpIniF(L"LastHitDamagePct", 200, 100, 1000); c.aloneMs = (int)SpIniF(L"AloneMaxMs", 8000, 500, 15000);
    SpIniRgb(L"GlowSamurai", 0xFF8A1E, g_spRgb[0]); SpIniRgb(L"GlowNinja", 0x2E8BFF, g_spRgb[1]);
    g_spGlowPct = SpIniF(L"GlowStrengthPct", 100, 10, 500); g_spSharp = 100.f / SpIniF(L"GlowWidth", 50, 10, 100);
    g_spCfg = c; g_spCoreN = 0;
    wchar_t b[320] = {}; GetPrivateProfileStringW(L"SecondPress", L"Cores", L"", b, 320, IniPath());
    for (wchar_t* p = b; *p && g_spCoreN < 32;) {
        wchar_t* e = nullptr; const unsigned long v = wcstoul(p, &e, 16);
        if (e == p) { ++p; continue; }
        if (v) g_spCore[g_spCoreN++] = (uint32_t)v;
        p = e;
    }
}
static bool SpCoreWanted(uint32_t core) {
    if (!g_spCoreN || g_spChk.on.load()) return true;
    for (int i = 0; i < g_spCoreN; ++i) if (g_spCore[i] == core) return true;
    return false;
}
// The yokai's own action file, read as SealDataHits reads it, plus each action's transitions (object +0x50 pointers, u16 +0x58 first, +0x5A count).
static bool SpRead(uint64_t seal, std::vector<sp::Act>& out) {
    out.clear();
    uint64_t ai = 0, ctrl = 0, P = 0, X = 0, A = 0, RP = 0, r0 = 0, stride = 0; uint16_t n = 0;
    if (!Rd(seal + 0x3B0, ai) || !ai || !Rd(ai + 8, ctrl) || !ctrl || !Rd(ctrl + 0xE8, P) || !P || !Rd(P + 0x30, X) || !X) return false;
    if (!Rd(X + 0x88, A) || !A || !Rd(X + 0x90, RP) || !RP || !Rd(X + 0x98, n) || !n || n > 1024) return false;
    std::vector<uint64_t> rp(n);
    if (!Copy(rp.data(), RP, 8u * n) || !Rd(A + 0x20, r0) || r0 != rp[0]) return false;
    if (n == 1) stride = 0xF0;
    else for (uint64_t sd = 8; sd <= 0x800 && !stride; sd += 8) { uint64_t r1 = 0; if (Rd(A + sd + 0x20, r1) && r1 == rp[1]) stride = sd; }
    if (!stride) return false;
    std::vector<SdhAction> acts(n); std::vector<std::vector<uint8_t>> row(n), hb(n), tr(n);
    for (int k = 0; k < n; ++k) {
        const uint64_t o = A + (uint64_t)k * stride; uint64_t rk = 0, h = 0, t = 0; uint16_t hc[2] = {}, tc[2] = {};
        row[k].resize(SDH_ROW);
        if (!Rd(o + 0x20, rk) || rk != rp[k] || !Copy(row[k].data(), rk, SDH_ROW)) return false;
        SdhAction& a = acts[k]; const uint8_t* r = row[k].data();
        a.id = SdhU16(r, 0xC); a.next = SdhU16(r, 0xE0);
        for (int e = 0; e < SDH_EVENTS; ++e) { a.ev[e] = SdhU16(r, 0x40 + 6 * e); a.evFrame[e] = SdhU16(r, 0x42 + 6 * e); }
        if (!Rd(o + 0x40, h) || !Copy(hc, o + 0x48, 4) || !Rd(o + 0x50, t) || !Copy(tc, o + 0x58, 4)) return false;
        const int nh = h ? (std::min)((int)hc[1], (int)SDH_MAXROWS) : 0, nt = t ? (std::min)((int)tc[1], 64) : 0;
        hb[k].resize((size_t)nh * SDH_HB); tr[k].resize((size_t)nt * 128);
        for (int i = 0; i < nh; ++i) { uint64_t q = 0; if (!Rd(h + 8ull * (hc[0] + i), q) || !q || !Copy(hb[k].data() + (size_t)i * SDH_HB, q, SDH_HB)) return false; }
        for (int i = 0; i < nt; ++i) { uint64_t q = 0; if (!Rd(t + 8ull * (tc[0] + i), q) || !q || !Copy(tr[k].data() + (size_t)i * 128, q, 128)) return false; }
        a.nhb = nh; a.hb = nh ? hb[k].data() : nullptr;
    }
    uint64_t a7 = 0, a8 = 0; uint16_t c7 = 0, c8 = 0; std::vector<uint8_t> o7, o8; bool ok = false;
    if (Rd(X + 0x1A0, a7) && a7 && Rd(X + 0x1A8, c7) && c7 && c7 <= 4096 && Rd(X + 0x1B0, a8) && Rd(X + 0x1B8, c8) && c8 <= 8192 && (!c8 || a8)) {
        o7.resize((size_t)c7 * SDH_OBJ); o8.resize((size_t)c8 * SDH_OBJC); ok = true;
        for (int i = 0; ok && i < c7; ++i) { uint64_t q = 0; ok = Rd(a7 + 8ull * i, q) && q && Copy(o7.data() + (size_t)i * SDH_OBJ, q, SDH_OBJ); }
        for (int i = 0; ok && i < c8; ++i) { uint64_t q = 0; ok = Rd(a8 + 8ull * i, q) && q && Copy(o8.data() + (size_t)i * SDH_OBJC, q, SDH_OBJC); }
    }
    if (!ok) c7 = c8 = 0;
    const uint8_t *b7 = c7 ? o7.data() : nullptr, *b8 = c8 ? o8.data() : nullptr;
    if (c7) { std::vector<uint8_t> memo(c7, 0); SdhMarkSpawnHits(acts.data(), (int)n, b7, c7, b8, c8, memo.data()); }
    uint16_t amb[64]; int namb = 0; SdhAmbient(acts.data(), (int)n, amb, namb);
    out.resize(n);
    for (int k = 0; k < n; ++k) {
        const uint8_t* t[64]; const int nt = (int)(tr[k].size() / 128); for (int i = 0; i < nt; ++i) t[i] = tr[k].data() + (size_t)i * 128;
        sp::Fill(out[k], row[k].data(), t, nt, acts[k], amb, namb);
    }
    return true;
}
// last frame of the clip SealHitFrame reads (same slots), 0 = unknown
static float SpClipEnd(uint64_t chr) {
    uint64_t mo = 0; if (!chr || !Rd(chr + 0x40, mo) || !mo) return 0;
    static const uint32_t slot[3][2] = {{0x10D7, 0x10BC}, {0x1183, 0x116C}, {0xBC0, 0xBA4}};
    for (const auto& s : slot) { uint8_t on = 0; float e = 0; if (Rd(mo + s[0], on) && on) return Rd(mo + s[1], e) && e > 0.f && e < 1e5f ? e : 0.f; }
    return 0;
}
static int SpTeam(uint64_t chr) { uint64_t c = 0; uint32_t t = 0; return Rd(chr + 0xB0, c) && c && Rd(c + 0x10, t) ? (int)t : -999; }
// The living-table walk of PressSnapTake; every actor of another team than the player's.
static void SpEnemies(std::vector<sp::P3>& out) {
    out.clear();
    const uint64_t player = FkPlayer(), global = ActorTableGlobal(); uint64_t mgr = 0, buckets = 0;
    const int mine = player ? SpTeam(player) : -999;
    if (mine == -999 || !global || !Rd(global, mgr) || !mgr || !Rd(mgr + 0xBA0, buckets) || !buckets) return;
    unsigned budget = 4096;
    for (unsigned i = 0; i < 16; ++i) {
        uint64_t node = 0, count = 0;
        if (!Rd(buckets + i * 16, node) || !Rd(buckets + i * 16 + 8, count) || count > budget) return;
        budget -= (unsigned)count;
        for (uint64_t k = 0; k < count && node; ++k) {
            const uint64_t chr = node - 0xE0; const int t = SpTeam(chr); float p[3];
            if (t != -999 && t != mine && Copy(p, chr + 0x110, 12) && std::isfinite(p[0]) && std::isfinite(p[1]) && std::isfinite(p[2])) out.push_back({p[0], p[1], p[2]});
            if (!Rd(node, node)) return;
        }
    }
}
static float SpNearest(const std::vector<sp::P3>& e, const sp::P3& at, sp::P3* who) {
    float best = -1.f; for (const auto& x : e) { const float d = sp::Flat(x, at); if (best < 0 || d < best) { best = d; if (who) *who = x; } } return best;
}
static bool SpBody(uint64_t seal, sp::P3& p) {
    float b[4] = {}; if (!FormSteerBodyPos(seal, b) && !Copy(b, seal + 0x110, 16)) return false;
    p = {b[0], b[1], b[2]}; return std::isfinite(b[0]) && std::isfinite(b[1]) && std::isfinite(b[2]);
}
static int SpStyle() {  // the style that counts now (Fh4LiveTick's rule): 0 Samurai, 1 Ninja, -1 unknown
    if (g_spChk.on.load(std::memory_order_relaxed)) return g_spChk.mode.load() == 2 ? 1 : 0;
    const int ps = g_fbPressStyle.load(), live = g_fbStyleLive.load() ? FbStyleNow() : -1;
    return live >= 0 ? live : ps >= 0 ? ps ^ (g_fbStyleQ.load() ? 1 : 0) : FbStyleNow();
}
static int SpMs(double from, double to) { return (int)((to - from) * 1000.0 + 0.5); }
bool SpHooked() { return g_spOn.load(std::memory_order_relaxed) || g_spRel.load(std::memory_order_relaxed); }
void SpCapBody(uint64_t chr) {  // the released yokai: the game's own fade, never above the opacity it had in the form
    const float body = SealBodyAlpha(); uint64_t sr = 0; float k6 = 0;
    if (body < 1.f && Rd(chr + 0x20, sr) && sr && Rd(sr + 0x248, k6) && std::isfinite(k6) && k6 > body) WrBytes(sr + 0x248, &body, 4);
}
// XInput read (any thread): the d-pad press that let the player out stays hidden from the game until it is let go, or it would use the core again.
void SpPadHold(WORD* buttons) {
    const WORD m = (WORD)g_spPadBits.load(std::memory_order_relaxed);
    if (!m) return;
    const ULONGLONG t = GetTickCount64();
    if (*buttons & m) g_spPadSeen.store(t, std::memory_order_relaxed);
    if (t - g_spPadSeen.load(std::memory_order_relaxed) > 80 || t - g_spPadT0.load(std::memory_order_relaxed) > 5000) { g_spPadBits.store(0); return; }
    *buttons &= (WORD)~m;
}
static void SpSpeed(float rate) {  // 1 = its own speed; SealRateMul reads it for this actor
    g_sp.rate = rate; g_spRate.store(rate); g_spRateWho.store(rate < 0.999f ? g_sp.who : 0);
}
static void SpGlow(double now) {
    if (!g_spCfg.glow || !g_sp.wanted) return;
    const float s = sp::Glow(g_sp.win.open, g_sp.press, g_sp.openT > 0 ? (float)(now - g_sp.openT) : -1.f, g_sp.pressT > 0 ? (float)(now - g_sp.pressT) : -1.f,
                             g_sp.hitT > 0 ? (float)(now - g_sp.hitT) : -1.f, g_sp.left > 0 ? g_sp.left : 0.f);
    if (s <= 0) { ScGlowOff(1); return; }
    const float* c = g_spRgb[g_sp.press == sp::SAMURAI ? 0 : SpStyle() == 1 ? 1 : 0];
    const float k = 2.f * s * g_spGlowPct / 100.f, v[4] = {c[0] * k, c[1] * k, c[2] * k, g_spSharp};
    static bool said = false; const int r = ScGlowPut(g_sp.seal, v);
    if (!said) { said = true; Log("SecondPress: the light around the yokai %s", r > 0 ? r == 2 ? "is on (it has one of the game's own: that one is recoloured)" : "is on" : "is not possible on this game version"); }
}
static void SpSayWindow(double now) {
    Log("SecondPress core %X: window OPEN %d ms after the attack began, act %X f%.0f, last hit in act %X f%.0f, %.0f frames/s, colour %s t=%.3f", g_sp.core, SpMs(g_sp.t0, now), g_sp.lastAct, g_sp.f,
        g_sp.acts[g_sp.run.idx[g_sp.plan.piece]].id, g_sp.plan.aimF, g_sp.fps, SpStyle() == 1 ? "Ninja" : "Samurai", now);
}
// ---- the press (PickPoll, d-pad edge). true = it was the second press: nobody else gets it ----
bool SpPress(int held, double now) {
    if (!g_spOn.load(std::memory_order_relaxed) || !g_sp.wanted || !PickFormActive() || g_sp.seal != g_fh4.seal || held != g_pickDir.load()) return false;
    if (g_sp.press != sp::NONE) { Log("SecondPress core %X: press ignored, one per use t=%.3f", g_sp.core, now); return true; }
    const int style = SpStyle(), r = sp::OnPress(g_sp.press, g_sp.win.open, style);
    if (r == sp::NONE) {
        Log("SecondPress core %X: press outside the window (%s), %d ms after the attack began t=%.3f", g_sp.core, g_sp.win.closed ? "closed" : "not open yet", g_sp.haveRun ? SpMs(g_sp.t0, now) : -1, now);
        return false;
    }
    g_sp.press = r; g_sp.pressT = now; g_spChk.pressed.store(r);
    Log("SecondPress core %X: PRESS in %s style (at the core press %d, live %d) %d ms after the window opened, act %X f%.0f -> %s t=%.3f", g_sp.core, style == 1 ? "Ninja" : style == 0 ? "Samurai" : "unknown",
        g_fbPressStyle.load(), FbStyleNow(), SpMs(g_sp.openT, now), g_sp.lastAct, g_sp.f, r == sp::NINJA ? "out now" : "the last hit is held and lands harder", now);
    if (r == sp::NINJA) {
        g_spPadSeen.store(GetTickCount64()); g_spPadT0.store(GetTickCount64()); g_spPadBits.store(held == 1 ? 4 : 2);
        g_spRelReq.store(g_sp.seal);
    }
    return true;
}
static void SpFormOver(double now) {
    if (!g_sp.seal) return;
    SpSpeed(1); ScGlowOff(FormHideSealPresent(ActorTableGlobal(), g_sp.seal) == 1);
    if (g_sp.wanted) {
        const char* const w = g_sp.openT > 0 ? "was open" : "never opened";
        if (g_sp.press == sp::SAMURAI) Log("SecondPress core %X: Samurai, player back %d ms after the press (%s), last hit %s, %d hits, %d HP taken in this use t=%.3f", g_sp.core, SpMs(g_sp.pressT, now), g_fh4EndWhy,
            g_sp.hitT > 0 ? "came" : "did NOT come", g_spHits.load(), g_spLoss.load(), now);
        else if (g_sp.press == sp::NONE) Log("SecondPress core %X: no second press, form ended as usual (%s), window %s, %d hits, %d HP taken t=%.3f", g_sp.core, g_fh4EndWhy, w, g_spHits.load(), g_spLoss.load(), now);
    }
    if (g_spDmgPct.load()) g_spDmgUntil.store(GetTickCount64() + 3000);  // what the last hit threw may still land
    g_spChk.over.store(1); g_sp = SpState{};
}
static void SpFormBegin(double now) {
    SpLoadCfg();
    g_sp = SpState{}; g_sp.seal = g_sp.who = g_fh4.seal; g_sp.capT = g_fh4.capT; g_sp.core = FormCoreOf(g_sp.seal);
    SpSpeed(1); g_spDmgPct.store(0); g_spDmgUntil.store(0); g_spHits.store(0); g_spLoss.store(0); g_spChk.core.store((int)g_sp.core); g_spChk.began.store(1);
    if (!SpCoreWanted(g_sp.core)) { Log("SecondPress core %X: not in [SecondPress] Cores, nothing changes t=%.3f", g_sp.core, now); return; }
    g_sp.wanted = SpRead(g_sp.seal, g_sp.acts); g_sp.clip.assign(g_sp.acts.size(), 0.f);
    g_sp.fps = 60.f * SealRateMul(g_sp.seal);
    Log("SecondPress core %X: %s, %zu actions, %.0f frames/s t=%.3f", g_sp.core, g_sp.wanted ? "ready" : "its action file could not be read, no second press", g_sp.acts.size(), g_sp.fps, now);
}
static bool SpNow(uint64_t chr, uint32_t& act, float& f) {  // the action it plays and the frame the game tests its hit rows against
    uint64_t ai = 0, ctrl = 0, P = 0; float af = 0; act = 0xFFFFFFFF;
    if (!Rd(chr + 0x3B0, ai) || !ai || !Rd(ai + 8, ctrl) || !ctrl || !Rd(ctrl + 0xE8, P) || !P || !Rd(P, act)) return false;
    Rd(ctrl + 0x78, af); f = SealHitFrame(chr, std::isfinite(af) ? af : 0.f);
    return true;
}
static void SpPlan(double now, bool say) {
    float clip[sp::MAXCHAIN] = {}; for (int i = 0; i < g_sp.run.n; ++i) clip[i] = g_sp.clip[g_sp.run.idx[i]];
    g_sp.plan = sp::MakePlan(g_sp.acts.data(), g_sp.run, g_spCfg, g_sp.fps, clip); g_sp.planFps = g_sp.fps;
    const sp::Plan& p = g_sp.plan;
    g_spChk.windowMs.store(p.windowMs); g_spChk.kase.store(p.kase); g_spChk.planHits.store(p.hits); g_spChk.slowPct.store((int)(p.slow * 100));
    if (!say) return;
    char s[96]; int o = 0; s[0] = 0; for (int i = 0; i < g_sp.run.n && o < 80; ++i) o += snprintf(s + o, sizeof s - o, "%s%X", i ? ">" : "", g_sp.acts[g_sp.run.idx[i]].id);
    Log("SecondPress core %X: act %X, attack %s, %d hits, last hit in piece %d at f%.0f, window %d ms, speed to it %d %%, case %s, rule: %s t=%.3f", g_sp.core, g_sp.lastAct, s, p.hits, p.piece, p.aimF, p.windowMs,
        (int)(p.slow * 100), sp::CaseName(p.kase), p.hits ? g_sp.who == g_sp.seal ? "its own hits" : "the hits of its helper's own action" : p.piece < 0 ? "no hit with a time yet" : "no hit with a time, before the last third of the clip", now);
}
// The yokai's own actions have no hit with a time: one of the actors it came with or threw may have (cart, bird, second body).
static bool SpHelper(double now) {
    const uint64_t tbl = ActorTableGlobal();
    for (const uint64_t a : g_sealEndSt.sources) {
        uint32_t act = 0; float f = 0;
        if (!a || a == g_sp.seal || a == g_fh4.owner || FormHideSealPresent(tbl, a) != 1 || !SpNow(a, act, f) || sp::IdleId(act) || !g_sp.tried.insert(a ^ (uint64_t)act << 48).second) continue;
        std::vector<sp::Act> file; if (!SpRead(a, file)) continue;
        const sp::Chain c = sp::Walk(file.data(), (int)file.size(), act); if (!c.hits) continue;
        g_sp.who = a; g_sp.acts.swap(file); g_sp.clip.assign(g_sp.acts.size(), 0.f); g_sp.run = c; g_sp.at = 0; g_sp.lastAct = act; g_sp.f = f; g_sp.actT = now; g_sp.fps = 60.f * SealRateMul(a);
        Log("SecondPress core %X: helper %llX (id %X) has the hits, act %X t=%.3f", g_sp.core, (unsigned long long)a, FormCoreOf(a), act, now);
        SpPlan(now, true);
        return true;
    }
    return false;
}
static void SpWatch(double now) {  // the form is up: which action, which frame, the window, the way to the last hit
    if (g_sp.who != g_sp.seal && FormHideSealPresent(ActorTableGlobal(), g_sp.who) != 1) {  // the helper is gone: nothing left to aim at
        if (g_sp.win.open) { g_sp.win.open = false; g_sp.win.closed = true; Log("SecondPress core %X: window CLOSED, the helper is gone t=%.3f", g_sp.core, now); }
        if (g_sp.hitT <= 0 && g_sp.press == sp::SAMURAI) { g_sp.hitT = now; g_spDmgPct.store(g_spCfg.damagePct); }
        SpSpeed(1); return;
    }
    uint32_t act = 0; float f = 0; if (!SpNow(g_sp.who, act, f)) return;
    const double dt = now - g_sp.tickT; const bool turned = act != g_sp.lastAct; const float rate = g_sp.rate;
    if (!turned && rate > 0.999f && f > g_sp.f && dt > 0.002 && dt < 0.2 && g_sp.hitT <= 0) { const float v = (f - g_sp.f) / (float)dt; if (v > 10.f && v < 600.f) g_sp.fps += (v - g_sp.fps) * 0.2f; }
    g_sp.lastAct = act; g_sp.f = f; g_sp.tickT = now; if (turned) g_sp.actT = now;
    const sp::Act* a = g_sp.acts.data(); const int n = (int)g_sp.acts.size(), k = sp::Find(a, n, act);
    if (k >= 0 && turned && !(sp::IdleId(act) && !a[k].nw)) {
        int at = g_sp.haveRun ? sp::At(a, g_sp.run, act) : -1;
        if (at < 0 && g_sp.hitT <= 0) {
            const bool had = g_sp.plan.hits > 0;
            if (!g_sp.haveRun) { g_sp.haveRun = true; g_sp.t0 = now; g_sp.run = sp::Walk(a, n, act); }
            else g_sp.run = sp::Rejoin(a, n, g_sp.run, g_sp.at, act);
            at = sp::At(a, g_sp.run, act); SpPlan(now, true);
            if (!had && g_sp.plan.hits && g_sp.press == sp::NONE && (g_sp.win.open || g_sp.win.closed)) { g_sp.win = sp::Window{}; g_sp.openT = 0; Log("SecondPress core %X: the hits come only now, the window starts anew t=%.3f", g_sp.core, now); }
        }
        if (at >= 0) g_sp.at = at;
    }
    if (!g_sp.haveRun || !g_sp.run.n) return;
    const bool settled = now - g_sp.actT >= 0.04;  // the clip's own numbers follow the action a tick later
    if (settled && k >= 0 && g_sp.hitT <= 0) {
        const float e = SpClipEnd(g_sp.who);
        if (std::fabs(e - g_sp.clip[k]) > 0.5f || (g_sp.press == sp::NONE && !g_sp.win.open && std::fabs(g_sp.fps - g_sp.planFps) > 0.1f * g_sp.planFps)) { const bool first = g_sp.clip[k] <= 0; g_sp.clip[k] = e; SpPlan(now, first); }
    }
    if (!g_sp.plan.hits && !g_sp.win.open && !g_sp.win.closed && SpHelper(now)) return;
    if (g_sp.plan.piece < 0 || k < 0) { SpSpeed(1); return; }
    if (settled || g_sp.win.open) {
        const int e = g_sp.press == sp::NONE ? g_sp.win.Tick(g_sp.plan, g_sp.at, f, g_sp.fps, rate, g_spCfg) : 0;
        if (e > 0) { g_sp.openT = now; g_spChk.opened.store(1); SpSayWindow(now); }
        else if (e < 0) Log("SecondPress core %X: window CLOSED after %d ms, act %X f%.0f, no press t=%.3f", g_sp.core, SpMs(g_sp.openT, now), act, f, now);
    }
    if (g_spChk.on.load() && g_spChk.mode.load() > 0 && g_sp.win.open && g_sp.press == sp::NONE && now - g_sp.openT >= 0.1) SpPress(g_pickDir.load(), now);
    const float l = g_sp.plan.Left(g_sp.at, f); g_sp.left = l >= 1e8f ? 9.f : l / g_sp.fps;
    if (g_sp.hitT <= 0 && g_sp.left <= 0.03f) {
        g_sp.hitT = now; g_spChk.hitCame.store(true); g_sp.bursts0 = g_sealEndSt.bursts;
        if (g_sp.press == sp::SAMURAI) {
            g_spDmgPct.store(g_spCfg.damagePct); g_spDmgUntil.store(0);
            Log("SecondPress core %X: the last hit begins %d ms after the press (held %d ms), damage x%.2f from now on, act %X f%.0f t=%.3f", g_sp.core, SpMs(g_sp.pressT, now), (int)(g_sp.hold.spent * 1000), g_spCfg.damagePct / 100.0, act, f, now);
        }
    }
    if (g_sp.hitT > 0) { g_spChk.bursts.store(g_sealEndSt.bursts - g_sp.bursts0); SpSpeed(1); return; }
    float want = 1;
    if (g_sp.plan.slow < 0.999f && g_sp.plan.off[g_sp.at < 0 ? 0 : g_sp.at] + f >= g_sp.plan.open) want = rate + (g_sp.plan.slow - rate) * (dt >= 0.06 ? 1.f : (float)(dt / 0.06));
    if (g_sp.press == sp::SAMURAI && g_sp.left * 1000.f <= (float)g_spCfg.nearMs) { const float h = g_sp.hold.Tick((float)(std::min)(dt, 0.1), g_sp.left, g_spCfg.holdMs / 1000.f); want = (std::min)(want, h); }
    SpSpeed(want);
}
// ---- Ninja: the form ends now, the yokai goes on alone ----
bool SpTakeRelease(uint64_t seal) {  // Fh4OwnerTick: true = end this form with reason second-press-ninja
    const uint64_t r = g_spRelReq.load(std::memory_order_relaxed);
    if (!r) return false;
    g_spRelReq.store(0);
    if (r != seal || FormHideSealPresent(ActorTableGlobal(), seal) != 1) return false;
    g_spOut = SpRelease{}; g_spOut.tab = g_sealEndSt.liveTab; g_spOut.player = g_fh4.owner; g_spOut.core = g_sp.core; g_spOut.who = g_sp.who;
    for (const uint64_t a : g_sealEndSt.sources) {  // what it threw stays out on its own, what belongs to its body leaves with it (SealHelperExitScan's rule)
        const auto at = g_sealEndSt.srcAt.find(a);
        if (a == seal || at == g_sealEndSt.srcAt.end() || at->second <= g_sealEndSt.boundAt) g_spOut.parts.push_back(a); else g_spOut.own.insert(a);
    }
    g_spOut.pressT = g_sp.pressT; g_spOut.relT = Now(); g_sealEndSt.censusComplete = false;
    SpSpeed(1); ScGlowOff(1); g_spHits.store(0); g_spLoss.store(0); g_spRel.store(seal);
    return true;
}
static void SpPlace(uint64_t player, uint64_t seal, double now) {  // beside the yokai, on its floor, away from the enemies, nothing in between
    sp::P3 b{}; float pw[4] = {};
    if (!SpBody(seal, b) || !Copy(pw, player + 0x110, 16)) { Log("SecondPress: yokai position unreadable, the player stays where he is t=%.3f", now); return; }
    std::vector<sp::P3> en; SpEnemies(en); sp::P3 near1{}; const float d = SpNearest(en, b, &near1);
    float w = 0, h = 0; const float r0 = FormSizeMeasure(seal, w, h) ? (std::clamp)(w * 0.5f + 80.f, 150.f, 450.f) : 200.f;
    auto floorY = [&](const sp::P3& p, float& y) {
        const float f0[3] = {p.x, p.y + 100.f, p.z}, f1[3] = {p.x, p.y - 800.f, p.z}; float hit[3] = {};
        if (FormSteerWallRay(player, f0, f1, hit, nullptr) != 1) return false;
        y = hit[1]; return std::isfinite(y);
    };
    float y0 = 0; const bool floorOk = floorY(b, y0);  // control: the ray must find the floor under the yokai itself
    for (int pass = 0; floorOk && pass < 2; ++pass) for (int k = 0; k < 8; ++k) {
        const sp::P3 c = sp::Spot(b, d >= 0 ? &near1 : nullptr, k, pass ? r0 * 0.6f : r0); float y = 0;
        const float e = SpNearest(en, c, nullptr);
        if (e >= 0 && e < 150.f) continue;
        const float f0[3] = {b.x, y0 + 100.f, b.z}, f1[3] = {c.x, y0 + 100.f, c.z};
        if (FormSteerWallRay(player, f0, f1, nullptr, nullptr) != 0 || !floorY(sp::P3{c.x, y0 + 60.f, c.z}, y) || std::fabs(y - y0) > 150.f) continue;
        const float to[4] = {c.x, y, c.z, pw[3]}; const bool ok = FormFollowWrite(player, to);
        Log("SecondPress: player put beside the yokai, side %d, %.0f cm, floor %+.0f cm, nearest enemy %.0f cm, ok %d t=%.3f", k, sp::Flat(c, b), y - y0, e, ok, now);
        return;
    }
    Log("SecondPress: no free spot beside the yokai (floor ray %s, %zu enemies): the player stays where the yokai stood t=%.3f", floorOk ? "ok" : "found no floor", en.size(), now);
}
static bool SpWhoBusy() {  // the last hit is a body part's: it has to be through it too
    const uint64_t w = g_spOut.who; uint32_t act = 0; float f = 0;
    return w && w != g_spRel.load() && !g_spOut.own.count(w) && FormHideSealPresent(ActorTableGlobal(), w) == 1 && SpNow(w, act, f) && !sp::IdleId(act);
}
void SpAloneTick(double now) {
    const uint64_t seal = g_spRel.load(std::memory_order_relaxed);
    if (!seal) return;
    const uint64_t player = FkPlayer(); const int ms = SpMs(g_spOut.relT, now);
    if (!g_spOut.freeSaid && !g_fh4.owner) {
        if (!g_spOut.placed) {
            g_spOut.placed = true;
            if (player && player == g_spOut.player && FormHideSealPresent(ActorTableGlobal(), seal) == 1) SpPlace(player, seal, now);
            if (player && g_coverOn.load() > 0) Log("SecondPress: the game's smoke where the player gets out: %s", CoverNativeSmoke(player) ? "played" : "not possible");
        }
        g_spOut.freeSaid = true; g_spChk.free.store(g_fbActive.load() ? -1 : 1);
        Log("SecondPress core %X: PLAYER FREE %d ms after the press (form off, pad %s, style %d) t=%.3f", g_spOut.core, SpMs(g_spOut.pressT, now), g_fbActive.load() ? "STILL BLOCKED" : "free", FbStyleNow(), now);
    }
    const int pr = FormHideSealPresent(ActorTableGlobal(), seal);
    auto gone = [&](const char* why) {
        Log("SecondPress core %X: yokai %s %d ms after the player was out, ALONE: %d hits, %d HP taken t=%.3f", g_spOut.core, why, ms, g_spHits.load(), g_spLoss.load(), now);
        g_spRel.store(0);
    };
    if (pr == 0) { FormSizeForget(seal); gone("left by itself"); return; }
    if (pr < 0) { if (ms > 20000) gone("not readable any more"); return; }
    SdhQueue q; SealQueueRead(seal, q); char why[200]; why[0] = 0;
    const bool idle = q.ok && SdhLtIdle(q.act), busy = SpWhoBusy();
    const bool done = g_spOut.tab.n > 0 && !busy && !SdhLiveDone(g_spOut.tab, q.act, SealHitFrame(seal, q.frame), q, why, sizeof why);
    if (!done) g_spOut.doneT = 0; else if (!g_spOut.doneT) g_spOut.doneT = now;
    const bool cap = ms >= g_spCfg.aloneMs;
    if (!cap && !(idle && !busy) && !(g_spOut.doneT > 0 && now - g_spOut.doneT >= 0.3)) return;
    // The way out of every form (SealEndFire): smoke, the yokai fades, runs on unseen and leaves the actor table by itself.
    const bool smoke = SealExitCore(g_spOut.core);
    int fx = 0;
    if (smoke && g_ghostFadeMs > 0) { uint64_t sr = 0; float k6 = 1.f; g_ghostFade0 = Rd(seal + 0x20, sr) && sr && Rd(sr + 0x248, k6) && std::isfinite(k6) && k6 > 0.f ? k6 : 1.f; g_ghostFadeSeal.store(seal); }
    else g_ghostFadeSeal.store(0);
    if (smoke && g_sxfOn.load() > 0 && g_sxfN > 0) fx = SealExitFxSpawn(seal);
    std::vector<uint64_t> all = g_spOut.parts;
    if (std::find(all.begin(), all.end(), seal) == all.end()) all.push_back(seal);
    all.erase(std::remove(all.begin(), all.end(), player), all.end());
    g_ghostT.store(now); g_ghostHideAt.store(0); g_ghostSeal.store(seal);
    PressGhostBegin(all, smoke);
    GhostHideSeal(seal);
    const int ok = cap ? SealQueueDespawn(seal) : -1;
    gone(cap ? "sent away (AloneMaxMs)" : idle ? "leaves, idle" : "leaves, attack over");
    Log("SecondPress: exit effects %d, despawn call %d (-1 = goes by itself), last state: %s", fx, ok, why);
}
void SpTick(double now) {  // SealLifeTick, before the rules that end a form
    if (g_spRel.load(std::memory_order_relaxed)) SpAloneTick(now);
    if (const ULONGLONG u = g_spDmgUntil.load(std::memory_order_relaxed); u && GetTickCount64() > u) { g_spDmgUntil.store(0); g_spDmgPct.store(0); }
    if (!g_spOn.load(std::memory_order_relaxed)) {
        if (g_sp.seal) { SpSpeed(1); ScGlowOff(FormHideSealPresent(ActorTableGlobal(), g_sp.seal) == 1); g_sp = SpState{}; g_spDmgPct.store(0); Log("SecondPress: switched off during a form t=%.3f", now); }
        return;
    }
    if (!g_fh4.owner || !g_fh4.seal) { SpFormOver(now); return; }
    if (g_sp.seal != g_fh4.seal || g_sp.capT != g_fh4.capT) { if (g_sp.seal) SpFormOver(now); SpFormBegin(now); }
    if (!g_sp.wanted) return;
    if (FormHideSealPresent(ActorTableGlobal(), g_sp.seal) != 1) { SpSpeed(1); ScGlowOff(0); return; }
    SpWatch(now); SpGlow(now);
}
// soul_damage_game.h asks for every hit of a transformation's yokai: % of its last hit after a Samurai press, 0 = no change
int SpHitPct(uint64_t attacker, int raw) {
    g_spHits.fetch_add(1); if (g_spChk.hitCame.load()) g_spChk.hitsAfter.fetch_add(1);
    if (attacker && attacker == g_spRel.load(std::memory_order_relaxed)) {
        static int lines = 0; if (lines++ < 60) Log("SecondPress core %X: hit of the yokai ALONE (%d), %d ms after the player was out", g_spOut.core, raw, SpMs(g_spOut.relT, Now()));
    }
    const int pct = g_spDmgPct.load(std::memory_order_relaxed);
    if (pct) { static int lines = 0; if (lines++ < 60) Log("SecondPress: last hit %d, damage x%.2f", raw, pct / 100.0); }
    return pct;
}
int SpKiPct() { return g_spDmgPct.load(std::memory_order_relaxed); }
// ... and tells what the hit really took: the enemy's health read before and after it
void SpHitSeen(uint64_t attacker, int before, int after) {
    if (before > after) { g_spLoss.fetch_add(before - after); if (g_spChk.hitCame.load()) g_spChk.lossAfter.fetch_add(before - after); }
    static int lines = 0;
    if (lines++ < 200) Log("SecondPress: enemy health %d -> %d (%d taken) by %llX, %s", before, after, before - after, (unsigned long long)attacker,
        attacker == g_spRel.load() ? "the yokai ALONE, the player is out" : g_spDmgPct.load() ? "the last hit after a Samurai press" : "a hit in the form or of a yokai that left");
}
// ---- pipe 'spirit spcheck <mode>' (any thread): one use of the equipped left core, waits for its end. Dev key [SecondPress] Check = 1. ----
int SecondPressCheck(int mode, bool allowed, char* out, size_t cap) {
    if (!IniInt(L"SecondPress", L"Check", 0)) { snprintf(out, cap, "error [SecondPress] Check is 0"); return 0; }
    if (!allowed) { snprintf(out, cap, "error no run or practice session is on: not tested on your own character"); return 0; }
    if (!g_spOn.load()) { snprintf(out, cap, "error the second press is OFF"); return 0; }
    if (g_fh4.owner || g_spRel.load() || g_spChk.on.exchange(1)) { snprintf(out, cap, "error a form or a check is running"); return 0; }
    auto& k = g_spChk; k.mode = mode; k.opened = 0; k.pressed = 0; k.began = 0; k.over = 0; k.free = 0; k.windowMs = 0; k.kase = -1; k.core = 0; k.hitsAfter = 0; k.lossAfter = 0; k.bursts = 0; k.planHits = 0; k.slowPct = 100; k.hitCame = false;
    const uint64_t pl = FkPlayer(); uint64_t root = 0; float fade0 = 0, fade1 = 0; if (pl && Rd(pl + 0x20, root) && root) Rd(root + 0x248, fade0);
    g_spTestHeld.store(1);
    const ULONGLONG t = GetTickCount64(); auto wait = [&](auto&& f, ULONGLONG ms) { while (!f() && GetTickCount64() - t < ms) Sleep(20); return f(); };
    const bool began = wait([&] { return k.began.load() != 0; }, 6000), over = began && wait([&] { return k.over.load() != 0; }, 36000), alone = over && wait([&] { return !g_spRel.load(); }, 50000);
    Sleep(1200);
    const bool same = pl && pl == FkPlayer(); if (same && Rd(pl + 0x20, root) && root) Rd(root + 0x248, fade1);
    const bool back = same && !g_fh4.owner && !g_fbActive.load() && std::fabs(fade1 - fade0) < 0.05f;
    const bool ok = began && over && alone && back && k.opened.load() && (!mode || k.pressed.load() == mode) && (mode == 2 ? k.free.load() == 1 : k.hitCame.load());
    snprintf(out, cap, "%s mode=%d core=%X began=%d over=%d window=%d windowMs=%d case=%s planHits=%d speedPct=%d pressed=%d hitCame=%d hitObjectsAfter=%d hitsAfter=%d hpAfter=%d useHits=%d useHp=%d free=%d back=%d ms=%llu",
        ok ? "ok" : "bad", mode, (unsigned)k.core.load(), began, over, k.opened.load(), k.windowMs.load(), sp::CaseName(k.kase.load()), k.planHits.load(), k.slowPct.load(), k.pressed.load(), k.hitCame.load() ? 1 : 0, k.bursts.load(), k.hitsAfter.load(), k.lossAfter.load(),
        g_spHits.load(), g_spLoss.load(), k.free.load(), back ? 1 : 0, (unsigned long long)(GetTickCount64() - t));
    Log("SecondPress CHECK: %s", out);
    k.on = 0;
    return ok ? 1 : 0;
}
