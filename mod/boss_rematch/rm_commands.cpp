// rm_commands.cpp - the pipe commands and what the fight log asks about the running fight.
#include "rm_commands.h"
#include "rm_say.h"
#include "rm_start.h"
#include "rm_rows.h"
#include "rm_attempt.h"
#include "rm_warp.h"
#include "rm_waves.h"
#include "rm_fight.h"
#include "rm_scroll.h"
#include "rm_cover.h"
#include "rm_again.h"
#include "rm_arena.h"
#include "rm_menu.h"
#include "rematch.h"

namespace addon {
namespace rematch {
namespace {
// human #139207: posreset save|go|status : remember the player's place + facing, warp back there after each soul core (CallWarp = Player::SetPos tail)
static void CmdPosReset(const char* arg, char* reply, size_t n) {
    static float sp[4] = {}; static bool have = false;
    const uint64_t ch = PlayerChar();
    float p[4] = {}, f[4] = {};
    if (!ch || !PlayerPos(p) || !Copy(f, ch + 0x140, 16)) { snprintf(reply, n, "error no player"); return; }
    if (!strcmp(arg, "save")) {
        memcpy(sp, p, sizeof(sp)); sp[3] = atan2f(f[0], f[2]) * 57.2957795f; have = true;
        snprintf(reply, n, "ok saved %.0f %.0f %.0f yaw %.0f", sp[0], sp[1], sp[2], sp[3]); return;
    }
    if (!strcmp(arg, "go")) {
        if (!have) { snprintf(reply, n, "error nothing saved"); return; }
        if (!WarpOk()) { snprintf(reply, n, "error warp off %s", WarpWhy()); return; }
        const int rc = CallWarp(sp[0], sp[1], sp[2], sp[3]);
        float a[4] = {}; PlayerPos(a);
        Log("Rematch: posreset go -> %.0f %.0f %.0f rc=%d step=%d (from %.0f %.0f %.0f)", a[0], a[1], a[2], rc, WarpStep(), p[0], p[1], p[2]);
        snprintf(reply, n, "%s rc=%d step=%d now %.0f %.0f %.0f from %.0f %.0f %.0f", rc == 0 ? "ok" : "error", rc, WarpStep(), a[0], a[1], a[2], p[0], p[1], p[2]); return;
    }
    snprintf(reply, n, "ok pos %.0f %.0f %.0f yaw %.0f saved=%d", p[0], p[1], p[2], atan2f(f[0], f[2]) * 57.2957795f, have ? 1 : 0); return;
}
// peek <hex> [qwords<=16] : read memory (an address >= 0x10000000 is absolute, a smaller value is base-relative)
static void CmdPeek(const char* line, char* reply, size_t n) {
    unsigned long long addr = 0;
    unsigned cnt = 4;
    if (sscanf_s(line + 4, "%llx %u", &addr, &cnt) < 1) {
        snprintf(reply, n, "error peek <hex addr|rva> [qwords]");
        return;
    }
    if (cnt > 16) cnt = 16;
    if (addr < 0x10000000ull) addr += (uint64_t)GetModuleHandleW(nullptr);
    size_t k = (size_t)snprintf(reply, n, "ok peek %llX:", addr);
    for (unsigned i = 0; i < cnt && k + 24 < n; ++i) {
        uint64_t v = 0;
        if (!Rd(addr + i * 8ull, v)) { k += (size_t)snprintf(reply + k, n - k, " ??"); break; }
        k += (size_t)snprintf(reply + k, n - k, " %llX", (unsigned long long)v);
    }
    return;
}
// trainarena <id>: the menu's 'Train in this arena' (no boss, no waves), no confirm step (human #139207 sweep)
static void CmdTrainArena(const char* arg, char* reply, size_t n) {
    for (size_t i = 0; i < Rows().size(); ++i)
        if (!strcmp(Rows()[i].id, arg)) {
            const int row = (int)i;
            if (ArenaTrainRoute(row) == rcore::kAtScroll) {  // TASK #144260 (human #144255 Baikamo scroll sweep): the menu's scroll Training trip (StartScrollRecord, no waves)
                if (const char* w = Gates(ReadSnap(), true)) { snprintf(reply, n, "refused %s", w); return; }
                if (const char* w = CanFight(row)) { snprintf(reply, n, "refused %s", w); return; }
                if (!WaveVetoOk()) { snprintf(reply, n, "refused the wave guard did not install"); return; }
                Post(kReqEmakiTrain, row, "pipe (scroll training)");
                snprintf(reply, n, "queued %s scroll training (no waves)", Rows()[i].id);
                return;
            }
            if (const char* w = Gates(ReadSnap(), true)) { snprintf(reply, n, "refused %s", w); return; }
            if (const char* w = ArenaTrainWhy(row)) { snprintf(reply, n, "refused %s", w); return; }
            if (const char* dlc = DlcLockForRow(row)) { snprintf(reply, n, "%s", dlc); return; }
            SetPracticeNext(0);
            ArenaOnlyPick(row);
            Post(kReqFight, row, "pipe (train in this arena)");
            snprintf(reply, n, "queued %s trainarena start=%u", Rows()[i].id, Rows()[i].fightStart);
            return;
        }
    snprintf(reply, n, "error no row %s", arg);
    return;
}

// "status": one-line rematch state
static void CmdStatus(char* reply, size_t n) {
    const Snap s = ReadSnap();
    char pl[256], last[200];
    fight::LastFightPlacements(pl, sizeof(pl));
    LastResult(last, sizeof(last));
    const char* gate = Gates(s, true);
    float pp[4] = {};
    const bool pok = PlayerPos(pp);
    snprintf(reply, n, "state=%d row=%s fights=%ld infight=%ld emaki=%d loading=%u player=%d stage=%u mission=0x%X fnow=%s warps=%d loadms=%u spawn=%s pos=%.0f,%.0f,%.0f gate=%s "
             "placements=[%s] last=%s",
             StateNow(), ActiveRow() >= 0 ? Rows()[(size_t)ActiveRow()].id : "-", fight::g_fights, fight::g_active, s.emaki,
             s.st[2], s.player, s.ms14, s.ms28, FnName(FnNow()), Warps(), LoadMs(), SpawnNow().last, pok ? pp[0] : 0.f, pok ? pp[1] : 0.f, pok ? pp[2] : 0.f, gate ? gate : "ok", pl, last);
}

// "row <id>": one row after a scan
static void CmdRow(const char* arg, char* reply, size_t n) {
    for (size_t i = 0; i < Rows().size(); ++i)
        if (!strcmp(Rows()[i].id, arg)) {
            snprintf(reply, n, "id=%s route=%s mission=0x%04X emaki=%d placement=%u verified=%d status=%u gen=%u fight=%u/%s/%d", Rows()[i].id,
                     rcore::RouteName(Rows()[i].route), Rows()[i].missionId, Rows()[i].emakiIndex, Rows()[i].placement, Rows()[i].Verified(),
                     RowStatus()[i].load(), ScanGen(), Rows()[i].fightStart, Rows()[i].fightConf[0] ? Rows()[i].fightConf : "-", Rows()[i].fightDist);
            const size_t k = strlen(reply);
            snprintf(reply + k, n - k, " arena=%d atfight=%d arenaconf=%s", Rows()[i].arenaOk, Rows()[i].atFight, Rows()[i].arenaConf[0] ? Rows()[i].arenaConf : "-");
            const size_t k2 = strlen(reply);  // TASK #163556: the row's Dark Realm flag (G-br: the Dark Realm rows are Training's tab now)
            snprintf(reply + k2, n - k2, " realm=%d", BossRealmOf(Rows()[i].id));
            return;
        }
    snprintf(reply, n, "error no row %s", arg);
}

// "again": the gate page's Fight again (#100425)
static void CmdAgain(char* reply, size_t n) {
    if (!NativeGateMission() && !WavesGateNow()) { snprintf(reply, n, "refused: no native gate mission"); return; }
    const int row = NativeGateRow();
    const Snap s = ReadSnap();
    const char* why = row < 0 ? "native boss row is no longer owned" : !ExitOk() ? ExitWhy() : ExitGate(s);
    if (!why) why = AttemptReturnGate();
    if (why) { snprintf(reply, n, "refused: %s", why); return; }
    if (const char* dlc = DlcLockMission(s.ms28) ? DlcLockMission(s.ms28) : DlcLockForRow(row)) { snprintf(reply, n, "%s", dlc); return; }
    AgainRouteSet(kAgainIni);
    Post(kReqNativeAgain, row, "pipe again");
    snprintf(reply, n, "queued %s", Rows()[(size_t)row].id);
}

// "fight <id>" / "shrine <id>"
static void CmdFightShrine(const char* cmd, const char* arg, char* reply, size_t n) {
    const bool arena = !strcmp(cmd, "fight");
    for (size_t i = 0; i < Rows().size(); ++i)
        if (!strcmp(Rows()[i].id, arg)) {
            // A scroll has no arena: its Fight now is the record start, same as the menu (ActScrollFight).
            const bool scroll = arena && Rows()[i].route == rcore::kE;
            if (const char* w = arena && !scroll ? CanArena((int)i) : CanFight((int)i)) {
                snprintf(reply, n, "refused %s", w);
                return;
            }
            if (const char* dlc = DlcLockForRow((int)i)) { snprintf(reply, n, "%s", dlc); return; }
            Post(scroll ? kReqEmaki : arena ? kReqFight : kReqShrine, (int)i, "pipe");
            snprintf(reply, n, "queued %s %s start=%u", Rows()[i].id, cmd, Rows()[i].fightStart);
            return;
        }
    snprintf(reply, n, "error no row %s", arg);
}

// "trainscroll <id>" (#79069)
static void CmdTrainScroll(const char* arg, char* reply, size_t n) {
    for (size_t i = 0; i < Rows().size(); ++i)
        if (!strcmp(Rows()[i].id, arg)) {
            if (!rcore::WavesRow(Rows()[i])) { snprintf(reply, n, "refused not a Waves row"); return; }
            if (!WaveVetoOk()) { snprintf(reply, n, "refused wave guard not installed"); return; }
            if (const char* w = CanFight((int)i)) { snprintf(reply, n, "refused %s", w); return; }
            Post(kReqEmakiTrain, (int)i, "pipe");
            snprintf(reply, n, "queued %s trainscroll", Rows()[i].id);
            return;
        }
    snprintf(reply, n, "error no row %s", arg);
}

// "start <id>"
static void CmdStart(const char* arg, char* reply, size_t n) {
    for (size_t i = 0; i < Rows().size(); ++i)
        if (!strcmp(Rows()[i].id, arg)) {
            uint32_t kind = 0;
            if (const char* w = CanStart((int)i, kind)) {
                snprintf(reply, n, "refused %s", w);
                return;
            }
            if (const char* dlc = DlcLockForRow((int)i)) { snprintf(reply, n, "%s", dlc); return; }
            Post(kind, (int)i, "pipe");
            snprintf(reply, n, "queued %s kind=%u", Rows()[i].id, kind);
            return;
        }
    snprintf(reply, n, "error no row %s", arg);
}
}  // namespace

void Command(const char* line, char* reply, size_t n) {
    char cmd[32] = "", arg[64] = "";
    sscanf_s(line, "%31s %63s", cmd, (unsigned)sizeof(cmd), arg, (unsigned)sizeof(arg));
    if (!strcmp(cmd, "scrollctl")) { CmdScrollCtl(line, reply, n); return; }
    if (!strcmp(cmd, "ping")) {
        snprintf(reply, n, "pong Nioh3BossRematch %s live=%d", ADDON_VERSION, Live());
        return;
    }
    if (!Live()) {
        snprintf(reply, n, "error rematch not live (see Nioh3BossRematch.log)");
        return;
    }
    if (!strcmp(cmd, "cover")) { CmdCover(reply, n); return; }
    if (!strcmp(cmd, "status")) { CmdStatus(reply, n); return; }
    if (!strcmp(cmd, "posreset")) { CmdPosReset(arg, reply, n); return; }
    if (!strcmp(cmd, "peek")) { CmdPeek(line, reply, n); return; }
    if (!strcmp(cmd, "scan")) {
        ScanWant();
        snprintf(reply, n, "ok gen=%u", ScanGen());
        return;
    }
    if (!strcmp(cmd, "row")) { CmdRow(arg, reply, n); return; }  // row <id>: status of one row after a scan
    if (!strcmp(cmd, "leave")) {  // user 20261018: stuck in an arena with no mission: end the session + native boss mode (then map / shrine travel)
        const int rc = LeaveArena("pipe");
        snprintf(reply, n, rc > 0 ? "queued: boss mode ends on the next game tick; then open the map and travel to a shrine" : rc < 0 ? "already queued" : "error: the Trips tool is not loaded");
        return;
    }
    if (!strcmp(cmd, "exit")) {  // leave the running mission (MissionRequestReturn, as the mission menu does)
        Post(kReqExit, -1, "pipe");
        snprintf(reply, n, "queued");
        return;
    }
    if (!strcmp(cmd, "again")) { CmdAgain(reply, n); return; }  // #100425 test hook: the gate page's 'Fight again' item (same checks as UiAct), for timed retry runs
    if (!strcmp(cmd, "abort")) {
        Post(kReqAbort, -1, "pipe");
        snprintf(reply, n, "queued");
        return;
    }
    if (!strcmp(cmd, "open") || !strcmp(cmd, "scroll")) {
        Post(!strcmp(cmd, "open") ? kReqOpen : kReqScroll, -1, "pipe");
        snprintf(reply, n, "queued");
        return;
    }
    if (!strcmp(cmd, "trainarena")) { CmdTrainArena(arg, reply, n); return; }
    if (!strcmp(cmd, "fight") || !strcmp(cmd, "shrine")) { CmdFightShrine(cmd, arg, reply, n); return; }  // fight <id>: Fight now (in the arena); shrine <id>: the start point alone
    if (!strcmp(cmd, "trainscroll")) { CmdTrainScroll(arg, reply, n); return; }  // trainscroll <id>: #79069 same request as the Training rows, for live tests
    if (!strcmp(cmd, "start")) { CmdStart(arg, reply, n); return; }
    snprintf(reply, n, "error unknown command (ping status scan row start fight shrine exit abort open scroll)");
}

bool PlayerExists() { return PlayerChar() != 0; }
void NoteWavesEnd() {  // BossBattleModeEnd with no BossBattleMode open, on the Fight now waves row
    if (!FightOn()) return;
    const int fr = FightRow();
    if (fr < 0 || (size_t)fr >= Rows().size()) return;
    const Row& r = Rows()[(size_t)fr];
    if (!rcore::WavesUnmatchedEndWins(r.fightSignal, false)) return;
    if (Attempt().mission && r.missionId && Attempt().mission != r.missionId) return;
    Log("Rematch: waves win %s (BossBattleModeEnd, no BossBattleMode)", r.id);
    BrWavesFight(2);
}

int FightLogMode() {
    if (PracticeOwned()) return 2;             // Practice
    if (ReplayIn() || FightOn()) return 1;  // Boss Match
    return 3;                                         // story / field boss
}
const char* FightLogId() {
    if (FightLogMode() == 3 || FightRow() < 0 || (size_t)FightRow() >= Rows().size()) return "";
    return Rows()[(size_t)FightRow()].id;
}
const char* FightLogName() {
    const char* n = RowName(FightRow());
    return n ? n : "";
}

void LogPartners() {
    for (int i = 0; i < 60 && !(BrTrainingSvc() && BrTripsKeepsGear()); ++i) Sleep(1000);  // they may load after us
    if (!BrTrainingSvc())
        Log("Rematch: no 'training' service (Training off or missing): no Train here / Fight again rows, Boss Matches places you and watches boss doors itself");
    if (!BrTrips())
        Log("Rematch: no 'trips' service (Trips tool missing): no in-place swap, Return or trip loading screen; arenas that take your items and gear are refused");
    else if (!BrTripsKeepsGear())
        Log("Rematch: the 'trips' service is too old to protect your gear: arenas that take your items and gear are refused");
}
}  // namespace rematch
}  // namespace addon
