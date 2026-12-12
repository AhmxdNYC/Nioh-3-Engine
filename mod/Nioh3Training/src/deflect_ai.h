// deflect_ai.h - ENEMY DEFLECT hook (2026-12-05). BOSSES ONLY, and only on a PATTERN READ (deflect_read.h): the player repeated the same attack 3x in 7 s or ran a loop of 2-5 attacks twice. Built on the TD8 capture: a deflect = the hit lands while the victim is in a guard
// RAISE act (motions 2080-2084, ~12 frames after tapping guard); the game then plays 2090-2094 on the victim and recoil 30006/30002 +
// Ki damage on the attacker, with no Ki loss for the victim (FINDINGS "2026-12-05 13:21 TD8").
// Proactive design: when the PLAYER starts an attack act whose first hit frame F is known (deflect_ai_gen.h, player's own move file),
// LeadFrames before frame F the nearest deflect-capable human enemy in range (its file has raise acts, not staggered, not attacking,
// off cooldown) rolls ChancePct; on success it is turned to face the player and forced into its own raise act. The game's own hit
// handling is then expected to perform a genuine deflect (spark, recoil, Ki). Every attempt is logged and followed for 700 ms:
// "SUCCESS" when the enemy reaches motion 2090-2099, otherwise what it did instead (raise dropped / blocked 2064 / hit reaction).
// [Deflect] Enable 0, ChancePct 50, LeadFrames 4, RangeCm 350, CooldownMs 2500, RaiseIdx 0, PlayerFile 0xC36664C0, Log 1.
// Native 1 (default, the real deflect), WindowFrames 19, Fake 0 (fallback), FakeWindowMs 300, PlayerKiDamage 250, PlayerRecoilAct 0x2723, PlayerMotionMin/Max 2000/4999, DeflectIdx -1.
// Console: da <on|chance|lead|range|cd|raise|log|native|win|fake|fakewin|kidmg|recoil|dvar|mmin|mmax|ev|evtest|evlearn|evlead|evback|reset> <v>.
// 2026-12-08 PERFECT EVADE (evade_ai.h, user design): a human boss on a NINJA-weapon move file (no raise acts: ninja sword, dual ninja swords, hatchets, talons,
// kusarigama, splitstaves, tonfas) answers the same pattern read with a last-moment DODGE (his own dodge act, no Ki) instead of a deflect. [Evade] Enable 1, LeadFrames 6, BackPct 60.
#ifndef DEFLECT_AI_H
#define DEFLECT_AI_H
#include "deflect_ai_gen.h"
#include "deflect_read.h"
#include "evade_ai.h"   // ninja-weapon files: perfect evade instead of the (soft) deflect
#include "squad_rules_data_gen.h"   // kSqFlags / SQF_HUMAN (all-humans deflect)
#include "force_lock.h"   // FrcClaim - deflect is the top of the force priority order (2026-12-07); it claims, never checks FrcOwned

