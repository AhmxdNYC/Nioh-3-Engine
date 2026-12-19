// human #152657 (ops #152660, TASK pc #152665): aggression knob [BossAI] AttackCooldownPct (100 = stock, off; 50 = half cooldown = more
// aggressive; clamp 10..400). Source: notes/boss-ai-action.md BA3c (static, Nioh3.mem.bin v2.02):
//   start-cooldown 9BACFC(C, idx): group = 9BAD80(C, idx) (= entry[idx].+0x24, 0 when idx is out of range);
//     group < 0  -> FC3860 sets recast[idx] only;  group >= 0 -> FC3860 for every entry j with entry[j].+0x24 == group.
//   FC3860: recast[j] = (float)entry[j].+0x1A (s16) / 60.0 (floor 0). recast floats at [C+0x14F0], entries [C+0x1FE0] 0x44 B, count u8 C+0x1FF8.
// We call the original, then scale exactly the entries it wrote by pct/100. The per-frame tick (27487D, AiTimer120's site) is not touched:
// a shorter recast means the weighted pick (4A1014 gate 'recast > 0 -> fail') can choose the set again sooner.
// Pick order (notes/boss-ai-ktbt.md, #155584/#155592): PickPlan 49FC4C tests eligibility first, then 9BACFC(old) sets the old set's recast,
// then starts the new one: the set that just ended can be re-picked once in that same pick, then waits recast (scaled here).
// Every AI controller that starts an act set goes through 9BACFC. TASK #152716: [BossAI] AttackCooldownScope = boss (default) | all.
// boss: only a controller that is the brain of a current boss is scaled. C is that brain: brain = [[actor+0x3B0]+0x50] (notes/boss-ai-target.md,
// BrainGetTargetByKind 2081D8(brain,1) = the AI's own actor). The game thread (AcdBossTick, training.c) publishes every 250 ms the bosses the rest of
// TR already treats as the fight: live Training boss slots (BvActor / PstIsBossActor) + every actor on the boss HP bar rows (KbCollect, the KIBREAK
// watch / result card check, + the Boss Match actor). No id lists. The same table gives the boss name for the AGGRO log (existing name table,
// Nioh3Training_BossName). A boss's very first act set in the <=250 ms before its bar row appears stays stock (I: the pre-fight intro/walk-in).
// Pure part (AcdClampPct / AcdScaleSet / AcdTrampoline) is unit tested in tests/boss_ai_cd_test.c; the game glue is AcdInstall below.
#pragma once
#include <stdint.h>
#include <string.h>
#include "../../shared/pattern_skip.h"  /* #163749: PSkip_Off on a pattern miss (also when a test includes this header alone) */

#define ACD_ENTRY_SIZE 0x44
#define ACD_OFF_RECAST 0x1A  // s16, 1/60 s
#define ACD_OFF_GROUP 0x24   // s16
static int AcdClampPct(int pct) { return pct < 10 ? 10 : pct > 400 ? 400 : pct; }
#include "../../shared/ea_abi.h"  // AcdBoss, ACD_SCOPE_*, ACD_BOSS_MAX (TASK #195909)
// 'all' (any case, spaces trimmed) = every AI character; anything else (boss, empty, typo) = bosses only, the safe default.
static int AcdScopeParse(const char* v) {
    if (!v) return ACD_SCOPE_BOSS;
    while (*v == ' ' || *v == '\t') ++v;
    const char a[] = "all"; int i = 0;
    for (; i < 3; ++i) if (!v[i] || (v[i] | 0x20) != a[i]) return ACD_SCOPE_BOSS;
    for (v += 3; *v; ++v) if (*v != ' ' && *v != '\t' && *v != '\r' && *v != '\n') return ACD_SCOPE_BOSS;
    return ACD_SCOPE_ALL;
}
// One published boss: its brain (the C 9BACFC gets), actor, character id (0 = unknown) and log name.
static int AcdFindIn(const AcdBoss* l, int n, uint64_t ai, AcdBoss* out) {
    for (int i = 0; ai && i < n; ++i) if (l[i].ai == ai) { if (out) *out = l[i]; return 1; }
    return 0;
}
// 1 = scale this controller's act sets: scope all, or the controller is a published boss brain.
static int AcdWants(int scope, int isBoss) { return scope == ACD_SCOPE_ALL || isBoss; }
static int AcdGroupOf(const uint8_t* ent, int count, int idx) {
    if (idx < 0 || idx >= count) return 0;
    int16_t g; memcpy(&g, ent + (size_t)idx * ACD_ENTRY_SIZE + ACD_OFF_GROUP, 2); return g;
}
// Scale the recast timers the native start just wrote (same selection rule as 9BACFC). Returns how many entries were scaled;
// *group / *before / *after describe idx (for the log). pct 100 or an out-of-range idx: nothing changes.
static int AcdScaleSet(float* recast, const uint8_t* ent, int count, int idx, int pct, int* group, float* before, float* after) {
    *group = 0; *before = *after = 0.0f;
    if (!recast || !ent || idx < 0 || idx >= count) return 0;
    const int g = AcdGroupOf(ent, count, idx);
    *group = g; *before = recast[idx];
    if (pct == 100) { *after = recast[idx]; return 0; }
    const float k = (float)pct / 100.0f;
    int n = 0;
    for (int j = 0; j < count; ++j) {
        if (g < 0 ? j != idx : AcdGroupOf(ent, count, j) != g) continue;
        if (recast[j] > 0.0f) { recast[j] *= k; ++n; }
    }
    *after = recast[idx];
    return n;
}
// Trampoline for 9BACFC. Its first 13 bytes are 85 D2 / 78 7F / 89 54 24 10 / 53 / 48 83 EC 20 (test edx,edx; js +7F; mov [rsp+10],edx;
// push rbx; sub rsp,20). The js is relative, so it is rebuilt as js rel32 to an absolute jmp to site+0x83 (the native 'ret' at 9BAD7F).
static const uint8_t kAcdPrologue[13] = {0x85, 0xD2, 0x78, 0x7F, 0x89, 0x54, 0x24, 0x10, 0x53, 0x48, 0x83, 0xEC, 0x20};
#define ACD_TR_SIZE 48
static void AcdTrampoline(uint8_t* tr, uint64_t site) {
    uint8_t* p = tr;
    *p++ = 0x85; *p++ = 0xD2;                                            // test edx, edx
    *p++ = 0x0F; *p++ = 0x88; uint8_t* js = p; p += 4;                    // js rel32 -> neg stub
    memcpy(p, kAcdPrologue + 4, 9); p += 9;                               // mov [rsp+10],edx; push rbx; sub rsp,20
    *p++ = 0xFF; *p++ = 0x25; memset(p, 0, 4); p += 4; memcpy(p, &(uint64_t){site + 13}, 8); p += 8;  // jmp [rip] -> site+13
    const int32_t rel = (int32_t)(p - (js + 4)); memcpy(js, &rel, 4);
    *p++ = 0xFF; *p++ = 0x25; memset(p, 0, 4); p += 4; memcpy(p, &(uint64_t){site + 4 + 0x7F}, 8); p += 8;  // neg: jmp [rip] -> 9BAD7F
}


// TASK #152797: the act-set recast above is not what spaces attacks (live A/B pc #152797: pct 30 vs 100 = 26 vs 26 attack starts / 90 s on
// Yamagata R1CBC). Static, Nioh3.mem.bin v2.02 (notes/boss-ai-action.md BA3f): the AI attack timer C+0xF9C (int) is.
//   AI update 2732B8 -> 2757A8(C, dt) at 2733FB, once per AI frame (its only caller): F9C <= 0 -> C+0x1FBD = 1 and F9C = C+0x14C;
//   else F9C -= (int)dt * rate, rate = C+0x140/0x144/0x148 by tier C+0x1AA4 (paused while AI flags 0x1A/0x1B are set); on use
//   (flag 0x25F + 0x1A) or F9C == C+0x130 it reloads F9C = C+0x134 + rand(C+0x13C) (= record+0x34A .. +0x34C, 9DDE00).
//   End of the same update 275ADC: C+0x1FBD -> C+0x3B5 = 1 ("may attack", read by the any-AI-wants-to-attack scan 816F10) + C+0x50B = 1.
//   BT AddAttackTimerNode (237596C -> 200AECC) adds to F9C; the BT value query 274C04 reads it (case at 274DA7).
// Knob: the same pct scales this countdown's time: dt * 100/pct for the scoped AI (pct 30 -> the timer runs 3.3x faster). The 2757A8 prologue
// (mov [rsp+8],rbx; mov [rsp+10],rsi; push rdi; sub rsp,20 = 15 bytes, no relative operand) is copied to a trampoline.
static const uint8_t kAtkPrologue[15] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20};
#define ATK_TR_SIZE 29
#define ATK_OFF_TIMER 0xF9C
static float AtkScaleDt(float dt, int pct) { return pct == 100 || pct <= 0 ? dt : dt * 100.0f / (float)pct; }
static void AtkTrampoline(uint8_t* tr, uint64_t site) {
    memcpy(tr, kAtkPrologue, sizeof kAtkPrologue);
    uint8_t* p = tr + sizeof kAtkPrologue;
    *p++ = 0xFF; *p++ = 0x25; memset(p, 0, 4); p += 4; memcpy(p, &(uint64_t){site + sizeof kAtkPrologue}, 8);  // jmp [rip] -> site+15
}
// Per-AI expiry clock for the ATKT log (live proof: the interval between expiries must match the interval between attack starts).
#define ATK_CLOCKS 16
typedef struct { uint64_t c; uint32_t t; } AtkClock;
// Returns ms since this AI's previous expiry (0 = first one seen) and records now. Oldest slot is reused when full.
static uint32_t AtkClockLap(AtkClock* k, int n, uint64_t c, uint32_t now) {
    int free_i = -1, old_i = 0;
    for (int i = 0; i < n; ++i) {
        if (k[i].c == c) { const uint32_t d = now - k[i].t; k[i].t = now; return d ? d : 1; }
        if (!k[i].c && free_i < 0) free_i = i;
        if (k[i].c && now - k[i].t > now - k[old_i].t) old_i = i;
    }
    const int i = free_i >= 0 ? free_i : old_i; k[i].c = c; k[i].t = now; return 0;
}

