// spin_punish.h - [SpinPunish] the katana's Severing Spin is no opening move and no move to repeat (user 2026-12-24 22:07: "It has built in deflect frames at the start but right before the damage comes there is a window
// where player can be knocked out of severing spin .. it should be a move that players use after the enemy is stunned or on the floor"; 2026-12-25 08:03: "enemies are no better at responding .. I can just spam it").
// The move: skill AC06, animation 5513 in three acts of the samurai file C36664C0. 6334 = the start with the deflect (a deflected hit turns it into 63F6), 63DA = the rest, from frame 48. The controller's frame counter starts
// at 0 again in 63DA: frame of the animation = counter + 48. Its hits: one WITHOUT damage at frame 28-38 of 6334, a ball of 0.9 m in front of you (it shakes who stands against you), then the three blows at frames 98, 108 and
// 118, 4.5 m round you. Deflect and armour end at frame 65. You are free again at frame 140 and the next deflect comes 0.6 s after that at the earliest.
// What was wrong before (his log of 2026-12-25 00:28, 16 spins, 15 pokes, 3 of them hit you): the pokes began at 3.6 to 5 m with moves the enemies themselves begin at 3 to 3.7 m, so most fell short; who dodged the blow did
// nothing afterwards; everybody else was still in the stun of the last spin when the next one began. Now, for each enemy who is free:
//   1. he stands against you when it begins: he dodges at once, out of the contact hit;
//   2. the gap (frame 68 to 92): he pokes you if a poke of his really reaches from there; after a dodge as soon as that is over;
//   3. the blow: who is in the blade's way dodges it;
//   4. after the last blow you stand still for a quarter of a second: who was not hit hits you now, also from further away.
// 2026-12-28 (a tester: "SS can be spammed against enemies and they do nothing"; user 07:54: the first spin 50 % jump out of its radius before it hits, "any follow up severing spins enemies should definitely jump out of the way
// .. and then punish the player aggressively once damage dealing frames are up"). The logs of 24 spins say why nothing helped: the hit without damage at frame 28 reaches 4.7 m, not 0.9 (28 of 75 enemies were stunned by it,
// 0.67 s each), the blows reach 4.9 m, and a dodge of theirs is 1 to 2 m with no safe frames: 21 of 40 who dodged were hit all the same. So now, before 1 to 4:
//   0. the LEAP: his own step back, carried on (body+170, through the game's collision) until he is SP_OUT_CM away: before the contact hit, once more if he has walked back in before the blow. The first spin LeapPct of
//      them, any other one he has seen within 12 s everybody who can still move, out of the stun of the spin before as well. The way is tested first (walls, ledges); no step of his own = he stays.
//   5. the last blow is over: whoever leapt comes back at once, a long attack from there or a dash and a fast poke.
// 2026-12-28 17:18 (the tester again: "they generally still struggle to punish me for spamming it, they will just continue jumping back .. With Crouch Cancels and some good spacing, I am simply too far away"; user: "be more
// aggressive with shut down .. find where all the deflect frames are, area of effect of actual damage and what frames the player is vulnerable. Shut down the player"). The whole move, from its three rows and 34 spins:
//      frame   0 -  65   deflect (6334 only, so until 48) and armour: a blow does nothing, a shot hurts from frame 49 on
//      frame  28 -  38   the swing that stuns everybody within 4.7 m, no damage
//      frame  66 -  97   NOTHING protects you: half a second, 0.95 to 1.48 s after the button
//      frame  98 - 122   three blows, 4.5 m round you, 2 m high
//      from frame 96 on a crouch (6D5, 0.27 s) ends the move, and the next spin deflects from its first frame: whoever answers after the blow is too late. That is how it could be spammed.
//   So the answer has to come in frame 66 to 97 of every spin. Only 5 of 11 hits there threw you out of it: all of them by moves that push with 50 to 75 (word +16 of the hit, spin_break_gen.h), the others by lighter ones.
//   0a. somebody with a shot leaps out and shoots instead (the second spin of 12 s on);
//   0b. the STAB, in place of 2.: the hardest push of all his fast pokes that still fits, begun so that it lands at frame 71, the next man's at 76, 81, 86, and he is carried up to you on the way, from as far as 9 m. The second spin
//       of 12 s on up to four of them, without dice. After the last blow the same; if you broke it off with a crouch, nobody runs into the deflect of the next one, they wait for its gap.
// 2026-12-29 (user 09:02: "players using the more the merrier crouch cancel .. can still reliably spam .. we need to lock this down"; 09:07: hits that really stop it, big attacks timed for the gap, know the seal cancel).
//   Every hit he took inside a spin until then, 35 of them: whatever comes first up to frame 80 costs him HP and he spins on (13 of 14, pushes of 20 to 80 alike), whatever comes first from frame 81 on throws him out of it (all 13, one
//   for 30 HP). So the armour lasts longer than its event in the row (65) says, how hard a hit pushes does not matter, and the stabs aimed at 71 did nothing but scratch him. And a hit that came too early spoils the later ones: after
//   one up to frame 80 not one of five more up to frame 95 stopped him. So: the first one lands at 82, nobody before that.
//      0c. the BIG one: who is free when it begins has 1.2 s, enough for a heavy attack of his own begun so that it lands at 82. One of them, the others stab behind it.
//      the reach: a gaki bites from 1 m, not from 1.9: ten stabs of his kind, one hit. Now everybody is carried as near as his size asks for.
//      a shot is fired so late that it cannot arrive before frame 82.
//      the CANCEL: a summoning seal (act 28B4) or a crouch cuts the rest of the spin off at any time, the crouch cannot be hit for 10 frames and the next spin deflects from its first. So whoever cuts it short gets no swing into that
//      for SP_CALM_MS, then either the gap of the next spin or, if none comes, the answer. Until then only the plain crouch between frame 96 and 118 was known: after a seal they swung into the next deflect, before frame 90 they gave up.
//   They do not deflect it back: a deflect against a martial art crashed the game (deflect_ai.h, 2026-12-05).
// 2026-12-31 (user 09:57): each enemy has his own memory (seen.h) and keeps a spin for 12 s, not 30: "the second spin" above is the second one HE has seen.
// Whoever is stunned, on the floor, out of Ki or busy does nothing: against him the move is what it was. RepeatPct more on every chance for each spin of the last 12 s. Bosses with a defence of their own keep it.
// Pure part: tests/ai/spin_punish_test.c.
#pragma once
#include <stdint.h>
enum { SP_SKILL = 0xAC06, SP_MOTION = 5513, SP_REST = 0x63DA, SP_HAND = 48, SP_TOUCH = 28, SP_OPEN = 82, SP_BLOW = 98, SP_DONE = 125, SP_N = 16, SP_TOUCH_CM = 230, SP_BLADE_CM = 450,
    SP_DODGE_MS = 380,   // so long his dodge runs before he may go on from it
    SP_AFTER_MS = 900,   // so long after the move the answer may still begin
    SP_OUT_CM = 550, SP_IN_CM = 510, SP_LAST = 118, SP_AGAIN_MS = 12000,
    SP_STAB = 82, SP_STAB_END = 95, SP_NEXT = 4,   // the first stab lands here, not later than; each one so much after the one before (three times at most)
    SP_SWUNG = 40, SP_BIG = 36, SP_BIG_CM = 560, SP_FREE = 138,   // the harmless swing is over; a big attack has at least so many frames until it hits; from there he may begin before that swing; nobody leaves the spin sooner by himself
    SP_CARRY_CM = 26, SP_AT_CM = 190, SP_CALM_MS = 320 };   // so far he is carried in 1/60 s at the most, and to where; so long after a broken off spin they wait for another one
    // out of the spin / nearer than that is in it (the furthest hit of the logs: 490 cm); the last blow; another spin within this time = a follow-up
