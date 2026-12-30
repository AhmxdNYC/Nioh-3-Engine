// tools/combat/tests/decide_test.c - the boss decide frame row+0xEA (tools/combat/combat_decide.h), moved with the hook from Enemy AI
// (was Nioh3Training/tests/boss_ai_cd_test.c parts 7 and 8). No game access: fake sites with the real game bytes on a fake image.
// (7) decide frame row+0xEA: EaScale; the three 7-byte loads patched to the near stubs return EA*pct/100 for a published
//     boss actor (state+0xE0), stock otherwise, keep the live rcx; a mismatching load fails closed.
// (8) EA -1 fallback: EaRowMark / EaAttackRow / EaFallbackFrame on synthetic records; the two bit-19 tests report bit 19
//     only for a boss attack row whose own transition list has an end frame; own last hit end; Boss Rush live pct, the
//     move-cancel lockout (ea_gate_calc.h), the stock arm and the arm skip on a mismatching build.
// Plus: owner lists (DcPublish per owner, an owner clearing its list leaves another's), EaSitesMatch, and a refused hook_claim.
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#undef NDEBUG
#include <assert.h>
static uintptr_t B;
static uintptr_t Grva(uintptr_t rva) { return rva; }
static char g_last[512]; static int g_nlog;
static void Log(const char* f, ...) { va_list a; va_start(a, f); vsnprintf(g_last, sizeof g_last, f, a); va_end(a); ++g_nlog; printf("  log: %s\n", g_last); }
#include "../../../shared/pattern_skip.h"
#include "../../../shared/abi/combat_abi.h"
static int g_claim_refuse = -1, g_claims;
static void (*g_claim_hook)(void);  // runs once, inside a running install
static int TestClaim(uintptr_t s, uint32_t len, const char* what) {
    (void)s; (void)len; (void)what;
    if (g_claim_hook) { void (*h)(void) = g_claim_hook; g_claim_hook = 0; h(); }
    return g_claims++ != g_claim_refuse;
}
#define DC_CLAIM(site, len, what) TestClaim((uintptr_t)(site), (len), (what))
#include "../combat_decide.h"

// a second thread that asks while the first one is inside the install (Boss Rush's tick against the ready thread / Enemy AI)
static HANDLE g_second; static volatile LONG g_second_arm, g_second_usable;
static DWORD WINAPI SecondAsk(LPVOID p) { (void)p; g_second_arm = EaArmStock(); g_second_usable = EaUsable(); return 0; }
static void StartSecond(void) { g_second = CreateThread(0, 0, SecondAsk, 0, 0, 0); assert(g_second); WaitForSingleObject(g_second, 300); }

