// dlc_own_test.c - which DLC a character or scroll arena belongs to and when it is shut (common/dlc_own.h), and that nothing is shut when the DLCs cannot be read.
//   py -m ziglang cc -target x86_64-windows-gnu -mcx16 -fms-extensions -Xclang -fasync-exceptions -Wall dlc_own_test.c -o dlc_own_test.exe
#include <stdio.h>
#include "../chr_present.h"
static int checks, fails;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
int main(void) {
    const int n = (int)(sizeof kN3DlcChr / sizeof kN3DlcChr[0]);
    for (int i = 0; i < n; ++i) { CHECK(!i || kN3DlcChr[i - 1].chr < kN3DlcChr[i].chr); CHECK(kN3DlcChr[i].mask >= 1 && kN3DlcChr[i].mask <= 3 && N3ChrDlcMask(kN3DlcChr[i].chr) == kN3DlcChr[i].mask); }
    CHECK(N3ChrDlcMask(60383) == 1 && N3ChrDlcMask(972886) == 1 && N3ChrDlcMask(644996) == 2 && N3ChrDlcMask(919063) == 2);  // Araki, Denrinbo, Tachibana, Dual Sword Samurai
    CHECK(N3ChrDlcMask(766841) == 2 && N3ChrDlcMask(569286) == 2 && N3ChrDlcMask(219299) == 3);                              // Black Knight, Fuku Kappa, Mori Soiken
    { const uint32_t base[] = {307259, 42450, 83953, 803396, 966334, 566824, 334318, 198738, 524713, 966721, 225553, 714984, 97403, 0, 1, 0xFFFFFFFFu};  // story bosses, the never placed ones of base maps, Shishido, three yokai of base scrolls and missions
      for (int i = 0; i < (int)(sizeof base / 4); ++i) CHECK(!N3ChrDlcMask(base[i])); }
    // shut only when every DLC that has him is confirmed not owned
    for (int a = -1; a <= 1; ++a) for (int b = -1; b <= 1; ++b) {
        const uint32_t s = N3DlcShutOf(a, b);
        CHECK(!N3DlcMaskShut(0, s) && N3DlcMaskShut(1, s) == (a == 0) && N3DlcMaskShut(2, s) == (b == 0) && N3DlcMaskShut(3, s) == (a == 0 && b == 0));
        for (int r = -1; r < 40; ++r) CHECK((N3ScrollDlcWhy(r, a, b) != 0) == (a == 0 && r >= 17 && r <= 19));
    }
    // this process is not the game: ownership cannot be read, so nothing is shut
    CHECK(N3OwnsDlcBit(8) == -1 && !N3DlcShutBits() && !N3ChrDlcBlock(60383) && !N3ScrollDlcBlock(17));
    { const int no[] = {1}, open[] = {0}; CHECK(!N3BlockChr(0, 60383, no, 1) && N3BlockChr(0, 307259, no, 1) == N3_BLOCK_NOT_OWNED && !N3BlockChr(0, 307259, open, 1)); }
    printf("dlc_own: %d characters, %d checks, %d failed\n", n, checks, fails);
    return fails != 0;
}
