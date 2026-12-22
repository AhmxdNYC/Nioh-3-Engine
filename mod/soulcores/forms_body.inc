// forms_body.inc - seal keep, body opacity (bosslog.cpp 3869-4891).
// Moved from Boss Rematch into Nioh3SoulCores.dll (tools plan S25). Part of forms.cpp's one translation unit: included inside
// namespace addon::bosslog (anonymous), same text as before.
// human #140631 (TASK #140634/#140408), default raised #177825: [Spirit] SealBodyOpacity=<0..100> (default 80). The transformed yokai body is drawn at this opacity
// for the whole form, every core alike: the hold value of its own model root fade [[seal+20]+248] (the fade it vanishes with) is 0.80
// instead of 1.0, the start fade-in ramps 0 -> 0.80 and the exit fade starts from it. Body only: effects/projectiles are not this root.
// 100 = the game's full body. Re-read from the ini file every 0.5 s (FormSteerPoll), so an edit applies in the running game.
std::atomic<int> g_sealBodyPct{80};
static float SealBodyAlpha() { const int p = (std::clamp)(g_sealBodyPct.load(std::memory_order_relaxed), 0, 100); return p / 100.f; }
uint64_t PressPrimarySeal(double* at);
bool NativeSealExitReady(uint64_t seal, double captureAt, uint64_t player);
bool g_nativeExitPending = false;