int main(void) {
    {   // owner lists: one list per owner; an owner that clears its list leaves the other's
        N3CbBoss a, c, o; memset(&a, 0, sizeof a); memset(&c, 0, sizeof c);
        a.actor = 0xA0; a.chr = 1; strcpy(a.name, "A"); c.actor = 0xC0; c.chr = 2; strcpy(c.name, "C");
        assert(DcPublish("EnemyAI", &a, 1) == 1 && DcPublish("Other", &c, 1) == 1);
        assert(DcFindBoss(0xA0, &o) && o.chr == 1 && DcFindBoss(0xC0, &o) && o.chr == 2 && !DcFindBoss(0xB0, &o) && !DcFindBoss(0, &o));
        assert(DcPublish("EnemyAI", 0, 0) == 0 && !DcFindBoss(0xA0, &o) && DcFindBoss(0xC0, &o));
        DcPublish("Other", 0, 0);
        printf("owner lists: ok\n");
    }
    {   // (7) lever 4: decide frame row+0xEA. EaScale, then the three stubs run from fake sites that do the native load.
        assert(EaScale(200, 100) == 200 && EaScale(200, 50) == 100 && EaScale(158, 30) == 47 && EaScale(1, 10) == 1);
        assert(EaScale(0, 50) == 0 && EaScale(-5, 50) == -5 && EaScale(20000, 400) == 0x7FFF);
        // Fake image: v2.02 RVAs 48008D / 4800D4 / 4801CC each sit inside a small function that does the native load.
        // site k: push rbx; push rdi; push rsi; mov rbx,rcx; mov rdi,rdx; mov rsi,rdx; mov ecx,77 (live rcx); <7-byte load>;
        // (k 1: mov eax,edx); add eax,ecx (rcx must survive the stub); pop rsi; pop rdi; pop rbx; ret. 3 pushes + ret = aligned call site.
        typedef int (*SiteFn)(uint64_t, uint64_t);
        uint8_t* img = (uint8_t*)VirtualAlloc(0, 0x490000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); assert(img);
        const uintptr_t rv[3] = {0x48008D, 0x4800D4, 0x4801CC};
        uint8_t* fn[3];
        static const uint8_t pre[] = {0x53, 0x57, 0x56, 0x48, 0x89, 0xCB, 0x48, 0x89, 0xD7, 0x48, 0x89, 0xD6, 0xB9, 77, 0, 0, 0};
        static const uint8_t post[] = {0x01, 0xC8, 0x5E, 0x5F, 0x5B, 0xC3};
        for (int k = 0; k < 3; ++k) {
            // k 2 (sub action): as in the game, 4801C2 'mov eax,[rsi+0x18]; bt rax,0x13; jae +N' sits right before the 4801CC load;
            // jae (bit 19 clear) returns -1 = 'never'.
            const uintptr_t at = k == 2 ? 0x4801C2 : rv[k];
            uint8_t* p = fn[k] = img + at - sizeof pre;
            memcpy(p, pre, sizeof pre); p += sizeof pre;
            assert(p == img + at);
            uint8_t* jae = 0;
            if (k == 2) { memcpy(p, kEaBit[1], 8); p += 8; *p++ = 0x73; jae = p++; assert(p == img + rv[2]); }
            memcpy(p, kEaLoad[k], 7); p += 7;
            if (k == 1) { *p++ = 0x89; *p++ = 0xD0; }  // mov eax, edx
            memcpy(p, post, sizeof post); p += sizeof post;
            if (jae) { *jae = (uint8_t)(p - (jae + 1)); *p++ = 0xB8; memset(p, 0xFF, 4); p += 4; memcpy(p, post + 2, 4); }  // mov eax,-1; pops; ret
        }
        // main-row bit-19 test 480105: returns (CF ? 1000 : 0) + ecx (the live rcx must survive the stub)
        uint8_t* fbit = img + 0x480105 - sizeof pre;
        {
            uint8_t* p = fbit; memcpy(p, pre, sizeof pre); p += sizeof pre; assert(p == img + 0x480105);
            memcpy(p, kEaBit[0], 8); p += 8;
            static const uint8_t t[] = {0x0F, 0x92, 0xC0, 0x0F, 0xB6, 0xC0, 0x69, 0xC0, 0xE8, 0x03, 0x00, 0x00};  // setc al; movzx eax,al; imul eax,1000
            memcpy(p, t, sizeof t); p += sizeof t; memcpy(p, post, sizeof post);
        }
        static uint8_t row[0x150], state[0x400], actor[16], other[16];
        int16_t ea = 200; memcpy(row + 0xEA, &ea, 2);
        uint32_t f18 = EA_BIT19; memcpy(row + 0x18, &f18, 4);  // an EA row: bit 19 set (all 80 Yoritomo EA rows have it)
        uint64_t ap = (uint64_t)actor; memcpy(state + 0xE0, &ap, 8);
        for (int k = 0; k < 3; ++k) assert(((SiteFn)fn[k])((uint64_t)state, (uint64_t)row) == 277);  // native: 200 + 77
        assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)row) == 1077);                   // native bit-19 test: CF set + live ecx
        B = (uintptr_t)img;
        N3CbBoss eb; memset(&eb, 0, sizeof eb); eb.actor = (uint64_t)actor; eb.chr = 0xB35; strcpy(eb.name, "Yoritomo");
        DcPublish("test", &eb, 1); InterlockedExchange(&g_dc_scope, 0);
        assert(EaInstall(100) == 0 && g_ea_state == 0);                       // 100 = not installed
        assert(EaSetLive(70) == 0 && g_ea_pct == 100);                       // Boss Rush: no live pct before the hook is in (never patched mid-fight)
        assert(EaInstall(50) == 1 && g_ea_state == 1 && img[0x48008D] == 0xE8 && img[0x48008D + 5] == 0x90 && img[0x4801CC] == 0xE8);
        for (int k = 0; k < 3; ++k) {
            const int r = ((SiteFn)fn[k])((uint64_t)state, (uint64_t)row);
            printf("  ea site %d -> %d\n", k, r); assert(r == 100 + 77);           // boss: 200 * 50%, live ecx 77 kept
        }
        assert(strstr(g_last, "AGGREA: Yoritomo (chr 2869)") && strstr(g_last, "decide frame 200 -> 100"));
        ap = (uint64_t)other; memcpy(state + 0xE0, &ap, 8);
        for (int k = 0; k < 3; ++k) assert(((SiteFn)fn[k])((uint64_t)state, (uint64_t)row) == 277);  // not a boss: stock
        InterlockedExchange(&g_dc_scope, 1);
        assert(((SiteFn)fn[1])((uint64_t)state, (uint64_t)row) == 177);       // scope all: everyone
        InterlockedExchange(&g_ea_pct, 100); assert(((SiteFn)fn[2])((uint64_t)state, (uint64_t)row) == 277);  // live back to stock
        ea = -3; memcpy(row + 0xEA, &ea, 2); InterlockedExchange(&g_ea_pct, 50);
        assert(((SiteFn)fn[0])((uint64_t)state, (uint64_t)row) == 74);        // <= 0 untouched
        DcPublish("test", 0, 0); InterlockedExchange(&g_dc_scope, 0);
        {   // (8) fallback decide frame for EA -1 / no bit 19 attack rows
            static uint8_t r2[0x150], act[0x100], act2[0x100], rec[6][0x80];
            assert(EaNative(EA_BIT19, 200) && EaNative(EA_BIT19, 0) && !EaNative(EA_BIT19, -1) && !EaNative(0, 200) && !EaNative(0, -1));
            memset(r2, 0xFF, sizeof r2);                                    // every mark / block word unset (0xFFFF)
            int16_t w = 90; memcpy(r2 + 0x24, &w, 2);                       // mark -101 -> row+0x24 = 90
            uint32_t z = 0; memcpy(r2 + 0x18, &z, 4); uint16_t u0 = 0; memcpy(r2 + 0x04, &u0, 2);
            assert(EaRowMark(r2, -101) == 90 && EaRowMark(r2, -104) == -1 && EaRowMark(r2, 75) == 75 && EaRowMark(r2, -99) == -99);
            assert(!EaAttackRow(r2, 0) && EaAttackRow(r2, 2));
            uint16_t blk = 5, ff = 0xFFFF, great = 0x2000;
            memcpy(r2 + 0x13C, &blk, 2); assert(EaAttackRow(r2, 0)); memcpy(r2 + 0x13C, &ff, 2);
            memcpy(r2 + 0x04, &great, 2); assert(EaAttackRow(r2, 0)); memcpy(r2 + 0x04, &u0, 2);
            // records: 75 (reserve), 120 disabled (+0x19 0xFF), mark -101 = 90 (timed), 200 with +0x48 & 0x2000000 (off), 0x7FFF (motion end only)
            const int16_t ends[5] = {75, 120, -101, 200, 0x7FFF};
            const uint8_t kinds[5] = {2, 0xFF, 0, 0, 1};
            const uint64_t fl[5] = {0, 0, 0x40, 0x2000000, 0};
            const uint8_t* rp[6] = {rec[5]};                                // [0] = a record before 'first' (another row's: end 500)
            int16_t e500 = 500; memcpy(rec[5] + 0x0E, &e500, 2);
            for (int i = 0; i < 5; ++i) { memcpy(rec[i] + 0x0E, &ends[i], 2); rec[i][0x19] = kinds[i]; memcpy(rec[i] + 0x48, &fl[i], 8); rp[1 + i] = rec[i]; }
            assert(EaFallbackFrame(r2, rp + 1, 5) == 90 && EaFallbackFrame(r2, rp + 1, 1) == 75 && EaFallbackFrame(r2, rp + 2, 1) == -1);
            assert(EaFallbackFrame(r2, rp, 6) == 500 && EaFallbackFrame(r2, rp + 4, 2) == -1);
            // game shape: state+0xE8 -> action object (+0x20 row, u16 +0x4A own hitbox count, +0x50 record pointers, u16 +0x58 first / +0x5A count)
            uint64_t q = (uint64_t)r2; memcpy(act + 0x20, &q, 8);
            q = (uint64_t)rp; memcpy(act + 0x50, &q, 8);
            uint16_t first = 1, cnt = 5, nh = 3;
            memcpy(act + 0x58, &first, 2); memcpy(act + 0x5A, &cnt, 2); memcpy(act + 0x4A, &nh, 2);
            q = (uint64_t)act; memcpy(state + 0xE8, &q, 8);
            ap = (uint64_t)actor; memcpy(state + 0xE0, &ap, 8);
            N3CbBoss yb; memset(&yb, 0, sizeof yb); yb.actor = (uint64_t)actor; yb.chr = 560912; strcpy(yb.name, "Yasha");
            DcPublish("test", &yb, 1); InterlockedExchange(&g_ea_pct, 50);
            { int src = 0; assert(EaFallbackSafe((uint64_t)state, (uint64_t)r2, &src) == 90 && src == EA_SRC_RECORD); }
            assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)r2) == 1077);                // bit 19 reported for the fallback row
            assert(((SiteFn)fn[0])((uint64_t)state, (uint64_t)r2) == 45 + 77);           // decide frame = own end 90 x 50%
            assert(strstr(g_last, "AGGREA: Yasha (chr 560912)") && strstr(g_last, "decide frame 90 -> 45 (pct 50, src fallback") &&
                   strstr(g_last, "EA -1 bit19 0"));
            assert(((SiteFn)fn[1])((uint64_t)state, (uint64_t)r2) == 45 + 77);           // 'past' test load: same frame
            // sub action: the row is [state+0x2E8]+0x20 (state+0xE8 holds another action) -> 4801C2 + 4801CC path
            memset(act2, 0, sizeof act2); q = (uint64_t)act2; memcpy(state + 0xE8, &q, 8); q = (uint64_t)act; memcpy(state + 0x2E8, &q, 8);
            assert(((SiteFn)fn[2])((uint64_t)state, (uint64_t)r2) == 45 + 77);
            InterlockedExchange(&g_ea_pct, 100);                                           // live back to stock: bit clear, jae = never
            assert(((SiteFn)fn[2])((uint64_t)state, (uint64_t)r2) == -1 && ((SiteFn)fbit)((uint64_t)state, (uint64_t)r2) == 77);
            InterlockedExchange(&g_ea_pct, 50); memset(state + 0x2E8, 0, 8); q = (uint64_t)act; memcpy(state + 0xE8, &q, 8);
            // not an attack row (no own hitbox, no block, not great): stock
            nh = 0; memcpy(act + 0x4A, &nh, 2);
            assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)r2) == 77 && ((SiteFn)fn[0])((uint64_t)state, (uint64_t)r2) == -1 + 77);
            nh = 3; memcpy(act + 0x4A, &nh, 2);
            // the state's action is not this row: stock
            uint64_t other_row = (uint64_t)row; memcpy(act + 0x20, &other_row, 8);
            assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)r2) == 77);
            q = (uint64_t)r2; memcpy(act + 0x20, &q, 8);
            // no own end frame (only the disabled record): stock
            first = 2; cnt = 1; memcpy(act + 0x58, &first, 2); memcpy(act + 0x5A, &cnt, 2);
            assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)r2) == 77);
            {   // his bullets: the last own event that makes one, also through an event it calls; an unmade one (kind FF) and a shared event (from the count on) are none
                static uint8_t e[4][0xD0], rw[0x150]; const uint8_t* const ev[4] = {e[0], e[1], e[2], e[3]}; memset(rw, 0xFF, sizeof rw); memset(e, 0, sizeof e);
                for (int i = 0; i < 4; ++i) { e[i][0x1B] = 0xFF; memset(e[i] + 0x68, 0xFF, 2); }
                e[1][0x1B] = 2; e[1][0x1C] = 7; e[2][0x68] = 1; e[2][0x69] = 0;
                const uint16_t w1[8] = {1, 40, 0, 2, 158, 0, 0, 300}; memcpy(rw + 0x40, w1, 16);
                assert(MvShotLast(rw, ev, 4) == 158 && MvShotLast(rw, ev, 2) == 40 && MvShotLast(rw, ev, 1) == -1); e[2][0x68] = 2; assert(MvShotLast(rw, ev, 4) == 40);   // one that calls itself ends
            }
            {   // second tier: no own record end -> the own last timed damaging hitbox end (action +0x40/+0x48/+0x4A), NOT scaled
                static uint8_t hb[5][192];
                const uint8_t* hp[6] = {hb[4]};                             // [0] = another row's hitbox before 'first' (end 400)
                const uint16_t hs[4] = {30, 60, 0xFFFF, 70}, he[4] = {0xFFFF, 66, 0xFFFF, 95}, hl[4] = {8, 0, 0, 0}, hpw[4] = {10, 12, 15, 0};
                uint16_t s400 = 390, e400 = 400, p1 = 1; memcpy(hb[4] + 0x08, &s400, 2); memcpy(hb[4] + 0x0A, &e400, 2); memcpy(hb[4] + 0x10, &p1, 2);
                for (int i = 0; i < 4; ++i) {   // 30+8 = 38 (length), 60..66, untimed (spawned object), 70..95 with no power / element (not a hit)
                    memcpy(hb[i] + 0x08, &hs[i], 2); memcpy(hb[i] + 0x0A, &he[i], 2); memcpy(hb[i] + 0x0C, &hl[i], 2); memcpy(hb[i] + 0x10, &hpw[i], 2);
                    hp[1 + i] = hb[i];
                }
                assert(EaHitEndFrame(hp + 1, 4) == 66 && EaHitEndFrame(hp + 1, 1) == 38 && EaHitEndFrame(hp + 3, 2) == -1 && EaHitEndFrame(hp, 5) == 400);
                assert(EaHitFirstFrame(hp + 1, 4) == 30 && EaHitFirstFrame(hp + 2, 3) == 60 && EaHitFirstFrame(hp + 3, 2) == 0 && EaHitFirstFrame(hp, 0) == 0);
                {   // blow by blow: sorted, rows that overlap or touch are one, no power counts for nothing, FFFF at +0x14 is a grab, too many = not known
                    static uint8_t r[6][0xC0]; const uint8_t* q[6]; static const uint16_t v[6][5] = {{93, 101, 0, 30, 1}, {52, 60, 0, 30, 1}, {58, 0xFFFF, 5, 30, 1}, {64, 66, 0, 30, 1}, {70, 80, 0, 0, 1}, {0xFFFF, 0, 0, 30, 1}};
                    for (int i = 0; i < 6; ++i) { memset(r[i], 0, sizeof r[i]); memcpy(r[i] + 8, v[i], 6); memcpy(r[i] + 0x10, &v[i][3], 2); memcpy(r[i] + 0x14, &v[i][4], 2); q[i] = r[i]; }
                    short ws[4], we[4]; int grab = 7; assert(EaHitWindows(q, 6, ws, we, 4, &grab) == 2 && !grab && ws[0] == 52 && we[0] == 66 && ws[1] == 93 && we[1] == 101); assert(EaHitWindows(q, 6, ws, we, 1, &grab) == 0 && EaHitWindows(q, 0, ws, we, 4, &grab) == 0);
                    memset(r[4] + 0x14, 0xFF, 2); EaHitWindows(q, 6, ws, we, 4, &grab); assert(grab == 1); }
                uint16_t el = 3; memcpy(hb[3] + 0x12, &el, 2); assert(EaHitEndFrame(hp + 1, 4) == 95); el = 0; memcpy(hb[3] + 0x12, &el, 2);
                q = (uint64_t)hp; memcpy(act + 0x40, &q, 8);
                uint16_t hfirst = 1, hcnt = 4; memcpy(act + 0x48, &hfirst, 2); memcpy(act + 0x4A, &hcnt, 2);
                int src = 0; assert(EaFallbackSafe((uint64_t)state, (uint64_t)r2, &src) == 66 && src == EA_SRC_HIT);
                {   // Boss Rush's beat: the running action read from the actor alone ([[actor+0x3B0]+8] = the state, checked by its actor)
                    static uint8_t boss[0x400]; uint64_t box[2] = {0, (uint64_t)state}, p2 = (uint64_t)box, me = (uint64_t)boss, was; EaAct x;
                    memcpy(boss + 0x3B0, &p2, 8);
                    assert(!EaActRead(me, 35, &x) && !x.row && !x.attack && !x.hit && !x.end);      // another actor's state
                    memcpy(&was, state + 0xE0, 8); memcpy(state + 0xE0, &me, 8);
                    assert(EaActRead(me, 35, &x) == 1 && x.row == (uint64_t)r2 && x.attack == 1 && x.hit == 30 && x.end == 66 && !x.react && !x.link);
                    uint64_t none = 0; memcpy(state + 0xE8, &none, 8); assert(EaActRead(me, 35, &x) == 1 && !x.row && !x.attack);  // no action
                    q = (uint64_t)act; memcpy(state + 0xE8, &q, 8);
                    {   // a stagger = a motion of 30000 or more: told apart from a string's next part (0x4E77, motion 1101) and never led; the string's link
                        uint8_t keep[sizeof r2]; memcpy(keep, r2, sizeof keep); uint16_t v = 0x4E77, n0 = 0; memcpy(r2 + 0x0C, &v, 2); memcpy(act + 0x4A, &n0, 2); v = 1101; memcpy(r2 + 0x20, &v, 2); v = 0x4E78; memcpy(r2 + 0xE0, &v, 2);
                        assert(EaActRead(me, 35, &x) == 1 && !x.react && x.link && !x.attack);
                        EaSetLead(1, 0); assert(EaEarly((uint64_t)state, me, (uint64_t)r2, 40, 14, 0) == 14);
                        EaSetLead(0, 30); assert(EaEarly((uint64_t)state, me, (uint64_t)r2, 40, 14, 0) == 30);     // told ahead: from frame 30
                        EaSetLead(0, 90); assert(EaEarly((uint64_t)state, me, (uint64_t)r2, 40, 14, 0) == 40);     // never later than the game's own
                        EaSetLead(2, 9); assert(EaEarly((uint64_t)state, me, (uint64_t)r2, 40, 14, 0) == 9); EaSetLead(2, 90); assert(EaEarly((uint64_t)state, me, (uint64_t)r2, 40, 14, 0) == 40);   // after a blow inside the attack
                        EaSetLead(0, 0); assert(EaEarly((uint64_t)state, me, (uint64_t)r2, 40, 14, 0) == 0);
                        v = 30005; memcpy(r2 + 0x20, &v, 2); v = 2; memcpy(r2 + 0xE0, &v, 2); EaSetLead(1, 0);
                        assert(EaActRead(me, 35, &x) == 1 && x.react && !x.link && !x.attack && EaEarly((uint64_t)state, me, (uint64_t)r2, 40, 14, 0) == 0);
                        // no hit frame, a decide frame of its own: he can follow up from its share of it
                        v = 1000; memcpy(r2 + 0x20, &v, 2); v = 7; memcpy(r2 + 0x13C, &v, 2); int16_t ea = 220; memcpy(r2 + EA_OFF_FRAME, &ea, 2); uint32_t fl = EA_BIT19; memcpy(r2 + 0x18, &fl, 4);
                        assert(EaActRead(me, 35, &x) == 1 && x.attack && !x.hit && x.end == 77);
                        EaSetLead(-1, 0); memcpy(r2, keep, sizeof keep); n0 = 4; memcpy(act + 0x4A, &n0, 2);
                    }
                    memcpy(state + 0xE0, &was, 8);
                    assert(!EaActRead(0, 35, &x) && !EaActRead(0x10, 35, &x));    // unreadable
                }
                memset(g_ea_last_row, 0, sizeof g_ea_last_row);  // log slots are per actor hash now
                assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)r2) == 1077);           // bit 19 reported
                assert(((SiteFn)fn[0])((uint64_t)state, (uint64_t)r2) == 66 + 77);       // decide frame = last hit end 66, not 66 x 50%
                assert(strstr(g_last, "decide frame 66 -> 66 (pct 50, src fallback: own last hit end"));
                InterlockedExchange(&g_ea_pct, 100);
                assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)r2) == 77 && ((SiteFn)fn[0])((uint64_t)state, (uint64_t)r2) == -1 + 77);  // stock
                InterlockedExchange(&g_ea_pct, 150);
                assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)r2) == 77);           // calmer: never moves a row onto a decide frame
                InterlockedExchange(&g_ea_pct, 50);
                first = 1; cnt = 5; memcpy(act + 0x58, &first, 2); memcpy(act + 0x5A, &cnt, 2);
                src = 0; assert(EaFallbackSafe((uint64_t)state, (uint64_t)r2, &src) == 90 && src == EA_SRC_RECORD);  // a record end wins
                first = 2; cnt = 1; memcpy(act + 0x58, &first, 2); memcpy(act + 0x5A, &cnt, 2);
                memset(act + 0x40, 0, 8); memset(act + 0x48, 0, 2); nh = 3; memcpy(act + 0x4A, &nh, 2);  // back: no hitbox list
                assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)r2) == 77);
            }
            first = 1; cnt = 5; memcpy(act + 0x58, &first, 2); memcpy(act + 0x5A, &cnt, 2);
            // not a boss: stock (scope boss)
            ap = (uint64_t)other; memcpy(state + 0xE0, &ap, 8);
            assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)r2) == 77 && ((SiteFn)fn[0])((uint64_t)state, (uint64_t)r2) == 76);
            ap = (uint64_t)actor; memcpy(state + 0xE0, &ap, 8);
            // bit 19 set but EA -1 (Yoritomo phase 2 shape): fallback too, bit already set
            z = EA_BIT19; memcpy(r2 + 0x18, &z, 4);
            assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)r2) == 1077 && ((SiteFn)fn[0])((uint64_t)state, (uint64_t)r2) == 122);
            // no bit 19 but EA > 0 ('nobit': EA is never read natively): the fallback frame, not EA
            z = 0; memcpy(r2 + 0x18, &z, 4); int16_t e80 = 80; memcpy(r2 + 0xEA, &e80, 2);
            assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)r2) == 1077 && ((SiteFn)fn[0])((uint64_t)state, (uint64_t)r2) == 122);
            // an EA row (bit 19, EA 200) keeps lever 4 exactly: bit from the data, EA x 50%
            memset(g_ea_last_row, 0, sizeof g_ea_last_row);  // log slots are per actor hash now
            z = EA_BIT19; memcpy(r2 + 0x18, &z, 4); int16_t e200 = 200; memcpy(r2 + 0xEA, &e200, 2);
            assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)r2) == 1077 && ((SiteFn)fn[0])((uint64_t)state, (uint64_t)r2) == 177);
            assert(strstr(g_last, "decide frame 200 -> 100 (pct 50, src EA)"));
            // EA 0 with bit 19: decides from frame 0 already, untouched
            int16_t e0 = 0; memcpy(r2 + 0xEA, &e0, 2);
            assert(((SiteFn)fn[0])((uint64_t)state, (uint64_t)r2) == 77);
            // regression #154037: pct >= 100 ('calmer', 200) never takes the fallback: EA -1 / no bit 19 row stays stock, fb 0
            assert(!EaFallbackOn(100) && !EaFallbackOn(200) && !EaFallbackOn(0) && EaFallbackOn(50) && EaFallbackOn(99));
            int16_t em1 = -1; memcpy(r2 + 0xEA, &em1, 2); z = 0; memcpy(r2 + 0x18, &z, 4);
            InterlockedExchange(&g_ea_pct, 200);
            { int fb = 7, isb; N3CbBoss bb; assert(EaDecide((uint64_t)state, (uint64_t)r2, &fb, &isb, &bb) == -1 && fb == 0); }
            assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)r2) == 77 && ((SiteFn)fn[0])((uint64_t)state, (uint64_t)r2) == -1 + 77);
            z = EA_BIT19; memcpy(r2 + 0x18, &z, 4);                                        // bit 19 + EA -1 at pct 200: stock too
            { int fb = 7, isb; N3CbBoss bb; assert(EaDecide((uint64_t)state, (uint64_t)r2, &fb, &isb, &bb) == -1 && fb == 0); }
            assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)r2) == 1077 && ((SiteFn)fn[0])((uint64_t)state, (uint64_t)r2) == -1 + 77);
            memcpy(r2 + 0xEA, &e200, 2);                                                   // EA row at pct 200: lever 4 still scales (later)
            assert(((SiteFn)fn[0])((uint64_t)state, (uint64_t)r2) == 400 + 77);
            InterlockedExchange(&g_ea_pct, 100);                                           // pct 100 = stock values
            memcpy(r2 + 0xEA, &em1, 2); z = 0; memcpy(r2 + 0x18, &z, 4);
            assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)r2) == 77 && ((SiteFn)fn[0])((uint64_t)state, (uint64_t)r2) == -1 + 77);
            InterlockedExchange(&g_ea_pct, 50);
            memset(state + 0xE8, 0, 8); DcPublish("test", 0, 0);
            printf("ea fallback: ok\n");
        }
        // a load that does not match v2.02 fails closed, nothing patched
        g_ea_state = 0; memcpy(img + 0x48008D, kEaLoad[0], 7); memcpy(img + 0x4800D4, kEaLoad[1], 7); img[0x4801CC] = 0xCC;
        assert(EaInstall(50) == 0 && g_ea_state == -1 && img[0x48008D] == 0x0F && strstr(g_last, "4801CC mismatch"));
        // a bit-19 test that does not match (here: 480105 still patched from the first install) fails closed too
        memcpy(img + 0x4801CC, kEaLoad[2], 7); g_ea_state = 0;
        assert(EaInstall(50) == 0 && g_ea_state == -1 && img[0x48008D] == 0x0F && strstr(g_last, "bit-19 test 480105 mismatch"));
        // Boss Rush move cancelling: armed at stock (pct 100 = the game's own values), then set live and back; an armed hook is kept
        memcpy(img + 0x480105, kEaBit[0], 8); memcpy(img + 0x4801C2, kEaBit[1], 8); g_ea_state = 0;
        assert(EaArmStock() == 1 && g_ea_state == 1 && g_ea_pct == 100 && img[0x48008D] == 0xE8 && strstr(g_last, "AGGREA: installed pct=100"));
        assert(EaSetLive(60) == 1 && g_ea_pct == 60 && EaSetLive(5) == 1 && g_ea_pct == 10 && EaSetLive(100) == 1 && g_ea_pct == 100);
        InterlockedExchange(&g_ea_pct, 80); assert(EaArmStock() == 1 && g_ea_pct == 80);  // an ini pct already installed is not reset
        InterlockedExchange(&g_ea_pct, 100);
        printf("decide frame live (Boss Rush): ok\n");
        {   // Boss Rush move-cancel lockout (ea_gate_calc.h): per boss each new attack row rolls the chance; after an early one, stock for
            // the early frame's time + the cooldown. Off (100 / 0) = AttackRecoveryPct alone; at pct 100 the gate is never reached.
            EaGate g; memset(&g, 0, sizeof g); g.chance = 100; g.cdMs = 0; g.rnd = 7;
            assert(EaGateOff(100, 0) && !EaGateOff(99, 0) && !EaGateOff(100, 1));
            assert(EaGateStep(&g, 1, 0x10, 30, 0, 0) == 1 && !g.s[0].actor);        // off: always, no table
            g.chance = 0; g.cdMs = 0;
            assert(EaGateStep(&g, 1, 0x10, 30, 0, 0) == 0 && g.s[0].attacks == 1 && g.s[0].rolledNo == 1);
            g.chance = 100; g.cdMs = 1000;
            assert(EaGateStep(&g, 1, 0x10, 30, 0, 0) == 0 && g.s[0].attacks == 1);   // a known row keeps its decision
            assert(EaGateStep(&g, 1, 0x20, 60, 100, 0) == 1 && g.s[0].cdUntil >= 100 + 1000 + 750 && g.s[0].cdUntil <= 100 + 1000 + 1250);  // early at 60 frames = 1 s, then 1 s +-25 % (test10)
            const uint64_t cd1 = g.s[0].cdUntil;
            assert(EaGateStep(&g, 1, 0x10, 30, 200, 0) == 0);                        // main / sub rows alternate: no new roll
            assert(EaGateStep(&g, 1, 0x20, 60, 200, 0) == 1);
            assert(EaGateStep(&g, 1, 0x30, 60, cd1 - 1, 0) == 0 && g.s[0].held == 1);  // inside the cooldown: stock
            assert(EaGateStep(&g, 1, 0x40, 60, cd1, 0) == 1 && g.s[0].early == 2); // over: early again
            assert(EaGateStep(&g, 2, 0x30, 60, 2100, 0) == 1 && g.s[1].actor == 2); // another boss has its own cooldown
            for (int i = 3; i < 3 + EA_GATE_MAX; ++i) EaGateStep(&g, (uint64_t)i, 0x50, 1, 0, 0);
            assert(EaGateStep(&g, 99, 0x60, 1, 99999, 0) == 0);                     // a full table = stock
            EaGateClear(&g); assert(!g.s[0].actor);
            g.chance = 40; g.cdMs = 0; int yes = 0;
            for (int i = 0; i < 4000; ++i) { yes += EaGateStep(&g, 5, (uint64_t)(0x1000 + i), 0, (uint64_t)i * 10, 0); }
            assert(yes > 2050 && yes < 2450);  // test10 ramp: 40 %, then 70 %, then 100 % -> one cancel per 1.78 attacks (~56 %)
            assert(EaGateRampPct(40, 0) == 40 && EaGateRampPct(40, 1) == 70 && EaGateRampPct(40, 2) == 100 && EaGateRampPct(40, 9) == 100 && EaGateRampPct(0, 5) == 0);
            {   // test10 rhythm: 6 h of attacks 1.2 .. 4 s apart per tier (chance / cooldown 15 / 12000, 25 / 9000, 35 / 7000), early frame 60
                // (1 s). Every gap between two cancels is >= the jittered cooldown's low end and <= its high end + 3 attacks: no clumps, no droughts.
                static const int tc[3][2] = {{15, 12000}, {25, 9000}, {35, 7000}};
                for (int k = 0; k < 3; ++k) {
                    EaGate h; memset(&h, 0, sizeof h); h.chance = tc[k][0]; h.cdMs = tc[k][1]; h.rnd = 0x1234u + (uint32_t)k;
                    uint32_t ar = 99u + (uint32_t)k; uint64_t t = 0, last = 0, gmin = ~0ull, gmax = 0; int n = 0;
                    for (int i = 0; i < 20000; ++i) {
                        t += 1200 + EaGateRand(&ar) % 2801u;
                        if (EaGateStep(&h, 7, (uint64_t)(0x100000 + i), 60, t, 0)) {
                            if (n++) { const uint64_t d = t - last; gmin = d < gmin ? d : gmin; gmax = d > gmax ? d : gmax; }
                            last = t;
                        }
                    }
                    const uint64_t lo = 1000 + (uint64_t)tc[k][1] * 75 / 100, hi = 1000 + (uint64_t)tc[k][1] * 125 / 100 + 3 * 4000;
                    printf("cancel rhythm %d %% / %d ms: %d cancels, gaps %llu .. %llu ms (bounds %llu .. %llu)\n", tc[k][0], tc[k][1], n, gmin, gmax, lo, hi);
                    assert(n > 100 && gmin >= lo && gmax <= hi);
                }
            }
            // through the hook: boss row 200, pct 50 -> 100 early / 200 stock (+ live ecx 77); the bit-19 site too
            DcPublish("test", &eb, 1); InterlockedExchange(&g_ea_pct, 50);
            static uint8_t rowB[sizeof row];
            ea = 200; memcpy(row + 0xEA, &ea, 2); f18 = EA_BIT19; memcpy(row + 0x18, &f18, 4); ap = (uint64_t)actor; memcpy(state + 0xE0, &ap, 8);
            memcpy(rowB, row, sizeof row);
            assert(((SiteFn)fn[0])((uint64_t)state, (uint64_t)row) == 177);                       // lockout off: as before
            assert(EaSetGate(0, 0) == 1 && strstr(g_last, "cancel lockout 100 % / 0 ms -> 0 % / 0 ms"));
            assert(((SiteFn)fn[0])((uint64_t)state, (uint64_t)row) == 277 && ((SiteFn)fn[1])((uint64_t)state, (uint64_t)row) == 277);  // chance 0: stock
            assert(EaSetGate(100, 15000) == 1);
            assert(((SiteFn)fn[0])((uint64_t)state, (uint64_t)row) == 177);                       // rolled early
            assert(((SiteFn)fn[1])((uint64_t)state, (uint64_t)rowB) == 277);                      // next attack inside the cooldown: stock
            assert(((SiteFn)fn[0])((uint64_t)state, (uint64_t)row) == 177);                       // the early row stays early
            ap = (uint64_t)other; memcpy(state + 0xE0, &ap, 8);
            assert(((SiteFn)fn[0])((uint64_t)state, (uint64_t)row) == 277);                       // not a boss: stock, no slot
            ap = (uint64_t)actor; memcpy(state + 0xE0, &ap, 8);
            assert(EaGateReport("test fight") == 1 && strstr(g_last, "AGGREA cancels: Yoritomo (chr 2869): 2 attacks, 1 early (50 %)") && strstr(g_last, "1 held by the 15000 ms cooldown"));
            assert(!g_ea_gate.s[0].actor);                                                       // cleared after the report
            assert(EaSetGate(100, 0) == 1 && strstr(g_last, "off: every attack may cancel"));
            assert(((SiteFn)fn[0])((uint64_t)state, (uint64_t)rowB) == 177 && !g_ea_gate.s[0].actor);  // off again: no table
            InterlockedExchange(&g_ea_pct, 100); DcPublish("test", 0, 0);
            printf("move-cancel lockout: ok\n");
        }
        {   // [BossRush] MoveCancel = 1 (default): the hook armed at AttackRecoveryPct 100 is the stock game. All five patched sites return
            // exactly what the native instructions give (movsx of row+0xEA; the bit-19 test of row+0x18), for bosses and everyone else,
            // both scopes, every sign / bit pattern; the live rcx survives; nothing is logged.
            DcPublish("test", &eb, 1);
            static const int16_t eas[] = {-32768, -101, -3, -1, 0, 1, 80, 200, 32767};
            static const uint32_t f18s[] = {0, EA_BIT19, 0xFFFFFFFFu, EA_BIT19 | 0x123u, ~EA_BIT19};
            const uint64_t who[2] = {(uint64_t)actor, (uint64_t)other};
            const int logs0 = g_nlog;
            int n = 0;
            for (int sc = 0; sc < 2; ++sc) {
                InterlockedExchange(&g_dc_scope, sc ? 1 : 0);
                for (int w = 0; w < 2; ++w)
                    for (size_t i = 0; i < sizeof eas / sizeof eas[0]; ++i)
                        for (size_t j = 0; j < sizeof f18s / sizeof f18s[0]; ++j) {
                            memcpy(row + 0xEA, &eas[i], 2); memcpy(row + 0x18, &f18s[j], 4); memcpy(state + 0xE0, &who[w], 8);
                            const int native = (int)eas[i] + 77, bit = (f18s[j] & EA_BIT19) != 0;
                            assert(((SiteFn)fn[0])((uint64_t)state, (uint64_t)row) == native);                 // 48008D
                            assert(((SiteFn)fn[1])((uint64_t)state, (uint64_t)row) == native);                 // 4800D4
                            assert(((SiteFn)fn[2])((uint64_t)state, (uint64_t)row) == (bit ? native : -1));   // 4801C2 + 4801CC
                            assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)row) == (bit ? 1000 : 0) + 77);   // 480105
                            n += 4;
                        }
            }
            assert(g_nlog == logs0);
            InterlockedExchange(&g_dc_scope, 0); DcPublish("test", 0, 0);
            ea = 200; memcpy(row + 0xEA, &ea, 2); f18 = EA_BIT19; memcpy(row + 0x18, &f18, 4); ap = (uint64_t)actor; memcpy(state + 0xE0, &ap, 8);
            printf("decide frame stock at 100 (RushMoveCancel arm): %d site checks ok\n", n);
        }
        {   // the arm at 100 on a build whose sites do not match: nothing patched, one AGGREA log line, no pattern-skip report
            g_ea_state = 0; memcpy(img + 0x48008D, kEaLoad[0], 7);                // 4800D4 is still our call: not the game's bytes
            const int ps0 = g_pskip.count[0] + g_pskip.count[1] + g_pskip.dropped[0] + g_pskip.dropped[1];
            assert(EaArmStock() == 0 && g_ea_state == -1 && img[0x48008D] == 0x0F && strstr(g_last, "4800D4 mismatch"));
            assert(g_pskip.count[0] + g_pskip.count[1] + g_pskip.dropped[0] + g_pskip.dropped[1] == ps0);
            printf("decide frame arm skipped on a mismatching build: ok\n");
        }
        {   // dry site check + one owner per site: a site another module claimed = nothing patched, state -1
            memcpy(img + 0x48008D, kEaLoad[0], 7); memcpy(img + 0x4800D4, kEaLoad[1], 7); memcpy(img + 0x4801CC, kEaLoad[2], 7);
            memcpy(img + 0x480105, kEaBit[0], 8); memcpy(img + 0x4801C2, kEaBit[1], 8);
            assert(EaSitesMatch() == 1);
            g_ea_state = 0; g_claim_refuse = g_claims + 3;                    // the 4th site (480105) belongs to someone else
            assert(EaInstall(50) == 0 && g_ea_state == -1 && strstr(g_last, "decide bit-19 480105 is claimed by another module"));
            assert(!memcmp(img + 0x48008D, kEaLoad[0], 7) && !memcmp(img + 0x4801CC, kEaLoad[2], 7) && !memcmp(img + 0x480105, kEaBit[0], 8));
            g_claim_refuse = -1;
            assert(EaSetLive(70) == 0);                                        // not in: no live pct
            img[0x4801C2] = 0xCC; assert(EaSitesMatch() == 0); memcpy(img + 0x4801C2, kEaBit[1], 8);
            printf("site check + hook_claim refusal: ok\n");
        }
        {   // two threads ask at once (Enemy AI at 50 %, Boss Rush's stock arm inside it): one install, the 50 % kept, both told "in"
            g_ea_state = 0; g_claims = 0; g_claim_hook = StartSecond;
            assert(EaInstall(50) == 1);
            assert(WaitForSingleObject(g_second, 5000) == WAIT_OBJECT_0); CloseHandle(g_second);
            assert(g_claims == 5 && g_ea_state == 1 && g_ea_pct == 50 && g_second_arm == 1 && g_second_usable == 1);
            assert(EaSetLive(70) == 1 && g_ea_pct == 70);                      // still live: Boss Rush can set and give back the frame
            printf("two installers at once: ok\n");
        }
        printf("decide frame hook: ok\n");
    }

    printf("decide_test: PASS\n");
    return 0;
}
