// boss_catalog.h - the boss catalogue (tools plan S10 / 5, batch A2): one row per boss fight, parsed from the catalogue TSV
// (Nioh3BossRematch_bosses.tsv; the Bosses tool ships a copy and hands it out: boss_catalog_svc.h), plus the overlays
// (captured arena points, Training's arena table, verified results) and the pure row rules. C++17, pure: no game access.
// Moved verbatim out of bossrush/one/rematch_core.h (namespace rcore), which keeps the old names with `using namespace n3cat;`.
// Users: Boss Rematch (Boss Matches), Boss Rush, the Bosses tool. Row ids are the keys saved in players' lists and records: never
// change how an id is formed. DLC ownership / mission era game reads: common/dlc_read.h. Native entry gates: common/native_entry_gates_gen.h.
// Tests: bossrush's rematch harness and boss_rush_test (through rcore::), mod/tools/bosses/tests/catalog_test.cpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "dlc_text.h"
#if !defined(_MSC_VER) && !defined(sscanf_s)
#define sscanf_s sscanf  // MSVC's checked sscanf; the %f-only formats here take no buffer sizes
#endif

namespace n3cat {

enum Reach : uint8_t { kNoReach = 0, kReachField = 1, kReachArena = 2, kReachCarnage = 3 };  // how the player gets to a boss no mission belongs to (tools/boss_reach.py)
enum Route : uint8_t { kR = 0, kH = 1, kD = 2, kE = 3, kX = 4 };
inline const char* RouteName(Route r) {
    static const char* const n[] = {"replay", "hidden duel", "direct", "waves", "no route"};
    return n[r];
}

// DLC lock for one mission-record era byte (+0x160).
// 8 is the game's Keian / Hell Rising chapter tag (DLC1); 9 is Shimabara (DLC2).
// owns8 is System::HasDLC1 (bitset index 8), owns9 is System::HasDLC2 (bitset index 9): 1 owned, 0 not owned, -1 unreadable.
// A trial account is passed as 0, because that function returns false while IsTrial is set.
// An unreadable check does not invent a lock. This is not a boss-name list.
inline const char* DlcLockMessage(int era, int owns8, int owns9 = -1) {
    if (era == 8 && owns8 == 0) return "Buy DLC support Team Ninja!";
    if (era == 9 && owns9 == 0) return "Buy DLC support Team Ninja!";
    if (era == N3_ERA_MISSING) return N3_WHY_NOT_IN_GAME;
    return nullptr;
}
// The text of a blocked row (menu thread). A boss this game version does not have keeps his name.
inline const char* DlcLockRowName(const char* why = nullptr, const char* name = nullptr) {
    if (!why || strcmp(why, N3_WHY_NOT_IN_GAME) != 0) return "BUY DLC SUPPORT TEAM NINJA";
    static char row[128];
    snprintf(row, sizeof row, "%s%sNot in this game version", name ? name : "", name && *name ? " - " : "");
    return row;
}
// Direct item-master DLC flags (ItemMasterRow +0x186 IsDLC1 -> HasDLC1 bit 8, +0x187 IsDLC2 -> HasDLC2 bit 9;
// checked by Nioh3.exe 0x551190 on v2.02 / 0x313204 on DLC2).
inline const char* DlcLockItem(bool isDlc1, int owns8, bool isDlc2 = false, int owns9 = -1) {
    if (isDlc1 && owns8 == 0) return "Buy DLC support Team Ninja!";
    if (isDlc2 && owns9 == 0) return "Buy DLC support Team Ninja!";
    return nullptr;
}
// 2.0.28: the fail-closed Carnage start refusal moved with the feature to mod/carnage/carnage_calc.h (carn::DlcRefusal).
// A soul core or roster boss locks only when every linked arena mission is DLC-only (era 8 or 9) and the player
// does not own any of the DLCs whose missions host it.
// n <= 0, a null list, any base-game/unreadable era, or owning (or unreadable ownership of) any hosting DLC: not locked.
inline const char* DlcLockCore(const int* eras, int n, int owns8, int owns9 = -1) {
    if (!eras || n <= 0) return nullptr;
    bool has8 = false, has9 = false;
    for (int i = 0; i < n; ++i) {
        if (eras[i] == 8) has8 = true;
        else if (eras[i] == 9) has9 = true;
        else return nullptr;
    }
    if (!has8 && !has9) return nullptr;
    if (has8 && owns8 != 0) return nullptr;
    if (has9 && owns9 != 0) return nullptr;
    return "Buy DLC support Team Ninja!";
}

struct Row {
    char id[24] = "", name[64] = "", mission[64] = "", region[24] = "", reason[200] = "";
    Route route = kX;
    uint16_t missionId = 0;
    uint32_t storyMission = 0; // catalogue story_mission. Scroll rows name the scroll mission here; replay_mission_id stays empty.
    int emakiIndex = -1;       // E rows: Emaki record index (0..19)
    int wakeStep = 0;          // E rows: catalogue wake_step = the WaveNudgeAt offset that woke the record in the test runs (0 = record warp / unmeasured)
    uint32_t placement = 0;    // expected boss placement (BossLog Create id) or 0
    int world = -1;            // catalogue region_byte: the world the boss stands in (-1 = unknown)
    bool hidden = false;
    bool verifiedCat = false;  // catalogue column
    bool verifiedRun = false;  // Nioh3BossRematch_verified.tsv (verify_all.ps1)
    // Fight now (R / H / D rows): the mission start point next to the boss (catalogue stage_mission), 0 = not offered
    uint32_t fightStart = 0;
    int fightDist = -1;        // metres from the boss placement
    char fightConf[8] = "";    // high / medium / low
    char warning[124] = "";    // catalogue warning column (human #94922): known live problem, shown on the row and its footers
    char fightKind[20] = "";   // boss retry point / shrine / spawn point / gadget point / mission start
    float warp[4] = {};        // the start point's spawn x y z yaw (game units / degrees), for the log
    // Fight now v2 (in the arena): a point just inside the arena trigger box (catalogue arena_x..arena_yaw) or a captured position
    bool arenaOk = false;      // arena[] valid: warp there after the load
    bool arenaCat = false;     // #107705: arena[] from the catalogue (inside the trigger box; the same spot Training's arena table warps to), not a capture
    bool atFight = false;      // the mission already starts at the fight (one start point <= 30 m): no warp needed
    bool noArena = false;      // no arena start, only the start point: arena_src "no arena start: <why>" (tools/rematch_catalog.py ROW_NO_ARENA); a capture still wins
    bool trFillTried = false;  // #65732: start point looked up in Nioh3Training's arena table once
    float arena[4] = {};
    uint32_t arenaBox = 0;
    char arenaConf[12] = "";   // high / medium / low / captured
    char arenaSrc[72] = "";
    bool boxOk = false;
    float box[7] = {};         // the trigger box: centre x y z, yaw deg, full size x y z (catalogue arena_boxgeo)
    // the boss gate: the id the boss start function waits on (Function::WaitWarpStart); door = the boss gate gadget, box = an arena box
    bool bossOk = false;
    float boss[3] = {};        // the boss placement position (catalogue boss_pos)
    uint32_t gateId = 0;
    char gateKind[8] = "";
    bool GateDoor() const { return gateId && strcmp(gateKind, "box") != 0; }
    bool FightNowReady() const { return fightStart && (arenaOk || atFight || (gateId && !noArena)); }
    static constexpr const char* kNoArena = "no arena start: ";
    const char* NoArenaWhy() const { return noArena && !arenaOk ? arenaSrc + 16 : nullptr; }  // the reason after kNoArena, for the player
    bool Verified() const { return verifiedCat || verifiedRun; }
    // The mission script's running function calls Character::IsDeathGroupEnemy and never Mission::BossBattleMode.
    // Filled by tools/rematch_catalog.py from the script, not from a row list. The menu reads it before that script runs.
    bool lesson = false;
    bool dojo = false;         // catalogue mission_class == dojo-way (the game's mission record class; human #95155 Dojos filter)
    char missionClass[28] = "";  // catalogue mission_class as written (main / prologue / dojo-way ...): Boss Rush presets (boss_rush_core.h)
    bool confirmed = false;    // catalogue confirmed = date of recorded live entry evidence on the current fight path (human #84670)
    // Script kind from the catalogue scan. "waves" = IsDeathGroupEnemy and no BossBattleMode. Not a row list.
    char fightSignal[8] = "";
    uint32_t waveGroup[4] = {};
    int waveCount = 0;
    bool Waves() const { return strcmp(fightSignal, "waves") == 0; }
    // X rows with a way to the boss all the same: his own place, a named arena (reachAt = its mission), the Battlefield of Carnage (reachAt = the floor)
    Reach reach = kNoReach;
    uint16_t reachAt = 0;
    uint32_t summonChr = 0;  // his character: enemy record +4 key, the Load::Character id (not the param char_id)
};

// human #107514: 'Train in this arena' = the row's arena with no waves and no boss; Training's summons as usual. Decided from the row's
// own catalogue data, no per-row list (#87625). kAtScroll: a Picture Scroll / Dojo scroll trip with Emaki::RequestWaveBattle skipped (the
// wave list is the scroll's only enemy source, #79507). kAtNative: Fight now load + arena warp with the boss gate never requested; offered
// only where the boss start waits on that gate (generated script WaitWarpStart or a door gate, not a mission that starts at the fight).
// #107705: and only where the row data puts the warp inside the arena (catalogue arena_x.., the 'arena' kind of Training's table). Without it
// the trip lands at the start point outside the door (R1C7C, 25 m out) and opening the door starts the boss.
enum ArenaTrainRoute : int { kAtNone = -1, kAtScroll = 0, kAtNative = 1 };
// #107823 (Ally REA75): a 'box' gate is a trigger box around the arena (gate_kind box; the arena spot is inside it), not a door. Entering
// it fires BossBattleMode on its own (2.7 s after arrival), so the arena-only trip cannot hold it: never offered, whatever the script gate.
inline bool GateBox(const Row& r) { return r.gateId && !r.GateDoor(); }
enum ArenaTrainNo : int { kAtNoRoute = 0, kAtNoGate = 1, kAtNoArena = 2, kAtNoBox = 3 };
inline int ArenaTrainNoWhy(const Row& r, bool scriptGate) {
    if (r.route == kX || !r.missionId || !r.FightNowReady()) return kAtNoRoute;
    if (!(scriptGate || (!r.atFight && r.GateDoor()))) return kAtNoGate;
    if (GateBox(r)) return kAtNoBox;
    return kAtNoArena;
}
inline int ArenaTrainRouteFor(const Row& r, bool scriptGate) {
    if (r.route == kE) return kAtScroll;
    if (r.route == kX || !r.missionId || !r.FightNowReady()) return kAtNone;
    if (!(scriptGate || (!r.atFight && r.GateDoor()))) return kAtNone;
    return r.arenaCat && !GateBox(r) ? kAtNative : kAtNone;
}
// ---- Picture Scrolls: from the record's place to the spot inside the arena
struct WaveNudge { float dx, dz, dy; };
inline constexpr int kWaveNudges = 13;
inline WaveNudge WaveNudgeAt(int step) {
    static const WaveNudge k[kWaveNudges] = {
        {0.f, 0.f, 0.f},
        {600.f, 0.f, 100.f}, {-600.f, 0.f, 100.f}, {0.f, 600.f, 100.f}, {0.f, -600.f, 100.f},
        {1500.f, 0.f, 100.f}, {-1500.f, 0.f, 100.f}, {0.f, 1500.f, 100.f}, {0.f, -1500.f, 100.f},
        // E07 woke only at z-1200 (pc2 #77817), between the 600 and 1500 steps; main PC + pc2 walked past it.
        {0.f, -1200.f, 100.f}, {0.f, 1200.f, 100.f}, {1200.f, 0.f, 100.f}, {-1200.f, 0.f, 100.f},
    };
    if (step < 0 || step >= kWaveNudges) return {0.f, 0.f, 0.f};
    return k[step];
}
// #78985: the offset that woke each record in the test runs, so the first warp under the loading screen lands on it. The numbers live in
// the catalogue column wake_step (tools/rematch_catalog.py WAKE_STEP; sources pc2 #78351 E00-E09, Ally #78283 E10-E19, E07 Ally #78389).
inline int WaveWakeStep(const Row& r) {
    return r.route == kE && r.wakeStep > 0 && r.wakeStep < kWaveNudges ? r.wakeStep : 0;
}
inline void Ascii(char* dst, size_t n, const std::string& src) {
    size_t k = 0;
    for (unsigned char c : src) {
        if (k + 1 >= n) break;
        dst[k++] = (c >= 0x20 && c < 0x7F) ? (char)c : '?';
    }
    dst[k] = 0;
}

inline std::vector<std::string> SplitTab(const std::string& line) {
    std::vector<std::string> f;
    size_t a = 0;
    for (;;) {
        const size_t b = line.find('\t', a);
        f.push_back(line.substr(a, b == std::string::npos ? std::string::npos : b - a));
        if (b == std::string::npos) break;
        a = b + 1;
    }
    return f;
}
inline std::vector<std::string> Lines(const std::string& text) {
    std::vector<std::string> out;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t e = text.find('\n', pos);
        if (e == std::string::npos) e = text.size();
        std::string line = text.substr(pos, e - pos);
        pos = e + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        out.push_back(line);
    }
    return out;
}

