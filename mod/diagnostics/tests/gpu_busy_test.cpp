// Is the graphics card the limit? The watching of the card (common/gpu_busy.h) against a stand-in for the game's queue. No game, no graphics card.
#include <algorithm>
#include <cmath>
#include <cstdio>
#define NOMINMAX
#include "../../common/gpu_busy.h"
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

// A stand-in for the game's graphics queue, for the real watching thread of common/gpu_busy.h: a signal is done g_card(now) ms later.
namespace fake {
struct Obj { void** vt; };
double Ms() { LARGE_INTEGER t, f; QueryPerformanceCounter(&t); QueryPerformanceFrequency(&f); return 1e3 * (double)t.QuadPart / (double)f.QuadPart; }
double (*volatile g_card)(double) = nullptr;
double g_doneAt = 0; UINT64 g_value = 0;
extern Obj device, fence;
ULONG STDMETHODCALLTYPE Ref(void*) { return 1; }
HRESULT STDMETHODCALLTYPE GetDevice(void*, REFIID, void** out) { *out = &device; return S_OK; }
HRESULT STDMETHODCALLTYPE CreateFence(void*, UINT64, D3D12_FENCE_FLAGS, REFIID, void** out) { *out = &fence; g_value = 0; g_doneAt = 0; return S_OK; }
volatile LONG g_pause = 0, g_calls = 0;  // 1 = the thread is stopped for 1 ms inside every second Signal, after the card has got it
HRESULT STDMETHODCALLTYPE Signal(void*, void*, UINT64 v) {
    const double now = Ms();
    g_value = v; g_doneAt = now + g_card(now);
    if (g_pause && InterlockedIncrement(&g_calls) % 2) while (Ms() < now + 1) {}
    return S_OK;
}
UINT64 STDMETHODCALLTYPE Completed(void*) { return Ms() >= g_doneAt ? g_value : g_value - 1; }
void* qv[24] = {}; void* dv[48] = {}; void* fv[16] = {};
Obj queue{qv}, device{dv}, fence{fv};
double Full(double now) { return 15 - std::fmod(now, 12.0); }                              // 3 to 15 ms behind, never a gap
double SlowIdle(double now) { return 0.15 + std::fmod(now, 0.25); }                        // idle, needs 0.15 to 0.4 ms for an answer
double SlowHalf(double now) { const double t = std::fmod(now, 12.0); return std::max(8 - t, 0.15); }  // the same card, working two thirds
double Half(double now) { const double t = std::fmod(now, 12.0); return t < 6 ? 6 - t : 0; }  // a quick card, working half the time
void Init() {
    for (void** v : {qv, dv, fv}) v[1] = v[2] = (void*)&Ref;
    qv[7] = (void*)&GetDevice; qv[14] = (void*)&Signal; dv[36] = (void*)&CreateFence; fv[8] = (void*)&Completed;
}
gpubusy::Reading Watch(double (*card)(double), DWORD ms, gpubusy::Reading* skipped = nullptr) {  // what is counted in `ms`
    g_card = card;
    if (skipped) Sleep(1500);  // the looks before the change are out of the way
    const auto a = gpubusy::Now(); Sleep(ms); const auto b = gpubusy::Now();
    return {b.busy - a.busy, b.watched - a.watched};
}

// One look with a made-up clock: every step takes a little, and one step is where the thread is stopped.
struct Look {
    double answer, pause; int at;  // us the card needs, us of the stop, the step it comes before
    double now = 0, sent = -1; int steps = 0;
    void Step(double us) { if (steps++ == at) now += pause; now += us; }
    double Us() { Step(0.05); const double t = now; Step(0.05); return t; }
    bool Signal() { Step(1); sent = now; Step(1); return true; }
    bool Done() { Step(0.1); const bool d = now >= sent + answer; Step(0.1); return d; }
    void Spin() { Step(1); }
    void Wait(double us) { Step(us + 100); }
};
}  // namespace fake

