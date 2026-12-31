// bossrush_pass.h - one pass of the worker of a mod with runs of bosses (~33 ms, or at once when its page wakes it): the run, the cards, the page.
// Included by the mod's .cpp inside namespace bossrush (last).
std::atomic<bool> g_offDone{false};  // the off steps ran for the current off period
// the mod was turned off: the run ends, the modifiers go stock, the card hides, the tools are released, the tab goes away.
void TurnedOff() {
    if (g_rush.Active()) RushEnd(brush::kAborted, BR_NAME " turned off");
    g_startWait.Cancel();
    RushModsSend(false, Ms());
    RushSceneClose(BR_NAME " turned off");
    RushCardPadOff();
    if (g_overlay && g_overlay->card) g_overlay->card(nullptr);
    RushHoldSet(0);
    if (g_summon && g_summon->despawn_owner) g_summon->despawn_owner(BR_ID, 0);
    ToolsHold(false);
    Log(BR_LOG ": turned off ([Mods] " BR_ID "=0): run ended, modifiers stock, card hidden, tools released");
}
// after the game's code is there and before the first pass
void RushPassInit() { RushCatalogueLoad(); }
void RushPass() {
    ToolsBind();
    if (RushHostWhy()) {  // the mod does something else now (Roguelike's full run): the end of the last run is over, nothing waits to start
        if (g_rushScene.open || g_rushEndCard.open) RushSceneClose("something else began");
        g_startWait.Cancel();
    }
    if (On()) {
        g_offDone.store(false);
        RushArenaTick(Ms());
        RushTickImpl();
        RushStartWaitTick(Ms());
    } else if (!g_offDone.exchange(true)) {
        TurnedOff();
    }
    RushPickTick(Ms());  // on or off: nothing of the cards outlives the run
}
