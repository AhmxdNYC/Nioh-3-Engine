// squad_rules.h - [SquadRules]: tag-team / "they're reading me" rules from DESIGN_VISION.md 10.4 that need no new research.
// Written 2026-12-03; built and part of the asi since 2026-12-04. Every rule has its own switch (OFF unless the game ini says 1), chance and
// cooldown; master switch Enable. Runs in the Training pump (game thread) like reactions.h and reuses its pieces: character list,
// move file from one live row (RxFileOf), neutral guard (RxStateOf), exclusions (RxSkip: never-touch yokai, yokai boss fights,
// boss bars when [Reactions] Bosses = 0), learned start distances (g_rx_lt), shared per-enemy cooldown, forced move MV_FORCE.
// Levers: FORCE (one of the enemy's own moves, chosen per bucket and distance) and HOLD (group_ai.h: no new attack starts for N ms;
// needs [GroupAI] Enable = 1 because it lives in GroupAI's hooks). Anti-turtle also lowers GroupAI's cap by 1 while you turtle.
//
// DELETED 2026-12-08 (user: golden rule = non-stop aggression; none of them ever fired in a test): 15 HeavyFeint, 19 AntiKite, 21 CrossFire, 25 AllyDown, 34 HuntingPack,
// 38 BeastFrenzy, 39 TunnelVision, 41 ChaseLane. Deleted 2026-12-05 (no rule may hold an attack back): 10 BowSpacing, 11 Finisher, 32 BigOneRoom, 35 HoldHimDown, 42 FlankFair, and the
// anti-turtle cap -1. The cancel helper (SqCancelPick, "as 15b") stays: TagOut, WoundedRetreat and FeintAndGrab use it. LIVE RULES (16):
//  #  key            trigger (what the player / squad does)                         who / lever
//  2  DontEatCharge  you start a heavy whose first hit is >= 70 f                   nearest free enemy: quick poke before it lands
//  9  WhiffPunish    you are in the recovery of one of your heavy attacks           nearest free enemy: quick poke
// 12  LandingPunish  you land from a jump (0x835 -> 0x803) near an enemy            nearest free: poke
// 13  ReadTheRoll    3 dodges in the same direction within 6 s                      nearest free: a late-hitting (DELAY) attack
// 16  BreakTheLoop   the same attack of yours 3 times in a row                      nearest free enemy: steps out (dodge / stance step of its file)
// 17  AntiTurtle     you guard > TurtleMs while another enemy attacks               a free enemy with a grab in reach: grab
// 18  PokeToHeavy    you block 3 pokes in a row (new attacks within 5 m, 3 s apart) nearest free enemy with a heavy: its heavy
// 20  BlockAndGrab   you guard while one enemy is mid-attack next to you            a different free enemy: grab
// 22  ProtectArcher  you close within 4 m of a ranged enemy                         nearest other melee: attack
// 23  TagOut         an enemy that attacked 2+ times in a row finishes              it backs off, another waiting one pokes 0.25 s later
// 24  FeintAndGrab   you guard while one enemy winds up a slow attack and another can grab (<= 3.5 m)  the first cancels, the other grabs 0.25 s later
// 27  OffAngle       two enemies already press your front                           a spare human enemy off your front (>= 60 deg) darts in with a quick poke
// 28  WoundedRetreat a human enemy under 25% HP                                     it backs off, another covers
// 33  UseTheBeast    you dodge while a big yokai's heavy is out                     nearest free human: poke
// 36  MageBehindWall you are within 5 m of a big yokai                              a ranged enemy 6 m+ away fires
// 49  HealGrab       a Mermaid under 40% HP is in grab range                        the Mermaid: grab (it heals)
// Ranged / grab moves of shared human weapon files are forced only if THAT enemy has itself used the move (a katana bandit whose
// move file is the shared COMMON set must never fire a bow). Skeletons use human weapon files (no "dead army" rule until the live
// char id is read). Pure logic on top (tests/squad_rules_test.c with RX_PURE_ONLY); game side below.
#pragma once
#include "roles.h"         // runtime roles (DESIGN 8.2): RoAssign
#include "enemy_state.h"   // rules 46 / 47 / 50: special-state enemies by live char id (chr+0x2B8)
#include <stdint.h>
#include <stdarg.h>
#include "group_ai.h"            // HOLD lever, cap delta (includes reactions.h)
#include "squad_rules_data_gen.h"
#include "grab_init_gen.h"
#include "grab_unk_gen.h"
#include "grab_exempt_gen.h"   // 2026-12-07: grab INITIATOR (catch) per throw; a throw alone is a partial animation (user test 19:00)
#include "cancel_data_gen.h"   // rule 15b: per move file the quiet moves (dodge / stance step / feint) an enemy can be forced into
#include "encounter_cfg.h"   // live fight membership (EcFight, TODO 3.19) + role lean (EcHonour, TODO 3.18; DESIGN 8.9 / 8.10)
#include "force_lock.h"      // FrcOwned/FrcClaim - shared priority lock vs deflect/punish/pressure/flank (2026-12-07)

// ---- pure logic --------------------------------------------------------------------------------------------------------------
enum { SQ_MK_NONE = 0, SQ_MK_GUARD = 1, SQ_MK_DODGE = 2 };
// Player motion (row +0x20) of a human weapon set: motion = stance * 1000 + code * 10 + variant (FINDINGS 17f).
// Dodges: 1080-1083 / 1090-1093 (directional sets; *dir = last digit) and the stance step s020-s023 (s = 2..4).
// Guard: s060-s069 / s080-s089 (s = 2..4). Anything else: none.
static int SqMotionKind(int motion, int* dir) {
    *dir = -1;
    if ((motion >= 1080 && motion <= 1083) || (motion >= 1090 && motion <= 1093)) { *dir = motion % 10; return SQ_MK_DODGE; }
    if (motion >= 1095 && motion <= 1098) { *dir = motion - 1095; return SQ_MK_DODGE; }   // 2026-12-22: the ninja style's own Evade (front, back, sides): it was not seen as a dodge
    const int st = motion / 1000, c = motion % 100;
    if (st < 2 || st > 4 || motion >= 5000) return SQ_MK_NONE;
    if (c >= 20 && c <= 23) { *dir = c - 20; return SQ_MK_DODGE; }
    if ((c >= 60 && c <= 69) || (c >= 80 && c <= 89)) return SQ_MK_GUARD;
    return SQ_MK_NONE;
}
enum { SQ_B_GRAB = 0, SQ_B_RANGED = 1, SQ_B_HEAVY = 2, SQ_B_DELAY = 3 };
// 2026-12-17: the ninja firearm chain (motion 63C4 raise -> 75BE aim hold -> 75B0 fire) is a scripted sequence of the ninja AI. The data tagged its first
// row as a heavy/grab (hit window 273..278), so squad rules forced the raise alone (splitstaff R18, log 10:45:32) and the actor then held the aim
// pose (arms raised) until killed. These rows are never forced by squad rules; the natural AI still uses them (the parked ninja port watched them: archive/ninja_skillmod_2026-12-19).
static const struct { uint32_t file; uint16_t id; } kSqNoForce[] = { {0x5D68E0A7u, 0x1735}, {0x5BFA6B6Eu, 0x4E49}, {0xF7B7E2E0u, 0x4E48}, {0x46B51A4Cu, 0x4E60}, {0x5CF0AF7Eu, 0x4E3A}, {0xBA51B11Bu, 0x4E4B} };
static int SqList(int b, int f, const SqMove** out) {
    if (f < 0 || f >= RX_NFILES) { *out = 0; return 0; }
    const uint16_t* off = b == SQ_B_GRAB ? kSqGRABOff : b == SQ_B_RANGED ? kSqRANGEDOff : b == SQ_B_HEAVY ? kSqHEAVYOff : kSqDELAYOff;
    const SqMove* m = b == SQ_B_GRAB ? kSqGRAB : b == SQ_B_RANGED ? kSqRANGED : b == SQ_B_HEAVY ? kSqHEAVY : kSqDELAY;
    const SqMove* a = m + off[f]; const int n = off[f + 1] - off[f];
    int hit = 0; const uint32_t fk = kRxFileKey[f];
    for (int j = 0; j < (int)(sizeof kSqNoForce / sizeof kSqNoForce[0]) && !hit; ++j) if (kSqNoForce[j].file == fk) for (int i = 0; i < n; ++i) if (a[i].id == kSqNoForce[j].id) hit = 1;
    if (!hit) { *out = a; return n; }
    static SqMove buf[4][16]; static int bi; SqMove* o = buf[bi++ & 3]; int k = 0;   // game-thread only; a few small copies without the firearm raise
    for (int i = 0; i < n && k < 16; ++i) { int skip = 0; for (int j = 0; j < (int)(sizeof kSqNoForce / sizeof kSqNoForce[0]); ++j) if (kSqNoForce[j].file == fk && kSqNoForce[j].id == a[i].id) skip = 1; if (!skip) o[k++] = a[i]; }
    *out = o; return k;
}
static int SqHas(int b, int f) { const SqMove* m; return SqList(b, f, &m) > 0; }
static const SqMove* SqFind(int b, int f, uint32_t id) { const SqMove* m; const int n = SqList(b, f, &m); for (int i = 0; i < n; ++i) if (m[i].id == id) return &m[i]; return 0; }
// ---- grab initiators (2026-12-07). A THROW (grab damage) is only the second half of a grab: it is reached from the catch move when the catch
// connects. Forced alone it plays a partial animation with no hitbox (all 8 TGY/TGH samples failed that way). Force the initiator instead.
static int GiFirstOf(int f, int thr) { if (f < 0 || f >= RX_NFILES) return 0; const uint32_t k = kRxFileKey[f]; for (int i = 0; i < GI_N; ++i) if (kGi[i].file == k && kGi[i].thr == thr) return kGi[i].first ? kGi[i].first : 1; return 0; }
// best initiator for throw 'thr' of file f (grab catch hitbox first, then the lowest id); 0 = none known
static uint32_t GiInitOf(int f, uint32_t thr) {
    if (f < 0 || f >= RX_NFILES) return 0; const uint32_t k = kRxFileKey[f]; const GiMove* b = 0;
    for (int i = 0; i < GI_N; ++i) { const GiMove* g = &kGi[i]; if (g->file != k || g->thr != thr) continue; if (!b || g->kind < b->kind) b = g; }
    return b ? b->init : 0;
}
static int GiIsInit(int f, uint32_t id) { if (f < 0 || f >= RX_NFILES) return 0; const uint32_t k = kRxFileKey[f]; for (int i = 0; i < GI_N; ++i) if (kGi[i].file == k && kGi[i].init == id) return 1; return 0; }
static int GiHasAny(int f) { if (f < 0 || f >= RX_NFILES) return 0; const uint32_t k = kRxFileKey[f]; for (int i = 0; i < GI_N; ++i) if (kGi[i].file == k) return 1; return 0; }
static int SqFlags(int f) { return f >= 0 && f < RX_NFILES ? kSqFlags[f] : 0; }
// per-enemy record of move ids this enemy has started itself (shared files: only these may be forced)
enum { SQ_SEEN = 16 };
typedef struct { uint16_t id[SQ_SEEN]; uint8_t n, next; } SqSeen;
static void SqSeenAdd(SqSeen* s, uint32_t id) {
    for (int i = 0; i < s->n; ++i) if (s->id[i] == id) return;
    s->id[s->next] = (uint16_t)id; s->next = (uint8_t)((s->next + 1) % SQ_SEEN); if (s->n < SQ_SEEN) s->n++;
}
static int SqSeenHas(const SqSeen* s, uint32_t id) { for (int i = 0; i < s->n; ++i) if (s->id[i] == id) return 1; return 0; }
// Move from bucket b for an enemy of file f at distance d. Shared (human weapon) files: only moves this enemy used itself.
// learned default grabs (one working catch/throw per file the data could not link): Nioh3Training_grabs_learned.tsv next to the mod
static struct { uint32_t file, id; } g_gl[256]; static int g_gl_n, g_gl_loaded;
static void GlPath(char* p, size_t n) { snprintf(p, n, "%s\\Nioh3Training_grabs_learned.tsv", g_dir); }
static void GlLoad(void) { if (g_gl_loaded) return; g_gl_loaded = 1; char p[MAX_PATH]; GlPath(p, sizeof p); FILE* f = fopen(p, "r"); if (!f) return; char ln[128];
    while (fgets(ln, sizeof ln, f) && g_gl_n < 256) { unsigned a = 0, b = 0; if (sscanf(ln, "%x %x", &a, &b) == 2 && a && b) { g_gl[g_gl_n].file = a; g_gl[g_gl_n].id = b; ++g_gl_n; } } fclose(f); Log("GRABS learned defaults loaded: %d files", g_gl_n); }
