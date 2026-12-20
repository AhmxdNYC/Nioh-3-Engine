// The one-time Training-sync fix (mod/shared/n3_sync_migrate.h): a 0 the old Training sync wrote goes back on once, then never again.
#include <cstdio>
#include <string>
#include "../../shared/n3_sync_migrate.h"

static int g_n, g_bad;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static std::wstring Tmp(const wchar_t* name) {
    wchar_t d[MAX_PATH]; GetTempPathW(MAX_PATH, d);
    std::wstring p = std::wstring(d) + name; DeleteFileW(p.c_str()); return p;
}
static void Put(const std::wstring& p, const char* text) { FILE* f = _wfopen(p.c_str(), L"wb"); if (f) { fputs(text, f); fclose(f); } }
static int On(const std::wstring& p, const wchar_t* k) { return (int)GetPrivateProfileIntW(L"Mods", k, -1, p.c_str()); }

int main() {
    CHECK(n3mig::ShouldReset(0, 0) && !n3mig::ShouldReset(1, 0) && !n3mig::ShouldReset(-1, 0) && !n3mig::ShouldReset(0, 1) && !n3mig::ShouldReset(0, -1));
    {   // the old sync's leftovers: both back on, Training stays off; a second run does nothing
        const std::wstring p = Tmp(L"n3mig_a.ini");
        Put(p, "[Mods]\r\nTraining=0\r\nEnemyAI=0\r\nBossInsert=0\r\nStyleMeter=0\r\n");
        CHECK(n3mig::Apply(p.c_str()) == 2);
        CHECK(On(p, L"Training") == 0 && On(p, L"EnemyAI") == 1 && On(p, L"BossInsert") == 1 && On(p, L"StyleMeter") == 0);
        CHECK(GetPrivateProfileIntW(L"Migrations", L"TrainingAddOnSync", 0, p.c_str()) == 1);
        WritePrivateProfileStringW(L"Mods", L"EnemyAI", L"0", p.c_str());  // the player's own choice afterwards
        CHECK(n3mig::Apply(p.c_str()) == -1 && On(p, L"EnemyAI") == 0);
        DeleteFileW(p.c_str());
    }
    {   // Training on: an EnemyAI=0 is the player's; only the stamp is written
        const std::wstring p = Tmp(L"n3mig_b.ini");
        Put(p, "[Mods]\r\nTraining=1\r\nEnemyAI=0\r\n");
        CHECK(n3mig::Apply(p.c_str()) == 0 && On(p, L"EnemyAI") == 0 && On(p, L"BossInsert") == -1);
        CHECK(GetPrivateProfileIntW(L"Migrations", L"TrainingAddOnSync", 0, p.c_str()) == 1);
        DeleteFileW(p.c_str());
    }
    {   // no ini yet: the stamp creates it, so a later Training=0 + EnemyAI=0 is never undone
        const std::wstring p = Tmp(L"n3mig_c.ini");
        CHECK(n3mig::Apply(p.c_str()) == 0 && GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES);
        WritePrivateProfileStringW(L"Mods", L"Training", L"0", p.c_str()); WritePrivateProfileStringW(L"Mods", L"EnemyAI", L"0", p.c_str());
        CHECK(n3mig::Apply(p.c_str()) == -1 && On(p, L"EnemyAI") == 0);
        DeleteFileW(p.c_str());
    }
    // Boss Rematch split: BossRematch=0 -> SoulCores / BossRush off where the key is missing; own stamp; never again
    CHECK(n3mig::ShouldTurnOff(0, false) && !n3mig::ShouldTurnOff(0, true) && !n3mig::ShouldTurnOff(1, false) && !n3mig::ShouldTurnOff(-1, false));
    {
        const std::wstring p = Tmp(L"n3mig_d.ini");
        Put(p, "[Mods]\r\nBossRematch=0\r\nSoulCores=1\r\n");
        CHECK(n3mig::ApplyBossRematchSplit(p.c_str()) == 1);
        CHECK(On(p, L"SoulCores") == 1 && On(p, L"BossRush") == 0 && On(p, L"BossRematch") == 0);
        CHECK(GetPrivateProfileIntW(L"Migrations", L"BossRematchSplit", 0, p.c_str()) == 1);
        WritePrivateProfileStringW(L"Mods", L"BossRush", L"1", p.c_str());  // the player turns it on afterwards
        CHECK(n3mig::ApplyBossRematchSplit(p.c_str()) == -1 && On(p, L"BossRush") == 1);
        CHECK(n3mig::Apply(p.c_str()) == 0);  // the two stamps are separate
        DeleteFileW(p.c_str());
    }
    {   // Boss Rematch on (or no key): nothing changes, only the stamp
        const std::wstring p = Tmp(L"n3mig_e.ini");
        Put(p, "[Mods]\r\nTraining=0\r\n");
        CHECK(n3mig::ApplyBossRematchSplit(p.c_str()) == 0 && On(p, L"SoulCores") == -1 && On(p, L"BossRush") == -1);
        Put(p, "[Mods]\r\nBossRematch=1\r\n");
        CHECK(n3mig::ApplyBossRematchSplit(p.c_str()) == 0 && On(p, L"SoulCores") == -1);
        DeleteFileW(p.c_str());
    }
    {   // an empty value is a key the player has: left alone
        const std::wstring p = Tmp(L"n3mig_f.ini");
        Put(p, "[Mods]\r\nBossRematch=0\r\nBossRush=\r\n");
        CHECK(n3mig::ApplyBossRematchSplit(p.c_str()) == 1 && On(p, L"SoulCores") == 0);
        DeleteFileW(p.c_str());
    }
    printf("sync_migrate_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad ? 1 : 0;
}
