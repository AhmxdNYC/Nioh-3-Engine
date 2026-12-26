// gadgetlistguard_harness.cpp - GadgetListGuard offline test (../src/gadgetlistguard.cpp). Not a game test.
//   gadgetlistguard_harness.exe <Nioh3.dump.exe>
// Runs the game's own loops over a part list (from the dump) with missing parts in the list, and jumps into every guarded loop once per read.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "../src/gadgetlistguard.cpp"  // for its table of loops

namespace {

std::atomic<int> g_fail{0};
#define CHECK(c, ...) \
    do { \
        if (!(c)) g_fail++, printf("FAIL line %d: ", __LINE__), printf(__VA_ARGS__), printf("\n"); \
    } while (0)

SRWLOCK g_lock = SRWLOCK_INIT;
std::string g_log;
void Log(const char* f, ...) {
    char b[600];
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof b, f, a);
    va_end(a);
    AcquireSRWLockExclusive(&g_lock);
    g_log += b, g_log += "\n";
    ReleaseSRWLockExclusive(&g_lock);
}
int Logged(const char* s) {
    AcquireSRWLockShared(&g_lock);
    int n = 0;
    for (size_t p = g_log.find(s); p != std::string::npos; p = g_log.find(s, p + 1)) ++n;
    ReleaseSRWLockShared(&g_lock);
    return n;
}

uint8_t* g_img = nullptr;
size_t g_size = 0;
uint8_t* Find(const char* pattern, const char* other = nullptr) {  // other: how another build of the game has it
    std::vector<int> p;
    for (const char* s = pattern; *s; s += s[2] ? 3 : 2) p.push_back(*s == '?' ? -1 : static_cast<int>(strtol(s, nullptr, 16)));
    uint8_t* hit = nullptr;
    int n = 0;
    for (size_t a = 0x1000; a + p.size() < g_size; ++a) {
        if (g_img[a] != p[0]) continue;
        size_t i = 1;
        while (i < p.size() && (p[i] < 0 || g_img[a + i] == p[i])) ++i;
        if (i == p.size()) hit = g_img + a, ++n;
    }
    if (!n && other) return Find(other);
    CHECK(n == 1, "found %d times: %s", n, pattern);
    return n == 1 ? hit : nullptr;
}
uint8_t* FunctionOf(uint8_t* p) {
    DWORD64 base = 0;
    const RUNTIME_FUNCTION* rf = p ? RtlLookupFunctionEntry(reinterpret_cast<DWORD64>(p), &base, nullptr) : nullptr;
    while (rf) {  // a function split in several pieces: back to the first one
        const uint8_t* ui = g_img + rf->UnwindData;
        if (!(ui[0] >> 3 & UNW_FLAG_CHAININFO)) return g_img + rf->BeginAddress;
        rf = reinterpret_cast<const RUNTIME_FUNCTION*>(ui + 4 + 2 * ((ui[2] + 1) & ~1));
    }
    CHECK(false, "no function");
    return nullptr;
}

template <class F> bool Runs(F f) {
    __try {
        f();
        return true;
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
        return false;
    }
}

struct Entry {
    uint64_t key;
    uint8_t* part;
};
constexpr int kParts = 5, kNames = 14;  // loops by name
#pragma warning(suppress : 4324)  // padded for its alignment
struct alignas(16) List {  // the list object with its owner, as far as the loops read them
    uint8_t parts[kParts][0x100] = {}, list[0x40] = {}, owner[0x200] = {};
    Entry entries[kParts] = {};
    void* vt[8] = {};
    List() {
        for (int i = 0; i < kParts; ++i) entries[i] = {static_cast<uint64_t>(i + 1), parts[i]};
        Put(list, 8, static_cast<void*>(owner)), Put(list, 0x10, static_cast<void*>(entries)), Put(list, 0x18, static_cast<uint64_t>(kParts)), Put(list, 0x20, static_cast<uint64_t>(kParts));
        for (auto& f : vt) f = reinterpret_cast<void*>(+[](uint8_t* o) { return o + 0x130; });
        Put(owner, 8, static_cast<void*>(vt));
        for (int i = 0; i < 4; ++i) Put(owner, 0x130 + 20u * static_cast<unsigned>(i), 1.0f);
    }
    template <class T> static void Put(uint8_t* p, size_t o, T v) { memcpy(p + o, &v, sizeof v); }
};
using Move = void (*)(void* list, void*, uint8_t* moved);
using Switch = void (*)(void* list, uint8_t on);
using Range = void (*)(void* list, int first, int count);
Move g_move;
Switch g_switch;
Range g_ready;