// TASK #153005 lever 3 (behaviour clock algo+0x1AB8 scaled at 27D5C8 / 27ED3C) was removed by TASK #153322: measured flat on
// Minamoto no Yoritomo (RESULT #153333, 25 vs 42 attack starts) and one ON arm froze him in behaviour 0 for 67 s (notes/boss-ai-gap-153165.md).
// Scaling one AI clock (1AB8) while the SetTimer timers (+0x1098) and motions run stock breaks their native ordering. Do not re-add.

// TASK #153400 (human #153397 'make one based on data'; cx-ops #153384 / #153399, notes/boss-ai-recovery.md section 4): lever 4, the boss's
// "may decide again" frame. There is no recovery timer: the AI's 'move over' signal (BrainCondition 34 and the act-set end 49E364) is
// state+0x330 & 0xA, set in 0x47FCEC when the action frame clock passes s16 row+0xEA of the current row (bit 0x2, row+0x18 bit 19) or of the
// sub action (bit 0x8). On Yoritomo R7B35 EA = 158-300 frames, mostly after the move's own end, so he only decides after the full recovery.
// Knob [BossAI] AttackRecoveryPct: the three loads of row+0xEA return EA * pct/100 for the scoped AI (pct 50 = the boss may pick its next
// attack half-way through that window). The swing itself (motion, hit frames) is not touched. 100 = stock, the hook is not installed.
//   0x48008D movsx eax,word [rdi+0xEA] (crossing test)   0x4800D4 movsx edx,word [rdi+0xEA] (past test, cl = r12b is live)
//   0x4801CC movsx eax,word [rsi+0xEA] (sub action)      state = rbx, actor = [state+0xE0] (= AcdBoss.actor, the boss list)
// Each 7-byte load becomes call <near stub> + 2 nops. The stub keeps rcx/rdx/r8-r11 (and rdx unless it is the output), aligns the stack,
// calls EaGet(state, row) and returns the value in eax or edx. Flags are dead at all three sites (the next instruction rewrites them).
#define EA_OFF_FRAME 0xEA
#define EA_OFF_ACTOR 0xE0
static const uint8_t kEaLoad[3][7] = {{0x0F, 0xBF, 0x87, 0xEA, 0x00, 0x00, 0x00}, {0x0F, 0xBF, 0x97, 0xEA, 0x00, 0x00, 0x00},
                                      {0x0F, 0xBF, 0x86, 0xEA, 0x00, 0x00, 0x00}};
// Scaled decide frame: ea <= 0 (none / named-mark sentinel) or pct 100 stays as is; else ea*pct/100, at least 1.
static int EaScale(int ea, int pct) {
    if (ea <= 0 || pct == 100 || pct <= 0) return ea;
    const int v = (int)((long long)ea * pct / 100);
    return v < 1 ? 1 : v > 0x7FFF ? 0x7FFF : v;
}
// TASK #153902 (pc #153902, coverage cx-pc/1 #153892): fallback decide frame. The native move-over bit 0x2 / 0x8 is set only when u32
// row+0x18 bit 19 is set (0x480105 / 0x4801C2 'mov eax,[row+0x18]; bt rax,0x13; jae') and EA >= 0. 7 bosses (Yasha, Yoshitsune, Enki,
// Onmoraki, Onryoki, Ryomen Sukuna, Red Kappa) have EA 0xFFFF (-1) on every attack, so lever 4 had nothing to scale. For such a row (bit 19
// clear or EA < 0) the decide frame is taken from the row's OWN transition list instead: the action object (state+0xE8 main / state+0x2E8
// sub, its +0x20 = this row) holds it at +0x50 (pointer array) / u16 +0x58 first / u16 +0x5A count (0x3103B8 own list, layer 0;
// notes/next-act-146322.md). Fallback frame = the latest end frame +0x0E of an enabled record (+0x19 != 0xFF, !(u64 +0x48 & 0x2000000)),
// marks -100..-106 resolved to the row words like 0x20FD30, kept when 0 < f < 0x7FFF: the last frame at which the move can still chain on
// its own; after it only the recovery plays. That frame is scaled like EA (EaScale). Only attack rows (auto_movelist kind A: own hitbox rows
// = action u16 +0x4A, attack block row+0x13C / +0x142, or GreatAttack row u16 +0x04 bit 0x2000), so hit reactions / stagger keep their
// stock end. Same rule for every boss, from the game's data; no boss list. EA rows (bit 19 and EA >= 0) are untouched.
#define EA_BIT19 (1u << 19)
#define EA_OFF_ACT_MAIN 0xE8
#define EA_OFF_ACT_SUB 0x2E8
static const uint8_t kEaBit[2][8] = {{0x8B, 0x47, 0x18, 0x48, 0x0F, 0xBA, 0xE0, 0x13}, {0x8B, 0x46, 0x18, 0x48, 0x0F, 0xBA, 0xE0, 0x13}};
static inline int16_t EaS16(const uint8_t* p, int o) { int16_t v; memcpy(&v, p + o, 2); return v; }
static inline uint16_t EaU16(const uint8_t* p, int o) { uint16_t v; memcpy(&v, p + o, 2); return v; }
// Native EA path: bit 19 and EA >= 0 (EA 0 = decides from frame 0, nothing to cut). Everything else may take the fallback.
static int EaNative(uint32_t f18, int ea) { return (f18 & EA_BIT19) && ea >= 0; }
// regression #154037: the fallback only makes a boss decide EARLIER (pct < 100). pct >= 100 ('calmer') never moves a row that had no
// native move-over onto one; those rows keep the stock end (EA rows still scale through EaScale).
static int EaFallbackOn(int pct) { return pct > 0 && pct < 100; }
// Record frame -> frame, marks -100..-106 -> row words (0x20FD30 switch); a negative result counts as none.
static int EaRowMark(const uint8_t* row, int f) {
    static const int16_t off[7] = {0x100, 0x24, 0x102, 0xE8, 0xEA, 0x26, 0xEE};
    if (f <= -100 && f >= -106) f = EaS16(row, off[-100 - f]);
    return f;
}
static int EaAttackRow(const uint8_t* row, unsigned nhit) {
    return nhit > 0 || EaU16(row, 0x13C) != 0xFFFF || EaU16(row, 0x142) != 0xFFFF || (EaU16(row, 0x04) & 0x2000);
}
// Latest enabled end frame of the row's own records (n pointers), -1 if none.
static int EaFallbackFrame(const uint8_t* row, const uint8_t* const* rec, int n) {
    int best = -1;
    for (int i = 0; i < n; ++i) {
        const uint8_t* r = rec[i];
        uint64_t fl;
        if (!r) continue;
        memcpy(&fl, r + 0x48, 8);
        if (r[0x19] == 0xFF || (fl & 0x2000000)) continue;
        const int f = EaRowMark(row, EaS16(r, 0x0E));
        if (f > 0 && f < 0x7FFF && f > best) best = f;
    }
    return best;
}
// TASK #160312 second tier: an attack row with neither a native EA nor an own record end (every own record window open to motion end, all
// row marks -1: Red Kappa, Onryoki, most of Enki / Onmoraki / Yoki ...) takes the end of its OWN last timed damaging hitbox row instead:
// action+0x40 pointer array / u16 +0x48 first / u16 +0x4A count (accessor 0x2E98F0, same header as the +0x50 records); a row is timed when
// start +0x08 != 0xFFFF (untimed rows belong to spawned objects, 0x35A3DF) and damaging when power +0x10 or element +0x12 is set; end = +0x0A,
// or +0x08 + +0x0C when +0x0A is 0xFFFF (0x907FC0). After that frame the move deals no more damage of its own; only the recovery plays.
// On rows that do carry an EA the authored decide frame is at or after this frame on 98% of 7048 attack rows (median +38 frames,
// notes/boss-aggro-coverage.md), so the hits always play out. This frame is NOT scaled below itself: the boss may decide right after its
// last hit, never during the swing. -1 if none.
static int EaHitEndFrame(const uint8_t* const* hb, int n) {
    int best = -1;
    for (int i = 0; i < n; ++i) {
        const uint8_t* h = hb[i];
        if (!h) continue;
        const uint16_t start = EaU16(h, 0x08), endf = EaU16(h, 0x0A);
        if (start == 0xFFFF || !(EaU16(h, 0x10) || EaU16(h, 0x12))) continue;
        const int f = endf != 0xFFFF ? endf : start + EaU16(h, 0x0C);
        if (f > 0 && f < 0x7FFF && f > best) best = f;
    }
    return best;
}
// Stub for one site. rowIsRsi: row in rsi (else rdi). outEdx: result to edx (else eax). Returns its size (<= 64).
// btTail (TASK #153902, the two bit-19 sites): result in eax (zero-extended) and the stub ends with 'bt rax,0x13' right before ret, so
// the native 'jae' that follows the replaced 'mov eax,[row+0x18]; bt rax,0x13' sees the carry from the returned flags word.
static int EaStubEx(uint8_t* out, int rowIsRsi, int outEdx, uint64_t fn, int btTail);
static int EaStub(uint8_t* out, int rowIsRsi, int outEdx, uint64_t fn) { return EaStubEx(out, rowIsRsi, outEdx, fn, 0); }
static int EaStubEx(uint8_t* out, int rowIsRsi, int outEdx, uint64_t fn, int btTail) {
    uint8_t* p = out;
    *p++ = 0x51;                                      // push rcx
    if (!outEdx) *p++ = 0x52;                         // push rdx
    *p++ = 0x41; *p++ = 0x50; *p++ = 0x41; *p++ = 0x51; *p++ = 0x41; *p++ = 0x52; *p++ = 0x41; *p++ = 0x53;  // push r8..r11
    const uint8_t frame = outEdx ? 0x20 : 0x28;       // ret + 5 or 6 pushes: keep rsp 16-aligned at the call
    *p++ = 0x48; *p++ = 0x83; *p++ = 0xEC; *p++ = frame;  // sub rsp, frame
    *p++ = 0x48; *p++ = 0x89; *p++ = 0xD9;            // mov rcx, rbx (state)
    *p++ = 0x48; *p++ = 0x89; *p++ = rowIsRsi ? 0xF2 : 0xFA;  // mov rdx, rsi|rdi (row)
    *p++ = 0x48; *p++ = 0xB8; memcpy(p, &fn, 8); p += 8;  // mov rax, EaGet
    *p++ = 0xFF; *p++ = 0xD0;                         // call rax
    if (outEdx) { *p++ = 0x89; *p++ = 0xC2; }         // mov edx, eax
    if (btTail) { *p++ = 0x89; *p++ = 0xC0; }         // mov eax, eax (zero-extend like the native 32-bit load)
    *p++ = 0x48; *p++ = 0x83; *p++ = 0xC4; *p++ = frame;  // add rsp, frame
    *p++ = 0x41; *p++ = 0x5B; *p++ = 0x41; *p++ = 0x5A; *p++ = 0x41; *p++ = 0x59; *p++ = 0x41; *p++ = 0x58;  // pop r11..r8
    if (!outEdx) *p++ = 0x5A;                         // pop rdx
    *p++ = 0x59;                                      // pop rcx
    if (btTail) { *p++ = 0x48; *p++ = 0x0F; *p++ = 0xBA; *p++ = 0xE0; *p++ = 0x13; }  // bt rax, 0x13 (flags survive ret)
    *p++ = 0xC3;                                      // ret
    return (int)(p - out);
}
// Boss list lookup by actor (the state's owning character).
static int AcdFindActorIn(const AcdBoss* l, int n, uint64_t actor, AcdBoss* out) {
    for (int i = 0; actor && i < n; ++i) if (l[i].actor == actor) { if (out) *out = l[i]; return 1; }
    return 0;
}

