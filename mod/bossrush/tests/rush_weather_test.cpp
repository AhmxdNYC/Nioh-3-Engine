// rush_weather_test.cpp - Boss Rush "Random weather" (bossrush/bossrush_weather_calc.h): the pick, that it is set in the arena and never before
// the way there, and that the weather goes back however a run ends. The Weather mod is a stand-in with the real table (weather_abi.h); its own side: weather/tests/hold_test.c.
#include <cstdio>
#include <cstring>
#include <string>
#include "bossrush/bossrush_ident.h"
#include "common/boss_run/bossrush_calc.h"
#include "common/boss_run/bossrush_weather_calc.h"

static int checks = 0, fails = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
using namespace brush;

static int g_state = N3WEATHER_READY, g_shown = 0, g_asks = 0, g_backs = 0;
static uint64_t g_until = 0, g_now = 0;
static int32_t State() { return g_state; }
static int32_t Request(const char* owner, int32_t w) {
    CHECK(!std::strcmp(owner, "BossRush") && w >= N3WEATHER_CLEAR && w <= N3WEATHER_SNOW);
    ++g_asks;
    if (g_state != N3WEATHER_READY) { g_shown = 0; return 0; }
    g_shown = w; g_until = g_now + N3WEATHER_LEASE_MS;
    return 1;
}
static int32_t Release(const char*) { ++g_backs; const int was = g_shown; g_shown = 0; return was != 0; }
static const char* Name(int32_t) { return "x"; }
static const N3WeatherSvc g_svc = {N3_SVC_HDR(N3WeatherSvc, N3_WEATHER_SVC_VERSION), State, Request, Release, Name};
static int Shown() { return g_state == N3WEATHER_READY && g_now < g_until ? g_shown : 0; }  // 0 = the player's own

struct Sim {
    Run r;
    WeatherRun w;
    bool on = true;
    const N3WeatherSvc* s = &g_svc;
    explicit Sim(uint32_t seed = 77) { w.rng = seed; g_state = N3WEATHER_READY; g_shown = 0; g_until = 0; g_now += 100000; }
    void Start(int n = 3) {
        std::vector<Entry> e((size_t)n);
        for (int i = 0; i < n; ++i) e[(size_t)i].id = e[(size_t)i].name = "B" + std::to_string(i);
        CHECK(Begin(r, e, "Test", g_now));
    }
    bool busy = false, loading = false, player = true, inArena = true;  // the place
    WeatherEvent Tick(uint64_t ms = 33) {
        g_now += ms;
        WeatherArena(w, r, busy, loading, player, inArena, g_now);
        return WeatherStep(w, s, on, r, g_now);
    }
    int Pass(uint64_t ms) { int sets = 0; for (const uint64_t end = g_now + ms; g_now < end;) sets += Tick() == kWeatherSet; return sets; }
    void Stand() { Pass(kWeatherStandMs + 66); }
    void Fight() { while (!WantPost(r, g_now)) Tick(); Tick(); Posted(r, g_now); Tick(); Started(r); Stand(); }
    // the trip that carries its boss, with the times of the live log of 12-25 02:33:23 (another world) or 02:34:03 (the same one). `before` =
    // what the old place shows until the load; nothing of the new fight may show before the player stands in the arena
    void Trip(bool otherWorld, int before) {
        while (!WantPost(r, g_now)) { Tick(); CHECK(Shown() == before); }
        busy = true; inArena = !otherWorld; Posted(r, g_now);
        if (otherWorld) {
            for (int k = 0; k < 90; ++k) { CHECK(Tick() != kWeatherSet && Shown() == before); }  // the autosave and the fade
            loading = true; player = false; for (int k = 0; k < 170; ++k) { CHECK(Tick() != kWeatherSet && !Shown()); }
            loading = false; player = true; Tick(); before = 0;
        }
        Started(r);  // the boss counts as started here, 6 s before the arena is loaded
        inArena = true;
        for (int k = 0; k < 20; ++k) { CHECK(Tick() != kWeatherSet && Shown() == before); }
        if (otherWorld) { loading = true; for (int k = 0; k < 100; ++k) CHECK(Tick() != kWeatherSet && !Shown()); loading = false; }
        for (int k = 0; k < 6; ++k) { CHECK(Tick() != kWeatherSet && Shown() == before); }
        busy = false;  // the player is released; the screen fades in 500 ms later
        CHECK(Pass(400) == 1 && Shown());
    }
};