static int SpIs(int motion, uint32_t skill) { return motion == SP_MOTION && (skill & 0xFFFFu) == SP_SKILL; }
static int SpMax(int near_) { return near_ >= 4 ? 3 : 2; }
// ms until frame x of the animation. fr: the counter of the act he is in. rest: 0 = the first part, which runs at 1.2 of its speed and ends at frame 48 (660 ms), 1 = after it (the counter began at 0 again)
static int SpEta(int rest, float fr, int x) {
    if (fr < 0) fr = 0; if (rest) return (int)(((float)(x - SP_HAND) - fr) * 1000.0f / 61.0f);
    if (fr > (float)SP_HAND) fr = (float)SP_HAND; if (x <= SP_HAND) return (int)(((float)x - fr) * 1000.0f / 72.0f);
    return (int)(((float)SP_HAND - fr) * 1000.0f / 72.0f + (float)(x - SP_HAND) * 1000.0f / 61.0f); }
// the stab: as SpNow, k = how many are on their way already
static int SpStabNow(int rest, float fr, int fh, int k) { const int hit = fh * 1000 / 60; if (SpEta(rest, fr, SP_STAB_END) < hit) return -1; return SpEta(rest, fr, SP_STAB + SP_NEXT * (k > 2 ? 2 : k)) <= hit; }
static int SpStabRoom(int rest, float fr) { return SpEta(rest, fr, SP_STAB_END) * 60 / 1000; }   // frames a stab may still take until it hits
static int SpStabs(int near_, int recent) { return recent < 1 ? SpMax(near_) : near_ >= 5 ? 4 : near_ >= 3 ? 3 : near_ >= 2 ? 2 : 1; }
// a big attack may need so many frames: it has to land at SP_STAB, and who stands within the harmless swing begins after it
static int SpBigRoom(int rest, float fr, int d) { const int all = SpEta(rest, fr, SP_STAB) * 60 / 1000, late = SpEta(0, SP_SWUNG, SP_STAB) * 60 / 1000; return d >= SP_BIG_CM || all < late ? all : late; }
static int SpAt(int brk, float rad) { return brk <= 0 ? 100 : rad <= 80.0f ? 130 : SP_AT_CM; }   // how near he has to be: a bite, somebody of our size, a big one
// he left it before anybody can: a seal, a crouch, a burst break
static int SpCutShort(uint32_t act, float af) { return act == 0x28B4 || act == 0x28FD || (act >= 0x6D4 && act <= 0x6D7) || af < (float)SP_FREE; }
static int SpCarries(int d, int fh, int at) { return d - at - 90 <= SP_CARRY_CM * (fh - 2); }   // can he be up to you when a move with fh frames hits?
static int SpSpare(int cuts, float af) { return cuts > 0 && af >= 84.0f && af < 128.0f; }   // he cuts them short: whoever swings now would meet the next deflect. Has he not done it by 128, he is open
static int SpShots(int near_) { const int k = near_ >= 4 ? near_ / 2 : near_ == 3 ? 1 : 0; return k > 3 ? 3 : k; }   // two have to come with a blade: a shot may arrive in the armour or after the blow
// the answer after the last blow, from d cm: it lands when the blade has passed (frame 123) and he has come up to you, no step of it inside the blade's reach before
static int SpLateNow(int in, int rest, float fr, int fh, int d) { if (!in) return 1; const int way = d > SP_AT_CM ? d - SP_AT_CM : 0; return rest && SpEta(rest, fr, SP_LAST + 5) + way * 1000 / (SP_CARRY_CM * 60) <= fh * 1000 / 60; }
// nobody starts a swing now: it would land in the armour, do nothing and spoil the ones that could stop him (the quickest take 0.26 s)
static int SpHold(int rest, float fr) { return SpEta(rest, fr, SP_OPEN) > 260; }
static int SpDuckNow(int rest, float fr) { const int e = SpEta(rest, fr, SP_TOUCH); return !rest && e >= 90 && e <= 300; }   // out of the contact hit
static int SpDodgeNow(int rest, float fr) { const int e = SpEta(rest, fr, SP_BLOW); return e <= 330 && e >= 120; }
// the leap: how far this step has to carry him (cm), ms = since it began, all = how long it may take, own = what his own step does in that time. Even speed, over in time
static float SpCarry(float left, int ms, int all, int dt) { if (left <= 0 || ms >= all) return 0; float c = left * (float)dt / (float)(all - ms); if (c > left) c = left; const float most = (float)SP_CARRY_CM * (float)dt / 16.7f; return c > most ? most : c; }
static int SpLeapPct(int first, int again, int recent) { return recent > 0 ? again : first; }
static int SpLeapNow(int rest, float fr) { return !rest && SpEta(rest, fr, SP_TOUCH) >= 60; }                        // before the contact hit
static int SpLeapBlow(int rest, float fr) { const int e = SpEta(rest, fr, SP_BLOW); return rest && e >= 60 && e <= 420; }   // before the blow, for who is in it (again)
static int SpBack(int rest, float fr) { return rest && fr + (float)SP_HAND >= (float)SP_LAST + 1.0f; }                 // the last blow has passed: back in
static int SpMost(int near_) { return near_ >= 5 ? 4 : near_ >= 3 ? 3 : 2; }                                          // who answers a spin he leapt out of
static int SpChance(int pct, int more, int recent) { const int c = pct + more * recent; return pct <= 0 ? 0 : c > 95 ? 95 : c; }

