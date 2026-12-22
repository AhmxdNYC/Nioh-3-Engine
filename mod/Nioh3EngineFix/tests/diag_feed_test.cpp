// diag_feed_test.cpp - the profilers' line into EngineFix's log (src/diag_feed.cpp, the real file) opens in either order: Publish runs on
// the loader's thread and LogReady on the worker, so the worker may come first. A Core whose only service is a fake Probe tool; no game.
//   build: cl /nologo /EHsc /std:c++17 /W4 /WX tests\diag_feed_test.cpp      run: diag_feed_test.exe publish | ready | race
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <thread>

#include "../src/diag_feed.cpp"

bool bkstats::CumWaitsMs(double*) { return false; }
bool bkstats::LastFrameWaitsMs(double*) { return false; }
bool bkstats::LastFrameDraws(uint32_t&) { return false; }
bool vfxstats::ReadSample(Sample&, bool) { return false; }
uint64_t vfxstats::EmitCalls() { return 0; }
bool vfxstats::SampleForPerfsnap(uint32_t&, uint32_t&, uint32_t&, uint32_t&, uint32_t&, uint64_t&, uint64_t&) { return false; }
void pj::GetStats(Stats&) {}
int psotool::HotGet(const char*) { return -1; }
bool psotool::HotSet(const char*, int, char*, size_t) { return false; }
bool mirrorhooks::ViewSource(uint64_t*) { return false; }

static const N3ProbeFeed* g_seen = nullptr;
static int32_t FeedSet(const N3ProbeFeed* f, const char*) {
    g_seen = f;
    return 1;
}
static const N3ProbeSink* NoSink() { return nullptr; }
static const N3ProbeApi g_probe = {N3_SVC_HDR(N3ProbeApi, N3_PROBE_VERSION), 0, 0, FeedSet, nullptr, nullptr, NoSink};
static const void* SvcGet(const char* name, uint32_t, uint32_t* size) {
    if (size) *size = sizeof g_probe;
    return strcmp(name, N3_PROBE_SVC) ? nullptr : &g_probe;
}

static char g_line[64];
static void Log(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    vsnprintf(g_line, sizeof g_line, fmt, a);
    va_end(a);
}

int main(int argc, char** argv) {
    const char* how = argc > 1 ? argv[1] : "";
    static Nioh3CoreApi core;
    core.version = NIOH3_CORE_API_VERSION, core.size = sizeof core, core.svc_get = SvcGet;
    diagfeed::Wiring w;
    w.log = Log;
    bool early = false;
    if (!strcmp(how, "publish")) {
        diagfeed::Publish(&core, w);
        early = g_seen && g_seen->log;  // the log file is not open yet
        diagfeed::LogReady();
    } else if (!strcmp(how, "ready")) {
        diagfeed::LogReady();
        diagfeed::Publish(&core, w);
    } else if (!strcmp(how, "race")) {
        std::atomic<int> at{0};
        std::thread t([&] {
            for (++at; at < 2;) {}
            diagfeed::LogReady();
        });
        for (++at; at < 2;) {}
        diagfeed::Publish(&core, w);
        t.join();
    } else {
        std::printf("usage: diag_feed_test publish | ready | race\n");
        return 2;
    }
    if (g_seen && g_seen->log) g_seen->log("hello");
    const bool ok = !early && !strcmp(g_line, "hello");
    std::printf("diag_feed_test %s: %s\n", how, ok ? "PASS" : early ? "FAIL (open before the log file is)" : "FAIL (a profiler's line never reaches the log)");
    return ok ? 0 : 1;
}