bool Unreadable(const void* p) {
    uint8_t b;
    SIZE_T got = 0;
    return !ReadProcessMemory(GetCurrentProcess(), p, &b, 1, &got);
}

// Each function marks the parts it reached: the position update clears +9 of a moved part, the switch writes +0, "get ready" writes +2.
void Run(int f, List& l) {
    if (f == 0) return g_move(l.list, nullptr, nullptr);
    if (f == 1) return l.owner[0] = 1, g_move(l.list, nullptr, nullptr);  // the owner kind whose loop reads +9 first
    if (f == 2) return g_switch(l.list, 2);
    g_ready(l.list, 0, kParts);
}
void Prepare(int f, List& l) {
    for (auto& p : l.parts) {
        memset(p, 0, sizeof p);
        if (f < 2) p[3] = p[9] = 1;
        if (f == 2) p[2] = 1;
    }
    l.owner[0] = l.list[0x28] = 0;
}
bool Reached(int f, const uint8_t* p) { return f < 2 ? p[9] == 0 : f == 2 ? p[0] == 2 : p[2] == 1; }


void Lists(bool guarded) {
    List l;
    for (int f = 0; f < 4; ++f) {
        Prepare(f, l);
        CHECK(Runs([&] { Run(f, l); }), "function %d crashed on a whole list", f);
        for (auto& p : l.parts) CHECK(Reached(f, p), "function %d did not reach a part of a whole list", f);
    }
    int tries = 0, crashed = 0;
    for (int f = 0; f < 4; ++f)
        for (int hole = 0; hole < kParts; ++hole)
            for (int kind = 0; kind < 4; ++kind) {
                const uint64_t good = reinterpret_cast<uint64_t>(l.parts[hole]);
                const uint64_t bad[] = {0, good ^ 1ull << 36, good ^ 1ull << 57, 8};  // null as in the crash, one wrong bit, no address, a number
                auto* const wrong = reinterpret_cast<uint8_t*>(bad[kind]);
                if (!Unreadable(wrong)) continue;
                ++tries;
                Prepare(f, l);
                l.entries[hole].part = wrong;
                const long before = gadgetlistguard::Skipped();
                const bool ok = Runs([&] { Run(f, l); });
                l.entries[hole].part = l.parts[hole];
                if (!guarded) {
                    crashed += !ok;
                    continue;
                }
                CHECK(ok && gadgetlistguard::Skipped() == before + 1, "function %d, entry %d, kind %d: %s, %ld skipped", f, hole, kind, ok ? "ran" : "crashed",
                      gadgetlistguard::Skipped() - before);
                for (int i = 0; i < kParts; ++i) CHECK(Reached(f, l.parts[i]) == (i != hole), "function %d, entry %d wrong: part %d", f, hole, i);
                if (f == 3) continue;  // the ones above are done with a part once it is reached
                CHECK(Runs([&] { Run(f, l); }) && Reached(f, l.parts[hole]), "function %d: the part was not reached by the next pass", f);
            }
    CHECK(tries >= 60, "only %d tries", tries);
    if (!guarded) CHECK(crashed == tries, "without the guard %d of %d crash", crashed, tries);
    printf("  the game's own loops, one part missing, %d tries: %s\n", tries, guarded ? "only that part is passed over, the next pass reaches it" : "each crashes (guard off)");
}