#ifndef RX_PURE_ONLY
#include "scatter.h"
#include "spin_break_gen.h"
static int g_am_state;   // ai_master.h
static int g_sp_on = 1, g_sp_pct = 70, g_sp_more = 20, g_sp_dodge = 75, g_sp_reach = 900, g_sp_log = 1, g_sp_leap = 50, g_sp_leap2 = 100, g_sp_carry;
enum { SPW_NONE, SPW_BUSY, SPW_FAR, SPW_DICE, SPW_LATE, SPW_POKE, SPW_FAILED, SPW_N };
typedef struct { uint64_t c; int stab, shot, dodge, after, why, duck, near_, fh, brk; uint32_t mv; ULONGLONG dgT; int leap, tries; ULONGLONG lpT, noT; float dx, dz, left; int all, dash, at, big; } SpEn;   /* noT: no free way was found then; leap: 0 not asked, 1 he leaps, 2 no; lpT / dx / dz / left / all: the carry that runs; dash: 0 = away from you, 1 = up to you, 2 = the same but not before the blade has passed, 3 = to 4.5 m, 4 = up to you, but not before the harmless swing is over; at: how near; big: the stab is a heavy attack; near_: that was done */
    // stab / shot / dodge / after: 0 = not asked yet, 1 = he will, 2 = he does not, 3 = he has. dgT: when his dodge began. mv / fh / brk: the stab chosen for him, its first hit, how hard it pushes
static struct { int on, rest, done, afterN, shots, recent, kind, cut, big, cuts; /* cuts: so many spins in a row he cut short */ float af; uint32_t rng, use; ULONGLONG old[8], endT, t0; int oldw; uint64_t hp; SpEn e[SP_N]; struct { uint64_t c; uint32_t act; int st; } tr[SP_N]; } g_sp;
static volatile LONG g_sp_n[10];   // spins, pokes, you were hit out of it, spins that ran through, dodges, answers after the blow, you were hit after the blow
static void SpLoadIni(const char* ini) {
    g_sp_on = GetPrivateProfileIntA("SpinPunish", "Enable", 1, ini) != 0; g_sp_pct = EcClamp((int)GetPrivateProfileIntA("SpinPunish", "ChancePct", 70, ini), 0, 100); g_sp_more = EcClamp((int)GetPrivateProfileIntA("SpinPunish", "RepeatPct", 20, ini), 0, 100);
    g_sp_dodge = EcClamp((int)GetPrivateProfileIntA("SpinPunish", "DodgePct", 75, ini), 0, 100); g_sp_reach = EcClamp((int)GetPrivateProfileIntA("SpinPunish", "SpinReachCm", 900, ini), 200, 1500); g_sp_leap = EcClamp((int)GetPrivateProfileIntA("SpinPunish", "LeapPct", 50, ini), 0, 100); g_sp_leap2 = EcClamp((int)GetPrivateProfileIntA("SpinPunish", "LeapAgainPct", 100, ini), 0, 100); g_sp_log = GetPrivateProfileIntA("SpinPunish", "Log", 1, ini) != 0; memset(&g_sp, 0, sizeof g_sp);
    Log("SPINPUNISH ini: Enable %d, Severing Spin: %d %% for each enemy within %d cm to hit you between the deflect and the blow or right after it (at most 2 each time, 3 when four or more are near), %d %% dodge the contact hit and the blow, %d %% more for every spin of the last 12 s they have seen", g_sp_on, g_sp_pct, g_sp_reach, g_sp_dodge, g_sp_more); Log("SPINPUNISH leaps out of the spin: %d %% at the first one, %d %% at every other one within %d s", g_sp_leap, g_sp_leap2, SP_AGAIN_MS / 1000); }