// -1 no header, else rows parsed (by header names; unknown columns ignored)
inline int ParseCatalogue(const std::string& text, std::vector<Row>& rows, size_t cap = 512) {
    const auto ls = Lines(text);
    if (ls.empty()) return -1;
    const auto h = SplitTab(ls[0]);
    auto ci = [&](const char* k) {
        for (size_t i = 0; i < h.size(); ++i)
            if (h[i] == k) return (int)i;
        return -1;
    };
    const int cId = ci("id"), cName = ci("name"), cMis = ci("mission_name"), cReg = ci("region"), cRoute = ci("route"),
              cMid = ci("replay_mission_id"), cHid = ci("hidden"), cVer = ci("verified"), cEi = ci("emaki_index"),
              cPl = ci("placement_id"), cWhy = ci("reason"), cSt = ci("stage_mission"), cFk = ci("fight_kind"),
              cFd = ci("fight_dist_m"), cFc = ci("fight_conf"), cWx = ci("warp_x"), cWy = ci("warp_y"), cWz = ci("warp_z"),
              cWyaw = ci("warp_yaw"), cAx = ci("arena_x"), cAy = ci("arena_y"), cAz = ci("arena_z"), cAyaw = ci("arena_yaw"),
              cAbox = ci("arena_box"), cAsrc = ci("arena_src"), cAconf = ci("arena_conf"), cAgeo = ci("arena_boxgeo"), cGid = ci("gate_id"), cGk = ci("gate_kind"), cBp = ci("boss_pos"), cRb = ci("region_byte"),
              cLesson = ci("lesson"), cStory = ci("story_mission"), cWake = ci("wake_step"), cWarn = ci("warning"), cMcls = ci("mission_class"), cConf = ci("confirmed"),
              cSum = ci("summon_chr"), cReach = ci("reach"),
              cSig = ci("fight_signal"), cWave = ci("wave_groups");
    if (cId < 0 || cName < 0 || cRoute < 0) return -1;
    for (size_t li = 1; li < ls.size() && rows.size() < cap; ++li) {
        const auto f = SplitTab(ls[li]);
        auto col = [&](int c) -> std::string {
            std::string v = c >= 0 && (size_t)c < f.size() ? f[(size_t)c] : std::string();
            return v == "-" ? std::string() : v;
        };
        Row r;
        const std::string rt = col(cRoute);
        r.route = rt == "R" ? kR : rt == "H" ? kH : rt == "D" ? kD : rt == "E0" ? kE : kX;
        if (rt.empty()) continue;
        Ascii(r.id, sizeof(r.id), col(cId));
        Ascii(r.name, sizeof(r.name), col(cName));
        Ascii(r.mission, sizeof(r.mission), col(cMis));
        Ascii(r.region, sizeof(r.region), col(cReg));
        Ascii(r.reason, sizeof(r.reason), col(cWhy));
        r.missionId = (uint16_t)strtoul(col(cMid).c_str(), nullptr, 0);
        r.storyMission = (uint32_t)strtoul(col(cStory).c_str(), nullptr, 0);
        r.emakiIndex = col(cEi).empty() ? -1 : atoi(col(cEi).c_str());
        Ascii(r.warning, sizeof(r.warning), col(cWarn));
        r.dojo = col(cMcls) == "dojo-way";
        Ascii(r.missionClass, sizeof(r.missionClass), col(cMcls));
        r.confirmed = !col(cConf).empty();
        r.wakeStep = col(cWake).empty() ? 0 : atoi(col(cWake).c_str());  // out of range is clamped where it is used (WaveNudgeAt)
        r.placement = (uint32_t)strtoul(col(cPl).c_str(), nullptr, 0);
        r.hidden = col(cHid) == "1";
        if (!col(cRb).empty()) r.world = (int)strtol(col(cRb).c_str(), nullptr, 0);  // #12444: the boss's world (teleport fast-load ready check)
        r.verifiedCat = col(cVer) == "1";
        r.lesson = col(cLesson) == "1";
        Ascii(r.fightSignal, sizeof(r.fightSignal), col(cSig));
        {
            const std::string wg = col(cWave);
            r.waveCount = 0;
            size_t a = 0;
            while (a < wg.size() && r.waveCount < 4) {
                const size_t b = wg.find_first_of(", ", a);
                const size_t end = b == std::string::npos ? wg.size() : b;
                if (end > a) r.waveGroup[r.waveCount++] = (uint32_t)strtoul(wg.c_str() + a, nullptr, 10);
                if (b == std::string::npos) break;
                a = b + 1;
            }
        }
        if ((r.route == kR || r.route == kH || r.route == kD) && !r.missionId) continue;
        if ((r.route == kR || r.route == kH || r.route == kD) && !col(cFc).empty() && !col(cSt).empty()) {
            r.fightStart = (uint32_t)strtoul(col(cSt).c_str(), nullptr, 0);
            r.fightDist = col(cFd).empty() ? -1 : atoi(col(cFd).c_str());
            Ascii(r.fightConf, sizeof(r.fightConf), col(cFc));
            Ascii(r.fightKind, sizeof(r.fightKind), col(cFk));
            const int wc[4] = {cWx, cWy, cWz, cWyaw};
            for (int k = 0; k < 4; ++k) r.warp[k] = (float)atof(col(wc[k]).c_str());
            Ascii(r.arenaConf, sizeof(r.arenaConf), col(cAconf));
            Ascii(r.arenaSrc, sizeof(r.arenaSrc), col(cAsrc));
            r.atFight = col(cAsrc).rfind("mission start", 0) == 0;
            r.noArena = col(cAsrc).rfind(Row::kNoArena, 0) == 0;
            if (!col(cAx).empty() && !col(cAy).empty() && !col(cAz).empty()) {
                const int ac[4] = {cAx, cAy, cAz, cAyaw};
                for (int k = 0; k < 4; ++k) r.arena[k] = (float)atof(col(ac[k]).c_str());
                r.arenaBox = (uint32_t)strtoul(col(cAbox).c_str(), nullptr, 0);
                r.arenaOk = true;
                r.arenaCat = true;
            }
            r.gateId = (uint32_t)strtoul(col(cGid).c_str(), nullptr, 0);
            {
                std::string bp = col(cBp);
                for (auto& ch : bp)
                    if (ch == '_') ch = ' ';
                r.bossOk = !bp.empty() && sscanf_s(bp.c_str(), "%f %f %f", &r.boss[0], &r.boss[1], &r.boss[2]) == 3;
            }
            Ascii(r.gateKind, sizeof(r.gateKind), col(cGk));
            const std::string geo = col(cAgeo);
            if (!geo.empty()) {
                std::string g = geo;
                for (auto& ch : g)
                    if (ch == '_') ch = ' ';
                r.boxOk = sscanf_s(g.c_str(), "%f %f %f %f %f %f %f", &r.box[0], &r.box[1], &r.box[2], &r.box[3], &r.box[4], &r.box[5], &r.box[6]) == 7;
            }
        }
        if (r.route == kE) {
            const int wc[4] = {cWx, cWy, cWz, cWyaw};
            for (int k = 0; k < 4; ++k) r.warp[k] = (float)atof(col(wc[k]).c_str());
        }
        if (r.route == kX) {
            r.summonChr = (uint32_t)strtoul(col(cSum).c_str(), nullptr, 0);
            const std::string way = col(cReach);
            const size_t sp = way.find(' ');
            r.reachAt = sp == std::string::npos ? (uint16_t)0 : (uint16_t)strtoul(way.c_str() + sp, nullptr, 0);
            const std::string how = way.substr(0, sp);
            r.reach = !r.summonChr ? kNoReach : how == "field" ? kReachField : !r.reachAt ? kNoReach : how == "arena" ? kReachArena : how == "carnage" ? kReachCarnage : kNoReach;
        }
        if (r.route == kE && (r.emakiIndex < 0 || r.emakiIndex > 255)) continue;
        rows.push_back(r);
    }
    return (int)rows.size();
}

