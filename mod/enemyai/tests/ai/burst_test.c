// burst_test.c - one burst attack at a time (ai/burst.h) and its table. Run from mod/enemyai.
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#define RX_PURE_ONLY 1
#include "../../ai/reactions_data_gen.h"
#include "../../ai/burst.h"
static int fails, checks;
#define CK(x) do { ++checks; if (!(x)) { ++fails; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); } } while (0)
static int F(uint32_t k) { for (int i = 0; i < RX_NFILES; ++i) if (kRxFileKey[i] == k) return i; return -1; }
static BuState g; static volatile LONG inside, most, n; static volatile LONG64 now;
static DWORD WINAPI Many(LPVOID p) { const uint64_t me = (uint64_t)(uintptr_t)p; for (int i = 0; i < 20000; ++i) if (BuMay(&g, me, 1000, 0)) InterlockedIncrement(&n); return 0; }
int main(void) {
    for (int i = 1; i < BU_N; ++i) CK(kBuAct[i] > kBuAct[i - 1]); CK((kBuAct[BU_N - 1] >> 16) < RX_NFILES);
    for (int i = 0; i < BU_N; ++i) CK(BuIs((int)(kBuAct[i] >> 16), kBuAct[i] & 0xFFFF));
    // the ones known from the game: the gaki's charge, the spins of the One-eyed Oni, the flurry of the Yamanba, the art of the swordsmen; not an ordinary attack, not "no act"
    CK(BuIs(F(0x4F99765F), 0x4E3F) && BuIs(F(0xE561B91A), 0x4E55) && BuIs(F(0xBB5D1E52), 0x4E43) && BuIs(F(0x6540BCE2), 0x4F21)); CK(!BuIs(F(0x4F99765F), 0x4E43) && !BuIs(F(0x4F99765F), 0) && !BuIs(-1, 0x4E3F) && !BuIs(F(0x4F99765F), 0xFFFFFFFFu));
    BuState s = {0, 0, 0}; CK(BuMay(&s, 1, 1000, 0) && !BuMay(&s, 2, 1000, 0) && BuMay(&s, 1, 1100, 0));   // his follow-ups are his
    BuSee(&s, 1, 1200, 2500); BuSee(&s, 1, 2000, 2500); CK(!BuMay(&s, 2, 2300, 0)); BuSee(&s, 0, 2100, 2500); CK(!BuMay(&s, 2, 2300, 0));   // a frame without him is no end
    BuSee(&s, 0, 2401, 2500); CK(!s.who && !BuMay(&s, 2, 4400, 0) && !BuMay(&s, 1, 4400, 0) && BuMay(&s, 2, 4500, 0));   // 2.5 s after the last frame of it
    BuState b = {0, 0, 0}; CK(BuMay(&b, 1, 1000, 0) && BuMay(&b, 9, 1000, 1) && (uint64_t)b.who == 1);   // a boss always, and he does not take it from the one who has it
    BuState c = {0, 0, 0}; CK(BuMay(&c, 9, 1000, 1) && !BuMay(&c, 1, 1000, 0));   // a boss in one counts for the others
    BuState d = {0, 0, 0}; CK(BuMay(&d, 1, 1000, 0) && BuMay(&d, 2, 1401, 0));   // begun but never seen (the game refused it): free again after 0.4 s
    HANDLE t[8]; for (int i = 0; i < 8; ++i) t[i] = CreateThread(0, 0, Many, (LPVOID)(uintptr_t)(i + 1), 0, 0); WaitForMultipleObjects(8, t, TRUE, INFINITE); CK(n == 20000);   // eight at once: one of them got it, every time he asked
    printf("%d checks, %d failed\n", checks, fails); return fails != 0;
}
