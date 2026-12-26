"""Training > Choose an arena beside an Arena Trip tool that is missing, too old to be asked about gear, or current.

An arena whose scripts take the player's items (world 0xDF, or a row with no known world) must be refused on the page when the tool
is too old to have gear_refusal: that tool cannot say whether its script guards work. A current tool answers inside fight_now, so the
page leaves the row open. Runs the production ArenaWhy (training/menu/tr_pages.h), ArenasWhy (training_pages.cpp) and common/gear_gate.h against made-up tools.
"""
from pathlib import Path
import subprocess, sys, tempfile

mod = Path(__file__).resolve().parents[2]
src = (mod / 'training/menu/tr_pages.h').read_text(encoding='utf-8')
why = src[src.index('const char* ArenaWhy(int row) {'):]
why = why[:why.index('\n}\n') + 3]
arenas = next(l for l in (mod / 'training/menu/training_pages.cpp').read_text(encoding='utf-8').splitlines() if l.startswith('const char* ArenasWhy() {'))

preamble = r'''
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include "%s/common/gear_gate.h"
#include "%s/common/trips_state.h"
struct Row { uint32_t missionId; int world; bool scroll; };
namespace trp { static bool ScrollArenaRow(const Row& r) { return r.scroll; } }
static std::vector<Row> g_rows;
static const N3TripsApi* g_tool;
static const N3TripsApi* Trips() { return g_tool; }
''' % (mod.as_posix(), mod.as_posix())
main = r'''
static int bad;
#define CHECK(x) do { if (!(x)) { ++bad; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
static int asked;
static const char* Refuses(uint32_t, int) { ++asked; return "guards do not work"; }
int main() {
    g_rows = {{0x2EE9, 0xB1}, {0x1111, 0xDF}, {0x2222, 0}, {0x3333, -1}};
    CHECK(ArenaWhy(-1) && ArenaWhy(4));
    CHECK(ArenaWhy(0) && strstr(ArenaWhy(0), "needs the Trips tool"));  // no tool
    N3TripsApi t{};
    t.hdr.version = N3_TRIPS_VERSION;
    t.caps = N3TRIPS_CAP_NATIVE;
    t.hdr.size = (uint32_t)offsetof(N3TripsApi, gear_refusal);  // too old: the entry is past the end of its table
    t.gear_refusal = &Refuses;                                 // whatever lies there must not be called
    g_tool = &t;
    CHECK(!ArenaWhy(0));
    for (int i = 1; i < 4; ++i) CHECK(ArenaWhy(i) && strstr(ArenaWhy(i), "missing or too old"));
    CHECK(!asked);
    g_rows.push_back({0, 0, true});  // a Picture Scroll arena: only a tool that can start one
    CHECK(ArenaWhy(4) && strstr(ArenaWhy(4), "newer Trips tool"));
    t.hdr.size = sizeof t;  // current: fight_now itself refuses or swaps in place
    for (int i = 0; i < 5; ++i) CHECK(!ArenaWhy(i));
    t.caps = 0;  // it still searches the game's code
    CHECK(ArenaWhy(0) && strstr(ArenaWhy(0), "still loading"));
    t.caps = N3TRIPS_CAP_SWAP | N3TRIPS_CAP_TABLE;  // it is done, and this game version has no arenas for it
    CHECK(ArenaWhy(0) && strstr(ArenaWhy(0), "not on this game version"));
    puts(bad ? "FAILED arena-old-tool" : "PASS arena-old-tool: old tool refuses gear-taking and unknown arenas only; current tool decides itself; no tool is said plainly");
    return bad != 0;
}
'''
with tempfile.TemporaryDirectory() as d:
    p = Path(d)
    (p / 'a.cpp').write_text(preamble + arenas + '\n' + why + main)
    subprocess.run([sys.executable, '-m', 'ziglang', 'c++', '-std=c++17', '-O0', str(p / 'a.cpp'), '-o', str(p / 'a.exe')], check=True)
    subprocess.run([str(p / 'a.exe')], check=True)
