// page_defaults_menu.h - One boss's own settings and their defaults, for "Reset this page" and "Reset this mod" (shared/abi/reset_abi.h; the owner is
// bossrush/reset_owner.h). Only settings, never travel, a fight, a refill or a delete. Included inside the rematch UI namespace after Items.
template <class F> void EachSetting(int group, F&& f) {  // group -1 = all
    for (int i = 0; i < kConfigN; ++i) {
        const auto& d = kConfigSettings[i];
        if ((group < 0 || d.group == group) && d.kind != setting_ui::Kind::Manual && !brmenu::RemovedSwitch(d.section, d.key)) f(i, d);  // B8: a removed switch is not listed
    }
}
// Any thread: straight in the ini, not in the open page (it reads the file again within a second, UiFill). The gear row is the Trips tool's: it is in the Fight options.
template <class F> int EachIni(F&& f) {
    int k = 0;
    EachSetting(-1, [&](int i, const auto& d) {
        if (OwnedRow(i)) return;
        const std::wstring sec(d.section, d.section + strlen(d.section)), key(d.key, d.key + strlen(d.key)), def(d.initial, d.initial + strlen(d.initial));
        wchar_t now[64];
        GetPrivateProfileStringW(sec.c_str(), key.c_str(), def.c_str(), now, 64, IniPath());
        if (def != now) k += f(sec.c_str(), key.c_str(), def.c_str());
    });
    return k;
}
int OnePageDiffer(int page) {
    if (!page) return EachIni([](const wchar_t*, const wchar_t*, const wchar_t*) { return 1; });
    if (page == uActions) return RowStaged(g_uiBoss, nullptr, nullptr, nullptr) ? StagedFinal() != 0 : -1;
    if (page < uSettingFirst || page >= uSettingFirst + kConfigGroupN) return -1;
    int k = 0;
    EachSetting(page - uSettingFirst, [&](int i, const auto& d) { k += (!OwnedRow(i) || OwnedListed(i)) && g_configValues.values[(size_t)i].text != d.initial; });
    return k;
}
int OnePageReset(int page) {
    if (!page) return EachIni([](const wchar_t* sec, const wchar_t* key, const wchar_t* def) { return WritePrivateProfileStringW(sec, key, def, IniPath()) ? 0 : 1; });
    if (page == uActions) { StagedFinalSet(0); return 0; }
    EachSetting(page - uSettingFirst, [](int i, const auto& d) {
        if (OwnedRow(i)) { OwnedSet(i, d.initial); return; }
        if (g_configValues.values[(size_t)i].text == d.initial) return;
        g_configValues.values[(size_t)i] = {d.initial, true};
        ApplyLiveSetting(i);  // B8 (audit M27): the live rows take effect at once
    });
    SaveUiSettings();  // as after an edit; it says itself when it fails
    return OnePageDiffer(page);
}