static uint32_t GlOf(uint32_t file) { GlLoad(); for (int i = 0; i < g_gl_n; ++i) if (g_gl[i].file == file) return g_gl[i].id; return 0; }
static void GlAdd(uint32_t file, uint32_t id) { GlLoad(); if (GlOf(file) || g_gl_n >= 256) return; g_gl[g_gl_n].file = file; g_gl[g_gl_n].id = id; ++g_gl_n;
    char p[MAX_PATH]; GlPath(p, sizeof p); FILE* f = fopen(p, "a"); if (f) { fprintf(f, "%08X\t0x%X\n", file, id); fclose(f); } Log("GRABS learned default: file %08X -> 0x%X (saved)", file, id); }
// A learned start distance (reactions table) must be within tol; with nothing learned: grab <= 250 cm, delay <= reach, ranged >= 600.
static uint32_t SqChoose(const RxLearnTab* t, int b, int f, int d, int reach, int tol, const SqSeen* seen, uint32_t* rng) {
    const SqMove* m; const int n = SqList(b, f, &m); if (n <= 0) return 0;
    if (b == SQ_B_GRAB && GxNoGrab(kRxFileKey[f])) return 0;   // user: these never grab on guard
    if (b == SQ_B_GRAB && !GiHasAny(f)) { const uint32_t ld = GlOf(kRxFileKey[f]); if (ld && d <= 330) return ld; }   // learned default grab (gtu probe)
    const int shared = (SqFlags(f) & SQF_SHARED) != 0;
    uint32_t cand[32]; int nc = 0;
    for (int i = 0; i < n && nc < 32; ++i) {
        if (shared && (!seen || !(SqSeenHas(seen, m[i].id) || (b == SQ_B_GRAB && GiInitOf(f, m[i].id) && SqSeenHas(seen, GiInitOf(f, m[i].id)))))) continue;
        if (b == SQ_B_GRAB && !GiInitOf(f, m[i].id) && !(m[i].first == 0 && m[i].last == 0)) continue;   // a bare throw is a partial animation: only mapped throws or catch-like entries
        const RxLearn* e = RxLearnFind((RxLearnTab*)t, f, m[i].id);
        if (e && e->n) { if (abs(RxMedian(e) - d) > tol + tol / 2) continue; }
        else if (b == SQ_B_GRAB ? d > 250 : b == SQ_B_DELAY ? d > reach : b == SQ_B_RANGED ? d < 600 : d > reach) continue;
        cand[nc++] = m[i].id;
    }
    if (!nc) return 0; uint32_t pick = cand[RxRand(rng) % (uint32_t)nc];
    if (b == SQ_B_GRAB) { const uint32_t ini = GiInitOf(f, pick); if (ini) pick = ini; }   // force the catch, never the bare throw
    return pick;
}
// Any learned attack of file f whose start distance is within tol of d (chase / anti-kite / protect: "its move for this range").
static uint32_t SqChooseLearned(const RxLearnTab* t, int f, int d, int tol, uint32_t* rng) {
    uint32_t cand[32]; int nc = 0;
    for (int i = 0; i < t->n && nc < 32; ++i) { const RxLearn* e = &t->e[i]; if (e->file == f && e->n && abs(RxMedian(e) - d) <= tol) cand[nc++] = e->id; }
    return nc ? cand[RxRand(rng) % (uint32_t)nc] : 0;
}
// Three dodges in the same direction within windowMs. Returns 1 when the third arrives.
typedef struct { int dir[3]; uint64_t t[3]; int n; } SqDodges;
static int SqRollAdd(SqDodges* r, int dir, uint64_t now, int windowMs) {
    r->dir[r->n % 3] = dir; r->t[r->n % 3] = now; r->n++;
    if (r->n < 3) return 0;
    for (int i = 0; i < 3; ++i) if (r->dir[i] != dir || now - r->t[i] > (uint64_t)windowMs) return 0;
    r->n = 0; return 1;
}
// angle (degrees, 0..180) between vectors a and b on the ground plane (x, z)
static float SqAngle(float ax, float az, float bx, float bz) {
    const float la = sqrtf(ax * ax + az * az), lb = sqrtf(bx * bx + bz * bz);
    if (la < 1.0f || lb < 1.0f) return 0.0f;
    float c = (ax * bx + az * bz) / (la * lb); c = c > 1.0f ? 1.0f : c < -1.0f ? -1.0f : c;
    return acosf(c) * 57.2957795f;
}

