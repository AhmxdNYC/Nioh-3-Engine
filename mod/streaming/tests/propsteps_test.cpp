// propsteps_test.cpp - which step makes a prop late (propsteps.h), over made-up objects, requests and a loader in this process' memory:
// every step, a loading screen, a prop far away, one taken back, the places of the second list, the length of the lines, and what
// it costs. No game.
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
#include "../propsteps.h"

using namespace propsteps;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

static uint64_t g_reads = 0;
static bool Copy(void* d, const void* s, size_t n) {  // guarded as in the DLL (loadwin.h)
    __try {
        memcpy(d, s, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
static const auto kRd = [](uintptr_t a, auto& v) { ++g_reads; return a > 0x10000 && Copy(&v, (const void*)a, sizeof v); };

struct Prop {
    alignas(16) uint8_t object[0x200] = {}, request[0x90] = {};
    Prop(uint32_t id, uint64_t kind) {
        *(uint64_t*)(object + kObjRequest) = (uint64_t)request;
        *(uint32_t*)(object + kObjId) = id;
        *(uint64_t*)request = kind;
        State(3);
    }
    void State(uint8_t s) { object[kObjState] = s; }
    void Stage(int32_t a, int32_t b) { *(int32_t*)(request + 8) = a; *(int32_t*)(request + 12) = b; }
    uintptr_t at() const { return (uintptr_t)object; }
};
struct Loader {
    uint8_t b[0x260] = {};
    std::vector<uint64_t> v;
    void Set(const std::vector<Prop*>& p, uint64_t line, uint64_t fresh) {
        v.clear();
        for (Prop* x : p) { v.push_back((uint64_t)x->request); v.push_back(0); }
        *(uint64_t*)(b + kLdPlaces) = (uint64_t)v.data();
        *(uint64_t*)(b + kLdPlaces + 8) = (uint64_t)(v.data() + v.size());
        *(uint64_t*)(b + kLdLine) = line;
        *(uint64_t*)(b + kLdLineNew) = fresh;
    }
};
static double Ns(LARGE_INTEGER a, LARGE_INTEGER b) {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    return (double)(b.QuadPart - a.QuadPart) * 1e9 / f.QuadPart;
}

int main() {
    // ---- step ----
    const auto st = [](int32_t a, int32_t b) { return (uint64_t)(uint32_t)b << 32 | (uint32_t)a; };
    CHECK(StepOf(3, true, st(0, 0)) == kStart && StepOf(3, true, st(-1, 0)) == kLine && StepOf(3, true, st(-1, 0x28)) == kFiles);
    CHECK(StepOf(3, true, st(-1, 0x29)) == kFiner && StepOf(3, true, st(-1, 0x2A)) == kDetail && StepOf(3, true, st(-1, -1)) == kStage);
    CHECK(StepOf(4, false, 0) == kStage && StepOf(3, false, 0) == -1 && StepOf(3, true, st(-1, 7)) == -1);
    const float eye[3] = {0, 0, 0};
    CHECK(Gap(eye, {0, 3000, 4000, 1000}) == 4000.0f && Gap(eye, {10, 0, 0, 1000}) == 0.0f);

    auto tr = std::make_unique<Tracker>();
    uint32_t now = 0xFFFFF000u, came = 0, gone = 0, lastMs = 0;  // over the clock's wrap as well
    Seen seen;
    const auto run = [&](uint32_t ms) {
        for (uint32_t i = 0; i < ms; i += 50) {
            now += 50;
            tr->Look(seen, now, 50, kRd, [&](bool, uint32_t a) { ++came; lastMs = a; }, [&] { ++gone; });
        }
    };
    const auto window = [&] { const Window w = tr->Close(); tr->Next(); return w; };
    const Place close{0, 0, 2000, 0}, away{0, 0, 50000, 0};

    // ---- one prop 20 m away, through every step ----
    Prop a(1, 0xAAAA);
    CHECK(tr->Ask(a.at(), 1, close, true, now));
    a.Stage(0, 0); run(100);
    a.Stage(-1, 0); run(3000);
    a.Stage(-1, 0x28); run(2000);
    a.Stage(-1, 0x29); run(500);
    a.Stage(-1, 0x2A); run(400);
    a.Stage(-1, -1); run(50);
    a.State(4); run(300);
    CHECK(came == 0 && gone == 0);  // state 4 is on its way, not given up
    a.State(5); run(50);
    CHECK(came == 1 && gone == 0 && lastMs == 6400);
    Window w = window();
    CHECK(w.came == 1 && w.late == 1 && w.missing == 0 && w.Late() && w.worstMs == 6350 && w.worstStep == kLine && w.worstGap == 2000.0f);
    CHECK(w.stepMs[kStart] == 100 && w.stepMs[kLine] == 3000 && w.stepMs[kFiles] == 2000 && w.stepMs[kFiner] == 500 && w.stepMs[kDetail] == 400 && w.stepMs[kStage] == 350);

    // ---- the same wait far away, or behind a loading screen: not late ----
    Prop b(2, 0xAAAA);
    b.Stage(-1, 0x28);
    tr->Ask(b.at(), 2, away, false, now);
    run(5000);
    b.State(5); run(50);
    w = window();
    CHECK(w.came == 1 && !w.Late());
    Prop c(3, 0xAAAA);
    c.Stage(-1, 0);
    tr->Ask(c.at(), 3, close, true, now);
    seen.loading = true; run(8000);
    seen.loading = false; run(500);
    c.State(5); run(50);
    w = window();
    CHECK(w.came == 1 && !w.Late() && w.loadingMs == 8000 && w.loadCame == 0);
    Prop d(4, 0xAAAA);
    d.Stage(-1, 0x28);
    tr->Ask(d.at(), 4, close, true, now);
    seen.loading = true; run(4000);
    d.State(5); run(50);
    seen.loading = false;
    w = window();
    CHECK(!w.Late() && w.loadCame == 1 && w.loadStepMs[kFiles] == 4000);

    // ---- walked up to: asked for 500 m away, late only from 100 m on ----
    Prop e(5, 0xAAAA);
    e.Stage(-1, 0);
    tr->Ask(e.at(), 5, away, false, now);
    run(10000);
    seen.eye[2] = 45000.0f;
    run(2000);
    w = window();
    CHECK(w.came == 0 && w.late == 0 && w.missing == 1 && w.Late() && w.lateMs == 2000 && w.stepMs[kLine] == 12000);
    e.State(5); run(50);
    w = window();
    CHECK(w.late == 1 && w.missing == 0 && w.lateMs == 2000);
    seen.eye[2] = 0;

    // ---- taken back, freed, another object in its place ----
    gone = 0;
    Prop f(6, 0xAAAA), g(7, 0xAAAA);
    tr->Ask(f.at(), 6, away, false, now);
    f.State(0); run(200);
    CHECK(gone == 0);
    run(100);
    CHECK(gone == 1);
    tr->Ask(g.at(), 99, away, false, now);
    run(50);
    CHECK(gone == 2);
    void* page = VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    tr->Ask((uintptr_t)page, 0, away, false, now);
    VirtualFree(page, 0, MEM_RELEASE);
    run(50);
    CHECK(gone == 3);
    Prop h(8, 0xAAAA);
    *(uint64_t*)(h.object + kObjRequest) = 0x12345;  // an unreadable request: followed on, no step
    tr->Ask(h.at(), 8, away, false, now);
    run(500);
    CHECK(gone == 3);
    h.State(5); run(50);
    window();

    // ---- the places: 10 taken, 9 props and something else; then only 4 ----
    Loader ld;
    std::vector<std::unique_ptr<Prop>> p;
    std::vector<Prop*> q;
    for (int i = 0; i < 10; ++i) {
        p.push_back(std::make_unique<Prop>(100 + i, i == 9 ? 0xBBBBull : 0xAAAAull));
        p.back()->Stage(-1, i < 6 ? 0x28 : 0x2A);
        q.push_back(p.back().get());
    }
    ld.Set(q, 300, 12);
    seen.loader = (uintptr_t)ld.b;
    seen.filesFull = true;
    seen.pagesToRead = 640;
    run(1000);
    q.resize(4);
    ld.Set(q, 0, 0);
    seen.filesFull = false;
    run(1000);
    *(uint64_t*)(ld.b + kLdPlaces + 8) = 5;  // torn: end before begin
    run(100);
    w = window();
    CHECK(w.fullMs == 1000 && w.bothMs == 1000 && w.filesFullMs == 1000 && w.peakLine == 312 && w.peakPlaces == 10);
    CHECK(w.placeMs[kFiles] == 6000 && w.placeMs[kDetail] == 3000 && w.otherMs == 1000 && w.pagesMs == 640000);
    char line[400];
    PlacesLine(line, sizeof line, w);
    CHECK(std::string(line) == "PropPlaces: full 1.0 of 2 s (peak 10, line 312), files full 1.0, both 1.0; when full: new 0.0 files 6.0 finer 0.0 detail 3.0 "
                               "done 0.0 other 1.0, 640 pages to read");
    std::printf("%s\n", line);
    CHECK(OthersLine(line, sizeof line, w, 0xB000) && std::string(line) == "PropOthers: places, longest stay, steps: BBB 0.5 1.0 s -1/42");
    std::printf("%s\n", line);
    CHECK(!OthersLine(line, sizeof line, Window(), 0));

    // ---- with more places (propplaces.h), 10 taken is not full ----
    q.clear();
    for (auto& x : p) q.push_back(x.get());
    ld.Set(q, 300, 0);
    seen.places = 24;
    run(1000);
    w = window();
    CHECK(w.fullMs == 0 && w.peakPlaces == 10);
    seen.places = 10;
    run(1000);
    w = window();
    CHECK(w.fullMs == 1000);

    // ---- the lines fit what a report keeps, with the largest numbers too ----
    Window m;
    m.ms = m.loadingMs = m.fullMs = m.filesFullMs = m.bothMs = 30050;
    m.came = m.loadCame = 4000; m.late = 300; m.missing = 99; m.worstMs = 119950; m.worstGap = 9999; m.worstStep = kDetail; m.lateMs = m.lateBehindMs = 399ull * 99900;
    for (int i = 0; i < kSteps; ++i) { m.stepMs[i] = 399ull * 19900; m.loadStepMs[i] = 4000ull * 19900; m.placeMs[i] = 30050ull * 10; }
    m.peakLine = 4000; m.peakPlaces = 25; m.otherMs = 30050ull * 10; m.pagesMs = 30050ull * 4096;
    for (int i = 0; i < 3; ++i) m.others[i] = {0x143BF5AA0ull + i * 8, 30050ull * 32, ~0ull << 32 | 0x80000000u, 99999950u};
    CHECK(OthersLine(line, sizeof line, m, 0x140000000ull) && strlen(line) <= kLineMax);
    std::printf("%zu: %s\n", strlen(line), line);
    void (*const lines[3])(char*, size_t, const Window&) = {StepsLine, PlacesLine, LoadingLine};
    for (const auto make : lines) {
        make(line, sizeof line, m);
        std::printf("%zu: %s\n", strlen(line), line);
        CHECK(strlen(line) <= kLineMax);
    }
    StepsLine(line, sizeof line, Window());  // nothing at all: no division by zero
    CHECK(strstr(line, "0 late") && !strstr(line, "nan") && !strstr(line, "inf"));

    // ---- full: Ask says so, and everything comes out again ----
    tr = std::make_unique<Tracker>();
    std::vector<std::unique_ptr<Prop>> many;
    for (int i = 0; i < 4200; ++i) {
        many.push_back(std::make_unique<Prop>(i, 0xAAAA));
        many.back()->Stage(-1, 0);
    }
    seen = Seen();
    ld.Set({p[0].get(), p[1].get(), p[2].get(), p[3].get(), p[4].get(), p[5].get(), p[6].get(), p[7].get(), p[8].get(), p[9].get()}, 300, 0);
    seen.loader = (uintptr_t)ld.b;
    LARGE_INTEGER t0, t1;
    const auto look = [&](const char* what) {
        QueryPerformanceCounter(&t0);
        run(50 * 200);
        QueryPerformanceCounter(&t1);
        const double us = Ns(t0, t1) / 200 / 1000;
        std::printf("cost: one look with %s %.1f us, 20 looks a second = %.4f %% of a core\n", what, us, us * 20 / 1e6 * 100);
        return us;
    };
    CHECK(look("no prop on its way") < 500);
    int in = 0;
    QueryPerformanceCounter(&t0);
    for (int i = 0; i < 300; ++i) in += tr->Ask(many[i]->at(), i, close, true, now);
    QueryPerformanceCounter(&t1);
    const double ask = Ns(t0, t1) / 300;
    std::printf("cost: one request %.0f ns on the game's thread; 3305 in 30 s = %.4f ms per second\n", ask, ask * 3305 / 30 / 1e6);
    CHECK(in == 300 && ask < 2000);
    CHECK(look("300 props on their way") < 2000);
    for (int i = 300; i < 4200; ++i) in += tr->Ask(many[i]->at(), i, close, true, now);
    CHECK(in > 3000 && in <= kSlots);
    look("4000 props on their way");
    came = 0;
    for (auto& x : many) x->State(5);
    run(50);
    CHECK((int)came == in);

    std::printf(g_fail ? "propsteps_test: %d FAILED\n" : "propsteps_test: OK\n", g_fail);
    return g_fail ? 1 : 0;
}
