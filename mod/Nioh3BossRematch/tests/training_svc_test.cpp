// training_svc_test.cpp - what Boss Rematch does for each thing it asks of Training (boss_rematch/training_svc.h): Training there, no
// Training, no Core, and a Training older than the call. Also: no other way to Training is left in Boss Rematch. Run by build.bat.
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include "../../common/tool_bind.h"
static const Nioh3CoreApi* FakeCore();
#define N3ToolCore FakeCore
#include "../../boss_rematch/training_svc.h"
#undef N3ToolCore
static int g_n, g_bad;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static bool g_core = true;
static const N3TrainingSvc* g_svc;
static const void* SvcGet(const char* n, uint32_t min, uint32_t* size) {
    if (strcmp(n, N3_TRAINING_SVC) || !g_svc || g_svc->hdr.version < min) return nullptr;
    *size = g_svc->hdr.size;
    return g_svc;
}
static const Nioh3CoreApi* FakeCore() { static Nioh3CoreApi c; c.version = 4; c.size = sizeof c; c.svc_get = SvcGet; return g_core ? &c : nullptr; }
static int g_phase, g_waves, g_calls;
static uint32_t g_pend, g_open;
static float g_yaw;
static const N3TrainingSvc kFull = {N3_SVC_HDR(N3TrainingSvc, N3_TRAINING_SVC_VERSION), [] { return 1; }, [](int p) { g_phase = p; ++g_calls; },
    [] { return 1; }, [](uint32_t m) { g_pend = m; ++g_calls; }, [](uint32_t m) { g_open = m; ++g_calls; }, []() -> uint32_t { return 0x3513; },
    [](int p) { g_waves = p; ++g_calls; }, [] { ++g_calls; return 7; }, [](uint32_t m) { ++g_calls; return (int)m; },
    [](float, float, float, float yaw, uint32_t chr) { g_yaw = yaw; ++g_calls; return (int)chr; }};
static const float kAt[4] = {1, 2, 3, 4};
// the newer calls only (the roster pair is older than them)
static bool NoneOfTheNew() {
    const int before = g_calls;
    BrNativeGatePending(5); BrNativeGateOpened(5); BrWavesFight(1);
    return !BrNativeRosterPending() && BrNativeGateMission() == 0 && !BrGateFightAgainThere() && BrGateFightAgain() == 0 && !BrTrainHereThere() &&
           BrTrainHere(5) == 0 && !BrFieldArriveThere() && BrFieldArrive(kAt, 9) == 0 && g_calls == before;
}
int main() {
    // Training off or not installed; no Core
    CHECK(NoneOfTheNew() && !BrRosterPending()); BrNativePhase(1); CHECK(g_calls == 0);
    g_svc = &kFull; g_core = false; CHECK(NoneOfTheNew() && !BrRosterPending()); BrNativePhase(1); CHECK(g_calls == 0); g_core = true;
    // Training there
    CHECK(BrRosterPending() && BrNativeRosterPending() && BrNativeGateMission() == 0x3513);
    BrNativePhase(2); BrNativeGatePending(11); BrNativeGateOpened(12); BrWavesFight(2);
    CHECK(g_phase == 2 && g_pend == 11 && g_open == 12 && g_waves == 2 && g_calls == 4);
    CHECK(BrGateFightAgainThere() && BrGateFightAgain() == 7 && BrTrainHereThere() && BrTrainHere(123) == 123);
    CHECK(BrFieldArriveThere() && BrFieldArrive(kAt, 9) == 9 && g_yaw == 4.f);
    // a Training whose table ends after the roster pair
    static N3TrainingSvc old = kFull; old.hdr.version = 1; old.hdr.size = (uint32_t)offsetof(N3TrainingSvc, native_roster_pending);
    g_svc = &old; CHECK(NoneOfTheNew() && BrRosterPending());
    // no other link: no lookup of Training's DLL or of one of its exports by name
    int files = 0;
    for (const auto& e : std::filesystem::recursive_directory_iterator("../boss_rematch")) {
        const std::string x = e.path().extension().string();
        if (x != ".cpp" && x != ".h" && x != ".inc") continue;
        std::ifstream f(e.path(), std::ios::binary); std::stringstream ss; ss << f.rdbuf(); const std::string t = ss.str(); ++files;
        const bool clean = t.find("\"Nioh3Training_") == std::string::npos && t.find("TrainingExport(") == std::string::npos &&
                           t.find("TrainingModule(") == std::string::npos && t.find("N3ModW(L\"Nioh3Training\")") == std::string::npos;
        if (!clean) printf("  a direct Training link in %s\n", e.path().string().c_str());
        CHECK(clean);
    }
    CHECK(files > 10);
    printf("training_svc_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
