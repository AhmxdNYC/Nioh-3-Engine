// shortdeath_harness.cpp - ShortDeath (../shortdeath.cpp) and SkipStartLogos (../startskip.cpp) with the real code of a game image: their own
// install writes into a mapped copy, then the patched step of the defeat screen runs frame by frame. Run by run_shortdeath_harness.py; not a game test.
#include "../shortdeath.cpp"
#include "../startskip.h"
#include "../startskip_calc.h"

#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>

#include "../../shared/tests/dump_image.h"

static int g_fail = 0;
static std::string g_text;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

static void Say(const char* fmt, ...) {
    char b[400];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    g_text += b;
    g_text += '\n';
}

struct Frame { uint8_t pad[0x18]; float units; };
static uint8_t g_defeated = 0;
static int g_timer = 0;  // where the sequence keeps its time: 1Ch on 3.00.x, 18h on v2.02
static bool (*g_step)(uint8_t* seq, Frame*);  // the game's bytes from the wait step to its jb; true = the wait is over

// frames of `units` each until the step lets go; the time that took in units, -1 = never
static float Run(float units, int maxFrames = 4000) {
    uint8_t seq[0x40] = {};
    float& time = *reinterpret_cast<float*>(seq + g_timer);
    Frame f{};
    f.units = units;
    for (int i = 1; i <= maxFrames; ++i) {
        const float before = time;
        const bool over = g_step(seq, &f);
        CHECK(time == before + units);  // the game's own timer goes on as always
        if (over) return time;
    }
    return -1;
}