// TASK #153194 (lever 4, human #153157 'AI first'; notes/boss-ai-ktbt.md s3/s6, boss-ai-pacing.md s2): the 12 AI timers algo+0x1098[12]
// (count down; KTBT graphs gate picks on them, 'timer[i] <= 0'). Written by two BT leaves (3,574 nodes), static, Nioh3.mem.bin v2.02:
//   SetTimer       8B158F5E  Update 8DCA20(node, ctx, algo): 8DCA40(algo, idx=node+0x18, v=node+0x1C)          timer[idx] = v
//   SetTimerRandom B82A54C1  Update 35F158(node, ctx, algo): 35F17C(algo, idx=node+0x18, lo=node+0x1C, hi=node+0x20) timer[idx] = lo + rand(hi-lo)
//   Both setters sit right after their leaf (call rel32 0x0A -> leaf+0x20), check idx <= 11, and also write the online flag copy +0x10D4[idx]
//   when algo+0x1420 == 1 - so we call the native setter with scaled values instead of touching the timers ourselves.
// Knob: the same [BossAI] AttackCooldownPct, same rule as the other waits: a set timer lasts pct/100 as long (pct 50 = half the wait,
// pct 200 = twice). Values <= 0 (0 = 'ready now', -1 = off) are passed unchanged; a positive value never becomes 0. Bosses only (the task's
// scope), whatever AttackCooldownScope says. The event-script writer 2FADA2 is not touched. Each leaf (0x1D bytes, ends in ret) gets
// mov rax,<C leaf>; jmp rax at its entry; the setter after it stays native and is what the C leaf calls.
#define TMR_OFF_TIMERS 0x1098
#define TMR_INNER 0x20
static int TmrScaleVal(int v, int pct) {
    if (pct == 100 || pct <= 0 || v <= 0) return v;
    const long long r = ((long long)v * pct + 50) / 100;
    return r < 1 ? 1 : r > 0x7FFFFFFF ? 0x7FFFFFFF : (int)r;
}
// leaf 8DCA20 + the head of setter 8DCA40 (through the timer store)
static const uint8_t kTmrSet[0x30] = {0x48, 0x83, 0xEC, 0x28, 0x8B, 0x51, 0x18, 0x49, 0x8B, 0xC0, 0x44, 0x8B, 0x41, 0x1C, 0x48, 0x8B,
                                      0xC8, 0xE8, 0x0A, 0x00, 0x00, 0x00, 0xB0, 0x01, 0x48, 0x83, 0xC4, 0x28, 0xC3, 0xCC, 0xCC, 0xCC,
                                      0x83, 0xFA, 0x0B, 0x77, 0x14, 0x48, 0x63, 0xD2, 0x44, 0x89, 0x84, 0x91, 0x98, 0x10, 0x00, 0x00};
static const uint8_t kTmrSetDlc2[0x30] = {0x48, 0x83, 0xEC, 0x28, 0x8B, 0x51, 0x18, 0x49, 0x8B, 0xC0, 0x44, 0x8B, 0x41, 0x1C, 0x48, 0x8B,
                                          0xC8, 0xE8, 0x0A, 0x00, 0x00, 0x00, 0xB0, 0x01, 0x48, 0x83, 0xC4, 0x28, 0xC3, 0xCC, 0xCC, 0xCC,
                                          0x83, 0xFA, 0x0B, 0x77, 0x14, 0x48, 0x63, 0xD2, 0x44, 0x89, 0x84, 0x91, 0xB0, 0x10, 0x00, 0x00};
// leaf 35F158 + the head of setter 35F17C (through 'sub r9d,r8d; cmp r9d,2' on v2.02, or 'sub r9d,r8d; mov edx,r9d; call' on DLC2)
static const uint8_t kTmrRnd[0x48] = {0x48, 0x83, 0xEC, 0x28, 0x44, 0x8B, 0x49, 0x20, 0x49, 0x8B, 0xC0, 0x44, 0x8B, 0x41, 0x1C, 0x8B,
                                      0x51, 0x18, 0x48, 0x8B, 0xC8, 0xE8, 0x0A, 0x00, 0x00, 0x00, 0xB0, 0x01, 0x48, 0x83, 0xC4, 0x28,
                                      0xC3, 0xCC, 0xCC, 0xCC, 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48,
                                      0x83, 0xEC, 0x20, 0x48, 0x63, 0xF2, 0x41, 0x8B, 0xF8, 0x48, 0x8B, 0xD9, 0x83, 0xFE, 0x0B, 0x77,
                                      0x44, 0x45, 0x2B, 0xC8, 0x41, 0x83, 0xF9, 0x02};
static const uint8_t kTmrRndDlc2[0x48] = {0x48, 0x83, 0xEC, 0x28, 0x44, 0x8B, 0x49, 0x20, 0x49, 0x8B, 0xC0, 0x44, 0x8B, 0x41, 0x1C, 0x8B,
                                          0x51, 0x18, 0x48, 0x8B, 0xC8, 0xE8, 0x0A, 0x00, 0x00, 0x00, 0xB0, 0x01, 0x48, 0x83, 0xC4, 0x28,
                                          0xC3, 0xCC, 0xCC, 0xCC, 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48,
                                          0x83, 0xEC, 0x20, 0x48, 0x63, 0xFA, 0x41, 0x8B, 0xF0, 0x48, 0x8B, 0xD9, 0x83, 0xFF, 0x0B, 0x77,
                                          0x31, 0x45, 0x2B, 0xC8, 0x41, 0x8B, 0xD1, 0xE8};
