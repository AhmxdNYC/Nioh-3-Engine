// repeat_esc.h - [Repeat] whoever has seen you use the same MARTIAL ART MinReps times within WindowMs attacks faster: PctPerLevel per level, up to MaxLevel; it falls one level every HoldMs.
// Until 2026-12-31 weapon attacks counted, and loops of them, and everybody near got it (99 of the 140 times in his logs were weapon attacks: strings are normal play, user 09:57 "martial art spam should be focus of this work").
// Now only martial arts do, and only who has seen it himself (seen.h). It rides on the attack-speed hook of the combo pressure (pressure.h PrAggFor: added there, never above AggMax). Pure part: tests/ai/repeat_esc_test.c.
#ifndef REPEAT_ESC_H
#define REPEAT_ESC_H
#include <stdint.h>
typedef struct { int winMs, minReps, perLevelPct, maxLevel, holdMs; } ReCfg;
static inline int ReLevel(int lvl, uint32_t lastT, const ReCfg* c, uint32_t now) { if (lvl <= 0 || c->holdMs <= 0) return 0; const int l = lvl - (int)((now - lastT) / (uint32_t)c->holdMs); return l < 0 ? 0 : l; }   // falls one level per holdMs after the last repetition
static inline int ReBump(int lvl, uint32_t lastT, const ReCfg* c, uint32_t now) { const int l = ReLevel(lvl, lastT, c, now) + 1; return l > c->maxLevel ? c->maxLevel : l; }
#ifndef RX_PURE_ONLY
static int g_re_on; static ReCfg g_re_c = {7000, 3, 20, 3, 4000}; static uint32_t g_re_use; static volatile LONG g_re_nlog;
static void ReLoadIni(const char* ini) {
    g_re_on = GetPrivateProfileIntA("Repeat", "Enable", 0, ini) != 0; g_re_c.winMs = EcClamp((int)GetPrivateProfileIntA("Repeat", "WindowMs", 7000, ini), 1000, 30000); g_re_c.minReps = EcClamp((int)GetPrivateProfileIntA("Repeat", "MinReps", 3, ini), 2, 8);
    g_re_c.perLevelPct = EcClamp((int)GetPrivateProfileIntA("Repeat", "PctPerLevel", 20, ini), 0, 100); g_re_c.maxLevel = EcClamp((int)GetPrivateProfileIntA("Repeat", "MaxLevel", 3, ini), 0, 6); g_re_c.holdMs = EcClamp((int)GetPrivateProfileIntA("Repeat", "HoldMs", 4000, ini), 500, 60000);
    Log("REPEAT ini: Enable %d (needs [Pressure] Enable 1), the same martial art %d times in %d ms -> +%d%% attack speed per level for who has seen it, max level %d, held %d ms", g_re_on, g_re_c.minReps, g_re_c.winMs, g_re_c.perLevelPct, g_re_c.maxLevel, g_re_c.holdMs); }
#endif
#endif
