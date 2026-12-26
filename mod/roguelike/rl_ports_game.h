// rl_ports_game.h - Roguelike: rl_ports.h in the running game. Included inside the mod's namespace after rl_driver.h's tables; the mod includes rl_kit_game.h
// before its namespace where that file exists. Without the Trips tool's version 18 or without the kit nothing here answers, and no run starts.
#pragma once

#if N3_TRIPS_VERSION >= 18
static_assert(kHsNone == N3RUN_NONE && kHsSaving == N3RUN_SAVING && kHsComing == N3RUN_COMING && kHsIn == N3RUN_IN && kHsLeaving == N3RUN_LEAVING && kHsBroken == N3RUN_BROKEN, "trips_abi.h changed");
void RlHoldFind(RlHold* h) {
    if (!N3_SVC_HAS(g_trips, N3TripsApi, run_end) || !g_trips->run_begin || !g_trips->run_state || !g_trips->run_ready || !g_trips->run_end) return;
    h->begin = g_trips->run_begin; h->state = g_trips->run_state; h->ready = g_trips->run_ready; h->end = g_trips->run_end; h->refusal = g_trips->last_refusal;
#if N3_TRIPS_VERSION >= 19
    static_assert(N3RUN_OWN_GEAR == kRlOwnGear, "trips_abi.h changed");
    if (N3_SVC_HAS(g_trips, N3TripsApi, run_begin_as)) h->begin_as = g_trips->run_begin_as;  // an older tool would not know what to leave alone
#endif
}
#else
void RlHoldFind(RlHold*) {}  // this build's Trips tool cannot protect the saves during a run
#endif

#if __has_include("rl_kit_game.h")
int RlKitReady(void*) { return N3_SVC_HAS(g_trips, N3TripsApi, refill_parts) && RlMayTouch() ? g_ports.hold.ready(RL_OWNER) : 0; }  // 1 or 2 as it is: the kit asks for each order which of them it needs
int RlKitRefill(void*, uint32_t parts) { return g_trips->refill_parts(RL_OWNER, parts); }
void RlKitLog(void*, const char* line) { Log(RL_OWNER ": %s", line); }
int RlKitFind() {  // 0 = no run: without gear and stats there is no class to start with, and that has to be known before the player's things are put away
    rl::kit::KitInit({nullptr, RlKitReady, RlKitRefill, RlKitLog, [](void*) { return (int)RlOwns(); }});
    const int can = rl::kit::KitFind(), need = rl::kit::kCanGear | rl::kit::kCanStats;
    return (can & need) == need ? can : 0;
}
bool RlKitOffers(int kind, uint16_t gameId) {  // gameId: a skill's own number for kItSkill
    const int can = rl::kit::KitCan();
    if (kind == rl::kItArt) return can & rl::kit::kCanSkills;
    if (kind == rl::kItSkill && !(can & rl::kit::kCanSkillActive))  // one that has to be switched on as well
        for (int d = rl::kArtDefs; d < rl::kDefs; ++d) if (rl::DefAt(d).kind == rl::kItSkill && rl::DefAt(d).skillId == gameId && rl::DefAt(d).amount) return false;
    if (kind == rl::kItSkill) return (can & rl::kit::kCanSkills) && rl::kit::KitSkillNew(gameId);  // one he has already would be an empty door
    if (kind == rl::kItTool) return (can & rl::kit::kCanNinjutsu) && (can & rl::kit::kCanSkills);  // a tool is learned, not carried
    if (kind == rl::kItTalisman) return (can & rl::kit::kCanTalismans) && rl::kit::KitMayHave(gameId);
    if (kind == rl::kItCore) return (can & rl::kit::kCanCores) && rl::kit::KitMayHave(gameId);
    if (kind == rl::kItRanged || kind == rl::kItAccessory) return (can & rl::kit::kCanGear) && rl::kit::KitMayHave(gameId);
    return true;
}
bool RlKitOwn(n3run::PickOwn* o, int* level, int* stat) {
    static rl::kit::OwnNow n; n = rl::kit::OwnNow{};  // game thread
    if (!rl::kit::KitOwn(&n)) return false;
    *o = n.own; *level = n.level; for (int i = 0; i < rl::kStats; ++i) stat[i] = n.stat[i];
    return true;
}
int RlPadShow() {  // a controller's buttons as everywhere in our menu
    const int s = N3_SVC_HAS(g_menuState, N3MenuStateApi, button_style) && g_menuState->button_style ? g_menuState->button_style() : -1;
    return s == 0 ? rl::kKsXbox : s == 1 ? rl::kKsPlayStation : s == 2 ? rl::kKsNintendo : 0;
}
bool RlKitCombos(rl::Combos* c) { return rl::kit::KitCombos(c, RlPadShow()); }
bool RlKitMoves(rl::MvNow* o, int weapon, int style, int stance) { return rl::kit::KitMoves(o, weapon, style, stance, RlPadShow()); }
void RlKitBind(RlKit* k) { k->own = RlKitOwn; k->combos = RlKitCombos; k->movesFind = rl::kit::KitMovesFind; k->moves = RlKitMoves; k->find = RlKitFind; k->offers = RlKitOffers; k->clear = rl::kit::KitClear; k->act = rl::kit::KitDo; k->purse = rl::kit::KitPurse; k->pay = rl::kit::KitPay; k->spiritHigh = rl::kit::KitSpiritHigh; k->usedTalisman = rl::kit::KitUsedTalisman; k->gauges = [] { return (rl::kit::KitCan() & rl::kit::kCanSpiritGauge) != 0; }; k->stays = rl::kit::KitStays; k->lostAt = rl::kit::KitLostAt; k->above = rl::kit::KitAbove; }
#else
void RlKitBind(RlKit*) {}
#endif

