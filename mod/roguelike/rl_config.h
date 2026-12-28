// rl_config.h - Roguelike: what the player set on the page: [Roguelike] in Nioh3Roguelike.ini beside the DLL. The page changes it at once (any thread), the worker writes it
// and reads the file again when somebody else changed it. Included inside the mod's namespace.
#pragma once
constexpr int kPlayFull = 0, kPlayBoss = 1;  // how to play: a new character until he dies, or his own one against bosses
struct RlCfg { int play = 0, cls = 0, tier = 0, code = 0, hud = 1, x = 990, y = 200, scale = 100, who = 0, early = 1, rhythm = 0, sam = 0, nin = 0, spirit = 0, metaOn = 1, keepsake = 0, moves = 1, movesX = 14, movesY = 580, movesScale = 100, movesLook = 0; };  // who: 0 a new character (cls), 1 his own ("My build"). code 0: a new one for every run. x, y: the HUD's right edge and top, 1/1000 of the window
inline const char* RlCfgKey(int i) { static const char* const k[] = {"HowToPlay", "Class", "Difficulty", "RunCode", "Hud", "HudX", "HudY", "HudScale", "Who", "LoadAhead", "BossRhythm", "StartSamurai", "StartNinja", "GuardianSpirit", "MetaUpgrades", "Keepsake", "Moves", "MovesX", "MovesY", "MovesScale", "MovesLook"}; return k[i]; }
inline int& RlCfgAt(RlCfg& c, int i) { int* const p[] = {&c.play, &c.cls, &c.tier, &c.code, &c.hud, &c.x, &c.y, &c.scale, &c.who, &c.early, &c.rhythm, &c.sam, &c.nin, &c.spirit, &c.metaOn, &c.keepsake, &c.moves, &c.movesX, &c.movesY, &c.movesScale, &c.movesLook}; return *p[i]; }
constexpr int kRlCfg = 21;  // sam, nin: the start weapons a pasted setup brought, 1 .. kStartPicks; 0 = chosen in the arena
inline int RlCfgCls(const RlCfg& c) { return c.who ? rl::kMine : c.cls; }  // what a run is started with
inline RlCfg RlCfgFit(RlCfg c) {
    const auto in = [](int v, int lo, int hi, int def) { return v < lo || v > hi ? def : v; };
    c.play = in(c.play, 0, 1, 0); c.cls = in(c.cls, 0, rl::kClasses - 1, 0); c.tier = in(c.tier, 0, 3, 0); c.code = in(c.code, 0, rl::kCodeMax, 0); c.hud = c.hud != 0;
    c.x = in(c.x, 0, 1000, 990); c.y = in(c.y, 0, 1000, 200); c.scale = in(c.scale, 50, 200, 100); c.who = in(c.who, 0, 1, 0); c.early = c.early != 0; c.rhythm = c.rhythm != 0;
    c.sam = in(c.sam, 0, rl::kStartPicks, 0); c.nin = in(c.nin, 0, rl::kStartPicks, 0); c.spirit = in(c.spirit, 0, rl::kSpirits - 1, 0); c.metaOn = c.metaOn != 0; c.keepsake = in(c.keepsake, 0, 1, 0);
    c.moves = c.moves != 0; c.movesX = in(c.movesX, 0, 1000, 14); c.movesY = in(c.movesY, 0, 1000, 580); c.movesScale = in(c.movesScale, 50, 200, 100); c.movesLook = in(c.movesLook, 0, 2, 0);  // the moves on the screen (rl_moves_hud.h): left and lower edge, look 0 text only, 1 dark box, 2 one line
    return c;
}
inline int RlCfgArm(const RlCfg& c, int style) { return c.who ? -1 : (style ? c.nin : c.sam) - 1; }  // for RlAskStart
SRWLOCK g_cfgLock = SRWLOCK_INIT;
RlCfg g_cfg, g_cfgDisk;  // g_cfgLock; g_cfgDisk: as the file has it
RlCfg RlCfgGet() { AcquireSRWLockShared(&g_cfgLock); const RlCfg c = g_cfg; ReleaseSRWLockShared(&g_cfgLock); return c; }
bool RlLoadEarly() { return RlCfgGet().early != 0; }
bool RlRhythmWant() { return RlCfgGet().rhythm != 0; }  // for the next run, full run and boss run alike
bool RlMovesOn() { return RlCfgGet().moves != 0; }
int RlSpiritWant() { return RlCfgGet().spirit; }        // starting Guardian Spirit pair for class runs
void RlCfgSet(const RlCfg& c) { AcquireSRWLockExclusive(&g_cfgLock); g_cfg = RlCfgFit(c); ReleaseSRWLockExclusive(&g_cfgLock); }
// The settings back to their defaults, hud = only how the HUD looks. Not the player's run code.
template <class F> void RlCfgEach(bool hud, F&& f) { for (int i = 0; i < kRlCfg; ++i) if (i != 3 && (!hud || (i >= 4 && i <= 7) || i >= 16)) f(i); }
int RlCfgDiffer(bool hud) { RlCfg c = RlCfgGet(), d; int k = 0; RlCfgEach(hud, [&](int i) { k += RlCfgAt(c, i) != RlCfgAt(d, i); }); return k; }
void RlCfgReset(bool hud) { RlCfg c = RlCfgGet(), d; RlCfgEach(hud, [&](int i) { RlCfgAt(c, i) = RlCfgAt(d, i); }); RlCfgSet(c); }  // the worker writes it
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
