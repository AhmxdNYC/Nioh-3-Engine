// Offline test of sections.h: order, a part that faults, one that hangs, removal, all threads busy, several readers at once. Build: build.bat.
#include "../src/sections.h"
#include <cstdio>
#include <string>
static int fails = 0;
#define CHECK(x) do { if (!(x)) { ++fails; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

static HANDLE g_let = nullptr;
static uint32_t Echo(void* ctx, char* o, uint32_t cap, uint32_t flags) { return (uint32_t)snprintf(o, cap, "%s%s", (const char*)ctx, flags & N3RP_WRITE_CRASH ? "!" : ""); }
static uint32_t Fault(void*, char* o, uint32_t cap, uint32_t) { snprintf(o, cap, "half"); return *(volatile int*)nullptr; }
#pragma warning(disable : 4717)
static __declspec(noinline) int Deep(int n) { volatile char pad[2048]; pad[0] = (char)n; return Deep(n + 1) + pad[0]; }
static uint32_t Overflow(void*, char*, uint32_t, uint32_t) { return (uint32_t)Deep(0); }
static uint32_t Hang(void*, char* o, uint32_t cap, uint32_t) { WaitForSingleObject(g_let, INFINITE); return (uint32_t)snprintf(o, cap, "late"); }
static uint32_t Liar(void*, char* o, uint32_t cap, uint32_t) { memset(o, 'x', cap); return 0xFFFFFFFFu; }

static int32_t Add(int32_t order, const char* owner, const char* title, N3RpWriteFn w, const char* text = "") {
    const N3ReportSection s = {sizeof s, order, owner, title, w, const_cast<char*>(text)};
    return sections::Add(&s);
}
static std::string All(uint32_t flags = 0) {
    std::string r;
    sections::Each(flags, [&](const N3ReportSection& s, sections::Ran ran, const char* text, uint32_t n, DWORD) {
        static const char* const k[] = {"", "-", "FAULT", "LONG", "NOTHREAD"};
        r += std::string(s.title) + "=" + (ran == sections::Ran::Text ? std::string(text, n) : k[(int)ran]) + " ";
    });
    return r;
}

int main() {
    g_let = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    CHECK(All().empty());
    CHECK(Add(1, "A", "early", Echo, "x") > 0 && All() == "early=NOTHREAD ");  // before Start: said, not lost silently
    sections::Start();
    CHECK(sections::Start());
    CHECK(All(N3RP_WRITE_CRASH) == "early=x! ");
    N3ReportSection bad = {sizeof bad, 0, nullptr, "t", Echo, nullptr};
    CHECK(!sections::Add(nullptr) && !sections::Add(&bad));
    const int32_t b = Add(20, "B", "b2", Echo, "2"), a = Add(20, "A", "a1", Echo, "1"), b3 = Add(20, "B", "b3", Echo, "3"), f = Add(10, "Z", "f", Fault);
    CHECK(b > 0 && a > 0 && b3 > 0 && f > 0 && b != b3);
    CHECK(All() == "early=x f=FAULT a1=1 b2=2 b3=3 ");
    CHECK(All() == All());  // a fault costs its own part only, every time
    sections::Remove(f);
    sections::Remove(f);  // twice: nothing
    sections::Remove(0);
    sections::Remove(12345);
    const int32_t f2 = Add(10, "Z", "f2", Overflow);  // the slot again, with another handle
    CHECK(f2 != f);
    sections::Remove(f);
    CHECK(All() == "early=x f2=FAULT a1=1 b2=2 b3=3 " && All() == "early=x f2=FAULT a1=1 b2=2 b3=3 ");
    sections::Remove(f2);
    const int32_t l = Add(10, "Z", "liar", Liar);
    CHECK(All().size() > sections::kText);
    sections::Remove(l);
    // a part that hangs: the next ones are written by other threads; when all hang, it says so; once they come back all is well
    const int32_t h = Add(15, "H", "h", Hang);
    const DWORD t0 = GetTickCount();
    CHECK(All(N3RP_WRITE_CRASH) == "early=x! h=LONG a1=1! b2=2! b3=3! ");
    CHECK(GetTickCount() - t0 < sections::kCrashMs + 500);
    for (int i = 1; i < sections::kWorkers; ++i) All(N3RP_WRITE_CRASH);
    CHECK(All(N3RP_WRITE_CRASH) == "early=NOTHREAD h=NOTHREAD a1=NOTHREAD b2=NOTHREAD b3=NOTHREAD ");
    // Remove waits for a callback that is still inside
    static volatile LONG gone = 0;
    HANDLE rm = CreateThread(nullptr, 0, [](LPVOID p) -> DWORD { sections::Remove((int32_t)(intptr_t)p); InterlockedExchange(&gone, 1); return 0; }, (void*)(intptr_t)h, 0, nullptr);
    Sleep(100);
    CHECK(!gone);
    SetEvent(g_let);
    WaitForSingleObject(rm, INFINITE);
    CloseHandle(rm);
    CHECK(gone);
    Sleep(50);
    CHECK(All() == "early=x a1=1 b2=2 b3=3 ");
    // several readers at once: nobody sees another one's text
    static volatile LONG mixed = 0;
    HANDLE th[3];
    static const char* const word[3] = {"first", "second", "third"};
    for (int i = 0; i < 3; ++i)
        th[i] = CreateThread(nullptr, 0, [](LPVOID p) -> DWORD {
            for (int k = 0; k < 3000; ++k)
                sections::Run(Echo, p, 0, 5000, [&](sections::Ran ran, const char* text, uint32_t, DWORD) {
                    if (ran != sections::Ran::Text || strcmp(text, (const char*)p)) InterlockedIncrement(&mixed);
                });
            return 0;
        }, const_cast<char*>(word[i]), 0, nullptr);
    WaitForMultipleObjects(3, th, TRUE, INFINITE);
    for (HANDLE t : th) CloseHandle(t);
    CHECK(mixed == 0);
    int more = 0;
    while (Add(50, "M", "m", Echo, "m") > 0) ++more;
    CHECK(more == sections::kMax - 4);
    printf(fails ? "sections_test: %d FAILED\n" : "sections_test: ok\n", fails);
    return fails != 0;
}
