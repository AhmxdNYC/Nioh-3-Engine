// asyncslots_gates_test.cpp - AS slot 0: the live switch is allowed only when every deferred join is guarded, on any game build.
// Loads one decrypted dump (raw offset == RVA) as the image, finds the addresses by pattern like the mod, and runs the real
// check from perf/asyncslots.cpp on the untouched image and on damaged copies. Not a game test.
#include "../../perf/asyncslots.cpp"
#include "../src/gamerva.cpp"

#include <cstdarg>
#include <vector>

extern "C" {
volatile uint32_t as_enable, as_and_on, as_and_off;
uint64_t as_resume, as2_resume;
volatile uint32_t as_calls[8];
void caveAs0() {}
void caveAs1() {}
void caveAs2() {}
void caveAs3() {}
void caveAs4() {}
void caveAs5() {}
}

static int g_fail = 0;
static void Check(bool ok, const char* what) {
    if (!ok) ++g_fail;
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
}
static std::vector<char> g_lines;
static void Log(const char* f, ...) {
    char b[1024];
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof b, f, a);
    va_end(a);
    g_lines.insert(g_lines.end(), b, b + strlen(b));
    g_lines.push_back('\n');
}
static bool Logged(const char* s) {
    g_lines.push_back(0);
    const bool r = strstr(g_lines.data(), s) != nullptr;
    g_lines.pop_back();
    return r;
}

static void Dump(const char* path) {
    using namespace asyncslots;
    printf("%s\n", path);
    FILE* f = nullptr;
    if (fopen_s(&f, path, "rb") || !f) return Check(false, "dump opens");
    fseek(f, 0, SEEK_END);
    const size_t n = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t* img = (uint8_t*)VirtualAlloc(nullptr, n, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    Check(img && fread(img, 1, n, f) == n, "dump loads");
    fclose(f);
    const uintptr_t b = (uintptr_t)img;
    gamerva::Init(b, false, &Log);  // false: every address by pattern
    Check(Slot0GatesOk(b), "untouched image: slot 0 may be switched");
    for (const Gate& g : kSlot0Gates) {
        uint8_t* p = img + Grva(g.rva);
        char what[96];
        bool all = true;
        for (int i = 0; i < g.len; ++i) { p[i] ^= 1; all &= !Slot0GatesOk(b); p[i] ^= 1; }
        snprintf(what, sizeof what, "gate %X: any changed byte refuses slot 0", g.rva);
        Check(all, what);
        if (!g.join) continue;
        int32_t old, r;
        memcpy(&old, p + g.len, 4);
        all = true;
        for (int32_t d : {1, -1, 5, 0x1000, 0x7FFFFFFF - old, (int32_t)0x80000000}) {
            r = d == (int32_t)0x80000000 ? d : old + d;
            memcpy(p + g.len, &r, 4);
            all &= !Slot0GatesOk(b);
        }
        memcpy(p + g.len, &old, 4);
        snprintf(what, sizeof what, "gate %X: a jump to anywhere else refuses slot 0", g.rva);
        Check(all, what);
        uint8_t* join = p + g.len + 4 + old;
        uint8_t* call = join + (join[8] == 0x8B ? 10 : 14);
        call[1] ^= 1;
        Check(!Slot0GatesOk(b), "  its join calling another function refuses slot 0");
        call[1] ^= 1;
        join[6] ^= 1;
        Check(!Slot0GatesOk(b), "  its join asking for another slot refuses slot 0");
        join[6] ^= 1;
    }
    Check(Slot0GatesOk(b), "restored image is accepted again");
    // which cards get the slot-0 switch with the shipped settings (AS = 1, AS_Slots = 0): added is what BtSlot0 reports
    for (uint32_t vendor : {0x1002u, 0x10DEu}) {
        BootCfg bc;
        bc.mode = 1;
        bc.want = 1;
        bc.vendor = vendor;
        img[Grva(kLive) + 12 + 8] = 0;  // the dump is from a running game: slot table not live yet, as at boot
        BootTry(b, bc, &Log);
        g_lines.clear();
        g_installed = false;
        g_siteMask = 0;
        uint8_t* site = img + Grva(kSites[0].rva);
        uint8_t was[5];
        memcpy(was, site, 5);
        as_enable = 0;
        StartInfo si;
        si.log = &Log;
        si.base = b;
        si.boot = &bc;
        Start(si);
        g_lines.push_back(0);
        printf("  vendor %04X added %X: %s", vendor, bc.added, g_lines.data());
        g_lines.pop_back();
        if (vendor == 0x1002) {
            Check(Switch() && g_siteMask == 1 && *Switch() == 1 && memcmp(was, site, 5), "AMD: slot 0 has a live switch, and it starts ON");
            Check(as_and_on == ~0u && as_and_off == ~1u, "AMD: ON changes nothing against the boot state, off takes slot 0 out");
        } else {
            Check(!Switch() && !memcmp(was, site, 5) && Logged("nothing to switch live"), "NVIDIA: the game has slot 0 on itself, nothing is written");
        }
        memcpy(site, was, 5);
    }
    VirtualFree(img, 0, MEM_RELEASE);
}

int main(int argc, char** argv) {
    if (argc != 2) return printf("usage: asyncslots_gates_test DUMP\n"), 1;
    Dump(argv[1]);
    printf(g_fail ? "FAILED\n" : "ALL PASSED\n");
    return g_fail != 0;
}
