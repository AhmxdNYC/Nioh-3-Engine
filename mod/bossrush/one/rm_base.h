// rm_base.h - what every file of the boss rematch engine (rematch.cpp, rm_*.cpp) includes: the add-on's and the shared headers, the row type,
// the colours. No state.
#pragma once
#include "common/addon.h"
#include "common/game_rvas.h"
#include "../../shared/gamerva.h"
#include "../../shared/pattern_skip.h"  // #163749: byte-guard misses -> one Report line
#include "boss_realm_gen.h"  // TASK #163556: catalogue row -> a boss of it has a Dark Realm (tools/bossai/gen_boss_realm.py)
#include "../../common/staged_start.h"
#include "rematch_core.h"
#include "gate_start_calc.h"
#include "../../common/list_pick_calc.h"  // the arena pick list
#include "../../common/trip_save.h"  // the save before a trip, the title screen (shared with the Trips tool)
#include "../../common/writer_calls.h"  // the save backups the game writes besides (the same)
#include "transition_cover.h"
#include "transition_native_read.h"
#include "../../menu_navigation.h"
#include "../../settings/store.h"
#include "../../n3engine/src/core_api.h"
#include "../../shared/report_ctx.h"  // report state as Core ctx keys: EngineFix's crash report reads them, never our exports
#include "../../common/tool_bind.h"  // G-br: the Bosses tool (hp_set) and the Fight Context keys
#include "fresh_mission_calc.h"  // Fight again directly: where the mission keeps its flags
#include "journey_calc.h"           // Boss Match difficulty: the Journey rules
#include "match_state_calc.h"  // the "match" service (shared/abi/match_abi.h)
#include "../../shared/abi/bosses_abi.h"
#include "../../shared/abi/gamestate_abi.h"
#include "../../shared/session_ctx.h"

#include <atomic>
#include <set>
#include <new>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "menu/menu_rules_calc.h"  // B8: removed switches, live settings
#include "../../shared/hud_place.h"     // 2.0.16-test11: Style Meter's place / size rule (its menu rows and the Boss Rush HUD)
#include "../../shared/trip_label_abi.h"  // the next trip's mode / names for the entry loading screen (trip_label_send.h)
#include "../../shared/abi/trips_abi.h"  // the Arena Trip tool (Nioh3Trips.dll) draws the entry loading screen (trip_label_send.h)
#include "../../common/dlc_read.h"  // mission record + HasDLC reads (shared with the Bosses tool)

namespace addon {
namespace rematch {
#include "trips_client.h"  // layers audit: the arena trips (return, leave, preload, label, gear guard) through the Trips tool
using rcore::Row;
constexpr uint32_t cWhite = 0xFFFFFF, cGray = 0xB4B4B4, cDim = 0x7A7A7A, cGreen = 0x6CFF6C, cYellow = 0x40E6FF, cOrange = 0x3C8CFF,
                   cCyan = 0xFFE08C, cRed = 0x5050FF;  // 0xBBGGRR (GDI COLORREF)
}  // namespace rematch
}  // namespace addon
