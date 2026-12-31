// combat_decide.h - the boss "may decide again" frame (row+0xEA), moved here from Enemy AI (training/boss_ai/boss_ai_cd.h,
// #153902 / #160312) so Boss Rush move cancelling works with Enemy AI off (rules 3 and 13). One hook, one owner: the five sites are
// found by byte pattern (Grva, rvas.json), byte-checked, hook_claim'ed (CbClaim) and patched once. Users: Enemy AI ([BossAI]
// AttackRecoveryPct, through decide_install / decide_bosses) and this tool's Boss Rush (live % + the cancel lockout, combat_rush.h).
// Boss scope: the owners' published boss lists (Enemy AI publishes Training's bosses with names) plus this tool's own fight targets
// (g_dc_extra: boss HP bar rows and target providers, set by combat.c). Pure parts + the patched fake sites: tests/decide_test.c.
// Needs B, Grva, Log, PSkip_Off in scope; DC_CLAIM (combat.c maps it to CbClaim = Core's hook_claim).
#ifndef N3_COMBAT_DECIDE_H
#define N3_COMBAT_DECIDE_H
#include <stdint.h>
#include <string.h>
#include <windows.h>
#include "../../shared/freeze_guard.h"
#define DC_BOSS_MAX 24
#define DC_OWNERS 4
#ifndef DC_CLAIM
#define DC_CLAIM(site, len, what) 1  /* combat.c: Core's hook_claim (CbClaim); the tests: always */
#endif
static int EaClampPct(int pct) { return pct < 10 ? 10 : pct > 400 ? 400 : pct; }
static volatile LONG g_dc_scope;  // 1 = every AI character, 0 = bosses only (the users' AttackCooldownScope)
static SRWLOCK g_dc_lock = SRWLOCK_INIT;
static struct { char owner[24]; int n; N3CbBoss b[DC_BOSS_MAX]; } g_dc_list[DC_OWNERS];
static int (*g_dc_extra)(uint64_t actor, N3CbBoss* out);  // this tool's own fight targets (NULL in the tests)
static int DcPublish(const char* owner, const N3CbBoss* l, int n) {
    if (!owner) owner = "?";
    if (n < 0 || !l) n = 0;
    if (n > DC_BOSS_MAX) n = DC_BOSS_MAX;
    AcquireSRWLockExclusive(&g_dc_lock);
    int k = -1;
    for (int i = 0; i < DC_OWNERS && k < 0; ++i) if (!strncmp(g_dc_list[i].owner, owner, sizeof g_dc_list[i].owner - 1)) k = i;
    for (int i = 0; i < DC_OWNERS && k < 0; ++i) if (!g_dc_list[i].owner[0]) { k = i; snprintf(g_dc_list[i].owner, sizeof g_dc_list[i].owner, "%s", owner); }
    if (k >= 0) { g_dc_list[k].n = n; if (n) memcpy(g_dc_list[k].b, l, (size_t)n * sizeof *l); }
    ReleaseSRWLockExclusive(&g_dc_lock);
    return k >= 0 ? n : 0;
}
static int DcFindBoss(uint64_t actor, N3CbBoss* out) {
    if (!actor) return 0;
    int r = 0;
    AcquireSRWLockShared(&g_dc_lock);
    for (int i = 0; i < DC_OWNERS && !r; ++i)
        for (int j = 0; j < g_dc_list[i].n; ++j) if (g_dc_list[i].b[j].actor == actor) { if (out) *out = g_dc_list[i].b[j]; r = 1; break; }
    ReleaseSRWLockShared(&g_dc_lock);
    if (!r && g_dc_extra) { N3CbBoss t; memset(&t, 0, sizeof t); if (g_dc_extra(actor, &t)) { t.actor = actor; if (out) *out = t; r = 1; } }
    return r;
}
// lever 4 (notes/boss-ai-recovery.md section 4), the boss's
// "may decide again" frame. There is no recovery timer: the AI's 'move over' signal (BrainCondition 34 and the act-set end 49E364) is
// state+0x330 & 0xA, set in 0x47FCEC when the action frame clock passes s16 row+0xEA of the current row (bit 0x2, row+0x18 bit 19) or of the
// sub action (bit 0x8). On Yoritomo R7B35 EA = 158-300 frames, mostly after the move's own end, so he only decides after the full recovery.
// Knob [BossAI] AttackRecoveryPct: the three loads of row+0xEA return EA * pct/100 for the scoped AI (pct 50 = the boss may pick its next
// attack half-way through that window). The swing itself (motion, hit frames) is not touched. 100 = stock, the hook is not installed.
//   0x48008D movsx eax,word [rdi+0xEA] (crossing test)   0x4800D4 movsx edx,word [rdi+0xEA] (past test, cl = r12b is live)
//   0x4801CC movsx eax,word [rsi+0xEA] (sub action)      state = rbx, actor = [state+0xE0] (= N3CbBoss.actor, the boss list)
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
// fallback decide frame. The native move-over bit 0x2 / 0x8 is set only when u32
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
// second tier: an attack row with neither a native EA nor an own record end (every own record window open to motion end, all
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
#include "../../common/move_shots.h"
static int EaMax(int a, int b) { return a > b ? a : b; }
// First frame at which the attack can hit: the earliest timed damaging hitbox row (same rows as EaHitEndFrame). 0 = none.
static int EaHitFirstFrame(const uint8_t* const* hb, int n) {
    int best = 0;
    for (int i = 0; i < n; ++i) {
        const uint8_t* h = hb[i];
        if (!h) continue;
        const uint16_t start = EaU16(h, 0x08);
        if (start == 0xFFFF || start >= 0x7FFF || !(EaU16(h, 0x10) || EaU16(h, 0x12))) continue;
        if (!best || start < best) best = start;
    }
    return best;
}
// A hit reaction or Ki-break action: its motion number (row +0x20) is 30000 or more (move_catalog.h reads it the same way; 0x4E38, 0x4E4B, 0x4E3B ..).
// A Boss Rush never hurries or shortens those: a stagger is what the player earned.
static int EaReactRow(const uint8_t* row) { const unsigned m = EaU16(row, 0x20); return m >= 30000 && m < 40000; }
// The action's own follow-up (row +0xE0) is another part of a string, not standing or a step.
static int EaLinkRow(const uint8_t* row) { const unsigned n = EaU16(row, 0xE0); return n != 0xFFFF && n != EaU16(row, 0x0C) && n >= 0x800; }
// The boss's running action, read only (Boss Rush's beat): state = [[actor+0x3B0]+8], checked by state+0xE0 = the actor. 0 = not read.
// end without a hit frame of its own (a blow made by a spawned object): the frame he can follow up from at the earliest, pct % of the row's decide frame.
#define EA_WINS 12
typedef struct EaAct { uint64_t row; int attack, hit, end, react, link, id; float frame; int rec, next, motion, nw, grab, red; short ws[EA_WINS], we[EA_WINS]; } EaAct;  // row 0 = no action; hit / end 0 = not known; frame = the action frame the hit rows run on (state+0x78); rec = the row's own decide frame, 0 = it has none; red = the unblockable kind (GreatAttack)
// The attack's blows one by one: from .. until frame of its timed damaging hitbox rows (as in EaHitEndFrame), sorted; rows that overlap or touch are one blow. More than fit: 0 = not known.
// *grab: a timed row of the hit type FFFF (+0x14), a catch or a throw (auto_moves.h AmGrabs).
static int EaHitWindows(const uint8_t* const* hb, int n, short* ws, short* we, int max, int* grab) {
    int k = 0; *grab = 0;
    for (int i = 0; i < n; ++i) {
        const uint8_t* h = hb[i]; if (!h) continue;
        const unsigned start = EaU16(h, 0x08), endf = EaU16(h, 0x0A); if (start == 0xFFFF) continue;
        if (EaU16(h, 0x14) == 0xFFFF) *grab = 1;
        if (!(EaU16(h, 0x10) || EaU16(h, 0x12))) continue;
        unsigned s = start, e = endf != 0xFFFF ? endf : start + EaU16(h, 0x0C); if (s >= 0x7FFF || e >= 0x7FFF || e < s) continue;
        for (int j = 0; j < k;) { if ((int)s <= we[j] + 1 && ws[j] <= (int)e + 1) { if (ws[j] < (int)s) s = (unsigned)ws[j]; if (we[j] > (int)e) e = (unsigned)we[j]; --k; ws[j] = ws[k]; we[j] = we[k]; j = 0; } else ++j; }
        if (k >= max) return 0;
        ws[k] = (short)s; we[k++] = (short)e;
    }
    for (int i = 1; i < k; ++i) for (int j = i; j > 0 && ws[j] < ws[j - 1]; --j) { const short a = ws[j], b = we[j]; ws[j] = ws[j - 1]; we[j] = we[j - 1]; ws[j - 1] = a; we[j - 1] = b; }
    return k;
}
static __attribute__((noinline)) int EaActRead(uint64_t actor, int pct, EaAct* o) {
    memset(o, 0, sizeof *o);
    __try {
        const uint64_t p = actor ? *(volatile uint64_t*)(actor + 0x3B0) : 0;
        const uint64_t state = p ? *(volatile uint64_t*)(p + 8) : 0;
        if (!state || *(volatile uint64_t*)(state + EA_OFF_ACTOR) != actor) return 0;
        const uint64_t act = *(volatile uint64_t*)(state + EA_OFF_ACT_MAIN);
        if (!act) return 1;
        const uint64_t r = *(volatile uint64_t*)(act + 0x20);
        if (!r) return 1;
        EaAct x; memset(&x, 0, sizeof x); x.row = r; x.frame = *(volatile float*)(state + 0x78); if (!(x.frame > 0.0f && x.frame < 20000.0f)) x.frame = 0;
        const uint8_t* row = (const uint8_t*)r;
        const int first = *(volatile uint16_t*)(act + 0x48), n = *(volatile uint16_t*)(act + 0x4A);
        const uint64_t arr = *(volatile uint64_t*)(act + 0x40);
        x.id = EaU16(row, 0x0C); x.react = EaReactRow(row); x.attack = !x.react && EaAttackRow(row, (unsigned)n); x.link = EaLinkRow(row); x.next = EaU16(row, 0xE0); x.motion = EaU16(row, 0x20); x.red = x.attack && (EaU16(row, 0x04) & 0x2000) != 0;
        if (x.attack && arr && n > 0 && n <= 512) {
            const uint8_t* const* hb = (const uint8_t* const*)(arr + (uint64_t)first * 8); const int e = EaHitEndFrame(hb, n);
            x.hit = EaHitFirstFrame(hb, n); x.end = e > 0 ? e : 0; x.nw = EaHitWindows(hb, n, x.ws, x.we, EA_WINS, &x.grab);
        }
        if (x.attack) { const int shot = MvShotOf(act, row); if (shot > x.end) x.end = shot; }
        const int ea = EaS16(row, EA_OFF_FRAME);
        if (x.attack && !x.end && ea > 0 && EaNative(*(const uint32_t*)(row + 0x18), ea)) x.end = pct > 0 && pct < 100 ? ea * pct / 100 : ea;
        if (x.attack && ea > 0 && EaNative(*(const uint32_t*)(row + 0x18), ea)) x.rec = ea;
        *o = x; return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { memset(o, 0, sizeof *o); return 0; }
}
// Stub for one site. rowIsRsi: row in rsi (else rdi). outEdx: result to edx (else eax). Returns its size (<= 64).
// btTail (the two bit-19 sites): result in eax (zero-extended) and the stub ends with 'bt rax,0x13' right before ret, so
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
// ---- decide frame hook (lever 4) ----
static volatile LONG g_ea_pct = 100, g_ea_state, g_ea_logs;
static DWORD g_ea_log_t;
static uint64_t g_ea_last_row[DC_BOSS_MAX];
// Boss Rush move-cancel lockout (ea_gate_calc.h): per boss, each attack rolls g_ea_gate.chance; after an early one, stock for cdMs.
// Off (chance 100, cooldown 0) = every row may, as AttackRecoveryPct alone. Set live by EaSetGate, counts logged and cleared by EaGateReport.
#include "ea_gate_calc.h"  // pure, tests/decide_test.c
static EaGate g_ea_gate = {100, 0, 0x2545F491u, {{0}}};
static volatile LONG g_ea_gate_lock;
static void EaGateLock(void) { while (InterlockedCompareExchange(&g_ea_gate_lock, 1, 0)) YieldProcessor(); }
static void EaGateUnlock(void) { InterlockedExchange(&g_ea_gate_lock, 0); }
static int EaGateOk(uint64_t actor, uint64_t row, int frame, const N3CbBoss* b) {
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
// Boss Rush's pressure leads the follow-ups (rush_beat.h): 1 = the running attack flows into the next one, 0 = it plays out like stock,
// -1 = not led (no rhythm, or a boss whose attacks cannot be read): the chance and the cooldown decide.
// The game looks at the frame only as it passes: allowed later, he plays the whole recovery (log of 2026-12-24 15:48:27). So a follow-up that shall come
// late in an attack is told ahead: from = that frame, 0 = as early as it can.
static volatile LONG g_ea_lead = -1, g_ea_from;
// 2 = he may leave it from that very frame on, though a later blow of it is still to come: a cancel right after a blow (rush_event.h N3EvCut).
static void EaSetLead(int lead, int from) { InterlockedExchange(&g_ea_from, from); InterlockedExchange(&g_ea_lead, from > 0 ? (lead == 2 ? 2 : 1) : lead == 2 ? 1 : lead); }
// The last frame at which the running attack `row` deals damage (EaHitEndFrame) or lets a bullet go (move_shots.h), -1 = not known.
static __attribute__((noinline)) int EaHitEndSafe(uint64_t state, uint64_t row) {
    __try {
        uint64_t act = *(volatile uint64_t*)(state + EA_OFF_ACT_MAIN);
        if (!act || *(volatile uint64_t*)(act + 0x20) != row) {
            act = *(volatile uint64_t*)(state + EA_OFF_ACT_SUB);
            if (!act || *(volatile uint64_t*)(act + 0x20) != row) return -1;
        }
        const uint64_t harr = *(volatile uint64_t*)(act + 0x40);
        const int hfirst = *(volatile uint16_t*)(act + 0x48), hn = *(volatile uint16_t*)(act + 0x4A);
        return EaMax(MvShotOf(act, (const uint8_t*)row), harr && hn > 0 && hn <= 512 ? EaHitEndFrame((const uint8_t* const*)(harr + (uint64_t)hfirst * 8), hn) : -1);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
// The frame an attack really goes early at in a Boss Rush: 0 = not (stock). An early decision before the last hit frame would drop the hit
// (decide frame 46 -> 16 in the run's log), so the hit lands first and the next attack follows at once.
static __attribute__((noinline)) int EaReactSafe(uint64_t row) { __try { return EaReactRow((const uint8_t*)row); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
static int EaEarly(uint64_t state, uint64_t actor, uint64_t row, int stock, int v, const N3CbBoss* b) {
    const int lead = (int)g_ea_lead;
    if (lead == 0) return 0;
    if (lead < 0 && EaGateOff(*(volatile int*)&g_ea_gate.chance, *(volatile int*)&g_ea_gate.cdMs)) return v;
    if (EaReactSafe(row)) return 0;                                      // a stagger plays as the game has it
    if (lead == 2) { const int cut = (int)g_ea_from; return stock > 0 && cut > stock ? stock : cut; }
    const int end = EaHitEndSafe(state, row), at = lead == 1 && g_ea_from > v ? (int)g_ea_from : v, after = end > 0 && at <= end ? end + 1 : at;
    if (lead < 0 && !EaGateOk(actor, row, after, b)) return 0;
    return stock > 0 && after > stock ? stock : after;
}
// the row's fallback frame (EaFallbackFrame) read from the game's action object; -1 = none / unreadable / not an attack.
// when no own record has an end frame, the own last hit end (EaHitEndFrame); *src = 1 record end, 2 last hit end.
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
        const int h = EaMax(MvShotOf(act, (const uint8_t*)row), !harr || hn <= 0 || hn > 512 ? -1 : EaHitEndFrame((const uint8_t* const*)(harr + (uint64_t)hfirst * 8), hn));
        if (h > 0) *src = EA_SRC_HIT;
        return h;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
// Decide frame for (state, row): *fb = 1 when it is the scaled fallback frame (then the bit-19 sites must report bit 19 set).
static int EaDecide(uint64_t state, uint64_t row, int* fb, int* isBoss, N3CbBoss* b) {
    const int ea = *(volatile int16_t*)(row + EA_OFF_FRAME);
    const uint32_t f18 = *(volatile uint32_t*)(row + 0x18);
    const int pct = (int)g_ea_pct;
    *fb = 0; *isBoss = 0;
    if (pct == 100 || (EaNative(f18, ea) && ea == 0)) return ea;
    const uint64_t actor = *(volatile uint64_t*)(state + EA_OFF_ACTOR);
    *isBoss = DcFindBoss(actor, b);
    if (!(g_dc_scope || *isBoss)) return ea;
    if (EaNative(f18, ea)) { const int v = EaEarly(state, actor, row, ea, EaScale(ea, pct), b); return v > 0 ? v : ea; }  // Boss Rush lockout: stock
    if (!EaFallbackOn(pct)) return ea;
    int src;
    const int f = EaFallbackSafe(state, row, &src);
    if (f <= 0) return ea;
    int v = src == EA_SRC_HIT ? f : EaScale(f, pct);   // last hit end: never earlier than the last hit
    if ((v = EaEarly(state, actor, row, f, v, b)) <= 0) return ea;               // Boss Rush lockout: the row keeps its stock frame (no bit 19 either)
    *fb = src;
    return v;
}
static void EaLogRow(uint64_t state, uint64_t row, const N3CbBoss* b, int ea, int v, int fb) {
    const uint64_t actor = *(volatile uint64_t*)(state + EA_OFF_ACTOR);
    const int slot = (int)((actor >> 4) % DC_BOSS_MAX);  // a log-throttle slot per boss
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
// scoped AI (EA rows) or the scaled fallback frame.
static int EaGet(uint64_t state, uint64_t row) {
    int fb, isBoss; N3CbBoss b;
    const int ea = *(volatile int16_t*)(row + EA_OFF_FRAME);
    const int v = EaDecide(state, row, &fb, &isBoss, &b);
    if (isBoss && (fb || v != ea)) EaLogRow(state, row, &b, ea, v, fb);  // one line per new boss row (the A/B log), rate-limited
    return v;
}
// Called from the bit-19 stubs (0x480105 rdi / 0x4801C2 rsi): the row's u32 +0x18, with bit 19 added when the fallback frame applies.
static uint32_t EaBits(uint64_t state, uint64_t row) {
    const uint32_t f18 = *(volatile uint32_t*)(row + 0x18);
    if (!EaFallbackOn((int)g_ea_pct) || EaNative(f18, *(volatile int16_t*)(row + EA_OFF_FRAME))) return f18;
    int fb, isBoss; N3CbBoss b;
    EaDecide(state, row, &fb, &isBoss, &b);
    return fb ? f18 | EA_BIT19 : f18;
}
static inline __attribute__((always_inline)) void EaStubAll(uint8_t* st) {
    for (int i = 0; i < 3; ++i) EaStub(st + i * 64, i == 2, i == 1, (uint64_t)EaGet);
    for (int i = 0; i < 2; ++i) EaStubEx(st + (3 + i) * 64, i == 1, 0, (uint64_t)EaBits, 1);
    FlushInstructionCache(GetCurrentProcess(), st, 5 * 64);
}
static inline __attribute__((always_inline)) int EaPatchOne(uint8_t* s, int len, uint8_t* st, int i) {
    uint8_t patch[8] = {0xE8, 0, 0, 0, 0, 0x90, 0x90, 0x90};
    const int32_t rel = (int32_t)((intptr_t)(st + i * 64) - (intptr_t)(s + 5)); memcpy(patch + 1, &rel, 4);
    N3Page pg;
    if (!N3PageOpen(&pg, s, len, PAGE_EXECUTE_READWRITE)) return 0;
    memcpy(s, patch, len); N3PageClose(&pg); FlushInstructionCache(GetCurrentProcess(), s, len);
    return 1;
}
// the five sites hold the game's own bytes on this build (dry check: nothing patched)
static int EaSitesMatch(void) {
    const uintptr_t r[5] = {Grva(0x48008D), Grva(0x4800D4), Grva(0x4801CC), Grva(0x480105), Grva(0x4801C2)};
    int ok = 1;
    for (int i = 0; i < 5 && ok; ++i) {
        if (!r[i]) { ok = 0; break; }
        __try { ok = !memcmp((const void*)(B + r[i]), i < 3 ? kEaLoad[i] : kEaBit[i - 3], i < 3 ? 7 : 8); } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
    }
    return ok;
}
// Fail closed: only when pct != 100 and all five sites hold the expected bytes (one near stub page; all or nothing).
// arm = 1 (Boss Rush move cancelling): install at pct 100 too. At 100 every hooked load returns the game's own value (EaDecide returns
// at once, EaBits keeps the row bits), so the hook is neutral until a rush sets another pct live (EaSetLive), and back to 100 after.
static int EaInstallLocked(int pct_ini, int arm) {
    const int pct = EaClampPct(pct_ini);
    InterlockedExchange(&g_ea_pct, pct);
    if (g_ea_state) return g_ea_state == 1;
    if (pct == 100 && !arm) { Log("AGGREA: off (AttackRecoveryPct 100 = stock decide frame row+0xEA)"); return 0; }
    // Boss Rush arm at 100: a site that does not match this build skips it with the AGGREA log line only (no pattern-skip report)
    const int stockArm = arm && pct == 100;
    static const uintptr_t kRva[3] = {0x48008D, 0x4800D4, 0x4801CC};
    uint8_t* site[3];
    for (int i = 0; i < 3; ++i) {
        site[i] = i == 0 ? (uint8_t*)(B + Grva(0x48008D)) : i == 1 ? (uint8_t*)(B + Grva(0x4800D4)) : (uint8_t*)(B + Grva(0x4801CC));
        if (site[i] == (uint8_t*)B || memcmp(site[i], kEaLoad[i], 7)) { g_ea_state = -1; Log("AGGREA: load %zX mismatch, decide frame not scaled (pct=%d ignored)", (size_t)kRva[i], pct); if (!stockArm) PSkip_Off("Combat", "AGGREA decide frame", "AttackRecoveryPct");  /* #163749 */ return 0; }
    }
    // the two bit-19 tests (main row rdi, sub row rsi) report bit 19 for a fallback row; all five sites or nothing.
    uint8_t* bit[2] = {(uint8_t*)(B + Grva(0x480105)), (uint8_t*)(B + Grva(0x4801C2))};
    for (int i = 0; i < 2; ++i)
        if (bit[i] == (uint8_t*)B || memcmp(bit[i], kEaBit[i], 8)) {
            g_ea_state = -1; Log("AGGREA: bit-19 test %s mismatch, decide frame not scaled (pct=%d ignored)", i ? "4801C2" : "480105", pct); if (!stockArm) PSkip_Off("Combat", "AGGREA decide frame", "AttackRecoveryPct");  /* #163749 */ return 0;
        }
    uint8_t* st = 0;
    for (uintptr_t a = ((uintptr_t)site[0] - 0x70000000) & ~0xFFFFull; a < (uintptr_t)site[0] + 0x70000000 && !st; a += 0x10000)
        st = (uint8_t*)VirtualAlloc((void*)a, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!st) { g_ea_state = -1; Log("AGGREA: no near stub, not installed"); return 0; }
    // one owner per site (Core's hook ledger): a site another module already claimed = not installed, nothing patched
    static const char* const kWhat[5] = {"decide frame 48008D", "decide frame 4800D4", "decide frame 4801CC", "decide bit-19 480105", "decide bit-19 4801C2"};
    for (int i = 0; i < 5; ++i)
        if (!DC_CLAIM(i < 3 ? site[i] : bit[i - 3], i < 3 ? 7 : 8, kWhat[i])) {
            g_ea_state = -1; VirtualFree(st, 0, MEM_RELEASE); Log("AGGREA: %s is claimed by another module, decide frame not installed", kWhat[i]); return 0;
        }
    EaStubAll(st);
    HANDLE guard = N3FreezeEnter(N3_FREEZE_WAIT_MS);  // over all five: refused before the first one or not at all
    if (!guard) { g_ea_state = -1; VirtualFree(st, 0, MEM_RELEASE); Log("AGGREA: another module holds the code guard, decide frame not installed"); return 0; }
    int done = 0;
    for (int i = 0; i < 5; ++i) {
        uint8_t* s = i < 3 ? site[i] : bit[i - 3];
        const int len = i < 3 ? 7 : 8;
        done += EaPatchOne(s, len, st, i);
    }
    N3FreezeLeave(guard);
    if (done < 5) Log("AGGREA: %d of 5 sites written (page not writable)", done);
    g_ea_state = 1;
    if (arm && pct == 100) Log("AGGREA: armed at stock for Boss Rush move cancelling (pct 100 = the game's own decide frame until a rush sets it)");
    Log("AGGREA: installed pct=%d scope=%s (decide frame row+0xEA x%.2f at 48008D / 4800D4 / 4801CC; EA -1 / no bit 19 attack rows use the own "
        "record end fallback via 480105 / 4801C2)", pct, (g_dc_scope ? "all AI characters" : "bosses only"), pct / 100.0);
    return 1;
}
// Enemy AI's thread, the tool's ready thread and the game tick (Boss Rush) can all ask at the same moment, right when the game code is
// decrypted: one installs, the others wait for its answer. Unlocked, the second one found the first one's half-written calls, took them for
// another game version and left g_ea_state -1 with the hook in. A stock arm (arm = 1) that comes second changes nothing.
static SRWLOCK g_ea_install_lock = SRWLOCK_INIT;
static int EaInstallEx(int pct_ini, int arm) {
    AcquireSRWLockExclusive(&g_ea_install_lock);
    const int r = arm && g_ea_state ? g_ea_state == 1 : EaInstallLocked(pct_ini, arm);
    ReleaseSRWLockExclusive(&g_ea_install_lock);
    return r;
}
// 1 = the hook is in, or its sites match this game version. Waits for a running install (its half-written sites match nothing).
static int EaUsable(void) {
    AcquireSRWLockShared(&g_ea_install_lock);
    const int r = g_ea_state ? g_ea_state == 1 : EaSitesMatch();
    ReleaseSRWLockShared(&g_ea_install_lock);
    return r;
}
static int EaInstall(int pct_ini) { return EaInstallEx(pct_ini, 0); }
// Boss Rush: arm the hook at stock when [BossAI] AttackRecoveryPct left it off (never touches an installed pct).
static int EaArmStock(void) { return EaInstallEx(100, 1); }
// Boss Rush: the decide-frame pct live (only when the hook is in; patching code mid-fight is never done). 0 = not installed.
static int EaSetLive(int pct) {
    if (g_ea_state != 1) return 0;
    const int v = EaClampPct(pct), was = (int)InterlockedExchange(&g_ea_pct, v);
    if (was != v) Log("AGGREA: decide frame pct %d -> %d (Boss Rush)", was, v);
    return 1;
}
#endif
