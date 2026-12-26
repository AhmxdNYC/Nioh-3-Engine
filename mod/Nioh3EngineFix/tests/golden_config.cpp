// golden_config.cpp - test build of the module that hands its resolved settings to golden_host.exe --config (golden_ef.py).
// Linked with the module's own objects in place of the object that holds efconfig::Load(). When efconfig::Load moves out of ef_config.cpp,
// change the include below and CONFIG_OBJ in golden_ef.py; nothing else here depends on where it lives. Not shipped.
#include "../src/ef_config.cpp"
using efconfig::Config;

// what efconfig::Config holds + the settings each fix file owns (ef_features.h); golden_host.exe lists every field by name
struct GoldenConfig : Config, vrr::Settings, framewaits::Settings, fgopts::Settings, jobwakes::Settings, kidswaits::Settings,
                      presentwaits::Settings, loaderwaits::Settings, cpucaves::Settings, objopt::Settings, clothsolve::Settings, stagewait::Settings, replaycuts::Settings, latency::Settings, haptics::Settings,
                      wcmem::Settings, sprtiming::Settings, resetlog::Settings {
    explicit GoldenConfig(const Config& c)
        : Config(c), vrr::Settings(vrr::set), framewaits::Settings(framewaits::set), fgopts::Settings(fgopts::set),
          jobwakes::Settings(jobwakes::set), kidswaits::Settings(kidswaits::set), presentwaits::Settings(presentwaits::set),
          loaderwaits::Settings(loaderwaits::set), cpucaves::Settings(cpucaves::set), objopt::Settings(objopt::set), clothsolve::Settings(clothsolve::set), stagewait::Settings(stagewait::set), replaycuts::Settings(replaycuts::set),
          latency::Settings(latency::set), haptics::Settings(haptics::set),
          wcmem::Settings(wcmem::set), sprtiming::Settings(sprtiming::set), resetlog::Settings(resetlog::set) {}
};
static GoldenConfig g_efGoldenConfig{Config{}};
extern "C" __declspec(dllexport) const void* EfGoldenConfig() {
    const Config c = efconfig::Load();  // first: it fills the fixes' own settings too
    g_efGoldenConfig = GoldenConfig(c);
    return &g_efGoldenConfig;
}