// Case-insensitive ASCII order for menu lists (human #95175: every list alphabetical).
inline bool CaseLess(const char* a, const char* b) {
    for (;; ++a, ++b) {
        int x = (unsigned char)*a, y = (unsigned char)*b;
        if (x >= 'A' && x <= 'Z') x += 32;
        if (y >= 'A' && y <= 'Z') y += 32;
        if (x != y || !x) return x < y;
    }
}
// Captured arena positions (Nioh3BossRematch_arenas.tsv, written at BossBattleMode start with [Rematch] ArenaCapture = 1):
// "mission<TAB>placements<TAB>x<TAB>y<TAB>z<TAB>when<TAB>src" (mission hex/dec, placements space separated, src before-load /
// fight-start). A capture overrides the catalogue arena point of every R / H / D row of that mission whose boss placement was
// created before that fight (last line wins). Lines without src (add-on 1.2.0) hold the position AFTER the boss intro moved the
// player (Yamagata: 334650, outside the trigger box) and are ignored.
inline int ApplyArenas(const std::string& text, std::vector<Row>& rows) {
    int n = 0;
    for (const auto& line : Lines(text)) {
        const auto f = SplitTab(line);
        if (f.size() < 7 || f[0] == "mission" || (f[6] != "before-load" && f[6] != "fight-start")) continue;
        const uint32_t mis = (uint32_t)strtoul(f[0].c_str(), nullptr, 0);
        const std::string pl = " " + f[1] + " ";
        for (auto& r : rows) {
            if (r.missionId != mis || !r.fightStart || !r.placement) continue;
            const std::string key = " " + std::to_string(r.placement) + " ";
            const std::string key2 = " " + std::to_string(r.placement) + "(";
            if (pl.find(key) == std::string::npos && pl.find(key2) == std::string::npos) continue;
            r.arena[0] = (float)atof(f[2].c_str());
            r.arena[1] = (float)atof(f[3].c_str()) + 50.0f;  // the player's feet at the trigger + 0.5 m
            r.arena[2] = (float)atof(f[4].c_str());
            r.arenaOk = true;
            r.atFight = false;
            snprintf(r.arenaConf, sizeof(r.arenaConf), "captured");
            snprintf(r.arenaSrc, sizeof(r.arenaSrc), "captured %s %s", f[5].c_str(), f[6].c_str());
            ++n;
        }
    }
    return n;
}

