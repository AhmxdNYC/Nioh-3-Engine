// cancel_punish_test.c - ai/cancel_punish.h: which action changes are a seal and crouch cancel, and what one of them does to the repetition level. Run from mod/enemyai.
#include <stdio.h>
#define RX_PURE_ONLY 1
#include "../../ai/repeat_esc.h"
#include "../../ai/cancel_punish.h"
static int fails, checks;
#define CK(x) do { ++checks; if (!(x)) { ++fails; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); } } while (0)
static SmTmtmCfg c; static SmTmtm m;
static int Go(uint32_t atk, int isAtk, uint32_t thr, double ms, uint32_t next) { static double t = 1000; int n = 0; SmTmtmStep(&m, &c, t, 1, 0); t += 500; n += SmTmtmStep(&m, &c, t, CaAct(atk), isAtk); t += 300; if (thr) { n += SmTmtmStep(&m, &c, t, CaAct(thr), 0); t += ms; } n += SmTmtmStep(&m, &c, t, CaAct(next), 0); t += 300; n += SmTmtmStep(&m, &c, t, 1, 0); t += 100; return n; }
int main(void) {
    CaCfg(&c); SmTmtmReset(&m); static const uint32_t cr[] = {0x6D4, 0x6D5, 0x6D6, 0x6D7, 0x82A, 0x82B, 0x830, 0x831, 0x832, 0x833};
    for (int i = 0; i < 10; ++i) { CK(Go(0x6310, 1, 0x28B4, 17, cr[i]) == 1); CK(Go(0x6310, 1, 0x28FD, 33, cr[i]) == 1); CK(Go(0x7D4, 0, 0x28B4, 17, cr[i]) == 0); CK(Go(0x6310, 1, 0, 0, cr[i]) == 0); CK(Go(0x6310, 1, 0x28B4, 200, cr[i]) == 0); }   // not out of standing, not a plain crouch, not a seal that was really thrown
    CK(Go(0x6310, 1, 0x28B4, 83, 0x28FB) == 0 && Go(0x6310, 1, 0x28B4, 17, 0x28FB) == 0 && Go(0x6310, 1, 0x28B4, 17, 0x3FC) == 0);
    ReCfg r = {7000, 10000, 3, 5, 20, 3, 4000}; ReState s; ReClear(&s); CK(ReAdd(&s, &r, 1000) == 1 && ReAggPlus(&s, &r, 1000) == 20); CK(ReAdd(&s, &r, 2000) == 2 && ReAdd(&s, &r, 3000) == 3 && ReAdd(&s, &r, 4000) == 3 && ReAggPlus(&s, &r, 4000) == 60); CK(ReLevel(&s, &r, 8100) == 2 && ReLevel(&s, &r, 16100) == 0); CK(ReAdd(&s, &r, 60000) == 1); r.maxLevel = 0; CK(ReAdd(&s, &r, 61000) == 0);
    CK(CaMayPoke(5000, 0, 700, 0) && !CaMayPoke(5000, 4500, 700, 0) && CaMayPoke(5200, 4500, 700, 0) && !CaMayPoke(50000, 0, 700, 45000) && CaMayPoke(50000, 0, 700, 39000));
    printf("%d checks, %d failed\n", checks, fails); return fails != 0; }
