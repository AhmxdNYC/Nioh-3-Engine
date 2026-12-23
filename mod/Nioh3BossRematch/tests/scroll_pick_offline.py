"""A Picture Scroll row starts the scroll it names. Compiles the real seed search against the game's draw, written out here from its code.

The game turns a key into a scroll: tier = f(table, seed), byte = draw(kind, table, seed, tier). To 2.02 the draw had three arguments
(unused, seed, tier). Called that way on 3.00.x the seed went in as the table and the tier as the seed: the row "Hamamatsu" (byte D4) got seed
1669, and the game opened byte 40, Himiko (game test of bd655c7fc, 2026-12-22). Both numbers come out of the draw below.
Where a dump of the game is here, the real first bytes of the draw and the arguments the game's own request passes are checked too.
    py -I mod/Nioh3BossRematch/tests/scroll_pick_offline.py [folder with another rm_scroll.cpp]"""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path[:0] = [str(HERE), str(ROOT / 'mod/Nioh3EngineFix/tests')]
import rematch_src  # noqa: E402
import _gamedump  # noqa: E402

if len(sys.argv) > 1:
    rematch_src.FILES['rm_scroll.cpp'] = rematch_src.CPP['rm_scroll.cpp'] = (Path(sys.argv[1]) / 'rm_scroll.cpp').read_text(encoding='utf-8')
SRC = rematch_src.CPP['rm_scroll.cpp']
NEW = 'ScrollDrawArgs' in SRC  # False only for an old rm_scroll.cpp given by hand

# the draw's first bytes: 3.00.01 / 3.00.02, and 2.02
HEAD4 = '48 89 5C 24 08 48 89 74 24 10 48 89 7C 24 20 55 41 56 41 57 48 8B EC 48 83 EC 60 40 8A F2 B8 FF 3F 00 00 41 8B D0 44 8A'
HEAD3 = '48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20 41 56 48 83 EC 40 8B C2 41 0F B6 F8 C1 EA 0E 48 8D 4C 24 20'

code = r'''
#include <windows.h>
#include <atomic>
#include <vector>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdarg>
// The 20 records of the game's scroll table in order: byte, flags. Flag 2 = only for a tier of the third kind.
struct Rec { uint8_t byte, flags; };
const Rec kRec[20] = {{0xD4,0},{0x8E,0},{0xA3,0},{0xD1,2},{0x0B,0},{0x79,0},{0x2D,2},{0x37,1},{0x57,0},{0x2C,0},
                      {0xD8,2},{0x74,0},{0xEE,0},{0x63,2},{0x08,2},{0xB9,2},{0x40,0},{0x45,0},{0x64,0},{0xFB,0}};
uint8_t Pick(uint32_t seed, uint8_t tier) {  // 3.00.02 +2370194: the seed's two halves change places, one step of the game's random numbers
    uint8_t c[20]; int n = 0;
    for (const Rec& r : kRec) if (tier != 0x4C || !(r.flags & 2)) c[n++] = r.byte;
    uint32_t s = ((seed >> 14) & 0x3FFF) | ((seed & 0x3FFF) << 14);
    s = s * 0x10DCD + 1;
    int i = (int)((float)(s >> 16) * (1.0f / 65536.0f) * (float)n);
    return c[i < n ? i : n - 1];
}
int badKey = 0;
uint8_t Tier(uint64_t, uint32_t seed) { return seed % 5 ? 0x4C : 0x01; }  // 4C is the tier the log shows for seed 1669; the mix is made up
__declspec(noinline) uint8_t Draw4(uint8_t kind, uint8_t table, uint32_t seed, uint8_t tier) { if (kind != 1 || table) ++badKey; return Pick(seed, tier); }
__declspec(noinline) uint8_t Draw3(uint64_t, uint32_t seed, uint8_t tier) { return Pick(seed, tier); }
const uint8_t kHead4[40] = {@HEAD4@}, kHead3[40] = {@HEAD3@}, kHeadOther[40] = {};
int form = 4;
uint32_t Grva(uint32_t rva) { return rva; }
uint64_t GameAt(uint32_t rva) { return rva == 0x102BB60 ? (uint64_t)&Tier : form == 3 ? (uint64_t)&Draw3 : (uint64_t)&Draw4; }
namespace at { uint64_t EmakiRequest() { return 1; } }
bool Copy(void* d, uint64_t a, size_t n) {
    if (a == (uint64_t)&Draw3 || a == (uint64_t)&Draw4) memcpy(d, form == 4 ? kHead4 : form == 3 ? kHead3 : kHeadOther, n);
    else memcpy(d, (void*)a, n);
    return true;
}
void PSkip_Off(const char*, const char*, const char*) {}
char logged[512], toast[512];
void Log(const char* f, ...) { if (!strstr(f, "WARNING")) return; va_list v; va_start(v, f); vsnprintf(logged, sizeof logged, f, v); va_end(v); }
void Result(const char*, ...) {}
constexpr uint32_t cRed = 1;
void ToastF(uint32_t, ULONGLONG, const char* f, ...) { va_list v; va_start(v, f); vsnprintf(toast, sizeof toast, f, v); va_end(v); }
@SCAN@
int bad = 0;
void Check(bool ok, const char* what) { if (!ok) { ++bad; printf("FAIL: %s\n", what); } }
void Search() { @CALL@ }
@TELLTEST@
int main() {
    Check(Pick(1669, 0x4C) == 0x40, "the draw written here gives the byte of the game's log (40) for seed 1669");
    Check(Pick(0x4C, 0) == 0xD4, "and with the tier in the seed's place the byte Boss Rematch logged (D4)");
    for (form = 4; form >= 3; --form) {
        g_scSeedScanned = false;
        Search();
        int right = 0;
        for (int i = 0; i < 20; ++i) {
            const int32_t seed = g_scSeedOf[kRec[i].byte];
            const int got = seed < 0 ? -1 : Pick((uint32_t)seed, Tier(0, (uint32_t)seed));
            right += got == kRec[i].byte;
            if (seed < 0) printf("  E%02d (byte %02X): no seed\n", i, kRec[i].byte);
            else if (got != kRec[i].byte) printf("  E%02d (byte %02X): seed %d opens %02X\n", i, kRec[i].byte, seed, got);
        }
        printf("draw with %d arguments: %d of 20 scrolls start as picked\n", form, right);
        Check(right == 20, "every scroll row starts its own scroll");
    }
    Check(badKey == 0, "the draw got the key's kind and table");
@MORE@
    puts(bad ? "FAILED" : "PASS");
    return bad != 0;
}
'''