// ally #8093 (Otoroshi 0x2EE9): a row with neither a catalogue arena point nor a capture took 'no arena position yet' even though
// Nioh3Training_arenas.tsv (tools/gen_arena_table.py, the table the in-place swap uses) has it. Fallback, applied after the captures:
// "mission<TAB>start<TAB>world<TAB>char<TAB>placement<TAB>x<TAB>y<TAB>z<TAB>yaw<TAB>bx<TAB>by<TAB>bz<TAB>kind<TAB>id<TAB>name[...]"
// (kind arena = inside the trigger, start = the Fight-now start point). Only fills rows still without an arena point.
inline int ApplyTrainingArena(uint32_t mission, const float pos[4], const char* kind, std::vector<Row>& rows) {  // one point; returns rows filled
    int n = 0;
    if (!mission) return 0;
    for (auto& r : rows) {
        if (r.missionId != mission || !r.fightStart || r.arenaOk || r.atFight || r.noArena) continue;
        for (int k = 0; k < 4; ++k) r.arena[k] = pos[k];
        r.arenaOk = true;
        snprintf(r.arenaConf, sizeof(r.arenaConf), "training");
        snprintf(r.arenaSrc, sizeof(r.arenaSrc), "Nioh3Training_arenas.tsv %s", kind);
        ++n;
    }
    return n;
}
inline int ApplyTrainingArenas(const std::string& text, std::vector<Row>& rows) {
    int n = 0;
    for (const auto& line : Lines(text)) {
        if (line.empty() || line[0] == '#') continue;
        const auto f = SplitTab(line);
        if (f.size() < 15) continue;
        float p[4];
        for (int k = 0; k < 4; ++k) p[k] = (float)atof(f[(size_t)(5 + k)].c_str());
        n += ApplyTrainingArena((uint32_t)strtoul(f[0].c_str(), nullptr, 0), p, f[12].c_str(), rows);
    }
    return n;
}