// 42 flank fairness: is an enemy at (ex,ez) behind the player? (player at px,pz, facing fx,fz; angle between facing and the
// player->enemy vector at or above minDeg). Facing = floats at chr+0x140/+0x148 (FINDINGS 19.2), unverified until B19.
static int SqIsBehind(float px, float pz, float fx, float fz, float ex, float ez, float minDeg) {
    return SqAngle(fx, fz, ex - px, ez - pz) >= minDeg;
}
// 15b heavy feint: pick the cancel move for move file f (index into kRxFileKey); 0 = this file has none. rnd = any random number.
// 2026-12-07 (TB6 crash): forcing a cancel specifically into move id 0x61EE crashed the game (ACCESS_VIOLATION, null-
// pointer read, exact timestamp match to SQUAD R23 TagOut forcing it) while five OTHER ids forced via the same rule in
// the same window did not. 0x61EE appears as a cancel candidate in several files in the generated table (it's not file-
// specific as far as the evidence shows), and every rule that forces a cancel goes through this one picker, so the
// exclusion lives here rather than in one rule - skip it and re-roll within the same file's pool; if the whole pool is
// just that one id, return 0 (no cancel this time) rather than force the one id known to crash.
static uint32_t SqCancelPick(int f, uint32_t rnd) {
    if (f < 0 || f >= RX_NFILES) return 0;
    const int n = kCnOff[f + 1] - kCnOff[f]; if (n <= 0) return 0;
    for (int tries = 0; tries < n; ++tries) {
        const uint32_t id = kCn[kCnOff[f] + (int)((rnd + (uint32_t)tries) % (uint32_t)n)];
        if (id != 0x61EEu) return id;
    }
    return 0;   // every candidate in this file's pool is 0x61EE: no safe cancel available, skip forcing one
}
// the wind-up window of a heavy move at frame fr: at least 8 frames in, at least 10 frames before the first hit (the cancel must be readable)
static int SqInWindup(float fr, int firstHit) { return firstHit >= 60 && fr >= 8.0f && fr <= (float)(firstHit - 10); }
// rules: index = position in this table (settings ABI and counters), key = INI key. 2026-12-08: 16 rules, all with live code. Deleted (user, golden rule = non-stop aggression):
// 15 HeavyFeint, 19 AntiKite, 21 CrossFire, 25 AllyDown, 34 HuntingPack, 38 BeastFrenzy, 39 TunnelVision, 41 ChaseLane (never fired in any test) and the hold rules removed
// 2026-12-05 (10 BowSpacing, 11 Finisher, 32 BigOneRoom, 35 HoldHimDown, 42 FlankFair). Indices were renumbered: the CE tables must follow kSqKey.
enum { SQ_R9, SQ_R12, SQ_R13, SQ_R17, SQ_R20, SQ_R22, SQ_R33, SQ_R49, SQ_R18, SQ_R24, SQ_R2, SQ_R16, SQ_R23, SQ_R28, SQ_R36, SQ_R27, SQ_RN };
static const char* const kSqKey[SQ_RN] = {"WhiffPunish", "LandingPunish", "ReadTheRoll", "AntiTurtle", "BlockAndGrab", "ProtectArcher", "UseTheBeast", "HealGrab",
    "PokeToHeavy", "FeintAndGrab", "DontEatCharge", "BreakTheLoop", "TagOut", "WoundedRetreat", "MageBehindWall", "OffAngle"};
static const int kSqRuleNo[SQ_RN] = {9, 12, 13, 17, 20, 22, 33, 49, 18, 24, 2, 16, 23, 28, 36, 27};
static const int kSqDefChance[SQ_RN] = {30, 20, 25, 30, 25, 35, 25, 40, 25, 20, 30, 25, 25, 20, 30, 25};
static const int kSqDefCd[SQ_RN] = {6000, 5000, 8000, 8000, 6000, 6000, 6000, 15000, 9000, 12000, 7000, 9000, 8000, 12000, 6000, 9000};
// settings / command ABI: what -> (kind, rule index). kinds 0 switch, 1 chance, 2 cooldown ms, 3 fired. Rules 0..17: 2/20/40/60 + index (original
// layout, the F10 rows use it); rules 18+: 100 / 120 / 140 / 160 + (index - 18).
static int SqWhat(int what, int* kind, int* idx) {
    static const int base[4] = {2, 20, 40, 60}, ext[4] = {100, 120, 140, 160};
    for (int k = 0; k < 4; ++k) {
        if (what >= base[k] && what < base[k] + 18 && what - base[k] < SQ_RN) { *kind = k; *idx = what - base[k]; return 1; }
        if (what >= ext[k] && what < ext[k] + 18 && 18 + what - ext[k] < SQ_RN) { *kind = k; *idx = 18 + what - ext[k]; return 1; }
    }
    return 0;
}
static int g_sq_on[SQ_RN], g_sq_ch[SQ_RN], g_sq_cd[SQ_RN];
static volatile LONG g_sq_n_fire[SQ_RN];
static uint64_t g_sq_last[SQ_RN];
// one roll per opportunity, after the rule's cooldown; 1 = go
static int SqRoll(int r, uint64_t now, uint32_t* rng) {
    if (!g_sq_on[r]) return 0;
    if (g_sq_last[r] && g_sq_cd[r] && now - g_sq_last[r] < (uint64_t)g_sq_cd[r]) return 0;
    return (int)(RxRand(rng) % 100u) < RxBonus(g_sq_ch[r]);
}

#ifndef RX_PURE_ONLY
// ---- game side ---------------------------------------------------------------------------------------------------------------
static int g_sq_enable = 0, g_sq_log = 0, g_sq_react = 300, g_sq_turtle = 1500, 
           g_sq_lanegap = 600;
// ---- GRAB TEST (2026-12-07, console "gt <holdMs> [rangeCm] [cdMs]", 0 = off): after the player has held guard for holdMs the NEAREST free enemy within rangeCm tries its FASTEST grab
// from the grab table (lowest first-hit frame; catches/throws with no timing are used only when nothing else exists). Ignores the 250 cm window, the "seen it itself" rule and the role / chance
// rolls, so every sampled type can be checked. Logs GRABTEST lines (choice, then the enemy's act and distance at +250 / +1000 / +2200 ms).
static int g_gt_ms, g_gt_range = 380, g_gt_cd = 4000; static uint64_t g_gt_last; static uint32_t g_gt_thr; static int g_gt_hit; static struct { uint64_t chr, t0; int step; uint32_t id; } g_gt_f;
// gtu: probe of every throw with NO known catch (grab_unk_gen.h). Hold guard near an enemy: the next untried unknown throw of its file is forced once,
// the log gets GTU RESULT: PLAYER HIT (hp dropped / act changed = a working grab) or NO EFFECT (partial / nothing). Progress persists across guard holds.
static int g_gtu; static uint8_t g_gtu_done[GU_N + 1]; static uint64_t g_gtu_last;
static struct { uint64_t chr, t0; int step, idx; uint64_t hp0; uint32_t pact0; int hit, acts; } g_gtu_f;
static void GtuSet(int on) { g_gtu = on; if (on == 2) { memset(g_gtu_done, 0, sizeof g_gtu_done); } memset(&g_gtu_f, 0, sizeof g_gtu_f); g_gtu_last = 0;
    int left = 0; for (int i = 0; i < GU_N; ++i) if (!g_gtu_done[i]) ++left; Log("CMD gtu: unknown-throw probe %s, %d of %d unknown throws still untried (hold guard 1 s near an enemy; 2 = reset progress)", on ? "ON" : "off", left, GU_N); }
static void GtSet(int ms, int range, int cd) { g_gt_ms = ms < 0 ? 0 : ms; if (range > 0) g_gt_range = range; if (cd >= 0) g_gt_cd = cd; g_gt_last = 0; memset(&g_gt_f, 0, sizeof g_gt_f); Log("CMD gt: grab test %s, hold %d ms, range %d cm, cooldown %d ms (needs sq 0 1)", g_gt_ms ? "ON" : "off", g_gt_ms, g_gt_range, g_gt_cd); }
static volatile LONG g_sq_ready, g_sq_n_hold, g_sq_n_force, g_sq_n_nomove, g_sq_n_fault;
static uint32_t g_sq_rng, g_sq_rolesig; static int g_sq_nroles;   // roles: signature of the living set, log lines written
static int g_sq_nlog;
enum { SQ_SLOTS = 48, SQ_RANGE = 2500, SQ_PEND = 8 };
typedef struct { uint64_t chr, brain; int file, d, motion, alive; uint32_t id; float x, z; uint64_t seenT, busyT; SqSeen seen; int hpPct; uint64_t featT, comboT; int combo, wasBusy; uint32_t cid; uint8_t st; int role; uint64_t fightT; uint8_t inFight, aware; uint64_t awareT; } SqEnemy;   // cid = live char id, st = ES_* flags
static uint32_t g_sq_loopId; static int g_sq_loopN;
static int g_sq_pokes; static uint64_t g_sq_pokeT; static int g_sq_pokes_need = 3;
static int g_sq_nstate;   // state-change log lines written (cap 200)
static int g_sq_fightN, g_sq_lean;   // live fight size (engaged + linked + held, never-touch excluded) and its role lean % (DESIGN 8.9 / 8.10)
static volatile LONG g_sq_n_lean_yes, g_sq_n_lean_no;   // role-preferred pick honoured / skipped by the lean roll
// one lean roll per role-aware decision: 1 = try the role-preferred performer first (TODO 3.18). Solo fights lean 0 = plain rule.
static int SqRoleFirst(void) { const int h = EcHonour(g_sq_lean, RxRand(&g_sq_rng)); InterlockedIncrement(h ? &g_sq_n_lean_yes : &g_sq_n_lean_no); return h; }
static SqEnemy g_sq_e[SQ_SLOTS];
static struct { uint64_t due, chr; int rule, bucket; } g_sq_pend[SQ_PEND];
static struct { uint64_t chr, ctrl; int file, motion, kind, dir, hpPct, kiBroken, aimBow; uint32_t id, prevId; float x, z, frame;
                uint64_t guardT0, kiteT0, lastJumpT, heavyDoneFor; uint32_t lastPid; float kiteX, kiteZ; int nearD, nearD1s; uint64_t nearT; } g_sq_p;
static SqDodges g_sq_roll; static uint64_t g_sq_last_force, g_sq_last_tick;