int main() {
    {   // switched on in the middle of a heavy fight: the card has no gap, so there is no short answer to learn from
        fake::Init(); fake::g_card = &fake::Full;
        gpubusy::Watch(50); gpubusy::OnPresent(&fake::queue);
        gpubusy::Reading skip;
        const auto full = fake::Watch(&fake::Full, 4000);
        printf("gpu busy: full card from the start: %llu of %llu looks busy after 4 s\n", full.busy, full.watched);
        CHECK(full.watched >= 20 && full.busy >= gpubusy::kCard * full.watched && !gpubusy::Unsure());
        fake::g_pause = 1;  // stopped right behind the signal: an answer that came meanwhile is not a quick one
        const auto idle = fake::Watch(&fake::SlowIdle, 2000, &skip);  // a slow answer alone is no work
        CHECK(!idle.watched);
        const auto part = fake::Watch(&fake::SlowHalf, 2000, &skip);  // with gaps, but no telling how long they are: not known
        CHECK(!part.watched && fake::g_calls > 20);
        fake::g_pause = 0;
        const auto half = fake::Watch(&fake::Half, 3000, &skip);  // from the first short answer on: counted as ever
        printf("gpu busy: half busy: %llu of %llu\n", half.busy, half.watched);
        CHECK(half.watched >= 40 && half.busy > 0.3 * half.watched && half.busy < 0.7 * half.watched);
        gpubusy::Watch(0);
    }
    {   // the thread is stopped before every single step of a look: no answer comes out too short, no verdict wrong, and none of the looks
        // with a stop that long is kept only because the card was busy
        int looks = 0, dropped = 0;
        for (const bool known : {true, false}) for (const double longest : {60.0, 300.0})
            for (const double answer : {0.0, 5.0, 40.0, 90.0, 150.0, 400.0, 1500.0, 2500.0, 3100.0, 9000.0})
                for (const double pause : {0.0, 30.0, 150.0, 700.0, 5000.0, 20000.0}) for (int at = 0;; ++at) {
                    fake::Look io{answer, pause, at};
                    const gpubusy::Seen s = gpubusy::LookOnce(io, longest, known, 1000);
                    if (at >= io.steps) break;
                    ++looks; dropped += !s.counts;
                    CHECK(s.us < 0 || s.us >= answer);
                    CHECK(!s.late || answer > 2000);
                    CHECK(pause || s.counts || (known && std::fabs(answer - longest) < 10));  // nobody stopped it: it counts
                    if (!s.counts) continue;
                    if (known) CHECK((s.us < 0 || s.us > longest) == (answer > longest));
                    else CHECK(s.late == (answer > 2000 + 500) || (answer > 2000 && answer < 3000));
                }
        CHECK(looks > 10000 && dropped > 100 && dropped < looks);
        // stopped for 5 ms right behind the signal: gone, whether the card was busy or not
        for (const double answer : {5.0, 9000.0}) for (const bool known : {true, false}) { fake::Look io{answer, 5000, 3}; CHECK(!gpubusy::LookOnce(io, 60, known, 1000).counts); }
    }
    {   // nearly all late = counted, one in ten not = not
        gpubusy::Sure s; int n = 0; for (int i = 0; i < 200; ++i) n += s.Add(true); CHECK(n == 151);
        for (int i = 0; i < 3; ++i) CHECK(s.Add(false));
        CHECK(!s.Add(false)); s = {}; for (int i = 0; i < 1000; ++i) CHECK(!s.Add(i % 10 != 0));
    }
    {   // the limit itself: from 93 % on, not up to 87 %, between the two not clear
        using gpubusy::Judge; using gpubusy::Limit;
        CHECK(Judge(0.95) == Limit::Card && Judge(0.90) == Limit::Unclear && Judge(0.82) == Limit::NotCard && Judge(-1) == Limit::Unknown);
    }
    {   // the counter: too few looks = unknown
        using gpubusy::Share;
        CHECK(Share({0, 0}, {5, 7}, 8) == -1 && Share({5, 10}, {5, 10}, 8) == -1 && Share({9, 10}, {5, 200}, 8) == -1);
        CHECK(std::fabs(Share({10, 10}, {105, 110}, 8) - 0.95) < 1e-9 && Share({5, 10}, {5, 110}, 8) == 0);
    }
    {   // what "at once" means is learned from the shortest answer
        gpubusy::AtOnce a; double t = 1000;
        CHECK(!a.Known() && a.Limit() == 300);
        a.Add(-1, t); a.Add(250, t); CHECK(!a.Known());
        a.Add(7, t); CHECK(a.Known() && a.Limit() == 60);  // a fast card: as before
        for (int i = 0; i < 149; ++i) a.Add(-1, t += 1);
        CHECK(a.Known());
        for (int i = 0; i < 152; ++i) a.Add(90, t += 1);  // slower from now on (saving power): found out within 5 minutes
        CHECK(a.Known() && a.Floor() == 90 && a.Limit() == 300);
        for (int i = 0; i < 301; ++i) a.Add(-1, t += 1);  // no answer for 5 minutes: not known any more
        CHECK(!a.Known());
        a.Add(20, t); CHECK(a.Known() && a.Limit() == 160);
        a.Add(-1, t + 4000); CHECK(!a.Known());  // paused for long: anew
        gpubusy::AtOnce slow; for (int i = 0; i < 6000; ++i) { slow.Add(150 + i % 90, 0.02 * i); CHECK(!slow.Known()); }  // an idle card this slow: never counted
    }
    if (!g_fail) printf("gpu busy: full, half and idle cards told apart, no answer without data PASS\n");
    return g_fail != 0;
}
