// trips_guard_dump_test.c - the gear guards (trips_guard.h) on the game's own code: a private copy of an unpacked game image at its own base,
// the real GdInstall on it. Every script native must be found by name and guarded, and the game's reserve flag / restore recognised. No game
// code runs. Argument: the dump (raw = mapped). No dump = skipped, exit 0.
#include "../trips.c"
int main(int argc, char** argv) {
    FILE* f = argc > 1 ? fopen(argv[1], "rb") : 0; IMAGE_DOS_HEADER dos; IMAGE_NT_HEADERS64 nt; int bad = 0;
    if (!f) { printf("trips_guard_dump_test: no dump - skipped\n"); return 0; }
    if (fread(&dos, sizeof dos, 1, f) != 1 || fseek(f, dos.e_lfanew, SEEK_SET) || fread(&nt, sizeof nt, 1, f) != 1) { printf("FAIL: not an exe\n"); return 1; }
    InitializeCriticalSection(&g_logcs); snprintf(g_dir, sizeof g_dir, "C:\\none");
    B = (uintptr_t)VirtualAlloc((void*)(uintptr_t)nt.OptionalHeader.ImageBase, nt.OptionalHeader.SizeOfImage, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    if (!B) { printf("FAIL: no room at the image's base\n"); return 1; }
    rewind(f); const size_t n = fread((void*)B, 1, nt.OptionalHeader.SizeOfImage, f); fclose(f);
    GdInstall(0);
    for (int i = 0; i < GD_N; ++i) if (!g_gd[i].on) { ++bad; printf("FAIL: %s not guarded (fn +%llX)\n", g_gd[i].name, (unsigned long long)(g_gd[i].fn ? g_gd[i].fn - B : 0)); }
    if (!g_gd_isRes || !g_gd_restore) { ++bad; printf("FAIL: Item::ResetReserveItem not recognised\n"); }
    if (g_gd_state != GD_WORKS) ++bad;
    printf("%s trips_guard_dump_test: stamp %08lX, %zu MB, %d natives, reserve flag +%llX, restore +%llX\n", bad ? "FAIL" : "PASS", nt.FileHeader.TimeDateStamp, n >> 20, GD_N,
        (unsigned long long)(g_gd_isRes ? g_gd_isRes - B : 0), (unsigned long long)(g_gd_restore ? g_gd_restore - B : 0));
    fflush(stdout); TerminateProcess(GetCurrentProcess(), bad != 0); return 0;
}