static void SqLogf(const char* fmt, ...) {
    if (!g_sq_log || g_sq_nlog >= 3000) return;
    ++g_sq_nlog; char m[512]; va_list ap; va_start(ap, fmt); vsnprintf(m, sizeof m, fmt, ap); va_end(ap); Log("SQUAD %s", m);
}
static int SqHpPct(uint64_t a) { uint64_t c = 0, m = 0; return ActorHp(a, &c, &m) && m ? (int)(c * 100 / m) : 100; }
static int SqKiBroken(uint64_t a) {
    uint64_t st = 0; float cur = 1.0f;
    return Rd64(a + 0x3A0, &st) && st && RxRdF(st + 0x98 + 0x14, &cur) && cur <= 0.0f;
}
// live char id (u32 at chr+0x2B8, FINDINGS 20.1; unverified until T51 / T02 logs): 0 when unreadable
static uint32_t SqCharId(uint64_t a) { uint64_t v = 0; return Rd64(a + 0x2B8, &v) ? (uint32_t)v : 0u; }
static int SqPos(uint64_t a, float* x, float* z) { return RxRdF(a + 0x110, x) && RxRdF(a + 0x118, z); }
// enemy aware of the host player (FINDINGS 27): the game's own check +27E788(ai = [chr+0x3B0], player index 0) = TargetSelector [[ai+0x50]+0x10],
// 8 target slots of 0x58: slot whose character has +0xAB84 == 0 -> aware byte slot+0x10 (the byte SetAwareFlg 1FF1FA0 -> FC4EA0 sets). Read-only, game thread.
// Script natives Character::IsAwareAll / IsGroupNoticePlayer are loops over this check. 0 = not aware or unreadable.
static __attribute__((noinline)) int SqAware(uint64_t c) {
    uint64_t ai = 0; if (!Grva(0x27E788) || !Rd64(c + 0x3B0, &ai) || !ai) return 0;
    int r = 0; __try { r = ((uint8_t (*)(uint64_t, uint32_t))GrFn(0x27E788))(ai, 0) != 0; } __except (EXCEPTION_EXECUTE_HANDLER) { r = 0; }
    return r;
}
static SqEnemy* SqSlotOf(uint64_t chr, uint64_t now) {
    int fr = -1, old = 0;
    for (int i = 0; i < SQ_SLOTS; ++i) {
        if (g_sq_e[i].chr == chr) return &g_sq_e[i];
        if (!g_sq_e[i].chr && fr < 0) fr = i;
        if (g_sq_e[i].seenT < g_sq_e[old].seenT) old = i;
    }
    SqEnemy* e = &g_sq_e[fr >= 0 ? fr : old];
    memset(e, 0, sizeof *e); e->chr = chr; e->file = -1; e->id = 0xFFFFFFFFu; e->seenT = now; return e;
}
static int SqFree(uint64_t c, DWORD now32) {   // eligible to be forced: not excluded, neutral (reactions' guard), off its cooldown
    if (RxSkip(c, now32)) return 0;
    const int st = RxStateOf(c, now32); if (st == RX_ST_BUSY || st == RX_ST_REACT) return 0;
    const int s = RxSlot(c, now32);
    return !(g_rx_chr[s].lastFire && now32 - g_rx_chr[s].lastFire < (DWORD)g_rx_ecd);
}
static void SqHold(uint64_t c, int ms, uint64_t now, int r) {
    const uint64_t b = RxBrain(c); if (!b || RxSkip(c, (DWORD)now)) return;
    GaHoldSet(b, now + (uint64_t)ms, now); InterlockedIncrement(&g_sq_n_hold);
    SqLogf("R%d hold enemy %p for %d ms", kSqRuleNo[r], (void*)c, ms);
}
// bucket -1 = quick poke (reactions' choice), -2 = a learned move for this distance, else SQ_B_*
// ---- GRAB CAP (user 2026-12-07): only [GroupAI] GrabCap (default 1) enemies may be in a grab at the same time. Counts enemies whose current act is one of their own grab-table ids,
// plus a 2.5 s claim after a grab WE forced (its catch phase may not be in the table). Applies to every grab the mod forces and to the cap-exempt native grabs; a native grab that the
// game picks inside the normal attacker cap cannot be told apart from a swing at that point and is not stopped.
static uint64_t g_gr_until;
static int SqGrabActive(void) {
    const uint64_t now = GetTickCount64(); int n = 0;
    for (int i = 0; i < SQ_SLOTS; ++i) { const SqEnemy* e = &g_sq_e[i]; if (e->chr && e->alive && now - e->seenT < 400 && e->file >= 0 && (SqFind(SQ_B_GRAB, e->file, e->id) || GiIsInit(e->file, e->id))) ++n; }
    if (!n && g_gr_until && now < g_gr_until) n = 1;
    return n;
}
static int SqForce(uint64_t c, int bucket, int r, uint64_t now) {
    if (RxHandsOff(c)) return 0;
    const DWORD now32 = (DWORD)now;
    if (!SqFree(c, now32)) return 0;
    if (bucket == SQ_B_GRAB && g_ga_grabcap > 0 && SqGrabActive() >= g_ga_grabcap) { SqLogf("R%d enemy %p: grab refused (grab cap %d: another enemy is already grabbing)", kSqRuleNo[r], (void*)c, g_ga_grabcap); return 0; }
    if (g_sq_last_force && now - g_sq_last_force < (uint64_t)g_sq_lanegap) return 0;   // one forced move at a time across all rules
    const uint64_t ctrl = RxCtrl(c), row = RxRow(ctrl); if (!ctrl || !row) return 0;
    const int f = RxFileOf(c, row, now32), d = RxDist(c, g_sq_p.chr); int why = 0;
    SqEnemy* e = SqSlotOf(c, now);
    uint32_t id = bucket == -1 ? RxChooseMove(&g_rx_lt, f, d, g_rx_reach, g_rx_tol, &g_sq_rng, &why)
                : bucket == -2 ? SqChooseLearned(&g_rx_lt, f, d, g_rx_tol, &g_sq_rng)
                : SqChoose(&g_rx_lt, bucket, f, d, g_rx_reach, g_rx_tol, &e->seen, &g_sq_rng);
    if (!id && bucket == -2 && d <= g_rx_reach) id = RxChooseMove(&g_rx_lt, f, d, g_rx_reach, g_rx_tol, &g_sq_rng, &why);
    if (!id) { InterlockedIncrement(&g_sq_n_nomove); SqLogf("R%d enemy %p at %d cm: no fitting move (bucket %d, file %08X)", kSqRuleNo[r], (void*)c, d, bucket, f >= 0 ? kRxFileKey[f] : 0); return 0; }
    if (FrcOwned(c, FRC_PRI_SQUAD, now32)) { SqLogf("R%d enemy %p at %d cm: skipped (deflect/punish already owns this enemy)", kSqRuleNo[r], (void*)c, d); return 0; }
    uint16_t from = 0; RxRd16(row + 0x20, &from);   // the motion the enemy is forced out of (crash diagnosis)
    const int ok = RxForce(c, id, kSqKey[r], &g_sq_n_fault);
    if (ok) FrcClaim(c, FRC_PRI_SQUAD, now32);
    const int s = RxSlot(c, now32); g_rx_chr[s].lastFire = now32 ? now32 : 1;
    g_sq_last_force = now; g_sq_last[r] = now;
    if (ok) { InterlockedIncrement(&g_sq_n_force); InterlockedIncrement(&g_sq_n_fire[r]); if (bucket == SQ_B_GRAB) g_gr_until = now + 2500; }
    SqLogf("R%d %s: enemy %p at %d cm forced 0x%X (bucket %d) from file %08X, out of motion %u%s", kSqRuleNo[r], kSqKey[r], (void*)c, d, id, bucket, f >= 0 ? kRxFileKey[f] : 0, from, ok ? "" : " FAULTED");
    return ok;
}
// force one specific move id (rule 15b cancel); same guards as SqForce
static int SqForceId(uint64_t c, uint32_t id, int r, uint64_t now) {
    if (RxHandsOff(c)) return 0;
    const DWORD now32 = (DWORD)now; const uint64_t ctrl = RxCtrl(c); if (!ctrl || !id) return 0;
    if (g_sq_last_force && now - g_sq_last_force < (uint64_t)g_sq_lanegap) return 0;
    if (FrcOwned(c, FRC_PRI_SQUAD, now32)) { SqLogf("R%d enemy %p: skipped (deflect/punish already owns this enemy)", kSqRuleNo[r], (void*)c); return 0; }
    const int ok = RxForce(c, id, kSqKey[r], &g_sq_n_fault);
    if (ok) FrcClaim(c, FRC_PRI_SQUAD, now32);
    const int s = RxSlot(c, now32); g_rx_chr[s].lastFire = now32 ? now32 : 1;
    g_sq_last_force = now; g_sq_last[r] = now;
    if (ok) { InterlockedIncrement(&g_sq_n_force); InterlockedIncrement(&g_sq_n_fire[r]); }
    SqLogf("R%d %s: enemy %p cancelled into 0x%X%s", kSqRuleNo[r], kSqKey[r], (void*)c, id, ok ? "" : " FAULTED");
    return ok;
}
static void SqLater(uint64_t c, int bucket, int r, uint64_t due) {   // after the reaction delay; the enemy is re-checked then
    for (int i = 0; i < SQ_PEND; ++i) if (!g_sq_pend[i].due) { g_sq_pend[i].due = due ? due : 1; g_sq_pend[i].chr = c; g_sq_pend[i].rule = r; g_sq_pend[i].bucket = bucket; return; }
}
// nearest enemy (alive, in range) matching: mask of SQF flags (0 = any), excluding 'not'; needFree = eligible to be forced
static SqEnemy* SqNearest(int maxD, int flagsAny, uint64_t notChr, int needFree, uint64_t now) {
    SqEnemy* best = 0;
    for (int i = 0; i < SQ_SLOTS; ++i) {
        SqEnemy* e = &g_sq_e[i];
        if (!e->chr || !e->alive || e->chr == notChr || e->d > maxD || e->seenT != now) continue;
        if (flagsAny && !(SqFlags(e->file) & flagsAny)) continue;
        if (needFree && !SqFree(e->chr, (DWORD)now)) continue;
        if (!best || e->d < best->d) best = e;
    }
    return best;
}
static int SqAnyBusyNear(int maxD, uint64_t notChr, uint64_t now) {
    for (int i = 0; i < SQ_SLOTS; ++i) { SqEnemy* e = &g_sq_e[i];
        if (e->chr && e->alive && e->seenT == now && e->chr != notChr && e->d <= maxD && RxStateOf(e->chr, (DWORD)now) == RX_ST_BUSY) return 1; }
    return 0;
}
static void SqOnDeath(SqEnemy* dead, uint64_t now) {
    // 25 AllyDown REMOVED 2026-12-05 (no hesitation after a death)
    (void)dead; (void)now;   // no death-triggered rules left (25 AllyDown and 38 BeastFrenzy deleted 2026-12-08)
}

