// uinodeguard_harness.cpp - UiNodeGuard offline test (../src/uinodeguard.cpp). Not a game test.
//   uinodeguard_harness.exe <Nioh3.dump.exe>
// Runs the game's own layout walks (found in the dump by their bytes) on layouts built here, with null and unreadable children in them.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <atomic>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "../src/uinodeguard.h"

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
bool Logged(const char* s) {
    AcquireSRWLockShared(&g_lock);
    const bool r = g_log.find(s) != std::string::npos;
    ReleaseSRWLockShared(&g_lock);
    return r;
}

// A node as the walks see it: vtable, the child array object at +18h (its own vtable, count +20h, data +30h), size class +144h.
struct Node {
    uint8_t b[0x200] = {};
    std::vector<void*> kids;
    int updated = 0, first = 0, asked = 0;  // which walk reached it
    template <class T> T& At(size_t o) { return *reinterpret_cast<T*>(b + o); }
};
void* g_vt[0x80];
void* g_avt[0x10];
void Update(Node* n, void*, float) { ++n->updated; }           // vtable +190h
void First(Node* n, void*, uint8_t) { ++n->first; }             // vtable +198h
void Asked(Node* n, void*, uint8_t) { ++n->asked; }             // vtable +8, called by the walks that put a question to every piece
uint32_t Count(uint8_t* a) { return *reinterpret_cast<uint32_t*>(a + 0x20); }
void* AtFn(uint8_t* a, uint32_t i) { return *reinterpret_cast<uint8_t**>(a + 0x30) + 8ull * i; }

void Init(Node* n) {
    n->At<void*>(0) = g_vt;
    n->At<void*>(0x18) = g_avt;
    n->At<float>(0xF4) = n->At<float>(0xF8) = 1.0f;
}
void Link(Node* n) {
    n->At<uint64_t>(0x38) = n->kids.size();
    n->At<void*>(0x48) = n->kids.data();
}

uint8_t* g_img = nullptr;
size_t g_size = 0;
uint8_t* Find(const std::vector<int>& p, int want = 1, std::vector<uint8_t*>* all = nullptr) {
    uint8_t* hit = nullptr;
    int n = 0;
    for (size_t a = 0x1000; a + p.size() < g_size; ++a) {
        if (g_img[a] != p[0]) continue;
        size_t i = 1;
        while (i < p.size() && (p[i] < 0 || g_img[a + i] == p[i])) ++i;
        if (i != p.size()) continue;
        hit = g_img + a, ++n;
        if (all) all->push_back(hit);
    }
    CHECK(n == want, "a function was found %d times, not %d", n, want);
    return n == want ? hit : nullptr;
}

using UpdateWalk = void (*)(Node*, void*, float);
using FirstWalk = void (*)(Node*, void*, uint8_t);
using Step = void (*)(void*, float);
using Layout = void (*)(void* task, void* a2, void*, void*, void*, void*, void*, float);
UpdateWalk g_update;
FirstWalk g_first;
Step g_step;
std::vector<void*> g_ask;  // those walks: each is the vtable +0 of its nodes, and goes down through it
Layout g_layout;

