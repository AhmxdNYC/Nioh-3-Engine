// dev_ini.h - developer switches (test overrides, extra logs) live in Nioh3EnemyAI_dev.ini next to the DLL, not in Nioh3EnemyAI.ini. No release has
// that file, so a player never sees these keys: without it every switch reads its default (0 = off).
// [Debug] ForceAudit = one line per forced move; [SecondWind] TestAlwaysWin = every pack roll is won.
#pragma once
static int DevIniInt(const char* sec, const char* key, int def) { char p[MAX_PATH]; AiPath(p, sizeof p, "Nioh3EnemyAI_dev.ini"); return (int)GetPrivateProfileIntA(sec, key, def, p); }
static int g_ai_audit;
