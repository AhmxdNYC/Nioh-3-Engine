// rm_warp.cpp - where the player is put: the player's position, the game's warp, the spawn point override of one start.
#include "rm_warp.h"
#include "rm_say.h"
#include "rm_start.h"
#include "rm_rows.h"
#include "rm_attempt.h"
#include "rm_fight.h"

namespace addon {
namespace rematch {
namespace {
// WARP: Player::SetPos tail (sites chk:SetPos_tail_a / _b): call targets read from the two matches
uintptr_t F_SETPOSYAW, F_ACTORSYNC, F_POSNOTIFY, F_SCENEPOS, F_STAGEPATH, G_SCENE;
// SPAWN (1.4.0): appear in the arena from the first frame. The game places the player (1C0F24C) and centres the stage streaming
// (223B8F0) on the warp-point record of the retry point = our start point; the add-on writes the arena point into that record's
// spawn x y z yaw (+40h..+4Fh) and clears its arrival-camera bit (+8 bit 4, 2239C3C) while the Fight now runs. In memory only:
// the start point id (the retry point the game may save) never changes, and the record is restored when the Fight now ends.
uintptr_t F_WPFIND;
bool g_spawnOk = false;
const char* g_spawnWhy = "";
}  // namespace

// ---- player position + the game's own warp (game thread) ----
uint64_t PlayerChar() {  // PlayerCharacterGet(0) 20A914 = [[PlayerTab] + slot0Off]
    uint64_t pt = 0, pl = 0;
    return Rd(at::PlayerTab(), pt) && pt && Rd(pt + PlayerTabSlot0Off(), pl) ? pl : 0;
}
bool PlayerPos(float out[4]) {  // character +0x110 = position (Player::SetPos reads it right after the write: chk:SetPos_tail_a)
    const uint64_t ch = PlayerChar();
    return ch && Copy(out, ch + 0x110, 16);
}
namespace {
// The tail of Player::SetPos 23AB4DC (23AB658..23AB6F4) with our values: CharacterSetPositionYaw(ch, pos, yawDeg), the physics
// controller vcall +D0h, actor manager [[45B9E40]] +48h -> +D0h = pos + A429B4(manager) sync, 1C2A3CC(pos), scene cfg +10B0h = pos / +10C0h = 1 +
// 3A083C(cfg+500h, cfg+10B0h), StagePathInitStep(cfg+500h, 1) (stage streaming around the new position).
int g_warpStep = 0;  // the last CallWarp step reached (for the log when it fails)
}  // namespace
int CallWarp(float x, float y, float z, float yawDeg) {
    const uint64_t ch = PlayerChar();
    if (!ch) return 1;
    alignas(16) float pos[4] = {x, y, z, 1.0f};
    g_warpStep = 0;
    if (!F_SETPOSYAW || !F_ACTORSYNC || !F_POSNOTIFY || !F_SCENEPOS || !F_STAGEPATH || !at::CharMgr() || !G_SCENE) return 2;  // #anybuild: site not resolved on this build - no call
    __try {
        g_warpStep = 1;
        ((void (*)(uint64_t, const float*, float))F_SETPOSYAW)(ch, pos, yawDeg);
        const uint64_t a = *(const uint64_t*)(ch + 0x3B0);
        uint64_t c = *(const uint64_t*)(a + 0x28);
        if (!c) c = *(const uint64_t*)(a + 0x18);
        const uint64_t vt = *(const uint64_t*)c;
        g_warpStep = 2;
        ((void (*)(uint64_t)) * (const uint64_t*)(vt + 0xD0))(c);
        g_warpStep = 3;
        const uint64_t am = *(const uint64_t*)*(const uint64_t*)at::CharMgr();  // 23AB685: mov rax,[rip+g]; 23AB693: mov rcx,[rax] (1.2.0 missed this load)
        memcpy((void*)(*(const uint64_t*)(am + 0x48) + 0xD0), (const void*)(ch + 0x110), 16);
        g_warpStep = 4;
        ((void (*)(uint64_t))F_ACTORSYNC)(am);
        g_warpStep = 5;
        ((void (*)(uint64_t))F_POSNOTIFY)(ch + 0x110);
        const uint64_t sc = *(const uint64_t*)G_SCENE;
        memcpy((void*)(sc + 0x10B0), (const void*)(ch + 0x110), 16);
        *(volatile uint8_t*)(sc + 0x10C0) = 1;
        g_warpStep = 6;
        ((void (*)(uint64_t, uint64_t))F_SCENEPOS)(sc + 0x500, sc + 0x10B0);
        g_warpStep = 7;
        ((void (*)(uint64_t, uint8_t))F_STAGEPATH)(sc + 0x500, 1);
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 2;
    }
}
namespace {
uintptr_t Rel32(uintptr_t insn, int immOff, int len) {
    int32_t d = 0;
    return Rd(insn + immOff, d) ? insn + len + d : 0;
}
}  // namespace
bool ResolveWarp(const char** why) {
    const uintptr_t a = Site("chk:SetPos_tail_a"), b = Site("chk:SetPos_tail_b");
    uint8_t e[5] = {};
    if (!a || !b || !Copy(e, a + 0xB, 1) || !Copy(e + 1, a + 0x4A, 1) || !Copy(e + 2, b + 7, 1) || !Copy(e + 3, b + 0x33, 1) ||
        !Copy(e + 4, b + 0x48, 1) || e[0] != 0xE8 || e[1] != 0xE8 || e[2] != 0xE8 || e[3] != 0xE8 || e[4] != 0xE8) {
        *why = "Player::SetPos tail calls not where expected";
        PSkip_Off("BossRematch", "Rematch WARP (Player::SetPos tail guard)", "FightNowWarp");  // #163749
        return false;
    }
    F_SETPOSYAW = Rel32(a + 0xB, 1, 5);
    F_ACTORSYNC = Rel32(a + 0x4A, 1, 5);
    F_POSNOTIFY = Rel32(b + 7, 1, 5);
    F_SCENEPOS = Rel32(b + 0x33, 1, 5);
    F_STAGEPATH = Rel32(b + 0x48, 1, 5);
    G_SCENE = Rel32(b + 0xC, 3, 7);
    const uintptr_t am = Rel32(a + 0x2D, 3, 7);
    const uintptr_t lo = g_img.base, hi = g_img.end;
    for (uintptr_t f : {F_SETPOSYAW, F_ACTORSYNC, F_POSNOTIFY, F_SCENEPOS, F_STAGEPATH, G_SCENE})
        if (f < lo || f >= hi) {
            *why = "a Player::SetPos call target is outside the image";
            PSkip_Off("BossRematch", "Rematch WARP (Player::SetPos tail guard)", "FightNowWarp");  // #163749
            return false;
        }
    if (am != at::CharMgr()) {
        *why = "Player::SetPos actor manager differs from g:CharMgr";
        PSkip_Off("BossRematch", "Rematch WARP (Player::SetPos tail guard)", "FightNowWarp");  // #163749
        return false;
    }
    return true;
}
namespace {
// SPAWN sites: the player placement's WarpPointFind / pos / yaw calls and the arrival camera's lookup must be the ones we patch for
bool ResolveSpawn(const char** why) {
    F_WPFIND = Site("fn:WarpPointFind");
    const uintptr_t pos = Site("chk:WarpPointPos_40"), yaw = Site("chk:WarpPointYaw_4C"), pr = Site("chk:PlayerPlace_Retry14"),
                    pf = Site("chk:PlayerPlace_Find"), cam = Site("chk:CamFlag4_Retry14");
    if (!F_WPFIND || !pos || !yaw || !pr || !pf || !cam) {
        *why = "a SPAWN site is missing";
        return false;
    }
    // v2.02 starts +0xA/+0xD before the +40h/+4Ch reads; DLC2 adds a flag-branch preamble before them.
    // Verify via .pdata (RtlLookupFunctionEntry) that each chk site lies inside the exact getter PlayerPlace_Find calls.
    auto sameFn = [](uintptr_t fnStart, uintptr_t inside) -> bool {
        if (!fnStart || inside < fnStart) return false;
        DWORD64 ib = 0;
        PRUNTIME_FUNCTION rf = RtlLookupFunctionEntry(inside, &ib, nullptr);
        return rf && (uintptr_t)(ib + rf->BeginAddress) == fnStart && inside < (uintptr_t)(ib + rf->EndAddress);
    };
    if (Rel32(pf, 1, 5) != F_WPFIND || !sameFn(Rel32(pf + 0x18, 1, 5), pos) || !sameFn(Rel32(pf + 0x2B, 1, 5), yaw)) {
        *why = "the player placement does not call WarpPointFind / the record pos / yaw getters";
        PSkip_Off("BossRematch", "Rematch SPAWN (player placement guard)", "FightNowSpawn");  // #163749
        return false;
    }
    if (Rel32(cam + 0xE, 1, 5) != F_WPFIND || Rel32(pr, 3, 7) != at::MissionMgr() || Rel32(cam, 3, 7) != at::MissionMgr()) {
        *why = "the placement / arrival camera do not read the retry point of g:MissionMgr";
        PSkip_Off("BossRematch", "Rematch SPAWN (player placement guard)", "FightNowSpawn");  // #163749
        return false;
    }
    return true;
}
}  // namespace
void SpawnReady() { g_spawnOk = GroupOk("SPAWN", &g_spawnWhy) && ResolveSpawn(&g_spawnWhy); }
namespace {
uint64_t CallWpFind(uint32_t id) {  // WarpPointFind 137DCC: a pure lookup in the point-set registry, 0 when not loaded
    if (!F_WPFIND) return 0;  // #anybuild: site not resolved on this build - no call
    __try {
        return ((uint64_t (*)(uint32_t))F_WPFIND)(id);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
Spawn g_sp;
void SpawnLast(const char* v) { strncpy_s(g_sp.last, v, _TRUNCATE); }
bool SpawnWrite(uint64_t rec, const float* xyzw, uint32_t flags) { return WrBytes(rec + 0x40, xyzw, 16) && WrBytes(rec + 8, &flags, 4); }
// SpawnApply helpers (split #163701)
static __forceinline void SpawnApplyNotStart(const Row& r, const float (&cur)[4]) {
    g_sp.st = 0;
    SpawnLast("failed");
    Log("Rematch: F %s: spawn override NOT applied - record %u spawns at %.0f %.0f %.0f, the catalogue says %.0f %.0f %.0f (warp fallback)", r.id,
        g_sp.point, cur[0], cur[1], cur[2], r.warp[0], r.warp[1], r.warp[2]);
}
// Game thread: apply once; ambiguous reload/rewrite retains recovery ownership.
void SpawnApply(const Row& r, const char* when) {
    if (!AttemptEffectsAllowed()) return;
    if (g_sp.st >= 3) return;
    const uint64_t rec = CallWpFind(g_sp.point);
    if (!rec) {
        if (g_sp.st == 2) g_sp.st = 3;
        return;  // lookup failure cannot discard an existing recovery record
    }
    uint32_t id = 0, flags = 0;
    float cur[4] = {};
    if (!Rd(rec, id) || id != g_sp.point || !Rd(rec + 8, flags) || !Copy(cur, rec + 0x40, 16)) {
        g_sp.st = g_sp.st == 2 ? 3 : 0;
        SpawnLast("failed");
        Log("Rematch: F %s: spawn override NOT applied - warp-point record %u at %016llX is not readable as expected (id %u)", r.id, g_sp.point,
            (unsigned long long)rec, id);
        return;
    }
    if (rec == g_sp.rec && g_sp.st == 2 && !memcmp(cur, g_sp.mine, 16) && flags == g_sp.mineFlags) return;  // still ours
    if (g_sp.st == 2) {
        // Reload/rewrite does not prove the old object's lifetime. Retain its
        // recovery record rather than adopting game-owned bytes as originals.
        g_sp.st = 4;
        SpawnLast("recovery");
        return;
    }
    if (g_sp.st != 2) {  // first time: the record must be the catalogue's start point (catalogue warp_x.. = the shipped +40h)
        if (!rcore::SpawnRecordMatches(r, cur)) {
            SpawnApplyNotStart(r, cur);
            return;
        }
    } else
        ++g_sp.reapplied;
    memcpy(g_sp.orig, cur, 16);
    g_sp.origFlags = flags;
    memcpy(g_sp.mine, r.arena, 16);
    g_sp.mineFlags = rcore::SpawnFlags(flags);  // no arrival-camera preset (it is aimed for the start point); the camera follows the player
    g_sp.rec = rec;
    g_sp.st = 3;  // retain recovery BEFORE either write, including partial failure
    if (!SpawnWrite(rec, g_sp.mine, g_sp.mineFlags) || CallWpFind(g_sp.point) != rec ||
        !Rd(rec, id) || id != g_sp.point || !Copy(cur, rec + 0x40, 16) ||
        !Rd(rec + 8, flags) || memcmp(cur, g_sp.mine, 16) || flags != g_sp.mineFlags) {
        SpawnRestore("apply failed");
        SpawnLast("failed");
        Log("Rematch: F %s: spawn override NOT applied - record %u not writable (warp fallback)", r.id, g_sp.point);
        return;
    }
    g_sp.rec = rec;
    g_sp.st = 2;
    SpawnLast("applied");
    Log("Rematch: F %s: spawn override %s (%s): start point %u record %016llX spawn %.0f %.0f %.0f yaw %.0f flags %X -> arena %.0f %.0f %.0f yaw %.0f flags %X",
        r.id, g_sp.reapplied ? "RE-applied (the game rewrote the record)" : "applied", when, g_sp.point, (unsigned long long)rec, g_sp.orig[0], g_sp.orig[1],
        g_sp.orig[2], g_sp.orig[3], g_sp.origFlags, g_sp.mine[0], g_sp.mine[1], g_sp.mine[2], g_sp.mine[3], g_sp.mineFlags);
}
}  // namespace
bool SpawnRestore(const char* why) {
    if (g_sp.st == 4) return false;
    if (g_sp.st >= 2) {
        g_sp.st = 3;
        g_sp.landCheck = false;
        float cur[4] = {};
        uint32_t flags = 0, id = 0;
        const uint64_t current = CallWpFind(g_sp.point);
        if (!current) return false;
        if (current != g_sp.rec) { g_sp.st = 4; return false; }
        if (!Rd(current, id) || !Copy(cur, current + 0x40, 16) || !Rd(current + 8, flags)) return false;
        if (id != g_sp.point ||
            (memcmp(cur, g_sp.mine, 16) && memcmp(cur, g_sp.orig, 16)) ||
            (flags != g_sp.mineFlags && flags != g_sp.origFlags)) { g_sp.st = 4; return false; }
        // Each field may already have been restored by a partial attempt.
        if (memcmp(cur, g_sp.orig, 16) && !WrBytes(current + 0x40, g_sp.orig, 16)) return false;
        if (flags != g_sp.origFlags && !WrBytes(current + 8, &g_sp.origFlags, 4)) return false;
        if (CallWpFind(g_sp.point) != current || !Rd(current, id) || id != g_sp.point ||
            !Copy(cur, current + 0x40, 16) || !Rd(current + 8, flags) ||
            memcmp(cur, g_sp.orig, 16) || flags != g_sp.origFlags) return false;
        Log("Rematch: spawn override restored and verified (%s): record %u", why, g_sp.point);
    }
    g_sp.st = 0;
    g_sp.rec = 0;
    g_sp.landCheck = false;
    return true;
}
void EdSpawnArm(const Row& r, uint32_t start, bool warp) {
    SpawnRestore("new Fight now");
    SpawnLast("-");
    g_sp.reapplied = 0;
    if (FightWarp() && Config().fightSpawn && g_spawnOk) {  // appear there from the first frame; the warp stays as the fallback
        g_sp.st = 1;
        g_sp.point = start;
        SpawnLast("pending");
        Log("Rematch: F %s: spawn override armed: start point %u will spawn at the arena point once the load begins (record %s now)", r.id, start,
            CallWpFind(start) ? "loaded" : "not loaded yet");
    } else if (FightWarp())
        Log("Rematch: F %s: no spawn override (%s) - warp after the landing", r.id, !Config().fightSpawn ? "[Rematch] FightNowSpawn = 0" : g_spawnWhy);
    else if (warp)
        Log("Rematch: F %s: no warp needed - the mission starts at the fight", r.id);
}

// game thread, every tick while a spawn override is armed / applied
void SpawnTick(const Snap& s, ULONGLONG t, bool loadEnded) {
    if (TrainingDestination()) return;
    if (!AttemptEffectsAllowed()) return;
    if (g_sp.st >= 3) return;  // no automatic mutation/reapply during recovery
    if (!g_sp.st || FightRow() < 0 || !FightOn()) return;
    const Row& r = Rows()[(size_t)FightRow()];
    if (s.online || s.guest) {
        Log("Rematch: F %s: online / co-op during Fight now - spawn override removed", r.id);
        SpawnRestore("online");
        SpawnLast("failed");
        return;
    }
    if (NativeGate(s)) return;  // retain ownership while state is unknown; do not apply/reapply
    if (g_sp.st == 1) {
        if (s.st[2]) SpawnApply(r, "load began");  // apply once the mission load runs (never in the mission we are leaving)
        else if (loadEnded) {
            g_sp.st = 0;
            SpawnLast("failed");
            Log("Rematch: F %s: spawn override NOT applied - warp-point record %u was never found during the load (warp fallback)", r.id, g_sp.point);
        }
        return;
    }
    if (loadEnded) g_sp.landCheck = true;
    if (s.st[2] || t >= g_sp.nextCheck) {  // keep it ours while loading (death / retry reload) and once a second otherwise
        g_sp.nextCheck = t + 1000;
        SpawnApply(r, "check");
    }
    if (g_sp.landCheck && !s.st[2] && s.player) {
        float p[4] = {};
        if (!PlayerPos(p)) return;
        g_sp.landCheck = false;
        const float ax = p[0] - r.arena[0], az = p[2] - r.arena[2], sx = p[0] - r.warp[0], sz = p[2] - r.warp[2];
        const bool atStart = rcore::AtStartPoint(r, p);
        if (strcmp(g_sp.last, "failed") != 0) SpawnLast(atStart ? "start" : "arena");
        Log("Rematch: F %s: first frame after the load (#%d in the mission): player %.0f %.0f %.0f - %s (%.1f m from the arena point, %.1f m from the start "
            "point)",
            r.id, FightLoads(), p[0], p[1], p[2], atStart ? "AT THE START POINT (override did not take)" : "in the arena", sqrtf(ax * ax + az * az) / 100.0f,
            sqrtf(sx * sx + sz * sz) / 100.0f);
    }
}

// ---- what other files may read ----
bool SpawnOk() { return g_spawnOk; }
const char* SpawnWhy() { return g_spawnWhy; }
int WarpStep() { return g_warpStep; }
const Spawn& SpawnNow() { return g_sp; }
}  // namespace rematch
}  // namespace addon
