// rm_arena.cpp - what is learned about an arena while playing (position, ids, white dot), and whether a row can be started.
#include "rm_reach.h"
#include "rm_arena.h"
#include "rm_say.h"
#include "rm_start.h"
#include "rm_rows.h"
#include "rm_warp.h"
#include "rm_fight.h"
#include "rm_cover.h"
#include "rematch.h"

namespace addon {
namespace rematch {
// Lesson dojos (novice, and Fuku adept): the mission script keeps the teacher dormant until Character::IsDeathGroupEnemy
// is true for the current lesson group. The first check on a waves row is the fight start. It does not kill, warp, or write temp/mission state.
void HkLesson(uint64_t ctx, uint64_t, uint64_t, uint64_t, const uint64_t*) {
    if (!FightOn() || fight::g_active) return;
    uint32_t val[1] = {};
    uint16_t ty[1] = {};
    if (VmArgs(ctx, val, ty, 1) < 1) return;
    static uint32_t seen[8];
    static int nseen = 0;
    static int started = 0;
    static ULONGLONG attempt = 0;
    if (FnFirst() != attempt) { attempt = FnFirst(); nseen = 0; started = 0; }
    for (int i = 0; i < nseen; ++i) if (seen[i] == val[0]) return;
    if (nseen < 8) seen[nseen++] = val[0];
    const int fr = FightRow();
    const Row* row = (fr >= 0 && (size_t)fr < Rows().size()) ? &Rows()[(size_t)fr] : nullptr;
    const char* id = row ? row->id : "";
    Log("Rematch: lesson group %u checked, teacher fight not started%s%s", val[0], id[0] ? " - Fight now row " : "", id);
    if (!row || !rcore::WavesFightStarts(row->fightSignal, false, started != 0)) return;
    started = 1;
    Log("Rematch: waves fight start %s group %u", id, val[0]);
}
namespace {
// #106000 white dot: UI::SetCompassDestination(Index) is the script native that puts the white dot on the compass (lesson end,
// clear gadget spot). Log-only and universal: the target comes from the game's own call, so no row needs a stored point. The
// test harness walks to the newest 'white dot' line. The last three float args are x y z (the Index form has one more arg first).
// #106298: not gated on g_fight. The lesson-end dot comes after the win retires the attempt (15 ms later on RA0A1), so the line
// names the attempt's row for 120 s after it ended; later dots log with no row. Deduped per point, so a per-frame call logs once.
static constexpr ULONGLONG kDotAfterMs = 120000;
static void LogWhiteDot(uint64_t ctx, const char* form) {
    uint32_t val[6] = {};
    uint16_t ty[6] = {};
    const int n = VmArgs(ctx, val, ty, 6);
    if (n < 3 || n > 6) return;
    float xyz[3];
    for (int i = 0; i < 3; ++i) {
        if (ty[n - 3 + i] != 2) return;  // 2 = float in the VM slot (bosslog 0x13BDB0)
        memcpy(&xyz[i], &val[n - 3 + i], 4);
    }
    static float last[3];
    static ULONGLONG attempt = 0;
    if (FnFirst() == attempt && fabsf(last[0] - xyz[0]) < 1.f && fabsf(last[1] - xyz[1]) < 1.f && fabsf(last[2] - xyz[2]) < 1.f) return;
    attempt = FnFirst();
    memcpy(last, xyz, sizeof(last));
    float cur[4] = {};
    const bool ok = PlayerPos(cur);
    const float dx = xyz[0] - cur[0], dz = xyz[2] - cur[2];
    const bool after = FightRow() < 0 && LastFightRow() >= 0 && Ms() - LastFightEnd() < kDotAfterMs;
    const int fr = FightRow() >= 0 ? FightRow() : (after ? LastFightRow() : -1);
    const char* id = (fr >= 0 && (size_t)fr < Rows().size()) ? Rows()[(size_t)fr].id : "";
    if (ok)
        Log("Rematch: white dot %.0f %.0f %.0f (%s) - player %.0f %.0f %.0f, %.1f m flat%s%s", xyz[0], xyz[1], xyz[2], form, cur[0], cur[1], cur[2],
            sqrtf(dx * dx + dz * dz) / 100.f, id[0] ? " - Fight now row " : "", id);
    else
        Log("Rematch: white dot %.0f %.0f %.0f (%s) - player position unknown%s%s", xyz[0], xyz[1], xyz[2], form, id[0] ? " - Fight now row " : "", id);
}
}  // namespace
void HkDotIndex(uint64_t ctx, uint64_t, uint64_t, uint64_t, const uint64_t*) { LogWhiteDot(ctx, "SetCompassDestinationIndex"); }
void HkDot(uint64_t ctx, uint64_t, uint64_t, uint64_t, const uint64_t*) { LogWhiteDot(ctx, "SetCompassDestination"); }
namespace {
// HkArena helpers (split #161755)
static void HkArenaMission(uint64_t& g, uint64_t& ms, uint32_t& mis, uint32_t& rp) {
    if (Rd(at::MissionMgr(), g) && g && Rd(g + 8, ms) && ms) {
        Rd(ms + 0x28, mis);
        Rd(ms + 0x14, rp);
    }
}
static void HkArenaIds(const char (&pl)[256], char (&ids)[256], size_t& k) {
    for (const char* q = pl; *q && k + 12 < sizeof(ids);) {  // " 65092(-0.4s) ..." -> "65092 ..."
        while (*q == ' ') ++q;
        char* e = nullptr;
        const unsigned long v = strtoul(q, &e, 10);
        if (e == q) break;
        k += (size_t)snprintf(ids + k, sizeof(ids) - k, "%s%lu", k ? " " : "", v);
        q = e;
        while (*q && *q != ' ') ++q;
    }
}
static void HkArenaHeader(bool fresh, HANDLE h, DWORD& w) {
    if (fresh) {
        static const char kHdr[] = "# Nioh3BossRematch arena captures ([Rematch] ArenaCapture = 1): the player position at BossBattleMode start. Read at launch; "
                                   "overrides the catalogue arena point of that mission's boss. src before-load = where the player stood when the boss intro load began "
                                   "(= at the trigger); fight-start = no load before the fight. Lines without src (1.2.0) are ignored.\r\n"
                                   "mission\tplacements\tx\ty\tz\twhen\tsrc\r\n";
        WriteFile(h, kHdr, (DWORD)strlen(kHdr), &w, nullptr);
    }
}
}  // namespace
// BossBattleMode entry (game thread): the player position at every fight start; ArenaCapture = 1 appends it to the arenas file
void HkArena(uint64_t, uint64_t, uint64_t, uint64_t, const uint64_t*) {
    CoverFightBegan();
    float p[4] = {}, cur[4] = {};
    const bool curOk = PlayerPos(cur);
    const bool beforeLoad = PosAtLoadOk() && Ms() - LoadRiseAt() < 5000;  // the fight began right after a load: the intro moved the player
    if (beforeLoad) memcpy(p, PosAtLoad(), sizeof(p));
    else memcpy(p, cur, sizeof(p));
    const bool ok = beforeLoad || curOk;
    const char* src = beforeLoad ? "before-load" : "fight-start";
    uint64_t g = 0, ms = 0;
    uint32_t mis = 0, rp = 0;
    HkArenaMission(g, ms, mis, rp);
    char pl[256];
    fight::LastFightPlacements(pl, sizeof(pl));
    const int fr = FightRow();
    Log("Rematch: arena: BossBattleMode start - player now %.0f %.0f %.0f; %s %.0f %.0f %.0f (%s); mission 0x%X, retry point %u, placements created:%s%s%s",
        cur[0], cur[1], cur[2], beforeLoad ? "before the intro load" : "trigger point = now", p[0], p[1], p[2], src, mis, rp, pl[0] ? pl : " none",
        fr >= 0 ? " - Fight now row " : "", fr >= 0 ? Rows()[(size_t)fr].id : "");
    if (!Config().arenaCapture || !ok || !mis) return;
    // 1.4.0: with the spawn override the player starts on the arena point itself, and a long intro load (Yamagata 2026-10-10: 6.5 s,
    // past the 5 s window) made the capture take the post-intro spot 334650 (outside BOSSAREABOX) as 'fight-start' - a capture
    // there would break the row. The point is known already: no capture while the override is on.
    if (SpawnNow().st == 2) {
        Log("Rematch: arena: not captured - the player spawned on the arena point (start point override)");
        return;
    }
    char ids[256] = "";
    size_t k = 0;
    HkArenaIds(pl, ids, k);
    SYSTEMTIME st;
    GetLocalTime(&st);
    char line[400];
    const int n = snprintf(line, sizeof(line), "0x%04X\t%s\t%.0f\t%.0f\t%.0f\t%04u-%02u-%02u_%02u:%02u\t%s\r\n", mis, ids, p[0], p[1], p[2], st.wYear,
                           st.wMonth, st.wDay, st.wHour, st.wMinute, src);
    const std::wstring path = ArenaPath();
    const bool fresh = GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES;
    HANDLE h = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD w = 0;
    HkArenaHeader(fresh, h, w);
    WriteFile(h, line, (DWORD)n, &w, nullptr);
    CloseHandle(h);
    Log("Rematch: arena: captured -> %ls", path.c_str());
}

// ---- request validation shared by UI and pipe; nullptr = ok ----
const char* CanStart(int row, uint32_t& kind) {
    const Row& r = Rows()[(size_t)row];
    if (ReachRow(row)) return "this boss has no mission; use Fight now";
    if (r.route == rcore::kX) return r.reason[0] ? r.reason : "no route";
    if (!r.Verified() && !Config().showUnverified) return "unverified ([Rematch] ShowUnverified = 1 allows it; verify_all.ps1 verifies)";
    if (r.route == rcore::kE) {
        if (!EmakiOk()) return EmakiWhy();
        kind = kReqEmaki;
        return nullptr;
    }
    if (r.route == rcore::kD || ((r.route == rcore::kR || r.route == rcore::kH) && Config().directStart)) {
        kind = kReqDirect;
        return nullptr;
    }
    if (!RaOk()) return RaWhy();
    if (r.route == rcore::kH && !Config().hiddenDuels) return "hidden duel: set [Rematch] HiddenDuels = 1 (or DirectStart = 1)";
    kind = kReqOpen;
    return nullptr;
}
// Fight now (straight to the boss): R / H / D rows with a start point next to the boss; opt-in, so no 'verified' gate.
// A row with no placement takes the mission start from the catalogue (#89329). It borrows no other arena table.
const char* CanFight(int row) {
    const Row& r = Rows()[(size_t)row];
    if (!Config().fightNow) return "Fight now is off ([Rematch] FightNow = 1 turns it on)";
    if (ReachRow(row)) return CanReach(row);
    if (!FnowOk()) return FnowWhy();
    if (r.route == rcore::kE) {
        if (!EmakiOk()) return EmakiWhy();
        if (r.emakiIndex < 0) return "this scroll row has no record";
        return nullptr;
    }
    if (r.route != rcore::kR && r.route != rcore::kH && r.route != rcore::kD) return "Fight now is for replayable missions only";
    if (!r.fightStart) return "no start point next to this boss in the catalogue (use the replay)";
    return GearGate(r.missionId, r.world);
}
const char* CanShrine(int row) {
    if (Rows()[(size_t)row].route == rcore::kE) return "a Picture Scroll has no shrine; Fight now starts this record";
    if (const char* w = CanFight(row)) return w;
    if (ReachRow(row)) return "no shrine: he belongs to no mission";
    if (Rows()[(size_t)row].atFight) return "no separate shrine: this mission starts at the fight";
    return nullptr;
}
const char* CanArena(int row) {
    if (const char* w = CanFight(row)) return w;
    const Row& r = Rows()[(size_t)row];
    if (r.atFight || ReachRow(row)) return nullptr;
    if (!Config().fightWarp) return "arena warp off ([Rematch] FightNowWarp = 1 turns it on)";
    if (!WarpOk()) return WarpWhy();
    if (const char* why = r.NoArenaWhy()) return why;
    if (!r.arenaOk) return "no arena position yet (fight it once with [Rematch] ArenaCapture = 1)";
    return nullptr;
}
}  // namespace rematch
}  // namespace addon