#define TMR_RND_INNER 0x24
// mov rax, fn; jmp rax (12 bytes)
static void TmrJmp(uint8_t out[12], uint64_t fn) { out[0] = 0x48; out[1] = 0xB8; memcpy(out + 2, &fn, 8); out[10] = 0xFF; out[11] = 0xE0; }

#ifndef ACD_NO_GAME
#ifndef TR_HAVE_IS_DLC2
static inline int TrIsDlc2(void) { return 0; }
#endif
static inline uint32_t AcdOffTimer(void) { return TrIsDlc2() ? 0xFB4u : ATK_OFF_TIMER; }
static inline uint32_t AcdOffRole(void) { return TrIsDlc2() ? 0x1AE4u : 0x1AA4u; }
static inline uint32_t AcdOffWant(void) { return TrIsDlc2() ? 0x3BAu : 0x3B5u; }
typedef void (*AcdStartFn)(uint64_t, int);
static AcdStartFn g_acd_orig;
static volatile LONG g_acd_pct = 100, g_acd_scope = ACD_SCOPE_BOSS, g_acd_state, g_acd_logs, g_acd_faults;
static DWORD g_acd_log_t;
static SRWLOCK g_acd_lock = SRWLOCK_INIT;
static AcdBoss g_acd_boss[ACD_BOSS_MAX]; static int g_acd_nboss;
// Game thread: replace the published boss list (AcdBossTick). The hook reads it under the shared lock.
static void AcdPublish(const AcdBoss* l, int n) {
    if (n < 0) n = 0; if (n > ACD_BOSS_MAX) n = ACD_BOSS_MAX;
    AcquireSRWLockExclusive(&g_acd_lock); if (n) memcpy(g_acd_boss, l, (size_t)n * sizeof *l); g_acd_nboss = n; ReleaseSRWLockExclusive(&g_acd_lock);
}
static int AcdFindBoss(uint64_t ai, AcdBoss* out) {
    AcquireSRWLockShared(&g_acd_lock); const int r = AcdFindIn(g_acd_boss, g_acd_nboss, ai, out); ReleaseSRWLockShared(&g_acd_lock); return r;
}
static __attribute__((noinline)) void AcdScaleSafe(uint64_t c, int idx, int pct, const AcdBoss* boss) {
    __try {
        const int dlc2 = TrIsDlc2();
        const int count = *(volatile uint8_t*)(c + (dlc2 ? 0x2080u : 0x1FF8u));
        float* recast = *(float* volatile*)(c + (dlc2 ? 0x1520u : 0x14F0u));
        const uint8_t* ent = *(const uint8_t* volatile*)(c + (dlc2 ? 0x2068u : 0x1FE0u));
        int g; float x, y;
        const int n = AcdScaleSet(recast, ent, count, idx, pct, &g, &x, &y);
        if (n) {
            const DWORD now = GetTickCount();
            const LONG k = InterlockedIncrement(&g_acd_logs);
            if (k <= 20 || now - g_acd_log_t >= 2000) {
                g_acd_log_t = now;
                char who[96];
                if (boss) snprintf(who, sizeof who, "%s (chr %u)", boss->name[0] ? boss->name : "boss", boss->chr);
                else snprintf(who, sizeof who, "not a boss");
                Log("AGGRO: %s set idx=%d group=%d recast %.2f->%.2f s (entries=%d) ai=%p actor=%p pct=%d #%ld", who, idx, g, x, y, n, (void*)c,
                    (void*)(boss ? boss->actor : 0), pct, k);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (InterlockedIncrement(&g_acd_faults) <= 5) Log("AGGRO: scale faulted %08lX ai=%p idx=%d (recast left native)", GetExceptionCode(), (void*)c, idx);
    }
}
static void AcdStart(uint64_t c, int idx) {
    g_acd_orig(c, idx);
    const int pct = (int)g_acd_pct;
    if (pct == 100 || !c) return;
    AcdBoss b; const int isBoss = AcdFindBoss(c, &b);
    if (AcdWants((int)g_acd_scope, isBoss)) AcdScaleSafe(c, idx, pct, isBoss ? &b : 0);
}
static const char* AcdScopeName(int scope) { return scope == ACD_SCOPE_ALL ? "all AI characters" : "bosses only"; }
// Fail closed: installs only when pct != 100 and the 13 prologue bytes match v2.02 exactly. pct and scope are live (a reload to 100 makes it a no-op).
static int AcdInstall(int pct_ini, int scope) {
    const int pct = AcdClampPct(pct_ini);
    InterlockedExchange(&g_acd_pct, pct); InterlockedExchange(&g_acd_scope, scope);
    if (g_acd_state) { Log("AGGRO: pct=%d scope=%s (hook %s)", pct, AcdScopeName(scope), g_acd_state == 1 ? "installed" : "unavailable"); return g_acd_state == 1; }
    if (pct == 100) { Log("AGGRO: off (AttackCooldownPct 100 = stock act-set recast)"); return 0; }
    const uintptr_t rva = Grva(0x9BACFC);  // 0 = pattern not found on this build
    uint8_t* site = (uint8_t*)(B + Grva(0x9BACFC));
    if (!rva || memcmp(site, kAcdPrologue, sizeof kAcdPrologue) || memcmp(site + 0x83, "\xC3", 1)) {
        g_acd_state = -1; Log("AGGRO: 9BACFC prologue mismatch, not installed (pct=%d ignored)", pct); PSkip_Off("Training", "AGGRO 9BACFC", "AttackCooldownPct");  /* #163749 */ return 0;
    }
    uint8_t* tr = (uint8_t*)VirtualAlloc(0, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tr) { g_acd_state = -1; Log("AGGRO: trampoline allocation failed, not installed"); return 0; }
    AcdTrampoline(tr, (uint64_t)site);
    FlushInstructionCache(GetCurrentProcess(), tr, ACD_TR_SIZE);
    DWORD old;
    if (!VirtualProtect(site, sizeof kAcdPrologue, PAGE_EXECUTE_READWRITE, &old)) {
        VirtualFree(tr, 0, MEM_RELEASE); g_acd_state = -1; Log("AGGRO: site protection failed, not installed"); return 0;
    }
    g_acd_orig = (AcdStartFn)tr; MemoryBarrier();  // publish the original before the first caller can enter the detour
    uint8_t patch[sizeof kAcdPrologue]; memset(patch, 0x90, sizeof patch);
    patch[0] = 0x48; patch[1] = 0xB8; uint64_t d = (uint64_t)AcdStart; memcpy(patch + 2, &d, 8); patch[10] = 0xFF; patch[11] = 0xE0;
    memcpy(site, patch, sizeof patch); VirtualProtect(site, sizeof patch, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, sizeof patch);
    g_acd_state = 1; Log("AGGRO: installed pct=%d scope=%s (9BACFC act-set recast x%.2f; 27487D tick untouched)", pct, AcdScopeName(scope), pct / 100.0);
    return 1;
}
// ---- group turn log (human #156969 / #157088, TASK #157091; static map notes/boss-ai-group-turns-157052.md) ----
// Read only. [BossAI] GroupTurnLog = 1 (default 0) logs, per AI on the 2757A8 attack-timer tick, how the game deals attack turns in a
// 2v1 / 3v1: Groupthink role brain+0x1AA4 (1 = nearest, 2 = next, 3 = rest), the countdown +0xF9C and its per-role rate +0x140/+0x144/
// +0x148, and the want-to-attack byte +0x3B5. Events: role change, timer expiry (turn ready), want 0->1 (turn granted), want 1->0 with a
// reload (attack used) or with the timer reset to +0x14C and no reload (cancelled by Groupthink: another enemy on the same target swinging).
// Nothing is written to the game; the timer is not scaled unless AttackCooldownPct != 100.
#define GT_OFF_ROLE 0x1AA4
#define GT_OFF_WANT 0x3B5
#define GT_OFF_CANCEL 0x14C
#define GT_SLOTS 24
typedef struct { int role, timer, want, rate1, rate2, rate3, cancel; } GtRead;
typedef struct { uint64_t ai; int role, want, timer; uint32_t seen, n, rerolls; } GtSlot;
// GT_EV_REROLL: the countdown reloaded inside the tick while want-to-attack stayed 1 on entry and exit. No swing happened (a swing
// clears want); live Ally #160644 with GroupTurnsTogether = 1 logged ~1000 of these as 'attack used' per 95 s vs 64 real attacks.
// Counted per AI and shown on that AI's next logged line; never its own line, never 'attack used'.
enum { GT_EV_NONE = 0, GT_EV_ROLE = 1, GT_EV_READY = 2, GT_EV_GRANT = 4, GT_EV_USED = 8, GT_EV_VETO = 16, GT_EV_NEW = 32, GT_EV_REROLL = 64 };
// Pure: compare this tick (entry read r0, exit read r1) with the AI's previous state; returns GT_EV_* bits and updates the slot.
static int GtStep(GtSlot* s, int fresh, const GtRead* r0, const GtRead* r1) {
    int ev = 0;
    if (fresh) ev |= GT_EV_NEW;
    else {
        if (r0->role != s->role) ev |= GT_EV_ROLE;
        if (r0->want && !s->want) ev |= GT_EV_GRANT;
        if (!r0->want && s->want) ev |= r0->timer == r0->cancel ? GT_EV_VETO : GT_EV_USED;  // cancel (0x914424) reloads +0x14C; an attack reloads +0x134 + rand
    }
    if (r0->timer <= 0) ev |= GT_EV_READY;
    else if (r1->timer > r0->timer && r1->timer != r1->cancel) ev |= r0->want && r1->want ? GT_EV_REROLL : GT_EV_USED;
    if (ev & GT_EV_REROLL) s->rerolls++;
    s->role = r1->role; s->want = r1->want; s->timer = r1->timer;
    return ev;
}
// Slot for ai: existing one, else a free one, else the least recently seen (fresh = 1 then).
static GtSlot* GtFind(GtSlot* t, int n, uint64_t ai, uint32_t now, int* fresh) {
    int free_i = -1, old_i = 0;
    for (int i = 0; i < n; ++i) {
        if (t[i].ai == ai) { *fresh = 0; t[i].seen = now; return &t[i]; }
        if (!t[i].ai && free_i < 0) free_i = i;
        if (t[i].ai && now - t[i].seen > now - t[old_i].seen) old_i = i;
    }
    const int i = free_i >= 0 ? free_i : old_i;
    memset(&t[i], 0, sizeof t[i]); t[i].ai = ai; t[i].seen = now; *fresh = 1; return &t[i];
}
static const char* GtWhy(int ev) {
    return ev & GT_EV_VETO ? "cancelled (another enemy attacking)" : ev & GT_EV_USED ? "attack used (reload)" : ev & GT_EV_GRANT ? "turn granted (wants to attack)"
         : ev & GT_EV_READY ? "timer expired (turn ready)" : ev & GT_EV_ROLE ? "role changed" : ev & GT_EV_NEW ? "first seen" : "";
}
static volatile LONG g_gt_log, g_gt_lines, g_gt_faults;
static SRWLOCK g_gt_lock = SRWLOCK_INIT;
static GtSlot g_gt[GT_SLOTS];
static void GtSetLog(int on) { InterlockedExchange(&g_gt_log, on ? 1 : 0); }
static __attribute__((noinline)) int GtReadAi(uint64_t c, GtRead* r) {
    __try {
        r->role = *(volatile int*)(c + AcdOffRole()); r->timer = *(volatile int*)(c + AcdOffTimer()); r->want = *(volatile uint8_t*)(c + AcdOffWant());
        r->rate1 = *(volatile int*)(c + 0x140); r->rate2 = *(volatile int*)(c + 0x144); r->rate3 = *(volatile int*)(c + 0x148); r->cancel = *(volatile int*)(c + GT_OFF_CANCEL);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { if (InterlockedIncrement(&g_gt_faults) <= 5) Log("GT: read faulted ai=%p", (void*)c); return 0; }
}
#define GT_MAX_LINES 6000
static void GtObserve(uint64_t c, const GtRead* r0, const GtRead* r1, const char* who) {
    const uint32_t now = GetTickCount();
    int fresh = 0, ev, live = 0, roles[4] = {0};
    uint32_t rerolls = 0;
    AcquireSRWLockExclusive(&g_gt_lock);
    GtSlot* s = GtFind(g_gt, GT_SLOTS, c, now, &fresh);
    ev = GtStep(s, fresh, r0, r1) & ~GT_EV_REROLL; s->n++;
    if (ev) { rerolls = s->rerolls; s->rerolls = 0; }
    for (int i = 0; i < GT_SLOTS; ++i) if (g_gt[i].ai && now - g_gt[i].seen < 3000) { ++live; roles[g_gt[i].role & 3]++; }
    ReleaseSRWLockExclusive(&g_gt_lock);
    if (!ev || InterlockedIncrement(&g_gt_lines) > GT_MAX_LINES) return;
    Log("GT: %s ai=%p role=%d %s | timer %d->%d want %d rate r1/r2/r3=%d/%d/%d cancel=%d | live AIs %d (role1 %d, role2 %d, role3 %d) | re-rolls while waiting %u",
        who, (void*)c, r0->role, GtWhy(ev), r0->timer, r1->timer, r1->want, r1->rate1, r1->rate2, r1->rate3, r1->cancel, live, roles[1], roles[2], roles[3], rerolls);
}
// ---- group turns together (human #158680, TASK #158690; map notes/boss-ai-group-turns-157052.md, live #158586) ----
// [BossAI] GroupTurnsTogether = 1 (default 0) removes the two things that make a crowd take turns:
//  1. role by distance: Groupthink deals role 1 to the nearest enemy, role 2 to the next, role 3 to the rest (brain+0x1AA4), and the
//     attack countdown +0xF9C runs at the role's rate (+0x140/+0x144/+0x148; live PC2: 3.5 s / 4.1 s / 5.7 s). On each 2757A8 tick a
//     role 2/3 AI is set to role 1 before the native runs, so every enemy in the group counts down at the role-1 rate and gets the
//     role-1 instant turn. The script re-deals roles on its own reset; the next tick lifts them again. Role 0 (not in a group) is left as is.
//  2. the veto: the game cancels an enemy's want-to-attack when another character with the same target is in its attack state
//     (A83D4, the only body behind IsTargetOtherCharacterAttacked and its BrainCondition; callers 0x25DB47 and 0x1A874C4). With the
//     toggle on it answers "nobody else is attacking", so several enemies can swing at once (live PC2 stock: 0 overlaps, 27 cancels).
// Nothing per enemy: the role field and the check are the game's generic Groupthink pieces (#87625).
#define GT_ALL_RVA 0xA83D4
static const uint8_t kGtAllPrologue[15] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18};
#define GT_ALL_TR_SIZE 29
typedef uint8_t (*GtOtherFn)(uint64_t, uint8_t);
static GtOtherFn g_gt_other_orig;
static volatile LONG g_gt_all, g_gt_all_state, g_gt_promoted, g_gt_freed, g_gt_all_faults;
static void GtSetAll(int on) { InterlockedExchange(&g_gt_all, on ? 1 : 0); }
// Pure: the role an AI gets this tick. Roles 2 and 3 become 1; 0 (no group) and 1 stay.
static int GtAllRole(int role) { return role == 2 || role == 3 ? 1 : role; }
static __attribute__((noinline)) void GtPromote(uint64_t c) {
    __try {
        volatile int* r = (volatile int*)(c + AcdOffRole());
        const int was = *r, now = GtAllRole(was);
        if (now != was) { *r = now; if (InterlockedIncrement(&g_gt_promoted) <= 5) Log("GTALL: ai=%p role %d -> 1 (role by distance off)", (void*)c, was); }
    } __except (EXCEPTION_EXECUTE_HANDLER) { if (InterlockedIncrement(&g_gt_all_faults) <= 5) Log("GTALL: role write faulted ai=%p", (void*)c); }
}
static uint8_t GtOtherAttacked(uint64_t brain, uint8_t flag) {
    if (g_gt_all) {
        const LONG n = InterlockedIncrement(&g_gt_freed);
        if (n <= 3 || n % 2000 == 0) Log("GTALL: 'another enemy is attacking' check answered no (#%ld, %ld roles lifted so far)", n, (long)g_gt_promoted);
        return 0;
    }
    return g_gt_other_orig(brain, flag);
}
static void GtAllTrampoline(uint8_t* tr, uint64_t site) {
    memcpy(tr, kGtAllPrologue, sizeof kGtAllPrologue);
    uint8_t* p = tr + sizeof kGtAllPrologue;
    *p++ = 0xFF; *p++ = 0x25; memset(p, 0, 4); p += 4; memcpy(p, &(uint64_t){site + sizeof kGtAllPrologue}, 8);  // jmp [rip] -> site+15
}
// Fail closed: only when the toggle is on and the 15 prologue bytes (3 register saves, no rip-relative) match.
static int GtAllInstall(void) {
    if (g_gt_all_state) return g_gt_all_state == 1;
    if (!g_gt_all) return 0;
    const uintptr_t rva = Grva(GT_ALL_RVA);
    uint8_t* site = (uint8_t*)(B + rva);
    if (!rva || memcmp(site, kGtAllPrologue, sizeof kGtAllPrologue)) {
        g_gt_all_state = -1; GtSetAll(0); Log("GTALL: A83D4 prologue mismatch, group turns stay stock"); PSkip_Off("Training", "GTALL A83D4", "GroupTurnsTogether");  /* #163749 */ return 0;
    }
    uint8_t* tr = (uint8_t*)VirtualAlloc(0, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tr) { g_gt_all_state = -1; GtSetAll(0); Log("GTALL: trampoline allocation failed, group turns stay stock"); return 0; }
    GtAllTrampoline(tr, (uint64_t)site);
    FlushInstructionCache(GetCurrentProcess(), tr, GT_ALL_TR_SIZE);
    DWORD old;
    if (!VirtualProtect(site, sizeof kGtAllPrologue, PAGE_EXECUTE_READWRITE, &old)) {
        VirtualFree(tr, 0, MEM_RELEASE); g_gt_all_state = -1; GtSetAll(0); Log("GTALL: site protection failed, group turns stay stock"); return 0;
    }
    g_gt_other_orig = (GtOtherFn)tr; MemoryBarrier();
    uint8_t patch[sizeof kGtAllPrologue]; memset(patch, 0x90, sizeof patch);
    patch[0] = 0x48; patch[1] = 0xB8; uint64_t d = (uint64_t)GtOtherAttacked; memcpy(patch + 2, &d, 8); patch[10] = 0xFF; patch[11] = 0xE0;
    memcpy(site, patch, sizeof patch); VirtualProtect(site, sizeof patch, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, sizeof patch);
    g_gt_all_state = 1; Log("GTALL: installed ([BossAI] GroupTurnsTogether = 1: roles 2/3 lifted to 1 on the 2757A8 tick, A83D4 'other attacking' veto off)");
    return 1;
}
// ---- attack timer hook (TASK #152797) ----
typedef void (*AtkTickFn)(uint64_t, float);
static AtkTickFn g_atk_orig;
static volatile LONG g_atk_state, g_atk_logs, g_atk_faults;
static DWORD g_atk_log_t;
static AtkClock g_atk_clk[ATK_CLOCKS];
static __attribute__((noinline)) int AtkRead(uint64_t c, int* v) {
    __try { *v = *(volatile int*)(c + AcdOffTimer()); return 1; }
    __except (EXCEPTION_EXECUTE_HANDLER) { if (InterlockedIncrement(&g_atk_faults) <= 5) Log("ATKT: read faulted ai=%p (timer left native)", (void*)c); return 0; }
}
static void AtkTickPct(uint64_t c, float dt);
static void AtkTick(uint64_t c, float dt) {
    if (g_gt_all && c) GtPromote(c);  // human #158680: role by distance off (before the native picks the countdown rate)
    if (!g_gt_log || !c) { AtkTickPct(c, dt); return; }
    GtRead r0, r1; const int ok = GtReadAi(c, &r0);
    AtkTickPct(c, dt);
    if (!ok || !GtReadAi(c, &r1)) return;
    AcdBoss b; char who[96];
    if (AcdFindBoss(c, &b)) snprintf(who, sizeof who, "%s (chr %u)", b.name[0] ? b.name : "boss", b.chr); else snprintf(who, sizeof who, "enemy");
    GtObserve(c, &r0, &r1, who);
}
static void AtkTickPct(uint64_t c, float dt) {
    const int pct = (int)g_acd_pct;
    if (pct == 100 || !c) { g_atk_orig(c, dt); return; }
    AcdBoss b; const int isBoss = AcdFindBoss(c, &b);
    if (!AcdWants((int)g_acd_scope, isBoss)) { g_atk_orig(c, dt); return; }
    int before = 0, after = 0; const int ok = AtkRead(c, &before);
    g_atk_orig(c, AtkScaleDt(dt, pct));
    if (!ok || !AtkRead(c, &after)) return;
    const int expired = before <= 0, reload = before > 0 && after > before;
    if (!expired && !reload) return;
    const DWORD now = GetTickCount();
    const uint32_t lap = expired ? AtkClockLap(g_atk_clk, ATK_CLOCKS, c, now) : 0;
    const LONG k = InterlockedIncrement(&g_atk_logs);
    if (k > 60 && now - g_atk_log_t < 2000) return;
    g_atk_log_t = now;
    char who[96];
    if (isBoss) snprintf(who, sizeof who, "%s (chr %u)", b.name[0] ? b.name : "boss", b.chr);
    else snprintf(who, sizeof who, "not a boss");
    if (expired) Log("ATKT: %s attack timer expired (may attack), %u ms since last expiry, reload %d, dt %.3f x%.2f ai=%p pct=%d #%ld", who, lap, after, dt,
                     100.0 / pct, (void*)c, pct, k);
    else Log("ATKT: %s attack timer reload %d -> %d (attack used) ai=%p pct=%d #%ld", who, before, after, (void*)c, pct, k);
}
// Same fail-closed rules as AcdInstall: only when pct != 100 and the 15 prologue bytes match v2.02.
static int AtkInstall(int pct_ini) {
    const int pct = AcdClampPct(pct_ini);
    if (g_atk_state) return g_atk_state == 1;
    if (pct == 100 && !g_gt_log && !g_gt_all) return 0;
    const uintptr_t rva = Grva(0x2757A8);
    uint8_t* site = (uint8_t*)(B + Grva(0x2757A8));
    if (!rva || memcmp(site, kAtkPrologue, sizeof kAtkPrologue)) { g_atk_state = -1; Log("ATKT: 2757A8 prologue mismatch, attack timer not scaled"); PSkip_Off("Training", "ATKT 2757A8", pct != 100 ? "AttackCooldownPct" : g_gt_all ? "GroupTurnsTogether" : "GroupTurnLog");  /* #163749 */ return 0; }
    uint8_t* tr = (uint8_t*)VirtualAlloc(0, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tr) { g_atk_state = -1; Log("ATKT: trampoline allocation failed, not installed"); return 0; }
    AtkTrampoline(tr, (uint64_t)site);
    FlushInstructionCache(GetCurrentProcess(), tr, ATK_TR_SIZE);
    DWORD old;
    if (!VirtualProtect(site, sizeof kAtkPrologue, PAGE_EXECUTE_READWRITE, &old)) {
        VirtualFree(tr, 0, MEM_RELEASE); g_atk_state = -1; Log("ATKT: site protection failed, not installed"); return 0;
    }
    g_atk_orig = (AtkTickFn)tr; MemoryBarrier();
    uint8_t patch[sizeof kAtkPrologue]; memset(patch, 0x90, sizeof patch);
    patch[0] = 0x48; patch[1] = 0xB8; uint64_t d = (uint64_t)AtkTick; memcpy(patch + 2, &d, 8); patch[10] = 0xFF; patch[11] = 0xE0;
    memcpy(site, patch, sizeof patch); VirtualProtect(site, sizeof patch, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, sizeof patch);
    g_atk_state = 1; Log("ATKT: installed (2757A8 attack timer C+0xF9C runs x%.2f for %s)", 100.0 / pct, AcdScopeName((int)g_acd_scope));
    if (g_gt_log) Log("GT: group turn log on ([BossAI] GroupTurnLog = 1, read only, up to %d lines)", GT_MAX_LINES);
    return 1;
}
// ---- decide frame hook (TASK #153400, lever 4) ----
static volatile LONG g_ea_pct = 100, g_ea_state, g_ea_logs;
static DWORD g_ea_log_t;
static uint64_t g_ea_last_row[ACD_BOSS_MAX];
// Boss Rush move-cancel lockout (ea_gate_calc.h): per boss, each attack rolls g_ea_gate.chance; after an early one, stock for cdMs.
// Off (chance 100, cooldown 0) = every row may, as AttackRecoveryPct alone. Set live by EaSetGate, counts logged and cleared by EaGateReport.
#include "ea_gate_calc.h"
static EaGate g_ea_gate = {100, 0, 0x2545F491u, {{0}}};
static volatile LONG g_ea_gate_lock;
static void EaGateLock(void) { while (InterlockedCompareExchange(&g_ea_gate_lock, 1, 0)) YieldProcessor(); }
static void EaGateUnlock(void) { InterlockedExchange(&g_ea_gate_lock, 0); }
static int EaGateOk(uint64_t actor, uint64_t row, int frame, const AcdBoss* b) {
    if (EaGateOff(*(volatile int*)&g_ea_gate.chance, *(volatile int*)&g_ea_gate.cdMs)) return 1;  // no lock: the common case stays free
    EaGateLock();
    EaGateSlot* s;
    const int ok = EaGateStep(&g_ea_gate, actor, row, frame, GetTickCount64(), &s);
    if (s && !s->chr && b) { s->chr = b->chr; memcpy(s->name, b->name, sizeof s->name < sizeof b->name ? sizeof s->name : sizeof b->name); s->name[sizeof s->name - 1] = 0; }
    EaGateUnlock();
    return ok;
}
// one line per boss: attacks seen, early decide frames (cancels), refused by the roll / by the cooldown; then the table is empty
static int EaGateReport(const char* why) {
    EaGateLock();
    int n = 0;
    for (int i = 0; i < EA_GATE_MAX; ++i) {
        const EaGateSlot* s = &g_ea_gate.s[i];
        if (!s->actor || !s->attacks) continue;
        ++n;
        Log("AGGREA cancels: %s (chr %u): %d attacks, %d early (%d %%), %d refused by the %d %% roll, %d held by the %d ms cooldown (%s)",
            s->name[0] ? s->name : "boss", s->chr, s->attacks, s->early, s->early * 100 / s->attacks, s->rolledNo, g_ea_gate.chance, s->held,
            g_ea_gate.cdMs, why ? why : "");
    }
    EaGateClear(&g_ea_gate);
    EaGateUnlock();
    return n;
}
// Boss Rush: chance % per attack and the cooldown after a cancel (100 / 0 = off). The table is cleared on a change.
static int EaSetGate(int chance, int cdMs) {
    chance = chance < 0 ? 0 : chance > 100 ? 100 : chance;
    cdMs = cdMs < 0 ? 0 : cdMs > 30000 ? 30000 : cdMs;
    if (chance == g_ea_gate.chance && cdMs == g_ea_gate.cdMs) return 1;
    EaGateReport("lockout changed");
    EaGateLock();
    const int wasC = g_ea_gate.chance, wasD = g_ea_gate.cdMs;
    g_ea_gate.chance = chance; g_ea_gate.cdMs = cdMs;
    g_ea_gate.rnd ^= (uint32_t)GetTickCount64();
    EaGateUnlock();
    Log("AGGREA: cancel lockout %d %% / %d ms -> %d %% / %d ms%s", wasC, wasD, chance, cdMs, EaGateOff(chance, cdMs) ? " (off: every attack may cancel)" : "");
    return 1;
}
static int AcdFindActor(uint64_t actor, AcdBoss* out) {
    AcquireSRWLockShared(&g_acd_lock); const int r = AcdFindActorIn(g_acd_boss, g_acd_nboss, actor, out); ReleaseSRWLockShared(&g_acd_lock); return r;
}
// TASK #153902: the row's fallback frame (EaFallbackFrame) read from the game's action object; -1 = none / unreadable / not an attack.
// TASK #160312: when no own record has an end frame, the own last hit end (EaHitEndFrame); *src = 1 record end, 2 last hit end.
#define EA_SRC_RECORD 1
#define EA_SRC_HIT 2
static __attribute__((noinline)) int EaFallbackSafe(uint64_t state, uint64_t row, int* src) {
    int tmp; if (!src) src = &tmp;
    *src = 0;
    __try {
        uint64_t act = *(volatile uint64_t*)(state + EA_OFF_ACT_MAIN);
        if (!act || *(volatile uint64_t*)(act + 0x20) != row) {
            act = *(volatile uint64_t*)(state + EA_OFF_ACT_SUB);
            if (!act || *(volatile uint64_t*)(act + 0x20) != row) return -1;
        }
        if (!EaAttackRow((const uint8_t*)row, *(volatile uint16_t*)(act + 0x4A))) return -1;
        const uint64_t arr = *(volatile uint64_t*)(act + 0x50);
        const int first = *(volatile uint16_t*)(act + 0x58), n = *(volatile uint16_t*)(act + 0x5A);
        if (arr && n > 0 && n <= 512) {
            const int f = EaFallbackFrame((const uint8_t*)row, (const uint8_t* const*)(arr + (uint64_t)first * 8), n);
            if (f > 0) { *src = EA_SRC_RECORD; return f; }
        }
        const uint64_t harr = *(volatile uint64_t*)(act + 0x40);
        const int hfirst = *(volatile uint16_t*)(act + 0x48), hn = *(volatile uint16_t*)(act + 0x4A);
        if (!harr || hn <= 0 || hn > 512) return -1;
        const int h = EaHitEndFrame((const uint8_t* const*)(harr + (uint64_t)hfirst * 8), hn);
        if (h > 0) *src = EA_SRC_HIT;
        return h;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
// Decide frame for (state, row): *fb = 1 when it is the scaled fallback frame (then the bit-19 sites must report bit 19 set).
static int EaDecide(uint64_t state, uint64_t row, int* fb, int* isBoss, AcdBoss* b) {
    const int ea = *(volatile int16_t*)(row + EA_OFF_FRAME);
    const uint32_t f18 = *(volatile uint32_t*)(row + 0x18);
    const int pct = (int)g_ea_pct;
    *fb = 0; *isBoss = 0;
    if (pct == 100 || (EaNative(f18, ea) && ea == 0)) return ea;
    const uint64_t actor = *(volatile uint64_t*)(state + EA_OFF_ACTOR);
    *isBoss = AcdFindActor(actor, b);
    if (!AcdWants((int)g_acd_scope, *isBoss)) return ea;
    if (EaNative(f18, ea)) { const int v = EaScale(ea, pct); return EaGateOk(actor, row, v, b) ? v : ea; }  // Boss Rush lockout: stock
    if (!EaFallbackOn(pct)) return ea;
    int src;
    const int f = EaFallbackSafe(state, row, &src);
    if (f <= 0) return ea;
    const int v = src == EA_SRC_HIT ? f : EaScale(f, pct);   // last hit end: never earlier than the last hit (TASK #160312)
    if (!EaGateOk(actor, row, v, b)) return ea;               // Boss Rush lockout: the row keeps its stock frame (no bit 19 either)
    *fb = src;
    return v;
}
static void EaLogRow(uint64_t state, uint64_t row, const AcdBoss* b, int ea, int v, int fb) {
    const uint64_t actor = *(volatile uint64_t*)(state + EA_OFF_ACTOR);
    int slot = 0; for (int i = 0; i < ACD_BOSS_MAX; ++i) if (g_acd_boss[i].actor == actor) { slot = i; break; }
    const DWORD now = GetTickCount();
    if (g_ea_last_row[slot] != row && (g_ea_logs < 200 || now - g_ea_log_t >= 1000)) {
        g_ea_last_row[slot] = row; g_ea_log_t = now; const LONG k = InterlockedIncrement(&g_ea_logs);
        if (fb)
            Log("AGGREA: %s (chr %u) row %p action 0x%X decide frame %d -> %d (pct %d, src fallback: %s; EA %d bit19 %d) #%ld",
                b->name[0] ? b->name : "boss", b->chr, (void*)row, *(volatile uint16_t*)(row + 0x0C), (int)EaFallbackSafe(state, row, 0), v,
                (int)g_ea_pct, fb == EA_SRC_HIT ? "own last hit end" : "own record end", ea, (int)((*(volatile uint32_t*)(row + 0x18) >> 19) & 1), k);
        else
            Log("AGGREA: %s (chr %u) row %p action 0x%X decide frame %d -> %d (pct %d, src EA) #%ld", b->name[0] ? b->name : "boss", b->chr,
                (void*)row, *(volatile uint16_t*)(row + 0x0C), ea, v, (int)g_ea_pct, k);
    }
}
// Called from the load stubs with the native state (rbx) and row (rdi / rsi). Returns what the native movsx would load, scaled for the
// scoped AI (EA rows) or the scaled fallback frame (TASK #153902).
static int EaGet(uint64_t state, uint64_t row) {
    int fb, isBoss; AcdBoss b;
    const int ea = *(volatile int16_t*)(row + EA_OFF_FRAME);
    const int v = EaDecide(state, row, &fb, &isBoss, &b);
    if (isBoss && (fb || v != ea)) EaLogRow(state, row, &b, ea, v, fb);  // one line per new boss row (the A/B log), rate-limited
    return v;
}
// Called from the bit-19 stubs (0x480105 rdi / 0x4801C2 rsi): the row's u32 +0x18, with bit 19 added when the fallback frame applies.
static uint32_t EaBits(uint64_t state, uint64_t row) {
    const uint32_t f18 = *(volatile uint32_t*)(row + 0x18);
    if (!EaFallbackOn((int)g_ea_pct) || EaNative(f18, *(volatile int16_t*)(row + EA_OFF_FRAME))) return f18;
    int fb, isBoss; AcdBoss b;
    EaDecide(state, row, &fb, &isBoss, &b);
    return fb ? f18 | EA_BIT19 : f18;
}
static inline __attribute__((always_inline)) void EaStubAll(uint8_t* st) {
    for (int i = 0; i < 3; ++i) EaStub(st + i * 64, i == 2, i == 1, (uint64_t)EaGet);
    for (int i = 0; i < 2; ++i) EaStubEx(st + (3 + i) * 64, i == 1, 0, (uint64_t)EaBits, 1);
    FlushInstructionCache(GetCurrentProcess(), st, 5 * 64);
}
static inline __attribute__((always_inline)) void EaPatchOne(uint8_t* s, int len, uint8_t* st, int i) {
    uint8_t patch[8] = {0xE8, 0, 0, 0, 0, 0x90, 0x90, 0x90};
    const int32_t rel = (int32_t)((intptr_t)(st + i * 64) - (intptr_t)(s + 5)); memcpy(patch + 1, &rel, 4);
    DWORD old; VirtualProtect(s, len, PAGE_EXECUTE_READWRITE, &old);
    memcpy(s, patch, len); VirtualProtect(s, len, old, &old); FlushInstructionCache(GetCurrentProcess(), s, len);
}
// Fail closed: only when pct != 100 and all three load sites match v2.02 exactly (one near stub page; all or nothing).
// arm = 1 (Boss Rush move cancelling): install at pct 100 too. At 100 every hooked load returns the game's own value (EaDecide returns
// at once, EaBits keeps the row bits), so the hook is neutral until a rush sets another pct live (EaSetLive), and back to 100 after.
static int EaInstallEx(int pct_ini, int arm) {
    const int pct = AcdClampPct(pct_ini);
    InterlockedExchange(&g_ea_pct, pct);
    if (g_ea_state) return g_ea_state == 1;
    if (pct == 100 && !arm) { Log("AGGREA: off (AttackRecoveryPct 100 = stock decide frame row+0xEA)"); return 0; }
    // Boss Rush arm at 100: a site that does not match this build skips it with the AGGREA log line only (no pattern-skip report)
    const int stockArm = arm && pct == 100;
    static const uintptr_t kRva[3] = {0x48008D, 0x4800D4, 0x4801CC};
    uint8_t* site[3];
    for (int i = 0; i < 3; ++i) {
        site[i] = i == 0 ? (uint8_t*)(B + Grva(0x48008D)) : i == 1 ? (uint8_t*)(B + Grva(0x4800D4)) : (uint8_t*)(B + Grva(0x4801CC));
        if (site[i] == (uint8_t*)B || memcmp(site[i], kEaLoad[i], 7)) { g_ea_state = -1; Log("AGGREA: load %zX mismatch, decide frame not scaled (pct=%d ignored)", (size_t)kRva[i], pct); if (!stockArm) PSkip_Off("Training", "AGGREA decide frame", "AttackRecoveryPct");  /* #163749 */ return 0; }
    }
    // TASK #153902: the two bit-19 tests (main row rdi, sub row rsi) report bit 19 for a fallback row; all five sites or nothing.
    uint8_t* bit[2] = {(uint8_t*)(B + Grva(0x480105)), (uint8_t*)(B + Grva(0x4801C2))};
    for (int i = 0; i < 2; ++i)
        if (bit[i] == (uint8_t*)B || memcmp(bit[i], kEaBit[i], 8)) {
            g_ea_state = -1; Log("AGGREA: bit-19 test %s mismatch, decide frame not scaled (pct=%d ignored)", i ? "4801C2" : "480105", pct); if (!stockArm) PSkip_Off("Training", "AGGREA decide frame", "AttackRecoveryPct");  /* #163749 */ return 0;
        }
    uint8_t* st = 0;
    for (uintptr_t a = ((uintptr_t)site[0] - 0x70000000) & ~0xFFFFull; a < (uintptr_t)site[0] + 0x70000000 && !st; a += 0x10000)
        st = (uint8_t*)VirtualAlloc((void*)a, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!st) { g_ea_state = -1; Log("AGGREA: no near stub, not installed"); return 0; }
    EaStubAll(st);
    for (int i = 0; i < 5; ++i) {
        uint8_t* s = i < 3 ? site[i] : bit[i - 3];
        const int len = i < 3 ? 7 : 8;
        EaPatchOne(s, len, st, i);
    }
    g_ea_state = 1;
    if (arm && pct == 100) Log("AGGREA: armed at stock for Boss Rush move cancelling (pct 100 = the game's own decide frame until a rush sets it)");
    Log("AGGREA: installed pct=%d scope=%s (decide frame row+0xEA x%.2f at 48008D / 4800D4 / 4801CC; EA -1 / no bit 19 attack rows use the own "
        "record end fallback via 480105 / 4801C2)", pct, AcdScopeName((int)g_acd_scope), pct / 100.0);
    return 1;
}
static int EaInstall(int pct_ini) { return EaInstallEx(pct_ini, 0); }
// Boss Rush: arm the hook at stock when [BossAI] AttackRecoveryPct left it off (never touches an installed pct).
static int EaArmStock(void) { return g_ea_state ? g_ea_state == 1 : EaInstallEx(100, 1); }
// Boss Rush: the decide-frame pct live (only when the hook is in; patching code mid-fight is never done). 0 = not installed.
static int EaSetLive(int pct) {
    if (g_ea_state != 1) return 0;
    const int v = AcdClampPct(pct), was = (int)InterlockedExchange(&g_ea_pct, v);
    if (was != v) Log("AGGREA: decide frame pct %d -> %d (Boss Rush)", was, v);
    return 1;
}
// ---- AI timer leaves (TASK #153194) ----
typedef void (*TmrSetFn)(uint64_t, int, int);
typedef void (*TmrRndFn)(uint64_t, int, int, int);
static TmrSetFn g_tmr_set;
static TmrRndFn g_tmr_rnd;
static volatile LONG g_tmr_state, g_tmr_logs;
static DWORD g_tmr_log_t;
// pct for this brain: bosses only (published boss brains), 100 for everyone else or when the knob is off.
static int TmrPct(uint64_t algo, AcdBoss* b) {
    const int pct = (int)g_acd_pct;
    if (pct == 100 || !algo) return 100;
    return AcdFindBoss(algo, b) ? pct : 100;
}
static void TmrLog(const AcdBoss* b, const char* what, int idx, int v0, int v1, int w0, int w1, uint64_t algo, int pct) {
    const DWORD now = GetTickCount();
    if (g_tmr_logs >= 20 && now - g_tmr_log_t < 2000) return;
    g_tmr_log_t = now; const LONG k = InterlockedIncrement(&g_tmr_logs);
    if (v0 == v1) Log("AITMR: %s (chr %u) %s timer[%d] %d -> %d ai=%p pct=%d #%ld", b->name[0] ? b->name : "boss", b->chr, what, idx, v0, w0, (void*)algo, pct, k);
    else Log("AITMR: %s (chr %u) %s timer[%d] %d..%d -> %d..%d ai=%p pct=%d #%ld", b->name[0] ? b->name : "boss", b->chr, what, idx, v0, v1, w0, w1, (void*)algo, pct, k);
}
// Replacement leaf Update for SetTimer (8DCA20): same reads, scaled value, native setter, returns 1 like the original.
static uint8_t TmrSetLeaf(uint64_t node, uint64_t ctx, uint64_t algo) {
    (void)ctx;
    const int idx = *(volatile int*)(node + 0x18), v = *(volatile int*)(node + 0x1C);
    AcdBoss b; const int pct = TmrPct(algo, &b), w = TmrScaleVal(v, pct);
    g_tmr_set(algo, idx, w);
    if (w != v) TmrLog(&b, "SetTimer", idx, v, v, w, w, algo, pct);
    return 1;
}
// Replacement leaf Update for SetTimerRandom (35F158): lo and hi both scaled, so lo + rand(hi-lo) is the stock draw times pct/100.
static uint8_t TmrRndLeaf(uint64_t node, uint64_t ctx, uint64_t algo) {
    (void)ctx;
    const int idx = *(volatile int*)(node + 0x18), lo = *(volatile int*)(node + 0x1C), hi = *(volatile int*)(node + 0x20);
    AcdBoss b; const int pct = TmrPct(algo, &b), wl = TmrScaleVal(lo, pct), wh = TmrScaleVal(hi, pct);
    g_tmr_rnd(algo, idx, wl, wh);
    if (wl != lo || wh != hi) TmrLog(&b, "SetTimerRandom", idx, lo, hi, wl, wh, algo, pct);
    return 1;
}
static int TmrPatchLeaf(uint8_t* site, const uint8_t* want, const uint8_t* want2, int len, uint64_t fn, const char* tag) {
    if (site == (uint8_t*)B || (memcmp(site, want, (size_t)len) && (!want2 || memcmp(site, want2, (size_t)len)))) { Log("AITMR: %s leaf mismatch, %s timers stock", tag, tag); { char f[48]; snprintf(f, sizeof f, "AITMR %s", tag); PSkip_Off("Training", f, "AttackCooldownPct"); }  /* #163749 */ return 0; }
    uint8_t patch[12]; TmrJmp(patch, fn);
    DWORD old;
    if (!VirtualProtect(site, sizeof patch, PAGE_EXECUTE_READWRITE, &old)) { Log("AITMR: %s site protection failed", tag); return 0; }
    memcpy(site, patch, sizeof patch); VirtualProtect(site, sizeof patch, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, sizeof patch);
    return 1;
}
// Fail closed per leaf: only when pct != 100 and the leaf + setter bytes match v2.02 or DLC2. pct stays live (g_acd_pct).
static int TmrInstall(int pct_ini) {
    const int pct = AcdClampPct(pct_ini);
    if (g_tmr_state) return g_tmr_state > 0;
    if (pct == 100) return 0;
    uint8_t* s = (uint8_t*)(B + Grva(0x8DCA20)); uint8_t* r = (uint8_t*)(B + Grva(0x35F158));
    g_tmr_set = (TmrSetFn)(s + TMR_INNER); g_tmr_rnd = (TmrRndFn)(r + TMR_RND_INNER); MemoryBarrier();  // setters before the leaves go live
    const int a = TmrPatchLeaf(s, kTmrSet, kTmrSetDlc2, (int)sizeof kTmrSet, (uint64_t)TmrSetLeaf, "SetTimer");
    const int c = TmrPatchLeaf(r, kTmrRnd, kTmrRndDlc2, (int)sizeof kTmrRnd, (uint64_t)TmrRndLeaf, "SetTimerRandom");
    g_tmr_state = a || c ? 1 : -1;
    Log("AITMR: AI timers algo+0x1098[12] last x%.2f for bosses only (SetTimer %s, SetTimerRandom %s)", pct / 100.0, a ? "hooked" : "stock", c ? "hooked" : "stock");
    return g_tmr_state > 0;
}
#endif
