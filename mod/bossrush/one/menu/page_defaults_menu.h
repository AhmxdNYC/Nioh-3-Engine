// #83530: reset only this page's mutable controls; never invoke travel, fight, refill or delete actions.
// Included inside rematch UI namespace after Items; the caller owns confirmation and row rendering.
bool PageHasDefaults(int page) {
    return page == fightopt::kPage || (page >= uSettingFirst && page < uSettingFirst + kConfigGroupN) ||
        (page == uActions && RowStaged(g_uiBoss, nullptr, nullptr, nullptr))
        ;
}
bool ResetPageDefaults() {
    const int page = g_uiPages.page;
    if (!PageHasDefaults(page)) return false;
    bool ok = true;
    if (page >= uSettingFirst && page < uSettingFirst + kConfigGroupN) {
        bool needRestart = false;
        for (int i = 0; i < kConfigN; ++i) {
            const auto& d = kConfigSettings[i];
            if (d.group != page - uSettingFirst || d.kind == setting_ui::Kind::Manual || brmenu::RemovedSwitch(d.section, d.key)) continue;  // B8: not listed
            if (OwnedRow(i)) { needRestart |= OwnedSet(i, d.initial); continue; }
            g_configValues.values[(size_t)i] = {d.initial, true};
            if (!ApplyLiveSetting(i)) needRestart = true;  // B8 (audit M27): the live rows take effect at once
        }
        SaveUiSettings(); // same async persistence as an individual edit
        snprintf(g_msg, sizeof g_msg, needRestart ? "Page defaults restored. Startup preferences apply after restarting the game." : "Page defaults restored and applied.");
        return true;
    }
    if (page == fightopt::kPage) ok = FightReset();
    if (page == uActions) StagedFinalSet(0);
    snprintf(g_msg, sizeof g_msg, ok ? "Page defaults restored." :
        "Some page defaults could not be applied: Fight options need Training turned on.");
    return ok;
}
