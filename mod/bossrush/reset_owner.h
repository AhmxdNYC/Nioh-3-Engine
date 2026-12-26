// reset_owner.h - Boss Rush's settings for "Reset to defaults" (shared/abi/reset_abi.h): the run's and the HUD's (common/boss_run/bossrush_reset.h), One boss's
// difficulty and its own pages (one/menu/page_defaults_menu.h). The Fight options are shared by several modes: an owner of their own (common/fight_options.h).
// Included by bossrush.cpp inside namespace bossrush (after one_boss.h).
const N3Reset* RushReset() { return pk::ResetOf(); }
int32_t BrDiffer(int32_t page) {
    if (!page) return RushDiffer() + (OneTier() != 0) + addon::OneDiffer(0);
    const int run = RushPageDiffer(page);
    return run >= 0 ? run : addon::OneDiffer(page);
}
int32_t BrReset(int32_t page) {
    if (page) return RushPageDiffer(page) >= 0 ? RushPageReset(page) : addon::OneReset(page);
    g_rushResetAsk = true;  // the worker's next pass
    if (g_pgWake) SetEvent(g_pgWake);
    if (OneTier()) OneTierSet(0);
    return addon::OneReset(0);
}
const char* BrBusy() { return g_rush.Active() ? "Not now: a run is on. Reset after it ends." : nullptr; }
constexpr N3ResetOwner kResetOwner = {sizeof kResetOwner, 0, BR_ID, BR_NAME, "Your own list, saved runs, records and the Fight options stay.", BrDiffer, BrReset, BrBusy};
void ResetStart() {
    static N3Reset fight;
    pk::ResetStart(&kResetOwner, Log);
    N3ResetStart(&fight, g_core, &fightopt::kOwner<RushFightSet>);
}