// ---- pure logic (unit-tested in tests/deflect_ai_test.c) ---------------------------------------------------------------------------
#include "deflect_soft_gen.h"
static const DaSoftRow* DaSoftRowOf(uint32_t file) { for (int i = 0; i < DA_NSOFT; ++i) if (kDaSoft[i].file == file) return &kDaSoft[i]; return 0; }
static uint32_t DaSoftAct(uint32_t file) { for (int i = 0; i < DA_NSOFT; ++i) if (kDaSoft[i].file == file) return kDaSoft[i].act; return 0; }
static int DaFindRaiseRow(uint32_t file) { for (int i = 0; i < DA_NRAISE; ++i) if (kDaRaise[i].file == file) return i; return -1; }
// raise act of a file for variant idx (0..4 = motion 2080..2084); falls back to the first non-zero variant; 0 = file cannot deflect
static uint32_t DaRaiseAct(uint32_t file, int idx) {
    const int r = DaFindRaiseRow(file); if (r < 0) return DaSoftAct(file);   // 2026-12-07: ordinary soldiers only have a guard start (2061): soft (fake) deflect
    if (idx >= 0 && idx < 5 && kDaRaise[r].raise[idx]) return kDaRaise[r].raise[idx];
    for (int i = 0; i < 5; ++i) if (kDaRaise[r].raise[i]) return kDaRaise[r].raise[i];
    return 0;
}
// first hit frame of (file, act); -1 if not an attack with a known hit frame (binary search, table sorted by file then act)
static inline int DaFirstHit(uint32_t file, uint32_t act) {
    int lo = 0, hi = DA_NATK - 1;
    while (lo <= hi) {
        const int m = (lo + hi) / 2; const DaAtkRow* e = &kDaAtk[m];
        if (e->file == file && e->act == act) return e->fh;
        if (e->file < file || (e->file == file && e->act < act)) lo = m + 1; else hi = m - 1;
    }
    return -1;
}
// same, but only if the LIVE motion matches the table's motion (2026-12-05 replay: the player's act 0x62AA is a dodge, motion 2020, while
// the enemy katana file has 0x62AA = attack motion 1110; act ids are not identical between the player and the enemy files)
static int DaFirstHitM(uint32_t file, uint32_t act, unsigned motion) {
    int lo = 0, hi = DA_NATK - 1;
    while (lo <= hi) {
        const int m = (lo + hi) / 2; const DaAtkRow* e = &kDaAtk[m];
        if (e->file == file && e->act == act) return e->mo == motion ? e->fh : -1;
        if (e->file < file || (e->file == file && e->act < act)) lo = m + 1; else hi = m - 1;
    }
    return -1;
}
// ms after the attack act started at which the raise must be forced (frames at 60 fps); never negative
static int DaDueMs(int firstHitFrame, int leadFrames) { const int f = firstHitFrame - leadFrames; return f <= 0 ? 0 : (f * 1000 + 59) / 60; }
// motion classes on the defender side
static int DaIsDeflectMotion(unsigned mo) { return mo >= 2090 && mo <= 2099; }
static int DaIsRaiseMotion(unsigned mo) { return mo >= 2080 && mo <= 2084; }
// can this enemy start a guard now? not in a hit reaction / knockdown (motion >= 30000), not already guarding / deflecting, not attacking
static int DaCanGuard(unsigned mo, int enemyActIsAttack) { return mo < 30000 && !DaIsRaiseMotion(mo) && !DaIsDeflectMotion(mo) && !(mo >= 2060 && mo <= 2069) && !enemyActIsAttack; }
// LOCKDOWN (user 2026-12-07, TDR1/TDR3 FEEL): with a confirmed pattern read the boss must answer the repeated move even while he is mid-attack
// or in his own plain guard stance (2060-2062) - the log showed 'busy (his motion 3300 / 2061)' skipping most repeats, and 2061 is exactly the
// 'regular block' TDR3 reported. Still never interrupts a hit reaction (>= 30000), a raise / deflect already running, or a guard-hit (2063-2069).
static int DaCanGuardIntr(unsigned mo) { return mo < 30000 && !DaIsRaiseMotion(mo) && !DaIsDeflectMotion(mo) && !(mo >= 2063 && mo <= 2069); }
static int g_da_intr = 1;   // [Deflect] InterruptBusy / console 'da intr'
// FAKE deflect (2026-12-05 TDF1-4: a forced raise HELD until the hit, 19/19 times, but the game always played a plain block 2064:
// the native deflect needs more than the act, e.g. a guard-input timestamp the AI never sets). So when the watched enemy goes from
// our forced raise straight into a guard-hit motion (2063-2065) within FakeWindowMs, we turn the block into a deflect ourselves.
static int DaIsGuardHitMotion(unsigned mo) { return mo >= 2063 && mo <= 2065; }
static uint32_t DaDeflectActOf(uint32_t raiseAct) { return raiseAct ? raiseAct + 5u : 0u; }   // 0x639A..0x639E -> 0x639F..0x63A3 (motion 2080+i -> 2090+i), same in every 0x03F5 family
static int DaShouldFake(unsigned prevMo, unsigned mo, unsigned long long msSinceForce, int windowMs) { return DaIsRaiseMotion(prevMo) && DaIsGuardHitMotion(mo) && msSinceForce <= (unsigned long long)windowMs; }
static float DaKiAfter(float ki, int dmg) { const float k = ki - (float)dmg; return k < 0.0f ? 0.0f : k; }   // never push the player below 0 (no fake guard break)
// which player moves may trigger an enemy deflect: only normal stance attacks (motion 2000-4999). 2026-12-05 13:53: forcing the raise
// against a low-stance katana MARTIAL ART (act 0x6309, motion 5110, 2 hits) crashed the game inside its hit code (Nioh3.exe+0x482FD,
// read of 0x0, worker thread) 0-200 ms after the force. Martial arts (5xxx), skills and anything else are never answered.
static int DaPlayerMoveAllowed(unsigned mo, int minMo, int maxMo) { return (int)mo >= minMo && (int)mo <= maxMo; }
// deflect act for the fake: variant idx 0..4 = motion 2090..2094 of the file's raise family (raise[0] + 5 + idx); idx < 0 = the one
// matching the forced raise (raise + 5). 2026-12-05 user: the 2090 deflect slides the enemy forward a little (unnatural).
static uint32_t DaDeflectVariant(uint32_t file, uint32_t raiseAct, int idx) {
    const int r = DaFindRaiseRow(file);
    if (idx < 0 || idx > 4 || r < 0 || !kDaRaise[r].raise[0]) return DaDeflectActOf(raiseAct);
    return (uint32_t)kDaRaise[r].raise[0] + 5u + (uint32_t)idx;
}
// NATIVE deflect window (2026-12-05 TDS1 snapshot diff, TDP1 5/5 real deflects): the guard-button path sets two floats in the action
// controller, ctrl+0xEC0 = frames since the guard press (1 at the raise, -1 = off) and ctrl+0xEC4 = frames left (19 at the raise; the two
// always add up to 20). MV_FORCE never sets them; writing them right after the forced raise makes the game run its own deflect.
enum { DA_WIN_ELAPSED = 0xEC0, DA_WIN_LEFT = 0xEC4 };
static void DaWindowValues(int frames, float* elapsed, float* left) { *elapsed = 1.0f; *left = (float)(frames < 1 ? 1 : frames); }
// why an attack got no answer (for the log): the reason of the nearest enemy
enum { DA_WHY_NONE, DA_WHY_RANGE, DA_WHY_FILE, DA_WHY_BUSY, DA_WHY_HIT, DA_WHY_CD, DA_WHY_NOTBOSS };
static const char* DaWhyName(int w) { return w == DA_WHY_RANGE ? "out of range" : w == DA_WHY_FILE ? "his move file cannot deflect" : w == DA_WHY_BUSY ? "busy (his own attack / guard)" : w == DA_WHY_HIT ? "staggered (hit reaction)" : w == DA_WHY_CD ? "deflect cooldown" : w == DA_WHY_NOTBOSS ? "not a boss (only bosses deflect)" : "no enemy"; }
// roll: r in 0..99
static int DaRoll(uint32_t r, int chancePct) { return (int)(r % 100u) < chancePct; }