int main(int argc, char** argv) {
    using namespace shortdeath;
    uint8_t* img = argc > 1 ? dumpimg::Load(argv[1]) : nullptr;
    if (!img) return 2;
    if (dumpimg::IsV202(img)) gamerva::g_known = true;  // as in the game: the addresses are its own
    const size_t size = dumpimg::g_size;
    const uint32_t wait = Grva(kWait), dead = Grva(kDefeated), netAt = Grva(kNetMgr), modeAt = Grva(kPlayMode);
    CHECK(wait && dead && netAt && modeAt);
    if (g_fail) return 1;
    std::printf("wait %X, defeated %X, net %X, mode %X\n", wait, dead, netAt, modeAt);

    // the bytes, the limit and the decision
    uint8_t* at = img + wait;
    g_timer = at[9];
    CHECK(BytesOk(at) && *(const float*)LimitAt(at) == 120.0f);
    CHECK(Decide(true, false, true) == Why::Short && Decide(false, false, true) == Why::Off && Decide(true, true, true) == Why::Online &&
          Decide(true, false, false) == Why::NotThePlayer);
    const std::vector<uint8_t> before(img, img + size);

    // not started (the default): nothing is said
    const slpgame::Game game{&Say, (uintptr_t)img, dumpimg::IsV202(img)};
    Tick();
    CHECK(g_text.empty() && !death_fn);

    // other bytes at the place: refused, nothing written
    at[22] ^= 1;
    Start(game);
    CHECK(!death_fn && g_text.find("game bytes differ") != std::string::npos);
    at[22] ^= 1;
    CHECK(!memcmp(img, before.data(), size));

    // on: exactly the 7 bytes of the compare change
    g_text.clear();
    Start(game);
    CHECK(g_text.find("ShortDeath: ON") != std::string::npos && death_fn);
    size_t changed = 0;
    for (size_t i = 0; i < size; ++i)
        if (img[i] != before[i]) { ++changed; CHECK(i >= wait + 10 && i < wait + 17); }
    CHECK(changed >= 5 && changed <= 7);

    // the start logos: only the call that fills their list goes to us
    {
        const uint32_t ready = Grva(0x27DBF38), tick = Grva(0x27DC36A);
        CHECK(ready && tick && startskip::LogoReadyOk(img + ready) && startskip::TickOk(img + tick) && startskip::FillOk(startskip::FillOf(img + ready)));
        const std::vector<uint8_t> was(img, img + size);
        img[ready + startskip::kFillCall + 5] ^= 1;
        g_text.clear();
        startskip::Start(game);
        CHECK(g_text.find("game bytes differ") != std::string::npos);
        img[ready + startskip::kFillCall + 5] ^= 1;
        CHECK(!memcmp(img, was.data(), size));
        g_text.clear();
        startskip::Start(game);
        CHECK(g_text.find("SkipStartLogos: ON") != std::string::npos);
        int n = 0;
        for (size_t i = 0; i < size; ++i)
            if (img[i] != was[i]) { ++n; CHECK(i > ready + startskip::kFillCall && i < ready + startskip::kFillCall + 5); }
        CHECK(n >= 1);
    }

    // both ends of the jb answer; the game's test for "defeated" answers what we say
    uint8_t* defeated = img + dead;
    defeated[0] = 0x48, defeated[1] = 0xB8;               // mov rax, &g_defeated; mov al,[rax]; ret
    const uint8_t* flag = &g_defeated;
    memcpy(defeated + 2, &flag, 8);
    defeated[10] = 0x8A, defeated[11] = 0x00, defeated[12] = 0xC3;
    const auto leave = [](uint8_t* p, uint8_t v) {         // mov al,v; add rsp,20h; pop rbx; ret
        const uint8_t b[] = {0xB0, v, 0x48, 0x83, 0xC4, 0x20, 0x5B, 0xC3};
        memcpy(p, b, sizeof b);
    };
    int32_t jb;
    memcpy(&jb, at + 24, 4);
    leave(at + 28, 1);
    leave(at + 28 + jb, 0);
    uint8_t* go = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    const uint8_t enter[] = {0x53, 0x48, 0x8B, 0xD9, 0x48, 0x83, 0xEC, 0x20, 0x48, 0xB8};  // push rbx; mov rbx,rcx; sub rsp,20h; mov rax,at; jmp rax
    memcpy(go, enter, sizeof enter);
    memcpy(go + sizeof enter, &at, 8);
    go[18] = 0xFF, go[19] = 0xE0;
    g_step = (bool (*)(uint8_t*, Frame*))(void*)go;

    // online state of this image: no session
    uint8_t net[0x200] = {}, mode[0x80] = {};
    uint8_t** pn = (uint8_t**)(img + netAt);
    uint8_t** pm = (uint8_t**)(img + modeAt);
    *pn = nullptr;
    *pm = nullptr;

    const auto line = [&](const char* want) {
        g_text.clear();
        Tick();
        const bool ok = want ? g_text.find(want) != std::string::npos : g_text.empty();
        if (!ok) std::printf("  said: %s", g_text.c_str());
        return ok;
    };
    g_defeated = 1;
    CHECK(Run(1.0f) == 30.0f && line("(short)") && line(nullptr));       // 60 fps
    CHECK(Run(0.5f) == 30.0f && Run(2.0f) == 30.0f);                      // 120 and 30 fps
    CHECK(Run(7.0f) == 35.0f && line("(short)"));                         // the first frame past it
    g_defeated = 0;                                                        // lost another way: the game's 2.0 s
    CHECK(Run(1.0f) == 120.0f && line("not your own defeat"));
    g_defeated = 1;
    *pn = net;
    *pm = mode;
    CHECK(Run(1.0f) == 30.0f);                                            // the managers exist, no session
    net[0x1DC] = 1;
    CHECK(Run(1.0f) == 120.0f && line("online"));
    net[0x1DC] = 0;
    mode[0x34] = 2;
    CHECK(Run(1.0f) == 120.0f && line("online"));
    mode[0x34] = 0;
    *pm = (uint8_t*)0x10;                                                 // not readable counts as online
    CHECK(Run(1.0f) == 120.0f);
    *pm = nullptr;
    Live(false);                                                          // the mod is switched off while the game runs
    CHECK(Run(1.0f) == 120.0f && line("switched off"));
    Live(true);
    CHECK(Run(1.0f) == 30.0f);

    // the real time of a wait, also after one that was cut off in the middle
    Wait w;
    double s = 0;
    CHECK(!w.Add(1, 120, 1000000, &s) && !w.Add(90, 120, 2500000, &s) && !w.Add(1, 30, 9000000, &s) && w.Add(30, 30, 9483333, &s) && s > 0.49 && s < 0.51);
    std::printf(g_fail ? "%d FAILED\n" : "shortdeath harness ALL PASSED\n", g_fail);
    return g_fail != 0;
}