TELL = r'''
namespace rcore { enum { kR, kE }; }
struct Row { const char* id; const char* name; int route; int emakiIndex; };
std::vector<Row> rows = {{"R1", "Boss", rcore::kR, 16}, {"E00", "Hamamatsu", rcore::kE, 0}, {"E16", "Himiko", rcore::kE, 16}};
const std::vector<Row>& Rows() { return rows; }
std::atomic<int> g_scB0f{0};
int g_eRow = 1; uint8_t g_eByteSeen = 0;
struct EmakiTab { uint8_t emptyKey = 0; uint64_t vb = 0; int n = 0; };
uint8_t entries[24][8];
bool ReadEmakiTab(EmakiTab& t) { t.vb = (uint64_t)entries; t.n = 24; return true; }
'''
MORE = r'''
    form = 0; g_scSeedScanned = false; Search();
    int any = 0; for (int32_t s : g_scSeedOf) any += s >= 0;
    Check(any == 0, "a draw with unknown arguments is never called: no seed, the start is refused");
    for (uint32_t i = 0; i < 20; ++i) { entries[i][0] = kRec[i].byte; memcpy(entries[i] + 4, &i, 4); }
    g_eByteSeen = 0xD4; ScrollTellIfOther(); Check(!toast[0] && !logged[0], "the right scroll: no message");
    g_eByteSeen = 0; ScrollTellIfOther(); Check(!toast[0], "an unreadable byte: no message");
    g_eByteSeen = 0x40; ScrollTellIfOther();
    Check(strstr(toast, "Himiko") && strstr(toast, "Hamamatsu") && strstr(logged, "wrong scroll"), "another scroll: the player is told which one and which was picked");
'''


def hexes(s):
    return ','.join('0x' + x for x in s.split())


def dumps_ok():
    """the real code: the draw's first bytes, and that the game's own request ends in it with key byte 7, key byte 6 and the seed"""
    want = {'3.00.02': HEAD4, '3.00.01': HEAD4, '2.02': HEAD3}
    for img in _gamedump.dumps() or []:
        head = want[img.version]
        draw = img.one(head, 'the draw')
        if head == HEAD4:  # mov r8d,[rdx]; ..; mov dl,[rdx+6]; ..; mov cl,[rsi+7]; call: tier, then a jump to the draw
            at = img.one('44 8B 02 48 8B D9 8A 52 06 4D 8B F9 45 32 F6 8A 4E 07 E8 ?? ?? ?? ??', 'the request')
            wrap = at + 23 + img.i32(at + 19)
            end = wrap + bytes(img[wrap:wrap + 0x50]).index(b'\x5F\xE9') + 1
            assert end + 5 + img.i32(end + 1) == draw, (img.version, 'the request does not end in this draw')
        print('dump', img.version, 'ok')


def main():
    dumps_ok()
    assert not NEW or 'ScrollTellIfOther();' in rematch_src.pick('TrackEmaki'), 'nobody checks the scroll after the load'
    text = code.replace('@HEAD4@', hexes(HEAD4)).replace('@HEAD3@', hexes(HEAD3))
    names = 'ScrollDrawArgs ScrollDrawByte g_scSeedOf g_scSeedScanned g_scSeedFor ScrollSeedScan' if NEW else 'ScrollDrawByte g_scSeedOf g_scSeedScanned ScrollSeedScan'
    text = text.replace('@SCAN@', rematch_src.pick(names))
    text = text.replace('@CALL@', 'ScrollSeedScan(1, 0);' if NEW else 'ScrollSeedScan();')
    text = text.replace('@TELLTEST@', TELL + rematch_src.pick('ScrollTellIfOther') if NEW else '').replace('@MORE@', MORE if NEW else '')
    with tempfile.TemporaryDirectory() as d:
        (Path(d) / 't.cpp').write_text(text, encoding='utf-8')
        setup = os.environ.get('MSVC_SETUP', str(ROOT / 'tools/msvc/setup_x64.bat'))
        r = subprocess.run(f'cmd /s /c "call "{setup}" >nul && cl /nologo /std:c++17 /EHsc /O2 /W3 t.cpp"', cwd=d, capture_output=True, text=True)
        assert r.returncode == 0, r.stdout + r.stderr
        r = subprocess.run([str(Path(d) / 't.exe')], capture_output=True, text=True)
        print(r.stdout.strip())
        return r.returncode


if __name__ == '__main__':
    sys.exit(main())