// Every guarded read, jumped into with a wrong part and known registers: it has to come out at the loop's step with all of them unchanged.
struct Jump {
    CONTEXT in{}, out{};
    uint8_t* stop = nullptr;
    bool crashed = false;
};
Jump* g_jump = nullptr;
DWORD g_jumpThread = 0;
[[noreturn]] void Done() { ExitThread(0); }
LONG CALLBACK JumpEnd(EXCEPTION_POINTERS* ep) {
    if (!g_jump || GetCurrentThreadId() != g_jumpThread) return EXCEPTION_CONTINUE_SEARCH;
    g_jump->out = *ep->ContextRecord;
    g_jump->crashed = ep->ExceptionRecord->ExceptionCode != EXCEPTION_BREAKPOINT || ep->ContextRecord->Rip != reinterpret_cast<uint64_t>(g_jump->stop);
    g_jump = nullptr;
    ep->ContextRecord->Rip = reinterpret_cast<uint64_t>(&Done);
    ep->ContextRecord->Rsp = (ep->ContextRecord->Rsp & ~15ull) - 8;
    return EXCEPTION_CONTINUE_EXECUTION;
}
DWORD WINAPI JumpThread(void* p) {
    auto* j = static_cast<Jump*>(p);
    alignas(16) static uint8_t stack[0x20000];
    CONTEXT c{};
    RtlCaptureContext(&c);
    auto* const tib = reinterpret_cast<NT_TIB*>(NtCurrentTeb());
    tib->StackBase = stack + sizeof stack, tib->StackLimit = stack;  // Windows looks for handlers only on the thread's own stack
    uint64_t* r = &c.Rax;
    for (int i = 0; i < 16; ++i) r[i] = 0x1111111111111111ull * static_cast<uint64_t>(i + 1);
    c.Rsp = reinterpret_cast<uint64_t>(stack + sizeof stack - 0x1000);
    for (int i = 0; i < 16; ++i) (&c.Xmm0)[i] = {static_cast<uint64_t>(i) * 77 + 1, i * 99 + 2};
    c.Rip = j->in.Rip;
    r[j->in.ContextFlags] = j->in.Rax;  // which register, and the wrong part
    j->in = c;
    g_jumpThread = GetCurrentThreadId();
    g_jump = j;
    RtlRestoreContext(&c, nullptr);
    return 1;
}
void Jumps() {
    const PVOID veh = AddVectoredExceptionHandler(0, &JumpEnd);  // after the guard
    int n = 0;
    for (int i = 0; i < gadgetlistguard::kLoopCount; ++i) {
        const auto& l = gadgetlistguard::kLoops[i];
        auto* const code = reinterpret_cast<uint8_t*>(gadgetlistguard::g_code[i]);
        if (!code) continue;  // the other build's form of it
        uint8_t* const next = code + l.next;
        CHECK(!memcmp(next, "\x48\x83\xC3\x10", 4) || !memcmp(next + 2, "\x48\x83\xC3\x10", 4) || !memcmp(next + 7, "\x48\x83\xC3\x10", 4) || !memcmp(next, "\x48\x83\xC4\x20\x5B\xC3", 6), "loop '%s' does not go on at its step", l.what);
        const uint8_t first = *next;
        for (const auto& r : l.read)
            for (const uint64_t wrong : {0ull, 0x0200012345678900ull, 0xFFFFFFFFFFFFull << 4}) {
                if (!r.at) continue;
                Jump j;
                j.stop = next;
                j.in.Rip = reinterpret_cast<uint64_t>(code + r.at);
                j.in.ContextFlags = l.part;
                j.in.Rax = wrong;
                *next = 0xCC;
                const HANDLE t = CreateThread(nullptr, 0, JumpThread, &j, 0, nullptr);
                CHECK(t && WaitForSingleObject(t, 10000) == WAIT_OBJECT_0, "loop '%s' did not come back", l.what);
                if (t) CloseHandle(t);
                *next = first;
                CHECK(!j.crashed && !memcmp(&j.in.Rax, &j.out.Rax, 16 * 8) && !memcmp(&j.in.Xmm0, &j.out.Xmm0, 16 * 16), "loop '%s', read +%d, part %llX: %s", l.what, r.field,
                      wrong, j.crashed ? "crashed" : "a register changed");
                ++n;
            }
    }
    RemoveVectoredExceptionHandler(veh);
    CHECK(n == 45, "only %d jumps", n);
    printf("  %d jumps into the loops: each goes on with the next entry, all registers kept\n", n);
}

// A wrong value in the register while the entry in memory is right: the loop gets the part, nothing is left out.
void Again() {
    List l;
    int n = 0;
    for (int i = 0; i < gadgetlistguard::kLoopCount; ++i)
        for (const auto& r : gadgetlistguard::kLoops[i].read) {
            if (!r.at || !gadgetlistguard::g_code[i]) continue;
            CONTEXT c{};
            c.Rip = gadgetlistguard::g_code[i] + r.at;
            c.Rbx = reinterpret_cast<uint64_t>(&l.entries[2]);
            const CONTEXT was = c;
            CHECK(gadgetlistguard::Skip(&c, r.field), "a null part was not taken");
            const bool one = i == gadgetlistguard::kOnePart;
            CHECK(one ? c.Rip == gadgetlistguard::g_code[i] + gadgetlistguard::kLoops[i].next
                      : c.Rip == was.Rip && (&c.Rax)[gadgetlistguard::kLoops[i].part] == reinterpret_cast<uint64_t>(l.parts[2]), "loop %d did not get the part", i);
            ++n;
        }
    CHECK(n == 15, "%d reads", n);
    printf("  a wrong register over a right entry: the loop goes on with the part, nothing is left out\n");
}

