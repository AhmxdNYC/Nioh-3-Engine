// bossrush_migrate.h - the one-time copy of Boss Rush's data out of Boss Rematch's files (rules: bossrush_migrate_calc.h).
// Runs once on the Boss Rush worker before anything reads a Boss Rush file. Copies, never moves: Boss Rematch's files stay as they were.
// Included by bossrush.cpp inside namespace bossrush (after bossrush_base.h).
void RushMigrate() {
    using namespace brush;
    if (GetPrivateProfileIntW(kMigSection, kMigMarker, 0, IniPath()) == 1) return;
    const std::wstring own = std::wstring(g_wroot) + L"Mods\\BossRematch\\", root = g_wroot;
    int copied = 0;
    for (const MigFile& f : kMigFiles) {
        const std::wstring dst = DataPath(f.newName), a = own + f.oldName, b = root + f.oldName;
        const MigSrc src = MigPick(FileThere(dst), FileThere(a), FileThere(b));
        if (src == kMigNone) continue;
        const std::wstring& from = src == kMigOwn ? a : b;
        bool ok;
        if (f.favorites) {
            std::string text;
            const std::string keep = ReadText(from, text) ? MigFavorites(text) : std::string();
            ok = keep.empty() || WriteTextAtomic(dst, keep);  // no Training-list marks: nothing to carry over
        } else {
            ok = CopyFileW(from.c_str(), dst.c_str(), TRUE) != FALSE;
        }
        copied += ok ? 1 : 0;
        Log("BossRush: migrate %ls -> %ls: %s", from.c_str(), f.newName, ok ? "copied" : "FAILED (kept the old file; Boss Rush starts empty)");
    }
    // [BossRush] HudX / HudY / HudScale / ResultShowMs: Boss Rematch's ini (its folder, then the root) -> Nioh3BossRush.ini
    std::wstring oldIni = own + kMigOldIni;
    if (!FileThere(oldIni)) oldIni = root + kMigOldIni;
    if (FileThere(oldIni)) {
        for (const wchar_t* key : kMigIniKeys) {
            wchar_t nv[64] = L"", ov[64] = L"";
            GetPrivateProfileStringW(kMigSection, key, L"", nv, 64, IniPath());
            GetPrivateProfileStringW(kMigSection, key, L"", ov, 64, oldIni.c_str());
            if (!MigIniKey(nv[0] != 0, ov[0] != 0)) continue;
            WritePrivateProfileStringW(kMigSection, key, ov, IniPath());
            ++copied;
            Log("BossRush: migrate [BossRush] %ls = %ls from %ls", key, ov, oldIni.c_str());
        }
    }
    // [BossAI] RushMoveCancel: Training's ini (its folder, then the root) -> Nioh3BossRush.ini [BossRush] MoveCancel
    {
        std::wstring trIni = root + kMigTrDir + kMigTrIni;
        if (!FileThere(trIni)) trIni = root + kMigTrIni;
        wchar_t nv[16] = L"", ov[16] = L"";
        GetPrivateProfileStringW(kMigSection, kMoveCancelKey, L"", nv, 16, IniPath());
        if (FileThere(trIni)) GetPrivateProfileStringW(kMigTrSection, kMigTrKey, L"", ov, 16, trIni.c_str());
        if (MigIniKey(nv[0] != 0, ov[0] != 0)) {
            WritePrivateProfileStringW(kMigSection, kMoveCancelKey, ov, IniPath());
            ++copied;
            Log("BossRush: migrate [BossAI] RushMoveCancel = %ls from %ls -> [BossRush] MoveCancel", ov, trIni.c_str());
        }
    }
    WritePrivateProfileStringW(kMigSection, kMigMarker, L"1", IniPath());
    Log("BossRush: one-time move from Boss Rematch's files done (%d item%s carried over); [BossRush] Migrated=1", copied, copied == 1 ? "" : "s");
}