void RlPortsFind(RlPorts* p) {
    if (g_trips && !p->hold.Here()) RlHoldFind(&p->hold);
    if (!p->kit.Here()) RlKitBind(&p->kit);
}
const std::vector<n3cat::Row>& RlRows() {  // the worker only. Empty = no catalogue (yet)
    static std::vector<n3cat::Row> rows;
    if (rows.empty()) { std::string t; if (n3cat::CatalogueText(g_core, t) && n3cat::ParseCatalogue(t, rows) <= 0) rows.clear(); }
    return rows;
}
uint32_t RlOwns() { return (N3OwnsDlcBit(8) == 1 ? 1u : 0u) | (N3OwnsDlcBit(9) == 1 ? 2u : 0u); }
uint32_t RlMaps() { return N3OwnsDlcBit(8) == 1 ? rl::kMapsAll : rl::kMapsBase; }
// Where the arena's own boss stands: in its middle. A Picture Scroll has a spot of its own. Both are on the ground: a little above it, and he lands
bool RlPlace(const char* id, float* pos, int* world) {
    for (const n3cat::Row& r : RlRows()) {
        if (strcmp(r.id, id)) continue;
        const float* at = r.route == n3cat::kE ? r.warp : r.bossOk ? r.boss : r.arenaOk ? r.arena : nullptr;
        if (!at || r.world <= 0 || (at[0] == 0.f && at[2] == 0.f)) return false;
        pos[0] = at[0]; pos[1] = at[1] + (at == r.arena ? 0.f : 80.f); pos[2] = at[2]; pos[3] = r.warp[3]; *world = r.world;
        return true;
    }
    return false;
}
// the spot in the middle of that scroll's arena, out of the boss catalogue
bool RlArena(int index, N3ScrollArenaReq* q, char* name, int cap) {
    for (const n3cat::Row& r : RlRows()) {
        if (r.route != n3cat::kE || r.emakiIndex != index || !r.storyMission) continue;
        const n3cat::WaveNudge n = n3cat::WaveNudgeAt(n3cat::WaveWakeStep(r));
        snprintf(name, (size_t)cap, "Roguelike");
        memset(q, 0, sizeof *q);
        q->size = sizeof *q; q->mission = r.storyMission; q->record = r.emakiIndex; q->offset[0] = n.dx; q->offset[1] = n.dy; q->offset[2] = n.dz; q->name = name;
        snprintf(q->owner, sizeof q->owner, "%s", RL_OWNER);
        return true;
    }
    return false;
}
