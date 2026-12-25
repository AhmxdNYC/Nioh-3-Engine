// forms_formkey.inc - [Spirit] FormKey: summon body key, swap, part probes (bosslog.cpp 1253-2084).
// Moved from Boss Rematch into Nioh3SoulCores.dll (tools plan S25). Part of forms.cpp's one translation unit: included inside
// namespace addon::bosslog (anonymous), same text as before.
// ---- [Spirit] FormKey (notes/soulcore-transform-model.md, branch pc/soulcore-formkey) ----
// 1) log: when the soul-core summon chr is loaded, its body key 0x300000000+([chr]>>4), 1175400(key,3), [[chr+50]+8/+10], same for the player.
// 2) swap (once per arm): wait until the key's pack is loaded (133440 +2C8, 5 s), arm the 0x11793D0 call-site override (74C698 / 74C438)
//    to return that key once, then call the game's SetForm 74C2FC(state, X) with X != [state+A68]. All game calls are SEH-guarded.
std::atomic<int> g_fkReady{0};         // 0 = not put in yet, 1 = the form hooks are in, -1 = this game version does not have their places
std::atomic<int> g_fkOn{0};            // ini [Spirit] FormKey=1 or `rm spirit formkey on`
// human #61869: [Spirit] SoulCoreForms (Player settings menu row, default 1). 0 = the game's own soul cores: no new form starts (FormHide
// begins + start smoke, FormSlot0 capture / swap, FormKey swap / model / appear), attack-cancel gate patch put back + HasSkill hook passes
// through (no AirBlock / RunThrow / RunFade), no FastThrow, no OrbSkip, no smoke freeze. Live: a form already up runs to its normal end.
std::atomic<bool> g_scForms{true};
// human #81220: per-core soul transformation. [Spirit] FormCoresOff = hex core ids (desc[0] of the seal spawn hit) that use the game's own
// summon (vanilla, same as SoulCoreForms=0 for that use). ScOn() = every form / press-time gate. The d-pad direction at the press (L=1, D=2)
// maps to the last core seen on that direction (kept in [Spirit] FormCoreLeft / FormCoreDown, so it holds across sessions): known core OFF =
// the whole use is vanilla from the press edge. A core never seen on that direction (new equip) starts as a form; its spawn hit then learns it
// and, if OFF, suppresses the form from there (press-time smoke / x8 throw of that first use already ran).
std::atomic<bool> g_pickOff{false};
std::atomic<int> g_pickDir{0};
std::atomic<double> g_pickT{-100};
std::atomic<uint32_t> g_pickCore{0};  // core selected for this press, including a never-used equipped core
pressq::State g_pressQ;  // #83466: a press made during the old seal's ghost exit, replayed when it is gone
bool PickGhostAlive();
std::atomic<bool> g_pickLearned{false};  // #81275: only the FIRST spawn hit after a d-pad press learns the core / suppresses
std::atomic<uint32_t> g_slotCore[3];       // [1] LEFT, [2] DOWN: last core id seen
// #81516 fallback: cached directions are not evidence of the current loadout. Until this session learns a direction,
// show a selectable placeholder. Its one-shot preference moves to the learned core ID, never stays attached to the pad.
std::atomic<bool> g_slotSeen[3];
std::atomic<bool> g_equippedReady{false};
std::atomic<uint32_t> g_equippedCore[2];
// human #144164 (Fast summon arm box missing): LEFT/Yang1, DOWN/Yang2 (#82000) is not what the game does after an F2 Yang swap: live
// 02:03 Y1=DB2B5 Y2=92E03, every DOWN press spawned DB2B5 (Yang 1). The press then read 92E03 (transform), so RunThrow x8 ran the Fast
// summon arm animation until the spawn hit. The seal spawn hit is the game's own answer: when it is the other equipped core, the
// direction -> Yang slot map flips (one bit for both directions). Same rule for every core; reset never needed (the next hit corrects).
std::atomic<int> g_dirSlotFlip{0};
std::atomic<int> g_pendingPick[3]{{-1}, {-1}, {-1}};  // -1 unset, 0 game summon, 1 transform
SRWLOCK g_coreEditLock = SRWLOCK_INIT;
// human #146233/#146227/#146220 (TASK #146237): every soul core use gets one press line (button, core, the mode that runs, what the
// overlay line for that button shows, the live values) and one summary line when it ends (bound core, hit count and its source, thrown
// helpers, bursts with times, after-hit speed-up, end path + time). Event-driven, no per-frame lines. Same for every core, no core rows.
// A mismatch between the overlay and the mode that ran is flagged in the press line. g_scuLock: press (pad thread) vs form ticks.
extern std::atomic<float> g_ftMul, g_afterHitMul, g_fastPlayerMul;
extern std::atomic<int> g_fastSpeed, g_formShrink, g_formShrinkPct, g_formHugePct, g_sealHitsData;
struct ScUseRec {
    int n = 0; bool open = false; uint32_t core = 0, sid = 0; int dir = 0; char mode[4] = ""; double pressT = 0;
    int want = -1, data = -1, learned = -1, helpers = -1, bursts = 0; bool fromData = false; double afterHit = -1;
    char owners[33] = ""; char burstT[160] = "";
};
ScUseRec g_scu;
SRWLOCK g_scuLock = SRWLOCK_INIT;
const char* ScuTag(uint32_t core) {  // the overlay's tag rule (soul_core_tuning_menu.h ScOverlayTag), read the same way
    if (!core) return "?";
    const int c = FormCoreCallGet(core);
    if (c == SC_CALL_FAST_SUMMON) return "FS";
    if (!g_scForms.load() || sc_call_game_path(c)) return "S";
    return FormCoreMoved(core) ? "TM" : "T";
}
void ScuFlushLocked(const char* end, double now) {
    if (!g_scu.open) return;
    const ScUseRec& u = g_scu;
    Log("SoulCoreUse #%d end core %X dir=%c mode=%s: %s +%.3f s after the press | bound %X, hits want %d (%s; data %d, learned %d), thrown helpers %d (%s) | %d bursts%s%s%s (owners %s) | after-hit speed-up %s%.3f s",
        u.n, u.core ? u.core : u.sid, u.dir == 1 ? 'L' : u.dir == 2 ? 'D' : '-', u.mode, end, now - u.pressT, u.sid, u.want, u.want < 0 ? "never bound" : u.fromData ? "game data" : "learned",
        u.data, u.learned, u.helpers, u.helpers > 0 ? "learned" : u.helpers == 0 ? "none learned yet" : "not read", u.bursts,
        u.bursts ? " at +" : "", u.burstT, u.bursts ? " s" : "", u.owners[0] ? u.owners : "-", u.afterHit >= 0 ? "at +" : "not reached ", u.afterHit >= 0 ? u.afterHit : 0.0);
    g_scu.open = false;
}
void ScUseEnd(const char* end, double now) { AcquireSRWLockExclusive(&g_scuLock); ScuFlushLocked(end, now); ReleaseSRWLockExclusive(&g_scuLock); }
void ScUsePress(uint32_t core, int dir, const char* mode, uint32_t overlayCore, int pending, double now) {
    const char* tag = ScuTag(overlayCore);
    const char* cls = !strcmp(tag, "TM") ? "T" : tag;  // TM = T that was seen moving, same mode
    const bool same = overlayCore == core && !strcmp(cls, mode);
    AcquireSRWLockExclusive(&g_scuLock);
    ScuFlushLocked("next press", now);
    const int n = g_scu.n + 1;
    g_scu = ScUseRec{}; g_scu.n = n; g_scu.open = true; g_scu.core = core; g_scu.dir = dir; g_scu.pressT = now;
    snprintf(g_scu.mode, sizeof g_scu.mode, "%s", mode);
    ReleaseSRWLockExclusive(&g_scuLock);
    Log("SoulCoreUse #%d press dir=%c core %X runs %s%s | overlay line shows core %X '%s'%s | FastThrow x%.2f, FormAfterHitSpeed x%.2f, FormShrink %d (%d%%, huge +%d%%), FastSummonSpeed x%.1f, FastSummonPlayerSpeed x%.2f, SealHitsData %d t=%.3f",
        n, dir == 1 ? 'L' : 'D', core, mode, pending >= 0 ? " (pending pick for an unidentified seal)" : "", overlayCore, tag,
        same ? "" : " - OVERLAY MISMATCH (shows another core or mode than the one that runs)", (double)g_ftMul.load(), (double)g_afterHitMul.load(),
        g_formShrink.load(), g_formShrinkPct.load(), g_formHugePct.load(), g_fastSpeed.load() / 10.0, (double)g_fastPlayerMul.load(), g_sealHitsData.load(), now);
}
// human 20:55:34 (TASK #146224): a soul core can be used without a d-pad edge (the game's own soul core input): the seal action
// 0x28FD started, a form bound and ended, and no press line was written. The seal action's press snapshot opens the record when no
// d-pad press opened one for it; the core comes from the bind.
void ScUseGameStart(double now) {
    AcquireSRWLockExclusive(&g_scuLock);
    if (g_scu.open && now - g_scu.pressT < 1.5) { ReleaseSRWLockExclusive(&g_scuLock); return; }  // this seal action belongs to that press
    ScuFlushLocked("next use", now);
    const int n = g_scu.n + 1;
    g_scu = ScUseRec{}; g_scu.n = n; g_scu.open = true; g_scu.pressT = now; snprintf(g_scu.mode, sizeof g_scu.mode, "T");
    ReleaseSRWLockExclusive(&g_scuLock);
    Log("SoulCoreUse #%d press by the game's own soul core input (no d-pad edge): seal action started, core from the bind | FastThrow x%.2f, FormAfterHitSpeed x%.2f, FormShrink %d (%d%%, huge +%d%%), SealHitsData %d t=%.3f",
        n, (double)g_ftMul.load(), (double)g_afterHitMul.load(), g_formShrink.load(), g_formShrinkPct.load(), g_formHugePct.load(), g_sealHitsData.load(), now);
}
void ScUseBind(uint32_t sid, int want, bool fromData, int data, int learned, int helpers) {
    AcquireSRWLockExclusive(&g_scuLock);
    if (g_scu.open) { g_scu.sid = sid; g_scu.want = want; g_scu.fromData = fromData; g_scu.data = data; g_scu.learned = learned; g_scu.helpers = helpers; }
    ReleaseSRWLockExclusive(&g_scuLock);
}
void ScUseWant(int want, bool fromData) {
    AcquireSRWLockExclusive(&g_scuLock); if (g_scu.open) { g_scu.want = want; g_scu.fromData = fromData; } ReleaseSRWLockExclusive(&g_scuLock);
}
void ScUseBurst(int bursts, char owner, double now) {
    AcquireSRWLockExclusive(&g_scuLock);
    if (g_scu.open) {
        ScUseRec& u = g_scu; u.bursts = bursts;
        const size_t l = strlen(u.owners); if (l < 32) { u.owners[l] = owner; u.owners[l + 1] = 0; }
        const size_t b = strlen(u.burstT); if (b + 12 < sizeof u.burstT) snprintf(u.burstT + b, sizeof u.burstT - b, "%s%.2f", b ? "," : "", now - u.pressT);
    }
    ReleaseSRWLockExclusive(&g_scuLock);
}
void ScUseAfterHit(double now) {
    AcquireSRWLockExclusive(&g_scuLock); if (g_scu.open && g_scu.afterHit < 0) g_scu.afterHit = now - g_scu.pressT; ReleaseSRWLockExclusive(&g_scuLock);
}
constexpr int kOffMax = SC_TABLE_MAX;  // human #143659: a 16-entry OFF list filled up and F3 / F4 could no longer set Summon / Fast summon
std::atomic<uint32_t> g_offIds[kOffMax];
std::atomic<int> g_offN{0};
constexpr int kSeenMax = 8;
struct SeenCore { std::atomic<uint32_t> id{0}; std::atomic<int> dir{0}; };
SeenCore g_seen[kSeenMax];
inline bool ScOn() { return g_scForms.load(std::memory_order_relaxed) && !g_pickOff.load(std::memory_order_relaxed); }
// TASK #136502 (human #136500): this press's core is Fast summon = the game's own summon (g_pickOff, so every form gate stays vanilla), with
// the Transform startup cuts (FastThrow toss speed, OrbSkip) and its yokai's motion rate x FastSummonSpeed. The game ends it; no seal/exit code.
std::atomic<bool> g_pickFast{false};
extern std::atomic<int> g_fastFxLog;  // TASK #137013
inline bool FastPress() {
    return g_pickFast.load(std::memory_order_relaxed) && g_pickOff.load(std::memory_order_relaxed) && Now() - g_pickT.load(std::memory_order_relaxed) < 10.0;
}
// TASK #136197 per-core calls (defined here so the OFF list edits can drop a stale Fast summon entry). Guarded by g_coreEditLock.
ScCallTable g_callTab{};
void CoreCallSave();
void FastActorsClear();
bool CoreIsOff(uint32_t id) {
    if (!id) return false;
    const int n = g_offN.load();
    for (int i = 0; i < n && i < kOffMax; ++i) if (g_offIds[i].load() == id) return true;
    return false;
}
void CoreOffSave() {
    wchar_t b[kOffMax * 9 + 1] = L"";
    size_t o = 0;
    const int n = g_offN.load();
    for (int i = 0; i < n && i < kOffMax; ++i) o += (size_t)swprintf(b + o, (sizeof b / sizeof b[0]) - o, L"%ls%X", i ? L"," : L"", g_offIds[i].load());
    WritePrivateProfileStringW(L"Spirit", L"FormCoresOff", b, IniPath());
}
// Caller holds g_coreEditLock. Return the actual state (an OFF list at capacity cannot accept a new ID).
bool CoreSetTransformsLocked(uint32_t id, bool transforms) {
    if (!id) return true;
    const bool wasOff = CoreIsOff(id);
    // TASK #136502: any ON/OFF flip ends a Fast summon call (FormCoreCallSet puts it back when Fast summon is what was asked).
    if (sc_table_get(&g_callTab, id) == SC_CALL_FAST_SUMMON) { sc_table_set(&g_callTab, id, -1); CoreCallSave(); }
    if (transforms && wasOff) {
        const int n = g_offN.load();
        int j = 0;
        for (int i = 0; i < n; ++i) if (const uint32_t keep = g_offIds[i].load(); keep != id) g_offIds[j++].store(keep);
        g_offN.store(j);
    } else if (!transforms && !wasOff && g_offN.load() < kOffMax) {
        const int n = g_offN.load();
        g_offIds[n].store(id);
        g_offN.store(n + 1);
    }
    CoreOffSave();
    return !CoreIsOff(id);
}
const wchar_t* PendingPickKey(int dir) { return dir == 1 ? L"FormCorePendingLeft" : L"FormCorePendingDown"; }
void PendingPickSave(int dir) {
    const int v = g_pendingPick[dir].load();
    WritePrivateProfileStringW(L"Spirit", PendingPickKey(dir), v < 0 ? nullptr : v ? L"1" : L"0", IniPath());
}
void CoreOffLoad() {
    wchar_t b[kOffMax * 9 + 1] = L"";
    GetPrivateProfileStringW(L"Spirit", L"FormCoresOff", L"", b, (DWORD)(sizeof b / sizeof b[0]), IniPath());
    int n = 0;
    for (wchar_t* p = b; *p && n < kOffMax;) {
        wchar_t* e = nullptr;
        const unsigned long v = wcstoul(p, &e, 16);
        if (e == p) { ++p; continue; }
        if (v) g_offIds[n++].store((uint32_t)v);
        p = e;
    }
    g_offN.store(n);
    g_slotCore[1].store((uint32_t)wcstoul([&] { static wchar_t t[16]; GetPrivateProfileStringW(L"Spirit", L"FormCoreLeft", L"0", t, 16, IniPath()); return t; }(), nullptr, 16));
    g_slotCore[2].store((uint32_t)wcstoul([&] { static wchar_t t[16]; GetPrivateProfileStringW(L"Spirit", L"FormCoreDown", L"0", t, 16, IniPath()); return t; }(), nullptr, 16));
    for (int d = 1; d <= 2; ++d) {
        const int v = IniInt(L"Spirit", PendingPickKey(d), -1);
        g_pendingPick[d].store(v == 0 || v == 1 ? v : -1);
        g_slotSeen[d].store(false);
    }
    Log("FormCoresOff: %d core(s) use the game's own summon; last core LEFT=%X DOWN=%X", n, g_slotCore[1].load(), g_slotCore[2].load());
}
// TASK #136197 (human #136126 / #136194): per-core API call, mod/shared/soul_core_api.h. [Spirit] FormCoreCalls = "id:call,...".
// Game's own still lives in FormCoresOff (old builds read it); the table adds Transform vs Transform moveable (and Fast summon, an OFF core
// with table call 3, TASK #136502). g_callTab is defined next to ScOn(). Guarded by g_coreEditLock.
void CoreCallSave() {
    wchar_t b[SC_TABLE_MAX * 16] = L"";
    sc_table_format(&g_callTab, b, sizeof b / sizeof b[0]);
    WritePrivateProfileStringW(L"Spirit", L"FormCoreCalls", b, IniPath());
}
void CoreCallLoad() {
    wchar_t b[SC_TABLE_MAX * 16] = L"";
    GetPrivateProfileStringW(L"Spirit", L"FormCoreCalls", L"", b, (DWORD)(sizeof b / sizeof b[0]), IniPath());
    AcquireSRWLockExclusive(&g_coreEditLock);
    const int n = sc_table_parse(&g_callTab, b);
    ReleaseSRWLockExclusive(&g_coreEditLock);
    Log("FormCoreCalls: %d core(s) with their own call (TASK #136197)", n);
}
// human #141372 / #141378: per-core speed + forced stick (soul_core_api.h ScValTable). Read with the calls; guarded by g_coreEditLock.
ScValTable g_speedTab{}, g_moveTab{};
void CoreTuneLoad() {
    wchar_t b[SC_TABLE_MAX * 16] = L"", m[SC_TABLE_MAX * 16] = L"";
    GetPrivateProfileStringW(L"Spirit", L"FormCoreSpeed", L"", b, (DWORD)(sizeof b / sizeof b[0]), IniPath());
    GetPrivateProfileStringW(L"Spirit", L"FormCoresMove", L"", m, (DWORD)(sizeof m / sizeof m[0]), IniPath());
    AcquireSRWLockExclusive(&g_coreEditLock);
    const int ns = sc_vtab_parse(&g_speedTab, b, SC_CORE_SPEED_MIN, SC_CORE_SPEED_MAX), nm = sc_vtab_parse(&g_moveTab, m, 0, 1);
    ReleaseSRWLockExclusive(&g_coreEditLock);
    Log("FormCoreSpeed: %d core(s) with their own speed; FormCoresMove: %d core(s) steer from the start (human #141372)", ns, nm);
}
// x10 speed of this core, 0 = none (the universal speed applies).
int CoreSpeedX10(uint32_t core) {
    if (!core) return 0;
    AcquireSRWLockShared(&g_coreEditLock);
    const int x = sc_vtab_get(&g_speedTab, core, 0);
    ReleaseSRWLockShared(&g_coreEditLock);
    return x;
}
float CoreSpeedFor(uint32_t core, float universal) { return sc_core_speed(CoreSpeedX10(core), universal); }
// TASK #142639 (human #142602): the core of a live yokai is its own descriptor id (seal+0 >> 4, as SealMotion logs it).
// g_pickCore is only set by the mod's d-pad press, so a soul core used through the game's own input kept the
// previous core there and Enenra's FormCoreSpeed / FormCoresMove never applied. Prefer the yokai's own id.
uint32_t FormCoreOf(uint64_t seal) {
    uint32_t k = 0;
    if (seal && Rd(seal, k) && (k >> 4)) return k >> 4;
    return g_pickCore.load(std::memory_order_relaxed);
}
bool CoreMoveForced(uint32_t core) {
    if (!core) return false;
    AcquireSRWLockShared(&g_coreEditLock);
    const bool f = sc_vtab_get(&g_moveTab, core, 0) > 0;
    ReleaseSRWLockShared(&g_coreEditLock);
    return f;
}
void CoreSeen(uint32_t id, int dir) {
    if (!id) return;
    for (auto& s : g_seen) if (s.id.load() == id) { if (dir) s.dir.store(dir); return; }
    for (auto& s : g_seen) { uint32_t z = 0; if (s.id.compare_exchange_strong(z, id)) { s.dir.store(dir); return; } }
}
// d-pad edge: decide for this press (game thread: tick, HkHasSkill).
WORD PickPadButtons();  // #81339: d-pad through the game's own XInputGetState import (sees pc2's pipe pad)
int PickMenuGate();  // TASK #145294: bit 0 a game menu (GameState tool), bit 1 the mod menu; 0 = none, or nobody can tell
void PickEquipmentTick();
void CorePreloadTick();  // #136368
bool CoreResReady(uint32_t id);
extern std::atomic<int> g_formPreload;  // [Spirit] FormPreloadCores (#136368)
bool PickFormActive();
void FccPress(double now, int dir);  // human #122288 crouch cancel (defined before FormHide4Tick)
void FccPadTick(WORD bt, double now);
// PickPoll helpers (split #164625)
static __forceinline void PpPick(int held, bool off, bool fast, double now) {
    FastActorsClear();  // TASK #136502: a new press ends the last Fast summon's speed-up
    g_pickFast.store(fast);
    if (fast) g_fastFxLog.store(0);  // TASK #137013
    g_pickDir.store(held); g_pickT.store(now); g_pickOff.store(off); g_pickLearned.store(false);
    FccPress(now, held);  // human #122288: crouch-cancel window + core count snapshot for this press
    if (PickGhostAlive()) { pressq::Queue(g_pressQ, held, GetTickCount64()); Log("FormCore press queued during the old seal's ghost exit: dir=%c t=%.3f", held == 1 ? 'L' : 'D', now); }
    else pressq::Clear(g_pressQ);
}
static __forceinline void PpUseEnd(double now) {
    ScUseEnd("game summon window over (no mod form)", now);  // TASK #146237
    g_pickOff.store(false);  // the vanilla window is over: gates back for the next press
    g_pickFast.store(false);
}
void PickPoll() {
    PickEquipmentTick();
    CorePreloadTick();  // #136368
    ScActorFormTick();  // TASK #148044: a yokai seen in a form hits with the transformation damage
    static int heldPrev = 0;
    const WORD bt = PickPadButtons();
    FccPadTick(bt, Now());  // human #122288: L3 edge, raw pad (below FormBlockPad)
    const int held = (bt & 4) ? 1 : (bt & 2) ? 2 : 0;
    const double now = Now();
    if (held && held != heldPrev) {
        // TASK #145294 (pc2 #145252): inside a game menu (pause, shrine) the d-pad and the mod menu's stick-as-d-pad pulses
        // navigate the menu; they are not soul core presses. Same gate as its hold-repeat (#183), so no press state,
        // queue or crouch-cancel window is armed from menu navigation.
        if (const int gate = PickMenuGate()) {
            static int menuLogs = 0;
            if (menuLogs < 20)
                Log("FormCore d-pad %c in a menu (%s): not a soul core press t=%.3f%s", held == 1 ? 'L' : 'D',
                    (gate & 1) ? "game menu gate" : "mod menu", now, ++menuLogs == 20 ? " (no further lines)" : "");
            heldPrev = held; return;
        }
        if (g_pickDir.load() && held != g_pickDir.load() &&
            (PickFormActive() || (now >= g_pickT.load() && now - g_pickT.load() < .300))) {
            if (PickGhostAlive()) {  // #83466: the old form already ended (ghost exit): queue this press, replay it when the seal is gone
                pressq::Queue(g_pressQ, held, GetTickCount64());
                Log("FormCore press queued during the old seal's ghost exit: dir=%c t=%.3f", held == 1 ? 'L' : 'D', now);
            } else
            Log("FormCore direction edge ignored during current press: dir=%c kept=%c t=%.3f",
                held == 1 ? 'L' : 'D', g_pickDir.load() == 1 ? 'L' : 'D', now);
            heldPrev = held; return;
        }
        AcquireSRWLockShared(&g_coreEditLock);
        const bool equipped = g_equippedReady.load();
        const uint32_t core = equipped ? g_equippedCore[(held - 1) ^ g_dirSlotFlip.load()].load() : g_slotCore[held].load();
        const int callNow = core ? sc_table_get(&g_callTab, core) : -1;  // TASK #136502
        ReleaseSRWLockShared(&g_coreEditLock);
        g_pickCore.store(core);
        const int pending = g_pendingPick[held].load();
        const bool off = pending >= 0 ? pending == 0 : CoreIsOff(core);
        const bool fast = off && pending < 0 && callNow == SC_CALL_FAST_SUMMON;
        PpPick(held, off, fast, now);
        ScUsePress(core, held, pending >= 0 ? (pending ? "T" : "S") : fast ? "FS" : (off || !g_scForms.load()) ? "S" : "T",
                   equipped ? g_equippedCore[held - 1].load() : core, pending, now);  // TASK #146237: overlay line = Yang slot of this button, no flip
        Log("FormCore %X res=%d dir=%c transform=%d reason=%s t=%.3f", core, CoreResReady(core) ? 1 : 0, held == 1 ? 'L' : 'D', off ? 0 : 1,
            pending >= 0 ? "unidentified seal: pending pick applies before first spawn" :
            !core ? "core unknown on this direction yet (form; spawn hit learns it)" : fast ? "core is Fast summon: the game's own summon, sped up (TASK #136502)"
            : off ? "core in FormCoresOff: the game's own summon" : "core transforms", now);
    } else if (!held && g_pickOff.load() && now - g_pickT.load() > 10.0) {
        PpUseEnd(now);
    }
    heldPrev = held;
}
// #95567 (player report #59, Death Veil waves): every chr the game spawns passes 65A8A8. A wave enemy (a crab) that appeared within 15 m
// right after a soul-core press was taken as the press's seal: it was learned as the core, became the form's body, and the player 'turned
// into a crab'. When the pressed core is known from the equipped Yang slots (game tables, no id list), a spawn belongs to this press only if
// it is that core's chr, or a helper that comes within [Spirit] FormHelperMs (default 1500, Ibaraki's helper +0.4 s) after it. Anything else
// is foreign: not a seal, not a hit source, not learned. Pressed core unknown (no equipment map) = the old rule. 0 = off.
std::atomic<int> g_formHelperMs{1500};
// #136367 (human #136361, 2 escapes 19:38:18 / 19:39:00): a use of the other equipped core (Y2 80D5F, seal action 0x28B6) that never came
// through the d-pad pick left g_pickT/g_pickCore on the previous 5216E press (7.1 s / 6.0 s old, inside the 10 s window). The new core's own
// yokai was then 'foreign', no seal bound and the form ended throw-done-no-seal at 2.28 s. Same rule for every core: (1) a pick older than
// the current press signal (snapshot) is not this press's pick - old rule; (2) an equipped core's own chr is never foreign.
double PressSnapT();
double g_pressCoreFor = -100, g_pressCoreT = -100;
bool PressSpawnForeign(uint32_t id, uint64_t chr) {
    const int helperMs = g_formHelperMs.load();
    if (helperMs <= 0 || !id || !g_equippedReady.load()) return false;
    const double pickT = g_pickT.load(), now = Now(), snapT = PressSnapT();
    const uint32_t picked = g_pickCore.load(), y1 = g_equippedCore[0].load(), y2 = g_equippedCore[1].load();
    // #136367: a pick older than the current press signal (snapshot) is not this press's pick.
    const bool pressed = picked && pickT > 0 && now >= pickT && now - pickT <= 10.0 && !(snapT > pickT + 0.5);
    // GH #127 (report #125, 1.8.23, Kunimatsu: 'he summoned his guardian spirit, I turned into it'): a use with no d-pad pick (keyboard, a pad
    // XInput does not see, or a stale pick) skipped this rule, so the boss's guardian spirit spawned near the player right after the use became
    // the form's body. With the equipped map published, such a use (anchored at its press snapshot) accepts only the chr of one of the two
    // equipped Yang cores, or its helper within FormHelperMs. No equipped core id / no use in flight = the old rule.
    if (!pressed && (!(y1 || y2) || snapT <= 0 || now < snapT || now - snapT > 10.0)) return false;
    const double anchor = pressed ? pickT : snapT;
    if ((pressed && id == picked) || id == y1 || id == y2) {  // #136367: either equipped core is a seal
        if (g_pressCoreFor != anchor) { g_pressCoreFor = anchor; g_pressCoreT = now; } return false; }
    if (g_pressCoreFor == anchor && now - g_pressCoreT <= helperMs / 1000.0) return false;  // helper of the core's own yokai
    static uint64_t loggedChr = 0; static uint32_t loggedId = 0; static double loggedPick = -100;
    if (loggedPick != anchor || loggedId != id || loggedChr != chr) {
        loggedPick = anchor; loggedId = id; loggedChr = chr;
        if (pressed) Log("FormCore foreign spawn chr=%llX id=%X %.2f s after the press of core %X (%s) - not this press's seal t=%.3f", (unsigned long long)chr, id,
            now - pickT, picked, g_pressCoreFor == pickT ? "after the helper window" : "core's yokai not out yet", now);
        else Log("FormCore foreign spawn chr=%llX id=%X %.2f s after a use with no d-pad pick (equipped Y1=%X Y2=%X, %s) - not this use's seal t=%.3f",
            (unsigned long long)chr, id, now - snapT, y1, y2, g_pressCoreFor == snapT ? "after the helper window" : "core's yokai not out yet", now);
    }
    return true;
}
// PickLearn helpers (split #163701)
static __forceinline void PickDirMapFlip(const int fl, const int dir, const int used, const uint32_t id, const uint32_t mine) {
    g_dirSlotFlip.store(fl ^ 1);
    Log("FormCore press map: dir=%c spawned Yang %d core %X, not Yang %d core %X - direction map flipped (LEFT=Yang %d, DOWN=Yang %d) t=%.3f",
        dir == 1 ? 'L' : 'D', (used ^ 1) + 1, id, used + 1, mine, (fl ^ 1) + 1, ((fl ^ 1) ^ 1) + 1, Now());
}
// seal spawn hit: learn which core the last pressed direction holds; an OFF core seen first here has the rest of its form suppressed.
void PickLearn(uint32_t id) {
    if (!id) return;
    const double age = Now() - g_pickT.load();
    const int dir = (age >= 0 && (age < 3.0 || (age <= 8.0 && id == g_pickCore.load() && ScOn()))) ? g_pickDir.load() : 0;
    // #81314: every chr spawn reaches here (HkSeal N=0); one with no recent d-pad press (ambient 4735) is not a core: never listed / learned.
    if (!dir) return;
    // #81275: a core's yokai makes later spawn hits of its own (Ibaraki 5129B -> EE49E +0.4 s): only the first hit after the press counts.
    if (dir && g_pickLearned.exchange(true)) { Log("FormCore %X dir=%c: later spawn hit in the same press ignored (core not changed)", id, dir == 1 ? 'L' : 'D'); return; }
    if (g_equippedReady.load()) {  // human #144164: learn the game's direction -> Yang slot map from its own spawn
        const int fl = g_dirSlotFlip.load(), used = (dir - 1) ^ fl;
        const uint32_t mine = g_equippedCore[used].load(), other = g_equippedCore[used ^ 1].load();
        if (other && id == other && id != mine) {
            PickDirMapFlip(fl, dir, used, id, mine);
        }
    }
    AcquireSRWLockExclusive(&g_coreEditLock);
    const int pending = g_pendingPick[dir].load();
    if (pending >= 0) {
        const bool actual = CoreSetTransformsLocked(id, pending != 0);
        g_pendingPick[dir].store(-1);
        PendingPickSave(dir);
        Log("FormCore %X dir=%c: pending transform=%d %s", id, dir == 1 ? 'L' : 'D', pending,
            actual == (pending != 0) ? "saved by core ID; direction preference cleared" : "OFF list full; preference rejected (no direction override retained)");
    }
    if (dir) {
        if (g_slotCore[dir].exchange(id) != id)
            WritePrivateProfileStringW(L"Spirit", dir == 1 ? L"FormCoreLeft" : L"FormCoreDown", [&] { static wchar_t t[16]; swprintf(t, 16, L"%X", id); return t; }(), IniPath());
    }
    CoreSeen(id, dir);
    g_slotSeen[dir].store(true);
    const bool off = CoreIsOff(id), fast = off && sc_table_get(&g_callTab, id) == SC_CALL_FAST_SUMMON;  // TASK #136502
    ReleaseSRWLockExclusive(&g_coreEditLock);
    if (off && !g_pickOff.load()) {
        g_pickFast.store(fast);
        g_pickOff.store(true); g_pickT.store(Now());
        Log("FormCore %X dir=%c transform=0 reason=core in FormCoresOff, first seen at the spawn hit: form suppressed from here (press-time steps already ran) t=%.3f",
            id, dir == 1 ? 'L' : dir == 2 ? 'D' : '?', Now());
    }
    else if (!off) { g_pickOff.store(false); g_pickFast.store(false); }  // a newly learned ON core must not inherit the old direction's OFF window
}
std::atomic<int> g_fkSwap{0};          // 1 = one swap armed (cleared after one use)
// #81516: build a copied item->summon map on one worker after player/save readiness. Menu reads only published IDs.
struct CoreTableSource {
    uint64_t db = 0, items = 0, params = 0;
    bool operator==(const CoreTableSource& b) const { return db == b.db && items == b.items && params == b.params; }
};
SRWLOCK g_coreMapLock = SRWLOCK_INIT;
std::vector<formcore::Entry> g_coreMap;
CoreTableSource g_coreMapSource;
std::atomic<bool> g_coreMapBusy{false};
std::atomic_flag g_coreEquipTick = ATOMIC_FLAG_INIT;
uint64_t FkPlayer();
bool ReadCoreTableSource(CoreTableSource& s) {
    uint64_t items = 0, params = 0;
    return Rd(G_DATA, s.db) && Plaus(s.db) && Rd(s.db + 0x68, items) && Plaus(items) &&
        Rd(s.db + 0x118, params) && Plaus(params) && Rd(items, s.items) && Plaus(s.items) &&
        Rd(params, s.params) && Plaus(s.params);
}
bool CopyCoreTable(uint64_t base, size_t stride, uint32_t max, std::vector<uint8_t>& rows) {
    uint32_t count = 0, after = 0;
    if (!Rd(base + 4, count) || !count || count > max) return false;
    rows.resize(size_t(count) * stride);
    return Copy(rows.data(), base + 8, rows.size()) && Rd(base + 4, after) && after == count;
}
DWORD WINAPI CoreMapWorker(void* arg) {
    const CoreTableSource source = *static_cast<CoreTableSource*>(arg);
    delete static_cast<CoreTableSource*>(arg);
    const double start = Now();
#if defined(__cpp_exceptions)  // built with -fno-exceptions (build.bat): a failed allocation ends the process like any other
    try {
#endif
        std::vector<uint8_t> items, params;
        if (CopyCoreTable(source.items, formcore::kItemStride, 16384, items) &&
            CopyCoreTable(source.params, formcore::kParamStride, 2048, params)) {
            auto map = formcore::BuildMap(items, params);
            CoreTableSource after;
            if (!map.empty() && ReadCoreTableSource(after) && after == source) {
                const size_t count = map.size();
                AcquireSRWLockExclusive(&g_coreMapLock);
                g_coreMap.swap(map); g_coreMapSource = source;
                ReleaseSRWLockExclusive(&g_coreMapLock);
                Log("FormCore table map: %zu core items resolved in %.3f ms (copied tables, worker)", count, (Now() - start) * 1000.0);
            }
        }
#if defined(__cpp_exceptions)
    } catch (...) { Log("FormCore table map: allocation failed; learned/placeholder fallback retained"); }
#endif
    g_coreMapBusy.store(false);
    return 0;
}
void PublishEquippedCores(bool ready, uint32_t y1 = 0, uint32_t y2 = 0) {
    AcquireSRWLockExclusive(&g_coreEditLock);
    const bool changed = g_equippedReady.load() != ready || g_equippedCore[0].load() != y1 || g_equippedCore[1].load() != y2;
    g_equippedCore[0].store(y1); g_equippedCore[1].store(y2); g_equippedReady.store(ready);
    ReleaseSRWLockExclusive(&g_coreEditLock);
    if (changed && ready) Log("FormCore equipped: Y1=%X Y2=%X src=OnmyoBox+23B6B8/item+180/yang+18/seal+54", y1, y2);
}
void PickEquipmentTick() {
    if (g_coreEquipTick.test_and_set()) return;
    struct Clear { ~Clear() { g_coreEquipTick.clear(); } } clear;
    static double last = -100, nextBuild = -100;
    const double now = Now();
    if (now - last < 0.25) return;
    last = now;
    if (!gamerva::g_known && !IsDlc2()) { PublishEquippedCores(false); return; }  // structure offsets verified for v2.02 + DLC2
    CoreTableSource source;
    const uint64_t inv = InvBase();
    uint16_t items[2] = {};
    if (!FkPlayer() || !ReadCoreTableSource(source) ||
        !formcore::EquippedItems(inv, [](uint64_t a, auto& v) { return Rd(a, v); }, items)) {
        PublishEquippedCores(false); return;
    }
    uint32_t cores[2] = {};
    AcquireSRWLockShared(&g_coreMapLock);
    const bool mapped = source == g_coreMapSource && !g_coreMap.empty();
    if (mapped) for (int i = 0; i < 2; ++i) cores[i] = formcore::Lookup(g_coreMap, items[i]);
    ReleaseSRWLockShared(&g_coreMapLock);
    if (mapped) {
        PublishEquippedCores((!items[0] || cores[0]) && (!items[1] || cores[1]), cores[0], cores[1]);
        return;
    }
    PublishEquippedCores(false);
    if (now < nextBuild || g_coreMapBusy.exchange(true)) return;
    nextBuild = now + 5.0;
    auto* request = new (std::nothrow) CoreTableSource(source);
    HANDLE thread = request ? CreateThread(nullptr, 0, &CoreMapWorker, request, 0, nullptr) : nullptr;
    if (thread) CloseHandle(thread);
    else { delete request; g_coreMapBusy.store(false); }
}
std::atomic<uint32_t> g_fkX{0};        // form id for 74C2FC (0 = auto: old [state+A68] after clearing A68, else 0x6E73)
std::atomic<uint64_t> g_fkMgr{0};      // spirit mgr seen at the 2916C5C entry
std::atomic<uint32_t> g_fkMgrId{0xFFFFFFFF};
std::atomic<uint64_t> g_fkLogged{0};   // spirit chr already logged
std::atomic<uint64_t> g_fkState{0};    // player input state seen at 2E6C34
std::atomic<uint64_t> g_fkPendKey{0};  // swap waiting for this key's pack
double g_fkPendT = 0;
int g_fkPendPolls = 0;
volatile uint64_t g_fkCell = 0;        // read by the call-site stubs: nonzero = return it once
volatile LONG g_fkHits = 0;
uintptr_t G_PTAB = 0;
// #54190: the Summoning Seal never runs 2916C5C (pc2 #54173). Its yokai is a plain 65A8A8 chr spawn (ally #54100): desc[0] = chr id
// (0x5129B), first motion from 65ADA6. FormKeySealDesc keeps the last desc[0]; FormKeySealNote (rematch SpiritSpawnNote) hands over the chr.
std::atomic<uint64_t> g_fkSealChr{0};
std::atomic<uint32_t> g_fkSealDesc{0}, g_fkSealMotion{0};
// ally #57758: last LEFT (Ibaraki 5129B) spawn hit. The game reuses the previous LEFT seal chr address on a later use, and the FormSlot0
// 'same chr' dedupe then skipped the capture (late spawn-hit bind -> auto FOLLOW, first hit burst missed, form ran to the seal despawn).
std::atomic<uint64_t> g_fkLeftChr{0};
double g_fkLeftT = -1, g_fs0CapLeftT = -1;
double g_fkSealT = -1;  // pc #56910: time of the last seal spawn hit (FormHide=4 falls back to it when FormSlot0 never captures, e.g. DOWN core A2ACB)
float g_fkSealDist = -1.f;  // #72299: distance of that spawn. 0 with motion 0 is the extra character, not a new seal.
// ally #54309: a type-3 chr pack has no kind-3 model (1175400 = 0), but the seal chr carries its own model in slot 1 ([[chr+50]+10]).
// [Spirit] FormModel=1: keep the form's own key; only the model getter call 74C79D (call 1175400 in SetForm, result -> [[chr+50]+8+i*8]
// at 74C7B1) returns that seal model once, then the game's own Living Artifact request (0x4E, as Y+B) runs the transform.
std::atomic<int> g_fkModelMode{0};
volatile uint64_t g_fkMCell = 0;
volatile LONG g_fkMHits = 0;
double g_fkMArmT = 0;
uint64_t g_fkMVal = 0;
// pc #54384: [Spirit] FormPart. The LA body is part 47 of the parts container X=chara+0x9F0, loaded by F3478 at +F38AE
// (call F3D78(part, id, chara, 0); id = LA-row [row+0x10]; FED9E0 skips the reload when id == cached [part+0x20]).
// The hook logs every part-47 load of the player; FormPart=1: while FormModel is armed, the id becomes the seal yokai's body id
// [[schr+E8]+248]. FormPart=2: also rebuild the parts once (F3478(chara+9F0, 0)) if LA started and no part-47 load came.
std::atomic<int> g_fkPartMode{0};
std::atomic<uint64_t> g_fkMSchr{0};
volatile LONG g_fkPartHits = 0, g_fkPartSwaps = 0;
void* g_fkPartOrig = nullptr;
uint32_t FkBodyId(uint64_t chr) {  // 0xF26C4: [[chr+560]+4] if chr+560 set, else [[chr+E8]+248]
    uint64_t e8 = 0, a560 = 0;
    uint32_t v = 0;
    if (!chr || !Rd(chr + 0xE8, e8) || !e8) return 0;
    Rd(e8 + 0x248, v);
    if (Rd(chr + 0x560, a560) && a560) Rd(a560 + 4, v);
    return v;
}
uint32_t FkSealBody(uint64_t schr) {  // pc #54384: [[schr+E8]+248]
    uint64_t e8 = 0;
    uint32_t v = 0;
    return schr && Rd(schr + 0xE8, e8) && e8 && Rd(e8 + 0x248, v) ? v : 0;
}
// pc #54368: [Spirit] FormAppear. Appearance block blk=[chr+560] (ctor 919600: +0 chr id, +4 body id read by F26C4, +8 -1, +C record
// 0x530 bytes, +804 load state, +814 dirty bytes). ED584 reloads the parts when byte +814 != 0; the player writer 484EB8 copies the record
// then sets +814=0x01010101 (4858EC). FormAppear=1: once per seal spawn, the seal yokai's body id [[schr+E8]+248] goes into the player's
// [blk+4] and +814=0x01010101. `rm spirit formkey appear off` puts the old id back (and +814 again) on the next game-thread input call.
// pc #54571 v2 (pc2 static trace, dump899): blk state machine EE310 (called from ED584 each update):
//   0 -(dl && +80E==0: byte +814=1, EE7B4(chrId)?2:1)-> 1 | 1: ED79A consumes +814 (2C4450 part load, then clears byte +814), EE310 84D540 -> 2
//   3: waits the 3 handles at +6D8 | 4 -> 5 | 6 (player steady state): +80E||+80F -> 8, else EE7B4 -> 0xB | 8 -> 0xA (EDFB6) | 0xA -> 0 (EDE94)
// The only writer of 1 is EE553 (state 0). The game's own reload request is 846B3C(obj,id,force) (called by 484EB8 at 485720): it sets
// blk bytes +810=1 +80F=1 +811/+812=1; 20943B4 is a bare `+80F=1` setter. So the v2 kick (FormAppearKick, after the id write):
//   1 = set +80F/+810/+811/+812 like 846B3C (the game walks 6->8->0xA->0->1 and consumes +814), 2 = force +804=1 (skips 0/8/0xA), 0 = none.
// Only the FIRST seal chr of each arm is used (later seal figures like EE49E are skipped). Unproven: that the part load reads [blk+4]
// (2C4450 gets the slot kind from the record via 903620; the body may come only from the record at +C).
std::atomic<int> g_fkAppearMode{0};
std::atomic<int> g_fkAppKick{1};
std::atomic<int> g_fkAppRestore{0};
std::atomic<uint64_t> g_fkAppSeal{0};  // first seal chr of this arm (0 = not yet applied)
uint64_t g_fkAppBlk = 0;
uint32_t g_fkAppOld = 0, g_fkAppNew = 0;
// pc #54739 / cx-pc2 #54650: FormAppear=3 also writes blk+0 (the chr id EE7B4 keys the model request on) = seal chrId [schr]>>4 before the kick
uint32_t g_fkAppOld0 = 0, g_fkAppNew0 = 0;
double g_fkAppT = 0;
int g_fkAppStep = 0;
uint32_t g_fkAppLastSt = 0xFFFFFFFF;
void FkAppearLog(const char* tag, uint64_t chr) {
    uint64_t e8 = 0, blk = 0;
    uint32_t key = 0, row = 0, b0 = 0, b4 = 0, b8 = 0, st = 0, dirty = 0, r[4] = {};
    uint8_t fl[5] = {};  // +80E..+812
    Rd(chr, key);
    if (Rd(chr + 0xE8, e8) && e8) Rd(e8 + 0x248, row);
    if (Rd(chr + 0x560, blk) && blk) {
        Rd(blk, b0);
        Rd(blk + 4, b4);
        Rd(blk + 8, b8);
        Rd(blk + 0x804, st);
        Rd(blk + 0x814, dirty);
        for (int i = 0; i < 5; ++i) Rd(blk + 0x80E + i, fl[i]);
        for (int i = 0; i < 4; ++i) Rd(blk + 0xC + 4ull * i, r[i]);
    }
    Log("FormKey APPEAR %s chr=%llX chrId=[chr]>>4=%X F26C4=%X [chr+560]=%llX [[chr+560]+4]=%X [[chr+E8]+248]=%X blk+0=%X blk+8=%X state+804=%u dirty+814=%08X +80E..812=%u%u%u%u%u rec+C[0..3]=%X %X %X %X t=%.3f",
        tag, (unsigned long long)chr, key >> 4, FkBodyId(chr), (unsigned long long)blk, b4, row, b0, b8, st, dirty, fl[0], fl[1], fl[2], fl[3], fl[4],
        r[0], r[1], r[2], r[3], Now());
}
bool FkAppearWrite(uint64_t blk, uint32_t id, int kick, uint32_t id0 = 0) {
    __try {
        if (id0 && !WrU32(blk, id0)) return false;
        if (!WrU32(blk + 4, id) || !WrU32(blk + 0x814, 0x01010101)) return false;
        if (kick == 1) {  // 846B3C's reload request: +810=1, +80F=1, +811/+812=1
            const uint8_t one = 1;
            return WrBytes(blk + 0x810, &one, 1) && WrBytes(blk + 0x80F, &one, 1) && WrBytes(blk + 0x811, &one, 1) && WrBytes(blk + 0x812, &one, 1);
        }
        if (kick == 2) return WrU32(blk + 0x804, 1);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
void FkAppearApply(uint64_t pchr, uint64_t schr) {
    uint64_t blk = 0;
    const uint32_t sb = FkSealBody(schr);
    uint32_t schrKey = 0;
    Rd(schr, schrKey);
    const uint64_t first = g_fkAppSeal.load();
    if (first && first != schr) {
        Log("FormKey APPEAR skip: later seal chr=%llX chrId=%X (first seal chr=%llX already applied)", (unsigned long long)schr, schrKey >> 4, (unsigned long long)first);
        return;
    }
    if (!pchr || !Rd(pchr + 0x560, blk) || !blk) { Log("FormKey APPEAR skip: player has no appearance block [chr+560]"); return; }
    if (!sb || sb == 0xFFFFFFFF) { Log("FormKey APPEAR skip: seal body id [[schr+E8]+248]=%X", sb); return; }
    uint32_t cur = 0;
    Rd(blk + 4, cur);
    if (cur == sb) { Log("FormKey APPEAR skip: player [blk+4] already %X", sb); return; }
    g_fkAppSeal.store(schr);
    uint32_t cur0 = 0;
    Rd(blk, cur0);
    if (g_fkAppBlk != blk) { g_fkAppBlk = blk; g_fkAppOld = cur; g_fkAppOld0 = cur0; }
    const int kick = g_fkAppKick.load();
    const uint32_t id0 = g_fkAppearMode.load() == 3 ? schrKey >> 4 : 0;
    FkAppearLog("player before write", pchr);
    const bool ok = FkAppearWrite(blk, sb, kick, id0);
    g_fkAppNew = sb;
    g_fkAppNew0 = id0;
    if (id0) Log("FormKey APPEAR3 blk+0 %X -> %X (seal chrId) before kick", cur0, id0);
    g_fkAppT = Now();
    g_fkAppStep = 0;
    g_fkAppLastSt = 0xFFFFFFFF;
    Log("FormKey APPEAR WRITE first seal chr=%llX chrId=%X -> player blk=%llX [blk+4] %X -> %X, +814=01010101, kick=%d (%s) ok=%d (restore id %X)",
        (unsigned long long)schr, schrKey >> 4, (unsigned long long)blk, cur, sb, kick,
        kick == 1 ? "+80F/+810/+811/+812=1" : kick == 2 ? "+804=1" : "none", ok, g_fkAppOld);
    FkAppearLog("player after write", pchr);
}
void FkAppearTick(uint64_t pchr) {  // game thread (2E6C34 input hook)
    if (g_fkAppT) {
        const double dt = Now() - g_fkAppT;
        uint64_t blk = 0;
        uint32_t st = 0xFFFFFFFF;
        if (Rd(pchr + 0x560, blk) && blk) Rd(blk + 0x804, st);
        if (st != g_fkAppLastSt) {  // every state change in the first 5 s
            g_fkAppLastSt = st;
            char t[48];
            sprintf_s(t, "player state change +%.3f s", dt);
            FkAppearLog(t, pchr);
        }
        static const double marks[3] = {0.1, 1.0, 3.0};
        static const char* const names[3] = {"player +0.1 s", "player +1 s", "player +3 s"};
        if (g_fkAppStep < 3 && dt >= marks[g_fkAppStep]) FkAppearLog(names[g_fkAppStep++], pchr);
        if (dt > 5.0) g_fkAppT = 0;
    }
    if (g_fkAppRestore.exchange(0) && g_fkAppBlk) {
        const bool ok = FkAppearWrite(g_fkAppBlk, g_fkAppOld, g_fkAppKick.load(), g_fkAppNew0 ? g_fkAppOld0 : 0);
        if (g_fkAppNew0) Log("FormKey APPEAR3 RESTORE blk+0 %X -> %X", g_fkAppNew0, g_fkAppOld0);
        g_fkAppNew0 = 0;
        Log("FormKey APPEAR RESTORE blk=%llX [blk+4] %X -> %X kick=%d ok=%d", (unsigned long long)g_fkAppBlk, g_fkAppNew, g_fkAppOld, g_fkAppKick.load(), ok);
        g_fkAppBlk = 0;
        g_fkAppSeal.store(0);
        g_fkAppT = Now();
        g_fkAppStep = 0;
        g_fkAppLastSt = 0xFFFFFFFF;
        FkAppearLog("player after restore", pchr);
    }
}
uint64_t FkPlayer();
// pc #54739 / cx-pc2 #54695: [Spirit] PartProbe=1 logs every part-id staging F3D78(slot, id, chr, flag) from all 10 call sites in F3478
// (site = return RVA - 5) and every chr-level part apply 2C4450(chr, kind, state+3) from its 8 callers, for every chr (player, seal yokai, ...).
std::atomic<int> g_ppOn{0};
volatile LONG g_ppF3Hits = 0, g_ppC4Hits = 0, g_ppLines = 0;
void* g_ppF3Orig = nullptr;
void* g_ppC4Orig = nullptr;
// pc2 #54828: the seal yokai 5129B stages exactly one real part, kind 0 id 0x40244A, through the generic F35AD loop (all its other slots -1).
// [Spirit] FormSlot0 (pc #54830, needs FormKey=1; installs the F3D78 call-site hooks even with PartProbe=0). While the seal is armed (its chr staged
// a kind-0 id), at F3D78 for the PLAYER chr: 1 = the first kind-0 slot (lowest slot address) gets the seal id, other slots unchanged;
// 2 = the same, plus the other kind-0 slots and kinds 1/2/3/D/E get -1 (hide the human). 0.3 s after the capture every player slot seen gets
// cached [slot+20] = -1 (the game's own reload trigger, FED9E0 skips when id == cached) and the parts are rebuilt once (F3478(chr+9F0,0)).
// Restore: 60 s after the capture, LA end, or pipe `rm spirit formkey slot0 off` - swap off, cached -1 again, rebuild (original ids reload).
// Pipe `rm spirit formkey slot0 <n>` sets the mode (re-arms for the next seal chr).
std::atomic<int> g_fs0Mode{0};
std::atomic<uint32_t> g_fs0Id{0};
std::atomic<int> g_fs0Active{0}, g_fs0Restore{0};
std::atomic<uint64_t> g_fs0CapChr{0}, g_fs0DoneChr{0};
std::atomic<double> g_fs0FreshSec{1.0};  // FormSlot0 capture needs a seal spawn hit this recent (s)
volatile LONG g_fs0Swaps = 0, g_fs0Clears = 0, g_fs0Lines = 0, g_fs0N = 0;
double g_fs0CapT = 0;
uint64_t g_fs0Slot[64];
std::atomic<uint64_t> g_fs0FirstK0{0};
uint64_t g_fs0SlotChr = 0;  // pc #56639: the player chr the noted slots belong to
void Fs0Note(uint64_t slot, uint32_t kind, uint64_t chr) {  // remember every player part slot (for the cached reset); first kind-0 = lowest address
    // inside the player chr block (chr+9F0 parts, e.g. chr+A10); ally #55049: the player also stages slots elsewhere (#33 1447453B0) which the
    // F3478 rebuild never re-stages, and the old global-lowest rule picked that one (0 swaps)
    if (chr != g_fs0SlotChr) { g_fs0SlotChr = chr; g_fs0N = 0; g_fs0FirstK0.store(0); }  // pc #56639: the noted slots belong to one player chr
    const LONG n = g_fs0N;
    for (LONG i = 0; i < n && i < 64; ++i)
        if (g_fs0Slot[i] == slot) return;
    if (n >= 64) return;
    g_fs0Slot[n] = slot;
    InterlockedIncrement(&g_fs0N);
    if (kind == 0 && slot > chr && slot < chr + 0x40000) {
        uint64_t f = g_fs0FirstK0.load();
        while ((!f || slot < f) && !g_fs0FirstK0.compare_exchange_weak(f, slot)) {}
    }
    Log("FormSlot0 player slot #%ld %llX kind=%X%s", n, (unsigned long long)slot, kind, kind == 0 && g_fs0FirstK0.load() == slot ? " (first kind-0 so far)" : "");
}
const char* PpWho(uint64_t chr, uint64_t pl) {
    if (!chr) return "null";
    if (chr == pl) return "PLAYER";
    if (chr == g_fkSealChr.load() || chr == g_fkAppSeal.load() || chr == g_fkMSchr.load()) return "SEAL";
    return "other";
}
void PpLogF3(uint64_t slot, uint32_t id, uint64_t chr, uint64_t r9, uint64_t ret) {
    const LONG n = InterlockedIncrement(&g_ppF3Hits);
    if (InterlockedIncrement(&g_ppLines) > 4000) return;
    const uint64_t pl = FkPlayer();
    uint32_t kind = 0, cached = 0, key = 0;
    Rd(slot, kind);
    Rd(slot + 0x20, cached);
    if (chr) Rd(chr, key);
    Log("PartProbe F3D78 #%ld site=+%llX who=%s chr=%llX chrId=%X slot=%llX kind[slot]=%X cached[slot+20]=%X id=%X flag=%u t=%.3f", n,
        (unsigned long long)(ret - g_base - 5), PpWho(chr, pl), (unsigned long long)chr, key >> 4, (unsigned long long)slot, kind, cached, id,
        (unsigned)(r9 & 0xFF), Now());
}
// pc #54925: [Spirit] SlotWatch=1 - hardware write watch on a staged player kind-0 slot (DR0 = byte [slot+2F8] pending flag, DR1 = dword
// [slot+40] pending id) on every thread for 4 s; the VEH records each writer (RIP after the write + 6 unwound frames). Armed once at boot
// (the first real player kind-0 staging, chrId 0x64 = the normal flow) and once after the FormSlot0 apply. The writer that CLEARS +2F8 = commit.
std::atomic<int> g_swMode{0};
struct SwHit { uint64_t addr, fr[7]; uint32_t v40; uint8_t f2f8; double t; };
SwHit g_swHits[96];
volatile LONG g_swN = 0, g_swBusy = 0;
volatile uint64_t g_swSlot = 0;
PVOID g_swVeh = nullptr;
LONG CALLBACK SwVeh(EXCEPTION_POINTERS* e) {
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP) return EXCEPTION_CONTINUE_SEARCH;
    CONTEXT* c = e->ContextRecord;
    const uint64_t dr6 = c->Dr6, slot = g_swSlot;
    if (!(dr6 & 3)) return EXCEPTION_CONTINUE_SEARCH;
    if (!slot) { c->ContextFlags |= CONTEXT_DEBUG_REGISTERS; c->Dr0 = c->Dr1 = 0; c->Dr7 &= ~(0xFull | (0xFFull << 16)); c->Dr6 = 0; return EXCEPTION_CONTINUE_EXECUTION; }  // human #122102: stray Dr0/Dr1 hit after disarm
    const LONG i = InterlockedIncrement(&g_swN) - 1;
    if (i < 96) {
        SwHit& h = g_swHits[i];
        h.addr = (dr6 & 1) ? slot + 0x2F8 : slot + 0x40;
        h.t = Now();
        Rd(slot + 0x40, h.v40);
        Rd(slot + 0x2F8, h.f2f8);
        for (int f = 0; f < 7; ++f) h.fr[f] = 0;
        CONTEXT k = *c;
        for (int f = 0; f < 7; ++f) {
            h.fr[f] = k.Rip;
            DWORD64 ib = 0;
            PRUNTIME_FUNCTION rf = RtlLookupFunctionEntry(k.Rip, &ib, nullptr);
            if (!rf) {
                uint64_t r = 0;
                if (!Rd(k.Rsp, r)) break;
                k.Rip = r;
                k.Rsp += 8;
            } else {
                PVOID hd = nullptr;
                DWORD64 ef = 0;
                RtlVirtualUnwind(UNW_FLAG_NHANDLER, ib, k.Rip, rf, &k, &hd, &ef, nullptr);
            }
            if (!k.Rip) break;
        }
    }
    c->Dr6 = 0;
    return EXCEPTION_CONTINUE_EXECUTION;
}
int SwSetAll(bool on, uint64_t slot) {
    const codepatch::FreezeGuard freeze;  // a patch writer in another DLL may be suspending threads too
    if (!freeze) return -1;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return -1;
    THREADENTRY32 te{};
    te.dwSize = sizeof(te);
    const DWORD pid = GetCurrentProcessId(), me = GetCurrentThreadId();
    int n = 0;
    for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
        if (te.th32OwnerProcessID != pid || te.th32ThreadID == me) continue;
        HANDLE h = OpenThread(THREAD_GET_CONTEXT | THREAD_SET_CONTEXT | THREAD_SUSPEND_RESUME, FALSE, te.th32ThreadID);
        if (!h) continue;
        if (SuspendThread(h) != (DWORD)-1) {
            CONTEXT c{};
            c.ContextFlags = CONTEXT_DEBUG_REGISTERS;
            if (GetThreadContext(h, &c)) {
                c.Dr7 &= ~0x00FF000Full;
                if (on) {
                    c.Dr0 = slot + 0x2F8;
                    c.Dr1 = slot + 0x40;
                    c.Dr7 |= 1ull | 4ull | (1ull << 16) | (1ull << 20) | (3ull << 22);  // L0 L1; RW0=write LEN0=1 byte; RW1=write LEN1=4 bytes
                } else {
                    c.Dr0 = c.Dr1 = 0;
                }
                if (SetThreadContext(h, &c)) ++n;
            }
            ResumeThread(h);
        }
        CloseHandle(h);
    }
    CloseHandle(snap);
    return n;
}
DWORD WINAPI SwThread(LPVOID tagp) {
    const char* tag = (const char*)tagp;
    const uint64_t slot = g_swSlot;
    Sleep(2);  // let the arming F3D78 call finish its own staging writes
    if (!g_swVeh) g_swVeh = AddVectoredExceptionHandler(1, &SwVeh);
    InterlockedExchange(&g_swN, 0);
    uint32_t v40 = 0;
    uint8_t f = 0;
    Rd(slot + 0x40, v40);
    Rd(slot + 0x2F8, f);
    const int n = SwSetAll(true, slot);
    Log("SlotWatch %s ARMED slot=%llX on %d threads ([slot+2F8]=%u [slot+40]=%X) t=%.3f", tag, (unsigned long long)slot, n, f, v40, Now());
    Sleep(4000);
    const int m = SwSetAll(false, slot);
    const LONG hits = g_swN;
    Log("SlotWatch %s DISARMED (%d threads) hits=%ld", tag, m, hits);
    for (LONG i = 0; i < hits && i < 96; ++i) {
        const SwHit& h = g_swHits[i];
        char fr[256];
        int o = 0;
        fr[0] = 0;
        for (int k = 0; k < 7 && h.fr[k] && o < 200; ++k) {
            const uint64_t a = h.fr[k];
            if (a >= g_base && a < g_base + 0x8000000) o += sprintf_s(fr + o, sizeof(fr) - o, " +%llX", (unsigned long long)(a - g_base));
            else o += sprintf_s(fr + o, sizeof(fr) - o, " %llX", (unsigned long long)a);
        }
        Log("SlotWatch %s hit #%ld write %s -> now +2F8=%u +40=%X t=%.3f rip+stack:%s", tag, i, h.addr == slot + 0x2F8 ? "+2F8" : "+40", h.f2f8, h.v40, h.t, fr);
    }
    g_swSlot = 0;
    InterlockedExchange(&g_swBusy, 0);
    return 0;
}
void SwArm(uint64_t slot, const char* tag) {
    if (!g_swMode.load() || !slot || InterlockedCompareExchange(&g_swBusy, 1, 0) != 0) return;
    g_swSlot = slot;
    HANDLE t = CreateThread(nullptr, 0, &SwThread, (LPVOID)tag, 0, nullptr);
    if (t) CloseHandle(t);
    else { g_swSlot = 0; InterlockedExchange(&g_swBusy, 0); }
}