template <class F> bool Runs(F f) {
    __try {
        f();
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

struct Tree {  // root -> 10 groups -> 1 number -> 6 digits, like the damage number layout
    std::vector<Node> all;
    Tree() : all(1 + 10 + 10 + 60) {
        for (auto& n : all) Init(&n);
        for (int g = 0; g < 10; ++g) {
            Node& gr = all[1 + g];
            Node& nu = all[11 + g];
            all[0].kids.push_back(&gr);
            gr.kids.push_back(&nu);
            for (int d = 0; d < 6; ++d) nu.kids.push_back(&all[21 + 6 * g + d]);
        }
        for (auto& n : all) Link(&n);
    }
    void Clear() {
        for (auto& n : all) n.updated = n.first = n.asked = 0;
    }
};

// the callee-saved registers have to come back right after a skipped piece: the compiler keeps these in them
template <class F> bool Keeps(F f) {
    volatile uint64_t seed = 0x1122334455667788;
    uint64_t a = seed + 1, b = seed * 3, c = seed ^ 5, d = seed - 7, e = seed << 1, g = seed >> 3;
    double x = static_cast<double>(seed) * 1.5, y = static_cast<double>(seed) + 0.25;
    for (int i = 0; i < 3; ++i) {
        f();
        a += 1, b ^= a, c += b, d ^= c, e += d, g ^= e, x += 1.0, y *= 1.0;
    }
    uint64_t a2 = seed + 1, b2 = seed * 3, c2 = seed ^ 5, d2 = seed - 7, e2 = seed << 1, g2 = seed >> 3;
    for (int i = 0; i < 3; ++i) a2 += 1, b2 ^= a2, c2 += b2, d2 ^= c2, e2 += d2, g2 ^= e2;
    return a == a2 && b == b2 && c == c2 && d == d2 && e == e2 && g == g2 && x == static_cast<double>(seed) * 1.5 + 3 && y == static_cast<double>(seed) + 0.25;
}

bool Unreadable(const void* p) {
    uint8_t b;
    SIZE_T got = 0;
    return !ReadProcessMemory(GetCurrentProcess(), p, &b, 1, &got);
}

void Walk(int walk, Tree& t) {
    Node* const root = &t.all[0];
    if (walk == 0) return g_update(root, nullptr, 0.016f);
    if (walk == 1) return g_first(root, nullptr, 1);
    g_vt[0] = g_ask[static_cast<size_t>(walk) - 2];
    const auto ask = reinterpret_cast<bool (*)(Node*, void*, uint8_t)>(g_vt[0]);
    CHECK(ask(root, nullptr, 0), "the question ended early");
}
int Reached(int walk, const Node& n) { return walk == 0 ? n.updated : walk == 1 ? n.first : n.asked; }

void Walks(bool guarded) {
    Tree t;
    const int walks = 2 + static_cast<int>(g_ask.size());
    for (int w = 0; w < walks; ++w) {
        int all = 0;
        t.Clear();
        CHECK(Runs([&] { Walk(w, t); }), "walk %d: a whole layout crashed", w);
        for (auto& n : t.all) all += Reached(w, n) == 1;
        CHECK(all == 81, "walk %d, a whole layout: %d of 81 pieces", w, all);
    }
    // every child pointer in turn is wrong: null as on 24 Dec, one bit (36 as on 4 Dec, 57), no address at all, a small number
    int tries = 0, crashed = 0;
    for (auto& p : t.all)
        for (size_t k = 0; k < p.kids.size(); ++k)
            for (int kind = 0; kind < 5; ++kind)
                for (int walk = 0; walk < walks; ++walk) {
                    void* const was = p.kids[k];
                    const uint64_t good = reinterpret_cast<uint64_t>(was);
                    const uint64_t bad[] = {0, good ^ 1ull << 36, good ^ 1ull << 57, 0xFEEEFEEEFEEEFEEE, 8};
                    void* const wrong = reinterpret_cast<void*>(bad[kind]);
                    if (!Unreadable(wrong)) continue;
                    ++tries;
                    t.Clear();
                    const long before = uinodeguard::Skipped();
                    p.kids[k] = wrong;
                    bool kept = true;
                    const bool ok = Runs([&] { kept = Keeps([&] { Walk(walk, t); }); });
                    p.kids[k] = was;
                    if (!guarded) {
                        crashed += !ok;
                        continue;
                    }
                    CHECK(ok && kept, "walk %d, kind %d: %s", walk, kind, ok ? "a register was lost" : "crashed");
                    CHECK(uinodeguard::Skipped() - before == 3, "walk %d, kind %d: %ld skipped", walk, kind, uinodeguard::Skipped() - before);
                    // exactly the pieces under the wrong pointer are missing
                    std::vector<Node*> under{static_cast<Node*>(was)};
                    for (size_t i = 0; i < under.size(); ++i)
                        for (void* c : under[i]->kids) under.push_back(static_cast<Node*>(c));
                    for (auto& n : t.all) {
                        bool hidden = false;
                        for (Node* u : under) hidden |= u == &n;
                        if (Reached(walk, n) != (hidden ? 0 : 3)) CHECK(false, "walk %d, kind %d: a piece ran %d times", walk, kind, Reached(walk, n));
                    }
                }
    CHECK(tries > 80 * 4 * walks, "only %d tries", tries);
    if (!guarded) CHECK(crashed == tries, "without the guard %d of %d wrong pointers crash", crashed, tries);
    printf("  80 child pointers wrong in turn (null, one bit, no address), %d walks, %d tries: %s\n", walks, tries,
           guarded ? "each time only that piece was left out" : "the game's code crashes on each (guard off)");
}

// The caller of both walks with its own animation list (+248h / +278h) and the root pointer (+358h).
void Whole() {
    Tree t;
    static void* avt2[8];
    avt2[4] = reinterpret_cast<void*>(+[](uint8_t* a) { ++*reinterpret_cast<uint32_t*>(a + 0x60); });  // vtable +20h of an animation
    alignas(16) static uint8_t anim[4][0x80];
    void* list[4];
    for (int i = 0; i < 4; ++i) *reinterpret_cast<void**>(anim[i]) = avt2, list[i] = anim[i];
    std::vector<uint8_t> ui(0x400), task(0x200);
    auto put = [](std::vector<uint8_t>& v, size_t o, auto x) { memcpy(&v[o], &x, sizeof x); };
    put(ui, 0x248, static_cast<void*>(g_avt));
    put(ui, 0x268, static_cast<uint64_t>(4));
    put(ui, 0x278, static_cast<void*>(list));
    put(ui, 0x358, static_cast<void*>(&t.all[0]));
    put(task, 0x10, static_cast<void*>(ui.data()));
    auto run = [&] { return Runs([&] { g_layout(task.data(), nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, 0.016f); }); };
    auto ran = [&](int i) { return *reinterpret_cast<uint32_t*>(anim[i] + 0x60); };
    CHECK(run() && t.all[80].updated == 1 && t.all[80].first == 1 && ran(3) == 1, "the whole update of a layout");
    long before = uinodeguard::Skipped();
    list[2] = nullptr;
    CHECK(run() && uinodeguard::Skipped() == before + 1 && ran(1) == 2 && ran(2) == 1 && ran(3) == 2 && t.all[80].updated == 2, "a null animation in the list");
    list[2] = anim[2];
    before = uinodeguard::Skipped();
    put(ui, 0x358, static_cast<void*>(nullptr));
    CHECK(run() && uinodeguard::Skipped() == before + 2 && ran(3) == 3, "a null root");
    before = uinodeguard::Skipped();
    CHECK(Keeps([&] { g_step(nullptr, 0.016f); }) && uinodeguard::Skipped() == before + 3, "a null animation step");
    printf("  the whole update of a layout: a null animation, a null root and a null step are left out\n");
}

void NotOurs() {
    Tree t;
    const long before = uinodeguard::Skipped();
    std::vector<uint64_t> junk(0x80, 0x0123456789ABCDEF);  // readable, but no node
    t.all[1].kids[0] = junk.data();
    CHECK(!Runs([&] { g_update(&t.all[0], nullptr, 0.016f); }), "a pointer to something readable that is no node has to stay a crash");
    CHECK(!Runs([] { *reinterpret_cast<volatile int*>(0x144) = *reinterpret_cast<volatile int*>(0x144); }), "a null read elsewhere has to stay a crash");
    CHECK(uinodeguard::Skipped() == before, "a fault that is not ours was counted");
    printf("  a pointer to readable memory that is no piece, and faults elsewhere, stay crashes\n");
}

void Threads() {
    const long before = uinodeguard::Skipped();
    std::atomic<int> bad{0};
    std::vector<std::thread> v;
    for (int i = 0; i < 8; ++i)
        v.emplace_back([&, i] {
            Tree t;
            Node& p = t.all[1 + i];
            for (int r = 0; r < 500; ++r) {
                void* const was = p.kids[0];
                p.kids[0] = nullptr;
                if (!Runs([&] { g_update(&t.all[0], nullptr, 0.016f); g_first(&t.all[0], nullptr, 1); })) ++bad;
                p.kids[0] = was;
            }
        });
    // one layout whose child pointer comes and goes while it is walked
    Tree shared;
    std::atomic<bool> stop{false};
    std::thread flip([&] {
        void* const was = shared.all[5].kids[0];
        auto* slot = reinterpret_cast<void* volatile*>(&shared.all[5].kids[0]);
        while (!stop) *slot = nullptr, YieldProcessor(), *slot = was, YieldProcessor();
        *slot = was;
    });
    for (auto& x : v) x.join();
    const long own = uinodeguard::Skipped();
    const ULONGLONG end = GetTickCount64() + 20000;
    while (uinodeguard::Skipped() < own + 2000 && GetTickCount64() < end)
        if (!Runs([&] { g_update(&shared.all[0], nullptr, 0.016f); g_first(&shared.all[0], nullptr, 1); })) ++bad;
    stop = true;
    flip.join();
    const long n = uinodeguard::Skipped() - before;
    CHECK(!bad && n >= 10000, "threads: %d crashed, %ld skipped", bad.load(), n);
    printf("  8 threads and a child pointer that comes and goes: %ld skipped, %d crashed\n", n, bad.load());
}

std::wstring Ini(const char* text) {
    wchar_t d[MAX_PATH];
    GetTempPathW(MAX_PATH, d);
    const std::wstring p = std::wstring(d) + L"uinodeguard_" + std::to_wstring(GetCurrentProcessId()) + L".ini";
    const HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    DWORD w;
    WriteFile(h, text, static_cast<DWORD>(strlen(text)), &w, nullptr);
    CloseHandle(h);
    return p;
}

}  // namespace

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 2) return 2;
    const HANDLE f = CreateFileA(argv[1], GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    LARGE_INTEGER sz{};
    if (f == INVALID_HANDLE_VALUE || !GetFileSizeEx(f, &sz)) return printf("FAIL cannot open %s\n", argv[1]), 2;
    g_size = static_cast<size_t>(sz.QuadPart);
    g_img = static_cast<uint8_t*>(VirtualAlloc(nullptr, g_size, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    DWORD got = 0;
    if (!g_img || !ReadFile(f, g_img, static_cast<DWORD>(g_size), &got, nullptr) || got != g_size) return printf("FAIL cannot read it\n"), 2;
    CloseHandle(f);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(g_img + reinterpret_cast<const IMAGE_DOS_HEADER*>(g_img)->e_lfanew);
    const auto& pd = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
    RtlAddFunctionTable(reinterpret_cast<RUNTIME_FUNCTION*>(g_img + pd.VirtualAddress), pd.Size / sizeof(RUNTIME_FUNCTION),
                        reinterpret_cast<DWORD64>(g_img));  // so a crash in there reaches Runs()
    g_vt[0x190 / 8] = reinterpret_cast<void*>(&Update);
    g_vt[0x198 / 8] = reinterpret_cast<void*>(&First);
    g_avt[1] = reinterpret_cast<void*>(&AtFn);
    g_avt[3] = reinterpret_cast<void*>(&Count);
    g_update = reinterpret_cast<UpdateWalk>(Find({0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x70, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x50, 0x0F, 0x29, 0x70, 0xE8, 0x48, 0x8B, 0xD9, 0x8B, 0x89, 0x44, 0x01}));
    g_first = reinterpret_cast<FirstWalk>(Find({0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x68, 0x10, 0x48, 0x89, 0x70, 0x18, 0x48, 0x89, 0x78, 0x20, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0xD9, 0x0F, 0x29, 0x70, 0xE8, 0x8B, 0x89, 0x44, 0x01}));
    g_step = reinterpret_cast<Step>(Find({0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x68, 0x10, 0x48, 0x89, 0x70, 0x18, 0x57, 0x48, 0x81, 0xEC, 0x80, 0, 0, 0, 0x0F, 0x29, 0x70, 0xE8, 0x48, 0x8B, 0xD9, 0x8B, 0x49, 0x30}));
    uint8_t* loop = Find({0x48, 0x63, 0xDE, 0x48, 0x8B, 0x0C, 0xD9, 0x48, 0x8B, 0x11, 0xFF, 0x52, 0x20, 0x48, 0x8B, 0x8D, 0x78, 0x02, 0, 0, 0x0F, 0x28, 0xCE, 0x48, 0x8B, 0x0C, 0xD9, 0xE8, -1, -1, -1, -1, 0xFF, 0xC6});
    std::vector<uint8_t*> asks;
    Find({0x48, 0x8B, 0x4B, 0x48, 0x45, 0x8A, 0xC6, 0x48, 0x63, 0xD7, 0x48, 0x8B, 0x0C, 0xD1, 0x48, 0x8B, 0xD5, 0x4C, 0x8B, 0x09, 0x41, 0xFF, 0x11, 0x84, 0xC0, 0x74, 0x0B}, 3, &asks);
    if (g_fail) return 1;
    DWORD64 base = 0;
    for (uint8_t* p : asks) g_ask.push_back(g_img + RtlLookupFunctionEntry(reinterpret_cast<DWORD64>(p), &base, nullptr)->BeginAddress);
    g_vt[1] = reinterpret_cast<void*>(&Asked);
    const RUNTIME_FUNCTION* rf = RtlLookupFunctionEntry(reinterpret_cast<DWORD64>(loop), &base, nullptr);
    if (!rf) return printf("FAIL no function around the animation list\n"), 1;
    g_layout = reinterpret_cast<Layout>(g_img + rf->BeginAddress);

    uinodeguard::StartInfo si;
    si.log = &Log, si.base = reinterpret_cast<uintptr_t>(g_img);
    const std::wstring off = Ini("[General]\r\nUiNodeGuard = 0\r\n");
    si.iniPath = off.c_str();
    uinodeguard::Start(si);
    CHECK(!uinodeguard::Installed() && Logged("UINODEGUARD: off"), "ini 0 installed it");
    Walks(false);
    const std::wstring on = Ini("[General]\r\n");
    si.iniPath = on.c_str();
    static std::atomic<long> told{0};
    si.onSkip = [](long n, const char*) { told = n; };
    uinodeguard::Start(si);
    CHECK(uinodeguard::Installed() && Logged("UINODEGUARD: installed"), "not installed");
    DeleteFileW(on.c_str());
    Walks(true);
    Whole();
    NotOurs();
    Threads();
    LARGE_INTEGER q, a, b;
    QueryPerformanceFrequency(&q);
    QueryPerformanceCounter(&a);
    for (int i = 0; i < 5000; ++i) g_update(nullptr, nullptr, 0.016f);
    QueryPerformanceCounter(&b);
    printf("  one skipped piece costs %.1f us\n", 1e6 * static_cast<double>(b.QuadPart - a.QuadPart) / static_cast<double>(q.QuadPart) / 5000);
    Sleep(200);
    CHECK(told > 0 && Logged("left out for this frame"), "the skip was not reported");
    if (g_fail) return printf("%d FAILED\n", g_fail.load()), 1;
    printf("ALL OK\n");
    return 0;
}
