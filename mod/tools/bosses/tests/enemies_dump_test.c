// enemies_dump_test.c - the summon service's enemies against the unpacked code of a real game version (a dump put into memory where the game had
// it): the request without an owner is found and the game's own empty request, made by its own code, is the known one; the scroll's script calls and
// the wave manager are found and the "won" call is hooked. Not a game test.   enemies_dump_test.exe <Nioh3.dump.exe>   (no such file: skipped)
#define DllMain UnusedDllMain
#include "../bosses.c"
#include "../../../common/tests/dump_file.h"
static int bad;
#define CHECK(c) do { if (!(c)) { ++bad; printf("FAIL %s\n", #c); } } while (0)
int main(int argc, char** argv) {
    FILE* f = DumpOpen(argc > 1 ? argv[1] : 0); static uint8_t h[4096];
    if (!f) return 0;
    _fseeki64(f, 0, SEEK_END); const long long n = _ftelli64(f); rewind(f);
    CHECK(fread(h, 1, sizeof h, f) == sizeof h); rewind(f);
    const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)(h + ((const IMAGE_DOS_HEADER*)h)->e_lfanew);
    SIZE_T size = nt->OptionalHeader.SizeOfImage; if ((SIZE_T)n > size) size = (SIZE_T)n;
    uint8_t* m = (uint8_t*)VirtualAlloc((void*)nt->OptionalHeader.ImageBase, size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    if (!m) { printf("enemies_dump_test: the game's place in memory is taken, skipped\n"); return 0; }
    CHECK(fread(m, 1, (size_t)n, f) == (size_t)n); fclose(f);
    InitializeCriticalSection(&g_logcs); GetTempPathA(sizeof g_dir, g_dir); B = (uintptr_t)m; GrInit(B, Log); g_ready = 1;
    const uint32_t need[] = {0x1C0C5E0, 0x786C84, 0x668D74, 0x66C188, 0x2BC5DC, 0xFC4EA0, 0x27E788, 0x2019F84, 0x2F88D0, 0x4893B8, 0x844FE4, 0x9BB014, 0x45BC1A8};
    for (int i = 0; i < (int)(sizeof need / sizeof need[0]); ++i) CHECK(Grva(need[i]) != 0);
    ErFind(); CHECK(g_erOk);
    KnFind(); CHECK(g_kn.tell && g_kn.knows && (g_kn.react == 0x530 || g_kn.react == 0x540));
    if (g_erOk) {
        static ErRequest r; int last = 0, player = 0; memset(&r, 0xCC, sizeof r);
        g_er.init(r.b); memcpy(&player, r.b + 0x64, 4);
        for (int i = 0; i < ER_SIZE; ++i) if (r.b[i] != 0xCC) last = i;
        CHECK(player == -1 && last < 0x160 && *(int*)(r.b + ER_NUMBER) == 0);
    }
    const char* w = WvSetUp(); if (w) printf("waves: %s\n", w);
    CHECK(!w && g_wvG.ask && g_wvG.won && g_wvG.mgr && *(uint8_t*)g_wvG.won == 0xE9 && g_wvG.orig && (g_wvG.died == 0xE3 || g_wvG.died == 0x11B));
    if (bad) printf("enemies_dump_test: %d FAILED\n", bad); else printf("enemies_dump_test: ALL PASSED (init +%llX, queue +%llX, waves +%llX / +%llX, manager +%X)\n", (unsigned long long)((uintptr_t)g_er.init - B),
           (unsigned long long)((uintptr_t)g_er.queue - B), (unsigned long long)(g_wvG.ask - B), (unsigned long long)(g_wvG.won - B), g_wvG.mgr);
    return bad != 0;
}
