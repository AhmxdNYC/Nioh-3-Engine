// enemy_anchor_test.c - a boss or training partner of Training never takes the placement a regular enemy of the summon service stands on (training/enemies/enemy_anchor.h).
// A small stand-in for the service (enemy_is: its enemies from the request until the body is gone) and a made-up game that, like the real one, gives the old character back when a placement is used twice.
#include <stdio.h>
#include <string.h>
#include "../../training/enemies/enemy_anchor.h"
static int g_n, g_bad;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static uint32_t g_en[8]; static int g_nen;
static int Is(uint32_t h) { for (int i = 0; h && i < g_nen; ++i) if (g_en[i] == h) return 1; return 0; }
static const uint32_t kPlaces[] = {55386, 58716, 134268510, 60223};  // registered enemies of the map, in the game's order
static uint32_t Pick(const N3SummonApi* s) { for (int i = 0; i < 4; ++i) if (!EnAnchorTaken(s, kPlaces[i])) return kPlaces[i]; return 1; }
static uint32_t g_h[8]; static int g_nh, g_made;
static uint32_t Create(uint32_t place) { for (int i = 0; i < g_nh; ++i) if ((g_h[i] & 0x0FFFFFFF) == place) return g_h[i]; ++g_made; return g_h[g_nh++] = (place == 55386 ? 2u : place == 134268510 ? 3u : 1u) << 28 | place; }
static void Enemy(uint32_t place) { g_en[g_nen++] = Create(place); }
int main(void) {
    N3SummonApi s; memset(&s, 0, sizeof s); s.hdr.size = sizeof s; s.hdr.version = N3_SUMMON_VERSION; s.enemy_is = Is;
    CHECK(Pick(&s) == 55386);                                   // nobody there: the choice is the one of before
    Enemy(55386);                                               // asked for, not in the world yet
    { const int m = g_made; CHECK(Create(55386) == g_en[0] && g_made == m); }  // the clash: the enemy comes back, no boss is made
    CHECK(Pick(&s) == 58716); { const int m = g_made; const uint32_t h = Create(Pick(&s)); CHECK(g_made == m + 1 && !Is(h)); }
    Enemy(58716); Enemy(134268510); CHECK(Pick(&s) == 60223); Enemy(60223); CHECK(Pick(&s) == 1);  // none free: the player, as before
    g_en[0] = 0; CHECK(!EnAnchorTaken(&s, 55386) && Pick(&s) == 55386);  // his body is gone: free again
    CHECK(!EnAnchorTaken(&s, 0) && !EnAnchorTaken(&s, 1) && !EnAnchorTaken(&s, 0x10000000u) && !EnAnchorTaken(0, 58716));
    s.hdr.size = (uint32_t)offsetof(N3SummonApi, enemy_is); CHECK(!EnAnchorTaken(&s, 58716));  // an older tool
    printf("enemy_anchor_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
