// coreguard_harness.cpp - CoreGuard offline test (crash_guards/coreguard.cpp, GitHub #307). Not a game test.
//   coreguard_harness.exe <dump> [dump...]     prints ALL OK, exit 0
// Loads each decrypted dump as an image and installs the guard. Then runs the REAL game bytes of each site, from its item id load
// through the game's own lookup (item row -> soul core row, over small fake tables) and the patched read:
//   before the patch a core with no row faults reading 0Ch (the #307 crash); after it, it lands on the game's own skip branch;
//   a core with a row lands on the next instruction with the same registers as before the patch.
// Also: missing and duplicated patterns are left untouched and logged; the skip is logged once per item id.
#define _CRT_SECURE_NO_WARNINGS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../../crash_guards/coreguard.h"

namespace {

int g_fail = 0;
#define CHECK(c, ...) do { if (!(c)) { ++g_fail; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

std::string g_logs;
void Log(const char* fmt, ...) {
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    printf("  log: %s\n", line);
    g_logs += line;
    g_logs += '\n';
}
int LogCount(const char* s) {
    int n = 0;
    for (size_t p = 0; (p = g_logs.find(s, p)) != std::string::npos; ++p) ++n;
    return n;
}

enum { kCont = 1, kSkip = 2, kFault = 3 };
struct Ctx {  // offsets used by the stubs below
    uint64_t saveRsp, rbp, r12, r15, rax;              // 0, 8, 10, 18, 20
    uint64_t outRbx, outRdi, outRdx, outRsp, outR12;   // 28, 30, 38, 40, 48
    uint64_t where, faultAddr, inRsp;                  // 50, 58, 60
} g_ctx;
uint8_t* g_stub = nullptr;
size_t g_enter = 0, g_land[4] = {};
uint8_t *g_lo = nullptr, *g_hi = nullptr;

void MakeStubs() {
    g_stub = (uint8_t*)VirtualAlloc(nullptr, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    size_t n = 0;
    auto put = [&](std::initializer_list<int> b) { for (int x : b) g_stub[n++] = (uint8_t)x; };
    const uint64_t c = (uint64_t)&g_ctx;
    auto movR11 = [&] { put({0x49, 0xBB}); memcpy(g_stub + n, &c, 8); n += 8; };
    g_enter = n;  // void enter(void* start)
    put({0x53, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x81, 0xEC, 8, 1, 0, 0});  // pushes ; sub rsp,108h
    movR11();
    put({0x49, 0x89, 0x23, 0x49, 0x89, 0x63, 0x60});                                 // [0] = [60] = rsp
    put({0x49, 0x8B, 0x6B, 0x08, 0x4D, 0x8B, 0x63, 0x10, 0x4D, 0x8B, 0x7B, 0x18});   // rbp, r12, r15
    put({0x49, 0x8B, 0x43, 0x20, 0x31, 0xDB, 0x31, 0xFF, 0xFF, 0xE1});               // rax ; ebx = edi = 0 ; jmp rcx
    for (int k = kCont; k <= kFault; ++k) {
        g_land[k] = n;
        movR11();
        put({0x49, 0x89, 0x5B, 0x28, 0x49, 0x89, 0x7B, 0x30, 0x49, 0x89, 0x53, 0x38, 0x49, 0x89, 0x63, 0x40, 0x4D, 0x89, 0x63, 0x48});
        put({0x49, 0xC7, 0x43, 0x50, k, 0, 0, 0, 0x49, 0x8B, 0x23, 0x48, 0x81, 0xC4, 8, 1, 0, 0});
        put({0x41, 0x5F, 0x41, 0x5E, 0x41, 0x5D, 0x41, 0x5C, 0x5F, 0x5E, 0x5D, 0x5B, 0xC3});
    }
}
LONG CALLBACK OnFault(EXCEPTION_POINTERS* e) {
    const uint64_t rip = e->ContextRecord->Rip;
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION || rip < (uint64_t)g_lo || rip >= (uint64_t)g_hi) return EXCEPTION_CONTINUE_SEARCH;
    g_ctx.faultAddr = e->ExceptionRecord->ExceptionInformation[1];
    e->ContextRecord->Rip = (uint64_t)(g_stub + g_land[kFault]);
    return EXCEPTION_CONTINUE_EXECUTION;
}
int Run(uint8_t* start) {
    g_ctx.where = g_ctx.faultAddr = 0;
    ((void (*)(void*))(g_stub + g_enter))(start);
    return (int)g_ctx.where;
}

// The game's hash map + row table, one entry: {u16 key ; u32 index}, rows after an 8-byte head (count at +4).
struct Table {
    std::vector<uint8_t> rows;
    uint64_t slot[2] = {};
    uint64_t map[3] = {};
    uint64_t head[5] = {};
    void Make(uint16_t key, size_t stride) {
        rows.assign(8 + stride, 0);
        rows[4] = 1;
        slot[0] = key;                     // index 0
        map[0] = 0x0000FFFFull << 32;      // +4: the empty key
        map[1] = (uint64_t)&slot[0];
        map[2] = (uint64_t)&slot[1];
        head[0] = (uint64_t)rows.data();
        head[4] = (uint64_t)map;           // +20h
    }
};

struct SiteT { const char* name; int startBack; bool list; };
// how far before the read the item id load sits: list `movzx ecx,[rbp+6Fh]` 9, confirm `movzx ecx,[rax]` 8, others `movzx ecx,[r12]` 10
constexpr SiteT kT[coreguard::kNumSites] = {{"list", 9, true}, {"confirm", 8, false}, {"level", 10, false}, {"detail", 10, false}};

void PutLanding(uint8_t* at, int k) {
    const uint8_t j[6] = {0xFF, 0x25, 0, 0, 0, 0};
    const uint64_t to = (uint64_t)(g_stub + g_land[k]);
    memcpy(at, j, 6);
    memcpy(at + 6, &to, 8);
}

void TestDump(const char* path) {
    printf("%s\n", path);
    FILE* f = fopen(path, "rb");
    if (!f) { CHECK(false, "cannot open %s", path); return; }
    _fseeki64(f, 0, SEEK_END);
    const size_t size = (size_t)_ftelli64(f);
    _fseeki64(f, 0, SEEK_SET);
    uint8_t* img = (uint8_t*)VirtualAlloc(nullptr, size + 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    if (!img || fread(img, 1, size, f) != size) { CHECK(false, "load"); fclose(f); return; }
    fclose(f);
    g_lo = img;
    g_hi = img + size;

    // 1. find the sites, then put the stock bytes back
    g_logs.clear();
    CHECK(coreguard::Start((uintptr_t)img, &Log) == coreguard::kNumSites, "not every site installed");
    CHECK(LogCount("left alone") == 0, "a site was left alone");
    coreguard::SiteInfo s[coreguard::kNumSites];
    uint8_t patched[coreguard::kNumSites][7], stock[coreguard::kNumSites][7];
    FILE* g = fopen(path, "rb");
    for (int i = 0; i < coreguard::kNumSites; ++i) {
        s[i] = coreguard::Site(i);
        if (!s[i].at) { CHECK(false, "no site %d", i); fclose(g); return; }
        printf("  %-8s +%X skip +%X\n", kT[i].name, (unsigned)(s[i].at - img), (unsigned)(s[i].skip - img));
        memcpy(patched[i], s[i].at, 7);
        _fseeki64(g, s[i].at - img, SEEK_SET);
        CHECK(fread(stock[i], 1, 7, g) == 7, "read stock");
        CHECK(patched[i][0] == 0xE9 && stock[i][0] == 0x0F, "site %d bytes", i);
        memcpy(s[i].at, stock[i], 7);
    }
    fclose(g);

    // 2. a missing pattern and a duplicated pattern: that site stays stock and is logged, the others install
    {
        uint8_t* b = s[0].at + 1;
        const uint8_t keep = *b;
        *b ^= 0xFF;
        g_logs.clear();
        CHECK(coreguard::Start((uintptr_t)img, &Log) == coreguard::kNumSites - 1, "changed list bytes");
        CHECK(!coreguard::Site(0).at && LogCount("shrine soul core list left alone (code pattern not found)") == 1, "missing pattern not refused");
        *b = keep;
        CHECK(!memcmp(s[0].at, stock[0], 7), "refused site was written");
        for (int i = 1; i < coreguard::kNumSites; ++i) memcpy(s[i].at, stock[i], 7);
        uint8_t* spare = img + 0x1000;  // first code page
        uint8_t was[0x80];
        memcpy(was, spare, sizeof was);
        memcpy(spare, s[3].at - 0x13, 0x20);
        g_logs.clear();
        CHECK(coreguard::Start((uintptr_t)img, &Log) == coreguard::kNumSites - 1, "duplicated detail bytes");
        CHECK(!coreguard::Site(3).at && LogCount("detail panel left alone (code pattern not unique)") == 1, "duplicate not refused");
        CHECK(!memcmp(s[3].at, stock[3], 7) && !memcmp(spare + 0x13, stock[3], 7), "duplicate was written");
        memcpy(spare, was, sizeof was);
        for (int i = 0; i < coreguard::kNumSites - 1; ++i) memcpy(s[i].at, stock[i], 7);
    }

    // 3. fake tables behind the game's own lookup. call row = the 5 bytes before the read; it starts push rbx ; sub ; mov rbx,[rip+x]
    const uint16_t kItem = 0x6DB5, kKey = 0x0123;
    Table items, cores;
    items.Make(kItem, 0x1A0);
    memcpy(items.rows.data() + 8 + 0x180, &kKey, 2);
    uint8_t db[0x200] = {};
    const uint64_t ih = (uint64_t)items.head, ch = (uint64_t)cores.head;
    memcpy(db + 0x68, &ih, 8);
    memcpy(db + 0x118, &ch, 8);
    int32_t rel;
    memcpy(&rel, s[0].at - 4, 4);
    uint8_t* fn = s[0].at + rel;
    CHECK(fn[6] == 0x48 && fn[7] == 0x8B && fn[8] == 0x1D, "lookup head");
    memcpy(&rel, fn + 9, 4);
    uint8_t* slot = fn + 13 + rel;
    const uint64_t dbp = (uint64_t)db;
    memcpy(slot, &dbp, 8);

    uint8_t rec[0xF0] = {}, frame[0x100] = {};
    memcpy(rec, &kItem, 2);
    memcpy(frame + 0x6F, &kItem, 2);
    const uint16_t kRowC = 0x4321;
    g_logs.clear();
    const long before = coreguard::Skipped();
    for (int i = 0; i < coreguard::kNumSites; ++i) {
        PutLanding(s[i].skip, kSkip);
        PutLanding(s[i].cont, kCont);
        g_ctx.rbp = (uint64_t)frame;
        g_ctx.rax = (uint64_t)rec;
        g_ctx.r12 = kT[i].list ? 0 : (uint64_t)rec;
        g_ctx.r15 = kT[i].list ? (uint64_t)rec : 0;
        uint8_t* start = s[i].at - kT[i].startBack;

        cores.Make(kKey, 0x54);  // the core has its row
        memcpy(cores.rows.data() + 8 + 0xC, &kRowC, 2);
        CHECK(Run(start) == kCont, "%s stock, valid row: landed %d", kT[i].name, (int)g_ctx.where);
        const Ctx ref = g_ctx;
        CHECK((ref.outRbx == kRowC || ref.outRdi == kRowC) && ref.outRdx == kRowC, "%s stock registers", kT[i].name);
        cores.Make(kKey + 1, 0x54);  // no row for the key
        CHECK(Run(start) == kFault && g_ctx.faultAddr == 0xC, "%s stock, null row: landed %d addr %llX (want the #307 fault)", kT[i].name,
              (int)g_ctx.where, (unsigned long long)g_ctx.faultAddr);

        memcpy(s[i].at, patched[i], 7);
        FlushInstructionCache(GetCurrentProcess(), s[i].at, 7);
        for (int k = 0; k < 2; ++k) {
            CHECK(Run(start) == kSkip, "%s patched, null row: landed %d", kT[i].name, (int)g_ctx.where);
            CHECK(g_ctx.outRsp == g_ctx.inRsp && g_ctx.outR12 == g_ctx.r12 && !g_ctx.outRbx && !g_ctx.outRdi, "%s skip registers", kT[i].name);
        }
        cores.Make(kKey, 0x54);
        memcpy(cores.rows.data() + 8 + 0xC, &kRowC, 2);
        CHECK(Run(start) == kCont, "%s patched, valid row: landed %d", kT[i].name, (int)g_ctx.where);
        CHECK(g_ctx.outRbx == ref.outRbx && g_ctx.outRdi == ref.outRdi && g_ctx.outRdx == ref.outRdx && g_ctx.outRsp == ref.outRsp, "%s registers differ from stock", kT[i].name);
    }
    CHECK(coreguard::Skipped() - before == 2 * coreguard::kNumSites, "skip count %ld", coreguard::Skipped() - before);
    static bool first = true;  // the log list lives for the process, like in the game
    CHECK(LogCount("soul core item 6DB5 skipped (shrine soul core list)") == (first ? 1 : 0) && LogCount("skipped (") == (first ? 1 : 0), "skip not logged exactly once");
    first = false;
    uint8_t clean[0xF0] = {};
    memcpy(clean, &kItem, 2);
    CHECK(!memcmp(rec, clean, sizeof rec), "the inventory record changed");
    VirtualFree(img, 0, MEM_RELEASE);
}

}  // namespace

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    MakeStubs();
    AddVectoredExceptionHandler(1, &OnFault);
    CHECK(argc > 1, "no dump given");
    for (int i = 1; i < argc; ++i) TestDump(argv[i]);
    printf(g_fail ? "%d FAILED\n" : "ALL OK\n", g_fail);
    return g_fail != 0;
}
