// tr_fight_options.h - Boss Practice's row "Fight options" and its page: the shared one (common/fight_options.h). The boss rules are the Bosses tool's
// values, the rest Training's own through that tool. Included by tr_pages.h inside the Training menu namespace; its Reset: tr_page_defaults.h.
#pragma once
constexpr int uFight = fightopt::kPage;
bool FoGearSet(int on) { const N3TripsApi* t = Trips(); return N3_SVC_HAS(t, N3TripsApi, set_setting) && t->set_setting(N3TRIPS_SET_KEEP_GEAR, on) != 0; }
fightopt::Set FoSet() {
    const N3TripsApi* t = Trips();
    return {FavTool(), N3_SVC_HAS(t, N3TripsApi, set_setting) ? t->setting(N3TRIPS_SET_KEEP_GEAR) : -1, &FoGearSet, false, true};
}
bool FoChange(int item, int dir) {
    if (item != fightopt::kItOpen) {
        if (!fightopt::Change(FoSet(), item, dir, g_msg, sizeof g_msg)) return false;
        if (const int s = fightopt::CursorWish(); s >= 0) g_sel = s;  // a pasted code: other rows
        return true;
    }
    if (!dir) EnterPage(uFight);
    return true;
}
bool FoRowText(int item, bool sel, const char* mk, char* buf, size_t n, uint32_t* color) {
    bool dim;
    if (!fightopt::Text(FoSet(), item, mk, buf, n, &dim)) return false;
    *color = sel ? cWhite : dim ? cDim : cGray;
    return true;
}