// body+170 = an extra way for the next step of a body, added once through the same collision as walking and then cleared (SOFT_LOCK.md); found by the code that does it
static void SpInstall(void) { static int tried; if (tried) return; tried = 1; AiPat P[1]; P[0].p = "0F 10 87 70 01 00 00 48 8B 07 48 8D 55 90 48 8B CF F3 0F 7F 45 90 FF 50 40 E8 ?? ?? ?? ?? 48 8B CE 0F 28 00 F3 0F 7F 87 70 01 00 00"; AiFind(P, 1); g_sp_carry = P[0].hits == 1; Log("SPINPUNISH the leap %s", g_sp_carry ? "is ready" : "is a plain dodge: the game's way of moving a body was not found"); }
static __attribute__((noinline)) int SpPush(uint64_t c, float dx, float dz, float cm) { const uint64_t ct = RxCtrl(c); uint64_t b = 0; if (!g_sp_carry || !ct) return 0; if (!Rd64(ct + 0xA0, &b) || !b) if (!Rd64(ct + 0x20, &b) || !b) return 0;
    __try { volatile float* const w = (volatile float*)(b + 0x170); if (!(fabsf(w[0]) < 60.0f && fabsf(w[2]) < 60.0f)) return 0; w[0] += dx * cm; w[2] += dz * cm; return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { g_sp_carry = 0; return 0; } }
// the free way from him, away from you, else to a side of that: dir and how far (cm, at most need). The step is tested as every place of ours (scatter.h ScTrace): ground without a step or drop, nothing in the way
static float SpWay(const float* p, const float* pp, float need, float* dx, float* dz) {
    float ax = p[0] - pp[0], az = p[2] - pp[2]; const float l = hypotf(ax, az); if (l < 1) { ax = 1; az = 0; } else { ax /= l; az /= l; } static const float kA[7] = {0, 25, -25, 50, -50, 75, -75}; float best = 0; *dx = ax; *dz = az; ScInstall(); if (!g_sc_fn) return need;
    for (int i = 0; i < 7; ++i) { const float s = sinf(kA[i] / 57.29578f), c = cosf(kA[i] / 57.29578f), x = ax * c - az * s, z = az * c + ax * s; const float out = -l * c + sqrtf(l * l * c * c - l * l + (l + need) * (l + need));   /* so far that way until he is l + need from you */
        for (float w = out; w > 80.0f; w -= 120.0f) { float gy; if (!ScTrace(ScGameRay, p, p[0] + x * w, p[2] + z * w, &gy)) continue; const float got = hypotf(p[0] + x * w - pp[0], p[2] + z * w - pp[2]) - l; if (got > best) { best = got; *dx = x * w; *dz = z * w; } break; }
        if (best >= need - 5.0f) break; }
    return best; }
// may he leap? As SpAble, but also out of the stun of the spin before (hard = a follow-up), and out of a swing of his own. Not when out of Ki, dead, in a grab (RxForce), or for a boss with an answer of his own
static int SpLeapable(uint64_t c, ULONGLONG now, int hard, int* f) {
    uint16_t mo = 0; const DWORD now32 = (DWORD)now; const uint64_t r = RxRow(RxCtrl(c)); if (!r || !RxRd16(r + 0x20, &mo) || !RpnEligible(c, now32, f) || (g_rx_entering && g_rx_entering(c))) return 0;
    if (RxStateOf(c, now32) == RX_ST_REACT && !hard) return 0; uint64_t hp = 1, mx = 0; if (ActorHp(c, &hp, &mx) && mx && !hp) return 0;
    if (kSqFlags[*f] & SQF_HUMAN) { const float ki = PrKi(c); if (ki >= 0.0f && ki < 1.0f) return 0; } return 1; }
static int SpAble(uint64_t c, const SpEn* e, ULONGLONG now, int* f) {   // on his feet, free, and somebody who answers. In a dodge of ours he is free again after SP_DODGE_MS
    uint16_t mo = 0; const DWORD now32 = (DWORD)now; const uint64_t r = RxRow(RxCtrl(c)); if (!r || !RxRd16(r + 0x20, &mo)) return 0; const int st = RxStateOf(c, now32); if (st == RX_ST_REACT) return 0;
    if (BkDodgeMotion(mo)) { if (!e->dgT || now - e->dgT < SP_DODGE_MS) return 0; } else if (st != RX_ST_FREE && !BkNeutralMotion(mo)) return 0;   // who only holds his guard may
    if (!RpnEligible(c, now32, f) || (!e->dgT && FrcOwned(c, FRC_PRI_PUNISH, now32))) return 0; uint64_t hp = 1, mx = 0; if (ActorHp(c, &hp, &mx) && mx && !hp) return 0;
    if (kSqFlags[*f] & SQF_HUMAN) { const float ki = PrKi(c); if (ki >= 0.0f && ki < 1.0f) return 0; } return 1; }
static int SpBrk(uint32_t file, uint32_t id) { for (int i = 0; i < SB_N; ++i) if (kSb[i].file == file && kSb[i].id == id) return kSb[i].brk; return 0; }   // 0 = a bite, a latch: its hit is no plain blow
static void PlBody(uint32_t key, float* rad, float* high);   // spawn_plan.h
static int SpAtOf(uint64_t c, int brk) { uint32_t k = 0; float r = 80.0f, h = 0; if (RxRd32(c, &k)) PlBody(k >> 4, &r, &h); return SpAt(brk, r); }
// one of his fast pokes whose first hit comes within `room` frames: the one that pushes hardest (hard = 1; random among those within 10 of it), else the fastest (within 4 frames). 0 = none
static uint32_t SpStabOf(uint64_t c, int f, int room, int hard, int* fhOut, int* brkOut) {
    if (f < 0 || f >= RX_NFILES || kRxFileKey[f] == 0x95A50CA1u) return 0; const uint32_t key = kRxFileKey[f]; uint32_t id[64]; int fh[64], br[64], n = 0, best = hard ? 0 : 1000;
    for (int i = 0; i < FP_N && n < 64; ++i) { const FpRow* r = &kFp[i]; if (r->file != key || r->fh > room) continue; const RxLearn* e = RxLearnFind(&g_rx_lt, f, r->id); if ((r->ns && !(e && e->n)) || RpnOwnMotion(c, r->id) != (int)r->mo) continue;
        id[n] = r->id; fh[n] = r->fh; br[n] = SpBrk(key, r->id); if (hard ? br[n] > best : fh[n] < best) best = hard ? br[n] : fh[n]; ++n; }
    if (hard && best > 60) best = 60;   // any plain blow stops him: not always the same move
    int m = 0; for (int i = 0; i < n; ++i) if (hard ? br[i] >= best - 10 : fh[i] <= best + 4) { id[m] = id[i]; br[m] = br[i]; fh[m++] = fh[i]; } if (!m) return 0; const int k = (int)(RxRand(&g_sp.rng) % (uint32_t)m); *fhOut = fh[k]; *brkOut = br[k]; return id[k]; }
// a heavy attack of his own whose first hit comes after SP_BIG to `room` frames: no grab, no shot, no burst attack. 0 = none
static uint32_t SpBigOf(uint64_t c, int f, int room, int* fhOut) {
    if (f < 0 || f >= RX_NFILES || kRxFileKey[f] == 0x95A50CA1u) return 0; const SqMove* m; const int n = SqList(SQ_B_HEAVY, f, &m); uint32_t id[48]; int fh[48], k = 0; uint16_t now = 0; { const uint64_t r = RxRow(RxCtrl(c)); if (!r || !RxRd16(r + 0x20, &now)) return 0; }
    for (int i = 0; i < n && k < 48; ++i) { if (m[i].first < SP_BIG || m[i].first > room || SqFind(SQ_B_GRAB, f, m[i].id) || SqFind(SQ_B_RANGED, f, m[i].id)) continue; const int mo = RpnOwnMotion(c, m[i].id); if (mo <= 0 || RxEngineMotion(mo) || SlNoGun(now, mo) || BuNow(RxCtrl(c), f, m[i].id)) continue;
        const RxLearn* e = RxLearnFind(&g_rx_lt, f, m[i].id); if ((SqFlags(f) & SQF_SHARED) && !(e && e->n)) continue; id[k] = m[i].id; fh[k++] = m[i].first; }
    if (!k) return 0; const int q = (int)(RxRand(&g_sp.rng) % (uint32_t)k); *fhOut = fh[q]; return id[q]; }
// a shot, a throw, a spit of his: only what his own table holds; of a file that many kinds share only what has been seen from it. Bow and gun only in his hands (slots.h SlNoGun, asked by RxForce). 0 = he has none
static uint32_t SpShotOf(uint64_t c, int f) {
    if (f < 0 || f >= RX_NFILES || kRxFileKey[f] == 0x95A50CA1u) return 0; const SqMove* m; const int n = SqList(SQ_B_RANGED, f, &m); uint32_t id[32]; int k = 0; uint16_t now = 0; { const uint64_t r = RxRow(RxCtrl(c)); if (!r || !RxRd16(r + 0x20, &now)) return 0; }
    for (int i = 0; i < n && k < 32; ++i) { const int mo = RpnOwnMotion(c, m[i].id); if (mo <= 0 || RxEngineMotion(mo) || SlNoGun(now, mo) || SqFind(SQ_B_GRAB, f, m[i].id)) continue; const RxLearn* e = RxLearnFind(&g_rx_lt, f, m[i].id); if ((SqFlags(f) & SQF_SHARED) && !(e && e->n)) continue; if (e && e->n >= 3 && RxMedian(e) < 350) continue; id[k++] = m[i].id; }
    return k ? id[RxRand(&g_sp.rng) % (uint32_t)k] : 0; }
static int SpGo(uint64_t c, uint32_t id, const float* pp, DWORD now32) { if (pp) FkTurnTo(c, pp[0], pp[2]); g_ga_free_c = c; const int ok = RxForce(c, id, "spin", 0); g_ga_free_c = 0; if (ok) FrcClaim(c, FRC_PRI_PUNISH, now32); return ok; }
// he leaps: his own step back (else to a side), turned so that back is the free way, and carried so far that he is SP_OUT_CM from you when `ms` are over
static int SpLeap(uint64_t c, SpEn* e, int f, const float* pp, int bd, int ms, ULONGLONG now, const char* what) {
    float p[3], dx, dz; for (int i = 0; i < 3; ++i) if (!RxRdF(c + 0x110 + 4 * i, &p[i])) return 0; const float need = (float)(SP_OUT_CM - bd); if (need < 40.0f) return 0; const float got = SpWay(p, pp, need, &dx, &dz); if (got < 80.0f && got < need - 40.0f) { e->noT = now; return 0; }
    const float way = hypotf(dx, dz), l = way > 1 ? way : 1; const uint64_t ct = RxCtrl(c); const uint32_t id = BoBack(c, f, ct ? ActIdOf(ct) : 0); if (!id) return 0; const float at[3] = {p[0] - dx / l * 300.0f, p[1], p[2] - dz / l * 300.0f}; if (!SpGo(c, id, at, (DWORD)now)) return 0;
    e->lpT = e->dgT = now; e->dx = dx / l; e->dz = dz / l; e->left = way > 1 ? way : need; e->all = ms < 120 ? 120 : ms > 420 ? 420 : ms; e->leap = 1; e->dash = 0; ++e->tries; InterlockedIncrement(&g_sp_n[7]);
    static int nl; if (nl++ < 400) Log("SPINPUNISH enemy %p at %d cm LEAPS %s: step 0x%X, %.0f cm in %d ms -> %.0f cm from you", (void*)c, bd, what, id, e->left, e->all, (float)bd + got); return 1; }
// the carry of everybody who leaps or dashes, every frame. What his own step does counts: the rest of the way is measured from where he is
static void SpCarryTick(const float* pp, ULONGLONG now) {
    static ULONGLONG was; int dt = was ? (int)(now - was) : 16; was = now; if (dt < 1) return; if (dt > 50) dt = 50;
    for (int i = 0; i < SP_N; ++i) { SpEn* e = &g_sp.e[i]; if (!e->c || !e->lpT || e->left <= 0) continue; if (e->dash == 4 && g_sp.on && g_sp.af < (float)SP_SWUNG) continue; const int ms = (int)(now - e->lpT); if (ms > e->all) { e->left = 0; continue; } float x, z; if (!RxAliveEnemy(e->c, 0) || !RxRdF(e->c + 0x110, &x) || !RxRdF(e->c + 0x118, &z) || (now - e->lpT > 60 && RxStateOf(e->c, (DWORD)now) == RX_ST_REACT)) { e->left = 0; continue; }
        if (e->dash == 2 && g_sp.on && g_sp.af < (float)SP_LAST + 4.0f) continue;   // the blade is still round you
        const float d = hypotf(x - pp[0], z - pp[2]), rest = e->dash ? d - (e->dash == 3 ? 450.0f : (float)(e->at ? e->at : SP_AT_CM)) : (float)SP_OUT_CM - d; if (rest < 5.0f) { e->left = 0; continue; } if (e->dash && d > 1.0f) { e->dx = (pp[0] - x) / d; e->dz = (pp[2] - z) / d; } const float s = SpCarry(rest < e->left ? rest : e->left, ms, e->all, dt); if (s > 0 && SpPush(e->c, e->dx, e->dz, s)) e->left -= s; } }
// up to you: is the way there free?
static int SpInWay(const float* p, const float* pp, int bd, int at) { if (bd <= at + 60) return 0; ScInstall(); if (!g_sc_fn) return 1; const float k = (float)(bd - at) / (float)bd; float gy; return ScTrace(ScGameRay, p, p[0] + (pp[0] - p[0]) * k, p[2] + (pp[2] - p[2]) * k, &gy); }
static void SpIn(uint64_t c, SpEn* e, const float* pp, int bd, int ms, int how, ULONGLONG now) { float p[3]; for (int i = 0; i < 3; ++i) if (!RxRdF(c + 0x110 + 4 * i, &p[i])) return; e->left = 0; const int at = e->at ? e->at : SP_AT_CM; if (!SpInWay(p, pp, bd, at)) return; e->dash = how; e->lpT = now; e->left = (float)(bd - (how == 3 ? 450 : at)); e->all = ms < 60 ? 60 : ms; }
static int SpGets(uint64_t c, const float* pp, int bd, int fh, int at) { if (bd <= at + 90) return 1; if (!SpCarries(bd, fh, at) || !g_sp_carry) return 0; float p[3]; for (int i = 0; i < 3; ++i) if (!RxRdF(c + 0x110 + 4 * i, &p[i])) return 0; return SpInWay(p, pp, bd, at); }
static int SpRoll(int pct) { return (int)(RxRand(&g_sp.rng) % 100u) < SpChance(pct, g_sp_more, g_sp.recent); }
// what everybody does from the start of a spin to half a second after it, each change once: the only way to see afterwards why nobody answered
static void SpTrace(uint64_t me, ULONGLONG now, float af) {
    static int nl; if (!g_sp_log || nl >= 2500) return; const int ms = (int)(now - g_sp.t0); uint64_t hp = 0, mx = 0; if (ActorHp(me, &hp, &mx)) { if (g_sp.hp && hp < g_sp.hp) { ++nl; Log("SPINTRACE +%d ms, frame %.0f: YOU lost %llu HP", ms, af, (unsigned long long)(g_sp.hp - hp)); } g_sp.hp = hp; }
    uint64_t l[RX_LIST_GUARD]; const int n = RxNear(l, RX_LIST_GUARD, me, 900); for (int i = 0; i < n; ++i) { if (!RxAliveEnemy(l[i], me)) continue; int s = -1; for (int k = 0; k < SP_N && s < 0; ++k) if (g_sp.tr[k].c == l[i] || !g_sp.tr[k].c) s = k; if (s < 0) continue;
        const uint64_t ct = RxCtrl(l[i]), r = RxRow(ct); uint16_t mo = 0; if (!r || !RxRd16(r + 0x20, &mo)) continue; const uint32_t a = ActIdOf(ct); const int st = RxStateOf(l[i], (DWORD)now); if (g_sp.tr[s].c && g_sp.tr[s].act == a && g_sp.tr[s].st == st) continue;
        g_sp.tr[s].c = l[i]; g_sp.tr[s].act = a; g_sp.tr[s].st = st; ++nl; Log("SPINTRACE +%d ms, frame %.0f: enemy %d (%p) at %d cm, act 0x%X motion %u, %s", ms, af, s, (void*)l[i], RxDist(l[i], me), a, mo, st == RX_ST_REACT ? "HIT" : BkDodgeMotion(mo) ? "dodge" : st == RX_ST_FREE ? "free" : "busy"); } }
static void SpOver(uint16_t mo, int react, float af) {   // the move has ended
    const int hit = mo >= 30000 || react, out = hit && af < (float)SP_DONE; g_sp.on = 0; g_sp.kind = hit; g_sp.cut = 0; InterlockedIncrement(&g_sp_n[out ? 2 : hit ? 6 : 3]); }
static void SpSay(void) {
    static int nl; int w[SPW_N] = {0}, dg = 0, af = 0; for (int i = 0; i < SP_N; ++i) if (g_sp.e[i].c) { ++w[g_sp.e[i].why]; dg += g_sp.e[i].dgT != 0; af += g_sp.e[i].after == 3; }
    if (nl++ < 300) Log("SPINPUNISH the spin is over: %s | stabs in the gap %d, dodged %d, answered after the blow %d, leaps of all so far %ld, shots %d, all of them %ld | no stab: stunned or busy %d, out of reach %d, the dice said no %d, too late %d, did not start %d, enough others %d (so far %ld spins: %ld stabs, %ld dodges, %ld answers after the blow; you were knocked out of it %ld times, hit after the blow %ld times, you cut %ld short)",
        g_sp.kind ? "you were hit" : "nobody hit you", w[SPW_POKE], dg, af, g_sp_n[7], g_sp.shots, g_sp_n[8], w[SPW_BUSY], w[SPW_FAR], w[SPW_DICE], w[SPW_LATE], w[SPW_FAILED], w[SPW_NONE], g_sp_n[0], g_sp_n[1], g_sp_n[4], g_sp_n[5], g_sp_n[2], g_sp_n[6], g_sp_n[9]); }
static void SpTick(void) {   // after IfTick, before SlotTick
    g_ga_free_c = 0; if (!g_sp_on || !g_am_state) { g_sp.on = 0; g_sp.endT = 0; return; }
    const uint64_t me = PlayerChar(), pc = me ? RxCtrl(me) : 0, row = pc ? RxRow(pc) : 0; uint16_t mo = 0; uint32_t sk = 0; float fr = 0; const ULONGLONG now = GetTickCount64(); const DWORD now32 = (DWORD)now; { float q[4]; if (me && PlayerPos(q)) SpCarryTick(q, now); }   // also when it is over already: whoever is on his way gets there
    const int in = row && RxRd16(row + 0x20, &mo) && RxRd32(row + 0xDC, &sk) && SpIs(mo, sk), react = row && !in && (mo >= 30000 || RxIsReact(mo)); static float af;
    if (!in) { if (g_sp.on) { SpOver(mo, react, af); g_sp.endT = now; const uint32_t a = row ? ActIdOf(pc) : 0;
            if (row && !react && SpCutShort(a, af)) { g_sp.cut = 1; ++g_sp.cuts; InterlockedIncrement(&g_sp_n[9]); for (int i = 0; i < SP_N; ++i) if (g_sp.e[i].dash == 1 || g_sp.e[i].dash == 4) g_sp.e[i].left = 0;   // nobody slides on into the next deflect
                static int nl; if (nl++ < 400) Log("SPINPUNISH you cut it short at frame %.0f (act 0x%X, %s): nobody swings for %d ms, it may be the next spin", af, a, a == 0x28B4 || a == 0x28FD ? "a seal" : a >= 0x6D4 && a <= 0x6D7 ? "a crouch" : "something else", SP_CALM_MS); } else g_sp.cuts = 0; } if (!g_sp.endT) return; if (react && !g_sp.kind) { g_sp.kind = 1; InterlockedIncrement(&g_sp_n[6]); InterlockedDecrement(&g_sp_n[3]); }
        SpTrace(me, now, af); if (react || now - g_sp.endT > SP_AFTER_MS || !me) { SpSay(); g_sp.endT = 0; return; } if (g_sp.cut && now - g_sp.endT < SP_CALM_MS) { g_if_safe = 1; return; } if (af < 90.0f && !g_sp.cut) return; fr = 200; }   // he broke it off before the blow: nothing to answer
    const int rest = !in || ActIdOf(pc) == SP_REST; if (in) { RxRdF(pc + 0x78, &fr); af = rest ? fr + SP_HAND : fr; } g_sp.af = af;
    if (in && (!g_sp.on || (g_sp.rest && !rest))) { SpInstall(); if (g_sp.endT || g_sp.on) SpSay(); memset(g_sp.e, 0, sizeof g_sp.e); memset(g_sp.tr, 0, sizeof g_sp.tr); g_sp.done = g_sp.afterN = g_sp.shots = g_sp.kind = g_sp.cut = g_sp.big = 0; g_sp.hp = 0; g_sp.endT = 0; g_sp.t0 = now; g_sp.on = 1; g_sp.use = g_se.use; g_sp.old[g_sp.oldw++ & 7] = now; InterlockedIncrement(&g_sp_n[0]); if (!g_sp.rng) g_sp.rng = (uint32_t)now ^ 0x5E5E1234u;
        g_sp.recent = -1; for (int i = 0; i < 8; ++i) g_sp.recent += g_sp.old[i] && now - g_sp.old[i] < SP_AGAIN_MS; if (g_sp.recent < 1) g_sp.cuts = 0; } g_sp.rest = rest; if (in) SpTrace(me, now, af);
    uint64_t l[RX_LIST_GUARD]; const int n = RxNear(l, RX_LIST_GUARD, me, g_sp_reach); if (!n) return; const int spare = in && SpSpare(g_sp.cuts, af); if (SpHold(rest, fr) || spare) g_if_safe = 1;
    const int toBlow = SpEta(rest, fr, SP_BLOW), duck = SpDuckNow(rest, fr), dn = SpDodgeNow(rest, fr), lp = in && SpLeapNow(rest, fr), lb = in && SpLeapBlow(rest, fr), bk = !in || SpBack(rest, fr); float pp[4]; const int hp = PlayerPos(pp); int ways = 0;
    for (int used = 0; used < n; ++used) {   // the nearest first
        int b = -1, bd = 1 << 30; for (int i = 0; i < n; ++i) if (l[i]) { const int d = RxDist(l[i], me); if (d < 0) { l[i] = 0; continue; } if (d < bd) { bd = d; b = i; } } if (b < 0) return; const uint64_t c = l[b]; l[b] = 0; if (!RxAliveEnemy(c, me)) continue;
        int s = -1; for (int i = 0; i < SP_N && s < 0; ++i) if (g_sp.e[i].c == c || !g_sp.e[i].c) s = i; if (s < 0) continue; SpEn* e = &g_sp.e[s]; e->c = c; int f = -1; g_sp.recent = SePrior(c, SE_SPIN, g_sp.use, now, SP_AGAIN_MS);   // how many of them he has seen himself
        // 0. out of it: asked once a spin; whoever leapt goes on doing so until the last blow
        if (hp && (lp || lb) && e->stab != 3 && e->shot != 3 && bd < SP_IN_CM && now - e->lpT > 380 && now - e->noT > 150) { const int hard = g_sp.recent > 0; if (!e->leap) { if (SpLeapable(c, now, hard, &f)) e->leap = (int)(RxRand(&g_sp.rng) % 100u) < SpLeapPct(g_sp_leap, g_sp_leap2, g_sp.recent) ? 1 : 2; }
            if (e->leap == 1 && e->tries < 4 && ways >= 2) continue;   // his turn comes in the next frame: the search for a free way costs up to 700 line tests in a narrow place
            if (e->leap == 1 && e->tries < 4 && SpLeapable(c, now, hard || e->tries, &f) && ++ways && SpLeap(c, e, f, pp, bd, SpEta(rest, fr, lp ? SP_TOUCH : SP_BLOW) - 20, now, lp ? "before the contact hit" : "before the blow")) continue; }
        if (e->leap == 1 && !e->tries && !lp) e->leap = 2;   // no step of his own, or no way out: as before
        const int more = g_sp.recent > 0, able = SpAble(c, e, now, &f);
        // 0a. a shot, once a spin: not in the air before frame 60 or so, or it scratches the armour and spoils the stabs
        if (in && more && hp && able && !e->shot && !e->stab && bd >= 450 && toBlow >= 250 && g_sp.shots < SpShots(n) && now - e->lpT > SP_DODGE_MS) { e->shot = SpShotOf(c, f) ? 1 : 2; g_sp.shots += e->shot == 1; }   // he will: he stays outside and waits
        if (e->shot == 1 && (!in || toBlow < 120)) e->shot = 2;
        if (e->shot == 1) { if (!hp || !able || SpEta(rest, fr, SP_OPEN) > 330) continue; e->shot = 2; const uint32_t id = SpShotOf(c, f); if (id && SpGo(c, id, pp, now32)) { e->shot = 3; e->left = 0; InterlockedIncrement(&g_sp_n[8]); static int nl; if (nl++ < 300) Log("SPINPUNISH enemy %p at %d cm shoots: 0x%X, %d ms before your blow", (void*)c, bd, id, toBlow); continue; } }
        // 0b. the stab into the gap
        if (in && hp && able && e->shot != 3 && e->stab < 2 && toBlow > 60) { if (e->why == SPW_BUSY) e->why = SPW_NONE;
            if (!e->mv && !g_sp.big) { int fh = 0; const uint32_t id = SpBigOf(c, f, SpBigRoom(rest, fr, bd), &fh); if (id) { e->mv = id; e->fh = fh; e->brk = 100; e->big = 1; e->at = SpAtOf(c, 100); g_sp.big = 1; } }   // 0c. one big one
            if (!e->mv || SpStabNow(rest, fr, e->fh, g_sp.done) < 0) { if (e->big) { e->big = 0; g_sp.big = 0; } e->mv = SpStabOf(c, f, SpStabRoom(rest, fr), 1, &e->fh, &e->brk); e->at = SpAtOf(c, e->brk); if (!e->mv) { e->stab = 2; e->why = SpStabOf(c, f, 99, 0, &e->fh, &e->brk) ? SPW_LATE : SPW_FAR; e->mv = 0; } }
            const int go = e->mv && g_sp.done < SpStabs(n, g_sp.recent) ? SpStabNow(rest, fr, e->fh, g_sp.done) : 0;
            if (go == 1) { if (!e->stab) { e->stab = more || SpRoll(g_sp_pct) ? 1 : 2; if (e->stab == 2) e->why = SPW_DICE; }
                if (e->stab == 1 && e->big && !SpGets(c, pp, bd, e->fh, e->at)) { e->big = 0; e->mv = 0; g_sp.big = 2; continue; }   // no way for the big one: a quick one, looked at in the next frame
                if (e->stab == 1 && e->brk > 0 && e->at < SP_AT_CM && !SpGets(c, pp, bd, e->fh, e->at)) e->at = SP_AT_CM;   // not all the way: a weapon reaches the rest
                if (e->stab == 1 && !SpGets(c, pp, bd, e->fh, e->at)) { e->stab = 2; e->why = SPW_FAR; }   // it would fall short: too far for the carry, or a wall or a drop between you
                if (e->stab == 1) { if (!SpGo(c, e->mv, pp, now32)) { e->stab = 2; e->why = SPW_FAILED; } else { e->stab = 3; e->why = SPW_POKE; ++g_sp.done; InterlockedIncrement(&g_sp_n[1]); SpIn(c, e, pp, bd, e->fh * 1000 / 60 - 30, e->big ? 4 : 1, now);
                    static int nl; if (nl++ < 400) Log("SPINPUNISH enemy %p at %d cm: %s 0x%X (push %d, first hit frame %d), %d ms before your blow, carried %.0f cm%s, %d spin(s) of the last 12 s seen before this one", (void*)c, bd, e->big ? "BIG" : "stab", e->mv, e->brk, e->fh, toBlow, e->left, e->leap == 1 ? ", back out of his leap" : "", g_sp.recent); continue; } } }
            else if ((more || e->leap == 1) && e->mv && !e->near_ && (bd > 650 || (bd > 470 && !SpCarries(bd, e->fh, e->at))) && af >= 38.0f && SpEta(rest, fr, SP_STAB) - e->fh * 1000 / 60 > 250) { e->near_ = 1; const uint32_t da = BoDash(c, f, ActIdOf(RxCtrl(c))); if (da && SpGo(c, da, pp, now32)) { e->dgT = now - 130; SpIn(c, e, pp, bd, 240, 3, now); continue; } } }   // too far away for the stab alone (a quick one after a leap too): closer first, the blade is not out yet
        if (e->leap == 1 && !bk) continue;   // he stays out until the last blow is over
        if (e->shot == 3) continue;
        // 4. / 5. the last blow is over: a fast one, carried up to you
        if ((bk || (toBlow < 0 && in)) && !spare) { if (!hp || !able || e->after || g_sp.afterN >= SpMost(n)) continue; int fh = -1, br = 0; const uint32_t id = SpStabOf(c, f, 45, 0, &fh, &br); if (!id) { e->after = 2; continue; }
            e->at = SpAtOf(c, br);
            if (!SpLateNow(in, rest, fr, fh, bd)) continue; if (br > 0 && e->at < SP_AT_CM && !SpGets(c, pp, bd, fh, e->at)) e->at = SP_AT_CM; if (!SpGets(c, pp, bd, fh, e->at)) { e->after = 2; continue; } if (!more && e->leap != 1 && !SpRoll(g_sp_pct + 10)) { e->after = 2; continue; } if (!SpGo(c, id, pp, now32)) { e->after = 2; continue; }
            e->after = 3; ++g_sp.afterN; InterlockedIncrement(&g_sp_n[5]); SpIn(c, e, pp, bd, fh * 1000 / 60 - 20, 2, now); static int nl; if (nl++ < 300) Log("SPINPUNISH enemy %p at %d cm: 0x%X after your blow (push %d, first hit frame %d, you are at frame %.0f, carried %.0f cm)%s", (void*)c, bd, id, br, fh, af, e->left, e->leap == 1 ? ", out of his leap" : ""); continue; }
        if (!able) { if (!e->stab && e->why == SPW_NONE) e->why = SPW_BUSY; continue; }
        if (duck && bd <= SP_TOUCH_CM && !e->duck) { e->duck = 1; if (SpRoll(g_sp_dodge)) { const uint32_t id = RpnDodgePick(c, f, RxRand(&g_sp.rng)); if (id && SpGo(c, id, 0, now32)) { e->dgT = now; InterlockedIncrement(&g_sp_n[4]); static int nl; if (nl++ < 300) Log("SPINPUNISH enemy %p at %d cm: dodge 0x%X out of the contact hit", (void*)c, bd, id); continue; } } }
        if (dn && bd <= SP_BLADE_CM && e->stab != 3 && !e->dodge) { e->dodge = 1; if (SpRoll(g_sp_dodge)) { const uint32_t id = RpnDodgePick(c, f, RxRand(&g_sp.rng)); if (id && SpGo(c, id, 0, now32)) { e->dgT = now; InterlockedIncrement(&g_sp_n[4]);
            static int nl; if (nl++ < 300) Log("SPINPUNISH enemy %p at %d cm: dodge 0x%X, %d ms before your blow", (void*)c, bd, id, toBlow); continue; } } }
    } }
#endif
