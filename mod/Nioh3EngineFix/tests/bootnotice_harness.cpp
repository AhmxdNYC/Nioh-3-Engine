// bootnotice_harness.cpp - offline test of bootnotice.cpp (SkipBootNotice): for each game version, builds a fake image with that
// version's bytes at the boot-sequencer sites, runs Start() for each ini mode, then calls the installed thunks with stub targets.
//   py -I tests/run_bootnotice_harness.py
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#include "../../loading/bootnotice.h"
#include "../../shared/gamerva.h"

static int g_fail = 0;
#define CHECK(c, ...)                         \
    do {                                      \
        if (!(c)) {                           \
            printf("FAIL %s:%d ", __FILE__, __LINE__); \
            printf(__VA_ARGS__);              \
            printf("\n");                     \
            ++g_fail;                         \
        }                                     \
    } while (0)

static std::vector<std::string> g_lines;
static std::mutex g_linesLock;
static void Log(const char* fmt, ...) {
    char b[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    std::lock_guard<std::mutex> lk(g_linesLock);  // the watcher thread logs too
    g_lines.push_back(b);
    printf("  log: %s\n", b);
}
static void ClearLines() {
    std::lock_guard<std::mutex> lk(g_linesLock);
    g_lines.clear();
}
static bool Logged(const char* s) {
    std::lock_guard<std::mutex> lk(g_linesLock);
    for (auto& l : g_lines)
        if (l.find(s) != std::string::npos) return true;
    return false;
}

// The boot sequencer of each game version: its real bytes and addresses (run_bootnotice_harness.py compares every line with the dumps).
constexpr uint32_t kSize = 0x52FB000;
struct Build {
    const char* name;
    uint32_t seqAt, site1, site2, free, show, check, saveMgr;
    std::vector<uint8_t> seq;
};
static const Build kBuilds[] = {
    {"2.02", 0x1C35372, 0x1C35393, 0x1C353A2, 0x310C18, 0xE6DA30, 0x1FE3D38, 0x45C8480,
     {0xB9, 0xF1, 0xAB, 0xC4, 0x03, 0xE8, 0x88, 0xF7, 0x96, 0xFE, 0x48, 0x8B, 0xD0, 0x48, 0x8D, 0x4D, 0xB0,
      0xE8, 0xEC, 0xAF, 0x6D, 0xFE, 0xBE, 0x01, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xD0, 0x44, 0x8A, 0xC6,
      0xE8, 0x98, 0x86, 0x23, 0xFF, 0x44, 0x38, 0x6F, 0x55, 0x0F, 0x85, 0xAD, 0x01, 0x00, 0x00,
      0xE8, 0x91, 0xE9, 0x3A, 0x00, 0x84, 0xC0, 0x0F, 0x84, 0xA0, 0x01, 0x00, 0x00}},
    {"3.00.01", 0x1E59B39, 0x1E59B55, 0x1E59B64, 0x5C220, 0xF41480, 0x226BBAC, 0x48F9F40,
     {0xB9, 0xF1, 0xAB, 0xC4, 0x03, 0xE8, 0xDD, 0xBC, 0x4F, 0xFE, 0x48, 0x8B, 0xD0, 0x48, 0x8D, 0x4D, 0xB0,
      0xE8, 0x69, 0x35, 0x20, 0xFE, 0x48, 0x8B, 0xD0, 0x44, 0x8A, 0xC6,
      0xE8, 0x26, 0x79, 0x0E, 0xFF, 0x44, 0x38, 0x6F, 0x7D, 0x0F, 0x85, 0xAD, 0x01, 0x00, 0x00,
      0xE8, 0x43, 0x20, 0x41, 0x00, 0x84, 0xC0, 0x0F, 0x84, 0xA0, 0x01, 0x00, 0x00}},
    {"3.00.02", 0x1E5ADB9, 0x1E5ADD5, 0x1E5ADE4, 0x5C220, 0xF41480, 0x226D0D8, 0x48FAF50,
     {0xB9, 0xF1, 0xAB, 0xC4, 0x03, 0xE8, 0x5D, 0xAA, 0x4F, 0xFE, 0x48, 0x8B, 0xD0, 0x48, 0x8D, 0x4D, 0xB0,
      0xE8, 0xE9, 0x22, 0x20, 0xFE, 0x48, 0x8B, 0xD0, 0x44, 0x8A, 0xC6,
      0xE8, 0xA6, 0x66, 0x0E, 0xFF, 0x44, 0x38, 0x6F, 0x7D, 0x0F, 0x85, 0xAD, 0x01, 0x00, 0x00,
      0xE8, 0xEF, 0x22, 0x41, 0x00, 0x84, 0xC0, 0x0F, 0x84, 0xA0, 0x01, 0x00, 0x00}},
    {"3.01.01", 0x1E5F10D, 0x1E5F129, 0x1E5F138, 0x5C220, 0xF41670, 0x2270CB4, 0x48FFF70,
     {0xB9, 0xF1, 0xAB, 0xC4, 0x03, 0xE8, 0x99, 0x67, 0x4F, 0xFE, 0x48, 0x8B, 0xD0, 0x48, 0x8D, 0x4D, 0xB0,
      0xE8, 0x95, 0xDF, 0x1F, 0xFE, 0x48, 0x8B, 0xD0, 0x44, 0x8A, 0xC6,
      0xE8, 0x42, 0x25, 0x0E, 0xFF, 0x44, 0x38, 0x6F, 0x7D, 0x0F, 0x85, 0xAD, 0x01, 0x00, 0x00,
      0xE8, 0x77, 0x1B, 0x41, 0x00, 0x84, 0xC0, 0x0F, 0x84, 0xA0, 0x01, 0x00, 0x00}},
};
static const Build* g_v = &kBuilds[0];
// Grva() as on that version: the 2.02 address in, this version's address out (the real lookup is by pattern; the runner checks it)
static uint32_t Resolve(uint32_t rva) {
    const Build& o = kBuilds[0];
    return rva == o.seqAt ? g_v->seqAt : rva == o.site1 ? g_v->site1 : rva == o.site2 ? g_v->site2 : rva == o.free ? g_v->free
         : rva == o.show ? g_v->show : rva == o.check ? g_v->check : rva == o.saveMgr ? g_v->saveMgr : 0;
}
static const uint8_t kFreeB[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x83, 0x79, 0x18, 0x08, 0x48, 0x8B, 0xD9, 0x72};

// stubs written into the fake image (they record into globals via absolute addresses)
static volatile uint64_t g_freeArg = 0, g_showArg = 0;
static volatile long g_showCalls = 0, g_checkCalls = 0;
static volatile uint8_t g_checkAnswer = 1;

static void Commit(uint8_t* base, uint32_t rva, size_t n) { VirtualAlloc(base + rva, n, MEM_COMMIT, PAGE_EXECUTE_READWRITE); }

// mov [abs], rcx/rdx via rax: 48 B8 imm64 ; 48 89 08 (rcx) / 48 89 10 (rdx) ; ret
static void StubStore(uint8_t* p, volatile void* slot, bool rdx, volatile long* cnt) {
    size_t i = 0;
    p[i++] = 0x48, p[i++] = 0xB8;
    uint64_t a = (uint64_t)slot;
    memcpy(p + i, &a, 8), i += 8;
    p[i++] = 0x48, p[i++] = 0x89, p[i++] = rdx ? 0x10 : 0x08;
    if (cnt) {
        p[i++] = 0x48, p[i++] = 0xB8;
        a = (uint64_t)cnt;
        memcpy(p + i, &a, 8), i += 8;
        p[i++] = 0xF0, p[i++] = 0xFF, p[i++] = 0x00;  // lock inc dword [rax]
    }
    p[i++] = 0xC3;
}
// check stub: inc count, al = [answer]
static void StubCheck(uint8_t* p) {
    size_t i = 0;
    uint64_t a = (uint64_t)&g_checkCalls;
    p[i++] = 0x48, p[i++] = 0xB8, memcpy(p + i, &a, 8), i += 8;
    p[i++] = 0xF0, p[i++] = 0xFF, p[i++] = 0x00;
    a = (uint64_t)&g_checkAnswer;
    p[i++] = 0x48, p[i++] = 0xB8, memcpy(p + i, &a, 8), i += 8;
    p[i++] = 0x8A, p[i++] = 0x00;  // mov al, [rax]
    p[i++] = 0xC3;
}

static uint8_t* MakeImage() {
    uint8_t* b = (uint8_t*)VirtualAlloc(nullptr, kSize, MEM_RESERVE, PAGE_NOACCESS);
    if (!b) return nullptr;
    Commit(b, 0, 0x1000);
    auto* dos = (IMAGE_DOS_HEADER*)b;
    dos->e_magic = IMAGE_DOS_SIGNATURE;
    dos->e_lfanew = 0x80;
    auto* nt = (IMAGE_NT_HEADERS64*)(b + 0x80);
    nt->Signature = IMAGE_NT_SIGNATURE;
    nt->OptionalHeader.SizeOfImage = kSize;
    Commit(b, g_v->seqAt & ~0xFFFu, 0x2000);
    memcpy(b + g_v->seqAt, g_v->seq.data(), g_v->seq.size());
    Commit(b, g_v->free & ~0xFFFu, 0x1000);
    memcpy(b + g_v->free, kFreeB, sizeof(kFreeB));
    Commit(b, g_v->show & ~0xFFFu, 0x1000);
    Commit(b, g_v->check & ~0xFFFu, 0x1000);
    Commit(b, g_v->saveMgr & ~0xFFFu, 0x1000);
    return b;
}

static void WriteIni(const wchar_t* path, const char* body) {
    FILE* f = nullptr;
    if (_wfopen_s(&f, path, L"wb") || !f) return;
    fputs(body, f);
    fclose(f);
}

typedef void (*ShowFn)(void* unused, void* str);
typedef bool (*CheckFn)();

static uint8_t* Thunk(uint8_t* site) {
    int32_t r;
    memcpy(&r, site + 1, 4);
    return site + 5 + r;
}

int main() {
    wchar_t ini[MAX_PATH];
    GetTempPathW(MAX_PATH, ini);
    wcscat_s(ini, L"bootnotice_harness.ini");

    struct Case {
        const char* name;
        const char* ini;
        int expect;  // 0 not installed, 1 skip, 2 log only
    } cases[] = {
        {"default, normal player", "[Debug]\r\n", 0},
        {"-1 = off, whatever else the ini says", "[Debug]\r\nTour = 1\r\nVirtualPad = 1\r\nSkipBootNotice = -1\r\n", 0},
        {"explicit 0", "[Debug]\r\nSkipBootNotice = 0\r\n", 0},
        {"explicit 1", "[Debug]\r\nSkipBootNotice = 1\r\n", 1},
        {"explicit 2 (log only)", "[Debug]\r\nSkipBootNotice = 2\r\n", 2},
    };
    gamerva::g_known = false;
    gamerva::g_resolve = &Resolve;
    for (const Build& v : kBuilds) {
        g_v = &v;
        for (auto& c : cases) {
            printf("case: %s, %s\n", g_v->name, c.name);
            ClearLines();
            uint8_t* b = MakeImage();
            CHECK(b, "no image");
            WriteIni(ini, c.ini);
            bootnotice::StartInfo si;
            si.log = &Log;
            si.iniPath = ini;
            si.base = (uintptr_t)b;
            si.knownBuild = true;
            bootnotice::Start(si);
            uint8_t* s1 = b + g_v->site1;
            uint8_t* s2 = b + g_v->site2;
            const bool patched = memcmp(b + g_v->seqAt, g_v->seq.data(), g_v->seq.size()) != 0;
            if (c.expect == 0) {
                CHECK(!patched, "%s: patched but should not be", c.name);
                continue;
            }
            CHECK(patched && s1[0] == 0xE8 && s2[0] == 0xE8, "%s: not patched", c.name);
            CHECK(Logged("BootNotice: installed"), "%s: no install line", c.name);
            // only the two 5-byte sites changed
            for (size_t i = 0; i < g_v->seq.size(); ++i) {
                const uint32_t rva = g_v->seqAt + (uint32_t)i;
                const bool inSite = (rva >= g_v->site1 && rva < g_v->site1 + 5) || (rva >= g_v->site2 && rva < g_v->site2 + 5);
                if (!inSite) CHECK(b[rva] == g_v->seq[i], "%s: byte %X changed", c.name, rva);
            }
            // stubs at the targets (after Start: it verified the real bytes at g_v->free)
            StubStore(b + g_v->free, &g_freeArg, false, nullptr);
            StubStore(b + g_v->show, &g_showArg, true, &g_showCalls);
            StubCheck(b + g_v->check);
            FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
            g_freeArg = g_showArg = 0;
            g_showCalls = g_checkCalls = 0;
            uint64_t str[4] = {0x1234, 0, 0, 7};
            ((ShowFn)Thunk(s1))(nullptr, str);
            if (c.expect == 1) {
                CHECK(g_freeArg == (uint64_t)str && g_showCalls == 0, "%s: notice not skipped (free %llx show %ld)", c.name,
                      (unsigned long long)g_freeArg, g_showCalls);
                CHECK(bootnotice::NoticesSkipped() >= 1, "%s: skip count", c.name);
            } else {
                CHECK(g_showArg == (uint64_t)str && g_showCalls == 1 && g_freeArg == 0, "%s: log-only must call the original", c.name);
            }
            g_checkAnswer = 1;
            const bool r1 = ((CheckFn)Thunk(s2))();
            g_checkAnswer = 0;
            const bool r0 = ((CheckFn)Thunk(s2))();
            CHECK(g_checkCalls == 2, "%s: check called %ld times", c.name, g_checkCalls);
            CHECK(!r0, "%s: false must stay false", c.name);
            if (c.expect == 1) {
                CHECK(!r1, "%s: warning not suppressed", c.name);
                CHECK(bootnotice::WarningsSkipped() >= 1, "%s: warning count", c.name);
            } else {
                CHECK(r1, "%s: log-only must pass true through", c.name);
            }
            for (int i = 0; i < 200 && c.expect == 1 && !Logged("skipped the 'This game has an autosave feature'"); ++i) Sleep(25);  // watcher: logs the skip counters
            if (c.expect == 1) CHECK(Logged("skipped the 'This game has an autosave feature'"), "%s: watcher line", c.name);
        }
        // wrong bytes, or a site that calls something else (another mod's hook) -> refused, nothing written
        struct Bad {
            const char* name;
            uint32_t at;
            const char* line;
        } bads[] = {{"bytes differ", g_v->seqAt, "not installed (boot sequencer code bytes differ"},
                    {"last byte differs", g_v->seqAt + (uint32_t)g_v->seq.size() - 1, "not installed (boot sequencer code bytes differ"},
                    {"notice call goes elsewhere", g_v->site1 + 1, "not installed (call targets differ)"},
                    {"warning call goes elsewhere", g_v->site2 + 1, "not installed (call targets differ)"}};
        for (auto& bad : bads) {
            printf("case: %s, %s\n", g_v->name, bad.name);
            ClearLines();
            uint8_t* b = MakeImage();
            b[bad.at] ^= 0x10;
            const std::vector<uint8_t> before(b + g_v->seqAt, b + g_v->seqAt + g_v->seq.size());
            WriteIni(ini, "[Debug]\r\nSkipBootNotice = 1\r\n");
            bootnotice::StartInfo si;
            si.log = &Log;
            si.iniPath = ini;
            si.base = (uintptr_t)b;
            si.knownBuild = true;
            bootnotice::Start(si);
            CHECK(Logged(bad.line), "%s: refusal line", bad.name);
            CHECK(!memcmp(b + g_v->seqAt, before.data(), before.size()), "%s: site touched", bad.name);
        }
    }
    DeleteFileW(ini);
    printf(g_fail ? "BOOTNOTICE HARNESS: %d FAILURE(S)\n" : "BOOTNOTICE HARNESS: ALL OK\n", g_fail);
    return g_fail ? 1 : 0;
}
