// trip_trace.h - the phases of one Boss Rush trip / fight as the RUSHTRACE lines name them, and the loading-cover count. Pure, no game
// access. Shared by the Trips tool (tools/trips: its trace and the host Trace(phase) call, shared/abi/trips_host_abi.h) and Training
// (training_rush_flow.h prints them). MOVED from tools/trips/trips_calc.h (C2, rule 12: a Trips calc edit must not rebuild Training).
#pragma once
// Trace phases of one Boss Rush trip / fight (RUSHTRACE lines; tests check the order of a single-load fight).
enum { RT_IDLE = 0, RT_TRAVEL_POSTED, RT_COVER_ON, RT_WORLD_SWITCH, RT_ARRIVED, RT_HOLD, RT_PLACED, RT_SPAWNED, RT_RELEASED, RT_COVER_OFF,
       RT_FIGHT, RT_LOST, RT_WON, RT_ENDED, RT_COUNT };
static inline const char* RushTracePhaseName(int p) {
    static const char* const n[RT_COUNT] = {"idle", "entry posted", "cover on", "world switch", "arrived", "hold", "placed", "boss spawned",
                                            "control released", "cover off", "fight", "lost", "won", "ended"};
    return p >= 0 && p < RT_COUNT ? n[p] : "?";
}
// The number of loading covers one rush fight showed: each cover on after an off counts once (a re-armed cover while it is on does not).
typedef struct { int on, covers; } RushCoverCount;
static inline void RushCoverStep(RushCoverCount* c, int on) {
    if (on && !c->on) ++c->covers;
    c->on = on != 0;
}