int main() {
    {   // the pick: all five, never the same twice in a row, about evenly
        uint32_t rng = 12345; int last = 0, n[6] = {};
        for (int i = 0; i < 50000; ++i) { const int p = WeatherPick(rng, last); CHECK(p >= 1 && p <= 5 && p != last); ++n[p]; last = p; }
        for (int i = 1; i <= 5; ++i) CHECK(n[i] > 9000 && n[i] < 11000);
        uint32_t zero = 0; CHECK(WeatherPick(zero, 0) >= 1 && zero != 0);
    }
    {   // the setting is in the ini now; an older lists file says what it was until that is carried over (rush_page_test.cpp)
        Settings a; CHECK(a.oldWeather == -1 && SaveText(a).find("random_weather") == std::string::npos);
        CHECK(LoadText("random_weather=1\n", a) && a.oldWeather == 1 && SaveText(a).find("random_weather=1\n") != std::string::npos);
        CHECK(!LoadText("random_weather=5\n", a) && a.oldWeather == 1);
        Settings b; CHECK(LoadText("random_weather=0\n", b) && b.oldWeather == 0);
    }
    {   // a run of 40 fights: one weather for each, set once the boss is there, kept until the next one is
        Sim m; m.Start(40);
        int last = 0;
        for (int i = 0; i < 40; ++i) {
            while (!WantPost(m.r, g_now)) { m.Tick(); CHECK(Shown() == last); }
            m.Tick(); CHECK(m.r.phase == kQueued && Shown() == last);
            Posted(m.r, g_now); m.Tick(); CHECK(Shown() == last);
            Started(m.r); m.Stand();
            const int w = Shown();
            CHECK(w && w != last);
            for (int k = 0; k < 300; ++k) { m.Tick(); CHECK(Shown() == w); }  // 10 s: longer than one request holds
            last = w;
            CHECK(Won(m.r, g_now));
        }
        CHECK(m.r.outcome == kCleared && m.Tick() == kWeatherBack && !Shown());
        const int asks = g_asks, backs = g_backs;
        for (int k = 0; k < 100; ++k) CHECK(m.Tick() == kWeatherNone);
        CHECK(g_asks == asks && g_backs == backs);
        m.Start(2); m.Fight(); CHECK(Shown() && Shown() != last);  // the next run does not begin with the last one's
    }
    // every way a run ends, in every phase: the next pass gives the weather back
    for (int phase = kQueued; phase <= kFighting; ++phase)
        for (int how = 0; how < 4; ++how) {
            Sim m; m.Start();
            m.Tick();
            if (phase >= kStarting) Posted(m.r, g_now);
            if (phase >= kFighting) Started(m.r);
            m.Stand();
            CHECK(m.r.phase == phase && !Shown() == (phase != kFighting));
            if (how == 0) Finish(m.r, kAborted, g_now, "ended from the menu, the title, or Boss Rush off");
            else if (how == 1) Finish(m.r, kFailed, g_now, "a boss could not be summoned");
            else if (how == 2) Finish(m.r, kCleared, g_now, "");
            else if (!Died(m.r, g_now)) continue;  // nobody dies to a boss that was not asked for yet
            CHECK(m.Tick() == (phase == kFighting ? kWeatherBack : kWeatherNone) && !Shown());
            m.r = Run{};  // the result cleared from the page
            CHECK(m.Tick() == kWeatherNone);
        }
    {   // the setting or Boss Rush switched off in the middle, and on again: the same fight keeps its weather
        Sim m; m.Start(); m.Fight();
        const int w = Shown(); CHECK(w);
        m.on = false; CHECK(m.Tick() == kWeatherBack && !Shown());
        for (int k = 0; k < 100; ++k) CHECK(m.Tick() == kWeatherNone);
        m.on = true; CHECK(m.Tick() == kWeatherSet && Shown() == w);
    }
    for (int other = 0; other < 2; ++other) {  // every way into an arena (the user, 12-25): set there, once per boss, and never before the way there
        Sim m; m.Start(3);
        m.Trip(other != 0, 0);  // the first boss
        const int a = Shown();
        CHECK(m.Pass(20000) == 0 && Shown() == a);  // no second change in the fight
        CHECK(Won(m.r, g_now)); m.Trip(false, a);  // the next boss in the same arena: the last weather until this boss stands there
        const int b = Shown();
        CHECK(b != a && m.Pass(20000) == 0 && Shown() == b);
        CHECK(Won(m.r, g_now)); m.Trip(true, b);  // the next boss after a load
        const int c = Shown();
        CHECK(c != b);
        CHECK(Died(m.r, g_now) && m.Tick() == kWeatherBack && !Shown());  // death: the end card, then Fight again
        CHECK(m.Pass(6000) == 0 && !Shown());
        m.Start(3); m.Trip(other != 0, 0);
        CHECK(Shown() != c);
        Finish(m.r, kAborted, g_now, ""); CHECK(m.Tick() == kWeatherBack && !Shown());
    }
    {   // a load in the middle of a fight: the same weather, set once more after it
        Sim m; m.Start(); m.Trip(true, 0);
        const int w = Shown();
        m.loading = true; CHECK(m.Tick() == kWeatherLoad && !Shown() && m.Pass(9000) == 0 && !Shown());
        m.loading = false; CHECK(m.Pass(5000) == 1 && Shown() == w && m.w.last == w);
    }
    {   // not there yet: no player, or not in the arena
        Sim m; m.player = false; m.Start(); m.Fight(); CHECK(!Shown());
        m.player = true; m.inArena = false; m.Stand(); CHECK(!Shown());
        m.inArena = true; m.Stand(); CHECK(Shown());
    }
    {   // off: nothing is ever asked for
        Sim m; m.on = false; const int asks = g_asks, backs = g_backs;
        m.Start(); m.Fight(); Finish(m.r, kAborted, g_now, ""); m.Tick();
        CHECK(g_asks == asks && g_backs == backs);
    }
    {   // the Weather mod missing: the run goes on; found later: it starts then
        Sim m; m.s = nullptr; m.Start(); m.Fight(); CHECK(m.r.phase == kFighting && !Shown() && !m.w.shown);
        CHECK(std::string(WeatherWhy(nullptr)) == "needs the Weather mod");
        m.s = &g_svc; CHECK(m.Tick() == kWeatherSet && Shown());
    }
    {   // missing, for the log: never while the combo is off, once per start, and only when it stays away
        WeatherMissing m; uint64_t t = 5000; int said = 0;
        const auto pass = [&](bool on, bool found, uint64_t ms) { for (const uint64_t end = t + ms; t < end; t += 100) said += WeatherTellMissing(m, on, found, t); return said; };
        CHECK(pass(false, false, 60000) == 0);                                 // off: nothing to say, however long
        CHECK(pass(true, false, kWeatherMissMs - 1000) == 0 && pass(true, true, 60000) == 0);  // it loads a little later
        CHECK(pass(false, false, 1000) == 0 && pass(true, false, kWeatherMissMs) == 0 && pass(true, false, 200) == 1);  // switched on in the session: the time starts there
        CHECK(pass(true, false, 60000) == 1 && pass(false, false, 1000) == 1 && pass(true, false, 60000) == 1);  // once
    }
    {   // switched off in the middle of a fight, said once, asked again once a second, and back with the same weather when it is on again
        Sim m; m.Start(); m.Fight();
        const int w = Shown(); CHECK(w && !WeatherWhy(&g_svc));
        g_state = N3WEATHER_OFF;
        CHECK(!Shown() && WeatherWhy(&g_svc) && std::strstr(WeatherWhy(&g_svc), "off"));
        int said = 0; const int asks = g_asks;
        for (int k = 0; k < 300; ++k) said += m.Tick() == kWeatherRefused;
        CHECK(said == 1 && !m.w.shown && g_asks - asks >= 8 && g_asks - asks <= 11 && m.r.phase == kFighting);
        g_state = N3WEATHER_READY;
        for (int k = 0; k < 40; ++k) m.Tick();
        CHECK(Shown() == w && m.w.shown);
        g_state = N3WEATHER_OFF; Finish(m.r, kAborted, g_now, ""); m.Tick(); g_state = N3WEATHER_READY;  // the run ended while it was off
        for (int k = 0; k < 100; ++k) { m.Tick(); CHECK(!Shown()); }
    }
    {   // off or not possible from the start
        Sim m; g_state = N3WEATHER_UNAVAILABLE; m.Start();
        while (!WantPost(m.r, g_now)) m.Tick();
        Posted(m.r, g_now); Started(m.r); m.Tick();
        CHECK(m.Tick(kWeatherStandMs) == kWeatherRefused && WeatherWhy(&g_svc) && m.Tick() == kWeatherNone);
    }
    {   // loaded elsewhere: only a load the run did not ask for, outside its arena, and until the run has the player again
        CHECK(!WeatherAway(false, false, false, false) && !WeatherAway(false, true, true, false) && !WeatherAway(false, true, false, true));
        CHECK(WeatherAway(false, true, false, false) && WeatherAway(true, false, false, false) && !WeatherAway(true, false, true, false) && !WeatherAway(true, false, false, true));
        Sim m; m.Start(); m.Fight();
        const int w = Shown();
        m.w.away = true; CHECK(m.Tick() == kWeatherBack && !Shown());
        m.w.away = false; CHECK(m.Tick() == kWeatherSet && Shown() == w);
        m.w.away = true; m.Tick(); Finish(m.r, kAborted, g_now, ""); CHECK(m.Tick() == kWeatherNone && !Shown());
    }
    std::printf("rush_weather_test: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