#ifndef RX_PURE_ONLY
static int g_da_mmin = 2000, g_da_mmax = 4999, g_da_dvar = -1;
static int g_da_native = 1, g_da_winframes = 19, g_da_follow = 2000;
// pattern read (deflect_read.h) + boss-only gate (user 2026-12-05: "reserved for bosses", "identifiable evidence of pattern recognition")
static int g_da_read = 1, g_da_bossonly = 1, g_da_obs = 800; static DrCfg g_da_rc = { 3, 7000, 10000, 5 }; static DrHist g_da_hist;
static volatile LONG g_da_n_read, g_da_n_noread;
static uint32_t g_da_bossh[32]; static int g_da_nbossh;
static void DaRegBoss(uint32_t h) { if (!h) return; for (int i = 0; i < 32; ++i) if (g_da_bossh[i] == h) return; g_da_bossh[g_da_nbossh++ & 31] = h; }   // elite.h: every elite (barless human boss) spawn
// 2026-12-08: a mod-spawned elite with a known ninja-weapon file is pinned to it (handle -> file): RxFileOf can read Ogin as the common human file (95A50CA1) half of the time
static struct { uint32_t h; uint32_t file; } g_da_evpin[8]; static int g_da_nevpin;
static void DaRegEvFile(uint32_t h, const char* name) { const uint32_t f = EvEliteFile(name); if (!h || !f) return; g_da_evpin[g_da_nevpin++ & 7].h = h; g_da_evpin[(g_da_nevpin - 1) & 7].file = f; }
static uint32_t DaEvPinned(uint64_t c) { for (int i = 0; i < 8; ++i) if (g_da_evpin[i].h && ActorByHandle(g_da_evpin[i].h) == c) return g_da_evpin[i].file; return 0; }
static int DaIsHuman(uint64_t c) { const uint64_t ct = RxCtrl(c), rw = ct ? RxRow(ct) : 0; if (!rw) return 0; const int f = RxFileOf(c, rw, GetTickCount()); return f >= 0 && f < RX_NFILES && (kSqFlags[f] & SQF_HUMAN) != 0; }
static int DaIsBoss(uint64_t c) { if (RxHasBossBar(c)) return 1; for (int i = 0; i < 32; ++i) if (g_da_bossh[i] && ActorByHandle(g_da_bossh[i]) == c) return 1; return 0; }
static int DaEligible(uint64_t c) { return DaIsBoss(c) || (!g_da_bossonly && DaIsHuman(c)); }   // 2026-12-07: BossesOnly 0 = every human (plus bosses) reads and punishes repeated moves
static int DaBossNear(uint64_t me, int cm) {
    uint64_t list[RX_LIST_GUARD]; const int n = RxList(list, RX_LIST_GUARD);
    for (int i = 0; i < n; ++i) { const uint64_t c = list[i]; if (!RxAliveEnemy(c, me)) continue; const int d = RxDist(c, me); if (d >= 0 && d <= cm && DaEligible(c)) return 1; }
    return 0;
}
static void DaReadText(const DrRead* rd, char* o, size_t n) {
    if (rd->kind == DR_REPEAT) { snprintf(o, n, "REPEAT: act 0x%X started %d times in the last %.1f s", rd->acts[0], rd->count, rd->spanMs / 1000.0f); return; }
    if (rd->kind == DR_ROTATION) { int k = snprintf(o, n, "ROTATION of %d: [", rd->cycle); for (int i = 0; i < rd->cycle && k < (int)n; ++i) k += snprintf(o + k, n - k, i ? " 0x%X" : "0x%X", rd->acts[i]); if (k < (int)n) snprintf(o + k, n - k, "] seen twice in %.1f s", rd->spanMs / 1000.0f); return; }
    snprintf(o, n, "none");
}
static int g_da_softhit = 165;
// g_ev_defhit: first-hit frame ASSUMED for a player attack act whose file has no hit-frame data (ninja weapons); only the perfect evade uses it, never the deflect
static int g_ev_on = 1, g_ev_lead = 6, g_ev_back = 60, g_ev_defhit = 16; static volatile LONG g_ev_n_try, g_ev_n_ok, g_ev_n_miss;   // [Evade] Enable / LeadFrames / BackPct
static int g_da_fake = 0, g_da_fakewin = 300, g_da_kidmg = 500, g_da_recoil = 0x2723;
static int g_da_on, g_da_chance = 100, g_da_lead = 4, g_da_range = 350, g_da_cd = 0, g_da_raise = 0, g_da_log = 1, g_da_nlog;
static uint32_t g_da_pfile = 0xC36664C0u, g_da_rng = 0x5EED1234u;
static struct { uint32_t act; ULONGLONG t0; int fh, fired, guess; uint32_t file; uint16_t mo; DrRead rd; } g_da_p;   // the player's current act
static struct { uint64_t chr; ULONGLONG t; } g_da_cd_tab[16];
static struct { uint64_t chr; ULONGLONG t; uint32_t raise, lastAct; int stage, sawRaise, soft; uint16_t lastMo; float kiBefore; uint32_t file; ULONGLONG tOk; uint32_t pAct; float kiP0, kiE0; int ev; } g_da_w;   // the attempt being watched
static volatile LONG g_da_n_skip, g_da_n_native, g_da_n_fake, g_da_n_try, g_da_n_roll_no, g_da_n_force, g_da_n_ok, g_da_n_miss, g_da_n_nofile, g_da_n_fault;
static void DaLog(const char* fmt, ...) { if (!g_da_log || g_da_nlog >= 1500) return; ++g_da_nlog; char m[400]; va_list ap; va_start(ap, fmt); vsnprintf(m, sizeof m, fmt, ap); va_end(ap); Log("DEFLECT ai: %s", m); }
static void DaLoadIni(const char* ini) {
    g_da_on = GetPrivateProfileIntA("Deflect", "Enable", 0, ini) != 0; g_da_log = GetPrivateProfileIntA("Deflect", "Log", 1, ini) != 0;
    g_da_chance = EcClamp((int)GetPrivateProfileIntA("Deflect", "ChancePct", 100, ini), 0, 100);
    g_da_read = GetPrivateProfileIntA("Deflect", "PatternRead", 1, ini) != 0; g_da_bossonly = GetPrivateProfileIntA("Deflect", "BossesOnly", 1, ini) != 0;
    g_da_obs = EcClamp((int)GetPrivateProfileIntA("Deflect", "ObserveCm", 800, ini), 100, 3000);
    g_da_rc.repeatMin = EcClamp((int)GetPrivateProfileIntA("Deflect", "RepeatMin", 3, ini), 1, 10); g_da_rc.repeatWinMs = EcClamp((int)GetPrivateProfileIntA("Deflect", "RepeatWindowMs", 7000, ini), 1000, 30000);
    g_da_rc.rotWinMs = EcClamp((int)GetPrivateProfileIntA("Deflect", "RotationWindowMs", 10000, ini), 1000, 30000); g_da_rc.maxCycle = EcClamp((int)GetPrivateProfileIntA("Deflect", "MaxCycle", 5, ini), 0, DR_MAXCYC);
    g_da_lead = EcClamp((int)GetPrivateProfileIntA("Deflect", "LeadFrames", 4, ini), 0, 12);
    g_da_range = EcClamp((int)GetPrivateProfileIntA("Deflect", "RangeCm", 350, ini), 100, 1500);
    g_da_cd = EcClamp((int)GetPrivateProfileIntA("Deflect", "CooldownMs", 0, ini), 0, 30000); g_da_intr = GetPrivateProfileIntA("Deflect", "InterruptBusy", 1, ini) != 0;
    g_da_raise = EcClamp((int)GetPrivateProfileIntA("Deflect", "RaiseIdx", 0, ini), 0, 4);
    g_da_pfile = (uint32_t)GetPrivateProfileIntA("Deflect", "PlayerFile", (int)0xC36664C0u, ini);
    g_da_follow = EcClamp((int)GetPrivateProfileIntA("Deflect", "FollowMs", 2000, ini), 0, 10000);
    g_da_native = GetPrivateProfileIntA("Deflect", "Native", 1, ini) != 0; g_da_winframes = EcClamp((int)GetPrivateProfileIntA("Deflect", "WindowFrames", 19, ini), 1, 60);
    g_da_fake = GetPrivateProfileIntA("Deflect", "Fake", 0, ini) != 0; g_da_fakewin = EcClamp((int)GetPrivateProfileIntA("Deflect", "FakeWindowMs", 300, ini), 50, 1000);
    g_da_kidmg = EcClamp((int)GetPrivateProfileIntA("Deflect", "PlayerKiDamage", 500, ini), 0, 2000); g_da_recoil = (int)GetPrivateProfileIntA("Deflect", "PlayerRecoilAct", 0x2723, ini);
    g_da_mmin = (int)GetPrivateProfileIntA("Deflect", "PlayerMotionMin", 2000, ini); g_da_mmax = (int)GetPrivateProfileIntA("Deflect", "PlayerMotionMax", 4999, ini);
    g_da_dvar = (int)GetPrivateProfileIntA("Deflect", "DeflectIdx", -1, ini); if (g_da_dvar < -1 || g_da_dvar > 4) g_da_dvar = -1;
    Log("DEFLECT ai ini: Enable %d, chance %d%%, lead %d frames, range %d cm, cooldown %d ms, raise variant %d (motion %d), fallback player file %08X; %d deflect-capable files, %d attack hit frames",
        g_da_on, g_da_chance, g_da_lead, g_da_range, g_da_cd, g_da_raise, 2080 + g_da_raise, g_da_pfile, DA_NRAISE, DA_NATK);
    Log("DEFLECT ai ini: PatternRead %d (repeat %d in %d ms, rotation of 2..%d seen twice in %d ms, evidence only while a boss is within %d cm), BossesOnly %d", g_da_read, g_da_rc.repeatMin, g_da_rc.repeatWinMs, g_da_rc.maxCycle, g_da_rc.rotWinMs, g_da_obs, g_da_bossonly);
    g_ev_on = GetPrivateProfileIntA("Evade", "Enable", 1, ini) != 0; g_ev_lead = EcClamp((int)GetPrivateProfileIntA("Evade", "LeadFrames", 6, ini), 0, 15); g_ev_back = EcClamp((int)GetPrivateProfileIntA("Evade", "BackPct", 60, ini), 0, 100); g_ev_defhit = EcClamp((int)GetPrivateProfileIntA("Evade", "DefaultHitFrame", 16, ini), 0, 60);
    Log("EVADE ai ini: Enable %d (ninja-weapon files: %d, dodge acts from the move sheet), lead %d frames (the hit lands that far into the dodge), back dodge %d%% (else a side dodge); same pattern read / range / cooldown / chance as [Deflect]", g_ev_on, EV_NFILES, g_ev_lead, g_ev_back);
    Log("DEFLECT ai ini: Native %d (writes the game's deflect window ctrl+0x%X = 1 / +0x%X = %d frames on the forced raise)", g_da_native, DA_WIN_ELAPSED, DA_WIN_LEFT, g_da_winframes);
    Log("DEFLECT ai ini: Fake %d (window %d ms), player Ki damage %d, player recoil act 0x%X (0 = none), answers player motions %d..%d only, deflect variant %d (-1 = match raise)", g_da_fake, g_da_fakewin, g_da_kidmg, g_da_recoil, g_da_mmin, g_da_mmax, g_da_dvar);
}
static int DaOnCooldown(uint64_t c, ULONGLONG now) { for (int i = 0; i < 16; ++i) if (g_da_cd_tab[i].chr == c && now - g_da_cd_tab[i].t < (ULONGLONG)g_da_cd) return 1; return 0; }
static void DaSetCooldown(uint64_t c, ULONGLONG now) { int o = 0; for (int i = 0; i < 16; ++i) { if (g_da_cd_tab[i].chr == c) { o = i; break; } if (g_da_cd_tab[i].t < g_da_cd_tab[o].t) o = i; } g_da_cd_tab[o].chr = c; g_da_cd_tab[o].t = now; }
static __attribute__((noinline)) int DaWrWindow(uint64_t c, int frames) {
    const uint64_t ctrl = RxCtrl(c); if (!ctrl) return 0; float e, l; DaWindowValues(frames, &e, &l);
    __try { *(volatile float*)(ctrl + DA_WIN_ELAPSED) = e; *(volatile float*)(ctrl + DA_WIN_LEFT) = l; return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static __attribute__((noinline)) int DaWrKi(uint64_t c, float v) { uint64_t st = 0; if (!c || !Rd64(c + 0x3A0, &st) || !st) return 0; __try { *(volatile float*)(st + 0xAC) = v; return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
// turn the block that just landed on our forced raise into a deflect: enemy deflect act (raise + 5), enemy keeps the Ki it had before
// the block, the player loses PlayerKiDamage Ki and (PlayerRecoilAct != 0) is forced into the recoil reaction (0x2723 = motion 30006, GUESS
// from the player's reaction ids 0x271F = 30002 .. 0x2725 = 30008)
static uint64_t g_da_kr_chr; static ULONGLONG g_da_kr_until; static float g_da_kr_ki;   // soft deflect: keep restoring the enemy Ki while the real hit lands on his guard-hit act
static void DaFake(ULONGLONG now) {
    const uint64_t me = PlayerChar(); static unsigned softRot; const DaSoftRow* sr = g_da_w.soft ? DaSoftRowOf(g_da_w.file) : 0;
    const uint32_t dact = g_da_w.soft ? (sr && sr->hit[0] ? sr->hit[softRot++ % 3u] : 0u) : DaDeflectVariant(g_da_w.file, g_da_w.raise, g_da_dvar);   // soft: no deflect animation exists: play one of his GUARD-HIT acts (a visible block)
    const int okE = dact ? FkForce(g_da_w.chr, dact) : g_da_w.soft;
    const float kiE = PrKi(g_da_w.chr); const int okKe = g_da_w.kiBefore > 0.0f && kiE < g_da_w.kiBefore ? DaWrKi(g_da_w.chr, g_da_w.kiBefore) : 0;
    const float kiP = PrKi(me), kiP2 = DaKiAfter(kiP, g_da_kidmg); const int okKp = me && kiP >= 0.0f && g_da_kidmg ? DaWrKi(me, kiP2) : 0;
    const int okR = me && g_da_recoil ? FkForce(me, (uint32_t)g_da_recoil) : 0;
    if (g_da_w.soft && g_da_w.kiBefore > 0.0f) { g_da_kr_chr = g_da_w.chr; g_da_kr_ki = g_da_w.kiBefore; g_da_kr_until = now + 600; }
    InterlockedIncrement(&g_da_n_fake); if (!okE) InterlockedIncrement(&g_da_n_fault);
    DaLog("FAKE deflect at +%llu ms: enemy %p forced deflect act 0x%X%s, enemy Ki %.0f -> %.0f%s, player Ki %.0f -> %.0f%s, player recoil 0x%X%s",
        (unsigned long long)(now - g_da_w.t), (void*)g_da_w.chr, dact, okE ? "" : " FAILED", kiE, okKe ? g_da_w.kiBefore : kiE, okKe ? "" : " (kept)",
        kiP, okKp ? kiP2 : kiP, okKp ? "" : " (unchanged)", (unsigned)g_da_recoil, g_da_recoil ? (okR ? " forced" : " FAILED") : " (off)");
}
// follow the forced enemy for 700 ms and say what happened
// after a real deflect: keep logging what the enemy AND the player do for FollowMs (user 2026-12-05: "we just want to see what the ai does after")
static void DaFollow(ULONGLONG now) {
    const uint64_t me = PlayerChar(); const uint64_t pc = me ? RxCtrl(me) : 0; const uint32_t pa = pc ? ActIdOf(pc) : 0xFFFFFFFFu;
    if (pa != g_da_w.pAct && pa != 0xFFFFFFFFu) { uint16_t pmo = 0; const uint64_t prow = RxRow(pc); if (prow) RxRd16(prow + 0x20, &pmo); DaLog("  after %s +%llu ms: PLAYER act 0x%X motion %u (%s) | player Ki %.0f", g_da_w.ev ? "evade" : "deflect", (unsigned long long)(now - g_da_w.tOk), pa, pmo, PrKind(pmo), PrKi(me)); g_da_w.pAct = pa; }
    const uint64_t ctrl = RxCtrl(g_da_w.chr), row = ctrl ? RxRow(ctrl) : 0; uint16_t id = 0, mo = 0;
    if (row && RxRd16(row + 0x0C, &id) && id != g_da_w.lastAct) {
        RxRd16(row + 0x20, &mo); const int atk = g_da_w.file ? DaFirstHitM(g_da_w.file, id, mo) : -1;
        DaLog("  after %s +%llu ms: ENEMY act 0x%X motion %u (%s)%s | enemy Ki %.0f", g_da_w.ev ? "evade" : "deflect", (unsigned long long)(now - g_da_w.tOk), id, mo, PrKind(mo), atk >= 0 ? " = ATTACK (counter?)" : "", PrKi(g_da_w.chr));
        g_da_w.lastAct = id;
    }
    if (now - g_da_w.tOk > (ULONGLONG)g_da_follow) {
        DaLog("after %s: summary over %d ms: enemy Ki %.0f -> %.0f, player Ki %.0f -> %.0f", g_da_w.ev ? "evade" : "deflect", g_da_follow, g_da_w.kiE0, PrKi(g_da_w.chr), g_da_w.kiP0, PrKi(me));
        g_da_w.stage = 0;
    }
}
static void DaWatch(ULONGLONG now) {
    if (!g_da_w.stage) return;
    if (g_da_w.stage == 2) { DaFollow(now); return; }
    const uint64_t ctrl = RxCtrl(g_da_w.chr), row = ctrl ? RxRow(ctrl) : 0; uint16_t id = 0, mo = 0;
    if (row && RxRd16(row + 0x0C, &id)) {
        RxRd16(row + 0x20, &mo);
        if (id != g_da_w.lastAct) {
            DaLog("  +%llu ms enemy %p act 0x%X -> 0x%X motion %u (%s) | enemy Ki %.0f, player Ki %.0f", (unsigned long long)(now - g_da_w.t), (void*)g_da_w.chr, g_da_w.lastAct, id, mo, PrKind(mo), PrKi(g_da_w.chr), PrKi(PlayerChar()));
            const uint16_t prevMo = g_da_w.lastMo; g_da_w.lastAct = id; g_da_w.lastMo = mo;
            if (DaIsRaiseMotion(mo)) g_da_w.sawRaise = 1;
            if (!g_da_w.ev && (g_da_fake || g_da_w.soft) && DaShouldFake(g_da_w.soft && prevMo == 2061 ? 2080u : prevMo, mo, now - g_da_w.t, g_da_fakewin)) { DaFake(now); g_da_w.stage = 0; return; }
            if (g_da_w.ev && EvIsDodgeMotion(mo)) { InterlockedIncrement(&g_ev_n_ok); DaLog("EVADE: enemy %p is dodging (act 0x%X motion %u) %llu ms after the dodge was forced | enemy Ki %.0f", (void*)g_da_w.chr, id, mo, (unsigned long long)(now - g_da_w.t), PrKi(g_da_w.chr));
                if (g_da_follow > 0) { g_da_w.stage = 2; g_da_w.tOk = now; g_da_w.pAct = 0xFFFFFFFFu; g_da_w.kiE0 = PrKi(g_da_w.chr); g_da_w.kiP0 = PrKi(PlayerChar()); } else g_da_w.stage = 0;
                return; }
            if (!g_da_w.ev && DaIsDeflectMotion(mo)) { InterlockedIncrement(&g_da_n_ok); DaLog("SUCCESS: enemy %p deflected (motion %u) %llu ms after the raise was forced", (void*)g_da_w.chr, mo, (unsigned long long)(now - g_da_w.t));
                if (g_da_follow > 0) { g_da_w.stage = 2; g_da_w.tOk = now; g_da_w.pAct = 0xFFFFFFFFu; g_da_w.kiE0 = PrKi(g_da_w.chr); g_da_w.kiP0 = PrKi(PlayerChar()); } else g_da_w.stage = 0;
                return; }
        }
    }
    if (g_da_w.soft && !g_da_w.ev) {   // SCRIPTED soft deflect (user 21:18: the engine guard hit never came, the guard start lasts 1 frame): hold the guard, then at the hit time play a guard-HIT act + recoil + Ki loss
        const DaSoftRow* sr = DaSoftRowOf(g_da_w.file); const uint32_t hold = sr && sr->hold ? sr->hold : g_da_w.raise;
        if (now - g_da_w.t >= (ULONGLONG)g_da_softhit) { DaFake(now); g_da_w.stage = 0; return; }
        if (g_da_w.lastAct != hold) FkForce(g_da_w.chr, hold);
        return;
    }
    if (g_da_w.ev && now - g_da_w.t > 700) { InterlockedIncrement(&g_ev_n_miss); DaLog("no evade: enemy %p ended in act 0x%X (the dodge act never started)", (void*)g_da_w.chr, g_da_w.lastAct); g_da_w.stage = 0; return; }
    if (now - g_da_w.t > 700) { InterlockedIncrement(&g_da_n_miss); DaLog("no deflect: enemy %p ended in act 0x%X (raise %s)", (void*)g_da_w.chr, g_da_w.lastAct, g_da_w.sawRaise || g_da_w.soft ? "was seen" : "never showed"); g_da_w.stage = 0; }
}
// 2026-12-08 boss -> move file log: once per boss actor, which AI move file (hex key) it runs and what the mod treats it as (deflect / evade / none),
// so the ninja-sword / dual-ninja-sword / talon files can be named from the log (evade_acts_gen.h NINJA list).
static void DaLogBossFiles(DWORD now32) {
    static ULONGLONG nextT; static uint64_t seen[64]; static int ns; const ULONGLONG now = now32; if (now < nextT) return; nextT = now + 1000;
    const uint64_t me = PlayerChar(); if (!me) return;
    uint64_t list[RX_LIST_GUARD]; const int n = RxList(list, RX_LIST_GUARD);
    for (int i = 0; i < n; ++i) {
        const uint64_t c = list[i]; if (!RxAliveEnemy(c, me) || !DaEligible(c)) continue;
        int dup = 0; for (int k = 0; k < ns && k < 64; ++k) if (seen[k] == c) { dup = 1; break; } if (dup) continue;
        const uint64_t ct = RxCtrl(c), rw = ct ? RxRow(ct) : 0; if (!rw) continue;
        const int f = RxFileOf(c, rw, now32); if (f < 0 || f >= RX_NFILES) continue;
        const uint32_t fk = kRxFileKey[f]; seen[ns++ & 63] = c;
        DaLog("boss %p runs move file %08X: %s", (void*)c, fk, DaFindRaiseRow(fk) >= 0 ? "samurai weapon (native deflect)" : EvHasDodge(fk) ? "ninja weapon (perfect evade)" : DaSoftAct(fk) ? "scripted soft deflect only" : "no deflect / evade act (weapon unidentified)");
    }
}
// learns a ninja-weapon boss's own dodge acts (evade_ai.h EvLearn, only with "da evlearn 1"): any eligible boss without raise acts / table row
static void DaLearnDodges(DWORD now32) {
    if (!g_ev_learn) return; const uint64_t me = PlayerChar(); if (!me) return;
    uint64_t list[RX_LIST_GUARD]; const int n = RxList(list, RX_LIST_GUARD);
    for (int i = 0; i < n; ++i) {
        const uint64_t c = list[i]; if (!RxAliveEnemy(c, me) || !DaEligible(c)) continue;
        const uint64_t ct = RxCtrl(c), rw = ct ? RxRow(ct) : 0; if (!rw) continue;
        const int f = RxFileOf(c, rw, now32); if (f < 0 || f >= RX_NFILES) continue; uint32_t fk = kRxFileKey[f]; { const uint32_t pf = DaEvPinned(c); if (pf) fk = pf; }
        if (DaFindRaiseRow(fk) >= 0 || EvFindRow(fk) >= 0) continue;
        uint16_t mo = 0; RxRd16(rw + 0x20, &mo); const uint32_t act = ActIdOf(ct);
        if (act != 0xFFFFFFFFu && EvLearn(fk, mo, act)) DaLog("evade learn: boss %p file %08X own dodge act 0x%X motion %u -> used for its perfect evade", (void*)c, fk, act, (unsigned)mo);
    }
}
static __attribute__((noinline)) void DaTick(void) {
    const ULONGLONG now = GetTickCount64(); const DWORD now32 = (DWORD)now;
    DsTick(now);   // native-deflect snapshot probe (deflect_snap.h; idle unless 'ds on' / 'dp')
    if (!g_da_on) return;
    DaWatch(now); DaLogBossFiles(now32); DaLearnDodges(now32);
    if (g_da_kr_until && now < g_da_kr_until) { const float k = PrKi(g_da_kr_chr); if (k >= 0.0f && k < g_da_kr_ki) DaWrKi(g_da_kr_chr, g_da_kr_ki); } else g_da_kr_until = 0;   // user 21:36: the enemy still lost Ki from the hit
    const uint64_t me = PlayerChar(); if (!me) return;
    const uint64_t pc = RxCtrl(me); if (!pc) return;
    const uint32_t a = ActIdOf(pc); if (a == 0xFFFFFFFFu) return;
    if (a != g_da_p.act) {   // the player started a new act: is it an attack with a known first hit frame?
        const uint64_t prow = RxRow(pc); const int f = prow ? RxFileOf(me, prow, now32) : -1;
        uint16_t pmo = 0; if (prow) RxRd16(prow + 0x20, &pmo);
        uint32_t file = f >= 0 ? kRxFileKey[f] : 0; int fh = file ? DaFirstHitM(file, a, pmo) : -1;
        if (fh < 0 && file != g_da_pfile) { const int fb = DaFirstHitM(g_da_pfile, a, pmo); if (fb >= 0) { fh = fb; file = g_da_pfile; } }
        int guess = 0;   // 2026-12-08: a ninja-weapon player attack (e.g. act 0x61D2 motion 2100) has no hit-frame data: assume a typical first hit so the evade can still be timed
        if (fh < 0 && g_ev_on && g_ev_defhit > 0 && (int)pmo >= 2100 && (int)pmo < 5000 && DaPlayerMoveAllowed(pmo, g_da_mmin, g_da_mmax)) { fh = g_ev_defhit; guess = 1; }
        DrRead rd; memset(&rd, 0, sizeof rd);
        if (fh >= 0 && g_da_read) {   // an attack: read it against the evidence, then add it to the evidence (only while a boss watches)
            if (DaBossNear(me, g_da_obs)) {
                rd = DrCheck(&g_da_hist, a, now32, &g_da_rc); DrPush(&g_da_hist, a, now32);
                if (rd.kind) { char ev[200]; DaReadText(&rd, ev, sizeof ev); InterlockedIncrement(&g_da_n_read); DaLog("PATTERN READ on player act 0x%X: %s", a, ev); }
                else InterlockedIncrement(&g_da_n_noread);
            }
            if (!rd.kind) fh = -1;   // not read -> never answered
        }
        if (fh >= 0 && !DaPlayerMoveAllowed(pmo, g_da_mmin, g_da_mmax)) { DaLog("player act 0x%X motion %u is not a plain stance attack (%d..%d): ignored (martial arts / skills never answered)", a, pmo, g_da_mmin, g_da_mmax); fh = -1; }
        g_da_p.act = a; g_da_p.t0 = now; g_da_p.fh = fh; g_da_p.fired = 0; g_da_p.guess = guess; g_da_p.file = file; g_da_p.mo = pmo; g_da_p.rd = rd;
        if (fh >= 0) DaLog("player attack act 0x%X motion %u (file %08X) first hit frame %d -> raise due at +%d ms", a, pmo, file, fh, DaDueMs(fh, g_da_lead));
    }
    if (g_da_p.fh < 0 || g_da_p.fired || g_da_w.stage) return;
    const int dueDa = DaDueMs(g_da_p.fh, g_da_lead), dueEv = g_ev_on ? EvDueMs(g_da_p.fh, g_ev_lead) : dueDa, dueMin = dueEv < dueDa ? dueEv : dueDa;   // the evade fires earlier than the deflect (its lead is longer)
    if (now - g_da_p.t0 < (ULONGLONG)dueMin) return;
    // nearest deflect-capable enemy within range
    uint64_t list[RX_LIST_GUARD]; const int n = RxList(list, RX_LIST_GUARD); uint64_t best = 0; int bd = 1 << 30, bisev = 0; uint32_t bfile = 0, braise = 0; uint16_t bmo = 0; int nofile = 0, why = DA_WHY_NONE, wd = 1 << 30; uint16_t wmo = 0;
    for (int i = 0; i < n; ++i) {
        const uint64_t c = list[i]; if (!RxAliveEnemy(c, me)) continue;
        const int d = RxDist(c, me); if (d < 0) continue;
        if (d > g_da_range) { if (why == DA_WHY_NONE || (why == DA_WHY_RANGE && d < wd)) { wd = d; why = DA_WHY_RANGE; } continue; }
        if (d >= bd) continue;
        if (!DaEligible(c)) { if (why <= DA_WHY_RANGE || d < wd) { wd = d; why = DA_WHY_NOTBOSS; wmo = 0; } continue; }
        const uint64_t ctrl = RxCtrl(c), row = ctrl ? RxRow(ctrl) : 0; uint16_t id = 0, mo = 0;
        if (!row || !RxRd16(row + 0x0C, &id)) continue;
        RxRd16(row + 0x20, &mo);
        const int f = RxFileOf(c, row, now32); uint32_t fk = f >= 0 ? kRxFileKey[f] : 0; { const uint32_t pf = DaEvPinned(c); if (pf) fk = pf; }
        const int isEv = fk && g_ev_on && DaFindRaiseRow(fk) < 0 && EvHasDodge(fk);   // ninja-weapon file: perfect evade (never the soft deflect)
        const uint32_t ra = isEv ? 1u : (fk ? DaRaiseAct(fk, g_da_raise) : 0);
        if (g_da_p.guess && !isEv) continue;   // an assumed hit frame is only good enough for the evade
        if (!ra) { ++nofile; if (why <= DA_WHY_RANGE || d < wd) { wd = d; why = DA_WHY_FILE; wmo = 0; } continue; }
        if (!(isEv ? EvCanDodge(mo) : (g_da_read && g_da_intr ? DaCanGuardIntr(mo) : DaCanGuard(mo, DaFirstHitM(fk, id, mo) >= 0)))) { if (why <= DA_WHY_RANGE || d < wd) { wd = d; why = mo >= 30000 ? DA_WHY_HIT : DA_WHY_BUSY; wmo = mo; } continue; }
        if (DaOnCooldown(c, now)) { if (why <= DA_WHY_RANGE || d < wd) { wd = d; why = DA_WHY_CD; wmo = 0; } continue; }
        best = c; bd = d; bfile = fk; braise = ra; bmo = mo; bisev = isEv;
    }
    if (best && now - g_da_p.t0 < (ULONGLONG)(bisev ? dueEv : dueDa)) return;   // this one is not due yet: look again next tick
    g_da_p.fired = 1;
    if (!best) { if (nofile) InterlockedIncrement(&g_da_n_nofile); InterlockedIncrement(&g_da_n_skip); if (why != DA_WHY_NONE) DaLog("no answer to player act 0x%X: nearest enemy at %d cm: %s (his motion %u)", g_da_p.act, wd, DaWhyName(why), wmo); return; }
    InterlockedIncrement(bisev ? &g_ev_n_try : &g_da_n_try);
    if (!DaRoll(RxRand(&g_da_rng), g_da_chance)) { InterlockedIncrement(&g_da_n_roll_no); DaSetCooldown(best, now); DaLog("enemy %p at %d cm: roll failed (%d%%), takes the hit", (void*)best, bd, g_da_chance); return; }
    float pp[4]; if (PlayerPos(pp)) FkTurnTo(best, pp[0], pp[2]);
    DsEnemyBefore(best);
    if (bisev) braise = EvPickAct(bfile, g_ev_back, RxRand(&g_da_rng));   // the dodge act (back / side) of his file
    const int ok = FkForce(best, braise); int win = 0;
    if (ok) FrcClaim(best, FRC_PRI_DEFLECT, now32);   // deflect is top priority: always claims, overriding any lower-priority system's claim on this enemy
    const int soft = !bisev && DaFindRaiseRow(bfile) < 0 && DaSoftAct(bfile) != 0;
    if (ok && g_da_native && !soft) { win = DaWrWindow(best, g_da_winframes); if (win) InterlockedIncrement(&g_da_n_native); }
    if (ok) { DsEnemyAfter(best, now); DsOnForced(best, now); }
    if (!ok) InterlockedIncrement(&g_da_n_fault); else InterlockedIncrement(&g_da_n_force);
    DaSetCooldown(best, now);
    // user 2026-12-07: the evidence is NO LONGER cleared after a deflect - while the player keeps repeating the same move the pattern stays
    // confirmed and every repeat is answered (lockdown). A different move simply has no repeat evidence of its own, so it is not deflected.
    memset(&g_da_w, 0, sizeof g_da_w); g_da_w.chr = best; g_da_w.t = now; g_da_w.raise = braise; g_da_w.stage = ok; g_da_w.lastAct = 0xFFFFFFFFu; g_da_w.lastMo = bmo; g_da_w.kiBefore = PrKi(best); g_da_w.file = bfile; g_da_w.soft = soft; g_da_w.ev = bisev;
    { char ev[200]; DaReadText(&g_da_p.rd, ev, sizeof ev); if (g_da_read) DaLog(bisev ? "evading on the read: %s" : "deflecting on the read: %s", ev); }
    DaLog("FORCE %s%s 0x%X on enemy %p (file %08X, was motion %u) at %d cm, player act 0x%X hits on frame %d (+%llu ms now)%s%s",
        soft ? "SOFT (guard start, fake deflect) " : "", bisev ? "EVADE dodge" : "raise", braise, (void*)best, bfile, bmo, bd, g_da_p.act, g_da_p.fh, (unsigned long long)(now - g_da_p.t0), ok ? "" : " FAULTED", !g_da_native || soft || bisev ? "" : win ? " + native deflect window" : " (window write FAILED)");
}
static void DaCmd(const char* key, int v) {
    if (!strcmp(key, "on")) g_da_on = v != 0; else if (!strcmp(key, "chance")) g_da_chance = EcClamp(v, 0, 100); else if (!strcmp(key, "lead")) g_da_lead = EcClamp(v, 0, 12);
    else if (!strcmp(key, "range")) g_da_range = EcClamp(v, 100, 1500); else if (!strcmp(key, "cd")) g_da_cd = EcClamp(v, 0, 30000); else if (!strcmp(key, "raise")) g_da_raise = EcClamp(v, 0, 4);
    else if (!strcmp(key, "log")) { g_da_log = v != 0; g_da_nlog = 0; } else if (!strcmp(key, "intr")) g_da_intr = v != 0;
    else if (!strcmp(key, "read")) g_da_read = v != 0; else if (!strcmp(key, "boss")) g_da_bossonly = v != 0; else if (!strcmp(key, "obs")) g_da_obs = EcClamp(v, 100, 3000);
    else if (!strcmp(key, "rep")) g_da_rc.repeatMin = EcClamp(v, 1, 10); else if (!strcmp(key, "repwin")) g_da_rc.repeatWinMs = EcClamp(v, 1000, 30000);
    else if (!strcmp(key, "rotwin")) g_da_rc.rotWinMs = EcClamp(v, 1000, 30000); else if (!strcmp(key, "cycle")) g_da_rc.maxCycle = EcClamp(v, 0, DR_MAXCYC);
    else if (!strcmp(key, "follow")) g_da_follow = EcClamp(v, 0, 10000);
    else if (!strcmp(key, "native")) g_da_native = v != 0; else if (!strcmp(key, "win")) g_da_winframes = EcClamp(v, 1, 60);
    else if (!strcmp(key, "fake")) g_da_fake = v != 0; else if (!strcmp(key, "fakewin")) g_da_fakewin = EcClamp(v, 50, 1000); else if (!strcmp(key, "kidmg")) g_da_kidmg = EcClamp(v, 0, 2000); else if (!strcmp(key, "recoil")) g_da_recoil = v < 0 ? 0 : v;
    else if (!strcmp(key, "ev")) g_ev_on = v != 0; else if (!strcmp(key, "evtest")) g_ev_test = v != 0; else if (!strcmp(key, "evlearn")) g_ev_learn = v != 0; else if (!strcmp(key, "evdef")) g_ev_defhit = EcClamp(v, 0, 60); else if (!strcmp(key, "evlead")) g_ev_lead = EcClamp(v, 0, 15); else if (!strcmp(key, "evback")) g_ev_back = EcClamp(v, 0, 100);
    else if (!strcmp(key, "dvar")) g_da_dvar = v < -1 || v > 4 ? -1 : v; else if (!strcmp(key, "mmin")) g_da_mmin = v; else if (!strcmp(key, "mmax")) g_da_mmax = v;
    else if (!strcmp(key, "reset")) { DrClear(&g_da_hist); g_da_n_read = g_da_n_noread = 0; g_da_n_skip = g_da_n_native = g_da_n_fake = g_da_n_try = g_da_n_roll_no = g_da_n_force = g_da_n_ok = g_da_n_miss = g_da_n_nofile = g_da_n_fault = 0; g_ev_n_try = g_ev_n_ok = g_ev_n_miss = 0; g_da_nlog = 0; memset(g_da_cd_tab, 0, sizeof g_da_cd_tab); memset(&g_da_w, 0, sizeof g_da_w); }
    else { Log("CMD da: unknown key '%s' (on chance lead range cd raise log follow read boss obs rep repwin rotwin cycle native win fake fakewin kidmg recoil dvar mmin mmax ev evtest evlead evback reset)", key); return; }
    Log("CMD da %s %d -> on %d, chance %d%%, lead %d, range %d, cd %d, raise %d, read %d (rep %d/%d ms, rot 2..%d/%d ms, obs %d), boss only %d, native %d (%d frames), fake %d (win %d, player Ki -%d, recoil 0x%X, dvar %d, motions %d..%d) | reads %ld, unread attacks %ld, native %ld, no answer %ld, FAKE %ld, tries %ld, roll no %ld, forced %ld, SUCCESS %ld, no deflect %ld, no-raise files %ld, faults %ld | EVADE on %d (test rows %d), lead %d, back %d%%: tries %ld, dodging %ld, missed %ld",
        key, v, g_da_on, g_da_chance, g_da_lead, g_da_range, g_da_cd, g_da_raise, g_da_read, g_da_rc.repeatMin, g_da_rc.repeatWinMs, g_da_rc.maxCycle, g_da_rc.rotWinMs, g_da_obs, g_da_bossonly, g_da_native, g_da_winframes, g_da_fake, g_da_fakewin, g_da_kidmg, (unsigned)g_da_recoil, g_da_dvar, g_da_mmin, g_da_mmax, g_da_n_read, g_da_n_noread, g_da_n_native, g_da_n_skip, g_da_n_fake, g_da_n_try, g_da_n_roll_no, g_da_n_force, g_da_n_ok, g_da_n_miss, g_da_n_nofile, g_da_n_fault, g_ev_on, g_ev_test, g_ev_lead, g_ev_back, g_ev_n_try, g_ev_n_ok, g_ev_n_miss);
}
#endif
#endif
