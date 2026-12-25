// rl_config.h - Roguelike: what the player set on the page: [Roguelike] in Nioh3Roguelike.ini beside the DLL. The page changes it at once (any thread), the worker writes it
// and reads the file again when somebody else changed it. Included inside the mod's namespace.
#pragma once
constexpr int kPlayFull = 0, kPlayBoss = 1;  // how to play: a new character until he dies, or his own one against bosses
struct RlCfg { int play = 0, cls = 0, tier = 0, code = 0, hud = 1, x = 990, y = 200, scale = 100, who = 0, early = 1, rhythm = 0; };  // who: 0 a new character (cls), 1 his own ("My build"). code 0: a new one for every run. x, y: the HUD's right edge and top, 1/1000 of the window
inline const char* RlCfgKey(int i) { static const char* const k[] = {"HowToPlay", "Class", "Difficulty", "RunCode", "Hud", "HudX", "HudY", "HudScale", "Who", "LoadAhead", "BossRhythm"}; return k[i]; }
inline int& RlCfgAt(RlCfg& c, int i) { int* const p[] = {&c.play, &c.cls, &c.tier, &c.code, &c.hud, &c.x, &c.y, &c.scale, &c.who, &c.early, &c.rhythm}; return *p[i]; }
constexpr int kRlCfg = 11;
inline int RlCfgCls(const RlCfg& c) { return c.who ? rl::kMine : c.cls; }  // what a run is started with
inline RlCfg RlCfgFit(RlCfg c) {
    const auto in = [](int v, int lo, int hi, int def) { return v < lo || v > hi ? def : v; };
    c.play = in(c.play, 0, 1, 0); c.cls = in(c.cls, 0, rl::kClasses - 1, 0); c.tier = in(c.tier, 0, 3, 0); c.code = in(c.code, 0, rl::kCodeMax, 0); c.hud = c.hud != 0;
    c.x = in(c.x, 0, 1000, 990); c.y = in(c.y, 0, 1000, 200); c.scale = in(c.scale, 50, 200, 100); c.who = in(c.who, 0, 1, 0); c.early = c.early != 0; c.rhythm = c.rhythm != 0;
    return c;
}
SRWLOCK g_cfgLock = SRWLOCK_INIT;
RlCfg g_cfg, g_cfgDisk;  // g_cfgLock; g_cfgDisk: as the file has it
RlCfg RlCfgGet() { AcquireSRWLockShared(&g_cfgLock); const RlCfg c = g_cfg; ReleaseSRWLockShared(&g_cfgLock); return c; }
bool RlLoadEarly() { return RlCfgGet().early != 0; }
bool RlRhythmWant() { return RlCfgGet().rhythm != 0; }  // for the next run, full run and boss run alike
void RlCfgSet(const RlCfg& c) { AcquireSRWLockExclusive(&g_cfgLock); g_cfg = RlCfgFit(c); ReleaseSRWLockExclusive(&g_cfgLock); }
void RlCfgTick(uint64_t now) {
    static uint64_t next = 0; static FILETIME seen; static bool read = false;
    if (now < next && next - now < 1000) return;
    next = now + 500;
    char ini[MAX_PATH]; snprintf(ini, sizeof ini, "%s\\Nioh3Roguelike.ini", g_dir);
    AcquireSRWLockExclusive(&g_cfgLock); RlCfg want = g_cfg, disk = g_cfgDisk; ReleaseSRWLockExclusive(&g_cfgLock);
    bool wrote = false, failed = false;
    for (int i = 0; read && i < kRlCfg; ++i) if (RlCfgAt(want, i) != RlCfgAt(disk, i)) {
        char b[16]; snprintf(b, sizeof b, "%d", RlCfgAt(want, i));
        if (WritePrivateProfileStringA("Roguelike", RlCfgKey(i), b, ini)) { RlCfgAt(disk, i) = RlCfgAt(want, i); wrote = true; } else failed = true;  // somebody holds the file: next time
    }
    WIN32_FILE_ATTRIBUTE_DATA a; memset(&a, 0, sizeof a); GetFileAttributesExA(ini, GetFileExInfoStandard, &a);
    if (wrote) { seen = a.ftLastWriteTime; AcquireSRWLockExclusive(&g_cfgLock); g_cfgDisk = disk; ReleaseSRWLockExclusive(&g_cfgLock); return; }
    if (failed || (read && !memcmp(&seen, &a.ftLastWriteTime, sizeof seen))) return;
    seen = a.ftLastWriteTime; read = true;
    RlCfg c; for (int i = 0; i < kRlCfg; ++i) RlCfgAt(c, i) = GetPrivateProfileIntA("Roguelike", RlCfgKey(i), RlCfgAt(c, i), ini);
    c = RlCfgFit(c);
    AcquireSRWLockExclusive(&g_cfgLock); if (!memcmp(&g_cfg, &want, sizeof want)) g_cfg = c; g_cfgDisk = c; ReleaseSRWLockExclusive(&g_cfgLock);
}
