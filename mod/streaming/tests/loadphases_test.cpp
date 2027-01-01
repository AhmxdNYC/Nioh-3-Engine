// loadphases_test.cpp - the phases of a start, a load and a fast travel (loadphases_calc.h). No game.
#include <cstdio>
#include <cstring>
#include "../loadphases_calc.h"

using namespace loadphases;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

static Sample Mode(const char* m, uint32_t step) {
    Sample s;
    std::snprintf(s.mode, sizeof s.mode, "%s", m);
    s.step = step;
    return s;
}
static Sample Mission(uint32_t n) { Sample s = Mode("WorldMode", 1); s.mission = n; return s; }
static Sample Travel(uint32_t n) { Sample s = Mode("WorldMode", 1); s.travel = n; return s; }

// Feeds `s` every 5 ms for `ms`; true = a run ended in it.
static bool Feed(Run& r, uint64_t& t, const Sample& s, uint32_t ms) {
    bool ended = false;
    for (uint32_t i = 0; i < ms; i += 5) t += 5, ended = r.Add(t, s) || ended;
    return ended;
}
static bool Near(uint32_t a, uint32_t b) { return a + 10 >= b && a <= b + 10; }
static uint32_t MsOf(const Run& r, const char* name) {
    uint32_t n = 0;
    for (int i = 0; i < r.count(); ++i) if (!std::strcmp(r.at(i).name, name)) n += r.at(i).ms;
    return n;
}

int main() {
    char b[1200];
    CHECK(ModeName("struct ktgl::core_typeid_<class Game::Mode::TitleMode>::x", b, sizeof b) && !std::strcmp(b, "TitleMode"));
    CHECK(!ModeName("class Game::Other::TitleMode>", b, sizeof b) && !ModeName("Game::Mode::", b, sizeof b) && !ModeName("Game::Mode::Cut", b, sizeof b));
    CHECK(!ModeName("Game::Mode::TitleMode>", b, 5));  // too long for the buffer: refused, not cut
    CHECK(!Dark(false, 0, 0) && Dark(true, 0, 0) && Dark(false, 1, 0) && Dark(false, 15, 0) && !Dark(false, 16, 0) && !Dark(false, 0, 1) && Dark(false, 0, 7) && !Dark(false, 0, 8));

    // the start: the time before the first sample counts, the button wait is kept apart, the menu ends it
    Run r;
    uint64_t t = 1000000;
    r.OpenAtProcessStart(t);
    t += 7000;
    CHECK(!r.Add(t, Sample{}));
    CHECK(!Feed(r, t, Mode("TitleCampanyLogoMode", 2), 9800));
    CHECK(!Feed(r, t, Mode("PreloadPSOMode", 3), 1500));
    CHECK(!Feed(r, t, Mode("TitleMode", 16), 20000));
    CHECK(!Feed(r, t, Mode("TitleMenuMode", 1), 500));
    CHECK(Feed(r, t, Mode("TitleMenuMode", 3), kQuietMs + 10));
    // Run is reset only by the next sample, and Feed goes on past the end: look at a run that stops right there instead
    Run q;
    t = 5000;
    q.OpenAtProcessStart(t);
    t += 7000;
    q.Add(t, Sample{});
    Feed(q, t, Mode("TitleCampanyLogoMode", 2), 9800);
    Feed(q, t, Mode("PreloadPSOMode", 3), 1500);
    Feed(q, t, Mode("TitleMode", 5), 3000);
    Feed(q, t, Mode("TitleMode", 16), 17000);
    while (!q.Add(t += 5, Mode("TitleMenuMode", 3))) CHECK(t < 100000);
    q.Text(b, sizeof b);
    std::printf("%s\n", b);
    CHECK(Near(MsOf(q, "before the first screen"), 7000) && Near(MsOf(q, "TitleCampanyLogoMode 2"), 9800) && Near(MsOf(q, "PreloadPSOMode 3"), 1500));
    CHECK(Near(q.Player(), 20000) && q.Work() >= 18290 && q.Work() <= 18320);
    CHECK(!std::strncmp(b, "18.3", 4) && std::strstr(b, "20.0") && std::strstr(b, "notice to confirm 3.0") && std::strstr(b, "waiting for a button") && !std::strstr(b, "title menu"));

    // a load with a tip page and a short gap between its two sequences = one run; the gap is not counted as work
    CHECK(!Feed(q, t, Mode("WorldMode", 1), 60000));  // playing: nothing
    Feed(q, t, Mission(1), 500);
    Feed(q, t, Mission(5), 6000);
    Feed(q, t, Mission(13), 30000);
    Feed(q, t, Mode("WorldMode", 1), 1000);
    Feed(q, t, Mission(15), 700);
    const uint64_t end = t;
    while (!q.Add(t += 5, Mode("WorldMode", 1))) CHECK(t < end + 5000);
    CHECK(t >= end + kQuietMs && Near(q.Player(), 30000));
    CHECK(Near(MsOf(q, "mission 5 (map, props)"), 6000) && Near(MsOf(q, "mission 13 (tip page)"), 30000));
    q.Text(b, sizeof b);
    std::printf("%s\n", b);
    CHECK(Near(q.Work(), 500 + 6000 + 700));

    // fast travel; the plain load flag alone
    Feed(q, t, Mode("WorldMode", 1), 5000);
    Feed(q, t, Travel(4), 300);
    Feed(q, t, Travel(6), 2000);
    Sample flag = Mode("WorldMode", 1);
    flag.flag = true;
    Feed(q, t, flag, 100);
    while (!q.Add(t += 5, Mode("WorldMode", 1))) {}
    CHECK(Near(MsOf(q, "travel 6 (map, props)"), 2000) && Near(MsOf(q, "load flag only"), 100) && q.Player() == 0);

    // a blip is no line; an unknown screen never keeps a run open
    Feed(q, t, Mode("WorldMode", 1), 5000);
    CHECK(!Feed(q, t, Travel(4), 100) && !Feed(q, t, Mode("SomeNewMode", 7), 9000));

    // more steps than fit: nothing is lost, the text stays inside its buffer
    Run m;
    t = 1000;
    for (uint32_t i = 0; i < 200; ++i) Feed(m, t, Mission(4 + (i & 1)), 50);
    CHECK(m.count() == Run::kMax && Near(m.Work(), 200 * 50));
    CHECK(!std::strcmp(m.at(Run::kMax - 1).name, "the rest"));
    char small[200];
    std::memset(small, 'x', sizeof small);
    m.Text(small, 150);
    CHECK(std::strlen(small) < 150 && small[150] == 'x');

    std::printf(g_fail ? "loadphases_test: %d FAILED\n" : "loadphases_test: OK\n", g_fail);
    return g_fail ? 1 : 0;
}
