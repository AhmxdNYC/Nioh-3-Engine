// forms_air.inc - air block, throw speed, orb skip (bosslog.cpp 4892-6044).
// Moved from Boss Rematch into Nioh3SoulCores.dll (tools plan S25). Part of forms.cpp's one translation unit: included inside
// namespace addon::bosslog (anonymous), same text as before.
// human #61290/#61347: soul cores must not start in the air (jump/fall). Our attack cancel (gate patch + HasSkill(0xEDC9) = yes)
// also let them through mid-air. Generic in-air test from the player's position (chr+0x110, cm) sampled each frame from the base
// motion layer: compared with every sample of the last AirBlockMs (default 600), a height difference of more than AirBlockCm
// (default 40, 0 = off) that is steeper than AirBlockSlope (default 0.7 = 35 deg) against the ground distance moved = jumping or
// falling (a jump apex is still ~1-2 m above its take-off). Stairs/slopes stay below the slope limit, so they don't count.
std::atomic<int> g_airCm{40};
std::atomic<int> g_airMs{600};
std::atomic<float> g_airSlope{0.7f};
struct AirSample { double t; float y, x, z; };
AirSample g_airRing[128];
std::atomic<int> g_airHead{0};
void AirGateTick();
static void FormSteerBoost(uint64_t player);
void AirSampleTick(uint64_t pchr) {
    float q[3] = {};
    if (!Copy(q, pchr + 0x110, 12) || !std::isfinite(q[1])) return;
    const float y = q[1];
    const double now = Now();
    const int h = g_airHead.load(std::memory_order_relaxed);
    if (now - g_airRing[(h + 127) & 127].t < 0.008) return;  // ~1 sample per frame even with several layer-0 calls
    g_airRing[h & 127] = {now, y, q[0], q[2]};
    g_airHead.store((h + 1) & 127, std::memory_order_relaxed);
    AirGateTick();
}
// #61372: a running jump moved ~4x farther along the ground than up, so the slope test alone missed every real jump. Also in the air
// when the height curve bends like a throw (gravity): mean vertical speed of the last AirBendMs (150) differs from the 150 ms before
// it by more than AirBendCmS (150 cm/s). Stairs/slopes climb at a steady rate, so they don't bend.
std::atomic<int> g_airBend{150}, g_airBendMs{150};
bool AirAt(double t0, double t1, float& y0, float& y1) {  // heights nearest to t0 and t1
    const AirSample* a = nullptr; const AirSample* b = nullptr;
    for (const auto& s : g_airRing) {
        if (!(s.t > 0)) continue;
        if (!a || std::fabs(s.t - t0) < std::fabs(a->t - t0)) a = &s;
        if (!b || std::fabs(s.t - t1) < std::fabs(b->t - t1)) b = &s;
    }
    if (!a || !b || std::fabs(a->t - t0) > 0.03 || std::fabs(b->t - t1) > 0.03) return false;
    y0 = a->y; y1 = b->y; return true;
}
bool PlayerInAir(float* dyOut, float* bendOut = nullptr) {
    const int cm = g_airCm.load();
    if (cm <= 0) return false;
    const double now = Now(), win = g_airMs.load() / 1000.0;
    const AirSample* c = nullptr;
    for (const auto& s : g_airRing) if (s.t > 0 && (!c || s.t > c->t)) c = &s;
    if (!c || now - c->t > 0.1) return false;  // no fresh sample (menu/loading) = unknown = not in air
    float best = 0; bool air = false;
    for (const auto& s : g_airRing) {
        if (!(s.t > 0) || &s == c || c->t - s.t > win) continue;
        const float dy = std::fabs(c->y - s.y), dh = std::sqrt((c->x - s.x) * (c->x - s.x) + (c->z - s.z) * (c->z - s.z));
        if (dy > best) best = dy;
        if (dy > (float)cm && dy > g_airSlope.load() * dh) air = true;
    }
    const double h = g_airBendMs.load() / 1000.0;
    float ya = 0, ym = 0, yb = 0, yc = 0, bend = 0;
    if (h > 0 && AirAt(c->t - 2 * h, c->t - h, ya, ym) && AirAt(c->t - h, c->t, yb, yc)) {
        bend = std::fabs((yc - yb) - (ym - ya)) / (float)h;
        if (bend > (float)g_airBend.load() && best > 20.f) air = true;
    }
    if (dyOut) *dyOut = best;
    if (bendOut) *bendOut = bend;
    return air;
}
// human #61276: the running throw plays on the base layer 0 too, and x FastThrow there also ran the run's root motion 8x = the player
// shot forward (teleport). [Spirit] RunThrowDrag=1: while the sped-up window is open, each frame's ground move (x/z at chr+0x110) is cut
// back to 1/FastThrow of what the game applied, so the throw stays fast but the body keeps (about) its normal pace.
std::atomic<int> g_rtDrag{1};
void RunThrowDrag(uint64_t pchr, float m) {
    static float lx = 0, lz = 0; static bool have = false; static double lt = 0; static int n = 0; static float moved = 0, cut = 0;
    if (!(m > 1.f) || !g_rtDrag.load()) {
        if (have && n) Log("RunThrowDrag: %d frames, game moved %.0f cm, kept %.0f cm t=%.3f", n, moved, moved - cut, Now());
        have = false; n = 0; moved = cut = 0; return;
    }
    const double now = Now();
    if (have && now - lt < 0.004) return;  // several layer-0 calls per frame
    float p[3] = {};
    if (!Copy(p, pchr + 0x110, 12) || !std::isfinite(p[0]) || !std::isfinite(p[2])) return;
    if (have) {
        const float dx = p[0] - lx, dz = p[2] - lz, d = std::sqrt(dx * dx + dz * dz);
        if (d > 0.01f && d < 2000.f) {
            const float nx = lx + dx / m, nz = lz + dz / m;
            const float np[3] = {nx, p[1], nz};  // chr+0x110 alone is a copy the game rebuilds - move through the game's warp (as FormPin)
            if (!FormPinWarpCall(pchr, np)) { WrBytes(pchr + 0x110, &nx, 4); WrBytes(pchr + 0x118, &nz, 4); }
            moved += d; cut += d - d / m; p[0] = nx; p[2] = nz; ++n;
        }
    }
    lx = p[0]; lz = p[2]; lt = now; have = true;
}
float PlayerGroundSpeed() {  // cm/s over the last ~150 ms from the same samples (0 = unknown / standing)
    const double now = Now(); const AirSample* o = nullptr; const AirSample* n = nullptr;
    for (const auto& s : g_airRing) if (s.t > 0 && now - s.t <= 0.15) { if (!o || s.t < o->t) o = &s; if (!n || s.t > n->t) n = &s; }
    if (!o || !n || n->t - o->t < 0.05) return 0.f;
    return std::sqrt((n->x - o->x) * (n->x - o->x) + (n->z - o->z) * (n->z - o->z)) / (float)(n->t - o->t);
}
// human #61327: the 8x run start twitches (legs at 8x + the drag) for the ~0.3 s before the yokai is out. A soul core used while moving
// (>= RunFadeSpeed cm/s, default 200) fades the player's body out from the press over RunFadeMs (default 100) instead of 150+250 ms,
// so the start smoke hides it. Standing uses keep the normal fade.
std::atomic<int> g_runFadeMs{100}, g_runFadeSpeed{200};
std::atomic<double> g_runFadeAt{0};
// split from HkMotionSpeed (#160495): FormSteer pins the yokai after the attack's root motion; reads the action owner into a
static void MsSteerTick(uint64_t ctrl, uint8_t layer, uint64_t& a) {
    // human #130649: pin after the attack's root motion. Still cores never set steer, so they stay locked.
    if (Rd(ctrl + 0xE0, a) && a && layer == 0 && g_fh4.steer && g_fh4.owner && a == g_fh4.seal) {
        static thread_local int planting = 0;
        static double loggedStart = -1;
        if (!planting) {
            planting = 1;
            if (loggedStart != g_fh4.started) {
                loggedStart = g_fh4.started;
                Log("FormSteer: attack cannot move the yokai; the player position holds it t=%.3f", Now());
            }
            FormSteerBoost(g_fh4.owner);
            FormSteerHold(g_fh4.owner, a, Now());
            planting = 0;
        }
    }
}
// split from HkMotionSpeed (#160495): RunThrow pending item query confirm / cancel, and close on leaving the throw
static void RtPendingTick(uint64_t a) {
    if (a == FkPlayer()) {
        const double now = Now(), pending = g_rtPendingT.load();
        const uint32_t cur = PlayerActId(a);
        if (!ScOn() || g_fh4.owner) g_rtPendingT.store(-100);
        else if (pending >= 0) {
            const int configured = g_rtConfirmMs.load();
            const int timeout = configured > 0 ? (std::min)(configured, 200) : 200;
            const auto decision = sealuse::Check(now, pending, g_rtPendingAct.load(), cur, timeout);
            if (decision == sealuse::Decision::Confirm) {
                double expected = pending;
                if (g_rtPendingT.compare_exchange_strong(expected, -100)) {
                    g_rtAct.store(cur); g_rtFirstT.store(now);
                    g_rtAcceptT.store(now); g_rtT0.store(now);
                    Log("RunThrow: confirmed seal action 0x%X after pending item query t=%.3f", cur, now);
                    const float speed = PlayerGroundSpeed();
                    if (g_runFadeMs.load() > 0 && speed >= (float)g_runFadeSpeed.load()) {
                        g_runFadeAt.store(now);
                        Log("RunFade: confirmed moving seal %.0f cm/s t=%.3f", speed, now);
                    }
                }
            } else if (decision == sealuse::Decision::Cancel) {
                g_rtPendingT.store(-100);
            }
        }
        // The multiplier is returned, never written into persistent game rate state.
        // Leaving the verified throw immediately returns the game's original rate and disables drag/fade.
        if (!sealuse::ThrowAction(cur) || !ScOn()) {
            g_rtT0.store(-100);
            g_runFadeAt.store(0);
        }
    }
}
// split from HkMotionSpeed (#160495): is RunThrow still open for this call (closes on Fast summon, throw end, foreign act, no orb)
static bool RtOpenTick(uint64_t a, float m) {
    bool rtOn = m > 1.f && g_rtMaxMs.load() > 0 && a == FkPlayer() && !g_fh4.owner && (Now() - g_rtT0.load()) * 1000.0 < g_rtMaxMs.load();
    if (rtOn && FastPress()) {  // human #144164: RunThrow is Transform only; a press the spawn hit turned into Fast summon plays at FastSummonPlayerSpeed
        rtOn = false;
        if (g_rtT0.exchange(-100) > -50) Log("RunThrow: closed - this press is Fast summon (FastSummonPlayerSpeed rules its arm animation) t=%.3f", Now());
    }
    if (rtOn && g_throwDoneT > g_rtT0.load()) {  // #66107: the throw of this accept is over (player left the throw actions) -> no more x8
        rtOn = false;
        if (g_rtT0.exchange(-100) > -50) Log("RunThrow: closed - the throw ended %.2f s ago, normal speed t=%.3f", Now() - g_throwDoneT, Now());
    }
    if (rtOn) {
        const uint32_t cur = PlayerActId(a), at = g_rtAct.load();
        if (cur != at && cur != 0xFFFF && cur != 0xFFFFFFFF && !UseCategoryAct(cur)) {
            rtOn = false;
            g_rtClosedAct.store(cur); g_rtClosedT.store(Now());
            if (g_rtT0.exchange(-100) > -50) Log("RunThrow: closed - act 0x%X -> 0x%X is not a soul-core throw, normal speed t=%.3f", at, cur, Now());
        } else if (const int cms = g_rtConfirmMs.load(); cms > 0 && g_orbHooked.load() && !UseCategoryAct(cur)) {
            const double t1 = g_rtFirstT.load(), now = Now();
            if ((now - t1) * 1000.0 >= cms && !UseConfirmedSince(t1)) {
                rtOn = false;
                g_rtClosedAct.store(cur); g_rtClosedT.store(now);  // the game's repeated asks in this same action do not re-open it
                if (g_rtT0.exchange(-100) > -50)
                    Log("RunThrow: closed - no seal orb / throw %.0f ms after the accept (the game did not use the core), normal speed (act 0x%X) t=%.3f",
                        (now - t1) * 1000.0, cur, now);
            }
        }
    }
    return rtOn;
}
// FastPoseRate helpers (split #163592)
static __forceinline void FastPoseProgress(const uint8_t layer, const int& intLayer, const double now, double& lastT, double& prog, const float& lastRate) {
    if ((int)layer == intLayer) {
        const double dt = now - lastT;
        if (dt > 0 && dt < 0.25) prog += dt * 1000.0 * lastRate;
        lastT = now;
    }
}
// split from HkMotionSpeed (#160495): Fast summon pose hold / player speed; returns the rate to use, 0 = no override
static float FastPoseRate(uint64_t a, uint8_t layer, float r, float m) {
    if (a == FkPlayer()) {
        FastSpawnEarlyTick(a);  // human #143939
        static uint32_t poseLast = 0xFFFFFFFF; static double actT0 = 0, lastT = 0, prog = 0; static float lastRate = 1.f; static int intLayer = -1;
        static bool held = false; static double holdT0 = 0;
        const uint32_t id = PlayerActId(a);
        const double now = Now();
        if (id != poseLast && id != 0xFFFFFFFF) {
            if (poseLast != 0xFFFFFFFF && UseFamilyAct(poseLast) && UseCategoryAct(id) && !UseFamilyAct(id) && FastPress()) {
                const uint32_t was = g_poseActId.load();
                const double old = g_poseLenMs.load(), len = was == poseLast ? (std::max)(old, prog) : prog;  // anim ms, true whether held or not
                g_poseActId.store(poseLast); g_poseLenMs.store(len);
                if (was != poseLast || std::fabs(len - old) > 0.5) FastPoseSave();
                Log("FastSummon pose: toss 0x%X ended after %.0f ms (%s %.0f ms, own length %.0f anim ms, hold %d ms) -> 0x%X t=%.3f", poseLast,
                    (now - actT0) * 1000.0, held ? "held" : "not held", held ? (now - holdT0) * 1000.0 : 0.0, len, g_fastPoseMs.load(), id, now);
            }
            poseLast = id; actT0 = lastT = now; prog = 0; lastRate = 1.f; intLayer = -1; held = false;
        }
        if (intLayer < 0) intLayer = layer;
        FastPoseProgress(layer, intLayer, now, lastT, prog, lastRate);
        if (id == g_poseActId.load() && FastPress()) {
            if (const float tr = sc_fast_pose_tail_rate(g_fastPoseMs.load(std::memory_order_relaxed), g_poseLenMs.load(), prog, held ? (now - holdT0) * 1000.0 : 0.0); tr > 0.f) {
                if (!held) { held = true; holdT0 = now;
                    Log("FastSummon pose: holding toss 0x%X end at %.0f/%.0f anim ms for %d ms (rate %.3f) t=%.3f", id, prog, g_poseLenMs.load(), g_fastPoseMs.load(), tr, now); }
                if ((int)layer == intLayer) lastRate = tr;
                return tr;
            }
        }
        // human #143572: after a Fast summon press the player plays the game's own use action (live 0x7D0 -> 0x28B2, 1012 ms at x1 before the
        // toss 0x28FB) before the hand-out pose; neither FastThrow (toss ids only) nor RunThrow (Transform only) covers it. Every use-category
        // action that is not a toss, from the press until the first toss, plays x FastSummonPlayerSpeed. Same rule for every core.
        {
            static double tossT = -100;
            const double press = g_pickT.load(std::memory_order_relaxed);
            if (UseFamilyAct(id)) { if (tossT < press) tossT = now; }
            else if (const float pm = g_fastPlayerMul.load(std::memory_order_relaxed); pm > 1.f && FastPress() && tossT < press && UseCategoryAct(id)) {
                static uint32_t lid = 0; static double lpress = -1;
                if (id != lid || press != lpress) { lid = id; lpress = press;
                    Log("FastSummon player: action 0x%X layer %u rate %.3f -> %.3f (FastSummonPlayerSpeed, +%.0f ms after the press) t=%.3f", id, layer, r, r * pm, (now - press) * 1000.0, now); }
                if ((int)layer == intLayer) lastRate = r * pm;
                return r * pm;
            }
        }
        if ((int)layer == intLayer) lastRate = r * ThrowMul(id, m);
    }
    return 0.f;
}
float HkMotionSpeed(uint64_t ctrl, uint8_t layer, uint8_t flag) {
    const float r = ((float (*)(uint64_t, uint8_t, uint8_t))g_ftOrig)(ctrl, layer, flag);
    uint64_t a = 0;
    MsSteerTick(ctrl, layer, a);
    if (!(r > 0.f) || r > 50.f) return r;
    if (!a) return r;
    if (layer == 0 && a == FkPlayer()) AirSampleTick(a);
    if (const float sm = SealRateMul(a); sm != 1.f) {
        static uint64_t loggedA = 0; static float loggedM = 0; static double loggedT = 0;
        if (a != loggedA || (std::fabs(sm - loggedM) >= 0.5f && Now() - loggedT > 0.05) || (sm != loggedM && Now() - loggedT > 2) || (sm != loggedM && sm == g_tailMul.load())) {
            loggedA = a; loggedM = sm; loggedT = Now();
            Log("SealSpeed: seal %llX rate %.3f x%.2f t=%.3f", (unsigned long long)a, r, sm, Now());
        }
        return r * sm;
    }
    const float m = (ScOn() || FastPress()) ? g_ftMul.load() : 0.f;  // human #61869: forms OFF = no FastThrow / RunThrow; TASK #136502 Fast summon keeps the toss speed
    RtPendingTick(a);
    bool rtOn = RtOpenTick(a, m);
    if (layer == 0 && a == FkPlayer()) RunThrowDrag(a, rtOn ? m : 0.f);
    if (rtOn) {
        static double lt = 0;
        if (Now() - lt > 1.0) { lt = Now(); Log("RunThrow: player layer %u rate %.3f -> %.3f (act 0x%X) t=%.3f", layer, r, r * m, PlayerActId(a), Now()); }
        return r * m;
    }
    // TASK #142414/#142704 (human #142412/#142702): FastSummonPoseMs holds the END of the last toss action of a Fast summon (the action the
    // player leaves straight into a same-category non-toss action, live 28FD -> 28FB -> 28AF: 28FB is the pose, 28AF only blends to idle).
    // Its own length is learned in animation ms (time x the rate it played at) and kept in the ini; its last quarter plays over the hold.
    if (const float o = FastPoseRate(a, layer, r, m); o > 0.f) return o;
    if (a != FkPlayer()) return r;
    const uint32_t id = PlayerActId(a);
    const float tm = ThrowMul(id, m);
    if (tm == 1.f) return r;
    static uint32_t loggedId = 0; static double loggedT = 0;
    if (id != loggedId || Now() - loggedT > 5) { loggedId = id; loggedT = Now();
        Log("FastThrow: player action 0x%X layer %u rate %.3f -> %.3f (%s) t=%.3f", id, layer, r, r * tm, FastPress() ? "Fast summon: FastSummonPlayerSpeed" : "FastThrow", Now()); }
    return r * tm;
}
void FastThrowInstall() {
    const int pct = IniInt(L"Spirit", L"FastThrow", 0);
    g_rtMaxMs.store(IniInt(L"Spirit", L"RunThrowMaxMs", 1200));
    g_formSizeWatch.store(IniInt(L"Debug", L"FormSizeWatch", 0));  // diagnostic only (Dr2/Dr3 watch), off by default  // human #144446
    g_rtConfirmMs.store(IniInt(L"Spirit", L"RunThrowConfirmMs", 200));
    g_rtDrag.store(IniInt(L"Spirit", L"RunThrowDrag", 1));
    g_runFadeMs.store(IniInt(L"Spirit", L"RunFadeMs", 100)); g_runFadeSpeed.store(IniInt(L"Spirit", L"RunFadeSpeed", 200));
    g_airCm.store(IniInt(L"Spirit", L"AirBlockCm", 40)); g_airMs.store(IniInt(L"Spirit", L"AirBlockMs", 600)); g_airSlope.store(IniInt(L"Spirit", L"AirBlockSlopePct", 70) / 100.f); g_airBend.store(IniInt(L"Spirit", L"AirBendCmS", 150)); g_airBendMs.store(IniInt(L"Spirit", L"AirBendMs", 150));  // human #61234: running soul-core throw sped up too
    { wchar_t tb[32]; GetPrivateProfileStringW(L"Spirit", L"SealTailSpeed", L"2", tb, 32, IniPath()); g_tailMul.store((float)wcstod(tb, nullptr)); }
    { wchar_t tb[32]; GetPrivateProfileStringW(L"Spirit", L"SealSpeed", L"1.6", tb, 32, IniPath()); g_sealMul.store((float)wcstod(tb, nullptr)); }
    g_sealIniMul.store(g_sealMul.load());
    { wchar_t tb[32]; GetPrivateProfileStringW(L"Spirit", L"FastSummonSpeed", L"0", tb, 32, IniPath());  // TASK #136502
      g_fastSpeed.store(sc_fast_speed_clamp((int)std::lround(wcstod(tb, nullptr) * 10.0))); }
    g_tailRampMs.store((float)IniInt(L"Spirit", L"SealTailRampMs", 250));
    const bool tail = g_tailMul.load() > 1.f && IniInt(L"Spirit", L"SealEndOnHit", 0) > 0;
    const bool sspeed = g_sealMul.load() > 1.f && IniInt(L"Spirit", L"FormHide", 0) == 4;
    const bool fastOwn = g_fastSpeed.load() > SC_FAST_SPEED_MIN;  // TASK #136502: Fast summon's own speed needs the same hooks
    g_fastSmoke.store(IniInt(L"Spirit", L"FastSummonSmoke", 0));
    g_fastTrace.store(IniInt(L"Spirit", L"FastSummonTrace", 0)); g_fastTraceQuietMs.store(IniInt(L"Spirit", L"FastSummonTraceQuietMs", 0));  // TASK #137616  // TASK #137013: 0 = Fast summon has no smoke
    { wchar_t tb[32]; GetPrivateProfileStringW(L"Spirit", L"FastSummonStartSpeed", L"1", tb, 32, IniPath()); g_fastStartMul.store(sc_fast_edge_clamp((float)wcstod(tb, nullptr)));
      GetPrivateProfileStringW(L"Spirit", L"FastSummonEndSpeed", L"6", tb, 32, IniPath()); g_fastEndMul.store(sc_fast_edge_clamp((float)wcstod(tb, nullptr))); }  // TASK #137323
    { wchar_t tb[32]; GetPrivateProfileStringW(L"Spirit", L"FastSummonPlayerSpeed", L"2", tb, 32, IniPath()); g_fastPlayerMul.store((std::clamp)((float)wcstod(tb, nullptr), 1.f, 8.f)); }  // human #143572
    g_fastSpawnCm.store((std::clamp)(IniInt(L"Spirit", L"FastSummonSpawnCm", 0), 0, 600));  // human #143782
    g_fastSpawnSide.store((std::clamp)(IniInt(L"Spirit", L"FastSummonSpawnSideCm", 0), -300, 300));  // human #143826
    g_fastEarlyF.store((std::clamp)((int)GetPrivateProfileIntW(L"Spirit", L"FastSummonSpawnEarlyF", 0, IniPath()), 0, 60));  // human #143939
    Log("FastSummon player: your own actions through the toss x%.1f [Spirit] FastSummonPlayerSpeed (1 = the game's speed, FastThrow not used, human #143572/#143756)", g_fastPlayerMul.load());
    g_fastPoseMs.store(sc_fast_pose_ms_clamp(IniInt(L"Spirit", L"FastSummonPoseMs", 200)));  // TASK #142414 (human #142412)
    FastPoseLoad();  // TASK #142704
    Log("FastSummon pose: hold %d ms (FastSummonPoseMs, 0 = off), toss 0x%X own length %.0f anim ms (%s) (TASK #142748)", g_fastPoseMs.load(),
        g_poseActId.load(), g_poseLenMs.load(), g_poseActId.load() == 0xFFFFFFFF ? "not learned yet: the first Fast summon measures it" : "learned");
    const bool fastEdge = g_fastStartMul.load() > 1.f || g_fastEndMul.load() > 1.f || g_fastPlayerMul.load() > 1.f;  // human #143572
    Log("FastSummon: yokai speed %s (x%.2f now) [Spirit] FastSummonSpeed (TASK #136502), smoke %s (FastSummonSmoke, TASK #137013)",
        g_fastSpeed.load() > 0 ? "own value" : "= 90% of Transform speed", FastSummonMul(), g_fastSmoke.load() ? "kept" : "off");
    Log("FastSummon: startup x%.1f [Spirit] FastSummonStartSpeed, end pose x%.1f FastSummonEndSpeed (1 = off, attack keeps x%.2f) (TASK #137323)",
        g_fastStartMul.load(), g_fastEndMul.load(), FastSummonMul());
    if (pct <= 1 && !tail && !sspeed && !fastOwn && !fastEdge) return;
    wchar_t ab[128] = {};
    GetPrivateProfileStringW(L"Spirit", L"FastThrowActs", L"28FD,28FB,28B6", ab, 128, IniPath());
    int n = 0;
    for (wchar_t* q = ab; *q && n < 4;) {
        while (*q == L',' || *q == L' ') ++q;
        if (!*q) break;
        wchar_t* e = nullptr;
        const unsigned long v = wcstoul(q, &e, 16);
        if (e == q) break;
        if (v) g_ftActs[n++].store((uint32_t)v);
        q = e;
    }
    g_ftN.store(n);
    static const uint8_t pro[] = {0x48,0x8B,0xC4,0x48,0x89,0x58,0x08,0x48,0x89,0x68,0x10,0x48,0x89,0x70,0x18,0x48,0x89,0x78,0x20};
    const uint32_t fnRva = Grva(kComputeMotionSpeedFn);
    if (!fnRva || !FormHideCodeMatches(kComputeMotionSpeedFn, pro, sizeof(pro))) { Log("FastThrow: 134E68 prologue differs - off"); PSkip_Off("SoulCores", "FastThrow", "FastThrow"); return; }  // #163749
    const uint64_t target = g_base + fnRva;
    std::vector<uint32_t> calls;
    {   // Scan executable sections for direct E8 callers of ComputeMotionSpeed (18 on v2.02, 19 on DLC2) inside .pdata functions.
        const auto* dos = (const IMAGE_DOS_HEADER*)g_base;
        const auto* nt = (const IMAGE_NT_HEADERS64*)(g_base + dos->e_lfanew);
        const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
        for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
            if ((sec->Characteristics & (IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_READ)) != (IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_READ)) continue;
            if (sec->Misc.VirtualSize < 5) continue;
            const uint8_t* lo = (const uint8_t*)(g_base + sec->VirtualAddress);
            const uint8_t* hi = lo + sec->Misc.VirtualSize;
            for (const uint8_t* p = lo; p + 5 <= hi;) {
                const uint8_t* f = (const uint8_t*)memchr(p, 0xE8, (size_t)(hi - p) - 4);
                if (!f) break;
                int32_t rel = 0;
                memcpy(&rel, f + 1, 4);
                if ((uint64_t)(f + 5) + (int64_t)rel == target) {
                    DWORD64 ib = 0;
                    if (RtlLookupFunctionEntry((DWORD64)f, &ib, nullptr))
                        calls.push_back((uint32_t)((uint64_t)f - g_base));
                }
                p = f + 1;
            }
        }
    }
    if (calls.size() < 12 || calls.size() > 64) {
        Log("FastThrow: found %zu callers of +%X (expected 12..64) - off", calls.size(), fnRva);
        PSkip_Off("SoulCores", "FastThrow", "FastThrow"); return;  // #163749
    }
    g_ftOrig = (void*)target;
    unsigned k = 0;
    for (uint32_t rva : calls) {
        const char* why = nullptr; void* original = nullptr;
        if (!InstallCallRetargetAt((uint8_t*)(g_base + rva), "call:FastThrow134E68", (void*)&HkMotionSpeed, &original, &why)) {
            Log("FastThrow: hook +%X failed (%s)", rva, why ? why : "?"); break;
        }
        ++k;
    }
    g_ftMul.store(pct > 1 ? (float)pct : 0.f);
    Log("FastThrow: x%d on actions %d ids, hooks %u/%zu; SealSpeed x%.2f%s; SealTailSpeed x%.2f%s ramp %.0f ms", pct, n, k, calls.size(), g_sealMul.load(),
        sspeed ? "" : " (off)", g_tailMul.load(), tail ? "" : " (off)", g_tailRampMs.load());
    if (!sspeed) g_sealMul.store(0.f);
    if (k != calls.size()) { g_tailMul.store(0.f); g_sealMul.store(0.f); }  // partial hook set: no tail speedup, SealEndOnHit falls back to the despawn
    else g_ftHooked.store(true);
}
// pc #56515 [Spirit] OrbSkip=1: the seal item throws an orb object (322468 per-frame update, notes/soulcore-orb-56515.md) that shows
// effect 0x6254D and flies until the ground test 6A3BB0 (call 322DD9) hits; only then does the landing object burst and spawn the yokai
// (+0.67 s on ally, +2.6 s on pc). Two call retargets inside 322468, both only for the seal orb (orb effect param O+0x644 == 0x6254D):
// 322DD9 ground test returns 1 on the first flying tick (lands next to the player), 322958 skips creating the orb effect (zero handle,
// the game's own failure result at 29F0E7). Ally live /proc test #56515: no 0x6254D, burst +0.13 s, yokai +0.41 s (was +0.67 s).
void* g_orbLandOrig = nullptr;
void* g_orbFxOrig = nullptr;
std::atomic<uint32_t> g_orbHits{0};
uint64_t HkOrbGround(uint64_t o, uint64_t edx, uint64_t r8, uint64_t r9) {
    uint32_t fx = 0;
    if ((ScOn() || FastPress()) && o > 0x10000 && Rd(o + OrbFxOff(), fx) && fx == 0x6254D) {  // human #61869; TASK #136502 Fast summon
        g_orbT.store(Now());
        if (g_orbHits.fetch_add(1) < 4) Log("OrbSkip: seal orb %llX lands on its first tick t=%.3f", (unsigned long long)o, Now());
        return 1;
    }
    return ((uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t))g_orbLandOrig)(o, edx, r8, r9);
}
uint64_t HkOrbFx(uint64_t ctrl, uint64_t out, uint64_t fx, uint64_t r9, uint64_t s5, uint64_t s6, uint64_t s7, uint64_t s8) {
    if ((uint32_t)fx == 0x6254D && out > 0x10000 && (ScOn() || FastPress())) {  // human #61869; TASK #136502 Fast summon
        *(volatile uint32_t*)out = 0;
        g_orbT.store(Now());
        Log("OrbSkip: orb effect 0x6254D skipped (ctrl %llX) t=%.3f", (unsigned long long)ctrl, Now());
        return out;
    }
    return ((uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t))g_orbFxOrig)(ctrl, out, fx, r9, s5, s6, s7, s8);
}
void OrbSkipInstall() {
    if (IniInt(L"Spirit", L"OrbSkip", 0) <= 0) return;
    const uint32_t landRva = Grva(0x322DD3), landCallRva = Grva(0x322DD9);
    const uint32_t fxRva = Grva(0x322955), fxCallRva = Grva(0x322958);
    // Verify surrounding opcodes (ignoring build-specific rel32) and both callee prologues (ground test + orb-effect spawn).
    static const uint8_t landPre[] = {0x81,0xC2,0x32,0x05,0x00,0x00,0xE8};
    static const uint8_t landPost[] = {0x84,0xC0,0x74,0x21};
    static const uint8_t landPro[] = {0x48,0x8B,0xC4,0x55,0x53,0x56,0x57,0x41,0x54,0x41,0x56,0x41,0x57,0x48,0x8D,0xA8,0x08,0xFE,0xFF,0xFF,0x48,0x81,0xEC,0xC0};
    static const uint8_t fxPre[] = {0x48,0x8B,0xCF,0xE8};
    static const uint8_t fxPost[] = {0x8B,0x08,0x89,0x4F,0x78};
    static const uint8_t fxPro[] = {0x40,0x55,0x53,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8D,0x6C,0x24,0xA8,0x48,0x81,0xEC,0x58,0x01,0x00};
    uint8_t lb[15] = {}, fb[13] = {}, lp[sizeof(landPro)] = {}, fp[sizeof(fxPro)] = {};
    int32_t landRel = 0, fxRel = 0;
    bool ok = landRva && landCallRva == landRva + 6 && fxRva && fxCallRva == fxRva + 3 &&
              Copy(lb, g_base + landRva, sizeof(lb)) && Copy(fb, g_base + fxRva, sizeof(fb)) &&
              memcmp(lb, landPre, sizeof(landPre)) == 0 && memcmp(lb + 11, landPost, sizeof(landPost)) == 0 &&
              memcmp(fb, fxPre, sizeof(fxPre)) == 0 && memcmp(fb + 8, fxPost, sizeof(fxPost)) == 0;
    if (ok) {
        memcpy(&landRel, lb + 7, 4);
        memcpy(&fxRel, fb + 4, 4);
        const uint64_t landCallee = g_base + landCallRva + 5 + (int64_t)landRel;
        const uint64_t fxCallee = g_base + fxCallRva + 5 + (int64_t)fxRel;
        ok = Copy(lp, landCallee, sizeof(lp)) && memcmp(lp, landPro, sizeof(landPro)) == 0 &&
             Copy(fp, fxCallee, sizeof(fp)) && memcmp(fp, fxPro, sizeof(fxPro)) == 0;
    }
    if (!ok) {
        Log("OrbSkip: 322468 call bytes differ (not this game build) - off");
        PSkip_Off("SoulCores", "OrbSkip", "OrbSkip");  // #163749
        return;
    }
    const char* why = nullptr;
    if (!InstallCallRetargetAt((uint8_t*)(g_base + landCallRva), "call:OrbSkipGround", (void*)&HkOrbGround, &g_orbLandOrig, &why)) {
        Log("OrbSkip: ground hook failed (%s) - off", why ? why : "?"); return;
    }
    if (!InstallCallRetargetAt((uint8_t*)(g_base + fxCallRva), "call:OrbSkipFx", (void*)&HkOrbFx, &g_orbFxOrig, &why))
        Log("OrbSkip: orb effect hook failed (%s) - orb lands at once but its effect may flash", why ? why : "?");
    g_orbHooked.store(true);  // report #22: the ground hook alone sees every seal orb (first flying tick)
    Log("OrbSkip: on (seal orb lands on its first tick, orb effect 0x6254D off)");
}
// human #61347: in the air the item gate patch is put back to the game's own 'test al,al' (so the gate asks HasSkill, which says no
// in the air), and re-applied on landing. Flipped only when the state changes (one 2-byte CAS).
std::atomic<uint64_t> g_acGate{0};
int AcGateSet(bool want);
void AirGateTick() {
    PickPoll();  // human #81220: per-core pick at the d-pad edge
    if (!g_acGate.load()) return;
    const bool air = PlayerInAir(nullptr), off = !ScOn();  // human #61869: forms OFF = game's check too
    const bool want = !air && !off;
    if (AcGateSet(want) == 1) {
        static int n = 0;
        if (n++ < 20) Log("AirBlock: item gate %s (%s) t=%.3f", want ? "attack-cancel patch on" : "back to the game's check", off ? "soul core forms OFF" : air ? "in the air" : "landed", Now());
    }
}
// pc #58429 [Spirit] AttackCancel=1: soul-core use (d-pad item whose itemdef+54 != 0 = yokai charId) cancels any attack.
// Item gate 236361C (IsEnableItemAction) lets items through only in actions with data+18 bit24; its soul-core path (deny bits
// data+0 b18 / +18 b33 / +110 b37 / +F8 b11, cond 2, next action too) is gated by HasSkill(0xEDC9) (vt+D0 = 28A88C).
// `test al,al` after that call -> `or al,1` = skill treated as learned; every other check stays (notes/attack-cancel-re.md).
// Found by AOB (site chk:AttackCancelGate, group ACANCEL), so it follows the code across game patches; no soul-core id lists.
bool AcPatch2(uint64_t a, uint8_t b0, uint8_t b1) {  // 2 bytes inside one aligned qword: single CAS
    const uint64_t w = a & ~7ull;
    if (a + 2 > w + 8) return false;
    DWORD old = 0;
    if (!VirtualProtect((void*)w, 8, PAGE_EXECUTE_READWRITE, &old)) return false;
    volatile LONG64* q = (volatile LONG64*)w;
    const LONG64 cur = *q;
    LONG64 nw = cur;
    ((uint8_t*)&nw)[a - w] = b0; ((uint8_t*)&nw)[a - w + 1] = b1;
    const bool ok = InterlockedCompareExchange64(q, nw, cur) == cur;
    VirtualProtect((void*)w, 8, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void*)w, 8);
    return ok;
}
// human #61869: the item gate bytes as wanted (true = 'or al,1' attack cancel, false = the game's 'test al,al'), from the game thread
// (AirGateTick) or the menu. 1 = changed, 0 = already so / no gate, -1 = the write failed.
std::atomic<int> g_acGateOn{0};
SRWLOCK g_acGateLock = SRWLOCK_INIT;
int AcGateSet(bool want) {
    const uint64_t g = g_acGate.load();
    if (!g) return 0;
    AcquireSRWLockExclusive(&g_acGateLock);
    int r = 0;
    if ((g_acGateOn.load() != 0) != want) {
        r = AcPatch2(g, want ? 0x0C : 0x84, want ? 0x01 : 0xC0) ? 1 : -1;
        if (r > 0) g_acGateOn.store(want ? 1 : 0);
    }
    ReleaseSRWLockExclusive(&g_acGateLock);
    return r;
}
// pc #58506: the gate patch alone did not cancel (human #58502: item queued, the running attack ignored pad cmd 0x18). The attack's
// action data checks the same skill, so answer HasSkill(0xEDC9) = yes at its source: the ctrl class's vt+D0 (28A88C, found by
// AOB fn:HasSkill; its one .rdata vtable slot is found by scanning for the pointer). Only id 0xEDC9 is changed; logs which
// callers ask (first 16 return addresses) so a test shows whether the action graph uses this path.
using HasSkillFn = uint64_t (*)(uint64_t, uint32_t, uint32_t);
HasSkillFn g_hasSkillOrig = nullptr;
std::atomic<uint64_t> g_acCallers[16];
std::atomic<uint32_t> g_acCalls{0};
uint64_t HkHasSkill(uint64_t ctrl, uint32_t id, uint32_t p3) {
    const uint64_t r = g_hasSkillOrig(ctrl, id, p3);
    if ((uint16_t)id == 0xEDC9) PickPoll();  // human #81220: the accept is the press: decide before any gate below
    if (!ScOn()) return r;  // human #61869: forms OFF = the game's own answer (no AirBlock / RunThrow / RunFade)
    if ((uint16_t)id != 0xEDC9) return r;
    const uint64_t ra = (uint64_t)_ReturnAddress() - g_base;
    for (auto& c : g_acCallers) {
        uint64_t cur = c.load();
        if (cur == ra) break;
        if (!cur && c.compare_exchange_strong(cur, ra)) { Log("AttackCancel: HasSkill(0xEDC9) asked from +%llX (game says %d) -> 1", (unsigned long long)ra, (int)(r & 0xFF)); break; }
    }
    g_acCalls.fetch_add(1);
    if (uint64_t a = 0; Rd(ctrl + 0xE0, a) && a && a == FkPlayer() && !g_fh4.owner) {
        float dy = 0;
        if (PlayerInAir(&dy)) {  // human #61290/#61347: no soul core in the air - answer 'no' (the item gate patch is off in the air too)
            static double lt = 0;
            if (Now() - lt > 1.0) { lt = Now(); float bd = 0; PlayerInAir(nullptr, &bd); Log("AirBlock: soul-core use refused in the air (height range %.0f cm, bend %.0f cm/s, act 0x%X, game said %d) t=%.3f", dy, bd, PlayerActId(a), (int)(r & 0xFF), Now()); }
            return r & ~0xFFull;
        }
    }
    if (uint64_t a = 0; Rd(ctrl + 0xE0, a) && a && a == FkPlayer() && !g_fh4.owner) {
        // #29: every d-pad item reaches this query. Arm only; no rate, drag, fade,
        // or accepted-use timestamp changes until HkMotionSpeed observes a seal action.
        const double now = Now();
        if (now - g_rtPendingT.load() > 0.2 && now - g_rtT0.load() > 0.2) {
            g_rtPendingAct.store(PlayerActId(a));
            g_rtPendingT.store(now);
        }
    }
    return (r & 0xFF) ? r : 1;
}
// TASK #197728: the one .rdata vtable slot of HasSkill. Stock: the slot holds fn. When another module swapped that slot first
// (a vtable hook), it holds a pointer into that module, which keeps fn as its original (8-byte aligned, in its non-code
// sections). So: a slot pointing into another loaded module, between two game-code pointers (inside a vtable), whose module
// holds fn. Returns the number of slots found (1 = *slot set, *cur = what it holds).
static bool ModHoldsQword(uint64_t addrIn, uint64_t want) {
    HMODULE m = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)addrIn, &m) || !m) return false;
    if ((uint64_t)m == g_base) return false;
    const auto* nt = (const IMAGE_NT_HEADERS64*)((uint64_t)m + ((const IMAGE_DOS_HEADER*)m)->e_lfanew);
    const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        if (sec->Characteristics & IMAGE_SCN_MEM_EXECUTE) continue;
        if (!(sec->Characteristics & IMAGE_SCN_MEM_READ)) continue;
        const uint64_t a0 = ((uint64_t)m + sec->VirtualAddress + 7) & ~7ull, a1 = (uint64_t)m + sec->VirtualAddress + sec->Misc.VirtualSize;
        for (uint64_t a = a0; a + 8 <= a1; a += 8) {
            uint64_t v = 0;
            if (!Copy(&v, a, 8)) break;
            if (v == want) return true;
        }
    }
    return false;
}
static int HasSkillSlot(uint64_t fn, uint64_t* slotOut, uint64_t* curOut) {
    const auto* dos = (const IMAGE_DOS_HEADER*)g_base;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(g_base + dos->e_lfanew);
    const uint64_t end = g_base + nt->OptionalHeader.SizeOfImage;
    uint64_t tx0 = 0, tx1 = 0;
    const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec)
        if (!memcmp(sec->Name, ".text", 5)) { tx0 = g_base + sec->VirtualAddress; tx1 = tx0 + sec->Misc.VirtualSize; }
    int hits = 0;
    sec = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        if (memcmp(sec->Name, ".rdata", 6)) continue;
        const uint64_t a0 = (g_base + sec->VirtualAddress + 7) & ~7ull, a1 = g_base + sec->VirtualAddress + sec->Misc.VirtualSize;
        for (uint64_t a = a0; a + 8 <= a1; a += 8)
            if (*(const uint64_t*)a == fn) { *slotOut = a; *curOut = fn; ++hits; }
    }
    if (hits || !tx0) return hits;
    sec = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        if (memcmp(sec->Name, ".rdata", 6)) continue;
        const uint64_t a0 = (g_base + sec->VirtualAddress + 15) & ~7ull, a1 = g_base + sec->VirtualAddress + sec->Misc.VirtualSize - 8;
        for (uint64_t a = a0; a + 8 <= a1; a += 8) {
            const uint64_t v = *(const uint64_t*)a;
            if (v >= g_base && v < end) continue;
            if (v < 0x10000 || v >= 0x7FFFFFFF0000ull) continue;
            const uint64_t lo = *(const uint64_t*)(a - 8), hi = *(const uint64_t*)(a + 8);
            if (lo < tx0 || lo >= tx1 || hi < tx0 || hi >= tx1) continue;
            if (!ModHoldsQword(v, fn)) continue;
            *slotOut = a; *curOut = v; ++hits;
        }
    }
    if (hits) Log("AttackCancel: HasSkill slot holds another module's hook (%d slot(s) found by their saved original)", hits);
    return hits;
}
void AttackCancelSkillInstall() {
    static const uint8_t want[] = {0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x6C,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,
                                   0x48,0x83,0xEC,0x20,0x48,0x8B,0x99,0xE0,0x00,0x00,0x00,0x45,0x33,0xED,0x0F,0xB7,0xF2,0x4C,0x8B,0xF9,0x48,0x85,0xDB};
    const uint64_t fn = (uint64_t)Site("fn:HasSkill");
    uint8_t b[sizeof(want)] = {};
    // v2.02 allocates movzx esi,dx / mov r15,rcx (F2 / F9); DLC2 allocates edi / r14 (FA / F1).
    const bool ok = fn && Copy(b, fn, sizeof(b)) && memcmp(b, want, 40) == 0 && b[41] == 0x4C && b[42] == 0x8B &&
                    ((b[40] == 0xF2 && b[43] == 0xF9) || (b[40] == 0xFA && b[43] == 0xF1)) && memcmp(b + 44, want + 44, 3) == 0;
    if (!ok) { Log("AttackCancel: HasSkill pattern not found - skill hook off"); PSkip_Off("SoulCores", "AttackCancel skill hook", "AttackCancel"); return; }  // #163749
    uint64_t slot = 0, cur = fn;
    int hits = HasSkillSlot(fn, &slot, &cur);
    if (hits != 1) { Log("AttackCancel: HasSkill vtable slots=%d (want 1) - skill hook off", hits); PSkip_Off("SoulCores", "AttackCancel skill hook", "AttackCancel"); return; }  // #163749
    DWORD old = 0;
    if (!VirtualProtect((void*)slot, 8, PAGE_READWRITE, &old)) { Log("AttackCancel: vtable slot not writable - skill hook off"); return; }
    // TASK #197728: chain, never assume the slot is stock. Keep whatever pointer the slot holds now (the game's HasSkill, or another
    // module's hook that calls HasSkill itself) and swap only if it is still that pointer; a module that swaps it in between is
    // re-read and chained too.
    bool done = false;
    for (int tries = 0; tries < 16 && !done; ++tries) {
        cur = *(volatile uint64_t*)slot;
        if (cur == (uint64_t)&HkHasSkill) { done = true; break; }
        g_hasSkillOrig = (HasSkillFn)cur;
        MemoryBarrier();
        done = (uint64_t)InterlockedCompareExchange64((volatile LONG64*)slot, (LONG64)(uint64_t)&HkHasSkill, (LONG64)cur) == cur;
    }
    VirtualProtect((void*)slot, 8, old, &old);
    if (!done) { Log("AttackCancel: vtable slot kept changing - skill hook off"); PSkip_Off("SoulCores", "AttackCancel skill hook", "AttackCancel"); return; }
    if (cur != fn) Log("AttackCancel: skill hook on, chained onto another module's hook (vtable +%llX holds %p, HasSkill +%llX)", (unsigned long long)(slot - g_base), (void*)cur, (unsigned long long)(fn - g_base));
    else Log("AttackCancel: skill hook on (vtable +%llX -> HasSkill +%llX, id 0xEDC9 answers yes)", (unsigned long long)(slot - g_base), (unsigned long long)(fn - g_base));
}
void AttackCancelInstall() {
    if (IniInt(L"Spirit", L"AttackCancel", 0) <= 0) return;
    const uint64_t s = (uint64_t)Site("chk:AttackCancelGate");
    uint8_t b[4] = {};
    if (!s || !Copy(b, s + 20, 4)) { Log("AttackCancel: item gate pattern not found (game patch?) - off"); PSkip_Off("SoulCores", "AttackCancel", "AttackCancel"); return; }  // #163749
    if (b[0] == 0x0C && b[1] == 0x01) {
        Log("AttackCancel: already on at +%llX", (unsigned long long)(s + 20 - g_base));
        g_acGateOn.store(1); g_acGate.store(s + 20);
        if (!g_scForms.load()) AcGateSet(false);  // human #61869
        return;
    }
    if (b[0] != 0x84 || b[1] != 0xC0 || b[2] != 0x0F || b[3] != 0x84) { Log("AttackCancel: +%llX is not 'test al,al; jz' - off", (unsigned long long)(s + 20 - g_base)); PSkip_Off("SoulCores", "AttackCancel", "AttackCancel"); return; }  // #163749
    g_acGateOn.store(0); g_acGate.store(s + 20);
    // human #61869: with SoulCoreForms=0 the gate stays the game's own until the menu turns forms ON (AcGateSet), the skill hook passes through
    if (g_scForms.load() && AcGateSet(true) < 0) { g_acGate.store(0); Log("AttackCancel: patch +%llX failed - off", (unsigned long long)(s + 20 - g_base)); return; }
    Log("AttackCancel: %s at +%llX (soul cores skip HasSkill(0xEDC9) in the item gate; deny bits kept)", g_scForms.load() ? "on" : "ready, soul core forms OFF (gate unpatched)", (unsigned long long)(s + 20 - g_base));
    AttackCancelSkillInstall();
}
// human #130513: the profile API caches the ini, so an outside edit would not show up. Read the file itself.
static int FormSteerFileInt(const char* key, int fallback) {
    const wchar_t* path = IniPath();
    if (!path || !path[0]) return fallback;
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return fallback;
    char buf[32768];
    DWORD n = 0;
    const BOOL ok = ReadFile(h, buf, sizeof(buf) - 1, &n, nullptr);
    CloseHandle(h);
    if (!ok || n == 0 || n >= sizeof(buf)) return fallback;
    if (n >= 2 && (unsigned char)buf[0] == 0xFF && (unsigned char)buf[1] == 0xFE) return fallback;
    buf[n] = 0;
    const size_t klen = strlen(key);
    for (char* line = buf; line && *line; ) {
        char* nl = strchr(line, '\n');
        if (nl) *nl = 0;
        char* s = line;
        while (*s == ' ' || *s == '\t' || *s == '\r') ++s;
        if (*s != ';' && *s != '[' && strncmp(s, key, klen) == 0) {
            s += klen;
            while (*s == ' ' || *s == '\t') ++s;
            if (*s == '=') {
                ++s;
                while (*s == ' ' || *s == '\t') ++s;
                return (int)strtol(s, nullptr, 0);
            }
        }
        line = nl ? nl + 1 : nullptr;
    }
    return fallback;
}
static void FormSteerPoll(double now) {
    static double next = 0;
    if (now < next) return;
    next = now + 0.5;
    const int on = FormSteerFileInt("FormSteer", g_formSteer.load()) > 0 ? 1 : 0;
    int cm = FormSteerFileInt("FormSteerCm", g_formSteerCm.load());
    int travel = FormSteerFileInt("FormSteerTravelCm", g_formSteerTravelCm.load());
    int move = FormSteerFileInt("FormSteerMove", g_formSteerMove.load());
    if (cm < 0) cm = 0;
    if (cm > 100000) cm = 100000;
    if (travel < 0) travel = 0;
    if (travel > 100000) travel = 100000;
    if (move < 1) move = 1;
    if (move > 8) move = 8;
    { int op = (std::clamp)(FormSteerFileInt("SealBodyOpacity", g_sealBodyPct.load()), 0, 100);  // human #140631 live opacity
      if (op != g_sealBodyPct.load()) { Log("SealBodyOpacity live %d (was %d)", op, g_sealBodyPct.load()); g_sealBodyPct.store(op); } }
    { int sp = FormSteerFileInt("FormSteerSpeed", g_formSteerSpeed.load()); sp = (std::clamp)(sp, 0, 5000);  // TASK #139948 live tuning
      if (sp != g_formSteerSpeed.load()) { Log("FormSteerSpeed live %d (was %d)", sp, g_formSteerSpeed.load()); g_formSteerSpeed.store(sp); } }
    const int wasOn = g_formSteer.load(), wasCm = g_formSteerCm.load(), wasTravel = g_formSteerTravelCm.load(), wasMove = g_formSteerMove.load();
    if (on == wasOn && cm == wasCm && travel == wasTravel && move == wasMove) return;
    g_formSteer.store(on);
    g_formSteerCm.store(cm);
    g_formSteerTravelCm.store(travel);
    g_formSteerMove.store(move);
    Log("FormSteer live on=%d cm=%d travel=%d move=%d (was on=%d cm=%d travel=%d move=%d)", on, cm, travel, move, wasOn, wasCm, wasTravel, wasMove);
}
// TASK #141407 (escape walls #141235/#141194, RE notes/collision-move-141253.md). The game casts WorldRaycast 19BB08 before it moves
// a character (2043E84: from pos+(0,100,0) to from+step, mask 70EEA8(team chr+91C, kind B9E50(chr), ..), flag 1, ignore 0; a hit = no
// step). FormSteerBoost casts the same ray before its extra stick step. 1 = hit (hit point / normal out), 0 = clear, -1 = the ray is not
// available (code bytes differ, no collision world, fault) - the caller then skips the extra step, it never steps unchecked.
static int FormSteerWallRay(uint64_t chr, const float* from3, const float* to3, float* hitOut, float* nrmOut) {
    static int guard = -1;
    if (guard < 0) {
        static const uint8_t ray[16] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x70, 0x10, 0x48, 0x89, 0x78, 0x18, 0x4C};
        static const uint8_t msk[16] = {0x41, 0xB9, 0xD7, 0x40, 0x00, 0x00, 0x83, 0xF9, 0x02, 0x74, 0x61, 0x83, 0xF9, 0x01, 0xB8, 0xD7};
        static const uint8_t kind0[8] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x83, 0xB9};
        static const uint8_t kind1[4] = {0xFF, 0x48, 0x8B, 0xD9};
        static const uint8_t extra[16] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x81, 0xE8, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xD9};
        auto kindOk = [&]() {
            const uint32_t r = Grva(0xB9E50);
            uint8_t kb[16] = {};
            uint32_t off = 0;
            if (!r || !Copy(kb, g_base + r, sizeof(kb)) || memcmp(kb, kind0, sizeof(kind0)) != 0 || memcmp(kb + 12, kind1, sizeof(kind1)) != 0) return false;
            memcpy(&off, kb + 8, 4);
            return off == 0xAB84u || off == 0xAB94u;
        };
        const bool ok = FormHideCodeMatches(0x19BB08, ray, 16) && FormHideCodeMatches(0x70EEA8, msk, 16) &&
                        kindOk() && FormHideCodeMatches(0xB9C74, extra, 16);
        guard = ok ? 1 : 0;
        Log("FormSteerWall: world ray 19BB08 + mask 70EEA8 %s", ok ? "ok - the stick step is wall-checked" : "code differs - no extra stick step");
        if (!ok) PSkip_Off("SoulCores", "FormSteerWall", "FormSteer");  // #163749
    }
    if (!guard || !chr) return -1;
    uint64_t ctx = 0;
    if (!Rd(GameAt(Grva(0x45B9E50)), ctx) || !ctx) {
        static bool noted = false;
        if (!noted) { noted = true; Log("FormSteerWall: no collision world (45B9E50 = 0) - no extra stick step"); }
        return -1;
    }
    int team = 0;
    if (!Rd(chr + ActorHiOff(0x91C), team)) return -1;
    alignas(16) float from[4] = {from3[0], from3[1], from3[2], 1.f};
    alignas(16) float to[4] = {to3[0], to3[1], to3[2], 1.f};
    alignas(16) float hit[4] = {}, nrm[4] = {};
    uint64_t rec = 0;
    __try {
        const int kd = ((int (*)(uint64_t))(GameAt(Grva(0xB9E50))))(chr);
        const bool noExtra = ((uint64_t (*)(uint64_t))(GameAt(Grva(0xB9C74))))(chr) == 0;  // as 0xB1410's per-frame character cast
        const uint64_t mask = ((uint64_t (*)(int, int, bool))(GameAt(Grva(0x70EEA8))))(team, kd, noExtra);
        rec = ((uint64_t (*)(uint64_t, const float*, const float*, float*, float*, uint64_t, bool, uint64_t))(GameAt(Grva(0x19BB08))))(
            ctx, from, to, hit, nrm, mask, true, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        guard = 0;
        Log("FormSteerWall: the world ray faulted on chr %llX - no extra stick step from now on", (unsigned long long)chr);
        return -1;
    }
    if (!rec) return 0;
    if (hitOut) memcpy(hitOut, hit, 12);
    if (nrmOut) memcpy(nrmOut, nrm, 12);
    return 1;
}
// human #130685 / #130692 / #130698 / #130704. While the stick steers, one ground step of the player is multiplied by
// FormSteerBoost helpers (split #161686)
static void FormSteerSpeedScale(double dt, float d, int spd, int mul, double now, float& k) {   // native step speed of this yokai (cm/s), logged once a second so the baseline can be read from any core
    const float v = dt > 0.0005 ? d / (float)dt : 0.f;
    static double sumT = 0, logT = 0; static float sumD = 0;
    sumT += dt; sumD += d;
    if (v > 0.f && spd > 0) k = (std::clamp)((float)spd / v, 0.2f, (float)(std::max)(mul, 1)) - 1.f;
    if (now - logT > 1.0 && sumT > 0.05) {
        Log("FormSteerSpeed: native %.0f cm/s, scale x%.2f -> %.0f cm/s (FormSteerSpeed %d, FormSteerMove %d) t=%.3f",
            sumD / sumT, k + 1.f, sumD / sumT * (k + 1.f), spd, mul, now);
        logT = now; sumT = 0; sumD = 0;
    }
}
static void FormSteerWallStep(uint64_t player, const float (&from)[3], float (&to)[4], float (&hit)[3], float (&nrm)[3], double now, float& sx, float& sz, int& r) {
    if (r == 1) {
        float ox = 0, oz = 0;
        const bool slid = SteerWallSlide(sx, sz, nrm[0], nrm[2], &ox, &oz) && (ox * ox + oz * oz) > 0.0004f;
        int r2 = -1;
        if (slid) { SteerWallProbeEnd(from, ox, oz, 30.f, to); r2 = FormSteerWallRay(player, from, to, nullptr, nullptr); }
        static double wallLogT = 0;
        if (now - wallLogT > 0.5) {
            wallLogT = now;
            Log("FormSteerWall: step %.0f,%.0f hits at %.0f/%.0f/%.0f n=%.2f,%.2f,%.2f -> %s t=%.3f", sx, sz, hit[0], hit[1], hit[2], nrm[0], nrm[1], nrm[2],
                r2 == 0 ? "slides along the wall" : "no extra step", now);
        }
        if (r2 == 0) { sx = ox; sz = oz; } else r = -1;
    }
}
// FormSteerMove (5 = five times as far). 1 leaves the game's own step. The attack still cannot walk the yokai.
static void FormSteerBoost(uint64_t player) {
    const int mul = g_formSteerMove.load();
    float p[4] = {};
    if (!player || !Copy(p, player + 0x110, 12) || !std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) return;
    static uint64_t who = 0;
    static float lx = 0, lz = 0;
    static double lt = 0;
    const double now = Now();
    if (who == player && now - lt < 0.008) return;
    const bool fresh = who != player || now - lt > 0.25;
    const double dt = now - lt;
    who = player;
    lt = now;
    const int spd = g_formSteerSpeed.load();
    if (fresh || (mul <= 1 && spd <= 0)) { lx = p[0]; lz = p[2]; return; }
    // TASK #138833: boost only what the player steers. No stick/move key in the last 150 ms, or off the ground (falling or
    // carried by the lunge) -> the game's own step stays x1. Before, a yokai push with no input was multiplied into walls.
    const ULONGLONG tk = GetTickCount64();
    const bool keys = (GetAsyncKeyState('W') | GetAsyncKeyState('A') | GetAsyncKeyState('S') | GetAsyncKeyState('D')) & 0x8000;
    const bool steering = tk - g_formStickAt.load(std::memory_order_relaxed) < 150 || keys;
    const float groundY = g_followGround.bodyHave ? g_followGround.bodyY : g_followGround.y;  // human #140988: the yokai may walk up/down
    const bool grounded = player != g_followGround.owner || std::fabs(p[1] - groundY) <= 80.f;
    if (!steering || !grounded) { lx = p[0]; lz = p[2]; return; }
    const float dx = p[0] - lx, dz = p[2] - lz;
    const float d = std::sqrt(dx * dx + dz * dz);
    if (!(d > 0.02f) || d > 250.f) { lx = p[0]; lz = p[2]; return; }
    float k = (float)(mul - 1);
    {
        FormSteerSpeedScale(dt, d, spd, mul, now, k);
    }
    if (std::fabs(k) < 0.01f) { lx = p[0]; lz = p[2]; return; }
    // TASK #141407: the extra step is cast against the world first (the game's own 2043E84 rule: chest height 100, the step plus its
    // 30 cm recovery lead). A wall hit slides the step along the wall; if the slide hits too, this tick adds nothing (the game's own
    // step still runs). No ray available = no extra step, never an unchecked one.
    float sx = dx * k, sz = dz * k;
    {
        const float from[3] = { p[0], p[1] + 100.f, p[2] };
        float to[4] = {}, hit[3] = {}, nrm[3] = {};
        SteerWallProbeEnd(from, sx, sz, 30.f, to);
        int r = FormSteerWallRay(player, from, to, hit, nrm);
        FormSteerWallStep(player, from, to, hit, nrm, now, sx, sz, r);
        if (r < 0) { lx = p[0]; lz = p[2]; return; }
    }
    const float np[3] = { p[0] + sx, p[1], p[2] + sz };
    if (!FormPinWarpCall(player, np)) {
        WrBytes(player + 0x110, &np[0], 4);
        WrBytes(player + 0x118, &np[2], 4);
    }
    float got[4] = {};
    if (Copy(got, player + 0x110, 12) && std::isfinite(got[0]) && std::isfinite(got[2])) { lx = got[0]; lz = got[2]; }
    else { lx = np[0]; lz = np[2]; }
}
// human #130536. chr+0x110 is the attack root (the lunge). The yokai body is the physics controller
// [[chr+3B0]+30], and 669C40 writes its position at +0x70. A missing body does not fall back to the attack.
static bool FormSteerBodyPos(uint64_t seal, float* p) {
    uint64_t ai = 0, comp = 0;
    if (!seal || !Rd(seal + 0x3B0, ai) || !ai || !Rd(ai + 0x30, comp) || !comp) return false;
    if (!Copy(p, comp + 0x70, 16)) return false;
    if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) return false;
    // human #130553: +0x70 is still 0 on the first sample. That read is ~2.5 km from the actor
    // (log 22:40:25, 253808 cm) and armed the stick at the spawn. The body stays near the actor;
    // a not-ready controller does not. A real lunge is about 1 m.
    float root[4] = {};
    if (!Copy(root, seal + 0x110, 12) || !std::isfinite(root[0]) || !std::isfinite(root[1]) || !std::isfinite(root[2])) return false;
    const float rx = p[0] - root[0], ry = p[1] - root[1], rz = p[2] - root[2];
    if (sqrtf(rx * rx + ry * ry + rz * rz) > 500.f) return false;
    return true;
}
// human #130495. True once this form's yokai body has moved FormSteerCm from its first spot. Does not move anyone.
// M12l (#160923): FormSteerTick blocks, moved verbatim. Root travel: true once the root moved FormSteerTravelCm.
static bool FormSteerRootArm(double now) {
    // human #130619. chr+0x110 is the spot the player follows. 5129B stayed under 160 cm.
    // 5216E passed 400 cm in the first second, during the attack, and the stick stayed off.
    float root[4] = {};
    if (Copy(root, g_fh4.seal + 0x110, 12) && std::isfinite(root[0]) && std::isfinite(root[1]) && std::isfinite(root[2])) {
        if (!g_fh4.steerRootHave) {
            memcpy(g_fh4.steerRoot0, root, sizeof(root));
            g_fh4.steerRootHave = true;
        } else {
            const float rdx = root[0] - g_fh4.steerRoot0[0], rdy = root[1] - g_fh4.steerRoot0[1], rdz = root[2] - g_fh4.steerRoot0[2];
            const float rootD = sqrtf(rdx * rdx + rdy * rdy + rdz * rdz);
            if (rootD > g_fh4.steerRootD && rootD < 3000.f) g_fh4.steerRootD = rootD;
            const int travelCm = g_formSteerTravelCm.load();
            if (travelCm > 0 && rootD >= (float)travelCm && rootD < 3000.f) {
                g_fh4.steer = true;
                g_fh4.steerD = rootD;
                FormCoreMarkMoved(g_pickCore.load(std::memory_order_relaxed));  // TASK #137000
                Log("FormSteer: yokai moved %.0f cm from where it started -> left stick steers t=%.3f", rootD, now);
                return true;
            }
        }
    }
    return false;
}
// the yokai is in an attack action: slide the anchor with the landing, note an attack move once
static void FormSteerAttackSlide(const float (&p)[4], float d, int cm, uint32_t act, double now) {
    // human #130570: the 46-83 cm (log 22:44-22:56) is this attack landing. Slide the spot with it
    // so idle measures travel after the landing, not the drop onto the player.
    if (act != 0 && act != 0xFFFF && act != 0xFFFFFFFF) {
        memcpy(g_fh4.steerP0, p, sizeof(p));
        g_fh4.steerD = 0;
    }
    if (cm > 0 && d >= (float)cm && !g_fh4.steerAtkNoted) {
        g_fh4.steerAtkNoted = true;
        Log("FormSteer: attack 0x%X moved %.0f cm, not the body, stick stays off t=%.3f", act, d, now);
    }
}
// idle body moved FormSteerCm: steer from here on
static void FormSteerIdleArm(const float (&p)[4], float d, double now) {
    g_fh4.steer = true;
    FormCoreMarkMoved(g_pickCore.load(std::memory_order_relaxed));  // TASK #137000
    float gap = -1.f;
    float atk[4] = {};
    if (Copy(atk, g_fh4.seal + 0x110, 12) && std::isfinite(atk[0]) && std::isfinite(atk[1]) && std::isfinite(atk[2])) {
        const float ax = atk[0] - p[0], ay = atk[1] - p[1], az = atk[2] - p[2];
        gap = sqrtf(ax * ax + ay * ay + az * az);
    }
    Log("FormSteer: idle body moved %.0f cm from the landing (attack root %.0f cm off) -> left stick steers, attacks stay off t=%.3f", d, gap, now);
}
static bool FormSteerTick(double now) {
    if (!FormSteerForCore(g_fh4.seal) || !g_fh4.seal) {  // TASK #136987: Transform steers only once detection arms it
        if (g_fh4.steer) { g_fh4.steer = false; g_fbLS.store(g_fbLSIni); }
        return false;
    }
    if (g_fh4.steer) return true;
    // human #141372: [Spirit] FormCoresMove - this core steers from the start, no travel detection.
    if (const uint32_t core = FormCoreOf(g_fh4.seal); CoreMoveForced(core)) {  // TASK #142639
        g_fh4.steer = true;
        Log("FormSteer: core %X in FormCoresMove -> left stick steers from the start t=%.3f", core, now);
        return true;
    }
    if (FormSteerRootArm(now)) return true;
    float p[4] = {};
    if (!FormSteerBodyPos(g_fh4.seal, p)) return false;
    if (!g_fh4.steerHave) { memcpy(g_fh4.steerP0, p, sizeof(p)); g_fh4.steerHave = true; return false; }
    const float dx = p[0] - g_fh4.steerP0[0], dy = p[1] - g_fh4.steerP0[1], dz = p[2] - g_fh4.steerP0[2];
    const float d = sqrtf(dx * dx + dy * dy + dz * dz);
    if (d > 1500.f) {  // the saved point was still the zero controller; start over at the real body
        memcpy(g_fh4.steerP0, p, sizeof(p));
        g_fh4.steerD = 0;
        g_fh4.steerAtkNoted = false;
        Log("FormSteer: ignored a %.0f cm jump and re-anchored on the body t=%.3f", d, now);
        return false;
    }
    if (d > g_fh4.steerD) g_fh4.steerD = d;
    const int cm = g_formSteerCm.load();
    // human #130570. The attack action moves this spot (22:45:40, act 0xC53, 46 cm, gap 0) while the
    // yokai they see stays put. Idle is action 0x1. Arm only after the landing, if the body then moves.
    const uint32_t act = PlayerActId(g_fh4.seal);
    if (act != 1) {
        FormSteerAttackSlide(p, d, cm, act, now);
        return false;
    }
    if (cm > 0 && d >= (float)cm) {
        FormSteerIdleArm(p, d, now);
        return true;
    }
    return false;
}
// 0 = pin seal to player, 1 = follow the seal, 2 = neither (auto probe running). Runs under g_fh4Lock.
int Fh4FollowDecide(double now) {
    const int m = g_fhFollow.load();
    if (m <= 0) return 0;
    if (m == 1) return 1;
    if (g_fh4.follow >= 0) return g_fh4.follow;
    // pc #57103: auto misfired on LEFT 5129B (lunge moved the seal 151 cm in 0.32 s vs 150 -> the player was warped = "teleport"). A seal
    // FormSlot0 captured (LEFT) is probed against FormFollowCm (default now 400); a spawn-hit seal (DOWN A2ACB) follows at once.
    if (g_fh4.fromSpawn && g_fh4.seal && g_fh4.seal == g_fkLeftChr.load()) {  // ally #57758: LEFT (5129B) never rides the seal, even when bound from the spawn hit
        g_fh4.follow = 0;
        Log("FormFollowSeal auto: LEFT seal %llX (5129B) -> pin (never follow)", (unsigned long long)g_fh4.seal);
        return 0;
    }
    if (g_fh4.fromSpawn) {  // no FormSlot0 kind-0 capture = not the LEFT (5129B) body: traveling core (DOWN A2ACB), follow at once
        g_fh4.follow = 1;
        Log("FormFollowSeal auto: seal bound from the spawn hit (no FormSlot0 capture) -> FOLLOW");
        return 1;
    }
    float p[4] = {};
    if (!Copy(p, g_fh4.seal + 0x110, 16)) return 2;
    if (g_fh4.followT0 <= 0) { memcpy(g_fh4.sealP0, p, sizeof(p)); g_fh4.followT0 = now; return 2; }
    const float dx = p[0] - g_fh4.sealP0[0], dy = p[1] - g_fh4.sealP0[1], dz = p[2] - g_fh4.sealP0[2];
    const float d = sqrtf(dx * dx + dy * dy + dz * dz);
    if (d >= (float)g_fhFollowCm.load()) g_fh4.follow = 1;
    else if ((now - g_fh4.followT0) * 1000.0 >= g_fhFollowProbeMs.load()) g_fh4.follow = 0;
    else return 2;
    Log("FormFollowSeal auto: seal moved %.0f cm in %.2f s -> %s", d, now - g_fh4.followT0, g_fh4.follow ? "FOLLOW (player rides the seal)" : "pin");
    return g_fh4.follow;
}
// human #60993: GetTickCount of the last soul-core form start (any core, any start path: d-pad, attack cancel, spawn hit).
// Nioh3Training's infinite soul core reads it with GetProcAddress, so a core used through a path whose throw act it never sees is put back.
static std::atomic<unsigned> g_formUseTick{0};
extern "C" __declspec(dllexport) unsigned Nioh3SoulCores_FormUseTick() { return g_formUseTick.load(); }
// human #58117: [Spirit] FormHideDelayMs (default 0 = unchanged) postpones the FormHide=4 begin (player hidden + input blocked) by this
// long after its trigger (LEFT press edge or the fresh seal capture), so the player stays visible a little longer at the form start.
// Read on every trigger; the Soul core tuning menu page writes it live. A pending begin is dropped if the mode/player changes meanwhile.
std::atomic<int> g_fhDelayMs{400};
// #72299 / #72586 / #72621: while a form is live, a later spawn replaces the seal only when it is a new seal.
// The game's own spawn note carries that: a real seal has a motion, or it appears away from the player.
// A motion-0 spawn under 1 m is the extra body of the same call. On the main pc that body landed at
// 0.0, 0.2, and 0.7 m. The moving seal in the same call was 1.5 m and had a motion. No id list.
// #73244: a missing distance is not far. The note slot holds one spawn, and the next spawn in the world
// replaces it. That must not turn a body we already kept into a new seal.
static bool LaterSpawnReplacesLiveSeal(uint32_t motion, float dist) {
    if (motion != 0) return true;
    if (dist >= 1.f) return true;
    return false;
}
static uint64_t g_keptFor = 0;
static uint64_t g_keptChr[4] = {};
static float g_keptDist[4] = {};
static void ClearKeptExtras() {
    g_keptFor = 0;
    for (int i = 0; i < 4; ++i) { g_keptChr[i] = 0; g_keptDist[i] = 0.f; }
}
static bool KeptExtra(uint64_t seal, uint64_t chr, float* distOut) {
    if (!seal || !chr || g_keptFor != seal) return false;
    for (int i = 0; i < 4; ++i) if (g_keptChr[i] == chr) { if (distOut) *distOut = g_keptDist[i]; return true; }
    return false;
}
static void RememberKeptExtra(uint64_t seal, uint64_t chr, float dist) {
    if (!seal || !chr) return;
    if (g_keptFor != seal) { ClearKeptExtras(); g_keptFor = seal; }
    float ignored = 0.f;
    if (KeptExtra(seal, chr, &ignored)) return;
    for (int i = 0; i < 4; ++i) if (!g_keptChr[i]) { g_keptChr[i] = chr; g_keptDist[i] = dist; return; }
}
// human #122288: crouch cancel at the soul core transformation start. [Spirit] FormCrouchCancel = window in ms (default 200 per human #122339, 0 = off).
// An L3 (crouch) press within the window after the soul-core press (PickPoll: d-pad LEFT/DOWN edge or the game's accept) cancels the
// transformation of that press, for every core (no id list):
//  1. FormBlockPad lets L3 + the left stick through during the window (g_fccPassUntil), so the game's own crouch reaches it and cuts the
//     seal throw where the game allows it (vanilla quick-crouch cancel). x8 RunThrow and the start fade-out are stopped at once.
//  2. FormHide4Tick: a pending begin is dropped; a form already up ends through the normal end path (reason "crouch-cancel":
//     Fh4Restore = player visible, pad released) - no fade, no ghost exit. A seal the press still spawned (bound or later, up to the
//     cold-spawn limit) is despawned through SealQueueDespawn and begins no form.
//  3. Core count guard ([Spirit] FormCrouchCancelKeepCore=1). human #122360: the first guard read the equipped-core records (inv+10+i*F0)
//     and could not see the count. Now it uses the table Training's infinite soul cores puts back live (pc #57367, live 11-20 01:55):
//     records inv+0x1E0AD0 + i*0xE8 (i < 1200, u16 id == u16 base id at +0/+2, u32 count at +4). The press snapshots id + count of every
//     record; from the cancel until 3 s after it, a record with the same id whose count is exactly one below its press value gets the
//     press value written back (absolute value: idempotent with Training's own put-back). No id list: works for every core.
std::atomic<int> g_fccKeepCore{1};
std::atomic<bool> g_fccEndReq{false};
constexpr uint64_t kFccInvArr = 0x1E0AD0, kFccInvStride = 0xE8;
constexpr int kFccInvN = 1200;
struct FccInv { bool ok = false; int have = 0; uint16_t id[kFccInvN] = {}; uint32_t n[kFccInvN] = {}; bool done[kFccInvN] = {}; };
struct FccState {
    double pressT = -100, cancelT = -100, watchUntil = -100, suppressUntil = -100;
    int dir = 0; uint32_t core = 0; bool transform = false, decided = false;
    int putBack = 0, other = 0;  // core guard counts of the current cancel
};
FccState g_fcc;  // game thread only (PickPoll / FormHide4Tick)
FccInv g_fccInv;
bool FccReadInvRec(uint64_t inv, int i, uint16_t& id, uint32_t& n) {
    uint8_t h[8];
    if (!Copy(h, inv + kFccInvArr + uint64_t(i) * kFccInvStride, sizeof h)) return false;
    uint16_t base = 0; memcpy(&id, h, 2); memcpy(&base, h + 2, 2); memcpy(&n, h + 4, 4);
    if (!id || id != base || n > 999) id = 0;
    return true;
}
bool FccSnapInv() {
    FccInv& v = g_fccInv; v.ok = false; v.have = 0;
    if (!gamerva::g_known && !IsDlc2()) return false;  // structure offsets verified for v2.02 + DLC2
    const uint64_t inv = InvBase();
    if (!inv) return false;
    for (int i = 0; i < kFccInvN; ++i) {
        v.done[i] = false;
        if (!FccReadInvRec(inv, i, v.id[i], v.n[i])) { v.id[i] = 0; continue; }
        if (v.id[i]) ++v.have;
    }
    v.ok = v.have > 0;
    return v.ok;
}
// TASK #140431 (human #140428): survey equip check. Reads the same count table as the core count guard and reports how many records
// carry this item id (u16) and their count, plus the total live records, so the survey can tell an empty / unusable slot before it
// presses use. No id list. Returns -1 when the table is unreadable.
static int SurveyCoreRecordImpl(unsigned item, uint32_t* count, int* total) {
    if (count) *count = 0;
    if (total) *total = 0;
    if (!gamerva::g_known && !IsDlc2()) return -1;
    const uint64_t inv = InvBase();
    if (!inv) return -1;
    int match = 0, have = 0;
    for (int i = 0; i < kFccInvN; ++i) {
        uint16_t id = 0; uint32_t c = 0;
        if (!FccReadInvRec(inv, i, id, c) || !id) continue;
        ++have;
        if (id == (uint16_t)item) { ++match; if (count) *count += c; }
    }
    if (total) *total = have;
    return match;
}
void FccPress(double now, int dir) {
    const int ms = g_fccMs.load();
    g_fcc.pressT = now; g_fcc.dir = dir; g_fcc.core = g_pickCore.load(); g_fcc.decided = false;
    g_fccEndReq.store(false);
    g_fcc.watchUntil = -100;      // a new press closes the old count guard (its own use must stay spent)
    if (g_fcc.suppressUntil > now) Log("FormCrouchCancel: new press ends the despawn window of the cancelled press t=%.3f", now);
    g_fcc.suppressUntil = -100;
    g_fcc.transform = ms > 0 && ScOn() && g_fhMode.load() == 4;
    if (!g_fcc.transform) { g_fccPassUntil.store(0); return; }
    g_fccPassUntil.store(GetTickCount64() + (ULONGLONG)ms);
    const bool eat = FbEnsureHooked();  // human #122339: L3 in the window cancels only, never crouches
    if (eat) g_fccEatUntil.store(GetTickCount64() + (ULONGLONG)ms);
    const bool snap = g_fccKeepCore.load() && FccSnapInv();
    Log("FormCrouchCancel: press dir=%c core=%X t=%.3f window=%d ms (stick free, L3 eaten until %.3f) guard=%s (%d inventory records)",
        dir == 1 ? 'L' : 'D', g_fcc.core, now, ms, now + ms / 1000.0, !g_fccKeepCore.load() ? "off" : snap ? "snapshot" : "unreadable", g_fccInv.have);
}
void FccShowPlayer(uint64_t player, double now);
void FccPadTick(WORD bt, double now) {
    static bool l3Was = false;
    const bool l3 = (bt & 0x0040) != 0, rise = l3 && !l3Was;
    l3Was = l3;
    if (!rise || g_fcc.pressT < 0) return;
    const double d = now - g_fcc.pressT;
    if (d < 0 || d > 3.0) return;  // no soul-core press in the last 3 s: an ordinary crouch, not logged
    const int ms = g_fccMs.load(), dms = (int)(d * 1000.0 + 0.5);
    const char* why = ms <= 0 ? "FormCrouchCancel=0 (off)" : g_fcc.decided ? "this press was already decided"
                    : !g_fcc.transform ? "not a transformation press (forms OFF, core set to game summon or FormHide != 4)"
                    : dms > ms ? "late (outside the window)" : nullptr;
    if (why) {
        Log("FormCrouchCancel: L3 t=%.3f press t=%.3f delta=%d ms window=%d ms -> ignored: %s", now, g_fcc.pressT, dms, ms, why);
        if (ms > 0 && g_fcc.transform) g_fcc.decided = true;
        return;
    }
    g_fcc.decided = true; g_fcc.cancelT = now; g_fcc.putBack = g_fcc.other = 0;
    g_fcc.suppressUntil = g_fcc.pressT + 8.5;  // a cold-loaded core spawns up to ~5.5 s late (KnownTransformWaitUntil: press + 8 s)
    g_fcc.watchUntil = now + 3.0;
    g_fccPassUntil.store(GetTickCount64() + 300);  // left stick stays free a moment; the held L3 stays eaten until released (#122339)
    g_fccEndReq.store(true);
    if (g_rtT0.exchange(-100) > -50) Log("FormCrouchCancel: x8 RunThrow closed t=%.3f", now);
    g_runFadeAt.store(0);
    const bool fading = g_plOutT0.load() > 0 && now >= g_plOutT0.load();
    g_plOutT0.store(0);
    Log("FormCrouchCancel: L3 t=%.3f press t=%.3f delta=%d ms window=%d ms -> CANCELLED (form %s, start fade %s) core=%X, L3 eaten from the game %ld (no crouch)",
        now, g_fcc.pressT, dms, ms, g_fh4.owner ? "up: ends now" : "not begun: begin dropped", fading ? "undone" : "not started", g_fcc.core, g_fccEaten.load());
    if (fading) FccShowPlayer(g_plOutChr.load(), now);
}
// The start fade-out (PlayerFadeOut) may already have lowered the player's root multipliers before FormHide took over: put back the
// values it saved at its first frame, only where the current value is lower (the game rewrites +3A8 itself on the next update anyway).
void FccShowPlayer(uint64_t player, double now) {
    uint64_t root = 0; float k8 = 0, k6 = 0; bool ok = true;
    if (!player || player != FkPlayer() || !Rd(player + 0x20, root) || !root) ok = false;
    else {
        if (Rd(root + 0x3A8, k8) && std::isfinite(k8) && g_plOutK8 > 0 && k8 < g_plOutK8) ok &= WrBytes(root + 0x3A8, &g_plOutK8, 4);
        if (Rd(root + 0x248, k6) && std::isfinite(k6) && g_plOutK6 > 0 && k6 < g_plOutK6) ok &= WrBytes(root + 0x248, &g_plOutK6, 4);
    }
    Log("FormCrouchCancel: start fade undone k8 %.3f -> %.3f k6 %.3f -> %.3f ok=%d t=%.3f", k8, g_plOutK8, k6, g_plOutK6, ok, now);
}
// Core count guard poll (game thread, every FormHide4Tick).
void FccCoreTick(double now) {
    if (g_fcc.watchUntil < 0) return;
    const bool last = now >= g_fcc.watchUntil;
    const uint64_t inv = g_fccKeepCore.load() && g_fccInv.ok ? InvBase() : 0;
    for (int i = 0; i < kFccInvN && inv; ++i) {
        if (!g_fccInv.id[i] || g_fccInv.done[i]) continue;
        uint16_t id = 0; uint32_t n = 0;
        if (!FccReadInvRec(inv, i, id, n) || n == g_fccInv.n[i]) continue;
        g_fccInv.done[i] = true;
        if (id == g_fccInv.id[i] && n + 1 == g_fccInv.n[i]) {
            const bool ok = WrBytes(inv + kFccInvArr + uint64_t(i) * kFccInvStride + 4, &g_fccInv.n[i], 4);
            uint32_t back = 0; Rd(inv + kFccInvArr + uint64_t(i) * kFccInvStride + 4, back);
            ++g_fcc.putBack;
            Log("FormCrouchCancel: item %X slot %d count %u -> %u after the cancel: put back ok=%d (now %u) t=%.3f",
                id, i, g_fccInv.n[i], n, ok && back == g_fccInv.n[i], back, now);
        } else {
            ++g_fcc.other;
            Log("FormCrouchCancel: item %X slot %d changed id %X count %u -> %u (not a drop by 1) - not touched t=%.3f", g_fccInv.id[i], i, id, g_fccInv.n[i], n, now);
        }
    }
    if (!last) return;
    Log("FormCrouchCancel: core guard done %.1f s after the cancel: %d put back, %d other changes%s t=%.3f", now - g_fcc.cancelT, g_fcc.putBack, g_fcc.other,
        !g_fccKeepCore.load() ? " (FormCrouchCancelKeepCore=0)" : g_fccInv.ok ? "" : " (no press snapshot)", now);
    g_fcc.watchUntil = -100;
}
// Fh4NoSealReason helpers (split #163508)
static __forceinline void Fh4ColdWaitLog(const double coldUntil, const double normalNoSpawnAt) {
    if (coldUntil > normalNoSpawnAt) {
        static double loggedPress = -100;
        if (loggedPress != g_pickT.load()) {
            loggedPress = g_pickT.load();
            Log("FormCore cold-wait core=%X confirmed=1 deadline=%.3f press=%.3f (8000 ms)", g_pickCore.load(), coldUntil, loggedPress);
        }
    }
}
