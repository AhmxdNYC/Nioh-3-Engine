// installs_on_dumps_test.cpp - features that find their game code themselves really switch on in a real game image. Loads one decrypted
// dump (file offset == address) and runs the real Start of each module with the shipped ini. One dump per process. Not a game test.
//   installs_on_dumps_test.exe <dump> <Nioh3EngineFix.ini> <known: 0 / 1>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>

#include "../../crash_guards/padguard.h"
#include "../../perf/cbvupload.h"
#include "../../perf/meshflags.h"
#include "../../shared/gamerva.h"
#include "../../shared/pattern_skip.h"

static int g_fail = 0;
static std::string g_text;
static void Log(const char* f, ...) {
    char b[2048];
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof b, f, a);
    va_end(a);
    g_text += std::string(b) + "\n";
}
static void Check(const char* what, bool ok) {
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok) ++g_fail;
}
static void CheckLog(const char* what, std::initializer_list<const char*> wanted) {
    bool ok = true;
    for (const char* w : wanted)
        if (g_text.find(w) == std::string::npos) ok = false, printf("  missing in the log: %s\n", w);
    for (const char* bad : {"not installed", "NOT guarded", "skipped", "differ"})
        if (g_text.find(bad) != std::string::npos) ok = false, printf("  the log says: %s\n", bad);
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok) ++g_fail, printf("%s", g_text.c_str());
    g_text.clear();
}

// The game's own function around the inlined pad map lookup (padguard_inline.h), run out of the patched image: three pads in the list, the
// middle one missing from the map, then a bucket whose node is null. Unguarded, the first ends in the game's throw, the second in a crash.
struct Node {
    Node *next, *prev;
    uint32_t key;
    uint8_t value[0x2C];
};
static bool Cleared(const Node& n) {  // node+16h..19h and 1Ch..1Fh; the rest of the value stays
    bool ok = true;
    for (int i = 0; i < (int)sizeof n.value; ++i) ok = ok && n.value[i] == ((i >= 2 && i < 6) || (i >= 8 && i < 12) ? 0 : 0x77);
    return ok;
}
static bool Untouched(const Node& n) {
    bool ok = true;
    for (uint8_t v : n.value) ok = ok && v == 0x77;
    return ok;
}
static void RunInlined(uint8_t* fn) {
    alignas(16) static uint8_t obj[0x200];
    static Node head, pad[3], map[2], end;
    static Node* bucket[2];
    static uint32_t held[2] = {0, 6};  // one held button; its number leads to "clear"
    const auto put = [](size_t at, const void* v) { memcpy(obj + at, &v, 8); };
    const auto reset = [&]() {
        for (Node& n : map) memset(n.value, 0x77, sizeof n.value);
    };
    head.next = &pad[0], pad[0].next = &pad[1], pad[1].next = &pad[2], pad[2].next = &head;
    pad[0].key = 1, pad[1].key = 2, pad[2].key = 3;
    map[0].key = 1, map[1].key = 3, map[1].prev = &map[0];
    put(0x18, &head), put(0x20, (void*)3), put(0x58, &end), put(0x60, (void*)2), put(0x68, bucket), put(0x80, nullptr);
    put(0xF0, held), put(0xF8, held + 2);
    const auto run = (void (*)(void*))(void*)fn;
    reset();
    bucket[0] = &map[0], bucket[1] = &map[1];
    long before = padguard::MapHits();
    run(obj);
    Check("the pads before and after the missing one are still cleared", Cleared(map[0]) && Cleared(map[1]));
    Check("the missing pad is one hit", padguard::MapHits() == before + 1);
    reset();
    bucket[1] = nullptr;
    before = padguard::MapHits();
    run(obj);
    Check("a null node: every pad is passed over, nothing is written", Untouched(map[0]) && Untouched(map[1]) && padguard::MapHits() >= before + 3);
}

int main(int argc, char** argv) {
    FILE* f = nullptr;
    if (argc != 4 || fopen_s(&f, argv[1], "rb") || !f) return printf("FAIL: no dump\n"), 1;
    fseek(f, 0, SEEK_END);
    const size_t n = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    auto* img = (uint8_t*)VirtualAlloc(nullptr, n, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    if (!img || fread(img, 1, n, f) != n) return printf("FAIL: dump not loaded\n"), 1;
    fclose(f);
    const bool known = argv[3][0] == '1';
    printf("%s, %s\n", argv[1], known ? "as the known version" : "every address by pattern");
    const uintptr_t b = (uintptr_t)img;
    gamerva::Init(b, known, &Log);
    g_text.clear();
    wchar_t ini[MAX_PATH], dir[MAX_PATH], skip[MAX_PATH];
    MultiByteToWideChar(CP_ACP, 0, argv[2], -1, ini, MAX_PATH);
    GetTempPathW(MAX_PATH, dir);
    swprintf(skip, MAX_PATH, L"%sinst_%lu.txt", dir, GetCurrentProcessId());
    PSkip_SetPathForTest(skip);

    meshflags::StartInfo mf;
    mf.log = &Log, mf.iniPath = ini, mf.base = b;
    meshflags::Start(mf);
    CheckLog("C419", {"C419: MeshletUpdateEntryFlags 419A8 -> one CAS"});

    cbvupload::StartInfo cb;
    cb.log = &Log, cb.iniPath = ini, cb.base = b, cb.knownBuild = known;
    cbvupload::Start(cb);
    CheckLog("CBN and CBT", {"CBN ON, CBT ON"});

    padguard::StartInfo pg;
    pg.log = &Log, pg.iniPath = ini, pg.base = b, pg.knownBuild = known;
    padguard::Start(pg);
    CheckLog("PadListGuard", {"(#96: a pad missing", "inlined pad map lookup guarded at", "(#115: a pad missing", "(#96 map lookup, #167794", "(#115 map lookup, #167794"});

    RunInlined(img + Grva(0x438659) - 0x4F);
    DeleteFileW(skip);
    printf(g_fail ? "FAILED: %d\n" : "ALL PASSED\n", g_fail);
    fflush(stdout);
    _exit(g_fail != 0);  // the modules keep watcher threads
}
