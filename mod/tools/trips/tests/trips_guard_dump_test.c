// trips_guard_dump_test.c - the gear guards (trips_guard.h) on the game's own code: a private copy of an unpacked game image at its own base,
// the real GdInstall on it. Every script native must be found by name and guarded, and the game's reserve flag / restore recognised; the guards of
// the empty Picture Scroll arena (waves, mission clear, story and quest calls, the three save writers) go on, and the seed draw's arguments are known. No game
// code runs. Argument: the dump (raw = mapped). No dump = skipped, exit 0.
#include "../trips.c"
#include "../../../common/tests/dump_file.h"
int main(int argc, char** argv) {
    FILE* f = DumpOpen(argc > 1 ? argv[1] : 0); IMAGE_DOS_HEADER dos; IMAGE_NT_HEADERS64 nt; int bad = 0;
    if (!f) return 0;
    if (fread(&dos, sizeof dos, 1, f) != 1 || fseek(f, dos.e_lfanew, SEEK_SET) || fread(&nt, sizeof nt, 1, f) != 1) { printf("FAIL: not an exe\n"); return 1; }
    InitializeCriticalSection(&g_logcs); snprintf(g_dir, sizeof g_dir, "C:\\none");
    B = (uintptr_t)VirtualAlloc((void*)(uintptr_t)nt.OptionalHeader.ImageBase, nt.OptionalHeader.SizeOfImage, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    if (!B) { printf("FAIL: no room at the image's base\n"); return 1; }
    rewind(f); const size_t n = fread((void*)B, 1, nt.OptionalHeader.SizeOfImage, f); fclose(f);
    GdInstall(0);
    for (int i = 0; i < GD_N; ++i) if (!g_gd[i].on) { ++bad; printf("FAIL: %s not guarded (fn +%llX)\n", g_gd[i].name, (unsigned long long)(g_gd[i].fn ? g_gd[i].fn - B : 0)); }
    if (!g_gd_isRes || !g_gd_restore) { ++bad; printf("FAIL: Item::ResetReserveItem not recognised\n"); }
    if (g_gd_state != GD_WORKS) ++bad;
    {   // Picture Scrolls (trips_scroll_game.h)
        char why[160] = ""; static const uint32_t kSave[] = {0x5B6F37, 0x1FDF2D0, 0x1FDF62A}; uint8_t head[40];
        GrInit(B, Log); if (nt.FileHeader.TimeDateStamp == GR_BUILD_TIMESTAMP) g_gr_known = 1;  // v2.02: the addresses themselves, as in the game
        for (int i = 0; i < 3; ++i) if (!Grva(kSave[i]) || *(uint8_t*)(B + Grva(kSave[i])) != 0xE8) { ++bad; printf("FAIL: save writer call %d not found\n", i); }
        const int args = Grva(0x102B840) && SgCopy(head, (const void*)(B + Grva(0x102B840)), sizeof head) ? TmDrawArgs(head, sizeof head) : 0;
        if (!SgGuards(why, sizeof why)) { ++bad; printf("FAIL: scroll arena guards: %s\n", why); }
        {   // 3.00.x: the rolling backup and the restore menu too; 2.02 has neither
            WcCalls w; const int newer = nt.FileHeader.TimeDateStamp != GR_BUILD_TIMESTAMP, found = WcFind(B, Grva(kSave[1]), Grva(kSave[2]), &w); const uint32_t m[6] = {Grva(kSave[0]), Grva(kSave[1]), Grva(kSave[2]), w.roll[0], w.roll[1], w.restore}; int held = 0;
            for (int i = 0; i < 6; ++i) { int32_t r = 0; if (m[i]) { memcpy(&r, (void*)(B + m[i] + 1), 4); held += (uint32_t)(m[i] + 5 + r) >= nt.OptionalHeader.SizeOfImage; } }
            if (!found || held != (newer ? 6 : 3)) { ++bad; printf("FAIL: %d save calls held (%s)\n", held, found ? "found" : w.why); }
            printf("save calls held: %d; rolling backup +%X +%X, restore menu +%X\n", held, w.roll[0], w.roll[1], w.restore);
        }
        {   // the clear guard: the game's own answer to "is this mission cleared", and where it asks
            const uint32_t fn = Grva(0x702B64), db = Grva(0x4751848); const uint8_t* c = (const uint8_t*)(B + fn);
            const int head = fn && (!memcmp(c, "\x89\x54\x24\x10\x53\x48\x83\xEC\x20", 9) || !memcmp(c, "\x48\x8B\xC4\x48\x89\x58\x18\x89\x50\x10", 10));
            if (!head || !db) { ++bad; printf("FAIL: clear guard: getter +%X, clears +%X\n", fn, db); }
            printf("clear guard: getter +%X, clears +%X\n", fn, db); }
        if (!args || !Grva(0x45C84F8)) { ++bad; printf("FAIL: scroll seed draw / co-op session not known (%d)\n", args); }
        for (int i = 0; i < SG_NATS; ++i) if (!g_sg_nat[i].on) { ++bad; printf("FAIL: %s not guarded\n", g_sg_nat[i].name); }
        printf("scroll arena: wave call +%llX, clear call +%llX, seed draw with %d arguments\n", (unsigned long long)(g_sg_nat[0].fn - B), (unsigned long long)(g_sg_nat[1].fn - B), args);
    }
    {   // the run hold (trips_run_game.h): its calls by name, every file call of the game known, the achievement hook on the code it expects
        const char *w = "", *other = 0; int slots = 0; g_rn_page = HcNearPage((const uint8_t*)(B + Grva(0x5B6F37)), 0x1000);
        if (!g_rn_page || !RnFindCalls(&w)) { ++bad; printf("FAIL: run hold: %s\n", w); }
        if (!RnImports(&other) || other) { ++bad; printf("FAIL: run hold: file calls (%s)\n", other ? other : "not read"); }
        for (int i = 0; i < RF_N; ++i) slots += g_rn_slot[i] != 0;
        if (slots != RF_N) { ++bad; printf("FAIL: run hold: %d of %d file calls\n", slots, RF_N); }
        static const char ver[] = "STEAMUSERSTATS_INTERFACE_VERSION013"; if (!GdFind(B, GdImageEnd(), ver, sizeof ver, 1)) { ++bad; printf("FAIL: run hold: Steam interface\n"); }
        printf("run hold: title +%llX, stash +%llX, achievement +%llX, %d file calls\n", (unsigned long long)(g_rn_titleF - B), (unsigned long long)(g_rn_stashF - B), (unsigned long long)(g_rn_trophyAt ? (uintptr_t)g_rn_trophyAt - B : 0), slots);
    }
    {   // the Return object (trips_gate*.h): every address, and every hook on the code it expects
        static const uint32_t k[] = {0x7D39E8, 0x7D4480, 0x7D41E0, 0x20F030, 0x22396D8, 0x12A1F80, 0x1DAE4E0, 0x1DB58B0, 0x348274, 0x23F8CC0, 0x44BAE44, 0x45BA228, 0x1399B0, 0x139904, 0x3624D4, 0x5A4B04, 0x310C18, 0x705218, 0x7073FC};
        for (size_t i = 0; i < sizeof k / sizeof k[0]; ++i) if (!Grva(k[i])) { ++bad; printf("FAIL: Return object: game address %X not found\n", k[i]); }
        TgHooks();
        if (!o_tg_reqret || !o_tg_endconf || !o_tg_pmdec1 || !o_tg_pmdec2 || !o_tg_dlgopen || !o_tg_cw2) { ++bad; printf("FAIL: Return object: hooks %d %d %d %d %d %d\n", !!o_tg_reqret, !!o_tg_endconf, !!o_tg_pmdec1, !!o_tg_pmdec2, !!o_tg_dlgopen, !!o_tg_cw2); }
        else printf("Return object: 19 addresses, 6 hooks\n");
        // its colour (trips_gate_color.h): the game's places, and all three calls lead where the hook expects
        g_tb_c = TgColorWord(TG_BLUE); TbFind();
        const uint32_t calls[3] = {Grva(0x4CF427), Grva(0x60E9C6), Grva(0x1004578)}; int led = 0; TbHook();
        for (int i = 0; i < 3; ++i) if (calls[i]) { int32_t to; memcpy(&to, (void*)(B + calls[i] + 1), 4); const uint8_t* const s = (const uint8_t*)(B + calls[i] + 5 + to); led += s[0] == 0xFF && s[1] == 0x25 && *(void* const*)(s + 6) == (void*)TbAsk; }
        if (g_tb_state != 2 || led != 3) { ++bad; printf("FAIL: Return object: colour (%d)\n", g_tb_state); }
        else {
            const uint8_t* const f = *(const uint8_t* const*)(g_tb_fx.types - 0x28);  // type 0: the function EfxLoose uses begins as it asks for
            const int in = (uintptr_t)f > B && (uintptr_t)f < B + n; if (!in || memcmp(f, "\xF6\x41\x08\x10", 4)) { ++bad; printf("FAIL: Return object: particle types\n"); }
            else printf("Return object: colour found and hooked\n");
        }
    }
    printf("%s trips_guard_dump_test: stamp %08lX, %zu MB, %d natives, reserve flag +%llX, restore +%llX\n", bad ? "FAIL" : "PASS", nt.FileHeader.TimeDateStamp, n >> 20, GD_N,
        (unsigned long long)(g_gd_isRes ? g_gd_isRes - B : 0), (unsigned long long)(g_gd_restore ? g_gd_restore - B : 0));
    fflush(stdout); TerminateProcess(GetCurrentProcess(), bad != 0); return 0;
}
