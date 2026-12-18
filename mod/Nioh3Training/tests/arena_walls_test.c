// TASK #156432: arena walls from the mission scripts (arena_scan.h AsScriptArenaWalls) vs the offline twin tools/arena_walls.py.
//   py -m ziglang cc -O0 -UNDEBUG -o arena_walls_test.exe mod/Nioh3Training/tests/arena_walls_test.c -lm
//   arena_walls_test.exe "<game dir>" > c.txt ; py -I tools/arena_walls.py | cut -d' ' -f1,2 > py.txt ; diff (sorted)
// Prints '0xMID 0xHASH' for every arena wall and checks the Yamagata (0x1CBC) wall 0x272771F9 (Main PC run 10 #155338).
#include <windows.h>
#include <assert.h>
#include "../../training/arena/arena_scan.h"
static void Nop(const AsRow* r, void* ctx) { (void)r; (void)ctx; }
static int Cmp(const void* a, const void* b) {
    const AsWall *x = (const AsWall*)a, *y = (const AsWall*)b;
    return x->mid != y->mid ? (x->mid < y->mid ? -1 : 1) : x->hash != y->hash ? (x->hash < y->hash ? -1 : 1) : 0;
}
int main(int argc, char** argv) {
    // the game's own hash 60C348 on the Yamagata wall name (UTF-8, signed chars)
    static const char yam[] = "FE4Model\xEF\xBC\xBBset\xEF\xBC\x8D" "col\xEF\xBC\x8DInvWall\xEF\xBC\x8D" "1m\xEF\xBC\xBD\xEF\xBC\xBBS01_SEN_04_HITOKOTO\xEF\xBC\xBD\xEF\xBC\xBB" "0060\xEF\xBC\xBD";
    assert(AsH31((const uint8_t*)yam, sizeof yam - 1) == 0x272771F9u);
    if (argc < 2) { fprintf(stderr, "hash check PASS; give the game dir for the scan\n"); return 0; }
    const int rows = AsScan(argv[1], Nop, 0);
    assert(rows > 0);
    qsort(as_walls, (size_t)as_nwalls, sizeof(AsWall), Cmp);
    for (int i = 0; i < as_nwalls; ++i) printf("0x%04X 0x%08X\n", as_walls[i].mid, as_walls[i].hash);
    assert(AsArenaWall(0x1CBC, 0x272771F9u) == 1);
    assert(AsArenaWall(0x1CBC, 0x12345678u) == 0);
    assert(AsArenaWall(0xFFFF, 0x272771F9u) == -1);
    fprintf(stderr, "arena walls: %d (missions scanned, %d rows) PASS\n", as_nwalls, rows);
    return 0;
}