// verify_all.ps1 results: "id<TAB>verified<TAB>..." (header line "id\tverified..."); returns rows marked
inline int ApplyVerified(const std::string& text, std::vector<Row>& rows) {
    int n = 0;
    for (const auto& line : Lines(text)) {
        const auto f = SplitTab(line);
        if (f.size() < 2 || f[0] == "id") continue;
        for (auto& r : rows)
            if (f[0] == r.id) {
                r.verifiedRun = f[1] == "1";
                n += r.verifiedRun;
            }
    }
    return n;
}

// ---- Fight now: is a position inside the row's trigger box? (box +0x28 = full size, rotated by its yaw about y; 1 m margin) ----
inline bool InTriggerBox(const Row& r, const float p[3]) {
    if (!r.boxOk) return false;
    const float dx = p[0] - r.box[0], dz = p[2] - r.box[2], a = r.box[3] * 0.01745329252f;
    const float lx = dx * cosf(a) - dz * sinf(a), lz = dx * sinf(a) + dz * cosf(a);
    return fabsf(lx) <= r.box[4] / 2 + 100 && fabsf(lz) <= r.box[6] / 2 + 100 && fabsf(p[1] - r.box[1]) <= r.box[5] / 2 + 300;
}

// Short era label from the region text already on the row. Cut at '(', drop a standalone year,
// so "Warring States (Toka" and "1572 Warring States" share one label. No boss-name list.
inline void EraKey(const char* in, char* out, int cap) {
    if (!out || cap <= 0) return;
    out[0] = 0;
    if (!in || !in[0]) return;
    char tmp[96];
    int n = 0;
    for (const char* p = in; *p && *p != '(' && n < (int)sizeof(tmp) - 1; ++p) {
        if (*p == '\r' || *p == '\n') break;
        tmp[n++] = *p;
    }
    while (n > 0 && (tmp[n - 1] == ' ' || tmp[n - 1] == '\t')) --n;
    tmp[n] = 0;
    char* w = out;
    int left = cap - 1;
    for (char* tok = tmp; *tok && left > 0;) {
        while (*tok == ' ' || *tok == '\t') ++tok;
        if (!*tok) break;
        char* end = tok;
        while (*end && *end != ' ' && *end != '\t') ++end;
        const int len = (int)(end - tok);
        bool year = len == 4;
        for (int i = 0; year && i < 4; ++i) year = tok[i] >= '0' && tok[i] <= '9';
        if (!year) {
            if (w != out && left > 0) { *w++ = ' '; --left; }
            const int copy = len < left ? len : left;
            memcpy(w, tok, (size_t)copy);
            w += copy;
            left -= copy;
        }
        tok = end;
    }
    *w = 0;
}