// pc #57569 (human #57567): [Spirit] SealGhostExit=1 (with SealEndOnHit): a despawn at the last hit also kills the yokai's projectiles / hit
// effects. Instead, at the last-hit close the form ends (FormHide4Tick reason "ghost-exit": Fh4Restore = player visible + input back, pin and
// follow stop) while the seal lives on, invisible (its model root fade [[seal+20]+248] held at 0, the same fade it uses to vanish by itself,
// ally #56223), at SealTailSpeed until its own despawn, so everything it already threw keeps flying and hitting.
std::atomic<int> g_ghostOn{0};
std::atomic<double> g_ghostReqAt{0};  // human #58053: smoke first, the player shows SealExitRevealMs later
std::atomic<uint64_t> g_ghostReq{0};   // seal whose form should end now (set by SealEndOnHitTick, consumed by FormHide4Tick)
std::atomic<uint64_t> g_ghostSeal{0};  // seal held invisible until it leaves the actor table
bool PickGhostAlive() { return g_ghostSeal.load() != 0; }
std::atomic<double> g_ghostT{0};
// pc #59670 (pc2 #59665): seal whose form must end now whatever the end settings are (FormCapTick at FormMaxSec, SealEndOnIdle when the
// queued despawn did not take). Consumed by FormHide4Tick: the form ends, the seal is held invisible (g_ghostSeal) until it really leaves.
std::atomic<uint64_t> g_fh4ForceEnd{0};
const char* g_fh4ForceWhy = "forced";
int SealQueueDespawn(uint64_t cap);
// human #58146: the smoke covers the swap. Start (LEFT press): our smoke at once (SealCoverSmoke=1), the player is hidden FormHideDelayMs
// later and the yokai body is held invisible until SealShowMs after the press (then fades in over 150 ms). Exit: the smoke, the yokai
// hidden SealExitYokaiHideMs later, the player back SealExitRevealMs after the smoke (never before the yokai is gone).
std::atomic<int> g_coverOn{1}, g_sealShowMs{400}, g_ghostHideMs{0};
std::atomic<double> g_coverT{0}, g_sealShowAt{0}, g_ghostHideAt{0};
// human #58173: the exit smoke starts while the yokai still attacks (SealExitSmokeAtMs after the press, or when its last hit burst opens,
// whichever first); at the last-hit close it fades out (SealGhostFadeMs) and the player's body fades in over SealPlayerFadeMs.
std::atomic<int> g_exitSmokeAtMs{1450}, g_plFadeMs{250}, g_exitLeadMs{600}, g_lastHitGraceMs{150};  // lead: human #60302 natural-end exit smoke
std::atomic<int> g_exitAtLastHitMs{0};  // #81898: last burst OPEN + offset; -9999 restores close-based exit
// human #107984/#107991: [Spirit] SealExitOnHelperMs (-1 = off). A hit burst whose source is a separate spawned actor (not the bound seal)
// means the yokai handed its attack to a projectile/helper; the form ends this many ms after that burst opens. The seal hides as before,
// the helper is NOT ghosted, so its projectiles stay visible and finish the attack. No per-core table.
std::atomic<int> g_exitOnHelperMs{150};  // live test #108072: 150 ms
// TASK #135613: [Spirit] SealExitEndPct (0..100, default 90, 0 = off): a hit count that is not a certain data count exits no earlier than
// this % of the core's attack duration (seal_data_hits.h SdhExitAtMs). Atomic: the Soul core tuning page changes it live.
std::atomic<int> g_exitEndPct{90};
// TASK #141441: [Spirit] SealExitZero (default 1, 0 = off): turn back on the tick the last hitbox closed and the last thrown actor is gone,
// once the seal's own action data has nothing left (SdhSealSourcesDone). Releases the EndPct / idle hold. Same rule for every core.
std::atomic<int> g_exitZero{1};
// TASK #135803: [Spirit] SealExitSettleMs (default 200, -1 = off): the EndPct hold ends this long after the last hit closes once the
// game data says every hit is in (seal_data_hits.h SdhHitsSettled). Atomic: the Soul core tuning page changes it live.
std::atomic<int> g_exitSettleMs{200};
// TASK #136113: after the last hit / projectile closes, turn back this many ms later, even while EndPct would hold for the yokai's idle.
// -1 = off (the older hold). TASK #141441: default 0 (was 700): a certain count turns back on the tick its last hit closes.
std::atomic<int> g_exitAfterShotMs{-1};
std::atomic<double> g_plFadeT0{0};
std::atomic<uint64_t> g_plFadeChr{0};
uint64_t g_plFadeRoot = 0; float g_plFadeK8 = 1.f, g_plFadeK6 = 1.f;
void PlayerFadeIn(uint64_t chr) {  // multiplier hook, after the game's own write
    const double t0 = g_plFadeT0.load(std::memory_order_relaxed);
    if (t0 <= 0 || chr != g_plFadeChr.load(std::memory_order_relaxed)) return;
    const double f = (Now() - t0) * 1000.0 / (g_plFadeMs.load() > 0 ? g_plFadeMs.load() : 1);
    uint64_t root = 0;
    if (f >= 1 || !Rd(chr + 0x20, root) || root != g_plFadeRoot) { g_plFadeT0.store(0); return; }
    float k8 = 0, k6 = 0;
    if (Rd(root + 0x3A8, k8) && k8 > g_plFadeK8 * f) { const float v = (float)(g_plFadeK8 * (f > 0 ? f : 0)); WrBytes(root + 0x3A8, &v, 4); }
    if (Rd(root + 0x248, k6) && k6 > g_plFadeK6 * f) { const float v = (float)(g_plFadeK6 * (f > 0 ? f : 0)); WrBytes(root + 0x248, &v, 4); }
}
// human #58203/#58205: the start mirrors the exit: the player's body fades out inside the start smoke (SealPlayerOutAtMs after the press,
// over SealPlayerOutMs) before FormHide hides it; the yokai then fades in over SealShowFadeMs (was a fixed 150 ms).
extern std::atomic<int> g_runFadeMs;
extern std::atomic<double> g_runFadeAt;
std::atomic<int> g_plOutAtMs{150}, g_plOutMs{250}, g_showFadeMs{250};
std::atomic<double> g_plOutT0{0};
std::atomic<uint64_t> g_plOutChr{0};
void PlayerFadeOut(uint64_t chr) {  // multiplier hook, after the game's own write; holds 0 until FormHide takes over (or 1.5 s)
    const double t0 = g_plOutT0.load(std::memory_order_relaxed);
    if (t0 <= 0 || chr != g_plOutChr.load(std::memory_order_relaxed)) return;
    const double now = Now();
    const double rf = g_runFadeAt.load();  // human #61327: moving use -> fade from the accept over RunFadeMs
    const bool run = rf > 0 && t0 - rf < 1.0 && t0 - rf > -1.0 && now >= rf;
    if (now < t0 && !run) return;
    if (now - t0 > 1.5 || g_fh4.owner == chr) { g_plOutT0.store(0); return; }  // FormHide holds it hidden from here
    double f = run ? 1.0 - (now - rf) * 1000.0 / (g_runFadeMs.load() > 0 ? g_runFadeMs.load() : 1)
                   : 1.0 - (now - t0) * 1000.0 / (g_plOutMs.load() > 0 ? g_plOutMs.load() : 1);
    if (f < 0) f = 0;
    uint64_t root = 0;
    if (!Rd(chr + 0x20, root) || !root) return;
    static double baseT = -1;
    float k8 = 0, k6 = 0;
    if (baseT != t0) {  // first frame of this fade: the game's own values
        baseT = t0; g_plOutK8 = Rd(root + 0x3A8, k8) && std::isfinite(k8) ? k8 : 0.f; g_plOutK6 = Rd(root + 0x248, k6) && std::isfinite(k6) ? k6 : 0.f;
        Log("SealCover: player fade-out from k8 %.3f k6 %.3f over %d ms t=%.3f", g_plOutK8, g_plOutK6, g_plOutMs.load(), now);
    }
    if (Rd(root + 0x3A8, k8) && std::isfinite(k8) && k8 > g_plOutK8 * f) { const float v = (float)(g_plOutK8 * f); WrBytes(root + 0x3A8, &v, 4); }
    if (Rd(root + 0x248, k6) && std::isfinite(k6) && k6 > g_plOutK6 * f) { const float v = (float)(g_plOutK6 * f); WrBytes(root + 0x248, &v, 4); }
}
void CoverStartSmoke(uint64_t player, double now);  // SealExitReplay section, game thread
// pc #57618 (human #57615): per-core exit smoke. Only cores listed in [Spirit] SealExitFxCore (hex list, default 5129B = Ibaraki LEFT) get it;
// every other core (DOWN A2ACB) keeps the plain ghost exit. For a listed core: SealGhostFadeMs > 0 ramps the seal root fade [[seal+20]+248]
// from its value at the last hit down to 0 over that time (the same fade the seal dissolves in with at its spawn, run backwards) instead of
// the instant 0, and SealExitFx=1 also spawns the SealExitFxId effects (on SealExitFxOwner) at the ghost exit.
uint32_t g_sxcCore[8] = {0x5129B, 0xA2ACB};  // human #58208: DOWN (traveling) A2ACB gets the same exit
int g_sxcN = 2, g_ghostFadeMs = 250;
std::atomic<int> g_formMaxSec{25};  // [Spirit] FormMaxSec (human #58729), 0 = off
bool g_sxcAll = true;  // human #58710: SealExitFxCore=all (default) gives every soul core the exit smoke, no id list to keep up
std::atomic<uint64_t> g_ghostFadeSeal{0};
float g_ghostFade0 = 1.f;
bool SealExitCore(uint32_t sid) {
    if (g_sxcAll) return sid != 0;
    for (int i = 0; i < g_sxcN; ++i) if (g_sxcCore[i] == sid) return true;
    return false;
}
// #82327: every actor of the exiting press retains its own fade and tail lifetime.
struct PressGhost { uint64_t actor=0, root=0; uint32_t key=0; double at=0, hideAt=0; float fade=1, tail=2, base=1, ramp=0; int fadeMs=0; };
// #108161: a helper exit keeps the hidden seal at its form speed (no x2 tail): the seal's x2 tail ended its life ~1.2 s early and the
// helper's last bursts (natural +5.4..6.2 s) never came (live 01:27: 3/3/3/2 bursts, despawn 3.7 s after exit vs 4-5 natural).
std::atomic<bool> g_ghostKeepSpeed{false};
SRWLOCK g_pressGhostLock = SRWLOCK_INIT;
std::vector<PressGhost> g_pressGhosts;
bool PressGhostGet(uint64_t actor, PressGhost& out) {
    bool found = false;
    AcquireSRWLockShared(&g_pressGhostLock);
    for (const auto& g : g_pressGhosts) if (g.actor == actor) { out = g; found = true; break; }
    ReleaseSRWLockShared(&g_pressGhostLock);
    if (!found || Now() - out.at > 20) return false;
    uint32_t key=0; uint64_t root=0;
    return Rd(actor,key) && key==out.key && Rd(actor+0x20,root) && root==out.root;
}
void PressGhostForget(uint64_t actor) {
    AcquireSRWLockExclusive(&g_pressGhostLock);
    g_pressGhosts.erase(std::remove_if(g_pressGhosts.begin(),g_pressGhosts.end(),
        [actor](const PressGhost& g){return g.actor==actor;}),g_pressGhosts.end());
    ReleaseSRWLockExclusive(&g_pressGhostLock);
}
void PressGhostBegin(const std::vector<uint64_t>& actors, bool smoke);
void PressGhostTick();
// TASK #138995 (crashes 11-26 4:01/4:17 pm, the second at Nioh3.exe+12B678 like #136075): #136075 only guarded PressGhostBegin. The ghost tick
// still wrote fade 0 into a seal whose actor-table walk came back unreadable (-1) - the table is mid-change exactly while a seal despawns - and
// the force-end / exit-smoke paths wrote with no check at all. One rule for every caller: a seal is written only while it is provably in the
// actor table (FormHideSealPresent == 1). GhostHideSealLive is for callers that already hold that proof or get chr from the game's own update.
void GhostHideSealLive(uint64_t seal);
void GhostHideSeal(uint64_t seal) {
    if (!seal || FormHideSealPresent(ActorTableGlobal(), seal) != 1) return;
    GhostHideSealLive(seal);
}
void GhostHideSealLive(uint64_t seal) {
    uint64_t sr = 0; float k6 = 1;
    if (!seal || !Rd(seal + 0x20, sr) || !sr || !Rd(sr + 0x248, k6) || k6 == 0.f) return;
    PressGhost ghost;
    if (PressGhostGet(seal, ghost)) {
        if (Now() < ghost.hideAt) return;
        const double f = ghost.fadeMs > 0 ? 1.0 - (Now()-ghost.at)*1000.0/ghost.fadeMs : 0;
        const float v = f > 0 ? (float)(ghost.fade*f) : 0.f;
        if (v < k6) WrBytes(sr+0x248,&v,4);
        return;
    }
    if (Now() < g_ghostHideAt.load(std::memory_order_relaxed)) return;  // human #58146: the yokai stays a moment inside the exit smoke
    float v = 0.f;
    if (g_ghostFadeMs > 0 && g_ghostFadeSeal.load(std::memory_order_relaxed) == seal) {
        const double f = 1.0 - (Now() - g_ghostT.load()) * 1000.0 / g_ghostFadeMs;
        if (f > 0) v = (float)(g_ghostFade0 * f);
        else g_ghostFadeSeal.store(0);
        if (v >= k6) return;  // never push it back up
    }
    WrBytes(sr + 0x248, &v, 4);
}
void Fh4KeepSeal() {
    if (!g_fhSealKeep.load() || !g_fh4.owner || !g_fh4.seal) return;
    if (FormHideSealPresent(g_fhEnd.actorGlobal, g_fh4.seal) != 1) return;
    uint64_t sr = 0; float k6 = 0;
    const float body = SealBodyAlpha();  // human #140631: held at SealBodyOpacity, not 1.0
    if (!Rd(g_fh4.seal + 0x20, sr) || !sr || sr == g_fh4.root || !Rd(sr + 0x248, k6) || !std::isfinite(k6) || std::fabs(k6 - body) < 1e-4f) return;
    if (WrBytes(sr + 0x248, &body, 4)) {
        static uint64_t logged = 0;
        if (logged != g_fh4.seal) { logged = g_fh4.seal; Log("FormSealKeep: seal %llX root %llX fade %.3f -> %.2f (SealBodyOpacity, held until the form ends) t=%.3f",
            (unsigned long long)g_fh4.seal, (unsigned long long)sr, k6, body, Now()); }
    }
}
// human #140631: with FormSealKeep=0 the game's own fade runs, but never above SealBodyOpacity
void Fh4CapSeal() {
    const float body = SealBodyAlpha();
    if (body >= 1.f || !g_fh4.owner || !g_fh4.seal || FormHideSealPresent(g_fhEnd.actorGlobal, g_fh4.seal) != 1) return;
    uint64_t sr = 0; float k6 = 0;
    if (!Rd(g_fh4.seal + 0x20, sr) || !sr || sr == g_fh4.root || !Rd(sr + 0x248, k6) || !std::isfinite(k6) || k6 <= body) return;
    WrBytes(sr + 0x248, &body, 4);
}
bool Fh4Apply(uint64_t chr) {
    if (!chr || chr != g_fh4.owner || chr != FkPlayer()) return false;
    uint64_t root = 0;
    if (!Rd(chr + 0x20, root) || !Fh4ClampRoot(chr, root, false)) return false;
    const int m = g_fh4Mask.load();
    const uint32_t ho = g_fh4HideOff.load(), bo = g_fh4BlendOff.load();
    return (!(m & 1) || Fh4Set(chr + ho, (uint8_t)1)) && (!(m & 2) || Fh4Set(chr + bo, 1.f));
}
void FormSizeApply(uint64_t seal, uint64_t player);  // TASK #143133, defined with its settings below
void FormSizeRestoreIfShrunk(uint64_t chr);
void FormSizeForget(uint64_t chr);  // regression #143392: the actor is gone, drop its entry unwritten
void HkFh4Parts(uint64_t chr) {
    g_fh4Perf.parts.fetch_add(1);
    if (!g_fh4.owner || chr != g_fh4.owner) { ((void(*)(uint64_t))g_fh4PartsOrig)(chr); return; }  // pc #56435: no lock for other actors
    {
    Fh4Timer tm;
    AcquireSRWLockExclusive(&g_fh4Lock);
    if (g_fh4.owner && chr == g_fh4.owner && !Fh4Apply(chr)) g_fh4Fault.store(true);
    ReleaseSRWLockExclusive(&g_fh4Lock);
    }
    // Before EFC30: b=1 makes ordinary alpha=0; k8=0 makes both special branches zero.
    ((void(*)(uint64_t))g_fh4PartsOrig)(chr);
    Fh4Timer tm;
    AcquireSRWLockExclusive(&g_fh4Lock);
    if (g_fh4.owner && chr == g_fh4.owner && !Fh4Apply(chr)) g_fh4Fault.store(true);
    ReleaseSRWLockExclusive(&g_fh4Lock);
}
// human #58146: the fresh seal (spawned after the LEFT press) stays invisible until g_sealShowAt, then fades in over 150 ms
void SealShowHold(uint64_t chr, double at) {
    const double now = Now(), ramp = (g_showFadeMs.load() > 0 ? g_showFadeMs.load() : 1) / 1000.0, press = g_coverT.load(std::memory_order_relaxed);
    if (now >= at + ramp) { g_sealShowAt.store(0); return; }
    if (!chr || chr == FkPlayer()) return;
    if (!(chr == g_fkSealChr.load() && g_fkSealT >= press - .05) && !(chr == g_fs0CapChr.load() && g_fs0CapT >= press - .05)) return;
    uint64_t sr = 0; float k6 = 0;
    if (!Rd(chr + 0x20, sr) || !sr || !Rd(sr + 0x248, k6) || !std::isfinite(k6)) return;
    const float v = now < at ? 0.f : (float)((now - at) / ramp) * SealBodyAlpha();  // human #140631: fades in to SealBodyOpacity
    if (k6 > v) WrBytes(sr + 0x248, &v, 4);
}
void HkFh4Multiplier(uint64_t chr, uint64_t root) {
    ((void(*)(uint64_t, uint64_t))g_fh4MultiplierOrig)(chr, root);
    g_fh4Perf.mult.fetch_add(1);
    PlayerFadeIn(chr);  // human #58173
    PlayerFadeOut(chr);  // human #58205
    if (const uint64_t fo = g_fh4.owner, fs = g_fh4.seal; fo && fs && chr == fs && chr != fo) FormSizeApply(chr, fo);  // TASK #143133 shrink big forms
    else FormSizeRestoreIfShrunk(chr);  // regression #143249: a form that ended (or a reused seal address) gets its own size back
    if (const double sa = g_sealShowAt.load(std::memory_order_relaxed); sa > 0) {
        SealShowHold(chr, sa);
        if (Now() < sa + g_showFadeMs.load() / 1000.0 && chr && chr == g_fh4.seal && chr != g_fh4.owner) return;  // no FormSealKeep (fade 1) while held / fading in
    }
    PressGhost pg;
    if (PressGhostGet(chr, pg)) { GhostHideSealLive(chr); return; }  // chr comes from the game's own update: live
    if (const uint64_t gs = g_ghostSeal.load(std::memory_order_relaxed); gs && chr == gs) { GhostHideSealLive(chr); return; }
    if (!g_fh4.owner || (chr != g_fh4.owner && chr != g_fh4.seal)) return;  // the seal call feeds FormSealKeep
    Fh4Timer tm;
    AcquireSRWLockExclusive(&g_fh4Lock);
    if (g_fh4.owner && g_fh4.seal && chr == g_fh4.seal) { if (g_fhSealKeep.load()) Fh4KeepSeal(); else Fh4CapSeal(); }
    if (g_fh4.owner && chr == g_fh4.owner && !Fh4ClampRoot(chr, root, true)) g_fh4Fault.store(true);
    ReleaseSRWLockExclusive(&g_fh4Lock);
}
// #56049: B444 is a crossfade TO the fixed part-46 armour shell, not invisibility.
// EFC30 writes this derived alpha every update. Clamp its output at the actual
// writer, without editing model pointers, equipment state, or the fade controller.
bool Fh4ClampShell(uint64_t parts, uint64_t context) {
    uint64_t chr = 0, root = 0, active = 0, part = 0, render = 0, sealRoot = 0;
    uint32_t enabled = 0, handle = 0; uint8_t hide = 0; float blend = 0, alpha = 0;
    const uint32_t ho = g_fh4HideOff.load(), bo = g_fh4BlendOff.load();
    if (!Rd(parts, chr) || !chr || chr != g_fh4.owner || chr != FkPlayer() || parts != chr + ActorHiOff(0x9F0) ||
        !Rd(chr + 0x20, root) || root != g_fh4.root || !root || context != root ||
        !Rd(chr + ho, hide) || hide != 1 || !Rd(chr + bo, blend) || blend != 1.f) return false;
    sealRoot = g_fh4.sealRoot;
    if (sealRoot && sealRoot == root) return false; // #56154: unloaded seal root is not a fault
    if (!Rd(parts + 0x9F60, active) || !Rd(parts + 0x9F6C, enabled)) return false;
    if (!active || !enabled) active = parts + 0x20; // exact F5358/EFD74 selection
    if (!Rd(active + 0x9590, part)) return false;
    if (!part) return true; // no shell loaded
    if (!Rd(part + 0x20, render)) return false;
    if (!render) return true;
    if (render == root || render == sealRoot || !Rd(part, handle) || !Rd(render + 0xC, alpha) || !std::isfinite(alpha)) return false;
    // Four native type-5 models from F3CD6..F3D62; never clamp an arbitrary FormBody replacement.
    const uint32_t id = handle >> 4;
    if (id != 0x58C2A4 && id != 0x76D58 && id != 0x6CCDE0 && id != 0x295A89) return false;
    // Recheck identity immediately before the write; keep no attachment pointer across frames.
    uint64_t check = 0;
    if (!Rd(active + 0x9590, check) || check != part || !Rd(part + 0x20, check) || check != render) return false;
    const bool ok = !(g_fh4Mask.load() & 16) || Fh4Set(render + 0xC, 0.f);
    const double now = Now();
    if (now >= g_fh4.nextShellLog) {
        Log("FormHide=4 shell46 id=%X part=%llX render=%llX nativeAlpha=%.6f zero=%d t=%.3f",
            id, (unsigned long long)part, (unsigned long long)render, alpha, ok, now);
        g_fh4.nextShellLog = now + 1;
    }
    return ok;
}
void HkFh4Alpha(uint64_t parts, uint8_t flag, uint64_t context) {
    // Preserve native updates and all arguments, including calls on unrelated actors.
    ((void(*)(uint64_t, uint8_t, uint64_t))g_fh4AlphaOrig)(parts, flag, context);
    g_fh4Perf.alpha.fetch_add(1);
    if (!g_fh4.owner || parts != g_fh4.owner + ActorHiOff(0x9F0)) return;
    Fh4Timer tm;
    AcquireSRWLockExclusive(&g_fh4Lock);
    uint64_t chr = 0;
    if (g_fh4Ready.load() && g_fhMode.load() == 4 && !g_fh4Fault.load() &&
        g_fh4.owner && Rd(parts, chr) && chr == g_fh4.owner && !Fh4ClampShell(parts, context))
        g_fh4Fault.store(true);
    ReleaseSRWLockExclusive(&g_fh4Lock);
    // No retained alpha override: after release the next native EFC30 call
    // computes the ordinary value. The clamped field is an output, not fade state.
}
static bool Fh4CheckSetHide(uint32_t* hideOffOut) {
    const uint32_t r = Grva(kSetHideModelFn);
    if (!r) return false;
    uint8_t b[29] = {};
    if (!Copy(b, g_base + r, sizeof(b))) return false;
    static const uint8_t p0[] = {0x48,0x89,0x5C,0x24,0x10,0x57,0x48,0x83,0xEC,0x20,0x80,0xB9};
    static const uint8_t p1[] = {0x00,0x40,0x8A,0xFA,0x48,0x8B,0xD9,0x88,0x91};
    uint32_t flagOff = 0, hideOff = 0;
    memcpy(&flagOff, b + 12, 4);
    memcpy(&hideOff, b + 25, 4);
    if (memcmp(b, p0, sizeof(p0)) != 0 || memcmp(b + 16, p1, sizeof(p1)) != 0) return false;
    if ((flagOff != 0x9D4u && flagOff != 0x9E5u) || (hideOff != 0xB440u && hideOff != 0xB450u)) return false;
    if (hideOffOut) *hideOffOut = hideOff;
    return true;
}
static bool Fh4CheckBlendGetter(uint64_t callSite, uint32_t blendOff) {
    uint8_t c[5] = {};
    if (!Copy(c, callSite, sizeof(c)) || c[0] != 0xE8) return false;
    int32_t rel = 0;
    memcpy(&rel, c + 1, 4);
    const uint64_t fn = callSite + 5 + rel;
    uint8_t f[38] = {};
    if (!Copy(f, fn, sizeof(f))) return false;
    static const uint8_t h0[] = {0x48,0x83,0xEC,0x28,0x4C,0x8B,0xC1,0x41,0x8B,0x00,0x83,0xE0,0xF0,0x3D,0x50,0x4D,0x2F,0x00,0x0F,0x84};
    static const uint8_t h1[] = {0xF3,0x41,0x0F,0x10,0x80};
    static const uint8_t h2[] = {0x48,0x83,0xC4,0x28,0xC3};
    uint32_t off = 0;
    memcpy(&off, f + 29, 4);
    return memcmp(f, h0, sizeof(h0)) == 0 && memcmp(f + 24, h1, sizeof(h1)) == 0 && off == blendOff && memcmp(f + 33, h2, sizeof(h2)) == 0;
}
// FormHide4Install helpers (split #164464)
static __forceinline bool Fh4LayoutGuards(uint32_t& hideOff, uint32_t& blendOff) {
    static const uint8_t g0[] = {0x48,0x8B,0x81,0x60,0x9F,0x00,0x00,0x48,0x85,0xC0,0x75,0x05,0x48,0x8D,0x41,0x20,0xC3,0x83,0xB9,0x6C,0x9F,0x00,0x00,0x00,0x75,0xF6,0xEB,0xF0};
    if (!FormHideCodeMatches(0xF5358, g0, sizeof(g0))) { Log("FormHide=4 layout guard +F5358 failed"); PSkip_Off("SoulCores", "FormHide=4 layout guard +F5358", "FormHide"); return true; }  // #163749
    if (!Fh4CheckSetHide(&hideOff)) { Log("FormHide=4 layout guard +A550E8 failed"); PSkip_Off("SoulCores", "FormHide=4 layout guard +A550E8", "FormHide"); return true; }  // #163749
    {
        uint8_t b[8] = {};
        static const uint8_t g6p[] = {0xF3,0x0F,0x11,0x8E};
        const uint32_t r = Grva(0x403E99);
        if (!r || !Copy(b, g_base + r, sizeof(b)) || memcmp(b, g6p, sizeof(g6p)) != 0) {
            Log("FormHide=4 layout guard +403E99 failed"); PSkip_Off("SoulCores", "FormHide=4 layout guard +403E99", "FormHide"); return true;
        }
        memcpy(&blendOff, b + 4, 4);
        if (blendOff != hideOff + 4u) {
            Log("FormHide=4 layout guard +403E99 offset mismatch (%X vs %X+4)", blendOff, hideOff);
            PSkip_Off("SoulCores", "FormHide=4 layout guard +403E99", "FormHide"); return true;
        }
    }
    {
        static const uint8_t g1v[] = {0x48,0x8B,0x53,0x20,0x48,0x85,0xD2,0x74,0x2A,0xF3,0x0F,0x10,0x83,0x44,0xB4,0x00,0x00,0x0F,0x2F,0xC6,0x73,0x04,0xF3,0x0F,0x5C,0xF0,0xF3,0x0F,0x11,0x72,0x0C};
        bool ok1 = blendOff == 0xB444u && FormHideCodeMatches(0x401985, g1v, sizeof(g1v));
        if (!ok1) {
            const uint32_t r = Grva(0x401985);
            uint8_t b[43] = {};
            static const uint8_t d0[] = {0x4C,0x8B,0x5B,0x20,0x4D,0x85,0xDB,0x74,0x36,0x48,0x8B,0xCB};
            static const uint8_t d1[] = {0x0F,0x2F,0xC6,0x73,0x0C,0x48,0x8B,0xCB};
            static const uint8_t d2[] = {0xF3,0x0F,0x5C,0xF0,0x48,0x8B,0xCB,0xF3,0x41,0x0F,0x11,0x73,0x0C};
            ok1 = r && Copy(b, g_base + r, sizeof(b)) &&
                  memcmp(b, d0, sizeof(d0)) == 0 && Fh4CheckBlendGetter(g_base + r + 12, blendOff) &&
                  memcmp(b + 17, d1, sizeof(d1)) == 0 && Fh4CheckBlendGetter(g_base + r + 25, blendOff) &&
                  memcmp(b + 30, d2, sizeof(d2)) == 0;
        }
        if (!ok1) { Log("FormHide=4 layout guard +401985 failed"); PSkip_Off("SoulCores", "FormHide=4 layout guard +401985", "FormHide"); return true; }  // #163749
    }
    static const uint8_t g2[] = {0xF3,0x0F,0x10,0xB7,0x48,0x02,0x00,0x00,0xF3,0x44,0x0F,0x10,0x87,0xA8,0x03,0x00,0x00};
    if (!FormHideCodeMatches(0xEFD5A, g2, sizeof(g2))) { Log("FormHide=4 layout guard +EFD5A failed"); PSkip_Off("SoulCores", "FormHide=4 layout guard +EFD5A", "FormHide"); return true; }  // #163749
    static const uint8_t g3[] = {0x49,0x8B,0x50,0x10,0x48,0x85,0xD2,0x74,0x3D,0x4C,0x8B,0x4A,0x20,0x4D,0x85,0xC9,0x74,0x34,0x49,0x8B,0x43,0x08,0x8B,0x08,0x41,0x89,0x49,0x0C};
    if (!FormHideCodeMatches(0xFDE6A2, g3, sizeof(g3))) { Log("FormHide=4 layout guard +FDE6A2 failed"); PSkip_Off("SoulCores", "FormHide=4 layout guard +FDE6A2", "FormHide"); return true; }  // #163749
    {
        static const uint8_t g5v[] = {0xF3,0x41,0x0F,0x10,0x8B,0x44,0xB4,0x00,0x00,0x48,0x8D,0x45,0x20,0xF3,0x0F,0x10};
        bool ok5 = blendOff == 0xB444u && FormHideCodeMatches(0xEFC99, g5v, sizeof(g5v));
        if (!ok5) {
            const uint32_t r = Grva(0xEFC99);
            uint8_t b[25] = {};
            static const uint8_t d0[] = {0xF3,0x0F,0x10,0x0D};
            static const uint8_t d1[] = {0x48,0x8D,0x45,0x20,0x48,0x89,0x45,0xB0,0xF3,0x0F,0x5C,0xC8};
            ok5 = r && Copy(b, g_base + r, sizeof(b)) && Fh4CheckBlendGetter(g_base + r, blendOff) &&
                  memcmp(b + 5, d0, sizeof(d0)) == 0 && memcmp(b + 13, d1, sizeof(d1)) == 0;
        }
        if (!ok5) { Log("FormHide=4 layout guard +EFC99 failed"); PSkip_Off("SoulCores", "FormHide=4 layout guard +EFC99", "FormHide"); return true; }  // #163749
    }
    static const uint8_t g7[] = {0x48,0x8B,0xC4,0x48,0x89,0x58,0x08,0x48,0x89,0x70,0x10,0x57,0x48,0x83,0xEC,0x50,0x80,0xB9,0x08,0x01,0x00,0x00,0x00,0x48,0x8B,0xF2,0x0F,0x29,0x70,0xE8};
    if (!FormHideCodeMatches(0x567568, g7, sizeof(g7))) { Log("FormHide=4 layout guard +567568 failed"); PSkip_Off("SoulCores", "FormHide=4 layout guard +567568", "FormHide"); return true; }  // #163749
    static const uint8_t g8[] = {0xF3,0x0F,0x11,0xB6,0xA8,0x03,0x00,0x00};
    if (!FormHideCodeMatches(0x56778C, g8, sizeof(g8))) { Log("FormHide=4 layout guard +56778C failed"); PSkip_Off("SoulCores", "FormHide=4 layout guard +56778C", "FormHide"); return true; }  // #163749
    {
        const uint32_t r = Grva(0x1621FA), tgt = Grva(0x567568);
        uint8_t b[16] = {};
        static const uint8_t p0[] = {0x48,0x8B,0xD6,0x48,0x8B};
        int32_t rel = 0;
        bool ok9 = r && tgt && Copy(b, g_base + r, sizeof(b)) &&
                   memcmp(b, p0, sizeof(p0)) == 0 && (b[5] == 0xCF || b[5] == 0xCB) && b[6] == 0xE8 &&
                   memcmp(b + 11, p0, sizeof(p0)) == 0;
        if (ok9) { memcpy(&rel, b + 7, 4); ok9 = g_base + r + 11 + rel == g_base + tgt; }
        if (!ok9) { Log("FormHide=4 layout guard +1621FA failed"); PSkip_Off("SoulCores", "FormHide=4 layout guard +1621FA", "FormHide"); return true; }  // #163749
    }
    return false;
}
static __forceinline bool Fh4ShellGuards() {
    {
        static const uint8_t shellWriter[] = {0x48,0x8B,0x83,0x60,0x9F,0x00,0x00,0x48,0x85,0xC0,0x74,0x09,0x83,0xBB,0x6C,0x9F,0x00,0x00,0x00,0x75,0x04,0x48,0x8D,0x43,0x20,0x48,0x8B,0x88,0x90,0x95,0x00,0x00,0x48,0x85,0xC9,0x74,0x76,0x4C,0x8B,0x41,0x20,0x4D,0x85,0xC0,0x74,0x6D,0x0F,0x28,0xC6,0xF3,0x0F,0x59,0x45,0x20,0xF3,0x41,0x0F,0x59,0xC0,0xF3,0x41,0x0F,0x11,0x40,0x0C,0x8B,0x01,0xC1,0xE8,0x04,0x3D,0xA4,0xC2,0x58,0x00};
        bool okW = FormHideCodeMatches(0xEFD74, shellWriter, sizeof(shellWriter));
        if (!okW) {
            const uint32_t r = Grva(0xEFD74);
            uint8_t b[70] = {}, cold[9] = {};
            static const uint8_t w0[] = {0x48,0x8B,0x83,0x60,0x9F,0x00,0x00,0x48,0x85,0xC0,0x0F,0x85};
            static const uint8_t wc[] = {0x83,0xBB,0x6C,0x9F,0x00,0x00,0x00,0x0F,0x85};
            static const uint8_t w1[] = {0x48,0x8D,0x43,0x20,0x48,0x8B,0x88,0x90,0x95,0x00,0x00,0x48,0x85,0xC9,0x74};
            static const uint8_t w2[] = {0x4C,0x8B,0x41,0x20,0x4D,0x85,0xC0,0x74};
            static const uint8_t w3[] = {0x0F,0x28,0xC6,0xF3,0x0F,0x59,0x45,0x20,0xF3,0x41,0x0F,0x59,0xC0,0xF3,0x41,0x0F,0x11,0x40,0x0C,0x8B,0x01,0xC1,0xE8,0x04,0x3D,0xA4,0xC2,0x58,0x00};
            if (r && Copy(b, g_base + r, sizeof(b)) && memcmp(b, w0, sizeof(w0)) == 0 &&
                memcmp(b + 16, w1, sizeof(w1)) == 0 && memcmp(b + 32, w2, sizeof(w2)) == 0 && memcmp(b + 41, w3, sizeof(w3)) == 0) {
                int32_t jrel = 0;
                memcpy(&jrel, b + 12, 4);
                okW = Copy(cold, g_base + r + 16 + jrel, sizeof(cold)) && memcmp(cold, wc, sizeof(wc)) == 0;
            }
        }
        if (!okW) { Log("FormHide=4 shell guard +EFD74 failed"); PSkip_Off("SoulCores", "FormHide=4 shell guard +EFD74", "FormHide"); return true; }  // #163749
    }
    {
        const uint32_t r = Grva(0xF5CA2), tgt = Grva(0xEFC30);
        uint8_t b[22] = {};
        static const uint8_t c0v[] = {0x48,0x8B,0x7C,0x24,0x38,0x41,0x8A,0xD4,0x4C,0x8B,0xC7,0x48,0x8B,0xCB,0xE8};
        static const uint8_t c0d[] = {0x48,0x8B,0x5C,0x24,0x38,0x41,0x8A,0xD4,0x4C,0x8B,0xC3,0x48,0x8B,0xCF,0xE8};
        static const uint8_t c1v[] = {0x48,0x8B,0x0B};
        static const uint8_t c1d[] = {0x48,0x8B,0x0F};
        int32_t rel = 0;
        bool okC = r && tgt && Copy(b, g_base + r, sizeof(b)) &&
                   ((memcmp(b, c0v, sizeof(c0v)) == 0 && memcmp(b + 19, c1v, sizeof(c1v)) == 0) ||
                    (memcmp(b, c0d, sizeof(c0d)) == 0 && memcmp(b + 19, c1d, sizeof(c1d)) == 0));
        if (okC) { memcpy(&rel, b + 15, 4); okC = g_base + r + 19 + rel == g_base + tgt; }
        if (!okC) { Log("FormHide=4 shell guard +F5CA2 failed"); PSkip_Off("SoulCores", "FormHide=4 shell guard +F5CA2", "FormHide"); return true; }  // #163749
    }
    {
        const uint32_t r = Grva(0xEFC41);
        uint8_t b[25] = {};
        static const uint8_t s1[] = {0x49,0x8B,0xF8,0x0F,0x29,0x70,0xD8,0x40,0x8A,0xF2,0x0F,0x29,0x78,0xC8,0x48,0x8B,0xD9,0x44,0x0F,0x29,0x40,0xB8};
        const bool okO = r && Copy(b, g_base + r, sizeof(b)) && b[0] == 0x4C && b[1] == 0x8B && (b[2] == 0x19 || b[2] == 0x11) && memcmp(b + 3, s1, sizeof(s1)) == 0;
        if (!okO) { Log("FormHide=4 shell guard +EFC41 failed"); PSkip_Off("SoulCores", "FormHide=4 shell guard +EFC41", "FormHide"); return true; }  // #163749
    }
    return false;
}
static __forceinline bool Fh4CallGuards(const uint32_t (&calls)[8]) {
    for (uint32_t rva : calls) {
        // TASK #194914: the expected callee through Grva too (was the fixed v2.02 rva; the originals below are GameAt(Grva(callee))), both found
        const uint32_t target = rva == 0xF5CB0 ? Grva(0xEFC30) : rva == 0x162200 ? Grva(0x567568) : Grva(0x40169C);
        uint8_t b[5] = {}; int32_t rel = 0;
        if (!Grva(rva) || !target) { Log("FormHide=4 call guard +%X: game address not found on this build", rva); PSkip_Off("SoulCores", "FormHide=4 call guard (game address not found)", "FormHide"); return true; }
        if (!Copy(b, GameAt(Grva(rva)), 5)) { PSkip_Off("SoulCores", "FormHide=4 call guard (unreadable)", "FormHide"); return true; }  // #163749
        memcpy(&rel, b + 1, 4);
        if (b[0] != 0xE8 || GameAt(Grva(rva)) + 5 + rel != g_base + target) {
            Log("FormHide=4 call guard +%X failed", rva);
            char f[64]; snprintf(f, sizeof f, "FormHide=4 call guard +%X", rva); PSkip_Off("SoulCores", f, "FormHide");  // #163749
            return true;
        }
    }
    return false;
}
void FormHide4Install() {
    if (g_fhMode.load() != 4 || g_fh4Ready.load()) return;
    static bool attempted = false;
    if (attempted) return;
    attempted = true;
    // Check the actual offset-bearing instructions on both v2.02 (+B440/+B444) and DLC2 (+B450/+B454), never fake a known executable.
    uint32_t hideOff = 0, blendOff = 0;
    if (Fh4LayoutGuards(hideOff, blendOff)) return;
    if (Fh4ShellGuards()) return;
    static const uint32_t calls[] = {0x403495,0x403EC6,0x1A219A6,0x1C3687E,0x2052EA7,0x2055969,0x162200,0xF5CB0};
    if (Fh4CallGuards(calls)) return;
    g_fh4HideOff.store(hideOff);
    g_fh4BlendOff.store(blendOff);
    // Set originals before installing any live retarget; partial installation never arms writes. Each is the callee the guard above just
    // verified at every call site (GameAt(Grva(callee)), nonzero), so it is the same address InstallCallRetargetAt reports as the original.
    g_fh4PartsOrig = (void*)(GameAt(Grva(0x40169C)));
    g_fh4MultiplierOrig = (void*)(GameAt(Grva(0x567568)));
    g_fh4AlphaOrig = (void*)(GameAt(Grva(0xEFC30)));
    unsigned n = 0;
    for (uint32_t rva : calls) {
        const bool mult = rva == 0x162200, alpha = rva == 0xF5CB0;
        const char* why = nullptr; void* original = nullptr;
        if (!InstallCallRetargetAt((uint8_t*)(g_base + Grva(rva)),  // Fh4CallGuards: every Grva(rva) nonzero and byte-checked
                alpha ? "call:FormHide4ShellAlpha" : mult ? "call:FormHide4Multiplier" : "call:FormHide4Parts",
                alpha ? (void*)&HkFh4Alpha : mult ? (void*)&HkFh4Multiplier : (void*)&HkFh4Parts, &original, &why)) {
            Log("FormHide=4 hook +%X failed (%s)", rva, why ? why : "unknown"); break;
        }
        ++n;
    }
    g_fh4Ready.store(n == 8);
    Log("FormHide=4 hooks=%u/8 ready=%d (+%X=1 +%X=1 root+3A8=0 shell46+C=0)", n, g_fh4Ready.load(), hideOff, blendOff);
}
// pc #56436 [Spirit] FastThrow=<x> (0 = off): the seal throw is the player's actions 0x28FD (~1.0 s, native play rate 2.2) then 0x28FB;
// the yokai spawns from that motion's timeline ~1.2 s after the press. Poking the play-rate fields [chr+40]+324.. directly is undone every
// frame (ally live test: layer refresh recomputes them), so all 18 calls of ComputeMotionSpeed 134E68(ctrl, layer, flag) -> xmm0
// (notes/boss-speed-lever-22389.md, [ctrl+E0] = actor) are retargeted: while the player's current action is in FastThrowActs (default
// 28FD,28FB) the rate is multiplied by FastThrow, so the throw is over in a few frames and the timeline still spawns the yokai.
std::atomic<float> g_ftMul{0};
// pc #57162 (human #57147/#57150): [Spirit] SealTailSpeed=<x> (default 3, <=1 off). SealEndOnHit no longer despawns the seal at its last hit
// burst; the seal actor's motion rate (same 134E68 hooks) is multiplied by x from that point until its natural end/despawn, so the yokai
// plays its whole animation, only faster, and the form then ends on seal-despawn as before.
// pc #57226 (human #57218/#57219): [Spirit] SealSpeed=<x> (default 1.4, <=1 off) = the bound seal's motion rate x from bind/spawn until it
// despawns, SealTailSpeed default 4, and at the last hit the rate ramps linearly from SealSpeed to SealTailSpeed over SealTailRampMs (250)
// instead of a step jump, so the whole move is a bit faster and the end smooth.
std::atomic<float> g_tailMul{4.f};
std::atomic<float> g_sealMul{1.4f};
std::atomic<float> g_tailRampMs{250.f};
std::atomic<double> g_tailT0{0};
// human #143437: [Spirit] FormAfterHitSpeed (default 3, 1 = off). From the tick the form's last hit closes until it turns back, the form's
// animation plays at this speed (ramped over SealTailRampMs, never below Transform speed), so the wait from the last hitbox to the turn back
// is shorter. Same rule for every core: the hit count and the close come from the live burst count (SealEndOnHitTick), no per-core list.
std::atomic<float> g_afterHitMul{3.f};
std::atomic<uint64_t> g_afterHitSeal{0};
std::atomic<double> g_afterHitFormT{-1}, g_afterHitT0{0}, g_afterHitSess{-1};  // sess = the SealEndOnHitTick press session it sped
// regression #143747: the press session that was EVER sped after a last hit. The undo (a later burst) clears g_afterHitSess to re-arm,
// but the form already played partly sped, so its duration must still not be learned; only this flag guards duration learning.
std::atomic<double> g_afterHitSpedSess{-1};
std::atomic<uint64_t> g_tailSeal{0};
std::atomic<bool> g_ftHooked{false};  // human #58117: all 18 134E68 hooks in, so a menu SealSpeed / SealTailSpeed change applies live
// TASK #136502: yokai of the current Fast summon press. Every chr the seal spawn note sees next to the player (< 15 m, not foreign) within 5 s
// of a Fast summon press: the core's own yokai and its helpers. Each plays at x FastSummonSpeed until the next press, or until the address
// holds another chr (key changed), or 30 s. Nothing else is touched: the game spawns, plays and ends it.
std::atomic<int> g_fastSmoke{0}, g_fastFxLog{0};  std::atomic<int> g_fastTrace{0}, g_fastTraceQuietMs{0};  // TASK #137616 [Spirit] FastSummonTrace (FastSummonTraceTick)  // TASK #137013 [Spirit] FastSummonSmoke (0 = no smoke), fx log cap per press
std::atomic<int> g_fastSpeed{SC_FAST_SPEED_DEFAULT};  // [Spirit] FastSummonSpeed x10, 0 = same as Transform speed
std::atomic<float> g_sealIniMul{1.4f};                // [Spirit] SealSpeed from the ini (g_sealMul is 0 when FormHide != 4)
constexpr int kFastMax = 4;
std::atomic<uint64_t> g_fastChr[kFastMax];
std::atomic<uint32_t> g_fastKey[kFastMax];
std::atomic<double> g_fastAt[kFastMax];
std::atomic<int> g_fastN{0};
// TASK #137323 (human #137208): [Spirit] FastSummonStartSpeed / FastSummonEndSpeed (<= 1 = off). FastSummonPhaseTick (game thread) sets the
// press phase; FastActorMul applies start / attack / end rate (soul_core_api.h sc_fast_phase_mul).
extern std::atomic<int> g_fastEarlyF;  // human #143939 [Spirit] FastSummonSpawnEarlyF (FastSpawnEarlyTick)
std::atomic<int> g_fastSpawnSide{0};  // human #143826 [Spirit] FastSummonSpawnSideCm: + right / - left of the spawn, seen from the player
std::atomic<int> g_fastSpawnCm{0};  // human #143782 [Spirit] FastSummonSpawnCm: push a Fast summon yokai this many cm farther out (0 = game spot)
std::atomic<float> g_fastPlayerMul{2.f};  // human #143572 [Spirit] FastSummonPlayerSpeed: the player's own Fast summon actions before the toss (1 = off)
// human #143756 ('fast summon I just wanna see the thing in bros arm with gold glow and soul core spawns in smooth'): live 23:52 the
// Fast summon gesture 28FD (core in the arm, arm effect 62548 at +53 ms) and toss 28FB played at FastThrow x8 (the Transform throw
// speed): 118 ms + 77 ms, so the arm/glow moment was gone. During a Fast summon press the throw ids play at FastSummonPlayerSpeed
// (1 = the game's own speed) instead; Transform keeps FastThrow. Multiplier for a player action, 1 = untouched.
std::atomic<uint32_t> g_poseActId{0xFFFFFFFF};  // TASK #142704: the Fast summon pose toss action (learned)
float ThrowMul(uint32_t id, float m) {
    bool ft = false;
    for (int i = 0, n = g_ftN.load(); i < n && !ft; ++i) ft = g_ftActs[i].load() == id;
    if (!ft) return 1.f;
    // human #143939: the yokai-earlier row no longer speeds the gesture (FastSummonEarlySpeed, #143831, only made the whole gesture faster);
    // FastSpawnEarlyTick moves the spawn event inside the gesture instead.
    if (FastPress()) return g_fastPlayerMul.load(std::memory_order_relaxed);
    return m > 1.f ? m : 1.f;
}
// human #143939 ('fast summon yokai earlier isn't actually the difference between the fast summon player animation and yokai summoning in.
// Wanted adjust so yokai summon start earlier into fast summon animation player has'): FastSummonEarlySpeed (#143831) only sped the whole
// gesture, so the yokai still appeared at the same frame of the player's arm animation. The player's seal-use actions (28FD, 28FB, ...)
// carry their own timed event list in the action file row (row +0x40 + 6*e: u16 event, u16 frame, u16; the layout SealDataHits reads for
// the yokai), and an event 20000+ is a spawn. During a Fast summon press those spawn events' frames are moved FastSummonSpawnEarlyF frames
// earlier (never below 0), so the game spawns the yokai at an earlier point of the same animation; the player animation itself is not
// sped. The rows are put back when the press ends (or on the next press / a value change), only where they still hold the value written.
// Same rule for every core: rows come from the player's own action file, no per-core or per-action list.
std::atomic<int> g_fastEarlyF{0};  // [Spirit] FastSummonSpawnEarlyF, frames, 0 = the game's spawn frame
std::atomic<double> g_gestT0{-1};  // start of the first seal-use action of the current Fast summon press
std::atomic<uint32_t> g_gestAct{0};
struct FastEarlyPatch { uint64_t addr; uint16_t orig, now; };
static FastEarlyPatch g_earlyPatch[48];
static int g_earlyN = 0, g_earlyLogs = 0;
static double g_earlyPress = -1;
static int g_earlyShift = 0;
static void FastSpawnEarlyRestore(const char* why) {
    int back = 0;
    for (int i = 0; i < g_earlyN; ++i) {
        uint16_t cur = 0;
        if (Rd(g_earlyPatch[i].addr, cur) && cur == g_earlyPatch[i].now && WrBytes(g_earlyPatch[i].addr, &g_earlyPatch[i].orig, 2)) ++back;
    }
    if (g_earlyN) Log("FastSummon early: %d/%d spawn event frames put back (%s) t=%.3f", back, g_earlyN, why, Now());
    g_earlyN = 0;
}
void FastSpawnEarlyTick(uint64_t pchr) {
    if (!FastPress()) { if (g_earlyN) FastSpawnEarlyRestore("press over"); g_earlyPress = -1; return; }
    const double press = g_pickT.load(std::memory_order_relaxed), now = Now();
    const uint32_t id = PlayerActId(pchr);
    if (id != 0xFFFFFFFF && UseFamilyAct(id) && g_gestT0.load(std::memory_order_relaxed) < press) { g_gestT0.store(now); g_gestAct.store(id); }
    const int sh = g_fastEarlyF.load(std::memory_order_relaxed);
    if (g_earlyPress == press && g_earlyShift == sh) return;
    if (g_earlyN) FastSpawnEarlyRestore(g_earlyPress == press ? "value changed" : "new press");
    g_earlyPress = press; g_earlyShift = sh;
    uint64_t ai = 0, ctrl = 0, P = 0, X = 0, RP = 0; uint16_t n = 0;
    if (!Rd(pchr + 0x3B0, ai) || !ai || !Rd(ai + 8, ctrl) || !ctrl || !Rd(ctrl + 0xE8, P) || !P || !Rd(P + 0x30, X) || !X || !Rd(X + 0x90, RP) || !RP ||
        !Rd(X + 0x98, n) || !n || n > 4096) {
        Log("FastSummon early: player action file unreadable (X %llX n %u) t=%.3f", (unsigned long long)X, n, now); return;
    }
    const bool logRows = g_earlyLogs < 6; if (logRows) ++g_earlyLogs;
    int rowsSeen = 0, spawns = 0;
    for (int k = 0; k < n; ++k) {
        uint64_t row = 0; uint16_t aid = 0;
        if (!Rd(RP + 8u * (uint64_t)k, row) || !row || !Rd(row + 0xC, aid) || !UseFamilyAct(aid)) continue;
        ++rowsSeen;
        char ev[220]; int o = 0; ev[0] = 0;
        for (int e = 0; e < 16; ++e) {
            uint16_t evId = 0, fr = 0, x2 = 0;
            const uint64_t ea = row + 0x40 + 6u * (uint64_t)e;
            if (!Rd(ea, evId) || !Rd(ea + 2, fr) || !Rd(ea + 4, x2) || !evId || evId == 0xFFFF) continue;
            if (o < 200) o += snprintf(ev + o, sizeof ev - o, " %u@f%u/%u", evId, fr, x2);
            if (evId < 20000 || sh <= 0 || g_earlyN >= 48) continue;
            const uint16_t nf = (uint16_t)(fr > sh ? fr - sh : 0);
            if (nf == fr) continue;
            if (WrBytes(ea + 2, &nf, 2)) { g_earlyPatch[g_earlyN++] = {ea + 2, fr, nf}; ++spawns;
                Log("FastSummon early: action 0x%X spawn event %u f%u -> f%u (FastSummonSpawnEarlyF %d) t=%.3f", aid, evId, fr, nf, sh, now); }
        }
        if (logRows) Log("FastSummon early: player action 0x%X events%s t=%.3f", aid, o ? ev : " none", now);
    }
    if (logRows || spawns) Log("FastSummon early: press +%.0f ms, %d seal-use rows of %u, %d spawn frames moved %d earlier t=%.3f", (now - press) * 1000.0,
        rowsSeen, n, spawns, sh, now);
}
std::atomic<int> g_fastPoseMs{200};  // TASK #142414 [Spirit] FastSummonPoseMs (0 = off; default 200, human #142804)
// TASK #143133 (human #143083/#143099/#143119/#143086): soul core form size. A form whose body is more than FormSizeTriggerX times the
// player's width or height is drawn FormShrinkPct smaller (FormShrink on/off); FormScaleAttacks scales its attacks the same; FormAttackOpacity
// draws its attack effects at that opacity. Menu rows 26-29 (SoulTune), read per tick.
std::atomic<int> g_formShrink{1}, g_formShrinkPct{30}, g_formScaleAtk{1}, g_formAtkPct{60};
std::atomic<float> g_formSizeTrigger{2.5f};
// human #143481/#143486: a huge form (more than FormHugeTriggerX, default 6, times the player's width or height, read from the game: Otoroshi
// 9.2x) shrinks FormHugeShrinkPct (default 15) more on top of FormShrinkPct. Same rule for every core. Menu row "Extra shrink, huge forms".
std::atomic<float> g_formHugeTrigger{6.f};
std::atomic<int> g_formHugePct{15};
std::atomic<int> g_formSizeWatch{0};  // human #144446: [Debug] FormSizeWatch=1 logs the writers of the shrunk form Obj+0x158 for 1.5 s
// TASK #143133 (human #143083/#143099/#143119): shrink a big soul core form. Live 11-27 (D:/nioh3-re/formsize-143133/probe): the form's
// drawn size is the character's own scale float3 at chr+0x160 (Ibaraki-type form 0.85 natively; writing 0.425 there drew it at half size,
// screenshots base.png / w160.png). The model scene-node scale (Obj+0x40, vfunc +0x80) and the joint pose do NOT change the drawn body
// (live modes 1 / 2 in the same run). Size is measured from the model bounds (Obj vfunc +0xE8, 0x72730) on the player and the form the same
// way, divided by each one's scale, so no per-core list. The scale is written on the form's own update (game thread) and put back when the
// actor is no longer the form (regression #143249: never left shrunk, never compounded).
// human #144446 (crash core 72E4F/C286, live-proven 11-28 06:42 with the Dr2 flags watch): the game keeps a reference scale at chr+0x1BC and
// every update (+483DE8) scales one named bone (id 0xC, looked up by +89478) by chr+0x1BC / chr+0x160.x when that ratio is not 1. Natively the
// two match, so the path never runs. Shrinking only chr+0x160 made the ratio 1.82; on a skeleton without bone 0xC the lookup returns -1 and
// +10E2690 (signed bound check) scaled 'bone -1' = the skeleton's +0x90 flags (4 -> 7), so +CC490 picked buffer slot 3 = skel+0x40 = the model
// Obj and wrote bone 7 over Obj+0x150 (the resource pointer +203BF0 reads -> crash). The shrink now scales chr+0x1BC by the same factor, so the
// actor's two scale fields keep their native ratio, as when the game itself sizes an actor.
struct FormSizeEnt { uint64_t seal = 0; double formT = -1; float orig[3] = {}, applied = 1.f, ref = 0.f, size = 1.f; bool big = false, huge = false, hasRef = false; };
static FormSizeEnt g_formSizeEnt[8];
static std::atomic<int> g_formSizeShrunk{0};  // entries with applied < 1 (fast exit for every other actor)
static SRWLOCK g_formSizeLock = SRWLOCK_INIT;
static uint64_t FormSizeObj(uint64_t chr) {
    uint64_t m = 0, n = 0, o = 0, vt = 0, f = 0;
    if (!Rd(chr + 0x20, m) || !m || !Rd(m + 0x1B0, n) || !n || !Rd(n + 0x28, o) || !o || !Rd(o, vt) || !vt) return 0;
    if (!Rd(vt + 0xE8, f) || f != GameAt(Grva(0x72730))) return 0;  // vtable family guard: the bounds getter must be the mapped one
    return o;
}
typedef bool (*FormObjBounds)(uint64_t, uint64_t, float*, float*);
static bool FormSizeBounds(uint64_t obj, float* mn, float* mx) {  // game thread only (called from the form's own update)
    __try { return ((FormObjBounds)(*(const uint64_t*)(*(const uint64_t*)obj + 0xE8)))(obj, 0, mn, mx); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static bool FormSizeScale(uint64_t chr, float* sc) {
    return Copy(sc, chr + 0x160, 12) && std::isfinite(sc[0]) && std::isfinite(sc[1]) && std::isfinite(sc[2]) && sc[0] > 0.01f && sc[1] > 0.01f && sc[2] > 0.01f && sc[1] < 100.f;
}
// Bounds width (larger of x / z) and height. The bounds already carry the drawn scale (live: Obj scale follows chr+0x160), so no extra factor.
static bool FormSizeMeasure(uint64_t chr, float& w, float& h) {
    const uint64_t obj = FormSizeObj(chr);
    alignas(16) float mn[4] = {}, mx[4] = {};
    if (!obj || !FormSizeBounds(obj, mn, mx)) return false;
    w = (std::max)(mx[0] - mn[0], mx[2] - mn[2]); h = mx[1] - mn[1];
    return std::isfinite(w) && std::isfinite(h) && w > 1.f && h > 1.f;
}
// human #144446 (crash 11-28 03:51:52, core 72E4F/C286, BR e2c392c8): 26 ms after FormSize wrote 0.442 at chr+0x160, a worker crashed at
// Nioh3+0x203C26 reading [obj+0x158] = 0x3EE24DD3 (== 0.442f, high dword 0): the model Obj's resource handle held our shrunk scale z.
// Candidate writer (offline RE): ObjectTransformSyncFromParent 0x4074F8 copies parent chr+0x160 float4 * child+0x2A0 to child+0x150 (16 B)
// at +0x407666. FormSizeWatch arms Dr3 (write, 8 B) on [obj+0x158] of the shrunk form's model Obj for 1.5 s and logs each distinct writer
// (rip + 6 frames) and the value written, plus the actor class, so the next run proves which game code makes the Obj take the scale.
struct FswHit { uint64_t fr[7]; uint64_t val, rbx, rcx, rdi; LONG cnt;
    // run 05:47 RE (+CC490 world-bone update): bone base r13, skel [rbp+0x40], its slots/flags, header counts, owner X [rbp+0x20] and X's Obj
    uint64_t r13, skel, sk[6], hdr, x, xobj; uint32_t skfl, hw[5]; };
static FswHit g_fswHits[16];
static volatile LONG g_fswN = 0, g_fswBusy = 0;
static volatile uint64_t g_fswSeal = 0;
static volatile uint64_t g_fswAddr = 0;
// run 06:36 (A shrink on vs B FormShrink=0): the bad write came from skel+0x90 slot index 3 (flags 6 -> 7, slot 3 = skel+0x40 = the Obj).
// Dr2 watches skel+0x90 (4 B) for the same 3 s and logs every writer but the native rotation store at +CC876, with the value it wrote.
struct FswFl { uint64_t fr[7]; uint32_t before, after; LONG cnt; };
static FswFl g_fswFl[16];
static volatile LONG g_fswFlN = 0;
static volatile uint64_t g_fswFlAddr = 0;
static volatile uint32_t g_fswFlLast = 0;
static volatile uint64_t g_fswArmedSeal = 0;  // run 05:32 (0 writers, value already 0.374f): the watch is armed BEFORE the first shrink write
static PVOID g_fswVeh = nullptr;
// FswVeh helpers (split #164678)
static __forceinline void FswFlHit(CONTEXT* const& c, const uint32_t& v, const uint32_t& was, const uint64_t& rip) {
    if (rip != GameAt(Grva(0xCC87D)) || ((v & 3) == 3)) {  // native rotation store skipped unless it produced slot 3
        const LONG n = g_fswFlN; bool seen = false;
        for (LONG i = 0; i < n && i < 16; ++i) if (g_fswFl[i].fr[0] == rip && g_fswFl[i].after == v) { InterlockedIncrement(&g_fswFl[i].cnt); seen = true; break; }
        if (!seen) { const LONG i = InterlockedIncrement(&g_fswFlN) - 1;
            if (i < 16) { FswFl& f = g_fswFl[i]; f.cnt = 1; f.before = was; f.after = v; CONTEXT k = *c;
                for (int fi = 0; fi < 7; ++fi) f.fr[fi] = 0;
                for (int fi = 0; fi < 7; ++fi) { f.fr[fi] = k.Rip; DWORD64 ib = 0; PRUNTIME_FUNCTION rf = RtlLookupFunctionEntry(k.Rip, &ib, nullptr);
                    if (!rf) { uint64_t r = 0; if (!Rd(k.Rsp, r)) break; k.Rip = r; k.Rsp += 8; }
                    else { PVOID hd = nullptr; DWORD64 ef = 0; RtlVirtualUnwind(UNW_FLAG_NHANDLER, ib, k.Rip, rf, &k, &hd, &ef, nullptr); }
                    if (!k.Rip) break; } } }
    }
}
static __forceinline void FswHitRec(CONTEXT* const& c, const LONG& i) {
    if (i < 16) {
        FswHit& h = g_fswHits[i];
        h.cnt = 1; h.rbx = c->Rbx; h.rcx = c->Rcx; h.rdi = c->Rdi; h.val = 0;
        Rd(g_fswAddr, h.val);
        h.r13 = c->R13; h.skel = h.hdr = h.x = h.xobj = 0; h.skfl = 0; memset(h.sk, 0, sizeof(h.sk)); memset(h.hw, 0, sizeof(h.hw));
        if (Rd(c->Rbp + 0x40, h.skel) && h.skel) {
            static const int so[6] = {0x08, 0x20, 0x28, 0x30, 0x38, 0x40};
            for (int q = 0; q < 6; ++q) Rd(h.skel + so[q], h.sk[q]);
            Rd(h.skel + 0x90, h.skfl);
            if (h.sk[0] && Rd(h.sk[0], h.hdr) && h.hdr) {
                uint16_t w[5] = {}; Copy(w, h.hdr, 10); for (int q = 0; q < 5; ++q) h.hw[q] = w[q];  // words +0/+2/+4/+6/+8
            }
        }
        if (Rd(c->Rbp + 0x20, h.x) && h.x) { uint64_t n = 0; if (Rd(h.x + 0x1B0, n) && n) Rd(n + 0x28, h.xobj); }
        CONTEXT k = *c;
        for (int fi = 0; fi < 7; ++fi) h.fr[fi] = 0;
        for (int fi = 0; fi < 7; ++fi) {
            h.fr[fi] = k.Rip;
            DWORD64 ib = 0;
            PRUNTIME_FUNCTION rf = RtlLookupFunctionEntry(k.Rip, &ib, nullptr);
            if (!rf) { uint64_t r = 0; if (!Rd(k.Rsp, r)) break; k.Rip = r; k.Rsp += 8; }
            else { PVOID hd = nullptr; DWORD64 ef = 0; RtlVirtualUnwind(UNW_FLAG_NHANDLER, ib, k.Rip, rf, &k, &hd, &ef, nullptr); }
            if (!k.Rip) break;
        }
    }
}
static LONG CALLBACK FswVeh(EXCEPTION_POINTERS* e) {
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP) return EXCEPTION_CONTINUE_SEARCH;
    CONTEXT* c = e->ContextRecord;
    if ((c->Dr6 & 4) && g_fswFlAddr) {  // Dr2: skel+0x90 flags write
        uint32_t v = 0; Rd(g_fswFlAddr, v);
        const uint32_t was = g_fswFlLast; g_fswFlLast = v;
        const uint64_t rip = c->Rip;
        FswFlHit(c, v, was, rip);
        if (!(c->Dr6 & 8)) { c->Dr6 = 0; return EXCEPTION_CONTINUE_EXECUTION; }  // Dr3 did not fire on the same instruction
    }
    if (!(c->Dr6 & 8)) return EXCEPTION_CONTINUE_SEARCH;
    if (!g_fswAddr) { c->ContextFlags |= CONTEXT_DEBUG_REGISTERS; c->Dr3 = 0; c->Dr7 &= ~((3ull << 6) | (0xFull << 28)); c->Dr6 = 0; return EXCEPTION_CONTINUE_EXECUTION; }
    const uint64_t rip = c->Rip;
    const LONG n = g_fswN;
    for (LONG i = 0; i < n && i < 16; ++i) if (g_fswHits[i].fr[0] == rip) { InterlockedIncrement(&g_fswHits[i].cnt); c->Dr6 = 0; return EXCEPTION_CONTINUE_EXECUTION; }
    const LONG i = InterlockedIncrement(&g_fswN) - 1;
    FswHitRec(c, i);
    c->Dr6 = 0;
    return EXCEPTION_CONTINUE_EXECUTION;
}
static int FswSetAll(bool on, uint64_t a, uint64_t fl = 0) {
    const codepatch::FreezeGuard freeze;  // a patch writer in another DLL may be suspending threads too
    if (!freeze) return -1;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return -1;
    THREADENTRY32 te{}; te.dwSize = sizeof(te);
    const DWORD pid = GetCurrentProcessId(), me = GetCurrentThreadId();
    int n = 0;
    for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
        if (te.th32OwnerProcessID != pid || te.th32ThreadID == me) continue;
        HANDLE h = OpenThread(THREAD_GET_CONTEXT | THREAD_SET_CONTEXT | THREAD_SUSPEND_RESUME, FALSE, te.th32ThreadID);
        if (!h) continue;
        if (SuspendThread(h) != (DWORD)-1) {
            CONTEXT c{}; c.ContextFlags = CONTEXT_DEBUG_REGISTERS;
            if (GetThreadContext(h, &c)) {
                c.Dr7 &= ~((3ull << 6) | (0xFull << 28) | (3ull << 4) | (0xFull << 24));
                if (on) { c.Dr3 = a; c.Dr7 |= (1ull << 6) | (1ull << 28) | (2ull << 30); }  // L3; RW3=write; LEN3=8 bytes
                else c.Dr3 = 0;
                if (on && fl) { c.Dr2 = fl; c.Dr7 |= (1ull << 4) | (1ull << 24) | (3ull << 26); }  // L2; RW2=write; LEN2=4 bytes
                else c.Dr2 = 0;
                if (SetThreadContext(h, &c)) ++n;
            }
            ResumeThread(h);
        }
        CloseHandle(h);
    }
    CloseHandle(snap);
    return n;
}
// FswThread helpers (split #162736)
static __forceinline void FswLogFlagWriters() {
    for (LONG i = 0; i < g_fswFlN && i < 16; ++i) {
        const FswFl& f = g_fswFl[i]; char fr[256]; int o = 0; fr[0] = 0;
        for (int k = 0; k < 7 && f.fr[k] && o < 200; ++k) { const uint64_t x = f.fr[k];
            if (x >= g_base && x < g_base + 0x8000000) o += sprintf_s(fr + o, sizeof(fr) - o, " +%llX", (unsigned long long)(x - g_base));
            else o += sprintf_s(fr + o, sizeof(fr) - o, " %llX", (unsigned long long)x); }
        Log("FormSizeWatch flags writer #%ld x%ld %08X -> %08X rip+stack:%s", i, f.cnt, f.before, f.after, fr);
    }
}
static __forceinline void FswLogWriters(const uint64_t a, const LONG hits) {
    for (LONG i = 0; i < hits && i < 16; ++i) {
        const FswHit& h = g_fswHits[i];
        char fr[256]; int o = 0; fr[0] = 0;
        for (int k = 0; k < 7 && h.fr[k] && o < 200; ++k) {
            const uint64_t x = h.fr[k];
            if (x >= g_base && x < g_base + 0x8000000) o += sprintf_s(fr + o, sizeof(fr) - o, " +%llX", (unsigned long long)(x - g_base));
            else o += sprintf_s(fr + o, sizeof(fr) - o, " %llX", (unsigned long long)x);
        }
        Log("FormSizeWatch writer #%ld x%ld wrote %llX rbx %llX rcx %llX rdi %llX rip+stack:%s", i, h.cnt, (unsigned long long)h.val,
            (unsigned long long)h.rbx, (unsigned long long)h.rcx, (unsigned long long)h.rdi, fr);
        Log("FormSizeWatch writer #%ld bones r13 %llX (watched-r13 %llX = bone %lld) skel %llX +08 %llX +20 %llX +28 %llX +30 %llX +38 %llX +40 %llX +90 %08X"
            " hdr %llX w0 %u w2 %u w4(bones) %u w6 %u w8 %u X %llX X.Obj %llX watched Obj %llX", i, (unsigned long long)h.r13,
            (unsigned long long)(a - 8 - h.r13), (long long)((int64_t)(a - 8 - h.r13) / 0x30), (unsigned long long)h.skel, (unsigned long long)h.sk[0],
            (unsigned long long)h.sk[1], (unsigned long long)h.sk[2], (unsigned long long)h.sk[3], (unsigned long long)h.sk[4], (unsigned long long)h.sk[5],
            h.skfl, (unsigned long long)h.hdr, h.hw[0], h.hw[1], h.hw[2], h.hw[3], h.hw[4], (unsigned long long)h.x, (unsigned long long)h.xobj,
            (unsigned long long)(a - 0x158));
    }
}
static DWORD WINAPI FswThread(LPVOID p) {
    const uint64_t a = (uint64_t)p + 8;  // [obj+0x158] (the crash qword)
    if (!g_fswVeh) g_fswVeh = AddVectoredExceptionHandler(1, &FswVeh);
    InterlockedExchange(&g_fswN, 0); InterlockedExchange(&g_fswFlN, 0);
    g_fswAddr = a;
    uint64_t skel = 0; Rd(a + 8, skel);  // [obj+0x160]
    uint32_t fl0 = 0; if (skel) Rd(skel + 0x90, fl0);
    g_fswFlLast = fl0; g_fswFlAddr = skel ? skel + 0x90 : 0;
    const int n = FswSetAll(true, a, g_fswFlAddr);
    g_fswArmedSeal = g_fswSeal;  // FormSizeApply writes the shrink only now
    Sleep(3000);
    FswSetAll(false, a);
    g_fswAddr = 0;
    const uint64_t flA = g_fswFlAddr; g_fswFlAddr = 0;
    uint32_t fl1 = 0; if (flA) Rd(flA, fl1);
    Log("FormSizeWatch: skel+0x90 %llX flags %08X -> %08X, %ld non-rotation writers", (unsigned long long)flA, fl0, fl1, (long)g_fswFlN);
    FswLogFlagWriters();
    const LONG hits = g_fswN;
    uint64_t now = 0; Rd(a, now);
    uint64_t sk160 = 0; Rd(a + 8, sk160);
    Log("FormSizeWatch: [obj+0x158] %llX watched on %d threads for 3 s, %ld distinct writers, value now %llX, [obj+0x160] now %llX", (unsigned long long)a, n, hits,
        (unsigned long long)now, (unsigned long long)sk160);
    FswLogWriters(a, hits);
    InterlockedExchange(&g_fswBusy, 0);
    return 0;
}
static void FormSizeWatchArm(uint64_t seal) {
    const uint64_t obj = FormSizeObj(seal);
    if (!obj) { g_fswSeal = seal; g_fswArmedSeal = seal; return; }  // no model Obj to watch: shrink without the watch
    if (InterlockedCompareExchange(&g_fswBusy, 1, 0) != 0) return;  // another form's watch still running: retried next tick
    uint64_t h = 0, cv = 0, vt20 = 0; uint32_t fl = 0; float w = 0.f;
    Rd(obj + 0x158, h); Rd(obj + 0x4C, fl); Copy(&w, seal + 0x16C, 4);
    uint64_t sk = 0, s8 = 0, s28 = 0, s30 = 0, s38 = 0; uint32_t s90 = 0; Rd(obj + 0x160, sk);
    if (sk) { Rd(sk + 8, s8); Rd(sk + 0x28, s28); Rd(sk + 0x30, s30); Rd(sk + 0x38, s38); Rd(sk + 0x90, s90); }
    Log("FormSizeWatch: obj %llX skel [obj+0x160] %llX +08 %llX slots %llX %llX %llX +90 %08X (RE 05:47: is Obj+0x150 inside a slot?)", (unsigned long long)obj,
        (unsigned long long)sk, (unsigned long long)s8, (unsigned long long)s28, (unsigned long long)s30, (unsigned long long)s38, s90);
    if (Rd(seal + 8, cv) && cv) Rd(cv + 0x20, vt20);
    Log("FormSizeWatch: seal %llX obj %llX [obj+0x158] %llX [obj+0x4C] %08X chr+0x16C w %.3f class vt+0x20 %s%llX t=%.3f", (unsigned long long)seal,
        (unsigned long long)obj, (unsigned long long)h, fl, (double)w, vt20 >= g_base && vt20 < g_base + 0x8000000 ? "+" : "",
        (unsigned long long)(vt20 >= g_base && vt20 < g_base + 0x8000000 ? vt20 - g_base : vt20), Now());
    g_fswSeal = seal; g_fswArmedSeal = 0;
    if (HANDLE t = CreateThread(nullptr, 0, &FswThread, (LPVOID)(obj + 0x150), 0, nullptr)) CloseHandle(t);  // 8 B at +0x150 and the qword after: see FswSetAll
    else { InterlockedExchange(&g_fswBusy, 0); g_fswSeal = 0; }
}
static void FormSizeWrite(FormSizeEnt& e, float want) {
    float cur[3] = {}, t[3] = {e.orig[0] * want, e.orig[1] * want, e.orig[2] * want};
    const bool rd = Copy(cur, e.seal + 0x160, 12);
    // regression #143392: a restore writes only while chr+0x160 still holds our shrunk value; otherwise the address now belongs
    // to another actor (freed + reused), whose own scale must not get this form's orig.
    const bool ours = rd && e.applied < 1.f && std::fabs(cur[0] - e.orig[0] * e.applied) < 1e-4f && std::fabs(cur[1] - e.orig[1] * e.applied) < 1e-4f &&
                      std::fabs(cur[2] - e.orig[2] * e.applied) < 1e-4f;
    if (rd && (want < 1.f || ours) && (std::fabs(cur[0] - t[0]) > 1e-5f || std::fabs(cur[1] - t[1]) > 1e-5f || std::fabs(cur[2] - t[2]) > 1e-5f))
        WrBytes(e.seal + 0x160, t, 12);
    if (e.hasRef) {  // human #144446: the reference scale chr+0x1BC follows, same ownership rule as the scale
        float rc = 0.f; const float rt = e.ref * want;
        const bool rrd = Copy(&rc, e.seal + 0x1BC, 4);
        const bool rOurs = rrd && e.applied < 1.f && std::fabs(rc - e.ref * e.applied) < 1e-4f;
        if (rrd && (want < 1.f ? rd : rOurs && ours) && std::fabs(rc - rt) > 1e-5f) WrBytes(e.seal + 0x1BC, &rt, 4);
    }
    const bool was = e.applied < 1.f, now = want < 1.f;
    e.applied = want;
    if (was != now) g_formSizeShrunk.fetch_add(now ? 1 : -1);
}
void FormSizeRestoreIfShrunk(uint64_t chr) {
    if (!chr || g_formSizeShrunk.load(std::memory_order_relaxed) <= 0) return;
    if (chr == g_ghostSeal.load(std::memory_order_relaxed)) return;  // the exit ghost still shows this body: keep its drawn size until it is gone
    AcquireSRWLockExclusive(&g_formSizeLock);
    for (auto& e : g_formSizeEnt) {
        if (e.seal != chr || e.applied >= 1.f) continue;
        FormSizeWrite(e, 1.f);  // the game is updating this actor (alive): its own scale goes back
        Log("FormSize: seal %llX no longer the form: own size %.3f restored t=%.3f", (unsigned long long)chr, (double)e.orig[1], Now());
        e = FormSizeEnt{};
    }
    ReleaseSRWLockExclusive(&g_formSizeLock);
}
void FormSizeForget(uint64_t chr) {
    if (!chr) return;
    AcquireSRWLockExclusive(&g_formSizeLock);
    for (auto& e : g_formSizeEnt) {
        if (e.seal != chr) continue;
        if (e.applied < 1.f) g_formSizeShrunk.fetch_sub(1);
        Log("FormSize: seal %llX despawned while drawn at %.0f%%: entry dropped, nothing written t=%.3f", (unsigned long long)chr, e.applied * 100.0, Now());
        e = FormSizeEnt{};
    }
    ReleaseSRWLockExclusive(&g_formSizeLock);
}
// FormSizeApply helpers (split #164821)
static __forceinline void FsWantLog(const FormSizeEnt* const e, const uint64_t seal, const float want, const double now) {
    if (want != e->applied)
        Log("FormSize: seal %llX drawn at %.0f%% (chr+0x160 %.3f -> %.3f, FormShrink %d, %d%%) t=%.3f", (unsigned long long)seal, want * 100.0,
            (double)e->orig[1], (double)(e->orig[1] * want), g_formShrink.load(), g_formShrinkPct.load(), now);
}
void FormSizeApply(uint64_t seal, uint64_t player) {
    const double now = Now(), formT = g_fh4.started;
    AcquireSRWLockExclusive(&g_formSizeLock);
    FormSizeEnt* e = nullptr;
    for (auto& x : g_formSizeEnt) if (x.seal == seal) { e = &x; break; }
    if (e && e->formT != formT) { FormSizeWrite(*e, 1.f); *e = FormSizeEnt{}; e = nullptr; }  // new use of this actor: start from its own size
    if (!e) {  // first call of this form use: capture the actor's own scale, then measure
        float sc[3] = {}, ps[3] = {};
        if (!FormSizeScale(seal, sc)) { ReleaseSRWLockExclusive(&g_formSizeLock); return; }
        for (auto& x : g_formSizeEnt) if (!x.seal) { e = &x; break; }
        if (!e) { ReleaseSRWLockExclusive(&g_formSizeLock); return; }  // 8 shrunk actors alive at once: leave this one alone
        e->seal = seal; e->formT = formT; memcpy(e->orig, sc, 12);
        float rf = 0.f;
        e->hasRef = Copy(&rf, seal + 0x1BC, 4) && std::isfinite(rf) && rf > 0.01f && rf < 100.f;
        e->ref = e->hasRef ? rf : 0.f;
        Log("FormSize: seal %llX reference scale chr+0x1BC %.3f vs chr+0x160.x %.3f (ratio %.3f; follows the shrink: %d) (human #144446)", (unsigned long long)seal,
            (double)rf, (double)sc[0], sc[0] > 0 ? (double)(rf / sc[0]) : 0.0, e->hasRef ? 1 : 0);
        float fw = 0, fh = 0, pw = 0, ph = 0;
        const float k = g_formSizeTrigger.load();
        e->big = FormSizeScale(player, ps) && FormSizeMeasure(seal, fw, fh) && FormSizeMeasure(player, pw, ph) && (fw > k * pw || fh > k * ph);
        const float hk = g_formHugeTrigger.load();
        e->huge = e->big && (fw > hk * pw || fh > hk * ph);  // human #143481
        if (pw > 0 && ph > 0) e->size = (std::max)(fw / pw, fh / ph);  // pc2 #148479: camera distance follows the drawn size
        Log("FormSize: seal %llX body %.0fx%.0f vs player %.0fx%.0f (x%.2f / x%.2f, trigger x%.2f) -> %s, own scale %.3f t=%.3f", (unsigned long long)seal,
            fw, fh, pw, ph, pw > 0 ? fw / pw : 0.0, ph > 0 ? fh / ph : 0.0, (double)k, e->huge ? "huge" : e->big ? "big" : "normal", (double)sc[1], now);
    }
    const int pct = (std::clamp)(g_formShrinkPct.load() + (e->huge ? (std::clamp)(g_formHugePct.load(), 0, 85) : 0), 5, 90);  // human #143481
    const float want = g_formShrink.load() && e->big ? 1.f - pct / 100.f : 1.f;
    FsWantLog(e, seal, want, now);
    const bool firstShrink = want < 1.f && e->applied >= 1.f;
    // human #144446: with the watch on, the first shrink waits (later ticks of this form) until the watch is armed, so it sees the first write
    // control run (RE 05:47): with FormShrink=0 the watch still arms once per form use, to see whether the native write happens unshrunk
    if ((firstShrink || (want >= 1.f && e->applied >= 1.f)) && g_formSizeWatch.load(std::memory_order_relaxed) && g_fswArmedSeal != seal) {
        const bool arm = g_fswSeal != seal;
        ReleaseSRWLockExclusive(&g_formSizeLock);
        if (arm) FormSizeWatchArm(seal);
        return;
    }
    FormSizeWrite(*e, want);
    ReleaseSRWLockExclusive(&g_formSizeLock);
}
// pc2 #148479: the yokai camera sat inside big forms (Otoroshi, Itsumade). Drawn size of the form vs the player (bounds ratio x the shrink
// actually applied), 0 if this seal has no measured entry. Read by SoulCameraVerticalTick for the CamKi distance scale.
float FormDrawnSize(uint64_t seal) {
    float r = 0.f;
    AcquireSRWLockShared(&g_formSizeLock);
    for (auto& x : g_formSizeEnt) if (x.seal && x.seal == seal) { r = x.size * x.applied; break; }
    ReleaseSRWLockShared(&g_formSizeLock);
    return r;
}
// g_poseActId is defined above ThrowMul (#143935)  // TASK #142704: the Fast summon pose toss action (learned) and its own length in anim ms
std::atomic<double> g_poseLenMs{0};
void FastPoseSave() {
    wchar_t b[48]; swprintf_s(b, L"%X:%.0f", g_poseActId.load(), g_poseLenMs.load());
    WritePrivateProfileStringW(L"Spirit", L"FastSummonPoseLearned", b, IniPath());
}
void FastPoseLoad() {
    wchar_t b[48] = {}; GetPrivateProfileStringW(L"Spirit", L"FastSummonPoseLearned", L"", b, 48, IniPath());
    wchar_t* c = nullptr; const unsigned long id = wcstoul(b, &c, 16);
    if (c && *c == L':' && id) { g_poseActId.store((uint32_t)id); g_poseLenMs.store(wcstod(c + 1, nullptr)); }
}
std::atomic<float> g_fastStartMul{1.f}, g_fastEndMul{SC_FAST_EDGE_DEFAULT};  // TASK #137616: startup off by default
std::atomic<int> g_fastChrPh[kFastMax];  // TASK #137616: per-chr phase (FastSummonPhaseTick); every write path sets ATTACK first, never START by default
float FastSummonMul() {
    if (const int x = CoreSpeedX10(g_pickCore.load(std::memory_order_relaxed)); x) return sc_core_speed(x, 1.f);  // human #141378: core's own speed
    const float sm = g_sealMul.load(std::memory_order_relaxed);
    return sc_fast_speed_mul(g_fastSpeed.load(std::memory_order_relaxed), sm > 0.f ? sm : g_sealIniMul.load(std::memory_order_relaxed));
}
void FastActorsClear() {
    const int n = g_fastN.exchange(0);
    for (int i = 0; i < kFastMax; ++i) { g_fastChr[i].store(0); g_fastChrPh[i].store(SC_FAST_PH_ATTACK); }
    if (n) Log("FastSummon: speed-up of %d yokai chr(s) ended by the next press t=%.3f", n, Now());
}
void FastActorNote(uint64_t chr) {
    if (!chr || !FastPress() || Now() - g_pickT.load() > 5.0) return;
    uint32_t key = 0;
    if (!Rd(chr, key)) return;
    for (int i = 0; i < kFastMax; ++i) if (g_fastChr[i].load() == chr) { g_fastKey[i].store(key); g_fastAt[i].store(Now()); return; }
    const int k = g_fastN.load();
    if (k >= kFastMax) return;
    g_fastChrPh[k].store(SC_FAST_PH_ATTACK);  // TASK #137616: a new yokai starts at attack speed until its own data says otherwise
    g_fastKey[k].store(key); g_fastAt[k].store(Now()); g_fastChr[k].store(chr); g_fastN.store(k + 1);
    const double gt = g_gestT0.load();  // human #143939: the spawn moment inside the player's gesture
    Log("FastSummon: core %X yokai chr=%llX id=%X +%d ms after the press, +%d ms after player action 0x%X began (FastSummonSpawnEarlyF %d), rate x%.2f (game's own summon, game's own end) t=%.3f",
        g_pickCore.load(), (unsigned long long)chr, key >> 4, (int)((Now() - g_pickT.load()) * 1000.0), gt >= g_pickT.load() ? (int)((Now() - gt) * 1000.0) : -1,
        g_gestAct.load(), g_fastEarlyF.load(), FastSummonMul(), Now());
}
float FastActorMul(uint64_t a) {  // 1 = not a Fast summon yokai
    const int n = g_fastN.load(std::memory_order_relaxed);
    for (int i = 0; i < n && i < kFastMax; ++i) {
        if (g_fastChr[i].load(std::memory_order_relaxed) != a) continue;
        uint32_t key = 0;
        if (Now() - g_fastAt[i].load(std::memory_order_relaxed) > 30.0 || !Rd(a, key) || key != g_fastKey[i].load(std::memory_order_relaxed)) {
            g_fastChr[i].store(0); return 1.f;  // the yokai is gone (address reused / too old): never speed another chr
        }
        return sc_fast_phase_mul(g_fastChrPh[i].load(std::memory_order_relaxed), FastSummonMul(), g_fastStartMul.load(std::memory_order_relaxed),
                                 g_fastEndMul.load(std::memory_order_relaxed));  // TASK #137616: this chr's own phase (0 = START never set by default: see the tick)
    }
    return 1.f;
}
float SealRateMul(uint64_t a) {  // 1 = leave the rate alone
    if (const float fm = FastActorMul(a); fm != 1.f) return fm;  // TASK #136502, before the forms-OFF rule below (Fast summon is vanilla)
    const float sm0 = g_sealMul.load();  // human #58117: 0 = off; the menu may also slow it (0.5..1)
    PressGhost ghost;
    if (PressGhostGet(a, ghost)) {
        const double e = ghost.ramp > 0 ? (Now()-ghost.at)*1000.0/ghost.ramp : 1;
        return e >= 1 ? ghost.tail : e <= 0 ? ghost.base : ghost.base+(ghost.tail-ghost.base)*(float)e;
    }
    const uint64_t ts = g_tailSeal.load(std::memory_order_relaxed);
    // human #61869: forms OFF - only the form still up / its ghost tail keeps its speed (a stale tail seal address may be a vanilla yokai now)
    if (!ScOn() && !g_fh4.owner && !(ts && ts == g_ghostSeal.load(std::memory_order_relaxed))) return 1.f;
    const bool mine = (ts && a == ts) || (g_fh4.owner && a == g_fh4.seal);
    if (!mine) return 1.f;
    // human #141378: the form's core may have its own speed ([Spirit] FormCoreSpeed) in place of Transform speed
    const float base = sm0 > 0.f ? CoreSpeedFor(FormCoreOf(a), sm0) : 1.f;  // TASK #142639: this yokai's own core
    if (g_fh4.owner && a == g_fh4.seal && a == g_afterHitSeal.load(std::memory_order_relaxed) && g_afterHitFormT.load(std::memory_order_relaxed) == g_fh4.started) {
        const float t = (std::max)(base, g_afterHitMul.load(std::memory_order_relaxed)), ms = g_tailRampMs.load();  // human #143437
        const double e = ms > 0.f ? (Now() - g_afterHitT0.load()) * 1000.0 / ms : 1.0;
        return e >= 1.0 ? t : e <= 0.0 ? base : base + (t - base) * (float)e;
    }
    if (ts && a == ts) {
        const float t = g_tailMul.load() > 1.f ? g_tailMul.load() : base, ms = g_tailRampMs.load();
        const double e = ms > 0.f ? (Now() - g_tailT0.load()) * 1000.0 / ms : 1.0;
        return e >= 1.0 ? t : e <= 0.0 ? base : base + (t - base) * (float)e;
    }
    return base;
}
std::atomic<uint32_t> g_ftActs[4];
std::atomic<int> g_ftN{0};
std::atomic<double> g_rtT0{-100};
// #29: HasSkill is an item query, not proof that a soul core was used.
std::atomic<double> g_rtPendingT{-100};
std::atomic<uint32_t> g_rtPendingAct{0xFFFFFFFF};
std::atomic<double> g_rtAcceptT{-100};  // #66107: time of the last accept; unlike g_rtT0 never reset when the x8 window closes
std::atomic<int> g_rtMaxMs{1200};  // [Spirit] RunThrowMaxMs (0 = off)
// report #19: an accept the game did not follow with a throw (0x6310 -> attack 0x6224) ran the player's attacks at x8 for 1.2 s. The window
// closes as soon as the player enters an action that is neither the one at the accept nor in the throw category.
std::atomic<uint32_t> g_rtAct{0xFFFFFFFF}, g_rtClosedAct{0xFFFFFFFF};
std::atomic<double> g_rtClosedT{-100};
// report #22: an accept the game refused while the player kept the same action (idle 0x7D0 / ninja 0x6224) ran that action at x8 for up to
// 1.2 s (log 20:01:59.985 -> 20:02:01.109). [Spirit] RunThrowConfirmMs (default 200, 0 = off): if by then the game showed no use (no seal
// orb, no seal/throw action since the first ask), the window closes. A real use shows the throw action after ~13 ms and the orb after <= 92 ms.
std::atomic<double> g_rtFirstT{-100};
std::atomic<int> g_rtConfirmMs{200};
void* g_ftOrig = nullptr;
