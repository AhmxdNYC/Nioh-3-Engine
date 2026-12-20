// 2.0.28 one-time fix of the old Training sync (rule 13). Up to 2.0.27, turning Training off also wrote [Mods] EnemyAI=0 and
// BossInsert=0. Since 2.0.28 both are mods of their own with their own switch, so such a 0 was never the player's choice for that mod.
// Once per install: when [Mods] Training is 0 and EnemyAI / BossInsert is 0, that mod goes back to its shipped default (on, 1). Then
// [Migrations] TrainingAddOnSync=1 is stamped (the file is created if missing) so it never runs again, and a later Training=0 +
// EnemyAI=0 the player sets stays. One rule in three places: the game loader (this header), Mod Forge on Windows (Library.cs
// MigrateTrainingAddOnSync) and on Linux (shrine_lib.py migrate_training_addon_sync_text). Tests: n3engine/tests/sync_migrate_test.cpp,
// Forge Selftest, linux/test_shrine.py.
#pragma once
#include <windows.h>

namespace n3mig {
inline constexpr const wchar_t* kSection = L"Migrations";
inline constexpr const wchar_t* kKey = L"TrainingAddOnSync";
inline constexpr const wchar_t* kAddOns[] = {L"EnemyAI", L"BossInsert"};

// the rule on the two [Mods] values (-1 = key missing)
inline bool ShouldReset(int training, int addOn) { return training == 0 && addOn == 0; }

// Returns -1 when already stamped, else how many mods went back on (0..2). Writes the stamp in both cases where it runs.
inline int Apply(const wchar_t* ini) {
    if (GetPrivateProfileIntW(kSection, kKey, 0, ini) == 1) return -1;
    const int training = (int)GetPrivateProfileIntW(L"Mods", L"Training", -1, ini);
    int n = 0;
    for (const wchar_t* a : kAddOns)
        if (ShouldReset(training, (int)GetPrivateProfileIntW(L"Mods", a, -1, ini))) {
            WritePrivateProfileStringW(L"Mods", a, L"1", ini);
            ++n;
        }
    WritePrivateProfileStringW(kSection, kKey, L"1", ini);
    return n;
}

// 2.0.28 Boss Rematch split: Soul Cores and Boss Rush were part of Boss Rematch up to 2.0.27, so [Mods] BossRematch=0 had them off.
// Once per install ([Migrations] BossRematchSplit=1, its own stamp): BossRematch=0 -> SoulCores=0 / BossRush=0 where that key does not
// exist yet (a key the player already has is theirs and stays). Same rule in Library.cs MigrateBossRematchSplitText and shrine_lib.py
// migrate_boss_rematch_split_text.
inline constexpr const wchar_t* kSplitKey = L"BossRematchSplit";
inline constexpr const wchar_t* kSplitMods[] = {L"SoulCores", L"BossRush"};
inline bool ShouldTurnOff(int bossRematch, bool keyExists) { return bossRematch == 0 && !keyExists; }
// Returns -1 when already stamped, else how many mods were set off (0..2). Writes the stamp where it runs.
inline int ApplyBossRematchSplit(const wchar_t* ini) {
    if (GetPrivateProfileIntW(kSection, kSplitKey, 0, ini) == 1) return -1;
    const int br = (int)GetPrivateProfileIntW(L"Mods", L"BossRematch", -1, ini);
    int n = 0;
    for (const wchar_t* m : kSplitMods) {
        wchar_t v[8] = {0};
        GetPrivateProfileStringW(L"Mods", m, L"\x01", v, 8, ini);  // the default comes back only when the key is missing
        if (ShouldTurnOff(br, v[0] != 1)) { WritePrivateProfileStringW(L"Mods", m, L"0", ini); ++n; }
    }
    WritePrivateProfileStringW(kSection, kSplitKey, L"1", ini);
    return n;
}
}  // namespace n3mig
