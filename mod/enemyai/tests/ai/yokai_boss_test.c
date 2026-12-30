// yokai_boss_test.c - every yokai boss counts as one in his own fight (reactions.h RxExclWho), whether his move file is in our tables or not. 2026-12-30: ten DLC bosses did not.
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#undef NDEBUG
#include <assert.h>
#define RX_PURE_ONLY
#include "../../ai/reactions.h"
#include "../../ai/chara_file_gen.h"
#include "../../ai/boss_swap.h"
#include "../../ai/field_boss_gen.h"
#include "yokai_boss_chk_gen.h"
enum { NALL = sizeof kYbAll / sizeof kYbAll[0] };
static int Kind(uint32_t k) { for (int i = 0; i < NALL; ++i) if (kYbAll[i].key == k) return kYbAll[i].kind; return -1; }
static int File(uint32_t k) { const int f = CfFileOf(k); return f; }
static int Boss(uint32_t k) { return RxExclWho(k, File(k)) == RX_EX_BOSS; }
static int bad;
static void Must(uint32_t k, const char* n) { if (!k) return; const int kd = Kind(k); assert(kd >= 0); if (kd && !Boss(k)) { printf("a yokai boss of ours is not known as one: %u %s\n", k, n); ++bad; } }
int main(void) {
    RxExclInit();
    for (int i = 0; i < YB_N; ++i) assert(!i || kYbChr[i - 1] < kYbChr[i]);
    int great = 0; for (int i = 0; i < NALL; ++i) { const int g = kYbAll[i].great && kYbAll[i].kind == 1; great += g; assert(YbIs(kYbAll[i].key) == g); if (g) assert(Boss(kYbAll[i].key)); }   // the table is the game's
    assert(great == YB_N && great > 60);
    // whoever stands somewhere because of us, picks and stand-ins (his adds are ordinary enemies)
    for (int i = 0; i < BS_N; ++i) { Must(kBs[i].now, kBs[i].snow); Must(kBs[i].alt, kBs[i].salt); }
    for (int i = 0; i < FB_N; ++i) for (int k = 0; k < 3; ++k) Must(kFb[i].who[k].chr, kFb[i].who[k].name);
    for (int i = 0; i < (int)(sizeof kMb / sizeof kMb[0]); ++i) for (int k = 0; k < 3; ++k) Must(kMb[i].who[k].chr, kMb[i].who[k].name);
    assert(!bad);
    // the ones the list of files could not name, also when the vote took another file for theirs (a hands-off or a never-touch one too)
    static const uint32_t dlc[] = {114325, 311642, 747770, 138854, 1668, 953107, 358668, 351265, 910465, 219384, 767905, 40635, 478923, 482133};
    for (int i = 0; i < 14; ++i) { assert(File(dlc[i]) == -2 && Boss(dlc[i])); for (int f = -1; f < RX_NFILES; ++f) assert(RxExclWho(dlc[i], f) == RX_EX_BOSS); }
    // ordinary enemies stay ordinary: Enki, Gaki Chief, Yoki, Karasu Tengu, Yasha, Yamainu, Flying Bolt, Spider, Oni-bi, One-eyed Oni, Magatsu Warrior; and humans with a boss bar
    static const uint32_t reg[] = {109203, 936271, 681377, 141706, 97377, 999088, 970966, 605941, 373762, 410613, 663148, 772215, 939474, 482715, 445093, 311748, 344466, 966721, 412493, 983905, 889237};
    for (int i = 0; i < (int)(sizeof reg / sizeof reg[0]); ++i) assert(!YbIs(reg[i]) && !Boss(reg[i]));
    // a yokai boss without a boss bar is an ordinary enemy
    assert(RxSkipFor(RxExclWho(114325, -1), 1, 1) && !RxSkipFor(RxExclWho(114325, -1), 0, 1));
    printf("yokai_boss_test: ALL OK (%d yokai bosses)\n", YB_N); return 0;
}
