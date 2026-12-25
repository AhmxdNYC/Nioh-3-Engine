// vrr_floor_harness.cpp - offline test of [VRR] Tier120Floor in caveFps (src/caves.asm, GitHub #98). Not a game test.
#include <cstdint>
#include <cstdio>
#include <cstring>
extern "C" {
uint32_t CallFps(void* g, uint32_t tier);
uint32_t CallHold(void* entry);
uint32_t CallTick();
uint32_t CallTickGate();
void TickClobber();
void StubGetter();
uint32_t g_stubAl = 0;
extern void (*tick_fn)();
extern void (*tick_getter)();
extern uint64_t vrr_rawNs;
extern uint32_t tick_on, tick_passes, tick_off;
uint32_t CallFpsOvr(void* g, uint32_t tier, uint32_t g620);
extern uint32_t vrr_teArm, vrr_ovrFrames, vrr_ovrVal, vrr_teFrames, vrr_clampFrames;
extern uint64_t vrr_clampLostNs;
extern uint32_t vrr_hold60;
extern float vrr_hsK;  // GH #159 HitStopFix drain scale
extern uint64_t vrr_minNs[3], vrr_maxNs[3], vrr_pNear, vrr_floorNs, vrr_floorHoldNs, vrr_floorProbeNs;
extern uint32_t vrr_enable, vrr_tier, vrr_capCur, vrr_arm[3], vrr_cap[3], vrr_fpsOut, vrr_floorOn, vrr_floorEnters;
// caves.asm externs not used by caveFps
void L1Wait() {} void W6Wait() {} void MWWait() {} void MWComplete() {} void WgWake() {} void WgSleep() {} void VstLevel() {}
void GfWait() {} void DsQpc() {} void RDWait() {} void RDComplete() {} void FwpRound() {} void HvPace() {}
void AWWait() {} void AWComplete() {} void SRJWait() {} void PdsBackoff() {}
}
static uint8_t G[0x800];
static uint32_t nearPage[4];
static uint64_t now = 1000000000ull;
static uint32_t g_mode = 0;  // what the game hands to SetFrameMode after P1
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { ++fails; printf("FAIL " __VA_ARGS__); printf("\n"); } } while (0)
static void Frame(double fps, uint32_t tier = 120) {
    now += (uint64_t)(1e9 / fps);
    memcpy(G + 0x7D8, &now, 8);
    g_mode = CallFps(G, tier);
}
static void FrameOvr(double fps, uint32_t tier, uint32_t g620) {
    now += (uint64_t)(1e9 / fps);
    memcpy(G + 0x7D8, &now, 8);
    CallFpsOvr(G, tier, g620);
}
// The engine's step fps: the field P1 replaces the write of. The runner reads its offset from patches.json (0x614 up to v2.02, 0x61C since 3.00.01).
static uint32_t StepFps() { uint32_t v; memcpy(&v, G + STEP_FPS_OFF, 4); return v; }
static void Setup(int floorFps) {
    const int tiers[3] = {30, 60, 120}, mins[3] = {20, 24, 48};
    for (int i = 0; i < 3; ++i) {
        vrr_arm[i] = 1; vrr_cap[i] = tiers[i];
        vrr_minNs[i] = 1000000000ull / tiers[i]; vrr_maxNs[i] = 1000000000ull / mins[i];
    }
    vrr_pNear = (uint64_t)(uintptr_t)nearPage;
    vrr_enable = 1;
    vrr_floorNs = floorFps ? 1000000000ull / floorFps : 0;
    vrr_floorHoldNs = 2000000000ull;
    vrr_floorProbeNs = 30000000000ull;
    vrr_floorOn = 0; vrr_floorEnters = 0;
    Frame(120);  // primes vrr_prev
}
int main() {
    // 1. off: 68 fps in the 120 tier stays VRR 120 (step fps = 68, cap 120)
    Setup(0);
    for (int i = 0; i < 68 * 5; ++i) Frame(68);
    CHECK(vrr_floorOn == 0 && vrr_tier == 120 && vrr_capCur == 120 && StepFps() == 68, "off: on=%u tier=%u cap=%u stepfps=%u", vrr_floorOn, vrr_tier, vrr_capCur, StepFps());
    CHECK(g_mode == 120, "off: the game keeps its 120 mode (%u)", g_mode);
    // 2. floor 90: 68 fps -> after ~2 s acts as the 60 tier
    Setup(90);
    for (int i = 0; i < 68; ++i) Frame(68);
    CHECK(vrr_floorOn == 0 && vrr_tier == 120, "1 s below floor must not switch yet");
    for (int i = 0; i < 80; ++i) Frame(68);
    CHECK(vrr_floorOn == 1 && vrr_floorEnters == 1, "2 s below floor switches (on=%u enters=%u)", vrr_floorOn, vrr_floorEnters);
    for (int i = 0; i < 10; ++i) Frame(60);
    CHECK(vrr_tier == 60 && vrr_capCur == 60 && StepFps() == 60 && nearPage[0] == 2 && nearPage[1] == 1,
          "floor mode = 60 tier: tier=%u cap=%u stepfps=%u t120=%u t60=%u", vrr_tier, vrr_capCur, StepFps(), nearPage[0], nearPage[1]);
    CHECK(g_mode == 60, "floor mode: the game must leave its half-rate 120 mode too (%u)", g_mode);
    // 3. probe after 30 s: back to 120 for re-measure
    for (int i = 0; i < 60 * 31; ++i) Frame(60);
    CHECK(vrr_floorEnters >= 1, "probe");
    Setup(90);
    while (!vrr_floorOn) Frame(68);
    int n = 0;
    while (vrr_floorOn && n < 60 * 40) { Frame(60); ++n; }
    CHECK(n >= 60 * 30 - 2 && n <= 60 * 30 + 2, "probe after 30 s in floor mode (left after %d frames at 60)", n);
    Frame(110);
    CHECK(vrr_floorOn == 0 && vrr_tier == 120 && vrr_capCur == 120, "probe at 110 fps runs the 120 tier");
    for (int i = 0; i < 600; ++i) Frame(110);
    CHECK(vrr_floorEnters == 1 && vrr_tier == 120, "110 fps after the probe stays 120 (enters=%u)", vrr_floorEnters);
    // 4. fast PC: 110 fps with dips never switches
    Setup(90);
    for (int i = 0; i < 6000; ++i) Frame(i % 10 == 0 ? 70 : 110);
    CHECK(vrr_floorEnters == 0, "110 fps with 10%% dips must not switch (enters=%u)", vrr_floorEnters);
    // 5. 60 tier unaffected by the floor
    Setup(90);
    for (int i = 0; i < 600; ++i) Frame(50, 60);
    CHECK(vrr_floorEnters == 0 && vrr_tier == 60 && StepFps() == 50, "60 tier untouched (stepfps=%u)", StepFps());
    // 6. HoldWindowFix (P10, GitHub #98): a notice aged by caveHold expires after 31 ages (> 0x1E) in real time
    //    ~0.5 s at any fps while armed; stock frames add 1 per walk (30-frame window, the game's own behaviour)
    {
        auto life = [](double fps, uint32_t tier) {
            uint8_t entry[0x28] = {};
            int frames = 0;
            for (;;) {
                Frame(fps, tier);
                ++frames;
                uint32_t c = CallHold(entry);
                if (c == 0xFFFFFFFFu) return -1.0;
                memcpy(entry + 0x20, &c, 4);
                if ((int)c > 0x1E) break;
                if (frames > 10000) return -2.0;
            }
            return frames / fps;
        };
        const double rates[] = {60, 75, 95, 105, 112, 120};
        for (double f : rates) {
            Setup(0);
            double t = life(f, 120);
            CHECK(t >= 0.49 && t <= 0.54, "hold window at %.0f fps armed = %.3f s (want ~0.5)", f, t);
        }
        // below 60 fps: min(ticks,1) keeps the stock frame window (never shorter than stock; regression-pc #112892)
        const double low[] = {30, 48};
        for (double f : low) {
            Setup(0);
            double t = life(f, 120);
            CHECK(t >= 31.0 / f - 0.001 && t <= 31.0 / f + 0.001, "hold window at %.0f fps armed = %.3f s (want stock %.3f)", f, t, 31.0 / f);
        }
        Setup(0);
        vrr_enable = 0;  // stock: +1 per walk
        double t = life(120, 120);
        CHECK(t > 0.25 && t < 0.27, "stock hold window at 120 = %.3f s (31 frames)", t);
        Setup(0);
        double sum = 0;
        for (int i = 0; i < 1120; ++i) { Frame(112); sum += vrr_hold60; }
        CHECK(sum >= 599 && sum <= 601, "60 Hz hold ticks over 10 s at 112 fps = %.0f", sum);
    }
    // 7. GH #155: the game's time effect sets G[620] = tier/2 (60 in the 120 tier). Off: stock (fixed 1/120 s steps = slow
    //    motion at 67 fps), counted. TimeEffectArm: real-time dt kept. Events (30) and the 60 tier's override stay stock.
    {
        Setup(0);
        vrr_teArm = 0; vrr_ovrFrames = 0; vrr_teFrames = 0; vrr_ovrVal = 0;
        for (int i = 0; i < 10; ++i) FrameOvr(67, 120, 60);
        CHECK(StepFps() == 120 && vrr_fpsOut == 0 && vrr_ovrFrames == 10 && vrr_ovrVal == 60 && vrr_teFrames == 0,
              "time effect, arm off: stock stepfps=%u out=%u ovr=%u val=%u te=%u", StepFps(), vrr_fpsOut, vrr_ovrFrames, vrr_ovrVal, vrr_teFrames);
        vrr_teArm = 1;
        for (int i = 0; i < 10; ++i) FrameOvr(67, 120, 60);
        CHECK(StepFps() == 67 && vrr_fpsOut == 67 && vrr_ovrFrames == 20 && vrr_teFrames == 10 && vrr_capCur == 120,
              "time effect, arm on: real-time stepfps=%u out=%u ovr=%u te=%u cap=%u", StepFps(), vrr_fpsOut, vrr_ovrFrames, vrr_teFrames, vrr_capCur);
        FrameOvr(67, 120, 30);
        CHECK(StepFps() == 120 && vrr_fpsOut == 0 && vrr_teFrames == 10 && vrr_ovrVal == 30, "event (30) in the 120 tier stays stock (stepfps=%u)", StepFps());
        for (int i = 0; i < 5; ++i) FrameOvr(50, 60, 30);
        CHECK(StepFps() == 60 && vrr_fpsOut == 0 && vrr_teFrames == 10, "60 tier override stays stock with arm on (stepfps=%u)", StepFps());
        for (int i = 0; i < 5; ++i) Frame(67);
        CHECK(StepFps() == 67 && vrr_teFrames == 10 && vrr_ovrFrames == 26, "no override: armed as before (stepfps=%u ovr=%u)", StepFps(), vrr_ovrFrames);
        vrr_teArm = 0;
        // clamp counter: a 30 fps frame in the 120 tier is clamped to 48 fps (33.3 - 20.8 ms lost)
        vrr_clampFrames = 0; vrr_clampLostNs = 0;
        Frame(67);
        Frame(30);
        CHECK(vrr_clampFrames == 1 && vrr_clampLostNs > 12400000ull && vrr_clampLostNs < 12600000ull && StepFps() == 48,
              "clamp count %u lost %llu ns stepfps=%u", vrr_clampFrames, (unsigned long long)vrr_clampLostNs, StepFps());
    }
    // 8. regression #127782: Tier120Floor engaged + TimeEffectArm: effect frames keep the 120 tier (P9 120/60 = 2 half-rate
    //    step), real-time dt, and the floor state is untouched; the next normal frame is back in floor mode (60 tier).
    {
        Setup(90);
        for (int i = 0; i < 160; ++i) Frame(68);
        CHECK(vrr_floorOn == 1 && vrr_tier == 60, "floor engaged before the effect (on=%u tier=%u)", vrr_floorOn, vrr_tier);
        vrr_teArm = 1; vrr_teFrames = 0;
        for (int i = 0; i < 10; ++i) FrameOvr(67, 120, 60);
        CHECK(vrr_tier == 120 && vrr_fpsOut == 67 && StepFps() == 67 && vrr_capCur == 120 && vrr_floorOn == 1 && vrr_teFrames == 10,
              "floor + effect: tier=%u out=%u stepfps=%u cap=%u on=%u te=%u", vrr_tier, vrr_fpsOut, StepFps(), vrr_capCur, vrr_floorOn, vrr_teFrames);
        Frame(60);
        CHECK(vrr_tier == 60 && vrr_floorOn == 1 && StepFps() == 60, "after the effect: floor mode again (tier=%u stepfps=%u)", vrr_tier, StepFps());
        vrr_teArm = 0;
    }
    // 9. GH #159 HitStopFix: hit-stop drain scale = tier * interval while armed (80 fps in the 120 tier = 1.5, so 20 stock
    //    frames of hit-stop last 13.3 frames = the stock 1/6 s), 60 tier at 40 fps = 1.5, stock / override frames = 1.0.
    {
        Setup(0);
        for (int i = 0; i < 10; ++i) Frame(80);
        CHECK(vrr_hsK > 1.49f && vrr_hsK < 1.51f, "hsK 120 tier @80 = %.3f (want 1.5)", vrr_hsK);
        for (int i = 0; i < 10; ++i) Frame(120);
        CHECK(vrr_hsK > 0.99f && vrr_hsK < 1.01f, "hsK 120 tier @120 = %.3f (want 1.0)", vrr_hsK);
        for (int i = 0; i < 10; ++i) Frame(40, 60);
        CHECK(vrr_hsK > 1.49f && vrr_hsK < 1.51f, "hsK 60 tier @40 = %.3f (want 1.5)", vrr_hsK);
        vrr_teArm = 0;
        FrameOvr(80, 120, 60);
        CHECK(vrr_hsK == 1.0f, "hsK on a stock (time effect) frame = %.3f (want 1.0)", vrr_hsK);
        vrr_enable = 0; Frame(80);
        CHECK(vrr_hsK == 1.0f, "hsK with VRR off = %.3f (want 1.0)", vrr_hsK);
        vrr_enable = 1;
    }
    // 10. RealTick: tick_fn runs once per frame and may change any volatile register; the site caves
    {
        Setup(0);
        tick_fn = &TickClobber;
        for (int i = 0; i < 10; ++i) Frame(84);
        CHECK(g_mode == 120 && StepFps() == 84 && vrr_tier == 120 && vrr_capCur == 120, "tick_fn: r8d=%u stepfps=%u", g_mode, StepFps());
        CHECK(vrr_rawNs == (uint64_t)(1e9 / 84), "raw interval %llu", (unsigned long long)vrr_rawNs);
        Frame(500);
        CHECK(vrr_rawNs == 2000000ull && StepFps() == 120, "raw interval is not clamped (%llu)", (unsigned long long)vrr_rawNs);
        FrameOvr(84, 120, 60);
        CHECK(vrr_rawNs == 0, "a stock frame has no interval");
        tick_fn = nullptr;
        tick_getter = &StubGetter;
        for (uint32_t al = 0; al < 2; ++al) {
            g_stubAl = al;
            tick_on = 0;
            CHECK(CallTick() == 1 - al && CallTickGate() == al, "stock parity %u: passes %u gate %u", al, CallTick(), CallTickGate());
            tick_on = 1;
            for (uint32_t p = 0; p < 3; ++p) {
                tick_passes = p;
                tick_off = p == 0;
                CHECK(CallTick() == p && CallTickGate() == (p == 0), "passes %u: %u gate %u", p, CallTick(), CallTickGate());
            }
        }
        tick_on = 0;
    }
    printf(fails ? "vrr floor harness FAILED (%d)\n" : "vrr floor harness ALL PASSED\n", fails);
    return fails ? 1 : 0;
}