void NotOurs() {
    List l;
    Prepare(0, l);
    const long before = gadgetlistguard::Skipped();
    CHECK(!Runs([] { *reinterpret_cast<volatile uint8_t*>(3) = *reinterpret_cast<volatile uint8_t*>(3); }), "a null read elsewhere has to stay a crash");
    List::Put(l.list, 0x10, static_cast<void*>(nullptr));  // the list itself is broken, not a part
    CHECK(!Runs([&] { Run(0, l); }), "a list without its array has to stay a crash");
    CHECK(gadgetlistguard::Skipped() == before, "a fault that is not ours was counted");
    printf("  a broken list and faults elsewhere stay crashes\n");
}

void Threads() {
    const long before = gadgetlistguard::Skipped();
    std::atomic<int> bad{0};
    std::vector<std::thread> v;
    for (int i = 0; i < 8; ++i)
        v.emplace_back([&, i] {
            List l;
            for (int r = 0; r < 500; ++r) {
                Prepare(i % 4, l);
                l.entries[r % kParts].part = nullptr;
                if (!Runs([&] { Run(i % 4, l); })) ++bad;
                l.entries[r % kParts].part = l.parts[r % kParts];
            }
        });
    for (auto& t : v) t.join();
    // one list whose first part comes and goes while it is walked: after the first read the loop has its own copy of the pointer
    List shared;
    std::atomic<bool> stop{false};
    std::thread flip([&] {
        auto* const slot = reinterpret_cast<uint8_t* volatile*>(&shared.entries[0].part);
        while (!stop) *slot = nullptr, YieldProcessor(), *slot = shared.parts[0], YieldProcessor();
        *slot = shared.parts[0];
    });
    const auto all = [] { return gadgetlistguard::Skipped() + gadgetlistguard::ReadAgainOk(); };
    const long own = all();
    const ULONGLONG end = GetTickCount64() + 20000;
    while ((all() < own + 1000 || !gadgetlistguard::ReadAgainOk()) && GetTickCount64() < end)
        if (!Runs([&] { Run(0, shared); })) ++bad;
    stop = true;
    flip.join();
    const long n = all() - before;
    CHECK(!bad && n >= 5000 && gadgetlistguard::ReadAgainOk() > 0, "threads: %d crashed, %ld caught", bad.load(), n);
    printf("  8 threads and a part that comes and goes: %ld caught, %ld of them right when read again, %d crashed\n", n, gadgetlistguard::ReadAgainOk(), bad.load());
}

std::wstring Ini(const char* text) {
    wchar_t d[MAX_PATH];
    GetTempPathW(MAX_PATH, d);
    const std::wstring p = std::wstring(d) + L"gadgetlistguard_" + std::to_wstring(GetCurrentProcessId()) + L".ini";
    const HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    DWORD w;
    WriteFile(h, text, static_cast<DWORD>(strlen(text)), &w, nullptr);
    CloseHandle(h);
    return p;
}

