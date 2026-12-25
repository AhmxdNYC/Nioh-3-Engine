// hold_test.c - the service "weather" (weather_abi.h) on the real weather.c, with a made-up sky object and clock: a borrowed weather is shown,
// goes back in every way (release, no more requests, the mod turned off), and never reaches Get, the player's choice or the ini.
// Built and run by build.bat. Not a game test.
#include <windows.h>
static ULONGLONG t_now = 1000;
#define GetTickCount64() (t_now)
#include "../weather.c"

static int checks, fails;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static float g_sky[0x2000 / 4], g_stock[0x2000 / 4];
static volatile long g_flag = 1;

static float Sky(int f) { return g_sky[PstEnvFieldOff(f) / 4]; }
static void Frame(int live) {  // one frame of the game: what WxApplyAll does after its checks of the game
    int tod, wx;
    WxWanted(&tod, &wx);
    WxWriteSky((uint64_t)g_sky, live, tod, wx);
}
// 1 = the sky is exactly weather w (0 = the game's own) in every value we ever write
static int Shows(int w) {
    for (int f = 0; f < PS_EF_N; ++f) {
        float v = 0;
        if (!PstWeatherValue(w, f, &v)) v = g_stock[PstEnvFieldOff(f) / 4];
        if (Sky(f) != v) return 0;
    }
    return g_sky[0xB0 / 4] == g_stock[0xB0 / 4];
}
static const void* g_pub;
static int Publish(const char* name, uint32_t version, const void* table, uint32_t size, const char* owner) {
    CHECK(!strcmp(name, "weather") && version == N3_WEATHER_SVC_VERSION && size == sizeof(N3WeatherSvc) && !strcmp(owner, "Weather"));
    g_pub = table;
    return 1;
}
static volatile long* Flag(const char* name) { return !strcmp(name, "Weather") ? &g_flag : 0; }

int main(void) {
    InitializeCriticalSection(&g_logcs);
    GetTempPathA(sizeof g_dir, g_dir);
    snprintf(g_dir + strlen(g_dir), sizeof g_dir - strlen(g_dir), "n3wx_%lu", GetCurrentProcessId());
    CreateDirectoryA(g_dir, 0);
    WxBootstrapIni();
    for (int i = 0; i < (int)(sizeof g_sky / 4); ++i) g_sky[i] = g_stock[i] = 0.01f * (float)(i % 90) + 0.005f;

    Nioh3CoreApi core;
    memset(&core, 0, sizeof core);
    core.size = sizeof core; core.version = 4; core.svc_publish = Publish; core.mod_flag = Flag;
    CHECK(Nioh3Mod_Init(&core) == 7);
    const N3WeatherSvc* s = (const N3WeatherSvc*)g_pub;
    CHECK(s != 0);
    if (!s) return 1;
    CHECK(s->hdr.size == sizeof *s && s->state() == N3WEATHER_READY && !strcmp(s->name(N3WEATHER_CLEAR), "Clear") && !strcmp(s->name(N3WEATHER_SNOW), "Snow"));
    CHECK(!s->request("A", 0) && !s->request("A", 6) && !s->request("", 1) && !s->request(0, 1) && !s->request("a name far too long for the owner field", 1));

    for (int own = 0; own < PS_WX_N; ++own) {  // over every choice of the player
        InterlockedExchange(&g_wx_preset, own);
        WxWriteIni();
        Frame(1);
        CHECK(Shows(own));
        for (int w = N3WEATHER_CLEAR; w <= N3WEATHER_SNOW; ++w) {
            CHECK(s->request("BossRush", w) == 1);
            Frame(1); Frame(1);
            CHECK(Shows(w));
            CHECK(Nioh3Weather_Get(PS_WEATHER) == own);  // the menu keeps the player's own
        }
        CHECK(!s->request("Other", N3WEATHER_RAIN) && !s->release("Other"));  // one owner at a time
        WxWriteIni();  // whatever saves now saves the player's own: a crash or a restart cannot bring the borrowed one back
        CHECK((int)GetPrivateProfileIntA("Weather", "Weather", -1, g_wx_ini) == own);
        CHECK(s->release("BossRush") == 1 && s->release("BossRush") == 0);
        Frame(1);
        CHECK(Shows(own));

        CHECK(s->request("BossRush", N3WEATHER_STORM));  // the borrower stops asking (it hangs, or its mod is gone)
        t_now += N3WEATHER_LEASE_MS - 1; Frame(1); CHECK(Shows(N3WEATHER_STORM));
        t_now += 1; Frame(1); CHECK(Shows(own));
        CHECK(s->request("Other", N3WEATHER_RAIN) && s->release("Other"));  // and it is free again

        CHECK(s->request("BossRush", N3WEATHER_SNOW));  // Weather is turned off in the middle
        Frame(1); CHECK(Shows(N3WEATHER_SNOW));
        g_flag = 0; Frame(1); CHECK(Shows(0));
        CHECK(s->state() == N3WEATHER_OFF && !s->request("BossRush", N3WEATHER_SNOW));
        g_flag = 1; Frame(1); CHECK(Shows(own));  // on again: the player's own until somebody asks

        CHECK(s->request("BossRush", N3WEATHER_RAIN));  // a cutscene or no player: nothing of ours stays
        Frame(1); Frame(0); CHECK(Shows(0));
        Frame(1); CHECK(Shows(N3WEATHER_RAIN));
        CHECK(s->release("BossRush")); Frame(1); CHECK(Shows(own));
        InterlockedExchange(&g_wx_preset, 0); Frame(1); CHECK(Shows(0));
    }
    {   // rain is rain and snow is snow on every stage: only the wanted weather decides the temperature, not the stage (12-25: a -50 arena)
        const int t = PstEnvFieldOff(PS_EF_TEMP) / 4;
        const float was = g_stock[t];
        for (int cold = 0; cold < 2; ++cold) {
            g_sky[t] = g_stock[t] = cold ? -50.0f : 20.0f;
            for (int w = N3WEATHER_RAIN; w <= N3WEATHER_SNOW; ++w) {
                CHECK(s->request("BossRush", w)); Frame(1);
                CHECK(w == N3WEATHER_SNOW ? Sky(PS_EF_TEMP) < 0.0f : Sky(PS_EF_TEMP) > 0.0f);
            }
            CHECK(s->release("BossRush")); Frame(1); CHECK(Sky(PS_EF_TEMP) == g_stock[t]);
        }
        g_sky[t] = g_stock[t] = was;
    }
    InterlockedExchange(&g_wx_preset, PS_WX_RAIN);  // the player changes the own weather while it is borrowed
    CHECK(s->request("BossRush", N3WEATHER_SNOW));
    InterlockedExchange(&g_wx_preset, PS_WX_CLEAR); Frame(1); CHECK(Shows(N3WEATHER_SNOW));
    CHECK(s->release("BossRush")); Frame(1); CHECK(Shows(PS_WX_CLEAR));

    g_wx_hooked = 2;  // not on this game version
    CHECK(s->state() == N3WEATHER_UNAVAILABLE && !s->request("BossRush", N3WEATHER_RAIN));

    char p[MAX_PATH];
    DeleteFileA(g_wx_ini);
    snprintf(p, sizeof p, "%s\\Nioh3Weather.log", g_dir); DeleteFileA(p);
    RemoveDirectoryA(g_dir);
    printf("hold_test: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
