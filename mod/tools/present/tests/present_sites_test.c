// present_sites_test.c - plays the session of present_script.h through the real present.c, its hooks included, with model clients
// (fake_clients.h) and compares every step that D3D12, DXGI or another module sees with osd_sequence.txt: the recording made while
// Engine Fix's overlay still held the hooks (tools/present_golden plays the same with Engine Fix's real clients). So every client gets the
// same calls in the same order as then, each submission once.
#include "present_script.h"
#define QueryPerformanceCounter FkQpc
#define QueryPerformanceFrequency FkQpf
#define GetTickCount FkTick
#define Sleep FkSleep
#define GetModuleHandleW FkModule
#define LoadLibraryW FkLoad
#define GetProcAddress FkProc
#include "../present.c"
#include "present_drive.h"
#include "fake_clients.h"

static void SetChain(Obj* sc) { DriveChain(sc); }

static char g_gold[1 << 20];
static const char* Line(const char** p, char* b, size_t n) {
    size_t k = 0;
    if (!**p) return 0;
    while (**p && **p != '\n') {
        if (**p != '\r' && k + 1 < n) b[k++] = **p;
        ++*p;
    }
    if (**p) ++*p;
    b[k] = 0;
    return b;
}

int main(int argc, char** argv) {
    const char *a = g_gold, *b = g_txt;
    char la[1024], lb[1024];
    int n = 0;
    FILE* f = 0;
    N3PrState st;
    uintptr_t lo = 0, hi = 0;
    WorldInit();
    ThreadsStart();
    GameRange(&lo, &hi);
    DriveInit(lo, hi, (void*)W_Present);
    AddClients();
    g_h.install = DriveInstall;
    g_h.ticks = DriveTicks;
    g_h.game_chain = SetChain;
    g_h.be_foreign = DriveForeign;
    Script();
    if (argc > 2 && !fopen_s(&f, argv[2], "wb") && f) {
        fwrite(g_txt, 1, g_len, f);
        fclose(f);
    }
    if (argc < 2 || fopen_s(&f, argv[1], "rb") || !f) { printf("present_sites_test: no recording\n"); return 1; }
    g_gold[fread(g_gold, 1, sizeof g_gold - 1, f)] = 0;
    fclose(f);
    for (;;) {
        const char* x = Line(&a, la, sizeof la);
        const char* y = Line(&b, lb, sizeof lb);
        ++n;
        if (!x && !y) break;
        if (!x || !y || strcmp(x, y)) {
            printf("FAIL present_sites_test: step %d\n  recorded:    %s\n  this tool:   %s\n", n, x ? x : "(end)", y ? y : "(end)");
            return 1;
        }
    }
    g_api.state(&st, sizeof st);
    if (st.bad_submits || st.faults || st.busy_skips || st.loops_direct != 2 || st.loops_dropped != 1 ||
        st.removed_hr != (int32_t)0x887A0005 || st.presenters != N3PR_FF_FSR || st.hook != 1) {
        printf("FAIL present_sites_test: state (bad %u faults %u busy %u loops %u/%u removed %08X presenters %u hook %d)\n",
               st.bad_submits, st.faults, st.busy_skips, st.loops_direct, st.loops_dropped, (unsigned)st.removed_hr, st.presenters, st.hook);
        return 1;
    }
    printf("present_sites_test: %d steps, as recorded with the overlay's own hooks\n", n - 1);
    return 0;
}
