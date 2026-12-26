// rl_scenes.h - Roguelike: moments of a run made by the real run content (rl_run_calc.h), for the tests of the page and of the pictures (rl_page_test.cpp) and for the
// stand-in mod that shows the page in the real menu (rl_page_look.cpp). No game, no run loop.
#pragma once
#pragma warning(disable : 4505)  // shared drawing helpers the pictures do not use
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>
#include "../../shared/page_kit.h"
#include "../../shared/hud_place.h"
#include "../../common/run_watch_calc.h"
#include "../../common/run_cards_offer_calc.h"
#include "../rl_driver_calc.h"
#include "../rl_records_calc.h"
#include "../rl_show_draw.h"
#include "rl_art_rows.h"
static char g_dir[MAX_PATH] = ".";

namespace roguelike {
#include "../rl_view.h"
#include "../rl_config.h"
#include "../rl_page.h"
#include "../rl_play.h"

enum Scene : int { kScNone = 0, kScAgain, kScCode, kScLeaving, kScPick, kScDoors, kScGear, kScFight, kScHold, kScTwo, kScSecond, kScRest, kScenes };  // two: both places are full; second: into the empty one
struct Shot { RlView v; rl::Run r; rl::Records rec; RlCfg c; n3run::PickFace gear[3]; rl::Shop shop; int64_t have = 0; int took = -1, starts = 0, agains = 0, leaves = 0, took3 = -1; char list[256] = "", next[96] = ""; } g_shot;

inline rl::Run Played(int code, int cls, int rooms, bool gear) {  // the first door that is a card or an art, every find taken; gear: stops at the next find
    rl::Run r; rl::Orders o; rl::RunStart(r, code, cls, 0, 1, o, rl::kLevelCap);
    for (int i = 0; ; ++i) {
        if (i >= rooms && !gear) return r;
        int d = 0; for (int k = 0; k < rl::kDoors; ++k) if (r.door[k].reward[0].item.kind == rl::kItCard) d = k;
        rl::RunEnter(r, d); rl::RunClear(r, o);
        if (i >= rooms) return r;
        rl::RunGear(r, i % 3 != 1, o);
    }
}
inline void Faces() {  // as RlViewFaces of the run loop
    Shot& s = g_shot; RlView& v = s.v;
    for (int i = 0; i < v.choice; ++i) {
        if (v.state == kRlShop) v.face[i] = rl::ShopFace(s.r, s.shop, i, s.have, true);
        else if (v.state == kRlDoors && i >= rl::kDoors) v.face[i] = rl::ShopRow(s.r, s.have);
        else if (v.state == kRlDoors) { v.face[i] = rl::DoorFace(s.r, i, v.combos); rl::DoorLine(s.r, i, v.combos, v.more[i], sizeof v.more[i]); }
        else if (v.state == kRlGear) v.face[i] = s.gear[i];
        else if (v.state == kRlPick) v.face[i] = rl::WeaponFace(v.cls, 0, i, v.combos);
    }
}
inline void SetScene(int scene) {
    Shot& s = g_shot; s = Shot{};
    RlView& v = s.v; v.code = 42810; v.combos = TestCombos(1);
    if (scene >= kScAgain) {
        RlEndInfo& e = v.end; e.have = e.died = true; e.rooms = 23; e.bosses = 4; e.code = 7315; e.ms = 1112000; e.no = 1; e.cls = rl::kWarrior; e.tier = 0; snprintf(e.why, sizeof e.why, "you died");
        const auto put = [&](int cls, int tier, int help, int rooms, int bosses, int64_t ms, int code, int runs, const char* day) {
            rl::Record r; r.cls = cls; r.tier = tier; r.assisted = help; r.rooms = rooms; r.bosses = bosses; r.ms = ms; r.code = code; r.runs = runs; snprintf(r.date, sizeof r.date, "%s", day); rl::RecordPut(s.rec, r); };
        put(rl::kWarrior, 0, 0, 31, 6, 1784300, 42810, 9, "2026-12-25"); put(rl::kShinobi, 0, 0, 18, 3, 1021400, 118, 4, "2026-12-25"); put(rl::kShinobi, 2, 0, 9, 1, 611900, 90211, 2, "2026-12-26");
        put(rl::kMage, 0, 0, 12, 2, 803000, 5150, 1, "2026-12-26"); put(rl::kMage, 0, 1, 40, 8, 2602000, 5150, 1, "2026-12-26");
    }
    if (scene == kScCode) s.c.code = 42810;
    if (scene == kScLeaving) { v.state = kRlLeaving; v.again = true; }
    if (scene == kScRest) { v.state = kRlRest; v.here = true; }
    if (scene == kScHold) v.state = kRlHold;
    if (scene == kScPick) { v.state = kRlPick; v.choice = 8; }
    if (scene == kScTwo || scene == kScSecond) {
        s.c.cls = v.cls = rl::kShinobi; v.ms = 734000; v.state = kRlGear; rl::Orders o; s.r = Played(42810, rl::kShinobi, 12, false); const int a = s.r.weapon[0].weapon, b = a == rl::kOdachi ? rl::kSword : rl::kOdachi, f = a == rl::kFists ? rl::kAxe : rl::kFists;
        s.r.second[0] = rl::Item{}; s.r.drop = rl::MakeWeapon(scene == kScTwo ? f : b, 0, 30); s.r.drop.fx = rl::kFxSwapHit; s.r.drop.place = 1;
        if (scene == kScTwo) { rl::WearWeapon(s.r, rl::MakeWeapon(b, 0, 28), o, 1); s.r.drop.place = -1; }
        v.choice = rl::GearRows(s.r); for (int i = 0; i < v.choice; ++i) s.gear[i] = rl::GearFace(s.r, i, v.combos);
        rl::BossLine(s.r, v.line, sizeof v.line); snprintf(s.next, sizeof s.next, "%s", v.line); rl::GearLine(s.r, v.combos, "", s.list, sizeof s.list); v.room = s.r.room; v.bosses = s.r.bosses; v.loop = rl::LoopOf(s.r);
    }
    if (scene >= kScDoors && scene <= kScFight) {
        s.c.cls = v.cls = rl::kShinobi; v.ms = 734000;
        s.r = Played(42810, rl::kShinobi, 12, scene == kScGear);
        if (scene == kScDoors) { v.state = kRlDoors; v.choice = 3; }
        if (scene == kScGear) { v.state = kRlGear; v.choice = 2; for (int i = 0; i < 2; ++i) s.gear[i] = rl::GearFace(s.r, i, v.combos); }
        if (scene == kScFight) { v.state = kRlFight; rl::RunEnter(s.r, 0); rl::RoomTitle(s.r.now, v.title, sizeof v.title); v.left = 3; } else { rl::BossLine(s.r, v.line, sizeof v.line); snprintf(s.next, sizeof s.next, "%s", v.line); }
        v.room = s.r.room; v.bosses = s.r.bosses; v.loop = rl::LoopOf(s.r);
    }
    Faces();
    RlCfgSet(s.c); g_rlpDigit = 0;
}
inline void SceneData() {
    g_rlp = RlPageData{[] { return g_shot.v; }, [](rl::Run* o) { *o = g_shot.r; }, [](rl::Records* o) { *o = g_shot.rec; }, RlCfgGet, RlCfgSet, [](const RlCfg&) { ++g_shot.starts; },
                       [](bool on, const RlCfg&) { ++g_shot.agains; g_shot.v.again = on; }, [](int i) { g_shot.took3 = i; }, [] { ++g_shot.leaves; }, [] { return 12345; }};
    n3pk_init(&g_rlPageKit, &kRlPageDef);
}
}  // namespace roguelike
