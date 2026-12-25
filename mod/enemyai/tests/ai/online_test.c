// online_test.c - online.h: when is somebody else in the session? gcc -O1 -I. tests/ai/online_test.c
#include <stdio.h>
#define RX_PURE_ONLY 1
#include "../../ai/online.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static int On(int conn, int mode, int guest, int players) { const OnRaw r = {conn, mode, guest, players}; return OnIs(&r); }
int main(void) {
    CK(!On(0, 0, 0, 0) && !On(0, 0, 0, 1) && !On(0, 5, 0, 0));          // alone, whatever else the play mode may say
    CK(On(0, 1, 0, 0) && On(0, 2, 0, 0) && On(-1, 1, -1, -1));          // visitors, expedition
    CK(On(1, 0, 0, 2) && On(1, 0, 1, 3) && On(1, 0, 0, -1));            // connected to others, or nobody can say how many
    CK(!On(1, 0, 0, 1) && !On(1, 0, 0, 0));                             // connected, but nobody is here
    CK(On(-1, -1, -1, -1) && !On(-1, 0, -1, -1) && !On(0, -1, 0, 0));   // nothing is known: as if online; one of the two says no: alone
    printf(fails ? "online_test: %d FAILED\n" : "online_test: OK\n", fails); return fails != 0;
}
