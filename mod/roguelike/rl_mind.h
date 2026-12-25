// rl_mind.h - Roguelike: the combo with Enemy AI. Tells the Combat tool's service "runmind" how the enemies of a full run fight, from the start of the run (long before its first
// room) to its end. Enemy AI reads it there; no word there (no run, or the combo is off) = Enemy AI does what its own switch says. The mod's .cpp has RlMindIsOn: the combo's switch.
// Numbers: rl_mind_calc.h. Included inside the mod's namespace after rl_driver.h.
#pragma once
const N3RunMindApi* g_mind = nullptr;  // ToolsBind
void RlMindTick(uint64_t now) {  // the worker, every pass
    static bool on = false, told = false; static uint64_t at = 0; static N3RunMind was;
    if (!g_mind) return;
    const RlRun& g = g_rl;
    const bool run = g.state != kRlOff && g.state != kRlLeaving;
    if (!run) told = false;
    if (!run || !RlMindIsOn(now)) { if (on) { on = false; g_mind->want(RL_OWNER, nullptr); } return; }
    const int speed = g.r.phase == rl::kPhNone || !g.r.now.hard.speedPct ? 0 : g.r.now.hard.speedPct + 2 * g.tier;  // as the room's list has it (rl::ListOf)
    const N3RunMind m = rl::MindOf(g.tier, g.r.phase == rl::kPhNone ? 0 : rl::LoopOf(g.r), speed);
    if (on && now >= at && now - at < 1000 && !memcmp(&m, &was, sizeof m)) return;
    if (!told) { told = true; const char* const no = rl::MindWhyNot(g_mind->state()); Log(RL_OWNER ": smarter enemies in this run: %s", no ? no : "yes"); }
    on = true; at = now; was = m; g_mind->want(RL_OWNER, &m);
}