// Human #73240: Boss Match list groups from the rows already loaded. No hand-kept boss id list.
// Stops: All, Multi, one per distinct era (catalogue order), Dojos (only when a row is a dojo),
// Not recently confirmed (Boss Matches only, when a listed row has no catalogue 'confirmed' date; human #84670), Scrolls, Favorites.
// A scroll stays in its era as well as under Scrolls; a dojo stays in its era as well as under Dojos. An empty region is not an era.
// Kinds: 0 All, 1 Multi, 2 era, 3 Scrolls, 4 Favorites, 5 Dojos, 6 Not recently confirmed.
struct ListCycle {
    static constexpr int kMaxEra = 32;
    char era[kMaxEra][40]{};
    int nEra = 0;
    bool hasDojo = false;
    bool hasUnconfirmed = false;
    int Extra() const { return (hasDojo ? 1 : 0) + (hasUnconfirmed ? 1 : 0); }
    int Stops() const { return 4 + nEra + Extra(); }
    int Kind(int stop) const {
        if (stop <= 0) return 0;
        if (stop == 1) return 1;
        if (stop >= 2 && stop < 2 + nEra) return 2;
        if (hasDojo && stop == 2 + nEra) return 5;
        if (hasUnconfirmed && stop == 2 + nEra + (hasDojo ? 1 : 0)) return 6;
        return stop == 2 + nEra + Extra() ? 3 : 4;
    }
    const char* Label(int stop) const {
        const int k = Kind(stop);
        if (k == 0) return "All";
        if (k == 1) return "Multi";
        if (k == 2) return era[stop - 2];
        if (k == 5) return "Dojos";
        if (k == 6) return "Not recently confirmed";
        return k == 3 ? "Scrolls" : "Favorites";
    }
    void AddEra(const char* name) {
        if (!name || !name[0] || nEra >= kMaxEra) return;
        for (int i = 0; i < nEra; ++i)
            if (strcmp(era[i], name) == 0) return;
        snprintf(era[nEra], sizeof era[0], "%s", name);
        ++nEra;
    }
};