// Game thread, from the Training pump.
static void GtuTick(uint64_t now) {
    if (!g_gtu) return;
    if (g_gtu_f.chr && g_gtu_f.step < 3) {   // every tick: a hp drop or the player in a reaction motion (>= 30000) = the grab landed
        { uint64_t hp = 0, mx = 0; PlayerHp(&hp, &mx); if (g_gtu_f.hp0 && hp && hp < g_gtu_f.hp0) g_gtu_f.hit = 1; uint16_t pmo = 0; const uint64_t prow = RxRow(g_sq_p.ctrl); if (prow && RxRd16(prow + 0x20, &pmo) && pmo >= 30000) g_gtu_f.hit = 1; } }
    if (g_gtu_f.chr && g_gtu_f.step < 3) { static const int T[3] = {250, 1000, 3500}; if (now - g_gtu_f.t0 >= (uint64_t)T[g_gtu_f.step]) {
        const uint64_t ec = RxCtrl(g_gtu_f.chr); uint64_t hp = 0, mx = 0; PlayerHp(&hp, &mx); const uint32_t pa = ActIdOf(g_sq_p.ctrl);
        if (pa != g_gtu_f.pact0) ++g_gtu_f.acts;
        Log("GTU +%d ms: file %08X throw 0x%X enemy act 0x%X at %d cm | player act 0x%X hp %llu/%llu", T[g_gtu_f.step], kGu[g_gtu_f.idx].file, kGu[g_gtu_f.idx].thr, ec ? ActIdOf(ec) : 0, RxDist(g_gtu_f.chr, g_sq_p.chr), pa, (unsigned long long)hp, (unsigned long long)mx);
        if (++g_gtu_f.step >= 3) { Log("GTU RESULT: file %08X throw 0x%X: %s", kGu[g_gtu_f.idx].file, kGu[g_gtu_f.idx].thr, g_gtu_f.hit ? "WORKS (the player was hit / thrown): saved as this enemy's default grab" : "NO EFFECT (partial animation or whiff), trying the next one for this file"); g_gtu_done[g_gtu_f.idx] = 1;
            if (g_gtu_f.hit) { GlAdd(kGu[g_gtu_f.idx].file, kGu[g_gtu_f.idx].thr); for (int j = 0; j < GU_N; ++j) if (kGu[j].file == kGu[g_gtu_f.idx].file) g_gtu_done[j] = 1; }
            g_gtu_f.chr = 0; } } }
    if (g_gtu_f.chr || !g_sq_p.guardT0 || now - g_sq_p.guardT0 < 1000 || now - g_gtu_last < 1500) return;
    SqEnemy* best = 0; int bi = -1;
    for (int i = 0; i < SQ_SLOTS; ++i) { SqEnemy* e = &g_sq_e[i]; if (!e->chr || !e->alive || e->seenT != now || e->d > g_gt_range || e->file < 0 || GxNoGrab(kRxFileKey[e->file]) || !SqFree(e->chr, (DWORD)now)) continue;
        int k = -1; for (int j = 0; j < GU_N; ++j) if (!g_gtu_done[j] && kGu[j].file == kRxFileKey[e->file]) { k = j; break; }
        if (k >= 0 && (!best || e->d < best->d)) { best = e; bi = k; } }
    if (!best) { static uint64_t lastNo; if (now - lastNo > 4000) { lastNo = now; Log("GTU: guard held but no free enemy of a file with an untried unknown throw within %d cm", g_gt_range); } return; }
    g_gtu_last = now;
    const int ok = SqForceId(best->chr, kGu[bi].thr, SQ_R17, now);
    Log("GTU: enemy %p (file %08X) at %d cm, forcing UNKNOWN throw 0x%X: %s", (void*)best->chr, kGu[bi].file, best->d, kGu[bi].thr, ok ? "FORCED" : "refused (busy / lane gap / owner) - will retry");
    if (ok) { uint64_t hp = 0, mx = 0; PlayerHp(&hp, &mx); g_gtu_f.chr = best->chr; g_gtu_f.t0 = now; g_gtu_f.step = 0; g_gtu_f.idx = bi; g_gtu_f.hp0 = hp; g_gtu_f.pact0 = ActIdOf(g_sq_p.ctrl); g_gtu_f.hit = g_gtu_f.acts = 0; g_gr_until = now + 2500; }
}
static void SqTick(void) {
    if (!g_sq_enable || !g_sq_ready || !g_rx_ready) return;
    const uint64_t now = GetTickCount64(); const DWORD now32 = (DWORD)now;
    if (now - g_sq_last_tick < 33) return;
    g_sq_last_tick = now;
    if (!g_sq_rng) g_sq_rng = now32 ^ 0x5A17C0DEu;
    const uint64_t pl = PlayerChar(); if (!pl) return;
    if (!g_rx_enable) { g_rx_nbar = 0; __try { g_rx_nbar = KbCollect(g_rx_bar, 8, 0); } __except (EXCEPTION_EXECUTE_HANDLER) { g_rx_nbar = 0; } }  // RxSkip's boss bars
    // ---- player
    g_sq_p.chr = pl; g_sq_p.ctrl = RxCtrl(pl);
    const uint64_t prow = RxRow(g_sq_p.ctrl); uint16_t pm = 0, pid = 0;
    if (prow) { RxRd16(prow + 0x20, &pm); RxRd16(prow + 0x0C, &pid); }
    g_sq_p.prevId = g_sq_p.id; g_sq_p.id = ActIdOf(g_sq_p.ctrl);
    if (pid != g_sq_p.lastPid) { g_sq_p.lastPid = pid; g_sq_p.heavyDoneFor = 0; }   // a new move: rule 9 may look again
    g_sq_p.file = prow ? RxFileOf(pl, prow, now32) : -1;
    RxRdF(g_sq_p.ctrl + 0x78, &g_sq_p.frame);
    int dir = -1; const int kind = (SqFlags(g_sq_p.file) & SQF_SHARED) ? SqMotionKind(pm, &dir) : SQ_MK_NONE;
    const int newKind = kind != g_sq_p.kind; g_sq_p.kind = kind; g_sq_p.motion = pm;
    if (kind == SQ_MK_GUARD) { if (newKind) g_sq_p.guardT0 = now; } else g_sq_p.guardT0 = 0;
    SqPos(pl, &g_sq_p.x, &g_sq_p.z);
    // ---- enemies
    uint64_t list[RX_LIST_GUARD]; const int n = RxList(list, RX_LIST_GUARD);
    for (int i = 0; i < n; ++i) {
        const uint64_t c = list[i]; if (!RxAliveEnemy(c, pl)) continue;
        const int d = RxDist(c, pl); if (d < 0 || d > SQ_RANGE) continue;
        SqEnemy* e = SqSlotOf(c, now);
        const uint64_t row = RxRow(RxCtrl(c)); uint16_t m = 0, id = 0;
        if (row) { RxRd16(row + 0x20, &m); RxRd16(row + 0x0C, &id); }
        const uint32_t prevId = e->id;
        e->brain = RxBrain(c); e->file = row ? RxFileOf(c, row, now32) : e->file; e->d = d; e->motion = m; e->id = id; e->alive = 1; e->seenT = now;
        SqPos(c, &e->x, &e->z);
        if (id != prevId && m < RX_REACT_MOTION) SqSeenAdd(&e->seen, id);
        {   // special state (rules 46 / 47 / 50): live char id + action id -> ES_* flags; log every change once (T53)
            const uint32_t cid = SqCharId(c); const uint8_t st = EsFlags(cid, id);
            if ((cid != e->cid || st != e->st) && e->cid != 0 && g_sq_nstate < 200) { ++g_sq_nstate; Log("SQUAD state chr %p char %u -> %u flags %u -> %u (%s) action 0x%X", (void*)c, e->cid, cid, e->st, st, EsName(st), id); }
            e->cid = cid; e->st = st;
        }
        // 18: a new attack of a nearby enemy while you are guarding counts as a poke you blocked
        if (id != prevId && m < RX_REACT_MOTION && g_sq_p.kind == SQ_MK_GUARD && d <= 500) { if (now - g_sq_pokeT > 3000) g_sq_pokes = 0; ++g_sq_pokes; g_sq_pokeT = now; }
        // 32 give the big one room / 21 cross-fire: an attack STARTS (new busy move)
        if (id != prevId && prevId != 0xFFFFFFFFu && m < RX_REACT_MOTION) {
            const int fl = SqFlags(e->file);
            const SqMove* hv = (fl & SQF_BIG) ? SqFind(SQ_B_HEAVY, e->file, id) : 0;
            // 32 BigOneRoom and 35 HoldHimDown REMOVED 2026-12-05 (humans never wait for a yokai)
            e->combo = (now - e->comboT < 2500) ? e->combo + 1 : 1; e->comboT = now;   // 23 tag out: attacks in a row by this enemy
            if (hv) e->busyT = now;   // remembered for 33 use the beast
        }
        // 49 heal grab
        if ((SqFlags(e->file) & SQF_MERMAID) && d <= 350 && g_sq_on[SQ_R49]) {
            e->hpPct = SqHpPct(c);
            if (e->hpPct <= 40 && SqRoll(SQ_R49, now, &g_sq_rng)) SqForce(c, SQ_B_GRAB, SQ_R49, now);
        }
    }
    // deaths: an enemy seen on the previous pass within range that is now gone / dead
    for (int i = 0; i < SQ_SLOTS; ++i) {
        SqEnemy* e = &g_sq_e[i];
        if (!e->chr || !e->alive || e->seenT == now) continue;
        e->alive = 0;
        if (now - e->seenT < 500 && e->d <= 1500) { SqLogf("enemy %p down at %d cm", (void*)e->chr, e->d); SqOnDeath(e, now); }
    }
    // ---- player-driven rules
    SqEnemy* nearE = SqNearest(SQ_RANGE, 0, 0, 0, now);   // ('near' is a windows.h macro)
    // 9 whiff / heavy-commit: your heavy's active frames are over
    { const SqMove* hv = SqFind(SQ_B_HEAVY, g_sq_p.file, pid);
      if (hv && hv->last && g_sq_p.frame > (float)hv->last && !g_sq_p.heavyDoneFor) {
          g_sq_p.heavyDoneFor = 1;
          SqEnemy* t = SqNearest(g_rx_range, 0, 0, 1, now);
          if (t && SqRoll(SQ_R9, now, &g_sq_rng)) SqLater(t->chr, -1, SQ_R9, now + 150);
      } }
    // 10 BowSpacing and 11 Finisher REMOVED 2026-12-05 (no holds while you aim / break)
    // 12 landing punish: 0x835 jump, then 0x803 landing
    if (g_sq_p.id == 0x835) g_sq_p.lastJumpT = now;
    if (g_sq_p.id == 0x803 && g_sq_p.prevId != 0x803 && g_sq_p.lastJumpT && now - g_sq_p.lastJumpT < 3000) {
        SqEnemy* t = SqNearest(600, 0, 0, 1, now);
        if (t && SqRoll(SQ_R12, now, &g_sq_rng)) SqLater(t->chr, -1, SQ_R12, now + 100);
    }
    // 13 read the roll / 33 use the beast: on a new dodge
    if (kind == SQ_MK_DODGE && newKind) {
        if (SqRollAdd(&g_sq_roll, dir, now, 6000)) {
            SqEnemy* t = SqNearest(g_rx_range, 0, 0, 1, now);
            if (t && SqRoll(SQ_R13, now, &g_sq_rng)) SqLater(t->chr, SQ_B_DELAY, SQ_R13, now + 100);
        }
        int beast = 0; for (int i = 0; i < SQ_SLOTS; ++i) { SqEnemy* e = &g_sq_e[i];
            if (e->chr && e->alive && e->seenT == now && e->d <= 700 && e->busyT && now - e->busyT < 2500) beast = 1; }
        if (beast) { SqEnemy* t = SqNearest(600, SQF_HUMAN, 0, 1, now); if (t && SqRoll(SQ_R33, now, &g_sq_rng)) SqLater(t->chr, -1, SQ_R33, now + 250); }
    }
    // roles (DESIGN 8.2 / TODO 3.3): decided when the set of living enemies in range changes (aggro, death), never per frame
    // fight membership first (TODO 3.19, DESIGN 8.10): engaged <= EngageM, linked <= LinkM of an engaged one, held HoldMs; never-touch types are no fighters
    { SqEnemy* fe[SQ_SLOTS]; int fd[SQ_SLOTS], m = 0; float fx[SQ_SLOTS], fz[SQ_SLOTS]; uint64_t ft[SQ_SLOTS]; uint8_t fin[SQ_SLOTS], faw[SQ_SLOTS];
      for (int i = 0; i < SQ_SLOTS; ++i) { SqEnemy* e = &g_sq_e[i]; e->inFight = 0;
          if (e->chr && e->alive && e->seenT == now && RxExcl(e->file) != RX_EX_NEVER) { fe[m] = e; fd[m] = e->d; fx[m] = e->x; fz[m] = e->z; ft[m] = e->fightT; if (now - e->awareT >= 200) { e->aware = (uint8_t)SqAware(e->chr); e->awareT = now; } faw[m] = e->aware; ++m; } }   // aware: 5 Hz is plenty
      g_sq_fightN = EcFight(m, fd, fx, fz, faw, ft, now, fin);
      for (int i = 0; i < m; ++i) { fe[i]->fightT = ft[i]; fe[i]->inFight = fin[i]; }
      for (int i = 0; i < SQ_SLOTS; ++i) if (!g_sq_e[i].inFight) g_sq_e[i].role = RO_NONE;   // outside the fight: no role (rules 27 / 39 / 41 read it)
      g_sq_lean = g_sq_fightN ? EcLeanFor(g_sq_fightN) : 0; }
    { SqEnemy* li[SQ_SLOTS]; int fl[SQ_SLOTS], rl[SQ_SLOTS], n = 0;
      for (int i = 0; i < SQ_SLOTS; ++i) { SqEnemy* e = &g_sq_e[i]; if (e->chr && e->alive && e->seenT == now && e->inFight) li[n++] = e; }
      for (int i = 1; i < n; ++i) { SqEnemy* x = li[i]; int j = i - 1; while (j >= 0 && li[j]->chr > x->chr) { li[j + 1] = li[j]; --j; } li[j + 1] = x; }   // stable order by pointer
      uint32_t sig = 2166136261u; for (int i = 0; i < n; ++i) sig = (sig ^ (uint32_t)(li[i]->chr >> 4)) * 16777619u;
      if (n && sig != g_sq_rolesig) {
          g_sq_rolesig = sig;
          for (int i = 0; i < n; ++i) fl[i] = li[i]->file;
          RoAssign(n, fl, rl);
          char b[420]; int o = snprintf(b, sizeof b, "roles %d (lean %d%%):", n, g_sq_lean);
          for (int i = 0; i < n; ++i) { li[i]->role = rl[i]; if (o < (int)sizeof b - 44) o += snprintf(b + o, sizeof b - o, " %p=%s%s/%c%s", (void*)li[i]->chr, kRoName[rl[i]], RoFixed(fl[i]) ? "" : "*",
              "?ELH"[li[i]->inFight & 3], li[i]->aware ? "a" : ""); }   // /E engaged, /L linked, /H held; a = aware of you
          if (g_sq_nroles < 200) { ++g_sq_nroles; SqLogf("%s", b); }
      } }
    GtuTick(now);
    // GRAB TEST (see g_gt_ms): not a rule, a test tool
    if (g_gt_f.chr && g_gt_f.step < 3) { static const int T[3] = {250, 1000, 3500}; if (now - g_gt_f.t0 >= (uint64_t)T[g_gt_f.step]) {
        const uint64_t ec = RxCtrl(g_gt_f.chr); Log("GRABTEST +%d ms: enemy %p act 0x%X at %d cm | player act 0x%X", T[g_gt_f.step], (void*)g_gt_f.chr, ec ? ActIdOf(ec) : 0, RxDist(g_gt_f.chr, g_sq_p.chr), ActIdOf(g_sq_p.ctrl));
        if (ec && g_gt_thr && ActIdOf(ec) == g_gt_thr) g_gt_hit = 1;
        if (++g_gt_f.step >= 3) Log("GRABTEST RESULT: forced 0x%X, throw 0x%X %s", g_gt_f.id, g_gt_thr, g_gt_thr ? (g_gt_hit ? "REACHED (the catch connected: a real grab)" : "NOT reached (partial or whiffed catch)") : "(no throw known; judge by eye)"); } }
    if (g_gt_ms > 0 && g_sq_p.guardT0 && now - g_sq_p.guardT0 >= (uint64_t)g_gt_ms && (!g_gt_last || now - g_gt_last >= (uint64_t)g_gt_cd)) {
        SqEnemy* best = 0;
        for (int i = 0; i < SQ_SLOTS; ++i) { SqEnemy* e = &g_sq_e[i]; if (e->chr && e->alive && e->seenT == now && e->d <= g_gt_range && !GxNoGrab(kRxFileKey[e->file]) && SqFree(e->chr, (DWORD)now) && SqHas(SQ_B_GRAB, e->file) && (!best || e->d < best->d)) best = e; }
        if (best) {
            const SqMove* m; const int n = SqList(SQ_B_GRAB, best->file, &m); uint32_t pid = 0, pthr = 0; const char* how = "";
            if (GiHasAny(best->file)) {   // 1) the initiator of the fastest throw that has one (grab catch hitbox first)
                int bf = 0x7FFFFFFF; for (int i = 0; i < n; ++i) { const uint32_t ini = GiInitOf(best->file, m[i].id); const int fr = GiFirstOf(best->file, m[i].id); if (ini && fr && fr < bf) { bf = fr; pid = ini; pthr = m[i].id; } }
                how = "INITIATOR (catch) of the fastest throw";
            }
            if (!pid) {   // 2) no known link: a catch-like entry (no damage rows) - a throw alone is a partial animation
                uint32_t c[32]; int nc = 0; for (int i = 0; i < n && nc < 32; ++i) if (m[i].first == 0 && m[i].last == 0) c[nc++] = m[i].id;
                if (nc) { pid = c[RxRand(&g_sq_rng) % (uint32_t)nc]; how = "catch-like entry, link to its throw unknown"; }
            }
            if (!pid) { const uint32_t ld = GlOf(kRxFileKey[best->file]); if (ld) { pid = ld; how = "learned default grab"; } }
            g_gt_last = now;
            const int capHit = g_ga_grabcap > 0 && SqGrabActive() >= g_ga_grabcap;
            const int ok = (capHit || !pid) ? 0 : SqForceId(best->chr, pid, SQ_R17, now);
            if (ok) g_gr_until = now + 2500;
            Log("GRABTEST: guard held %d ms -> enemy %p (file %08X) at %d cm, forcing 0x%X (%s; throw 0x%X; %d grab entries in its table): %s", (int)(now - g_sq_p.guardT0), (void*)best->chr, best->file >= 0 ? kRxFileKey[best->file] : 0, best->d, pid, how, pthr, n, ok ? "FORCED" : capHit ? "refused (grab cap: another enemy is grabbing)" : "refused (busy / lane gap / higher-priority owner)");
            if (ok) g_gt_thr = pthr;
            if (ok) { g_gt_f.chr = best->chr; g_gt_f.t0 = now; g_gt_f.step = 0; g_gt_f.id = pid; g_gt_hit = 0; }
        } else { static uint64_t lastNo; if (now - lastNo > 3000) { lastNo = now; Log("GRABTEST: guard held but no free enemy with a grab within %d cm", g_gt_range); } }
    }
    // 17 anti-turtle (+ cap - 1) / 20 block-and-grab
    { const int guardMs = g_sq_p.guardT0 ? (int)(now - g_sq_p.guardT0) : 0;
      const int turtle = guardMs >= g_sq_turtle && SqAnyBusyNear(700, 0, now);
      InterlockedExchange(&g_ga_cap_delta, 0);   // 2026-12-05: turtling no longer lowers the attacker cap
      if (turtle && SqRoll(SQ_R17, now, &g_sq_rng)) {
          for (int ps = SqRoleFirst() ? 0 : 1, done = 0; ps < 2 && !done; ++ps) for (int i = 0; i < SQ_SLOTS && !done; ++i) { SqEnemy* e = &g_sq_e[i];   // pass 0: Breakers first (lean roll)
              if (ps == 0 && e->role != RO_BREAKER) continue;
              if (e->chr && e->alive && e->seenT == now && e->d <= 350 && SqForce(e->chr, SQ_B_GRAB, SQ_R17, now)) done = 1; }
      } else if (guardMs >= 300 && !turtle && SqAnyBusyNear(400, 0, now) && SqRoll(SQ_R20, now, &g_sq_rng)) {
          for (int ps = SqRoleFirst() ? 0 : 1, done = 0; ps < 2 && !done; ++ps) for (int i = 0; i < SQ_SLOTS && !done; ++i) { SqEnemy* e = &g_sq_e[i];   // pass 0: Breakers first (lean roll)
              if (ps == 0 && e->role != RO_BREAKER) continue;
              if (e->chr && e->alive && e->seenT == now && e->d <= 350 && SqForce(e->chr, SQ_B_GRAB, SQ_R20, now)) done = 1; }
      } }
    if (g_sq_p.kind != SQ_MK_GUARD || now - g_sq_pokeT > 3000) g_sq_pokes = 0;
    // 18 combo-to-heavy: several pokes blocked in a row -> a free enemy comes with its heavy
    if (g_sq_on[SQ_R18] && g_sq_pokes >= g_sq_pokes_need && SqRoll(SQ_R18, now, &g_sq_rng)) {
        SqEnemy* t = SqNearest(600, 0, 0, 1, now);
        if (t && SqHas(SQ_B_HEAVY, t->file)) { g_sq_pokes = 0; SqLater(t->chr, SQ_B_HEAVY, SQ_R18, now + (uint64_t)g_sq_react); }
    }
    // 24 feint and grab: you guard while one enemy winds up a slow attack -> it cancels, another one grabs
    if (g_sq_on[SQ_R24] && g_sq_p.kind == SQ_MK_GUARD && g_sq_p.guardT0 && now - g_sq_p.guardT0 >= 400 && SqRoll(SQ_R24, now, &g_sq_rng)) {
        SqEnemy* pr = 0;
        for (int i = 0; i < SQ_SLOTS && !pr; ++i) { SqEnemy* e = &g_sq_e[i];
            if (!e->chr || !e->alive || e->seenT != now || e->d > 500 || now - e->featT < 15000 || RxSkip(e->chr, now32) || !SqCancelPick(e->file, 1)) continue;
            const SqMove* hv = SqFind(SQ_B_HEAVY, e->file, e->id); if (!hv) hv = SqFind(SQ_B_DELAY, e->file, e->id); if (!hv) continue;
            const uint64_t ec = RxCtrl(e->chr); float fr = 0; if (!ec || !RxRdF(ec + 0x78, &fr) || !SqInWindup(fr, hv->first < 60 ? 60 : hv->first)) continue;
            pr = e; }
        if (pr) {
            SqEnemy* gb = 0;
            for (int i = 0; i < SQ_SLOTS && !gb; ++i) { SqEnemy* e = &g_sq_e[i];
                if (e != pr && e->chr && e->alive && e->seenT == now && e->d <= 350 && SqHas(SQ_B_GRAB, e->file) && SqFree(e->chr, now32)) gb = e; }
            if (gb && SqForceId(pr->chr, SqCancelPick(pr->file, RxRand(&g_sq_rng)), SQ_R24, now)) { pr->featT = now; SqLater(gb->chr, SQ_B_GRAB, SQ_R24, now + 250); }
        }
    }
    // 23 tag out: an enemy that attacked 2+ times in a row has just finished (no longer in a known attack move) -> it backs off, a waiting one comes
    // 2 don't eat the charge: you start a slow heavy of your own -> the nearest free enemy pokes before it lands
    // 16 break the loop: the same attack of yours 3 times in a row -> the nearest free enemy steps out (dodge / stance step of its file)
    if (g_sq_p.id != g_sq_p.prevId) {
        const SqMove* ph = SqFind(SQ_B_HEAVY, g_sq_p.file, pid);
        if (ph && ph->first >= 70 && g_sq_on[SQ_R2] && SqRoll(SQ_R2, now, &g_sq_rng)) {
            SqEnemy* t = SqNearest(450, 0, 0, 1, now); if (t) SqLater(t->chr, -1, SQ_R2, now + (uint64_t)g_sq_react); }
        if (pm >= 2100 && pm < 5000 && pm % 1000 >= 100 && pm % 1000 < 400) {
            if (pid == g_sq_loopId) ++g_sq_loopN; else { g_sq_loopId = pid; g_sq_loopN = 1; }
            if (g_sq_loopN >= 3 && g_sq_on[SQ_R16] && SqRoll(SQ_R16, now, &g_sq_rng)) {
                SqEnemy* t = SqNearest(500, 0, 0, 1, now); const uint32_t cid = t ? SqCancelPick(t->file, RxRand(&g_sq_rng)) : 0;
                if (cid && SqForceId(t->chr, cid, SQ_R16, now)) g_sq_loopN = 0; }
        }
    }
    for (int i = 0; i < SQ_SLOTS; ++i) { SqEnemy* e = &g_sq_e[i];
        if (!e->chr || !e->alive || e->seenT != now) continue;
        int last = -1; const int busy = RxBusyLast(e->file, e->id, &last) && e->motion < RX_REACT_MOTION;
        if (e->wasBusy && !busy && e->combo >= 2 && now - e->comboT < 1500 && g_sq_on[SQ_R23] && e->d <= 700 && SqRoll(SQ_R23, now, &g_sq_rng)) {
            const uint32_t cid = SqCancelPick(e->file, RxRand(&g_sq_rng));
            if (cid && SqForceId(e->chr, cid, SQ_R23, now)) { e->combo = 0; SqEnemy* t = SqNearest(900, 0, e->chr, 1, now); if (t) SqLater(t->chr, -2, SQ_R23, now + 250); } }
        e->wasBusy = busy;
        // 28 wounded retreat: a human under 25% HP backs off, another covers
        if ((SqFlags(e->file) & SQF_HUMAN) && e->d <= 600 && now - e->featT > 15000 && g_sq_on[SQ_R28] && SqHpPct(e->chr) <= 25 && SqFree(e->chr, now32) && SqRoll(SQ_R28, now, &g_sq_rng)) {
            const uint32_t cid = SqCancelPick(e->file, RxRand(&g_sq_rng));
            if (cid && SqForceId(e->chr, cid, SQ_R28, now)) { e->featT = now; SqEnemy* t = SqNearest(900, 0, e->chr, 1, now); if (t) SqLater(t->chr, -2, SQ_R28, now + 250); } }
    }
    // 36 mage behind the wall: you engage a big yokai (within 5 m) -> a ranged enemy far from you fires
    if (g_sq_on[SQ_R36] && SqNearest(500, SQF_BIG, 0, 0, now) && SqRoll(SQ_R36, now, &g_sq_rng)) {
        for (int i = 0; i < SQ_SLOTS; ++i) { SqEnemy* e = &g_sq_e[i];
            if (e->chr && e->alive && e->seenT == now && e->d >= 600 && (SqFlags(e->file) & SQF_RANGEDROLE) && SqForce(e->chr, SQ_B_RANGED, SQ_R36, now)) break; }
    }
    // 22 protect the archer
    { int close = 0; uint64_t archer = 0;
      for (int i = 0; i < SQ_SLOTS; ++i) { SqEnemy* e = &g_sq_e[i];
          if (e->chr && e->alive && e->seenT == now && e->d <= 400 && (SqFlags(e->file) & SQF_RANGEDROLE)) { close = 1; archer = e->chr; } }
      if (close) { SqEnemy* t = SqNearest(1000, 0, archer, 1, now); if (t && !(SqFlags(t->file) & SQF_RANGEDROLE) && SqRoll(SQ_R22, now, &g_sq_rng)) SqLater(t->chr, -2, SQ_R22, now + (uint64_t)g_sq_react); } }
    // (42 FlankFair removed 2026-12-05; 15 HeavyFeint, 19 AntiKite, 21 CrossFire, 25 AllyDown, 34 HuntingPack, 38 BeastFrenzy, 39 TunnelVision, 41 ChaseLane deleted 2026-12-08 - never fired in any test and they hold back aggression)
    // 27 off-angle: two enemies already press the front -> a spare human enemy off your front darts in (quick poke; real flanking walk needs the MOVE lever)
    if (g_sq_on[SQ_R27] && nearE && nearE->d <= 600) {
        float fx = 0, fz = 0;
        if (RxRdF(pl + 0x140, &fx) && RxRdF(pl + 0x148, &fz) && (fx * fx + fz * fz) > 0.25f) {
            int press = 0; SqEnemy* spare = 0; SqEnemy* spareSk = 0;
            for (int i = 0; i < SQ_SLOTS; ++i) { SqEnemy* e = &g_sq_e[i];
                if (!e->chr || !e->alive || e->seenT != now) continue;
                const float an = SqAngle(fx, fz, e->x - g_sq_p.x, e->z - g_sq_p.z);
                if (e->d <= 500 && an < 60.0f) ++press;
                else if (an >= 60.0f && e->d >= 250 && e->d <= 800 && (SqFlags(e->file) & SQF_HUMAN) && !(SqFlags(e->file) & (SQF_BIG | SQF_RANGEDROLE)) && SqFree(e->chr, now32)) { if (!spare) spare = e; if (!spareSk && e->role == RO_SKIRM) spareSk = e; } }
            if (press >= 2 && spare && SqRoll(SQ_R27, now, &g_sq_rng)) { if (spareSk && spareSk != spare && SqRoleFirst()) spare = spareSk;   /* lean: a Skirmisher is the spare */
                SqLater(spare->chr, -1, SQ_R27, now + (uint64_t)g_sq_react); SqLogf("off-angle: enemy %p at %d cm darts in, %d press the front", (void*)spare->chr, spare->d, press); }
        }
    }
    // pending forces (reaction delay)
    for (int i = 0; i < SQ_PEND; ++i) if (g_sq_pend[i].due && now >= g_sq_pend[i].due) {
        const uint64_t c = g_sq_pend[i].chr; const int r = g_sq_pend[i].rule, b = g_sq_pend[i].bucket; g_sq_pend[i].due = 0;
        if (RxAliveEnemy(c, pl)) SqForce(c, b, r, now);
    }
}