// maps the dump at its section layout: in a dump a file offset is the address
bool Map(const char* path) {
    const HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    LARGE_INTEGER sz{};
    if (f == INVALID_HANDLE_VALUE || !GetFileSizeEx(f, &sz)) return false;
    g_size = static_cast<size_t>(sz.QuadPart);
    g_img = static_cast<uint8_t*>(VirtualAlloc(nullptr, g_size, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    DWORD got = 0;
    const bool ok = g_img && ReadFile(f, g_img, static_cast<DWORD>(g_size), &got, nullptr) && got == g_size;
    CloseHandle(f);
    return ok;
}

}  // namespace

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 2 || !Map(argv[1])) return printf("FAIL no dump\n"), 2;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(g_img + reinterpret_cast<const IMAGE_DOS_HEADER*>(g_img)->e_lfanew);
    const auto& pd = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
    RtlAddFunctionTable(reinterpret_cast<RUNTIME_FUNCTION*>(g_img + pd.VirtualAddress), pd.Size / sizeof(RUNTIME_FUNCTION),
                        reinterpret_cast<DWORD64>(g_img));  // so a crash in there reaches Runs()
    uint8_t* const move = Find("48 8B 7B 08 45 84 FF 74 06 80 7F 09 00 74 0A 80 7F 03 00", "48 8B 73 08 41 BA 01 00 00 00 41 3B FA 75 06 44 38 66 09");
    uint8_t* const sw = Find("48 8B 53 08 80 7A 04 00 75 21 44 8A C6 48 8B CF E8 ?? ?? ?? ??");
    uint8_t* const ready = Find("48 8B 53 08 80 7A 04 00 75 08 48 8B CE E8 ?? ?? ?? ?? FF C7 48 83 C3 10 3B FD", "48 8B 53 08 80 7A 04 00 75 14 80 7A 02 00 75 0E");
    uint8_t* const global = Find("48 8B 05 ?? ?? ?? ?? F3 0F 11 44 24 30 C6 44 24 21 00 48 85 C0", "48 8B 05 ?? ?? ?? ?? F3 44 0F 11 64 24 38 44 88 64 24 24 48 85 C0");  // a manager of the dumped process
    if (g_fail) return 1;
    int32_t rel;
    memcpy(&rel, global + 3, 4);
    memset(global + 7 + rel, 0, 8);
    g_move = reinterpret_cast<Move>(FunctionOf(move));
    g_switch = reinterpret_cast<Switch>(FunctionOf(sw));
    g_ready = reinterpret_cast<Range>(FunctionOf(ready) - (FunctionOf(ready)[0] == 0x48 ? 5 : 0));  // its early return is outside the unwind entry
    if (g_fail) return 1;

    gadgetlistguard::StartInfo si;
    si.log = &Log, si.base = reinterpret_cast<uintptr_t>(g_img);
    const std::wstring off = Ini("[General]\r\nGadgetListGuard = 0\r\n");
    si.iniPath = off.c_str();
    gadgetlistguard::Start(si);
    CHECK(!gadgetlistguard::Installed() && Logged("GADGETLISTGUARD: off ([General]"), "ini 0 installed it");
    Lists(false);
    const std::wstring on = Ini("[General]\r\n");
    si.iniPath = on.c_str();
    static std::atomic<long> told{0};
    si.onSkip = [](long n, const char*) { told = n; };
    {  // none of the code anywhere: off, with a line for each loop
        const uint32_t e = static_cast<uint32_t>(reinterpret_cast<const IMAGE_DOS_HEADER*>(g_img)->e_lfanew);
        std::vector<uint8_t> empty(0x2000);
        memcpy(empty.data(), g_img, std::min<size_t>(e + 0x400, 0x1000));
        auto* sec = IMAGE_FIRST_SECTION(reinterpret_cast<IMAGE_NT_HEADERS64*>(empty.data() + e));
        for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i) sec[i].VirtualAddress = 0x1000, sec[i].Misc.VirtualSize = 0x1000;
        gadgetlistguard::StartInfo none = si;
        none.base = reinterpret_cast<uintptr_t>(empty.data());
        gadgetlistguard::Start(none);
        CHECK(!gadgetlistguard::Installed() && Logged("off (none of its code patterns was found)") && Logged("is not guarded (code pattern not found)") == kNames,
              "a game without the code: installed");
    }
    LARGE_INTEGER q, a, b;
    QueryPerformanceFrequency(&q);
    QueryPerformanceCounter(&a);
    gadgetlistguard::Start(si);
    QueryPerformanceCounter(&b);
    CHECK(gadgetlistguard::Installed() && Logged("GADGETLISTGUARD: installed in 14 of 14 loops"), "not installed in all loops");
    printf("  installed in %.0f ms\n", 1e3 * static_cast<double>(b.QuadPart - a.QuadPart) / static_cast<double>(q.QuadPart));
    DeleteFileW(on.c_str());
    Lists(true);
    Jumps();
    Again();
    NotOurs();
    Threads();
    Sleep(200);
    const int lines = Logged("(so far ");
    CHECK(told > 0 && lines > 0 && lines < 40, "%d lines for %ld skips", lines, gadgetlistguard::Skipped());
    CHECK(Logged("GADGETLISTGUARD: proof ") == 10 && Logged("read again 0, past the cache 0") > 0 && Logged("entry 0 of 5 (room 5) in list") > 0 && Logged("of owner") == 10,
          "%d proof lines", Logged("GADGETLISTGUARD: proof "));
    printf("  %.420s\n", g_log.substr(g_log.find("GADGETLISTGUARD: proof 5")).c_str());
    printf("  %ld skips, %d log lines\n", gadgetlistguard::Skipped(), lines);
    if (g_fail) return printf("%s%d FAILED\n", g_log.substr(0, 3000).c_str(), g_fail.load()), 1;
    printf("ALL OK\n");
    return 0;
}
