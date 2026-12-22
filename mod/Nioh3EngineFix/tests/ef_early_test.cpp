// ef_early_test.cpp - Engine Fix's early start (src/ef_early.cpp, the real file) on a worker that is ahead of Nioh3Mod_Init: PL is
// refused when Diagnostics' profiler reads the PSO map ([Profiler] GPUProf = 2 / FrameCap). A Core whose only service is a fake Probe
// tool; no game.
//   build: cl /nologo /EHsc /std:c++17 /W4 /WX tests\ef_early_test.cpp
#include <cstdio>
#include <cstring>

#include "../src/ef_early.cpp"
#include "../../perf/psocfg.h"

static N3ProbeSink g_sink = {N3_SVC_HDR(N3ProbeSink, N3_PROBE_SINK_VERSION)};
static const N3ProbeSink* Sink() { return &g_sink; }
static const N3ProbeApi g_probe = {N3_SVC_HDR(N3ProbeApi, N3_PROBE_VERSION), 0, 0, nullptr, nullptr, nullptr, Sink};
static const void* SvcGet(const char* name, uint32_t, uint32_t* size) {
    if (size) *size = sizeof g_probe;
    return strcmp(name, N3_PROBE_SVC) ? nullptr : &g_probe;
}
static const Nioh3CoreApi* g_core = nullptr;
const Nioh3CoreApi* efctx::Core() { return g_core; }
void efrt::Log(const char*, ...) {}

static bool g_refused;
void pj::Start(const StartInfo& i) { g_refused = psocfg::Cfg{}.PlConflict(i.shaderSwap, diag::PsoMap()) != nullptr; }  // psojournal.cpp's question
bool pj::Wanted(const wchar_t*, bool) { return true; }
void pj::OnDevice(void*) {}
bool psotool::ShaderSwapOn() { return false; }
void psotool::Start(const StartInfo&) {}
void gimerge::Start(const StartInfo&) {}

static bool Refused(const Nioh3CoreApi* core, int psoMap) {
    g_core = core;
    g_sink.pso_map = psoMap;
    diag::g_sink = &diag::kNone;  // Nioh3Mod_Init has not run
    efearly::Start({});
    return g_refused;
}

int main() {
    static Nioh3CoreApi core;
    core.version = NIOH3_CORE_API_VERSION, core.size = sizeof core, core.svc_get = SvcGet;
    const bool ok = Refused(&core, 1) && !Refused(&core, 0) && !Refused(nullptr, 1);
    std::printf("ef_early_test: %s\n", ok ? "PASS" : "FAIL (PL = 1 stays on while a profiler reads the PSO map, or is refused without one)");
    return ok ? 0 : 1;
}