// Sorts items[from..] by the catalogue name of their row (row = item - base); stable, so equal names keep catalogue order.
inline void SortItemsByName(std::vector<int>& items, size_t from, int base, const std::vector<Row>& rows) {
    if (from >= items.size()) return;
    std::stable_sort(items.begin() + (std::ptrdiff_t)from, items.end(), [&](int a, int b) {
        const int ra = a - base, rb = b - base;
        if (ra < 0 || rb < 0 || (size_t)ra >= rows.size() || (size_t)rb >= rows.size()) return false;
        return CaseLess(rows[(size_t)ra].name, rows[(size_t)rb].name);
    });
}
// human #95158: an era made only of X rows (open-world / refused, never listed unless Show all) showed an empty list
// (DLC1 Edo = Tesso only). Such an era gets no stop unless includeX. human #95175: era stops in alphabetical order.
// unconfirmedStop: Boss Match list only (Training has no fight-entry evidence to show).
inline void BuildListCycle(const std::vector<Row>& rows, ListCycle& c, bool includeX = false, bool unconfirmedStop = false) {
    c = ListCycle{};
    char key[40];
    for (const auto& r : rows) {
        if (r.route == kX && !includeX) continue;
        EraKey(r.region, key, (int)sizeof key);
        c.AddEra(key);
        if (r.dojo) c.hasDojo = true;
        if (unconfirmedStop && !r.confirmed) c.hasUnconfirmed = true;
    }
    std::vector<std::string> names(c.era, c.era + c.nEra);
    std::stable_sort(names.begin(), names.end(), [](const std::string& a, const std::string& b) { return CaseLess(a.c_str(), b.c_str()); });
    for (int i = 0; i < c.nEra; ++i) snprintf(c.era[i], sizeof c.era[0], "%s", names[(size_t)i].c_str());
}