static int SqClampI(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static void SqLoadIni(const char* ini) {
    g_sq_enable = GetPrivateProfileIntA("SquadRules", "Enable", 0, ini) != 0; g_ga_grab_active = SqGrabActive;
    g_sq_log = GetPrivateProfileIntA("SquadRules", "Log", 0, ini) != 0;
    g_sq_react = SqClampI((int)GetPrivateProfileIntA("SquadRules", "ReactionMs", 300, ini), 0, 2000);
    g_sq_turtle = SqClampI((int)GetPrivateProfileIntA("SquadRules", "TurtleMs", 1500, ini), 300, 10000);
    g_sq_lanegap = SqClampI((int)GetPrivateProfileIntA("SquadRules", "LaneGapMs", 600, ini), 0, 10000);
    char k[64]; int on = 0;
    for (int r = 0; r < SQ_RN; ++r) {
        g_sq_on[r] = GetPrivateProfileIntA("SquadRules", kSqKey[r], 0, ini) != 0; on += g_sq_on[r];
        snprintf(k, sizeof k, "%sChance", kSqKey[r]); g_sq_ch[r] = SqClampI((int)GetPrivateProfileIntA("SquadRules", k, kSqDefChance[r], ini), 0, 100);
        snprintf(k, sizeof k, "%sCooldownMs", kSqKey[r]); g_sq_cd[r] = SqClampI((int)GetPrivateProfileIntA("SquadRules", k, kSqDefCd[r], ini), 0, 120000);
    }
    InterlockedExchange(&g_ga_hold_on, g_sq_enable);
    if (g_sq_enable && g_ga_enable) GaInstallTick();   // HOLD lives in the countdown hook
    InterlockedExchange(&g_sq_ready, 1);
    Log("SQUAD ini: Enable %d, Log %d, %d of %d rules on, ReactionMs %d, TurtleMs %d, LaneGapMs %d%s",
        g_sq_enable, g_sq_log, on, SQ_RN, g_sq_react, g_sq_turtle, g_sq_lanegap,
        g_sq_enable && !g_ga_enable ? " - WARNING: [GroupAI] Enable = 0 (the grab-active count is not fed)" : "");
}
// --- Settings ABI (console command 'sq what value', CE tables; the F10 menu has only the [AiMaster] switch) -------------------
// what: 0 Enable, 1 Log, 2..19 rule switches (2 + index in kSqKey), 20..37 chances (20 + index), 40..57 cooldowns ms (40 + index)
// read-only: 60..77 fired per rule, 80 holds issued, 81 forced moves, 82 no fitting move, 83 faults, 84 ready, 85 rules on, 86 unused (was the removed [Observe] switch, d154),
// 87 live fight size, 88 role lean %, 89 lean rolls honoured, 90 lean rolls skipped (TODO 3.18 / 3.19).  Set(80, 0) resets.
N3T_API int Nioh3Training_SquadGet(int what) {
    int kind, idx;
    if (what == 0) return g_sq_enable;
    if (what == 1) return g_sq_log;
    if (SqWhat(what, &kind, &idx)) return kind == 0 ? g_sq_on[idx] : kind == 1 ? g_sq_ch[idx] : kind == 2 ? g_sq_cd[idx] : (int)g_sq_n_fire[idx];
    switch (what) { case 80: return (int)g_sq_n_hold; case 81: return (int)g_sq_n_force; case 82: return (int)g_sq_n_nomove; case 83: return (int)g_sq_n_fault;
        case 84: return (int)g_sq_ready; case 85: { int k = 0; for (int r = 0; r < SQ_RN; ++r) k += g_sq_on[r]; return k; }
        case 87: return g_sq_fightN; case 88: return g_sq_lean; case 89: return (int)g_sq_n_lean_yes; case 90: return (int)g_sq_n_lean_no; }
    return -1;
}
N3T_API int Nioh3Training_SquadSet(int what, int value, int persist) {
    char key[64] = "", v[16]; int* var = 0, lo = 0, hi = 1, flip = 0, kind, idx;
    if (what == 86) return -1;   // d154: [Observe] removed
    if (what == 80 && value == 0) { for (int r = 0; r < SQ_RN; ++r) g_sq_n_fire[r] = 0; g_sq_n_hold = g_sq_n_force = g_sq_n_nomove = g_sq_n_fault = 0; g_sq_n_lean_yes = g_sq_n_lean_no = 0; return 0; }
    if (what == 0) { var = &g_sq_enable; snprintf(key, sizeof key, "Enable"); flip = 1; }
    else if (what == 1) { var = &g_sq_log; snprintf(key, sizeof key, "Log"); flip = 1; }
    else if (SqWhat(what, &kind, &idx) && kind == 0) { var = &g_sq_on[idx]; snprintf(key, sizeof key, "%s", kSqKey[idx]); flip = 1; }
    else if (SqWhat(what, &kind, &idx) && kind == 1) { var = &g_sq_ch[idx]; snprintf(key, sizeof key, "%sChance", kSqKey[idx]); hi = 100; }
    else if (SqWhat(what, &kind, &idx) && kind == 2) { var = &g_sq_cd[idx]; snprintf(key, sizeof key, "%sCooldownMs", kSqKey[idx]); hi = 120000; }
    else return -1;
    if (value == -1 && flip) value = !*var;
    *var = SqClampI(value, lo, hi);
    if (what == 0) { InterlockedExchange(&g_ga_hold_on, *var); if (*var && g_ga_enable) GaInstallTick(); }
    if (persist) {
        char ini[MAX_PATH]; TrIniPath(ini); snprintf(v, sizeof v, "%d", *var);
        if (!WritePrivateProfileStringA("SquadRules", key, v, ini)) Log("SQUAD set: saving %s FAILED (error %lu)", key, GetLastError());
    }
    Log("SQUAD set: %s = %d%s", key, *var, persist ? " (saved)" : "");
    return *var;
}
#endif  // RX_PURE_ONLY