// The Waves label is this row's region, not "every Picture Scroll". E17 and E09 leave the
// Waves group when their region column is a boss era. They stay under Scrolls because route is E0.
inline bool WavesRow(const Row& r) {
    char key[40];
    EraKey(r.region, key, (int)sizeof key);
    return strcmp(key, "Waves") == 0;
}

// Keep the cursor on anchorItem when that row is still listed. A hidden boss lands on the first boss still shown.
inline int KeepVisibleSel(const int* items, int n, int sel, int anchorItem) {
    if (n <= 0) return 0;
    for (int i = 0; i < n; ++i)
        if (items[i] == anchorItem) return i;
    if (anchorItem >= 0 && anchorItem < 0x10000) {
        for (int i = 0; i < n; ++i)
            if (items[i] >= 0 && items[i] < 0x10000) return i;
        return 0;
    }
    if (sel < 0) return 0;
    if (sel >= n) return n - 1;
    return sel;
}

// #89941: held Left in the Favorites filter removed every favorite. Each unfavorite drops the row, the cursor lands on the next
// favorite, and the host's key repeat (first after 400 ms, then every 90 ms) unfavorites that one too. After a favorite edit moves
// the cursor to another row, the rest of that Left / Right hold does nothing; a fresh press after kQuietMs of no Left / Right works.
// Only the row the hold landed on is guarded (#92504): once the cursor moves to any other row (filter row etc.) Left / Right works.
struct FavHoldGuard {
    static constexpr uint64_t kQuietMs = 550;  // longer than the host's 400 ms first-repeat delay
    uint64_t last = 0;
    int item = 0;
    bool locked = false;
    bool Swallow(uint64_t now, int curItem) {  // call on every Left / Right; true = part of a locked hold, ignore it
        if (!locked) return false;
        if (curItem == item && now - last < kQuietMs) { last = now; return true; }
        locked = false;
        return false;
    }
    void Lock(uint64_t now, int landedItem) { locked = true; last = now; item = landedItem; }
};

// #79955 title exit: Return to Title leaves the rematch state set, and the game's per-frame pump may not run at the title, so the Tick-side
// check never saw it. The UI worker polls this: state not idle + no player + no load + mission 0 for kTitleIdleMs in a row = at the title.
// A load (loading flag, or a mission id, or a player) restarts the count. Returns true once, when it is time to go idle.
inline constexpr uint64_t kTitleIdleMs = 20000;
struct TitleWatch {
    uint64_t since = 0;
    bool Step(bool stateActive, bool player, bool loading, uint32_t mission, uint64_t t) {
        if (!stateActive || player || loading || mission != 0) { since = 0; return false; }
        if (!since) { since = t; return false; }
        if (t - since < kTitleIdleMs) return false;
        since = 0;
        return true;
    }
    // Title test without the mission id: it keeps its last value at the title. Unreadable game state = may be loading, never idle.
    bool StepSnap(bool stateActive, bool player, bool gmReadable, bool loading, uint64_t t) {
        return Step(stateActive, player, loading || !gmReadable, 0, t);
    }
};

}  // namespace n3cat
