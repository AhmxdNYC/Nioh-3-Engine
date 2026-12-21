// bosslog.cpp - BossLog / RematchLog / InvLog (moved from Nioh3EngineFix 1.7.40 into the add-on; log-only, game behaviour unchanged)
// and the FIGHT state the rematch uses (fight count, in-fight flag, placements created before the last BossBattleMode).
// [Debug] BossLog / RematchLog / InvLog in Nioh3BossRematch.ini (all 0 by default). Every hook: the handler runs, then the
// original instructions, with all argument registers and xmm0-5 intact (hooks.cpp). Sites resolve by pattern / native name.
#include "common/addon.h"
#include "common/game_rvas.h"
#include "../shared/gamerva.h"
#include "seal_use_gate.h"
#include "common/press_queue.h"
#include "common/form_tab_chord.h"  // GH #332
#include "../soul_cores/form_core_equipment.h"
#include "seal_data_hits.h"
#include "steer_wall.h"  // TASK #141407
#include "../shared/soul_camera_vertical.h"
#include "sc_logic_bind.h"  // TASK #195806: logic lives in Nioh3SoulCores.dll
#include "../shared/hit_owner.h"  // TASK #142938
#include "../shared/pattern_skip.h"  // #163749: byte-guard misses -> one Report line
#include "training_mod.h"

#include <intrin.h>
#include <tlhelp32.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <map>
#include <set>
#include <cmath>
#include <algorithm>
#include <new>
#include "../controller_features.h"  // human 2026-12-13 [General] ControllerFeatures
#include "../shared/n3modules.h"  // N3ModA/W: module .dll first, then the layout-1 root .asi (TASK #197037)

namespace addon {
namespace fight {
volatile LONG g_fights = 0, g_active = 0, g_ends = 0;
}
namespace rematch { uint32_t RematchScrollMission(); }
namespace bosslog {
namespace {
bool g_logOn = false;  // [Debug] BossLog or RematchLog: write BossLog lines (the fight state is tracked either way)
SRWLOCK g_lastLock = SRWLOCK_INIT;
char g_lastPlac[256] = "";
uintptr_t g_imgEnd = 0;

uintptr_t g_base = 0;
// TASK #194914: g_base + rva for rva = Grva(0x...) of a game function / global; 0 when rva is 0 (rvas.json entry not found on this build: g_base + 0
// is the PE header, a call there faults and a read gives a nonzero "pointer"). Verify() already wrote the "game address +<rva>" Report line
// for every missing entry; `what` adds one named "skipped" line for the feature (PSkip_Off writes a line once per process).
static uintptr_t GFn(uint32_t rva, const char* what) {
    if (rva) return g_base + rva;
    if (what) PSkip_Off("BossRematch", what, nullptr);
    return 0;
}
double Now() { return fight::Now(); }
uint64_t Qpc() {
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    return (uint64_t)q.QuadPart;
}
double g_qpcSec = 0;
// resolved globals / functions (sites.cpp); 0 when the group did not resolve (every read is SEH-guarded and fails cleanly)
uintptr_t G_NET = 0, G_PM = 0, G_CH = 0, G_INV = 0, G_DATA = 0, G_MS = 0, G_QUEUE = 0, F_CLR0 = 0, F_CLR1 = 0, F_UNL = 0;

// ---- state (fights are sequential; the script thread runs all of these) ----
std::atomic<int> g_fight{0};
std::atomic<bool> g_active{false};
std::atomic<uint64_t> g_t0{0};
std::atomic<double> g_endAt{-1e9};
std::atomic<int> g_flagCount{0};
std::atomic<uint32_t> g_lastMission{0};
std::atomic<int> g_logOwn{0};    // this BossBattleMode opened a Report row (a Training session did not)
std::atomic<int> g_clearWin{0};  // SetMissionClearFlag while that fight was up = the boss died

std::atomic<uint64_t> g_logToken{0};
std::atomic<uint32_t> g_logMission{0};
uint32_t RunningLogMission() {
    __try {
        const uint64_t mgr = G_MS ? *(const uint64_t*)G_MS : 0;
        const uint64_t state = mgr ? *(const uint64_t*)(mgr + 8) : 0;
        return state ? *(const uint32_t*)(state + 0x28) : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
// Training owns a generated multi-boss roster across native script phases.
// This observes ownership only: it never changes native boss mode or mission flags.
bool RosterPending() {
    HMODULE tr = TrainingModule();
    auto pending = tr ? (int (*)())GetProcAddress(tr, "Nioh3Training_RosterPending") : nullptr;
    return pending && pending() != 0;
}
// Phase notifications always reach Training, even while its grace window owns the report.
void NativePhase(int phase) {
    HMODULE tr = TrainingModule();
    auto notify = tr ? (void (*)(int))GetProcAddress(tr, "Nioh3Training_NativePhase") : nullptr;
    if (notify) notify(phase);
}
void MaybeStart(const char* placementName) {
    HMODULE tr = TrainingModule();
    auto token = tr ? (uint64_t (*)())GetProcAddress(tr, "Nioh3Training_FightToken") : nullptr;
    const uint64_t currentToken = token ? token() : 0;
    if (g_logOwn.load() && currentToken && currentToken == g_logToken.load() &&
        g_logMission.load() == RunningLogMission() && RosterPending()) return;
    // Training may already have closed the preceding attempt during its phase grace.
    // A stale owner (even in the same mission) must never swallow the next start.
    g_logOwn.store(0); g_logToken.store(0); g_logMission.store(0);
    if (!tr) return;
    auto act = (int (*)())GetProcAddress(tr, "Nioh3Training_SessionActive");
    if (act && (act() & 1)) return;  // Practice or Boss Match already opened the row
    auto mark = (void (*)(int, int, const char*))GetProcAddress(tr, "Nioh3Training_FightMark");
    if (!mark) return;
    const char* n = rematch::FightLogName();
    if (!n || !n[0]) n = placementName;
    if (!n || !n[0]) n = "boss";
    auto markEx = (void (*)(int, int, const char*, const char*))GetProcAddress(tr, "Nioh3Training_FightMarkEx");
    if (markEx) markEx(rematch::FightLogMode(), 1, n, rematch::FightLogId());
    else mark(rematch::FightLogMode(), 1, n);
    g_clearWin.store(0);
    g_logOwn.store(1);
    g_logToken.store(token ? token() : 0);
    g_logMission.store(RunningLogMission());
}
void MaybeEnd() {
    if (RosterPending()) return; // an intermediate boss-mode end is not the roster result
    if (!g_logOwn.exchange(0)) return;
    HMODULE tr = TrainingModule();
    auto mark = tr ? (void (*)(int, int, const char*))GetProcAddress(tr, "Nioh3Training_FightMark") : nullptr;
    if (!mark) return;
    mark(rematch::FightLogMode(), g_clearWin.exchange(0) ? 2 : 4, "");
}

constexpr int kRing = 16;
struct RingEnt {
    std::atomic<uint32_t> id{0};
    std::atomic<double> t{-1e9};
};
RingEnt g_ring[kRing];
std::atomic<uint32_t> g_ringN{0};

bool InFightOrGrace();  // defined after the RM state (also true inside a scroll/replay mission window)
double FightSec() { return (double)(Qpc() - g_t0.load()) * g_qpcSec; }

// ---- RematchLog state (1.7.21): a scroll / replay mission window, shared with the fight logger ----
bool g_rm = false;                            // [Debug] RematchLog
std::atomic<uint32_t> g_reqMission{0};        // mission requested by Emaki/replay and not yet seen to end (0 = none)
std::atomic<double> g_postUntil{-1e9};        // 30 s after a scroll/replay mission exit (rewards, clear)
bool RmBoss() { return g_reqMission.load() != 0 || Now() < g_postUntil.load(); }
bool InFightOrGrace() { return g_active.load() || Now() - g_endAt.load() < 20.0 || RmBoss(); }

// ---- loggers: rcx,rdx,r8,r9 are the hooked function's own arguments ----
void HkBegin(uint64_t ctx, uint64_t, uint64_t, uint64_t, const uint64_t*) {
    const int n = g_fight.fetch_add(1) + 1;
    const double t = Now();
    g_t0.store(Qpc());
    g_flagCount.store(0);
    g_active.store(true);
    if (g_logOn) Log("BossLog #%d: BossBattleMode start t=%.3f s (script ctx %p, last mission-clear id %u)", n, t, (void*)ctx,
          g_lastMission.load());
    char buf[256];
    size_t bl = 0;
    const uint32_t rn = g_ringN.load();
    for (uint32_t i = rn > kRing ? rn - kRing : 0; i < rn && bl + 40 < sizeof(buf); ++i) {
        const RingEnt& e = g_ring[i % kRing];
        const double age = t - e.t.load();
        if (age < 0 || age > 60.0) continue;
        bl += (size_t)snprintf(buf + bl, sizeof(buf) - bl, " %u(-%.1fs)", e.id.load(), age);
    }
    AcquireSRWLockExclusive(&g_lastLock);
    snprintf(g_lastPlac, sizeof(g_lastPlac), "%s", bl ? buf : "");
    ReleaseSRWLockExclusive(&g_lastLock);
    InterlockedExchange(&fight::g_active, 1);
    InterlockedIncrement(&fight::g_fights);
    if (g_logOn) Log("BossLog #%d: Character::Create placement ids in the last 60 s:%s", n, bl ? buf : " none");
    uint32_t newest = 0;
    double newestT = -1e9;
    for (uint32_t i = rn > kRing ? rn - kRing : 0; i < rn; ++i) {
        const RingEnt& e = g_ring[i % kRing];
        const double age = t - e.t.load();
        if (age < 0 || age > 60.0 || e.t.load() < newestT) continue;
        newestT = e.t.load();
        newest = e.id.load();
    }
    NativePhase(1);
    MaybeStart(rematch::NameForPlacement(newest));
}

void HkEnd(uint64_t, uint64_t, uint64_t, uint64_t, const uint64_t*) {
    const bool wasActive = g_active.load();
    const double t = Now();
    const double dur = wasActive ? FightSec() : 0.0;
    if (g_logOn) Log("BossLog #%d: BossBattleModeEnd t=%.3f s, fight %.1f s, %d mission flag sets inside", g_fight.load(), t, dur,
          g_flagCount.load());
    g_endAt.store(t);
    g_active.store(false);
    InterlockedExchange(&fight::g_active, 0);
    InterlockedIncrement(&fight::g_ends);  // Boss Rush: one count per script boss-mode end (boss_rush_core.h WinWatch)
    // Only the mission script ends boss mode this way: quitting, leaving and dying never reach this hook (#302: Ito, Sawamura).
    // The clear call can come much later or need the player's input, so it cannot decide the win.
    NativePhase(2);
    g_clearWin.store(1);
    rematch::NoteNativeWin();  // always; a roster still pending is checked where the attempt retires (v2, #80140)
    MaybeEnd();
    if (!wasActive) rematch::NoteWavesEnd();  // waves row: this end had no BossBattleMode
}

void HkCreate(uint64_t placementId, uint64_t arg2, uint64_t arg3, uint64_t arg4, const uint64_t*) {
    const uint32_t i = g_ringN.fetch_add(1);
    RingEnt& e = g_ring[i % kRing];
    e.id.store((uint32_t)placementId);
    e.t.store(Now());
    if (g_active.load() || RmBoss())
        if (g_logOn) Log("BossLog #%d: Character::Create placement %u (arg2 %u, flag %u, arg4 %u) t=%.3f s +%.1f s", g_fight.load(),
              (uint32_t)placementId, (uint32_t)arg2, (uint32_t)(uint8_t)arg3, (uint32_t)arg4, Now(), FightSec());
}

void HkFlag(uint64_t, uint64_t flagId, uint64_t val, uint64_t, const uint64_t*) {
    if (!InFightOrGrace()) return;
    g_flagCount.fetch_add(1);
    Log("BossLog #%d: SetMissionFlag id %u value %u t=%.3f s (%s)", g_fight.load(), (uint32_t)flagId, (uint32_t)(uint8_t)val,
          Now(), g_active.load() ? "in fight" : "after fight");
}

void HkGauge(uint64_t actorId, uint64_t, uint64_t, uint64_t, const uint64_t*) {
    Log("BossLog #%d: ShowBossGauge actor id %u t=%.3f s%s", g_fight.load(), (uint32_t)actorId, Now(),
          g_active.load() ? "" : " (outside BossBattleMode)");
}

void HkClear(uint64_t missionId, uint64_t, uint64_t, uint64_t, const uint64_t*) {
    g_lastMission.store((uint32_t)missionId);
    if (g_active.load()) g_clearWin.store(1);  // mission cleared during the fight: the boss died
    Log("BossLog #%d: SetMissionClearFlag mission id %u t=%.3f s (%s)", g_fight.load(), (uint32_t)missionId, Now(),
          InFightOrGrace() ? "fight window" : "no fight window");
}

// ---- reward grants (1.7.20) ----
// The reward natives are script bindings: rcx = the script VM context, the arguments live on the VM value stack and are
// popped by the wrapper's own argument reader (0x139938 -> 0x13BDB0). The hook runs BEFORE the original, so the args are
// still on the stack; they are read straight from memory (no game call, no mutation): vm = [ctx+8]; nargs = u16
// [[vm+8]+0xA6]; top = u16 [[vm+0x20]]; entry k = [vm+0x18] + (top - nargs + k) * 8 = {u32 value, u16 type}. Types as in
// 0x13BDB0: 1 int, 2 float, 3 byte/bool, 4 object pointer (not printed), other raw. Every read is SEH-guarded.
// Item/guardian/skill ids are logged as ids: the id -> text-id mapping is not known, so TextGetById (0x5A4B04) is not used.
constexpr double kRewardGrace = 30.0;
bool RewardWindow() { return g_active.load() || Now() - g_endAt.load() < kRewardGrace || RmBoss(); }

const char* const kRewardNames[] = {
    "Character::AddDropTable",
    "Character::AddDropFixItem",
    "Character::AddDropKeyItemDirectGet",
    "Character::ForceDropAmurita",
    "Character::ForceDropItem",
    "Character::ForceDropItemAndGet",
    "Character::EnemyForceKillWithItemDrop",
    "Item::AddItem",
    "Item::AddFixItem",
    "Item::AddMagicItem",
    "Item::AddItemNoNotice",
    "Item::AddEquipment",
    "Item::AddEquipmentBySlot",
    "Item::AddEquipmentPreset",
    "Player::AddGuardianSpirit",
    "Player::AddGuardianSpiritNoNotice",
    "Player::AddGuardianSpiritWithTimer",
    "Player::AddSkill",
    "Player::AddSkillDojo",
    "Player::AddMoney",
    "Mission::SetReward",
    "Mission::GetGameClearRewardNormal",
    "Mission::GetGameClearRewardHard",
};

// Formats the VM args of a script native as " a0=.. a1=.." (types as in addon::VmArgs). Returns nargs (-1 = unreadable).
int FmtVmArgs(uint64_t ctx, char* buf, size_t cap) {
    uint32_t val[8] = {0};
    uint16_t ty[8] = {0};
    const int n = VmArgs(ctx, val, ty, 8);
    size_t bl = 0;
    buf[0] = 0;
    for (int i = 0; i < n && i < 8 && bl + 24 < cap; ++i) {
        if (ty[i] == 2) {
            float f;
            memcpy(&f, &val[i], 4);
            bl += (size_t)snprintf(buf + bl, cap - bl, " a%d=%g", i, (double)f);
        } else if (ty[i] == 4) {
            bl += (size_t)snprintf(buf + bl, cap - bl, " a%d=<obj>", i);
        } else {
            bl += (size_t)snprintf(buf + bl, cap - bl, " a%d=%u%s", i, val[i], ty[i] == 1 ? "" : (ty[i] == 3 ? "(b)" : "(?)"));
        }
    }
    return n;
}

void LogReward(int id, uint64_t ctx) {
    if (!RewardWindow()) return;
    char buf[200];
    const int n = FmtVmArgs(ctx, buf, sizeof(buf));
    Log("BossLog #%d: REWARD %s nargs=%d%s t=%.3f s (%s +%.1f s)", g_fight.load(), kRewardNames[id], n, n > 0 ? buf : "", Now(),
          g_active.load() ? "in fight" : "after fight", g_active.load() ? FightSec() : Now() - g_endAt.load());
}
template <int I>
void HkRew(uint64_t ctx, uint64_t, uint64_t, uint64_t, const uint64_t*) {
    LogReward(I, ctx);
}

// GameClearRewardGrant(cl): 1 = Normal, 2 = Hard (not a script native; cl is a plain argument).
void HkGrant(uint64_t cl, uint64_t, uint64_t, uint64_t, const uint64_t*) {
    if (!RewardWindow()) return;
    Log("BossLog #%d: REWARD GameClearRewardGrant difficulty %u (1 normal, 2 hard) t=%.3f s (%s)", g_fight.load(), (uint32_t)(uint8_t)cl,
          Now(), g_active.load() ? "in fight" : "after fight");
}

// =====================================================================================================================
// RematchLog (1.7.21, [Debug] RematchLog = 1): Phase 0 of notes\boss-rematch-design.md. READ ONLY: the hooks log, then run the
// original instructions. The only game calls are the three pure clear/unlock getters (inside the replay-menu window).
// Every hook gets the caller RVA through `sp` (sp[0] = return address, sp[1..4] shadow, sp[5..] stack args).
// =====================================================================================================================
bool Plaus(uint64_t a) { return a >= 0x10000 && a < 0x00007FFFFFFFFFFFull; }
uint64_t CallerRva(const uint64_t* sp) {
    uint64_t r = 0;
    return Rd((uint64_t)sp, r) ? r - g_base : 0;
}
uint64_t StackArg(const uint64_t* sp, int i) {
    uint64_t r = 0;
    Rd((uint64_t)(sp + i), r);
    return r;
}

std::atomic<bool> g_winOpen{false};
std::atomic<double> g_menuUntil{-1e9}, g_reqAt{-1e9}, g_itemWatch{-1e9}, g_lastRate[8];
std::atomic<bool> g_reqEmaki{false}, g_seenIn{false}, g_pendReq{false}, g_pendSetup{false};
std::atomic<double> g_exitSince{-1.0};
std::atomic<uint32_t> g_msAtReq{0}, g_tickN{0};
std::atomic<uint32_t> g_recSeenN{0}, g_getSeenN{0}, g_listN{0};
std::atomic<uint32_t> g_recSeen[512], g_getSeen[512];
std::atomic<int> g_capSave{0}, g_capCms{0}, g_capSer{0};
std::atomic<bool> g_inGet{false};

bool RmAny() { return RmBoss() || Now() < g_menuUntil.load(); }
bool RateOk(int slot, double gap) {
    const double n = Now();
    if (n - g_lastRate[slot].load() < gap) return false;
    g_lastRate[slot].store(n);
    return true;
}
void OpenWin(const char* why) {
    if (!g_winOpen.exchange(true)) {
        g_recSeenN.store(0);
        g_getSeenN.store(0);
        g_listN.store(0);
        Log("RematchLog: window OPEN (%s) t=%.3f", why, Now());
    }
}
bool FirstTime(std::atomic<uint32_t>* arr, std::atomic<uint32_t>& cnt, uint32_t key, uint32_t cap) {
    const uint32_t n = cnt.load();
    for (uint32_t i = 0; i < n && i < cap; ++i)
        if (arr[i].load() == key) return false;
    if (n >= cap) return false;
    arr[cnt.fetch_add(1) % cap].store(key);
    return true;
}

void OnlineStr(char* o, size_t cap) {
    int conn = -1, host = -1, mode = -1, sub = -1;
    uint64_t net = 0, pm = 0;
    if (Rd(G_NET, net)) {
        if (!net) conn = 0;
        else {
            uint8_t c = 0, h = 0;
            if (Rd(net + 0x1DC, c)) conn = c;
            if (Rd(net + NetHostOff(), h)) host = h;
        }
    }
    if (Rd(G_PM, pm)) {
        if (!pm) mode = -2;
        else {
            int32_t m = 0, s = 0;
            if (Rd(pm + 0x34, m)) mode = m;
            if (Rd(pm + 0x30, s)) sub = s;
        }
    }
    snprintf(o, cap, "net{conn=%d host=%d} pm{mode=%d%s sub=%d}", conn, host, mode, mode == -2 ? "(null)" : "", sub);
}

uint64_t ChMgr() {
    uint64_t a = 0, b = 0;
    if (Rd(G_CH, a) && a && Rd(a, b)) return b;
    return 0;
}
void ChStr(char* o, size_t cap) {
    const uint64_t ch = ChMgr();
    uint8_t e = 0, k = 0, i = 0, l = 0;
    uint32_t a = 0, b = 0;
    if (!ch) {
        snprintf(o, cap, "ch{null}");
        return;
    }
    Rd(ch + ChEmakiOff(0x2BEF), e);
    Rd(ch + ChEmakiOff(0x2BF4), k);
    Rd(ch + ChEmakiOff(0x2C18), i);
    Rd(ch + ChEmakiOff(0x2BF8), a);
    Rd(ch + ChEmakiOff(0x2BFC), b);
    Rd(ch + ChEmakiOff(0x2C00), l);
    snprintf(o, cap, "ch{emakiByte=%02X key8=%02X isEmaki=%u list=%08X/%08X/%02X}", e, k, i, a, b, l);
}

// ---- inventory scroll item watch (Q6) ----
int g_itemIdx = -1;
uint8_t g_itemSnap[0xE8];
uint64_t InvBase() {
    uint64_t a = 0, b = 0;
    if (Rd(G_INV, a) && a && Rd(a, b)) return b;
    return 0;
}
void FindScrollItem(uint32_t keyId) {
    const uint64_t inv = InvBase();
    g_itemIdx = -1;
    if (!inv) {
        Log("RematchLog L2: inventory base unreadable");
        return;
    }
    uint64_t cnt = 0;
    Rd(inv + 0x23B4E0, cnt);
    const int lim = (cnt > 0 && cnt <= 2000) ? (int)cnt : 1500;
    int hits = 0;
    for (int i = 0; i < lim; ++i) {
        uint32_t id = 0;
        if (!Rd(inv + 0x224A60 + (uint64_t)i * 0xE8 + 0x20, id)) break;
        if (id != keyId) continue;
        if (!hits++) {
            g_itemIdx = i;
            char hb[0xE8 * 3 + 8];
            Hex(hb, sizeof(hb), inv + 0x224A60 + (uint64_t)i * 0xE8, 0xE8);
            Copy(g_itemSnap, inv + 0x224A60 + (uint64_t)i * 0xE8, 0xE8);
            Log("RematchLog L2: scroll item idx %d (key u32 %08X matches item+0x20) bytes[E8]=%s", i, keyId, hb);
        }
    }
    Log("RematchLog L2: inventory count u64@+23B4E0=%llu scanned %d entries, %d match key %08X", (unsigned long long)cnt, lim, hits, keyId);
    if (g_itemIdx >= 0) g_itemWatch.store(Now() + 3600.0);
}
void WatchItem() {
    if (g_itemIdx < 0 || Now() > g_itemWatch.load()) return;
    const uint64_t inv = InvBase();
    if (!inv) return;
    uint8_t cur[0xE8];
    if (!Copy(cur, inv + 0x224A60 + (uint64_t)g_itemIdx * 0xE8, 0xE8)) return;
    if (!memcmp(cur, g_itemSnap, 0xE8)) return;
    char b[600];
    size_t o = 0;
    int n = 0;
    for (int i = 0; i < 0xE8 && n < 24 && o + 24 < sizeof(b); ++i)
        if (cur[i] != g_itemSnap[i]) {
            o += (size_t)snprintf(b + o, sizeof(b) - o, " +%02X:%02X>%02X", i, g_itemSnap[i], cur[i]);
            ++n;
        }
    memcpy(g_itemSnap, cur, 0xE8);
    Log("RematchLog L2: scroll item idx %d changed:%s t=%.3f", g_itemIdx, b, Now());
}

// ---- L1: Emaki table dump (once) ----
bool g_tableDone = false;
void DumpTable() {
    uint64_t d = 0, T = 0, B = 0, M = 0;
    if (!Rd(G_DATA, d) || !d || !Rd(d + EmakiTableOff(), T) || !T || !Rd(T, B) || !B || !Rd(T + 0x20, M) || !M) return;
    uint32_t count = 0;
    if (!Rd(B + 4, count) || count == 0 || count > 2000) return;
    uint8_t emptyKey = 0;
    uint64_t vb = 0, ve = 0;
    Rd(M + 4, emptyKey);
    Rd(M + 8, vb);
    Rd(M + 0x10, ve);
    const uint64_t ents = (vb && ve > vb) ? (ve - vb) / 8 : 0;
    Log("RematchLog L1: Emaki table T=%p B=%p count=%u M=%p emptyKey=%02X mapEntries=%llu", (void*)T, (void*)B, count, (void*)M, emptyKey,
          (unsigned long long)ents);
    const size_t stride = EmakiRecStride();
    for (uint32_t i = 0; i < count; ++i) {
        char hb[0x34 * 3 + 4];
        Hex(hb, sizeof(hb), B + 8 + (uint64_t)i * stride, stride);
        Log("RematchLog L1: EMAKI[%u] %s", i, hb);
    }
    for (uint64_t j = 0; j < ents && j < 4000; ++j) {
        uint8_t bb = 0;
        uint32_t idx = 0;
        Rd(vb + j * 8, bb);
        Rd(vb + j * 8 + 4, idx);
        if (bb != emptyKey) Log("RematchLog L1: EMAKIMAP[%llu] byte=%02X recordIndex=%u", (unsigned long long)j, bb, idx);
    }
    g_tableDone = true;
}

// ---- L4: per-tick state (MissionLoadStep entry) ----
struct St {
    uint8_t ms10 = 0, ms11 = 0, b2bef = 0, b2bf4 = 0, b2c18 = 0, b2c00 = 0;
    uint32_t ms14 = 0, ms24 = 0, d2bf8 = 0, d2bfc = 0;
    int conn = -1, host = -1, mode = -1, sub = -1;
    uint64_t invCnt = 0;
    bool msOk = false, chOk = false;
};
St g_prev;
bool g_havePrev = false;
double g_lastL4 = -1e9;
uint8_t g_slotPrev[3][kMaxQueueSlotSize];
bool g_slotHave = false;

void ReadState(St& s) {
    uint64_t g = 0, ms = 0;
    if (Rd(G_MS, g) && g && Rd(g + 8, ms) && ms) {
        s.msOk = Rd(ms + 0x10, s.ms10) & Rd(ms + 0x11, s.ms11) & Rd(ms + 0x14, s.ms14) & Rd(ms + 0x24, s.ms24);
    }
    const uint64_t ch = ChMgr();
    if (ch)
        s.chOk = Rd(ch + ChEmakiOff(0x2BEF), s.b2bef) & Rd(ch + ChEmakiOff(0x2BF4), s.b2bf4) & Rd(ch + ChEmakiOff(0x2C18), s.b2c18) &
                 Rd(ch + ChEmakiOff(0x2C00), s.b2c00) & Rd(ch + ChEmakiOff(0x2BF8), s.d2bf8) & Rd(ch + ChEmakiOff(0x2BFC), s.d2bfc);
    uint64_t net = 0, pm = 0;
    if (Rd(G_NET, net)) {
        if (!net) s.conn = 0;
        else {
            uint8_t c = 0, h = 0;
            if (Rd(net + 0x1DC, c)) s.conn = c;
            if (Rd(net + NetHostOff(), h)) s.host = h;
        }
    }
    if (Rd(G_PM, pm)) {
        if (!pm) s.mode = -2;
        else {
            int32_t m = 0, q = 0;
            if (Rd(pm + 0x34, m)) s.mode = m;
            if (Rd(pm + 0x30, q)) s.sub = q;
        }
    }
    const uint64_t inv = InvBase();
    if (inv) Rd(inv + 0x23B4E0, s.invCnt);
}
void LogState(const char* tag, const St& s) {
    Log("RematchLog L4 %s tick=%u t=%.3f ms{lvl=%u row=%u mission=%u(0x%X) mode=%u%s} ch{emakiByte=%02X key8=%02X isEmaki=%u list=%08X/%08X/%02X%s} "
          "net{conn=%d host=%d} pm{mode=%d sub=%d} invCnt=%llu",
          tag, g_tickN.load(), Now(), s.ms10, s.ms11, s.ms14, s.ms14, s.ms24, s.msOk ? "" : " ?", s.b2bef, s.b2bf4, s.b2c18, s.d2bf8, s.d2bfc, s.b2c00,
          s.chOk ? "" : " ?", s.conn, s.host, s.mode, s.sub, (unsigned long long)s.invCnt);
}

// Tick helpers (split #161540)
static __forceinline void TickQueueSlots(uint32_t tn, double n) {
    const size_t qSz = QueueSlotSize();
    for (int i = 0; i < 3; ++i) {
        uint8_t b[kMaxQueueSlotSize] = {};
        if (!Copy(b, G_QUEUE + (uint64_t)i * qSz, qSz)) continue;
        if (g_slotHave && !memcmp(b, g_slotPrev[i], qSz)) continue;
        uint32_t mis, sm, om;
        memcpy(&mis, b + 4, 4);
        memcpy(&sm, b + 0xC, 4);
        memcpy(&om, b + QueueOnlineModeOff(), 4);
        if (g_slotHave || mis || b[8]) {
            char hb[kMaxQueueSlotSize * 3 + 4];
            Hex(hb, sizeof(hb), (uint64_t)b, qSz);
            Log("RematchLog L4 slot%d tick=%u t=%.3f mission=%u(0x%X) region=%02X stageMission=%u onlineMode=%u bytes[%zX]=%s", i, tn, n, mis, mis, b[8],
                  sm, om, qSz, hb);
        }
        memcpy(g_slotPrev[i], b, qSz);
    }
}
static __forceinline void TickMissionLife(const St& cur, double n, uint32_t rq) {
    if (rq) {
        const bool emaki = g_reqEmaki.load();
        const bool inNow = emaki ? (cur.chOk && cur.b2c18 == 1)
                                 : (cur.msOk && ((cur.ms14 & 0xFFFF) == rq || (cur.ms14 != g_msAtReq.load() && cur.ms14 != 0)));
        if (!g_seenIn.load()) {
            if (inNow) {
                g_seenIn.store(true);
                g_exitSince.store(-1.0);
                Log("RematchLog L4: IN MISSION %u (%s) %.1f s after the request t=%.3f", rq, emaki ? "emaki" : "replay", n - g_reqAt.load(), n);
            } else if (n - g_reqAt.load() > (emaki ? 90.0 : 900.0)) {
                Log("RematchLog L4: request %u never seen in mission (timeout) t=%.3f - window closed", rq, n);
                g_reqMission.store(0);
                g_postUntil.store(n + 10.0);
            }
        } else if (!inNow) {
            const double es = g_exitSince.load();
            if (es < 0) g_exitSince.store(n);
            else if (n - es > 5.0) {
                Log("RematchLog L4: EXIT of mission %u (%s) t=%.3f (state left the mission 5 s ago)", rq, emaki ? "emaki" : "replay", n);
                LogState("exit", cur);
                g_reqMission.store(0);
                g_postUntil.store(n + 30.0);
                g_itemWatch.store(n + 60.0);
            }
        } else {
            g_exitSince.store(-1.0);
        }
    }
}
void Tick() {
    const uint32_t tn = g_tickN.fetch_add(1) + 1;
    if (!g_tableDone && tn >= 30 && (tn % 30 == 0) && tn < 20000) DumpTable();
    St cur;
    ReadState(cur);
    const double n = Now();
    // state diff (rate limited to 4 lines/s; the diff is kept until it is printed)
    if (!g_havePrev || (memcmp(&cur, &g_prev, sizeof(St)) != 0 && n - g_lastL4 > 0.25)) {
        LogState(g_havePrev ? "change" : "first", cur);
        g_prev = cur;
        g_havePrev = true;
        g_lastL4 = n;
    }
    // request queue slots
    TickQueueSlots(tn, n);
    g_slotHave = true;
    if (g_pendReq.exchange(false)) LogState("after-EmakiMissionRequest", cur);
    if (g_pendSetup.exchange(false)) LogState("after-MissionSetupEmaki", cur);
    WatchItem();
    // lifecycle of the requested mission
    const uint32_t rq = g_reqMission.load();
    TickMissionLife(cur, n, rq);
    if (g_winOpen.load() && !RmAny()) {
        g_winOpen.store(false);
        Log("RematchLog: window CLOSED t=%.3f", n);
    }
}

void NoteRequest(uint32_t mission, bool emaki, const char* via) {
    uint64_t g = 0, ms = 0;
    uint32_t m14 = 0;
    if (Rd(G_MS, g) && g && Rd(g + 8, ms) && ms) Rd(ms + 0x14, m14);
    g_msAtReq.store(m14);
    g_reqEmaki.store(emaki);
    g_seenIn.store(false);
    g_exitSince.store(-1.0);
    g_reqAt.store(Now());
    g_reqMission.store(mission);
    OpenWin(via);
}

void HkTick(uint64_t, uint64_t, uint64_t, uint64_t, const uint64_t*) { Tick(); }

// L2: EmakiMissionRequest(rcx ref u64, rdx EmakiKey* (12 B), r8d missionId (0 = record+0x0C), r9 StartParams* (0x18 B)). Decompiled layout:
// the slot gets key[7] at +0, 0xCC96 at +4, record byte +0x31 at +8, mission at +0xC, key at +0x20, ref at +0x30, params at +0x40.
void HkEmaki(uint64_t ref, uint64_t key, uint64_t mission, uint64_t params, const uint64_t* sp) {
    char kb[64], pb[112], on[96], cb[120];
    const size_t pSz = QueueParamsSize();
    Hex(kb, sizeof(kb), key, 12);
    Hex(pb, sizeof(pb), params, pSz);
    OnlineStr(on, sizeof(on));
    ChStr(cb, sizeof(cb));
    uint32_t keyId = 0;
    Rd(key, keyId);
    Log("RematchLog L2: EmakiMissionRequest caller=+%llX ref=%016llX key[12]=%s missionArg=%u params[%zu]=%s %s %s t=%.3f", (unsigned long long)CallerRva(sp),
          (unsigned long long)ref, kb, (uint32_t)mission, pSz, pb, on, cb, Now());
    FindScrollItem(keyId);
    NoteRequest(rematch::RematchScrollMission(), true, "EmakiMissionRequest");
    g_pendReq.store(true);
}
// L3: MissionSetupEmaki(rcx charMgr** , rdx list*, r8d mission). Reads before the original runs; the "after" state is logged by the next tick.
void HkSetupEmaki(uint64_t cm, uint64_t list, uint64_t mission, uint64_t, const uint64_t* sp) {
    char cb[120], lb[200];
    ChStr(cb, sizeof(cb));
    Hex(lb, sizeof(lb), list + 0x1C, 0x1C);
    Log("RematchLog L3: MissionSetupEmaki caller=+%llX charMgr**=%p list=%p mission=%u before %s list[+1C..+37]=%s t=%.3f", (unsigned long long)CallerRva(sp),
          (void*)cm, (void*)list, (uint32_t)mission, cb, lb, Now());
    g_exitSince.store(-1.0);
    g_pendSetup.store(true);
}
// L7: MissionRequestById(ecx mission, dl slotByte, r8d sub (0 = default), r9 StartParams*)
void HkById(uint64_t mission, uint64_t slot, uint64_t sub, uint64_t params, const uint64_t* sp) {
    char pb[112], on[96];
    const size_t pSz = QueueParamsSize();
    Hex(pb, sizeof(pb), params, pSz);
    OnlineStr(on, sizeof(on));
    Log("RematchLog L7: MissionRequestById caller=+%llX mission=%u(0x%X) slotByte=%02X sub=%u params[%zu]=%s %s t=%.3f", (unsigned long long)CallerRva(sp),
          (uint32_t)mission, (uint32_t)mission, (uint32_t)(uint8_t)slot, (uint32_t)sub, pSz, pb, on, Now());
    NoteRequest((uint32_t)mission & 0xFFFF, false, "MissionRequestById");
}
// L7: MissionRequestEnqueue(rcx = first 8 StartParams bytes BY VALUE (not a pointer: correction to the design), rdx = 0x58-byte request*)
void HkEnqueue(uint64_t p8, uint64_t req, uint64_t, uint64_t, const uint64_t* sp) {
    const size_t qSz = QueueSlotSize();
    char rb[kMaxQueueSlotSize * 3 + 8];
    Hex(rb, sizeof(rb), req, qSz);
    Log("RematchLog L7: MissionRequestEnqueue caller=+%llX params.lo8=%016llX req[%zX]=%s t=%.3f", (unsigned long long)CallerRva(sp), (unsigned long long)p8, qSz, rb,
          Now());
}
void HkStartSave(uint64_t a, uint64_t b, uint64_t c, uint64_t d, const uint64_t* sp) {
    char on[96], cb[120];
    OnlineStr(on, sizeof(on));
    ChStr(cb, sizeof(cb));
    Log("RematchLog Q9: MissionStartFromSave caller=+%llX rcx=%llX dl=%02X r8b=%02X r9b=%02X %s %s t=%.3f", (unsigned long long)CallerRva(sp),
          (unsigned long long)a, (uint32_t)(uint8_t)b, (uint32_t)(uint8_t)c, (uint32_t)(uint8_t)d, on, cb, Now());
}
// replay menu: Setup(rcx menu, rdx, r8d journey/mission, r9, stack: param5 u32, param6 era byte, param7 byte)
void HkReplaySetup(uint64_t a, uint64_t b, uint64_t c, uint64_t d, const uint64_t* sp) {
    g_menuUntil.store(Now() + 90.0);
    OpenWin("MissionReplayMenu_Setup");
    Log("RematchLog L7: MissionReplayMenu_Setup caller=+%llX menu=%p rdx=%llX r8d=%u r9=%llX p5=%u p6(era)=%u p7=%u t=%.3f", (unsigned long long)CallerRva(sp),
          (void*)a, (unsigned long long)b, (uint32_t)c, (unsigned long long)d, (uint32_t)StackArg(sp, 5), (uint32_t)(uint8_t)StackArg(sp, 6),
          (uint32_t)(uint8_t)StackArg(sp, 7), Now());
}
void HkReplayOpen(uint64_t a, uint64_t b, uint64_t c, uint64_t d, const uint64_t* sp) {
    g_menuUntil.store(Now() + 90.0);
    OpenWin("replay menu open");
    Log("RematchLog L7: replay menu open (1DDA258) caller=+%llX rcx=%llX rdx=%llX r8=%llX r9=%llX t=%.3f", (unsigned long long)CallerRva(sp),
          (unsigned long long)a, (unsigned long long)b, (unsigned long long)c, (unsigned long long)d, Now());
}
void HkReplayNative(uint64_t ctx, uint64_t, uint64_t, uint64_t, const uint64_t* sp) {
    char vb[200];
    const int n = FmtVmArgs(ctx, vb, sizeof(vb));
    g_menuUntil.store(Now() + 90.0);
    OpenWin("UI::OpenMissionReplayMenu");
    Log("RematchLog L7: UI::OpenMissionReplayMenu native caller=+%llX nargs=%d%s t=%.3f", (unsigned long long)CallerRva(sp), n, n > 0 ? vb : "", Now());
}
void HkSelectList(uint64_t a, uint64_t b, uint64_t c, uint64_t d, const uint64_t* sp) {
    g_menuUntil.store(Now() + 90.0);
    OpenWin("MissionSelectListBuild");
    if (g_listN.fetch_add(1) < 12)
        Log("RematchLog L7: MissionSelectListBuild caller=+%llX rcx=%llX rdx=%llX r8=%llX r9=%llX t=%.3f", (unsigned long long)CallerRva(sp),
              (unsigned long long)a, (unsigned long long)b, (unsigned long long)c, (unsigned long long)d, Now());
}
void HkScrollTop(uint64_t a, uint64_t b, uint64_t c, uint64_t d, const uint64_t* sp) {
    g_menuUntil.store(Now() + 90.0);
    OpenWin("BattleScrollTop_Select");
    Log("RematchLog L7: BattleScrollTop_Select caller=+%llX rcx=%llX rdx=%llX r8=%llX r9=%llX t=%.3f", (unsigned long long)CallerRva(sp), (unsigned long long)a,
          (unsigned long long)b, (unsigned long long)c, (unsigned long long)d, Now());
}
void LogItemUse(const char* nm, uint64_t a, uint64_t b, uint64_t c, uint64_t d, const uint64_t* sp) {
    char on[96], hb[0x40 * 3 + 4] = "-", hc[0x40 * 3 + 4] = "-";
    OnlineStr(on, sizeof(on));
    if (Plaus(b)) Hex(hb, sizeof(hb), b, 0x40);
    if (Plaus(c)) Hex(hc, sizeof(hc), c, 0x40);
    Log("RematchLog Q7: %s caller=+%llX rcx=%llX rdx=%llX r8=%llX r9=%llX [rdx..+40]=%s [r8..+40]=%s %s t=%.3f", nm, (unsigned long long)CallerRva(sp),
          (unsigned long long)a, (unsigned long long)b, (unsigned long long)c, (unsigned long long)d, hb, hc, on, Now());
}
void HkItemUse(uint64_t a, uint64_t b, uint64_t c, uint64_t d, const uint64_t* sp) { LogItemUse("EmakiItemUse_MenuHandler", a, b, c, d, sp); }
// F1FD80 is MissionReplayMenu_Decide (the replay confirm callback; rcx = closure {menu*, bool}, edx = choice), not an item use. Choice 0
// writes the start request straight into the queue (no MissionRequestById / Enqueue call, so nothing opened the replay window in the
// 2026-10-08 session and flags / rewards outside the fight window were not logged): open the window here with menu+0x24F4 (mission id).
void HkItemUse2(uint64_t a, uint64_t b, uint64_t c, uint64_t d, const uint64_t* sp) {
    LogItemUse("MissionReplayMenu_Decide(F1FD80)", a, b, c, d, sp);
    uint64_t menu = 0;
    uint32_t mission = 0;
    if ((uint32_t)b == 0 && Rd(a, menu) && Plaus(menu) && Rd(menu + 0x24F4, mission) && mission && mission < 0x10000)
        NoteRequest(mission, false, "MissionReplayMenu_Decide choice 0 (inline queue write)");
}

// MissionRecordGet(rcx db, edx id): first occurrence of each id per window, with the caller
void HkRecordGet(uint64_t, uint64_t id, uint64_t, uint64_t, const uint64_t* sp) {
    if (!RmAny()) return;
    if (!FirstTime(g_recSeen, g_recSeenN, (uint32_t)id & 0xFFFF, 512)) return;
    Log("RematchLog L7: MissionRecordGet id=%u(0x%X) first in window, caller=+%llX t=%.3f", (uint32_t)id & 0xFFFF, (uint32_t)id & 0xFFFF,
          (unsigned long long)CallerRva(sp), Now());
}
// the three clear / unlock getters, compared on the same (db, id) while the replay menu or a mission window is open
void GetterCmp(int which, uint64_t db, uint64_t id, const uint64_t* sp) {
    if (!RmAny() || g_inGet.exchange(true)) return;
    if (FirstTime(g_getSeen, g_getSeenN, ((uint32_t)which << 16) | ((uint32_t)id & 0xFFFF), 512) && g_getSeenN.load() < 400) {
        const uintptr_t rv[3] = {F_CLR0, F_CLR1, F_UNL};
        uint64_t r[3];
        for (int i = 0; i < 3; ++i) {
            r[i] = ~0ull;
            if (!rv[i]) continue;
            __try {
                r[i] = ((uint64_t(*)(uint64_t, uint64_t))(rv[i]))(db, id & 0xFFFF);
            } __except (EXCEPTION_EXECUTE_HANDLER) {
            }
        }
        Log("RematchLog L7: getters id=%u(0x%X) via=%d caller=+%llX ClearedGetSlot(702B64)=%02X/%08X ClearedGet(37AFC0)=%02X/%08X UnlockedGet(909218)=%02X/%08X t=%.3f",
              (uint32_t)id & 0xFFFF, (uint32_t)id & 0xFFFF, which, (unsigned long long)CallerRva(sp), (uint32_t)(r[0] & 0xFF), (uint32_t)r[0],
              (uint32_t)(r[1] & 0xFF), (uint32_t)r[1], (uint32_t)(r[2] & 0xFF), (uint32_t)r[2], Now());
    }
    g_inGet.store(false);
}
void HkCleared0(uint64_t db, uint64_t id, uint64_t, uint64_t, const uint64_t* sp) { GetterCmp(0, db, id, sp); }
void HkCleared1(uint64_t db, uint64_t id, uint64_t, uint64_t, const uint64_t* sp) { GetterCmp(1, db, id, sp); }
void HkUnlocked(uint64_t db, uint64_t id, uint64_t, uint64_t, const uint64_t* sp) { GetterCmp(2, db, id, sp); }

// L5
void HkUniqueFlag(uint64_t obj, uint64_t ser, uint64_t, uint64_t, const uint64_t* sp) {
    if (g_capSer.fetch_add(1) >= 60) return;
    char hb[40];
    Hex(hb, sizeof(hb), obj + 0x50, 8);
    Log("RematchLog L5: emaki_unique_enemy_defeat_flag_ serializer caller=+%llX obj=%p ser=%p obj[+50..]=%s t=%.3f", (unsigned long long)CallerRva(sp), (void*)obj,
          (void*)ser, hb, Now());
}
void HkClearMap(uint64_t, uint64_t id, uint64_t p3, uint64_t p4, const uint64_t* sp) {
    if (g_capCms.fetch_add(1) >= 300) return;
    Log("RematchLog L5: ClearMapSetEntry id=%u(0x%X) p3=%u p4=%u caller=+%llX (%s) t=%.3f", (uint32_t)(uint16_t)id, (uint32_t)(uint16_t)id,
          (uint32_t)(uint8_t)p3, (uint32_t)(uint8_t)p4, (unsigned long long)CallerRva(sp), RmBoss() ? "scroll/replay mission" : "other", Now());
}
void HkTrophy(uint64_t id, uint64_t flag, uint64_t, uint64_t, const uint64_t* sp) {
    Log("RematchLog L5: TrophyUnlock id=%u flag=%u caller=+%llX (%s) t=%.3f", (uint32_t)id, (uint32_t)(uint8_t)flag, (unsigned long long)CallerRva(sp),
          RmBoss() ? "scroll/replay mission" : "other", Now());
}
// mission end / retry / game over
void HkResult(uint64_t a, uint64_t, uint64_t, uint64_t, const uint64_t* sp) {
    if (!RateOk(0, 1.0)) return;
    Log("RematchLog END: MissionResultUpdate (rate 1/s) rcx=%llX caller=+%llX t=%.3f", (unsigned long long)a, (unsigned long long)CallerRva(sp), Now());
}
void HkResurrect(uint64_t a, uint64_t b, uint64_t c, uint64_t d, const uint64_t* sp) {
    Log("RematchLog END: RetryGadget_ResurrectPlayers ecx=%u edx=%u r8b=%u r9b=%u caller=+%llX t=%.3f", (uint32_t)a, (uint32_t)b, (uint32_t)(uint8_t)c,
          (uint32_t)(uint8_t)d, (unsigned long long)CallerRva(sp), Now());
}
void HkDecideRetry(uint64_t a, uint64_t, uint64_t, uint64_t, const uint64_t* sp) {
    Log("RematchLog END: SetDecideRetry impl cl=%u caller=+%llX t=%.3f", (uint32_t)(uint8_t)a, (unsigned long long)CallerRva(sp), Now());
}
const char* const kEndNames[] = {"Mission::SetMissionResultClearType", "UI::SetGameOverUIDeadType", "UI::SetGameOverUIFailType",
                                 "Player::SetRetryPointIDAndSave", "Player::NoGameOver"};
template <int I>
void HkEnd2(uint64_t ctx, uint64_t, uint64_t, uint64_t, const uint64_t* sp) {
    char vb[200];
    const int n = FmtVmArgs(ctx, vb, sizeof(vb));
    Log("RematchLog END: %s nargs=%d%s caller=+%llX t=%.3f", kEndNames[I], n, n > 0 ? vb : "", (unsigned long long)CallerRva(sp), Now());
}
void HkSavePath(uint64_t, uint64_t, uint64_t, uint64_t, const uint64_t* sp) {
    if (g_capSave.fetch_add(1) >= 200) return;
    Log("RematchLog Q9: BuildSaveFilePath caller=+%llX %s t=%.3f", (unsigned long long)CallerRva(sp), RmAny() ? "(scroll/replay window)" : "", Now());
}

// =====================================================================================================================
// InvLog ([Debug] InvLog = 1): every inventory add, session-wide (no fight window). Why: the 2026-10-08 session (chests, enemy and
// boss drops, pickups) logged ZERO BossLog REWARD lines - the reward hooks are script natives (Item::AddItem ..., only mission
// scripts call them) and they only log inside the fight window. All of those natives, and 80+ engine callers, funnel into
// InventoryAddItem 54D324(rcx save [4751530], rdx out, r8 ItemDesc* (0xE8 B = the inventory record: +0 u16 id, +2 u16 base id,
// +0xF u8, +0x18 flags, +0x28 serial, +0x30 u8 from item record +0x184), r9, [rsp+28h] u8 notify), notes\session-2026-10-08-gamedata.md
// s.3. Logs id, the first 0x48 desc bytes, r9, notify, the caller + its function start (pdata) and up to 3 earlier return addresses
// found on the stack (source classification offline). Rate limit 30 lines/s; suppressed calls are counted on the next line.
// Per-second line cap of a log hook: Over(second, cap) is true once `cap` calls came in the same whole second (a new second resets).
struct PerSecCap {
    std::atomic<int64_t> sec{-1};
    std::atomic<int> in{0};
    bool Over(int64_t s, int cap) {
        if (sec.exchange(s) != s) in.store(0);
        return in.fetch_add(1) >= cap;
    }
};
std::atomic<uint32_t> g_invN{0}, g_invSup{0};
PerSecCap g_invCap;
uint32_t FnStart(uint64_t addr) {  // primary function start RVA of a code address (follows chained unwind info), 0 = none
    __try {
        DWORD64 ib = 0;
        PRUNTIME_FUNCTION rf = RtlLookupFunctionEntry(addr, &ib, nullptr);
        for (int k = 0; rf && k < 8; ++k) {
            const uint8_t* ui = (const uint8_t*)(ib + rf->UnwindData);
            if (!((ui[0] >> 3) & 4)) return ib == g_base ? rf->BeginAddress : 0;  // UNW_FLAG_CHAININFO
            rf = (PRUNTIME_FUNCTION)(ui + 4 + ((ui[2] + 1) & ~1) * 2);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return 0;
}
bool LooksLikeRet(uint64_t v) {  // v is in the image and the bytes before it are a call
    if (v < g_base + 0x1000 || v >= g_imgEnd) return false;
    uint8_t b[7] = {};
    if (!Copy(b, v - 7, 7)) return false;
    return b[2] == 0xE8                                       // call rel32
           || (b[5] == 0xFF && (b[6] & 0xF8) == 0xD0)         // call reg
           || (b[4] == 0xFF && (b[5] & 0xF8) == 0x50)         // call [reg+d8]
           || (b[1] == 0xFF && (b[2] == 0x15 || (b[2] & 0xF8) == 0x90));  // call [rip+d32] / [reg+d32]
}
const char* InvSource(uint32_t fn) {
    switch (fn) {
        case 0x23A0A98: return "script Item::AddItem";
        case 0x23A0C64: return "script Item::AddItemNoNotice";
        case 0x23A07D4: return "script Item::AddFixItem";
        case 0x23A0414: return "script Item::AddEquipmentBySlot";
        case 0x23A0208: return "script Item::AddEquipment";
        case 0x2280C84: return "game-clear reward (RewardNoticeShowById)";
        case 0x54CD9C: case 0x54EFA0: case 0x54E574: return "inventory internal (see via)";
        default: return "?";
    }
}
void HkInvAdd(uint64_t save, uint64_t out, uint64_t desc, uint64_t r9, const uint64_t* sp) {
    const uint32_t n = g_invN.fetch_add(1) + 1;
    const double t = Now();
    if (g_invCap.Over((int64_t)t, 30)) {
        g_invSup.fetch_add(1);
        return;
    }
    uint16_t id = 0, base = 0;
    uint8_t rar = 0;
    Rd(desc, id);
    Rd(desc + 2, base);
    Rd(desc + 0x30, rar);
    const uint64_t ret = StackArg(sp, 0);
    const uint8_t notify = (uint8_t)StackArg(sp, 5);
    const uint32_t fn = FnStart(ret);
    char via[160] = "";
    size_t vl = 0;
    int found = 0;
    for (int k = 6; k < 72 && found < 3; ++k) {  // above our 4 shadow slots + the 5th arg
        const uint64_t v = StackArg(sp, k);
        if (!LooksLikeRet(v)) continue;
        vl += (size_t)snprintf(via + vl, sizeof(via) - vl, " +%llX(fn %X)", (unsigned long long)(v - g_base), FnStart(v));
        ++found;
    }
    char hb[0x48 * 3 + 4];
    Hex(hb, sizeof(hb), desc, 0x48);
    const uint32_t sup = g_invSup.exchange(0);
    Log("InvLog #%u: add item id=%u(0x%X) base=%u b30=%u notify=%u r9=%llX caller=+%llX fn=%X src=%s via%s desc[48]=%s t=%.3f", n, id, id,
          base, rar, notify, (unsigned long long)r9, (unsigned long long)(ret - g_base), fn, InvSource(fn), vl ? via : " -", hb, t);
    if (sup) Log("InvLog: %u calls suppressed by the 30/s limit before #%u", sup, n);
    (void)save;
    (void)out;
}

#if BR_SOULCORE
// SC probe (same [Debug] InvLog switch): who runs while a soul core / item is used. Logs the first 4 args and up to 4 return addresses
// above the hook (a call chain; function starts via pdata) for EffectCreate (r8 = effect id), 1320F2C and 23CBF9C. 60 lines/s.
// Declared here so the log gate below can see them (the rest of the SealIdle state stays with SealIdleEnd).
std::atomic<int> g_scProbes{0};  // pc #56435 [Spirit] Probes: 0 = CoreProbe/SealProbe/TenshinInput/TenshinForm/ChrCreated not installed
std::atomic<int> g_sieLog{1};    // [Spirit] SealIdleLog (default 1). Shipped ini sets 0. ScLog + FH4perf log only when this or Probes is on.
PerSecCap g_scCap;  // shared by every HkSc<N>
template <int N>
void HkSc(uint64_t a, uint64_t b, uint64_t c, uint64_t d, const uint64_t* sp) {
    if (N == 4) {  // GSpiritWork 2916C5C: rcx = the spirit manager; keep it for `rm spirit status|spawn|pin`
        char np[64], rp[32];
        snprintf(np, sizeof(np), "spirit note %llX", (unsigned long long)a);
        addon::rematch::Command(np, rp, sizeof(rp));
    }
    if (N == 6 && CallerRva(sp) == 0x65ADA6) addon::rematch::SpiritSpawnNote(a, (uint32_t)b);  // #54000: first motion of a 65A8A8 chr spawn
    // EffectCreate (and the other ScLog names) fire about every frame once FormKey installs these hooks.
    // Shipped ini has Probes=0 and SealIdleLog=0, so the log stays off. The notes above still run.
    if (!g_scProbes.load() && !g_sieLog.load()) return;
    static const char* const kName[] = {"EffectCreate", "fn1320F2C", "fn23CBF9C", "GSpiritReq", "GSpiritWork", "AsyncLoad", "MotionReq"};
    const double t = Now();
    if (g_scCap.Over((int64_t)t, 60)) return;
    char via[200] = "";
    size_t vl = 0;
    int found = 0;
    for (int k = 0; k < 72 && found < 4; ++k) {
        const uint64_t v = StackArg(sp, k);
        if (!LooksLikeRet(v)) continue;
        vl += (size_t)snprintf(via + vl, sizeof(via) - vl, " +%llX(fn %X)", (unsigned long long)(v - g_base), FnStart(v));
        ++found;
    }
    Log("ScLog %s a=%llX b=%llX c=%llX(%u) d=%llX via%s t=%.3f", kName[N], (unsigned long long)a, (unsigned long long)b,
          (unsigned long long)c, (unsigned)c, (unsigned long long)d, vl ? via : " -", t);
}

// Core-form probe (pc #46959): B611BC / 29EF38 args + 0x40 bytes behind rcx/rdx/r8, so core 0xF vs 0x111 can be diffed in the log.
template <int N>
void HkCoreProbe(uint64_t a, uint64_t b, uint64_t c, uint64_t d, const uint64_t* sp) {
    static PerSecCap cap;
    if (cap.Over((int64_t)Now(), 20)) return;
    char via[200] = "";
    size_t vl = 0;
    int found = 0;
    for (int k = 0; k < 72 && found < 4; ++k) {
        const uint64_t v = StackArg(sp, k);
        if (!LooksLikeRet(v)) continue;
        vl += (size_t)snprintf(via + vl, sizeof(via) - vl, " +%llX(fn %X)", (unsigned long long)(v - g_base), FnStart(v));
        ++found;
    }
    char ha[0x40 * 3 + 4], hb[0x40 * 3 + 4], hc[0x40 * 3 + 4];
    Hex(ha, sizeof(ha), a, 0x40);
    Hex(hb, sizeof(hb), b, 0x40);
    Hex(hc, sizeof(hc), c, 0x40);
    const char* nm = N == 0 ? "B611BC" : "29EF38";
    Log("CoreProbe %s a=%llX b=%llX c=%llX d=%llX via%s t=%.3f", nm, (unsigned long long)a, (unsigned long long)b, (unsigned long long)c,
          (unsigned long long)d, vl ? via : " -", Now());
    Log("CoreProbe %s [a]=%s", nm, ha);
    Log("CoreProbe %s [b]=%s", nm, hb);
    Log("CoreProbe %s [c]=%s", nm, hc);
}

// Seal-path probe (pc #53994): who queues the two chrs the Summoning Seal spawns (MotionReq C52/4E5C come from the queue flush
// 5BCBAC -> 65A8A8, so the requester is not on that stack). Deep chain (12 return addrs over 400 slots) + desc dump at: 65A8A8 chr spawn
// (rdx = desc: [0] id, [4] resolved id, +6C/+70 first motion), 68157C / 5BA648 queue insert (rcx / rdx = desc), 322468 / 3203EC item-use
// path that fires the gold-burst effect. 20 lines/s and 300 lines total per hook.
template <int N>
void HkSeal(uint64_t a, uint64_t b, uint64_t c, uint64_t d, const uint64_t* sp) {
    if (N == 0 && b > 0x10000) {  // #54190: desc[0] = chr id of this spawn, for [Spirit] FormKey
        uint32_t d0 = 0;
        if (Rd(b, d0)) FormKeySealDesc(d0);
    }
    if (!g_scProbes.load()) return;
    static const char* const kNm[] = {"ChrSpawn65A8A8", "SpawnReq68157C", "ListIns5BA648", "Item322468", "Item3203EC"};
    static PerSecCap cap;
    static std::atomic<int> total{0};
    if (cap.Over((int64_t)Now(), 20) || total.fetch_add(1) >= 300) return;
    char via[600] = "";
    size_t vl = 0;
    int found = 0;
    for (int k = 0; k < 400 && found < 12 && vl + 40 < sizeof(via); ++k) {
        const uint64_t v = StackArg(sp, k);
        if (!LooksLikeRet(v)) continue;
        vl += (size_t)snprintf(via + vl, sizeof(via) - vl, " +%llX(fn %X)", (unsigned long long)(v - g_base), FnStart(v));
        ++found;
    }
    Log("SealProbe %s a=%llX b=%llX c=%llX d=%llX via%s t=%.3f", kNm[N], (unsigned long long)a, (unsigned long long)b, (unsigned long long)c,
          (unsigned long long)d, vl ? via : " -", Now());
    const uint64_t desc = N == 0 || N == 2 ? b : N == 1 ? a : 0;
    char h[0x40 * 3 + 4];
    if (desc) {
        for (uint64_t off = 0; off < 0x120; off += 0x40) {
            Hex(h, sizeof(h), desc + off, 0x40);
            Log("SealProbe %s desc+%03llX=%s", kNm[N], (unsigned long long)off, h);
        }
    } else {
        Hex(h, sizeof(h), a, 0x40);
        Log("SealProbe %s [a]=%s", kNm[N], h);
        Hex(h, sizeof(h), b, 0x40);
        Log("SealProbe %s [b]=%s", kNm[N], h);
    }
}

// ally #54196: log only. 65A8A8 calls 2BFA04 (new chr, rbx) and then 3578E0(chr, desc+0x10) at 65A992, so 3578E0 entered from 65A997 is the
// first point after the chr exists. 65B2C0(desc[0]) is not a model lookup: it hands out a free chr handle id in 0x1388..0x2326 (unique key id<<4
// in mgr+B98), kept in 65A8A8's local [rsp+0x64] (= entry sp+8+0x64 here). Logs desc[0], that id, the chr's model slot [chr+0x50]+8+idx*8
// (idx [M+0xA0]) and the player's, so pc can see whether the new chr already shares the player's model at creation.
uint32_t FkPlayerSlot0Off();
void HkChrCreated(uint64_t a, uint64_t b, uint64_t, uint64_t, const uint64_t* sp) {
    if (StackArg(sp, 0) - g_base != 0x65A997) return;
    static std::atomic<int> n{0};
    if (n.fetch_add(1) >= 60) return;
    const uint64_t desc = b - 0x10, frame = (uint64_t)sp + 8;
    uint32_t id0 = 0, id4 = 0, hid = 0, m6c = 0;
    Rd(desc, id0); Rd(desc + 4, id4); Rd(frame + 0x64, hid); Rd(desc + 0x6C, m6c);
    auto slot = [](uint64_t chr, uint64_t& M, uint32_t& idx, uint64_t& m0, uint64_t& m1, uint64_t& act) {
        M = 0; idx = 0; m0 = m1 = act = 0;
        if (!chr || !Rd(chr + 0x50, M) || !M) return;
        Rd(M + 0xA0, idx); Rd(M + 8, m0); Rd(M + 0x10, m1);
        if (idx <= 7) Rd(M + 8 + (uint64_t)idx * 8, act);
    };
    uint64_t cM, c0, c1, ca, pM, p0, p1, pa;
    uint32_t ci, pi;
    slot(a, cM, ci, c0, c1, ca);
    uint64_t pt = 0, pch = 0;  // PlayerCharacterGet(0) = [[g:PlayerTab] + slot0Off]
    if (const uint64_t g = (uint64_t)Site("g:PlayerTab")) { if (Rd(g, pt) && pt) Rd(pt + FkPlayerSlot0Off(), pch); }
    slot(pch, pM, pi, p0, p1, pa);
    Log("ChrCreated 65A8A8 desc[0]=%X desc[4]=%X id65B2C0=%X motion=%X chr=%llX M=%llX idx=%u slot=%llX m0=%llX m1=%llX | player chr=%llX M=%llX idx=%u "
        "slot=%llX m0=%llX m1=%llX same=%d t=%.3f",
        id0, id4, hid, m6c, (unsigned long long)a, (unsigned long long)cM, ci, (unsigned long long)ca, (unsigned long long)c0, (unsigned long long)c1,
        (unsigned long long)pch, (unsigned long long)pM, pi, (unsigned long long)pa, (unsigned long long)p0, (unsigned long long)p1, ca && ca == pa, Now());
}

// Tenshin input: the game's local input path 2E6C34 (state = rcx; input-command word [state+0x1068], bit 0xE = NIOH_TENSHIN). TenshinGo() arms a
// one-shot: the next call gets the bit OR-ed in before the original runs, so the game's own path starts the form (Begin + activation motion).
std::atomic<int> g_tenGo{0};
std::atomic<uint32_t> g_tenForm{0};  // `rm tenshin form <hex>`: written to [state+0xA68] right before bit 0xE is OR'd (0 = leave)
std::atomic<uint32_t> g_tenSetForm{0};  // `rm tenshin setform <hex>`: game SetForm 0x74C2FC(state,id)+0x74C128(state,id) before bit 0xE (ally #47284)
std::atomic<uint64_t> g_tenState{0};
std::atomic<uint32_t> g_tenMove{0};  // `rm tenshin move <hex>`: game 0x66C4A8(state, id, 0, 0.0f) once on the next input state (soulcore-A experiment 2)
// 842FAC body (after its zero check): rcx = player data, edx = spirit id, r8b = active flag. The Tenshin Begin path passes the EQUIPPED id here.
void HkSpiritActive(uint64_t a, uint64_t b, uint64_t c, uint64_t, const uint64_t* sp) {
    Log("SpiritActive: pd=%llX id=%u(0x%X) flag=%u caller=+%llX t=%.3f", (unsigned long long)a, (unsigned)(uint32_t)b, (unsigned)(uint32_t)b,
          (unsigned)(c & 0xFF), (unsigned long long)(StackArg(sp, 0) - g_base), Now());
}
// Tenshin request (ally #47009): bit 0xE of [state+0x1068] = request id 0x4E in the bitset at state+0x1060, set by fc1a20(bits, id, 1) only inside
// 0x786C84 (at 0x786DA9) when the gauge/stock gates pass. The hook logs the caller + args + pad so the real binding shows up in the log.
std::atomic<int> g_tenReq{0};
WORD PadButtons(BYTE* lt, BYTE* rt) {
    using XGet = DWORD(WINAPI*)(DWORD, void*);
    static XGet xget = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        static const wchar_t* const kXi[] = {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll"};
        for (const wchar_t* dll : kXi)
            if (HMODULE m = GetModuleHandleW(dll)) { if (ControllerFeaturesOn()) xget = (XGet)GetProcAddress(m, "XInputGetState"); if (xget) break; }
    }
    if (lt) *lt = 0;
    if (rt) *rt = 0;
    if (!xget) return 0;
    struct { DWORD pkt; WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; } st = {};
    for (DWORD u = 0; u < 4; ++u)
        if (xget(u, &st) == 0) {
            if (lt) *lt = st.lt;
            if (rt) *rt = st.rt;
            return st.buttons;
        }
    return 0;
}
int TenshinReqCall(uint64_t bits) {
    const uint64_t fn = GameAt(Grva(0xFC1A20));
    if (!fn) { PSkip_Off("BossRematch", "Tenshin request call FC1A20 (game address not found)", nullptr); return 1; }  // #anybuild
    __try {
        ((void (*)(uint64_t, uint64_t, uint8_t))fn)(bits, 0x4E, 1);
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 1;
    }
}
std::atomic<uint32_t> g_fh4HideOff{0xB440}, g_fh4BlendOff{0xB444};
std::atomic<int> g_tenBody{0};  // `rm tenshin body <1|2|3>`: after go, log B440/[[st+50]+A0]/[[st+50]+10]; 2 also zeroes B440, 3 also sets slot A0=1 (ally #52022)
int g_tenBodyTick = 0;
int g_tenSfRet = 0;  // al returned by the last TenshinSetFormCall
int TenshinSetFormCall(uint64_t st, uint32_t id, int which) {
    const uint64_t fn = which ? GameAt(Grva(0x74C128)) : GameAt(Grva(kSetFormFn));
    if (!fn) { PSkip_Off("BossRematch", "Tenshin SetForm call (game address not found)", nullptr); return 1; }  // #anybuild
    __try {
        g_tenSfRet = ((uint8_t(*)(uint64_t, uint32_t))fn)(st, id);
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 1;
    }
}
int TenshinMoveCall(uint64_t st, uint32_t id) {
    const uintptr_t fn = GFn(Grva(0x66C4A8), "Tenshin move call 66C4A8 (game address not found)");
    if (!fn) return 1;
    __try {
        ((void (*)(uint64_t, uint32_t, uint32_t, float))fn)(st, id, 0, 0.0f);
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 1;
    }
}
void* (*g_itemDefOrig)(void*, uint64_t) = nullptr;
// call site 0x74C27F in RefreshForm 0x74C1DC: itemdef lookup for the equipped core; form id = [def+0x58] (ally #47284, pc2 #47448)
void* HkItemDefForm(void* tbl, uint64_t id) {
    void* r = g_itemDefOrig(tbl, id);
    uint32_t f = 0xFFFFFFFF;
    __try { if (r) f = *(uint32_t*)((uint8_t*)r + 0x58); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (const uint32_t fm = g_tenForm.load()) {  // 74C1DC runs inside 2E6C34 AFTER our A68 write and overwrites it from [def+0x58]: force the def's form id instead
        __try { if (r && f != fm) { DWORD op = 0; VirtualProtect((uint8_t*)r + 0x58, 4, PAGE_READWRITE, &op); *(uint32_t*)((uint8_t*)r + 0x58) = fm; VirtualProtect((uint8_t*)r + 0x58, 4, op, &op); Log("TenshinForm: itemdef %p form %X -> %X (forced)", r, f, fm); f = fm; } } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }
    Log("TenshinForm: RefreshForm itemid=%u (0x%X) itemdef=%p form[+58]=0x%X", (unsigned)(id & 0xFFFF), (unsigned)(id & 0xFFFF), r, f);
    return r;
}
void HkTenshinReq(uint64_t a, uint64_t b, uint64_t c, uint64_t, const uint64_t* sp) {
    static PerSecCap cap;
    if (cap.Over((int64_t)Now(), 30)) return;
    BYTE lt = 0, rt = 0;
    const WORD bt = PadButtons(&lt, &rt);
    Log("TenReq 786C84: ctrl=%llX edx=%u(0x%X) r8=%llX ra=+%llX(fn %X) pad=%04X lt=%u rt=%u t=%.3f", (unsigned long long)a, (unsigned)(uint32_t)b,
          (unsigned)(uint32_t)b, (unsigned long long)c, (unsigned long long)(StackArg(sp, 0) - g_base), FnStart(StackArg(sp, 0)), bt, lt, rt, Now());
}
// real-button trigger: hold L3 + R3 (both stick clicks), rising edge -> fill the gauge and arm the input bit
void TenPadTriggerTick() {
    using XGet = DWORD(WINAPI*)(DWORD, void*);
    static XGet xget = nullptr;
    static bool tried = false;
    static bool wasDown = false;
    if (!tried) {
        tried = true;
        static const wchar_t* const kXi[] = {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll"};
        for (const wchar_t* dll : kXi) {
            if (HMODULE m = GetModuleHandleW(dll)) { if (ControllerFeaturesOn()) xget = (XGet)GetProcAddress(m, "XInputGetState"); if (xget) break; }
        }
    }
    if (xget) {
        struct { DWORD pkt; WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; } st = {};
        bool down = false;
        for (DWORD u = 0; u < 4 && !down; ++u)
            if (xget(u, &st) == 0) down = (st.buttons & 0x0040) && (st.buttons & 0x0080);
        if (down && !wasDown) {
            char rp[128];
            addon::rematch::Command("tenshin fill", rp, sizeof(rp));
            g_tenGo.store(24);
            Log("TenshinInput: L3+R3 pressed -> fill %s + go", rp);
        }
        wasDown = down;
    }
}
// find the real binding: log the pad whenever bit 0xE of the input word turns on without us arming it; Y+B (rising edge) / `rm tenshin req` requests 0x4E
void TenBindTick(uint64_t a) {
    static bool wasSet = false, wasYB = false;
    uint32_t w0 = 0;
    const bool ours = g_tenGo.load() > 0;
    if (Rd(a + 0x1068, w0)) {
        const bool set = (w0 & 0x4000) != 0;
        if (set && !wasSet && !ours) {
            BYTE lt = 0, rt = 0;
            const WORD bt = PadButtons(&lt, &rt);
            Log("TenshinInput: NATURAL bit 0xE state=%llX word=%08X pad=%04X lt=%u rt=%u", (unsigned long long)a, w0, bt, lt, rt);
        }
        wasSet = set;
    }
    const WORD bt2 = PadButtons(nullptr, nullptr);
    const bool yb = (bt2 & 0x8000) && (bt2 & 0x2000);
    if (yb && !wasYB) { g_tenReq.store(1); Log("TenshinInput: Y+B pressed -> request 0x4E"); }
    wasYB = yb;
    if (g_tenReq.exchange(0)) {
        char rp[128];
        addon::rematch::Command("tenshin fill", rp, sizeof(rp));
        const int rc = TenshinReqCall(a + 0x1060);
        uint32_t w1 = 0;
        Rd(a + 0x1068, w1);
        Log("TenshinInput: fc1a20(state+0x1060,0x4E,1) rc=%d word %08X->%08X fill=%s", rc, w0, w1, rp);
    }
}
// spirit pin: keep the spawned guardian-spirit chr on the player (no-op unless `rm spirit pin`)
void TenSpiritPinTick() {
    static int n = 0;
    if ((++n & 3) == 0) {
        char rp[200];
        addon::rematch::Command("spirit tick", rp, sizeof(rp));
    }
}
void TenBodyTick(uint64_t a) {
    if (const int bm = g_tenBody.load()) {
        if (g_tenBodyTick++ < 240) {
            uint8_t b = 0xFF, a0 = 0xFF;
            uint64_t p50 = 0, q10 = 0;
            const uint32_t ho = g_fh4HideOff.load();
            Rd(a + ho, b);
            Rd(a + 0x50, p50);
            if (p50) { Rd(p50 + 0x10, q10); Rd(p50 + 0xA0, a0); }
            if (bm >= 2 && b) { uint8_t z = 0; WrBytes(a + ho, &z, 1); }
            if (bm >= 3 && p50 && a0 != 1) { uint8_t one = 1; WrBytes(p50 + 0xA0, &one, 1); }
            if ((g_tenBodyTick % 6) == 1) Log("TenshinBody[%d] t=%d B440=%u slotA0=%u [[st+50]+10]=%llX", bm, g_tenBodyTick, (unsigned)b, (unsigned)a0, (unsigned long long)q10);
        }
    }
}
void TenMoveTick(uint64_t a) {
    if (const uint32_t mv = g_tenMove.exchange(0)) {
        uint8_t b0 = 0xFF, b1 = 0xFF;
        uint64_t p50 = 0, q10 = 0;
        const uint32_t ho = g_fh4HideOff.load();
        Rd(a + ho, b0);
        Rd(a + 0x50, p50);
        if (p50) Rd(p50 + 0x10, q10);
        const int rc = TenshinMoveCall(a, mv);
        Rd(a + ho, b1);
        uint64_t q10b = 0;
        if (p50) Rd(p50 + 0x10, q10b);
        Log("TenshinMove: 66C4A8(state=%llX, %X) rc=%d state+B440 %u->%u [[state+50]+10] %llX->%llX", (unsigned long long)a, mv, rc, (unsigned)b0, (unsigned)b1,
            (unsigned long long)q10, (unsigned long long)q10b);
    }
}
void TenGoTick(uint64_t a) {
    if (g_tenGo.load() > 0 && g_tenGo.fetch_sub(1) > 0) {
        uint32_t w = 0;
        if (Rd(a + 0x1068, w)) {
            uint32_t a68 = 0;
            Rd(a + 0xA68, a68);
            const uint32_t fm = g_tenForm.load();
            if (fm) WrU32(a + 0xA68, fm);
            const uint32_t sf = g_tenSetForm.load();
            if (sf) {
                uint64_t t1d8a = 0, t1d8b = 0;
                Rd(a + 0x1D8, t1d8a);
                WrU32(a + 0xA68, 0);  // 74C608 returns early (al=0, no pack install) when the new id == [state+A68] (opus RE, pc #47700)
                const int r1 = TenshinSetFormCall(a, sf, 0);
                const int ret1 = g_tenSfRet & 0xFF;
                const int r2 = TenshinSetFormCall(a, sf, 1);
                uint32_t a68b = 0;
                Rd(a + 0xA68, a68b);
                Rd(a + 0x1D8, t1d8b);
                Log("TenshinInput: SetForm(%X) 74C2FC fault=%d ret=%d 74C128 fault=%d A68 %X -> %X state+1D8 %llX -> %llX", sf, r1, ret1, r2, a68, a68b, (unsigned long long)t1d8a,
                    (unsigned long long)t1d8b);
            }
            Log("TenshinInput: A68 state=%llX %X -> %X", (unsigned long long)a, a68, fm ? fm : a68);
            WrU32(a + 0x1068, w | 0x4000);
            Log("TenshinInput: bit 0xE set state=%llX word %08X->%08X", (unsigned long long)a, w, w | 0x4000);
        }
    }
}
void HkTenshinInput(uint64_t a, uint64_t, uint64_t, uint64_t, const uint64_t*) {
    if (g_tenState.exchange(a) != a) Log("TenshinInput: state=%llX", (unsigned long long)a);
    TenPadTriggerTick();
    TenBindTick(a);
    TenSpiritPinTick();
    TenBodyTick(a);
    TenMoveTick(a);
    TenGoTick(a);
}

// ---- [Spirit] FormKey (notes/soulcore-transform-model.md, branch pc/soulcore-formkey) ----
// 1) log: when the soul-core summon chr is loaded, its body key 0x300000000+([chr]>>4), 1175400(key,3), [[chr+50]+8/+10], same for the player.
// 2) swap (once per arm): wait until the key's pack is loaded (133440 +2C8, 5 s), arm the 0x11793D0 call-site override (74C698 / 74C438)
//    to return that key once, then call the game's SetForm 74C2FC(state, X) with X != [state+A68]. All game calls are SEH-guarded.
std::atomic<int> g_fkOn{0};            // ini [Spirit] FormKey=1 or `rm spirit formkey on`
// human #61869: [Spirit] SoulCoreForms (Player settings menu row, default 1). 0 = the game's own soul cores: no new form starts (FormHide
// begins + start smoke, FormSlot0 capture / swap, FormKey swap / model / appear), attack-cancel gate patch put back + HasSkill hook passes
// through (no AirBlock / RunThrow / RunFade), no FastThrow, no OrbSkip, no smoke freeze. Live: a form already up runs to its normal end.
std::atomic<bool> g_scForms{true};
// human #81220: per-core soul transformation. [Spirit] FormCoresOff = hex core ids (desc[0] of the seal spawn hit) that use the game's own
// summon (vanilla, same as SoulCoreForms=0 for that use). ScOn() = every form / press-time gate. The d-pad direction at the press (L=1, D=2)
// maps to the last core seen on that direction (kept in [Spirit] FormCoreLeft / FormCoreDown, so it holds across sessions): known core OFF =
// the whole use is vanilla from the press edge. A core never seen on that direction (new equip) starts as a form; its spawn hit then learns it
// and, if OFF, suppresses the form from there (press-time smoke / x8 throw of that first use already ran).
std::atomic<bool> g_pickOff{false};
std::atomic<int> g_pickDir{0};
std::atomic<double> g_pickT{-100};
std::atomic<uint32_t> g_pickCore{0};  // core selected for this press, including a never-used equipped core
pressq::State g_pressQ;  // #83466: a press made during the old seal's ghost exit, replayed when it is gone
bool PickGhostAlive();
std::atomic<bool> g_pickLearned{false};  // #81275: only the FIRST spawn hit after a d-pad press learns the core / suppresses
std::atomic<uint32_t> g_slotCore[3];       // [1] LEFT, [2] DOWN: last core id seen
// #81516 fallback: cached directions are not evidence of the current loadout. Until this session learns a direction,
// show a selectable placeholder. Its one-shot preference moves to the learned core ID, never stays attached to the pad.
std::atomic<bool> g_slotSeen[3];
std::atomic<bool> g_equippedReady{false};
std::atomic<uint32_t> g_equippedCore[2];
// human #144164 (Fast summon arm box missing): LEFT/Yang1, DOWN/Yang2 (#82000) is not what the game does after an F2 Yang swap: live
// 02:03 Y1=DB2B5 Y2=92E03, every DOWN press spawned DB2B5 (Yang 1). The press then read 92E03 (transform), so RunThrow x8 ran the Fast
// summon arm animation until the spawn hit. The seal spawn hit is the game's own answer: when it is the other equipped core, the
// direction -> Yang slot map flips (one bit for both directions). Same rule for every core; reset never needed (the next hit corrects).
std::atomic<int> g_dirSlotFlip{0};
std::atomic<int> g_pendingPick[3]{{-1}, {-1}, {-1}};  // -1 unset, 0 game summon, 1 transform
SRWLOCK g_coreEditLock = SRWLOCK_INIT;
// human #146233/#146227/#146220 (TASK #146237): every soul core use gets one press line (button, core, the mode that runs, what the
// overlay line for that button shows, the live values) and one summary line when it ends (bound core, hit count and its source, thrown
// helpers, bursts with times, after-hit speed-up, end path + time). Event-driven, no per-frame lines. Same for every core, no core rows.
// A mismatch between the overlay and the mode that ran is flagged in the press line. g_scuLock: press (pad thread) vs form ticks.
extern std::atomic<float> g_ftMul, g_afterHitMul, g_fastPlayerMul;
extern std::atomic<int> g_fastSpeed, g_formShrink, g_formShrinkPct, g_formHugePct, g_sealHitsData;
struct ScUseRec {
    int n = 0; bool open = false; uint32_t core = 0, sid = 0; int dir = 0; char mode[4] = ""; double pressT = 0;
    int want = -1, data = -1, learned = -1, helpers = -1, bursts = 0; bool fromData = false; double afterHit = -1;
    char owners[33] = ""; char burstT[160] = "";
};
ScUseRec g_scu;
SRWLOCK g_scuLock = SRWLOCK_INIT;
const char* ScuTag(uint32_t core) {  // the overlay's tag rule (soul_core_tuning_menu.h ScOverlayTag), read the same way
    if (!core) return "?";
    const int c = FormCoreCallGet(core);
    if (c == SC_CALL_FAST_SUMMON) return "FS";
    if (!g_scForms.load() || sc_call_game_path(c)) return "S";
    return FormCoreMoved(core) ? "TM" : "T";
}
void ScuFlushLocked(const char* end, double now) {
    if (!g_scu.open) return;
    const ScUseRec& u = g_scu;
    Log("SoulCoreUse #%d end core %X dir=%c mode=%s: %s +%.3f s after the press | bound %X, hits want %d (%s; data %d, learned %d), thrown helpers %d (%s) | %d bursts%s%s%s (owners %s) | after-hit speed-up %s%.3f s",
        u.n, u.core ? u.core : u.sid, u.dir == 1 ? 'L' : u.dir == 2 ? 'D' : '-', u.mode, end, now - u.pressT, u.sid, u.want, u.want < 0 ? "never bound" : u.fromData ? "game data" : "learned",
        u.data, u.learned, u.helpers, u.helpers > 0 ? "learned" : u.helpers == 0 ? "none learned yet" : "not read", u.bursts,
        u.bursts ? " at +" : "", u.burstT, u.bursts ? " s" : "", u.owners[0] ? u.owners : "-", u.afterHit >= 0 ? "at +" : "not reached ", u.afterHit >= 0 ? u.afterHit : 0.0);
    g_scu.open = false;
}
void ScUseEnd(const char* end, double now) { AcquireSRWLockExclusive(&g_scuLock); ScuFlushLocked(end, now); ReleaseSRWLockExclusive(&g_scuLock); }
void ScUsePress(uint32_t core, int dir, const char* mode, uint32_t overlayCore, int pending, double now) {
    const char* tag = ScuTag(overlayCore);
    const char* cls = !strcmp(tag, "TM") ? "T" : tag;  // TM = T that was seen moving, same mode
    const bool same = overlayCore == core && !strcmp(cls, mode);
    AcquireSRWLockExclusive(&g_scuLock);
    ScuFlushLocked("next press", now);
    const int n = g_scu.n + 1;
    g_scu = ScUseRec{}; g_scu.n = n; g_scu.open = true; g_scu.core = core; g_scu.dir = dir; g_scu.pressT = now;
    snprintf(g_scu.mode, sizeof g_scu.mode, "%s", mode);
    ReleaseSRWLockExclusive(&g_scuLock);
    Log("SoulCoreUse #%d press dir=%c core %X runs %s%s | overlay line shows core %X '%s'%s | FastThrow x%.2f, FormAfterHitSpeed x%.2f, FormShrink %d (%d%%, huge +%d%%), FastSummonSpeed x%.1f, FastSummonPlayerSpeed x%.2f, SealHitsData %d t=%.3f",
        n, dir == 1 ? 'L' : 'D', core, mode, pending >= 0 ? " (pending pick for an unidentified seal)" : "", overlayCore, tag,
        same ? "" : " - OVERLAY MISMATCH (shows another core or mode than the one that runs)", (double)g_ftMul.load(), (double)g_afterHitMul.load(),
        g_formShrink.load(), g_formShrinkPct.load(), g_formHugePct.load(), g_fastSpeed.load() / 10.0, (double)g_fastPlayerMul.load(), g_sealHitsData.load(), now);
}
// human 20:55:34 (TASK #146224): a soul core can be used without a d-pad edge (the game's own soul core input): the seal action
// 0x28FD started, a form bound and ended, and no press line was written. The seal action's press snapshot opens the record when no
// d-pad press opened one for it; the core comes from the bind.
void ScUseGameStart(double now) {
    AcquireSRWLockExclusive(&g_scuLock);
    if (g_scu.open && now - g_scu.pressT < 1.5) { ReleaseSRWLockExclusive(&g_scuLock); return; }  // this seal action belongs to that press
    ScuFlushLocked("next use", now);
    const int n = g_scu.n + 1;
    g_scu = ScUseRec{}; g_scu.n = n; g_scu.open = true; g_scu.pressT = now; snprintf(g_scu.mode, sizeof g_scu.mode, "T");
    ReleaseSRWLockExclusive(&g_scuLock);
    Log("SoulCoreUse #%d press by the game's own soul core input (no d-pad edge): seal action started, core from the bind | FastThrow x%.2f, FormAfterHitSpeed x%.2f, FormShrink %d (%d%%, huge +%d%%), SealHitsData %d t=%.3f",
        n, (double)g_ftMul.load(), (double)g_afterHitMul.load(), g_formShrink.load(), g_formShrinkPct.load(), g_formHugePct.load(), g_sealHitsData.load(), now);
}
void ScUseBind(uint32_t sid, int want, bool fromData, int data, int learned, int helpers) {
    AcquireSRWLockExclusive(&g_scuLock);
    if (g_scu.open) { g_scu.sid = sid; g_scu.want = want; g_scu.fromData = fromData; g_scu.data = data; g_scu.learned = learned; g_scu.helpers = helpers; }
    ReleaseSRWLockExclusive(&g_scuLock);
}
void ScUseWant(int want, bool fromData) {
    AcquireSRWLockExclusive(&g_scuLock); if (g_scu.open) { g_scu.want = want; g_scu.fromData = fromData; } ReleaseSRWLockExclusive(&g_scuLock);
}
void ScUseBurst(int bursts, char owner, double now) {
    AcquireSRWLockExclusive(&g_scuLock);
    if (g_scu.open) {
        ScUseRec& u = g_scu; u.bursts = bursts;
        const size_t l = strlen(u.owners); if (l < 32) { u.owners[l] = owner; u.owners[l + 1] = 0; }
        const size_t b = strlen(u.burstT); if (b + 12 < sizeof u.burstT) snprintf(u.burstT + b, sizeof u.burstT - b, "%s%.2f", b ? "," : "", now - u.pressT);
    }
    ReleaseSRWLockExclusive(&g_scuLock);
}
void ScUseAfterHit(double now) {
    AcquireSRWLockExclusive(&g_scuLock); if (g_scu.open && g_scu.afterHit < 0) g_scu.afterHit = now - g_scu.pressT; ReleaseSRWLockExclusive(&g_scuLock);
}
constexpr int kOffMax = SC_TABLE_MAX;  // human #143659: a 16-entry OFF list filled up and F3 / F4 could no longer set Summon / Fast summon
std::atomic<uint32_t> g_offIds[kOffMax];
std::atomic<int> g_offN{0};
constexpr int kSeenMax = 8;
struct SeenCore { std::atomic<uint32_t> id{0}; std::atomic<int> dir{0}; };
SeenCore g_seen[kSeenMax];
inline bool ScOn() { return g_scForms.load(std::memory_order_relaxed) && !g_pickOff.load(std::memory_order_relaxed); }
// TASK #136502 (human #136500): this press's core is Fast summon = the game's own summon (g_pickOff, so every form gate stays vanilla), with
// the Transform startup cuts (FastThrow toss speed, OrbSkip) and its yokai's motion rate x FastSummonSpeed. The game ends it; no seal/exit code.
std::atomic<bool> g_pickFast{false};
extern std::atomic<int> g_fastFxLog;  // TASK #137013
inline bool FastPress() {
    return g_pickFast.load(std::memory_order_relaxed) && g_pickOff.load(std::memory_order_relaxed) && Now() - g_pickT.load(std::memory_order_relaxed) < 10.0;
}
// TASK #136197 per-core calls (defined here so the OFF list edits can drop a stale Fast summon entry). Guarded by g_coreEditLock.
ScCallTable g_callTab{};
void CoreCallSave();
void FastActorsClear();
bool CoreIsOff(uint32_t id) {
    if (!id) return false;
    const int n = g_offN.load();
    for (int i = 0; i < n && i < kOffMax; ++i) if (g_offIds[i].load() == id) return true;
    return false;
}
void CoreOffSave() {
    wchar_t b[kOffMax * 9 + 1] = L"";
    size_t o = 0;
    const int n = g_offN.load();
    for (int i = 0; i < n && i < kOffMax; ++i) o += (size_t)swprintf(b + o, (sizeof b / sizeof b[0]) - o, L"%ls%X", i ? L"," : L"", g_offIds[i].load());
    WritePrivateProfileStringW(L"Spirit", L"FormCoresOff", b, IniPath());
}
// Caller holds g_coreEditLock. Return the actual state (an OFF list at capacity cannot accept a new ID).
bool CoreSetTransformsLocked(uint32_t id, bool transforms) {
    if (!id) return true;
    const bool wasOff = CoreIsOff(id);
    // TASK #136502: any ON/OFF flip ends a Fast summon call (FormCoreCallSet puts it back when Fast summon is what was asked).
    if (sc_table_get(&g_callTab, id) == SC_CALL_FAST_SUMMON) { sc_table_set(&g_callTab, id, -1); CoreCallSave(); }
    if (transforms && wasOff) {
        const int n = g_offN.load();
        int j = 0;
        for (int i = 0; i < n; ++i) if (const uint32_t keep = g_offIds[i].load(); keep != id) g_offIds[j++].store(keep);
        g_offN.store(j);
    } else if (!transforms && !wasOff && g_offN.load() < kOffMax) {
        const int n = g_offN.load();
        g_offIds[n].store(id);
        g_offN.store(n + 1);
    }
    CoreOffSave();
    return !CoreIsOff(id);
}
const wchar_t* PendingPickKey(int dir) { return dir == 1 ? L"FormCorePendingLeft" : L"FormCorePendingDown"; }
void PendingPickSave(int dir) {
    const int v = g_pendingPick[dir].load();
    WritePrivateProfileStringW(L"Spirit", PendingPickKey(dir), v < 0 ? nullptr : v ? L"1" : L"0", IniPath());
}
void CoreOffLoad() {
    wchar_t b[kOffMax * 9 + 1] = L"";
    GetPrivateProfileStringW(L"Spirit", L"FormCoresOff", L"", b, (DWORD)(sizeof b / sizeof b[0]), IniPath());
    int n = 0;
    for (wchar_t* p = b; *p && n < kOffMax;) {
        wchar_t* e = nullptr;
        const unsigned long v = wcstoul(p, &e, 16);
        if (e == p) { ++p; continue; }
        if (v) g_offIds[n++].store((uint32_t)v);
        p = e;
    }
    g_offN.store(n);
    g_slotCore[1].store((uint32_t)wcstoul([&] { static wchar_t t[16]; GetPrivateProfileStringW(L"Spirit", L"FormCoreLeft", L"0", t, 16, IniPath()); return t; }(), nullptr, 16));
    g_slotCore[2].store((uint32_t)wcstoul([&] { static wchar_t t[16]; GetPrivateProfileStringW(L"Spirit", L"FormCoreDown", L"0", t, 16, IniPath()); return t; }(), nullptr, 16));
    for (int d = 1; d <= 2; ++d) {
        const int v = IniInt(L"Spirit", PendingPickKey(d), -1);
        g_pendingPick[d].store(v == 0 || v == 1 ? v : -1);
        g_slotSeen[d].store(false);
    }
    Log("FormCoresOff: %d core(s) use the game's own summon; last core LEFT=%X DOWN=%X", n, g_slotCore[1].load(), g_slotCore[2].load());
}
// TASK #136197 (human #136126 / #136194): per-core API call, mod/shared/soul_core_api.h. [Spirit] FormCoreCalls = "id:call,...".
// Game's own still lives in FormCoresOff (old builds read it); the table adds Transform vs Transform moveable (and Fast summon, an OFF core
// with table call 3, TASK #136502). g_callTab is defined next to ScOn(). Guarded by g_coreEditLock.
void CoreCallSave() {
    wchar_t b[SC_TABLE_MAX * 16] = L"";
    sc_table_format(&g_callTab, b, sizeof b / sizeof b[0]);
    WritePrivateProfileStringW(L"Spirit", L"FormCoreCalls", b, IniPath());
}
void CoreCallLoad() {
    wchar_t b[SC_TABLE_MAX * 16] = L"";
    GetPrivateProfileStringW(L"Spirit", L"FormCoreCalls", L"", b, (DWORD)(sizeof b / sizeof b[0]), IniPath());
    AcquireSRWLockExclusive(&g_coreEditLock);
    const int n = sc_table_parse(&g_callTab, b);
    ReleaseSRWLockExclusive(&g_coreEditLock);
    Log("FormCoreCalls: %d core(s) with their own call (TASK #136197)", n);
}
// human #141372 / #141378: per-core speed + forced stick (soul_core_api.h ScValTable). Read with the calls; guarded by g_coreEditLock.
ScValTable g_speedTab{}, g_moveTab{};
void CoreTuneLoad() {
    wchar_t b[SC_TABLE_MAX * 16] = L"", m[SC_TABLE_MAX * 16] = L"";
    GetPrivateProfileStringW(L"Spirit", L"FormCoreSpeed", L"", b, (DWORD)(sizeof b / sizeof b[0]), IniPath());
    GetPrivateProfileStringW(L"Spirit", L"FormCoresMove", L"", m, (DWORD)(sizeof m / sizeof m[0]), IniPath());
    AcquireSRWLockExclusive(&g_coreEditLock);
    const int ns = sc_vtab_parse(&g_speedTab, b, SC_CORE_SPEED_MIN, SC_CORE_SPEED_MAX), nm = sc_vtab_parse(&g_moveTab, m, 0, 1);
    ReleaseSRWLockExclusive(&g_coreEditLock);
    Log("FormCoreSpeed: %d core(s) with their own speed; FormCoresMove: %d core(s) steer from the start (human #141372)", ns, nm);
}
// x10 speed of this core, 0 = none (the universal speed applies).
int CoreSpeedX10(uint32_t core) {
    if (!core) return 0;
    AcquireSRWLockShared(&g_coreEditLock);
    const int x = sc_vtab_get(&g_speedTab, core, 0);
    ReleaseSRWLockShared(&g_coreEditLock);
    return x;
}
float CoreSpeedFor(uint32_t core, float universal) { return sc_core_speed(CoreSpeedX10(core), universal); }
// TASK #142639 (human #142602): the core of a live yokai is its own descriptor id (seal+0 >> 4, as SealMotion logs it).
// g_pickCore is only set by the mod's d-pad press, so a soul core used through the game's own input kept the
// previous core there and Enenra's FormCoreSpeed / FormCoresMove never applied. Prefer the yokai's own id.
uint32_t FormCoreOf(uint64_t seal) {
    uint32_t k = 0;
    if (seal && Rd(seal, k) && (k >> 4)) return k >> 4;
    return g_pickCore.load(std::memory_order_relaxed);
}
bool CoreMoveForced(uint32_t core) {
    if (!core) return false;
    AcquireSRWLockShared(&g_coreEditLock);
    const bool f = sc_vtab_get(&g_moveTab, core, 0) > 0;
    ReleaseSRWLockShared(&g_coreEditLock);
    return f;
}
void CoreSeen(uint32_t id, int dir) {
    if (!id) return;
    for (auto& s : g_seen) if (s.id.load() == id) { if (dir) s.dir.store(dir); return; }
    for (auto& s : g_seen) { uint32_t z = 0; if (s.id.compare_exchange_strong(z, id)) { s.dir.store(dir); return; } }
}
// d-pad edge: decide for this press (game thread: tick, HkHasSkill).
WORD PickPadButtons();  // #81339: d-pad through the game's own XInputGetState import (sees pc2's pipe pad)
int PickMenuGate();  // TASK #145294: EngineFix's game menu gate (bit 0 game menu, bit 1 mod menu), 0 = none / no EngineFix
void PickEquipmentTick();
void CorePreloadTick();  // #136368
bool CoreResReady(uint32_t id);
extern std::atomic<int> g_formPreload;  // [Spirit] FormPreloadCores (#136368)
bool PickFormActive();
void FccPress(double now, int dir);  // human #122288 crouch cancel (defined before FormHide4Tick)
void FccPadTick(WORD bt, double now);
// PickPoll helpers (split #164625)
static __forceinline void PpPick(int held, bool off, bool fast, double now) {
    FastActorsClear();  // TASK #136502: a new press ends the last Fast summon's speed-up
    g_pickFast.store(fast);
    if (fast) g_fastFxLog.store(0);  // TASK #137013
    g_pickDir.store(held); g_pickT.store(now); g_pickOff.store(off); g_pickLearned.store(false);
    FccPress(now, held);  // human #122288: crouch-cancel window + core count snapshot for this press
    if (PickGhostAlive()) { pressq::Queue(g_pressQ, held, GetTickCount64()); Log("FormCore press queued during the old seal's ghost exit: dir=%c t=%.3f", held == 1 ? 'L' : 'D', now); }
    else pressq::Clear(g_pressQ);
}
static __forceinline void PpUseEnd(double now) {
    ScUseEnd("game summon window over (no mod form)", now);  // TASK #146237
    g_pickOff.store(false);  // the vanilla window is over: gates back for the next press
    g_pickFast.store(false);
}
void PickPoll() {
    PickEquipmentTick();
    CorePreloadTick();  // #136368
    static int heldPrev = 0;
    const WORD bt = PickPadButtons();
    FccPadTick(bt, Now());  // human #122288: L3 edge, raw pad (below FormBlockPad)
    const int held = (bt & 4) ? 1 : (bt & 2) ? 2 : 0;
    const double now = Now();
    if (held && held != heldPrev) {
        // TASK #145294 (pc2 #145252): inside a game menu (pause, shrine) the d-pad and EngineFix's stick-as-d-pad pulses
        // navigate the menu; they are not soul core presses. Same gate as EngineFix's hold-repeat (#183), so no press state,
        // queue or crouch-cancel window is armed from menu navigation.
        if (const int gate = PickMenuGate()) {
            static int menuLogs = 0;
            if (menuLogs < 20)
                Log("FormCore d-pad %c in a menu (%s): not a soul core press t=%.3f%s", held == 1 ? 'L' : 'D',
                    (gate & 1) ? "game menu gate" : "mod menu", now, ++menuLogs == 20 ? " (no further lines)" : "");
            heldPrev = held; return;
        }
        if (g_pickDir.load() && held != g_pickDir.load() &&
            (PickFormActive() || (now >= g_pickT.load() && now - g_pickT.load() < .300))) {
            if (PickGhostAlive()) {  // #83466: the old form already ended (ghost exit): queue this press, replay it when the seal is gone
                pressq::Queue(g_pressQ, held, GetTickCount64());
                Log("FormCore press queued during the old seal's ghost exit: dir=%c t=%.3f", held == 1 ? 'L' : 'D', now);
            } else
            Log("FormCore direction edge ignored during current press: dir=%c kept=%c t=%.3f",
                held == 1 ? 'L' : 'D', g_pickDir.load() == 1 ? 'L' : 'D', now);
            heldPrev = held; return;
        }
        AcquireSRWLockShared(&g_coreEditLock);
        const bool equipped = g_equippedReady.load();
        const uint32_t core = equipped ? g_equippedCore[(held - 1) ^ g_dirSlotFlip.load()].load() : g_slotCore[held].load();
        const int callNow = core ? sc_table_get(&g_callTab, core) : -1;  // TASK #136502
        ReleaseSRWLockShared(&g_coreEditLock);
        g_pickCore.store(core);
        const int pending = g_pendingPick[held].load();
        const bool off = pending >= 0 ? pending == 0 : CoreIsOff(core);
        const bool fast = off && pending < 0 && callNow == SC_CALL_FAST_SUMMON;
        PpPick(held, off, fast, now);
        ScUsePress(core, held, pending >= 0 ? (pending ? "T" : "S") : fast ? "FS" : (off || !g_scForms.load()) ? "S" : "T",
                   equipped ? g_equippedCore[held - 1].load() : core, pending, now);  // TASK #146237: overlay line = Yang slot of this button, no flip
        Log("FormCore %X res=%d dir=%c transform=%d reason=%s t=%.3f", core, CoreResReady(core) ? 1 : 0, held == 1 ? 'L' : 'D', off ? 0 : 1,
            pending >= 0 ? "unidentified seal: pending pick applies before first spawn" :
            !core ? "core unknown on this direction yet (form; spawn hit learns it)" : fast ? "core is Fast summon: the game's own summon, sped up (TASK #136502)"
            : off ? "core in FormCoresOff: the game's own summon" : "core transforms", now);
    } else if (!held && g_pickOff.load() && now - g_pickT.load() > 10.0) {
        PpUseEnd(now);
    }
    heldPrev = held;
}
// #95567 (player report #59, Death Veil waves): every chr the game spawns passes 65A8A8. A wave enemy (a crab) that appeared within 15 m
// right after a soul-core press was taken as the press's seal: it was learned as the core, became the form's body, and the player 'turned
// into a crab'. When the pressed core is known from the equipped Yang slots (game tables, no id list), a spawn belongs to this press only if
// it is that core's chr, or a helper that comes within [Spirit] FormHelperMs (default 1500, Ibaraki's helper +0.4 s) after it. Anything else
// is foreign: not a seal, not a hit source, not learned. Pressed core unknown (no equipment map) = the old rule. 0 = off.
std::atomic<int> g_formHelperMs{1500};
// #136367 (human #136361, 2 escapes 19:38:18 / 19:39:00): a use of the other equipped core (Y2 80D5F, seal action 0x28B6) that never came
// through the d-pad pick left g_pickT/g_pickCore on the previous 5216E press (7.1 s / 6.0 s old, inside the 10 s window). The new core's own
// yokai was then 'foreign', no seal bound and the form ended throw-done-no-seal at 2.28 s. Same rule for every core: (1) a pick older than
// the current press signal (snapshot) is not this press's pick - old rule; (2) an equipped core's own chr is never foreign.
double PressSnapT();
double g_pressCoreFor = -100, g_pressCoreT = -100;
bool PressSpawnForeign(uint32_t id, uint64_t chr) {
    const int helperMs = g_formHelperMs.load();
    if (helperMs <= 0 || !id || !g_equippedReady.load()) return false;
    const double pickT = g_pickT.load(), now = Now(), snapT = PressSnapT();
    const uint32_t picked = g_pickCore.load(), y1 = g_equippedCore[0].load(), y2 = g_equippedCore[1].load();
    // #136367: a pick older than the current press signal (snapshot) is not this press's pick.
    const bool pressed = picked && pickT > 0 && now >= pickT && now - pickT <= 10.0 && !(snapT > pickT + 0.5);
    // GH #127 (report #125, 1.8.23, Kunimatsu: 'he summoned his guardian spirit, I turned into it'): a use with no d-pad pick (keyboard, a pad
    // XInput does not see, or a stale pick) skipped this rule, so the boss's guardian spirit spawned near the player right after the use became
    // the form's body. With the equipped map published, such a use (anchored at its press snapshot) accepts only the chr of one of the two
    // equipped Yang cores, or its helper within FormHelperMs. No equipped core id / no use in flight = the old rule.
    if (!pressed && (!(y1 || y2) || snapT <= 0 || now < snapT || now - snapT > 10.0)) return false;
    const double anchor = pressed ? pickT : snapT;
    if ((pressed && id == picked) || id == y1 || id == y2) {  // #136367: either equipped core is a seal
        if (g_pressCoreFor != anchor) { g_pressCoreFor = anchor; g_pressCoreT = now; } return false; }
    if (g_pressCoreFor == anchor && now - g_pressCoreT <= helperMs / 1000.0) return false;  // helper of the core's own yokai
    static uint64_t loggedChr = 0; static uint32_t loggedId = 0; static double loggedPick = -100;
    if (loggedPick != anchor || loggedId != id || loggedChr != chr) {
        loggedPick = anchor; loggedId = id; loggedChr = chr;
        if (pressed) Log("FormCore foreign spawn chr=%llX id=%X %.2f s after the press of core %X (%s) - not this press's seal t=%.3f", (unsigned long long)chr, id,
            now - pickT, picked, g_pressCoreFor == pickT ? "after the helper window" : "core's yokai not out yet", now);
        else Log("FormCore foreign spawn chr=%llX id=%X %.2f s after a use with no d-pad pick (equipped Y1=%X Y2=%X, %s) - not this use's seal t=%.3f",
            (unsigned long long)chr, id, now - snapT, y1, y2, g_pressCoreFor == snapT ? "after the helper window" : "core's yokai not out yet", now);
    }
    return true;
}
// PickLearn helpers (split #163701)
static __forceinline void PickDirMapFlip(const int fl, const int dir, const int used, const uint32_t id, const uint32_t mine) {
    g_dirSlotFlip.store(fl ^ 1);
    Log("FormCore press map: dir=%c spawned Yang %d core %X, not Yang %d core %X - direction map flipped (LEFT=Yang %d, DOWN=Yang %d) t=%.3f",
        dir == 1 ? 'L' : 'D', (used ^ 1) + 1, id, used + 1, mine, (fl ^ 1) + 1, ((fl ^ 1) ^ 1) + 1, Now());
}
// seal spawn hit: learn which core the last pressed direction holds; an OFF core seen first here has the rest of its form suppressed.
void PickLearn(uint32_t id) {
    if (!id) return;
    const double age = Now() - g_pickT.load();
    const int dir = (age >= 0 && (age < 3.0 || (age <= 8.0 && id == g_pickCore.load() && ScOn()))) ? g_pickDir.load() : 0;
    // #81314: every chr spawn reaches here (HkSeal N=0); one with no recent d-pad press (ambient 4735) is not a core: never listed / learned.
    if (!dir) return;
    // #81275: a core's yokai makes later spawn hits of its own (Ibaraki 5129B -> EE49E +0.4 s): only the first hit after the press counts.
    if (dir && g_pickLearned.exchange(true)) { Log("FormCore %X dir=%c: later spawn hit in the same press ignored (core not changed)", id, dir == 1 ? 'L' : 'D'); return; }
    if (g_equippedReady.load()) {  // human #144164: learn the game's direction -> Yang slot map from its own spawn
        const int fl = g_dirSlotFlip.load(), used = (dir - 1) ^ fl;
        const uint32_t mine = g_equippedCore[used].load(), other = g_equippedCore[used ^ 1].load();
        if (other && id == other && id != mine) {
            PickDirMapFlip(fl, dir, used, id, mine);
        }
    }
    AcquireSRWLockExclusive(&g_coreEditLock);
    const int pending = g_pendingPick[dir].load();
    if (pending >= 0) {
        const bool actual = CoreSetTransformsLocked(id, pending != 0);
        g_pendingPick[dir].store(-1);
        PendingPickSave(dir);
        Log("FormCore %X dir=%c: pending transform=%d %s", id, dir == 1 ? 'L' : 'D', pending,
            actual == (pending != 0) ? "saved by core ID; direction preference cleared" : "OFF list full; preference rejected (no direction override retained)");
    }
    if (dir) {
        if (g_slotCore[dir].exchange(id) != id)
            WritePrivateProfileStringW(L"Spirit", dir == 1 ? L"FormCoreLeft" : L"FormCoreDown", [&] { static wchar_t t[16]; swprintf(t, 16, L"%X", id); return t; }(), IniPath());
    }
    CoreSeen(id, dir);
    g_slotSeen[dir].store(true);
    const bool off = CoreIsOff(id), fast = off && sc_table_get(&g_callTab, id) == SC_CALL_FAST_SUMMON;  // TASK #136502
    ReleaseSRWLockExclusive(&g_coreEditLock);
    if (off && !g_pickOff.load()) {
        g_pickFast.store(fast);
        g_pickOff.store(true); g_pickT.store(Now());
        Log("FormCore %X dir=%c transform=0 reason=core in FormCoresOff, first seen at the spawn hit: form suppressed from here (press-time steps already ran) t=%.3f",
            id, dir == 1 ? 'L' : dir == 2 ? 'D' : '?', Now());
    }
    else if (!off) { g_pickOff.store(false); g_pickFast.store(false); }  // a newly learned ON core must not inherit the old direction's OFF window
}
std::atomic<int> g_fkSwap{0};          // 1 = one swap armed (cleared after one use)
// #81516: build a copied item->summon map on one worker after player/save readiness. Menu reads only published IDs.
struct CoreTableSource {
    uint64_t db = 0, items = 0, params = 0;
    bool operator==(const CoreTableSource& b) const { return db == b.db && items == b.items && params == b.params; }
};
SRWLOCK g_coreMapLock = SRWLOCK_INIT;
std::vector<formcore::Entry> g_coreMap;
CoreTableSource g_coreMapSource;
std::atomic<bool> g_coreMapBusy{false};
std::atomic_flag g_coreEquipTick = ATOMIC_FLAG_INIT;
uint64_t FkPlayer();
bool ReadCoreTableSource(CoreTableSource& s) {
    uint64_t items = 0, params = 0;
    return Rd(G_DATA, s.db) && Plaus(s.db) && Rd(s.db + 0x68, items) && Plaus(items) &&
        Rd(s.db + 0x118, params) && Plaus(params) && Rd(items, s.items) && Plaus(s.items) &&
        Rd(params, s.params) && Plaus(s.params);
}
bool CopyCoreTable(uint64_t base, size_t stride, uint32_t max, std::vector<uint8_t>& rows) {
    uint32_t count = 0, after = 0;
    if (!Rd(base + 4, count) || !count || count > max) return false;
    rows.resize(size_t(count) * stride);
    return Copy(rows.data(), base + 8, rows.size()) && Rd(base + 4, after) && after == count;
}
DWORD WINAPI CoreMapWorker(void* arg) {
    const CoreTableSource source = *static_cast<CoreTableSource*>(arg);
    delete static_cast<CoreTableSource*>(arg);
    const double start = Now();
    try {
        std::vector<uint8_t> items, params;
        if (CopyCoreTable(source.items, formcore::kItemStride, 16384, items) &&
            CopyCoreTable(source.params, formcore::kParamStride, 2048, params)) {
            auto map = formcore::BuildMap(items, params);
            CoreTableSource after;
            if (!map.empty() && ReadCoreTableSource(after) && after == source) {
                const size_t count = map.size();
                AcquireSRWLockExclusive(&g_coreMapLock);
                g_coreMap.swap(map); g_coreMapSource = source;
                ReleaseSRWLockExclusive(&g_coreMapLock);
                Log("FormCore table map: %zu core items resolved in %.3f ms (copied tables, worker)", count, (Now() - start) * 1000.0);
            }
        }
    } catch (...) { Log("FormCore table map: allocation failed; learned/placeholder fallback retained"); }
    g_coreMapBusy.store(false);
    return 0;
}
void PublishEquippedCores(bool ready, uint32_t y1 = 0, uint32_t y2 = 0) {
    AcquireSRWLockExclusive(&g_coreEditLock);
    const bool changed = g_equippedReady.load() != ready || g_equippedCore[0].load() != y1 || g_equippedCore[1].load() != y2;
    g_equippedCore[0].store(y1); g_equippedCore[1].store(y2); g_equippedReady.store(ready);
    ReleaseSRWLockExclusive(&g_coreEditLock);
    if (changed && ready) Log("FormCore equipped: Y1=%X Y2=%X src=OnmyoBox+23B6B8/item+180/yang+18/seal+54", y1, y2);
}
void PickEquipmentTick() {
    if (g_coreEquipTick.test_and_set()) return;
    struct Clear { ~Clear() { g_coreEquipTick.clear(); } } clear;
    static double last = -100, nextBuild = -100;
    const double now = Now();
    if (now - last < 0.25) return;
    last = now;
    if (!gamerva::g_known && !IsDlc2()) { PublishEquippedCores(false); return; }  // structure offsets verified for v2.02 + DLC2
    CoreTableSource source;
    const uint64_t inv = InvBase();
    uint16_t items[2] = {};
    if (!FkPlayer() || !ReadCoreTableSource(source) ||
        !formcore::EquippedItems(inv, [](uint64_t a, auto& v) { return Rd(a, v); }, items)) {
        PublishEquippedCores(false); return;
    }
    uint32_t cores[2] = {};
    AcquireSRWLockShared(&g_coreMapLock);
    const bool mapped = source == g_coreMapSource && !g_coreMap.empty();
    if (mapped) for (int i = 0; i < 2; ++i) cores[i] = formcore::Lookup(g_coreMap, items[i]);
    ReleaseSRWLockShared(&g_coreMapLock);
    if (mapped) {
        PublishEquippedCores((!items[0] || cores[0]) && (!items[1] || cores[1]), cores[0], cores[1]);
        return;
    }
    PublishEquippedCores(false);
    if (now < nextBuild || g_coreMapBusy.exchange(true)) return;
    nextBuild = now + 5.0;
    auto* request = new (std::nothrow) CoreTableSource(source);
    HANDLE thread = request ? CreateThread(nullptr, 0, &CoreMapWorker, request, 0, nullptr) : nullptr;
    if (thread) CloseHandle(thread);
    else { delete request; g_coreMapBusy.store(false); }
}
std::atomic<uint32_t> g_fkX{0};        // form id for 74C2FC (0 = auto: old [state+A68] after clearing A68, else 0x6E73)
std::atomic<uint64_t> g_fkMgr{0};      // spirit mgr seen at the 2916C5C entry
std::atomic<uint32_t> g_fkMgrId{0xFFFFFFFF};
std::atomic<uint64_t> g_fkLogged{0};   // spirit chr already logged
std::atomic<uint64_t> g_fkState{0};    // player input state seen at 2E6C34
std::atomic<uint64_t> g_fkPendKey{0};  // swap waiting for this key's pack
double g_fkPendT = 0;
int g_fkPendPolls = 0;
volatile uint64_t g_fkCell = 0;        // read by the call-site stubs: nonzero = return it once
volatile LONG g_fkHits = 0;
uintptr_t G_PTAB = 0;
// #54190: the Summoning Seal never runs 2916C5C (pc2 #54173). Its yokai is a plain 65A8A8 chr spawn (ally #54100): desc[0] = chr id
// (0x5129B), first motion from 65ADA6. FormKeySealDesc keeps the last desc[0]; FormKeySealNote (rematch SpiritSpawnNote) hands over the chr.
std::atomic<uint64_t> g_fkSealChr{0};
std::atomic<uint32_t> g_fkSealDesc{0}, g_fkSealMotion{0};
// ally #57758: last LEFT (Ibaraki 5129B) spawn hit. The game reuses the previous LEFT seal chr address on a later use, and the FormSlot0
// 'same chr' dedupe then skipped the capture (late spawn-hit bind -> auto FOLLOW, first hit burst missed, form ran to the seal despawn).
std::atomic<uint64_t> g_fkLeftChr{0};
double g_fkLeftT = -1, g_fs0CapLeftT = -1;
double g_fkSealT = -1;  // pc #56910: time of the last seal spawn hit (FormHide=4 falls back to it when FormSlot0 never captures, e.g. DOWN core A2ACB)
float g_fkSealDist = -1.f;  // #72299: distance of that spawn. 0 with motion 0 is the extra character, not a new seal.
// ally #54309: a type-3 chr pack has no kind-3 model (1175400 = 0), but the seal chr carries its own model in slot 1 ([[chr+50]+10]).
// [Spirit] FormModel=1: keep the form's own key; only the model getter call 74C79D (call 1175400 in SetForm, result -> [[chr+50]+8+i*8]
// at 74C7B1) returns that seal model once, then the game's own Living Artifact request (0x4E, as Y+B) runs the transform.
std::atomic<int> g_fkModelMode{0};
volatile uint64_t g_fkMCell = 0;
volatile LONG g_fkMHits = 0;
double g_fkMArmT = 0;
uint64_t g_fkMVal = 0;
// pc #54384: [Spirit] FormPart. The LA body is part 47 of the parts container X=chara+0x9F0, loaded by F3478 at +F38AE
// (call F3D78(part, id, chara, 0); id = LA-row [row+0x10]; FED9E0 skips the reload when id == cached [part+0x20]).
// The hook logs every part-47 load of the player; FormPart=1: while FormModel is armed, the id becomes the seal yokai's body id
// [[schr+E8]+248]. FormPart=2: also rebuild the parts once (F3478(chara+9F0, 0)) if LA started and no part-47 load came.
std::atomic<int> g_fkPartMode{0};
std::atomic<uint64_t> g_fkMSchr{0};
volatile LONG g_fkPartHits = 0, g_fkPartSwaps = 0;
void* g_fkPartOrig = nullptr;
uint32_t FkBodyId(uint64_t chr) {  // 0xF26C4: [[chr+560]+4] if chr+560 set, else [[chr+E8]+248]
    uint64_t e8 = 0, a560 = 0;
    uint32_t v = 0;
    if (!chr || !Rd(chr + 0xE8, e8) || !e8) return 0;
    Rd(e8 + 0x248, v);
    if (Rd(chr + 0x560, a560) && a560) Rd(a560 + 4, v);
    return v;
}
uint32_t FkSealBody(uint64_t schr) {  // pc #54384: [[schr+E8]+248]
    uint64_t e8 = 0;
    uint32_t v = 0;
    return schr && Rd(schr + 0xE8, e8) && e8 && Rd(e8 + 0x248, v) ? v : 0;
}
// pc #54368: [Spirit] FormAppear. Appearance block blk=[chr+560] (ctor 919600: +0 chr id, +4 body id read by F26C4, +8 -1, +C record
// 0x530 bytes, +804 load state, +814 dirty bytes). ED584 reloads the parts when byte +814 != 0; the player writer 484EB8 copies the record
// then sets +814=0x01010101 (4858EC). FormAppear=1: once per seal spawn, the seal yokai's body id [[schr+E8]+248] goes into the player's
// [blk+4] and +814=0x01010101. `rm spirit formkey appear off` puts the old id back (and +814 again) on the next game-thread input call.
// pc #54571 v2 (pc2 static trace, dump899): blk state machine EE310 (called from ED584 each update):
//   0 -(dl && +80E==0: byte +814=1, EE7B4(chrId)?2:1)-> 1 | 1: ED79A consumes +814 (2C4450 part load, then clears byte +814), EE310 84D540 -> 2
//   3: waits the 3 handles at +6D8 | 4 -> 5 | 6 (player steady state): +80E||+80F -> 8, else EE7B4 -> 0xB | 8 -> 0xA (EDFB6) | 0xA -> 0 (EDE94)
// The only writer of 1 is EE553 (state 0). The game's own reload request is 846B3C(obj,id,force) (called by 484EB8 at 485720): it sets
// blk bytes +810=1 +80F=1 +811/+812=1; 20943B4 is a bare `+80F=1` setter. So the v2 kick (FormAppearKick, after the id write):
//   1 = set +80F/+810/+811/+812 like 846B3C (the game walks 6->8->0xA->0->1 and consumes +814), 2 = force +804=1 (skips 0/8/0xA), 0 = none.
// Only the FIRST seal chr of each arm is used (later seal figures like EE49E are skipped). Unproven: that the part load reads [blk+4]
// (2C4450 gets the slot kind from the record via 903620; the body may come only from the record at +C).
std::atomic<int> g_fkAppearMode{0};
std::atomic<int> g_fkAppKick{1};
std::atomic<int> g_fkAppRestore{0};
std::atomic<uint64_t> g_fkAppSeal{0};  // first seal chr of this arm (0 = not yet applied)
uint64_t g_fkAppBlk = 0;
uint32_t g_fkAppOld = 0, g_fkAppNew = 0;
// pc #54739 / cx-pc2 #54650: FormAppear=3 also writes blk+0 (the chr id EE7B4 keys the model request on) = seal chrId [schr]>>4 before the kick
uint32_t g_fkAppOld0 = 0, g_fkAppNew0 = 0;
double g_fkAppT = 0;
int g_fkAppStep = 0;
uint32_t g_fkAppLastSt = 0xFFFFFFFF;
void FkAppearLog(const char* tag, uint64_t chr) {
    uint64_t e8 = 0, blk = 0;
    uint32_t key = 0, row = 0, b0 = 0, b4 = 0, b8 = 0, st = 0, dirty = 0, r[4] = {};
    uint8_t fl[5] = {};  // +80E..+812
    Rd(chr, key);
    if (Rd(chr + 0xE8, e8) && e8) Rd(e8 + 0x248, row);
    if (Rd(chr + 0x560, blk) && blk) {
        Rd(blk, b0);
        Rd(blk + 4, b4);
        Rd(blk + 8, b8);
        Rd(blk + 0x804, st);
        Rd(blk + 0x814, dirty);
        for (int i = 0; i < 5; ++i) Rd(blk + 0x80E + i, fl[i]);
        for (int i = 0; i < 4; ++i) Rd(blk + 0xC + 4ull * i, r[i]);
    }
    Log("FormKey APPEAR %s chr=%llX chrId=[chr]>>4=%X F26C4=%X [chr+560]=%llX [[chr+560]+4]=%X [[chr+E8]+248]=%X blk+0=%X blk+8=%X state+804=%u dirty+814=%08X +80E..812=%u%u%u%u%u rec+C[0..3]=%X %X %X %X t=%.3f",
        tag, (unsigned long long)chr, key >> 4, FkBodyId(chr), (unsigned long long)blk, b4, row, b0, b8, st, dirty, fl[0], fl[1], fl[2], fl[3], fl[4],
        r[0], r[1], r[2], r[3], Now());
}
bool FkAppearWrite(uint64_t blk, uint32_t id, int kick, uint32_t id0 = 0) {
    __try {
        if (id0 && !WrU32(blk, id0)) return false;
        if (!WrU32(blk + 4, id) || !WrU32(blk + 0x814, 0x01010101)) return false;
        if (kick == 1) {  // 846B3C's reload request: +810=1, +80F=1, +811/+812=1
            const uint8_t one = 1;
            return WrBytes(blk + 0x810, &one, 1) && WrBytes(blk + 0x80F, &one, 1) && WrBytes(blk + 0x811, &one, 1) && WrBytes(blk + 0x812, &one, 1);
        }
        if (kick == 2) return WrU32(blk + 0x804, 1);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
void FkAppearApply(uint64_t pchr, uint64_t schr) {
    uint64_t blk = 0;
    const uint32_t sb = FkSealBody(schr);
    uint32_t schrKey = 0;
    Rd(schr, schrKey);
    const uint64_t first = g_fkAppSeal.load();
    if (first && first != schr) {
        Log("FormKey APPEAR skip: later seal chr=%llX chrId=%X (first seal chr=%llX already applied)", (unsigned long long)schr, schrKey >> 4, (unsigned long long)first);
        return;
    }
    if (!pchr || !Rd(pchr + 0x560, blk) || !blk) { Log("FormKey APPEAR skip: player has no appearance block [chr+560]"); return; }
    if (!sb || sb == 0xFFFFFFFF) { Log("FormKey APPEAR skip: seal body id [[schr+E8]+248]=%X", sb); return; }
    uint32_t cur = 0;
    Rd(blk + 4, cur);
    if (cur == sb) { Log("FormKey APPEAR skip: player [blk+4] already %X", sb); return; }
    g_fkAppSeal.store(schr);
    uint32_t cur0 = 0;
    Rd(blk, cur0);
    if (g_fkAppBlk != blk) { g_fkAppBlk = blk; g_fkAppOld = cur; g_fkAppOld0 = cur0; }
    const int kick = g_fkAppKick.load();
    const uint32_t id0 = g_fkAppearMode.load() == 3 ? schrKey >> 4 : 0;
    FkAppearLog("player before write", pchr);
    const bool ok = FkAppearWrite(blk, sb, kick, id0);
    g_fkAppNew = sb;
    g_fkAppNew0 = id0;
    if (id0) Log("FormKey APPEAR3 blk+0 %X -> %X (seal chrId) before kick", cur0, id0);
    g_fkAppT = Now();
    g_fkAppStep = 0;
    g_fkAppLastSt = 0xFFFFFFFF;
    Log("FormKey APPEAR WRITE first seal chr=%llX chrId=%X -> player blk=%llX [blk+4] %X -> %X, +814=01010101, kick=%d (%s) ok=%d (restore id %X)",
        (unsigned long long)schr, schrKey >> 4, (unsigned long long)blk, cur, sb, kick,
        kick == 1 ? "+80F/+810/+811/+812=1" : kick == 2 ? "+804=1" : "none", ok, g_fkAppOld);
    FkAppearLog("player after write", pchr);
}
void FkAppearTick(uint64_t pchr) {  // game thread (2E6C34 input hook)
    if (g_fkAppT) {
        const double dt = Now() - g_fkAppT;
        uint64_t blk = 0;
        uint32_t st = 0xFFFFFFFF;
        if (Rd(pchr + 0x560, blk) && blk) Rd(blk + 0x804, st);
        if (st != g_fkAppLastSt) {  // every state change in the first 5 s
            g_fkAppLastSt = st;
            char t[48];
            sprintf_s(t, "player state change +%.3f s", dt);
            FkAppearLog(t, pchr);
        }
        static const double marks[3] = {0.1, 1.0, 3.0};
        static const char* const names[3] = {"player +0.1 s", "player +1 s", "player +3 s"};
        if (g_fkAppStep < 3 && dt >= marks[g_fkAppStep]) FkAppearLog(names[g_fkAppStep++], pchr);
        if (dt > 5.0) g_fkAppT = 0;
    }
    if (g_fkAppRestore.exchange(0) && g_fkAppBlk) {
        const bool ok = FkAppearWrite(g_fkAppBlk, g_fkAppOld, g_fkAppKick.load(), g_fkAppNew0 ? g_fkAppOld0 : 0);
        if (g_fkAppNew0) Log("FormKey APPEAR3 RESTORE blk+0 %X -> %X", g_fkAppNew0, g_fkAppOld0);
        g_fkAppNew0 = 0;
        Log("FormKey APPEAR RESTORE blk=%llX [blk+4] %X -> %X kick=%d ok=%d", (unsigned long long)g_fkAppBlk, g_fkAppNew, g_fkAppOld, g_fkAppKick.load(), ok);
        g_fkAppBlk = 0;
        g_fkAppSeal.store(0);
        g_fkAppT = Now();
        g_fkAppStep = 0;
        g_fkAppLastSt = 0xFFFFFFFF;
        FkAppearLog("player after restore", pchr);
    }
}
uint64_t FkPlayer();
// pc #54739 / cx-pc2 #54695: [Spirit] PartProbe=1 logs every part-id staging F3D78(slot, id, chr, flag) from all 10 call sites in F3478
// (site = return RVA - 5) and every chr-level part apply 2C4450(chr, kind, state+3) from its 8 callers, for every chr (player, seal yokai, ...).
std::atomic<int> g_ppOn{0};
volatile LONG g_ppF3Hits = 0, g_ppC4Hits = 0, g_ppLines = 0;
void* g_ppF3Orig = nullptr;
void* g_ppC4Orig = nullptr;
// pc2 #54828: the seal yokai 5129B stages exactly one real part, kind 0 id 0x40244A, through the generic F35AD loop (all its other slots -1).
// [Spirit] FormSlot0 (pc #54830, needs FormKey=1; installs the F3D78 call-site hooks even with PartProbe=0). While the seal is armed (its chr staged
// a kind-0 id), at F3D78 for the PLAYER chr: 1 = the first kind-0 slot (lowest slot address) gets the seal id, other slots unchanged;
// 2 = the same, plus the other kind-0 slots and kinds 1/2/3/D/E get -1 (hide the human). 0.3 s after the capture every player slot seen gets
// cached [slot+20] = -1 (the game's own reload trigger, FED9E0 skips when id == cached) and the parts are rebuilt once (F3478(chr+9F0,0)).
// Restore: 60 s after the capture, LA end, or pipe `rm spirit formkey slot0 off` - swap off, cached -1 again, rebuild (original ids reload).
// Pipe `rm spirit formkey slot0 <n>` sets the mode (re-arms for the next seal chr).
std::atomic<int> g_fs0Mode{0};
std::atomic<uint32_t> g_fs0Id{0};
std::atomic<int> g_fs0Active{0}, g_fs0Restore{0};
std::atomic<uint64_t> g_fs0CapChr{0}, g_fs0DoneChr{0};
std::atomic<double> g_fs0FreshSec{1.0};  // FormSlot0 capture needs a seal spawn hit this recent (s)
volatile LONG g_fs0Swaps = 0, g_fs0Clears = 0, g_fs0Lines = 0, g_fs0N = 0;
double g_fs0CapT = 0;
uint64_t g_fs0Slot[64];
std::atomic<uint64_t> g_fs0FirstK0{0};
uint64_t g_fs0SlotChr = 0;  // pc #56639: the player chr the noted slots belong to
void Fs0Note(uint64_t slot, uint32_t kind, uint64_t chr) {  // remember every player part slot (for the cached reset); first kind-0 = lowest address
    // inside the player chr block (chr+9F0 parts, e.g. chr+A10); ally #55049: the player also stages slots elsewhere (#33 1447453B0) which the
    // F3478 rebuild never re-stages, and the old global-lowest rule picked that one (0 swaps)
    if (chr != g_fs0SlotChr) { g_fs0SlotChr = chr; g_fs0N = 0; g_fs0FirstK0.store(0); }  // pc #56639: the noted slots belong to one player chr
    const LONG n = g_fs0N;
    for (LONG i = 0; i < n && i < 64; ++i)
        if (g_fs0Slot[i] == slot) return;
    if (n >= 64) return;
    g_fs0Slot[n] = slot;
    InterlockedIncrement(&g_fs0N);
    if (kind == 0 && slot > chr && slot < chr + 0x40000) {
        uint64_t f = g_fs0FirstK0.load();
        while ((!f || slot < f) && !g_fs0FirstK0.compare_exchange_weak(f, slot)) {}
    }
    Log("FormSlot0 player slot #%ld %llX kind=%X%s", n, (unsigned long long)slot, kind, kind == 0 && g_fs0FirstK0.load() == slot ? " (first kind-0 so far)" : "");
}
const char* PpWho(uint64_t chr, uint64_t pl) {
    if (!chr) return "null";
    if (chr == pl) return "PLAYER";
    if (chr == g_fkSealChr.load() || chr == g_fkAppSeal.load() || chr == g_fkMSchr.load()) return "SEAL";
    return "other";
}
void PpLogF3(uint64_t slot, uint32_t id, uint64_t chr, uint64_t r9, uint64_t ret) {
    const LONG n = InterlockedIncrement(&g_ppF3Hits);
    if (InterlockedIncrement(&g_ppLines) > 4000) return;
    const uint64_t pl = FkPlayer();
    uint32_t kind = 0, cached = 0, key = 0;
    Rd(slot, kind);
    Rd(slot + 0x20, cached);
    if (chr) Rd(chr, key);
    Log("PartProbe F3D78 #%ld site=+%llX who=%s chr=%llX chrId=%X slot=%llX kind[slot]=%X cached[slot+20]=%X id=%X flag=%u t=%.3f", n,
        (unsigned long long)(ret - g_base - 5), PpWho(chr, pl), (unsigned long long)chr, key >> 4, (unsigned long long)slot, kind, cached, id,
        (unsigned)(r9 & 0xFF), Now());
}
// pc #54925: [Spirit] SlotWatch=1 - hardware write watch on a staged player kind-0 slot (DR0 = byte [slot+2F8] pending flag, DR1 = dword
// [slot+40] pending id) on every thread for 4 s; the VEH records each writer (RIP after the write + 6 unwound frames). Armed once at boot
// (the first real player kind-0 staging, chrId 0x64 = the normal flow) and once after the FormSlot0 apply. The writer that CLEARS +2F8 = commit.
std::atomic<int> g_swMode{0};
struct SwHit { uint64_t addr, fr[7]; uint32_t v40; uint8_t f2f8; double t; };
SwHit g_swHits[96];
volatile LONG g_swN = 0, g_swBusy = 0;
volatile uint64_t g_swSlot = 0;
PVOID g_swVeh = nullptr;
LONG CALLBACK SwVeh(EXCEPTION_POINTERS* e) {
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP) return EXCEPTION_CONTINUE_SEARCH;
    CONTEXT* c = e->ContextRecord;
    const uint64_t dr6 = c->Dr6, slot = g_swSlot;
    if (!(dr6 & 3)) return EXCEPTION_CONTINUE_SEARCH;
    if (!slot) { c->ContextFlags |= CONTEXT_DEBUG_REGISTERS; c->Dr0 = c->Dr1 = 0; c->Dr7 &= ~(0xFull | (0xFFull << 16)); c->Dr6 = 0; return EXCEPTION_CONTINUE_EXECUTION; }  // human #122102: stray Dr0/Dr1 hit after disarm
    const LONG i = InterlockedIncrement(&g_swN) - 1;
    if (i < 96) {
        SwHit& h = g_swHits[i];
        h.addr = (dr6 & 1) ? slot + 0x2F8 : slot + 0x40;
        h.t = Now();
        Rd(slot + 0x40, h.v40);
        Rd(slot + 0x2F8, h.f2f8);
        for (int f = 0; f < 7; ++f) h.fr[f] = 0;
        CONTEXT k = *c;
        for (int f = 0; f < 7; ++f) {
            h.fr[f] = k.Rip;
            DWORD64 ib = 0;
            PRUNTIME_FUNCTION rf = RtlLookupFunctionEntry(k.Rip, &ib, nullptr);
            if (!rf) {
                uint64_t r = 0;
                if (!Rd(k.Rsp, r)) break;
                k.Rip = r;
                k.Rsp += 8;
            } else {
                PVOID hd = nullptr;
                DWORD64 ef = 0;
                RtlVirtualUnwind(UNW_FLAG_NHANDLER, ib, k.Rip, rf, &k, &hd, &ef, nullptr);
            }
            if (!k.Rip) break;
        }
    }
    c->Dr6 = 0;
    return EXCEPTION_CONTINUE_EXECUTION;
}
int SwSetAll(bool on, uint64_t slot) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return -1;
    THREADENTRY32 te{};
    te.dwSize = sizeof(te);
    const DWORD pid = GetCurrentProcessId(), me = GetCurrentThreadId();
    int n = 0;
    for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
        if (te.th32OwnerProcessID != pid || te.th32ThreadID == me) continue;
        HANDLE h = OpenThread(THREAD_GET_CONTEXT | THREAD_SET_CONTEXT | THREAD_SUSPEND_RESUME, FALSE, te.th32ThreadID);
        if (!h) continue;
        if (SuspendThread(h) != (DWORD)-1) {
            CONTEXT c{};
            c.ContextFlags = CONTEXT_DEBUG_REGISTERS;
            if (GetThreadContext(h, &c)) {
                c.Dr7 &= ~0x00FF000Full;
                if (on) {
                    c.Dr0 = slot + 0x2F8;
                    c.Dr1 = slot + 0x40;
                    c.Dr7 |= 1ull | 4ull | (1ull << 16) | (1ull << 20) | (3ull << 22);  // L0 L1; RW0=write LEN0=1 byte; RW1=write LEN1=4 bytes
                } else {
                    c.Dr0 = c.Dr1 = 0;
                }
                if (SetThreadContext(h, &c)) ++n;
            }
            ResumeThread(h);
        }
        CloseHandle(h);
    }
    CloseHandle(snap);
    return n;
}
DWORD WINAPI SwThread(LPVOID tagp) {
    const char* tag = (const char*)tagp;
    const uint64_t slot = g_swSlot;
    Sleep(2);  // let the arming F3D78 call finish its own staging writes
    if (!g_swVeh) g_swVeh = AddVectoredExceptionHandler(1, &SwVeh);
    InterlockedExchange(&g_swN, 0);
    uint32_t v40 = 0;
    uint8_t f = 0;
    Rd(slot + 0x40, v40);
    Rd(slot + 0x2F8, f);
    const int n = SwSetAll(true, slot);
    Log("SlotWatch %s ARMED slot=%llX on %d threads ([slot+2F8]=%u [slot+40]=%X) t=%.3f", tag, (unsigned long long)slot, n, f, v40, Now());
    Sleep(4000);
    const int m = SwSetAll(false, slot);
    const LONG hits = g_swN;
    Log("SlotWatch %s DISARMED (%d threads) hits=%ld", tag, m, hits);
    for (LONG i = 0; i < hits && i < 96; ++i) {
        const SwHit& h = g_swHits[i];
        char fr[256];
        int o = 0;
        fr[0] = 0;
        for (int k = 0; k < 7 && h.fr[k] && o < 200; ++k) {
            const uint64_t a = h.fr[k];
            if (a >= g_base && a < g_base + 0x8000000) o += sprintf_s(fr + o, sizeof(fr) - o, " +%llX", (unsigned long long)(a - g_base));
            else o += sprintf_s(fr + o, sizeof(fr) - o, " %llX", (unsigned long long)a);
        }
        Log("SlotWatch %s hit #%ld write %s -> now +2F8=%u +40=%X t=%.3f rip+stack:%s", tag, i, h.addr == slot + 0x2F8 ? "+2F8" : "+40", h.f2f8, h.v40, h.t, fr);
    }
    g_swSlot = 0;
    InterlockedExchange(&g_swBusy, 0);
    return 0;
}
void SwArm(uint64_t slot, const char* tag) {
    if (!g_swMode.load() || !slot || InterlockedCompareExchange(&g_swBusy, 1, 0) != 0) return;
    g_swSlot = slot;
    HANDLE t = CreateThread(nullptr, 0, &SwThread, (LPVOID)tag, 0, nullptr);
    if (t) CloseHandle(t);
    else { g_swSlot = 0; InterlockedExchange(&g_swBusy, 0); }
}
// human #61219: the game rewrites the seal's facing rows (+0x120..) every frame with its spawn offset (-48/-28 deg), over our turn.
// [Spirit] YawWatch=N (default 3): for the first N forms, DR2 write watch on the seal's fwd.x dword (+0x140) on every thread for 0.4 s;
// each distinct writer (RIP + 6 unwound frames, + rows yaw after the write) is logged once -> the code that owns the yokai's yaw.
std::atomic<int> g_ywLeft{3};
std::atomic<int> g_fhFaceComp{1};  // [Spirit] FormFaceComp: turn the seal's movement-component yaw (the real facing source)
struct YwHit { uint64_t fr[7]; float yaw; LONG cnt; uint64_t rbx, rdi; };
YwHit g_ywHits[24];
volatile LONG g_ywN = 0, g_ywBusy = 0;
volatile uint64_t g_ywAddr = 0;
PVOID g_ywVeh = nullptr;
LONG CALLBACK YwVeh(EXCEPTION_POINTERS* e) {
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP) return EXCEPTION_CONTINUE_SEARCH;
    CONTEXT* c = e->ContextRecord;
    if (!(c->Dr6 & 4)) return EXCEPTION_CONTINUE_SEARCH;
    // human #122102 (fatal 0x80000004 at Nioh3+0x59624, 00:23:26 right after a YawWatch window): a thread the disarm pass missed kept Dr2 armed;
    // its next write trapped after g_ywAddr was cleared and nobody handled it. A stray Dr2 hit now disarms this thread and continues.
    if (!g_ywAddr) { c->ContextFlags |= CONTEXT_DEBUG_REGISTERS; c->Dr2 = 0; c->Dr7 &= ~((3ull << 4) | (0xFull << 24)); c->Dr6 = 0; return EXCEPTION_CONTINUE_EXECUTION; }
    const uint64_t rip = c->Rip;
    LONG n = g_ywN;
    for (LONG i = 0; i < n && i < 24; ++i) if (g_ywHits[i].fr[0] == rip) { InterlockedIncrement(&g_ywHits[i].cnt); c->Dr6 = 0; return EXCEPTION_CONTINUE_EXECUTION; }
    const LONG i = InterlockedIncrement(&g_ywN) - 1;
    if (i < 24) {
        YwHit& h = g_ywHits[i];
        h.cnt = 1;
        h.rbx = c->Rbx; h.rdi = c->Rdi;  // param_1 of the game writers (+359624: RBX, +37BCFF: RDI); component = [param_1+0x30]
        float f[3] = {};
        h.yaw = Copy(f, g_ywAddr, 12) ? std::atan2(f[0], f[2]) * 57.29578f : 999.f;
        CONTEXT k = *c;
        for (int fi = 0; fi < 7; ++fi) h.fr[fi] = 0;
        for (int fi = 0; fi < 7; ++fi) {
            h.fr[fi] = k.Rip;
            DWORD64 ib = 0;
            PRUNTIME_FUNCTION rf = RtlLookupFunctionEntry(k.Rip, &ib, nullptr);
            if (!rf) { uint64_t r = 0; if (!Rd(k.Rsp, r)) break; k.Rip = r; k.Rsp += 8; }
            else { PVOID hd = nullptr; DWORD64 ef = 0; RtlVirtualUnwind(UNW_FLAG_NHANDLER, ib, k.Rip, rf, &k, &hd, &ef, nullptr); }
            if (!k.Rip) break;
        }
    }
    c->Dr6 = 0;
    return EXCEPTION_CONTINUE_EXECUTION;
}
static int YwSetAll(bool on, uint64_t a) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return -1;
    THREADENTRY32 te{}; te.dwSize = sizeof(te);
    const DWORD pid = GetCurrentProcessId(), me = GetCurrentThreadId();
    int n = 0;
    for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
        if (te.th32OwnerProcessID != pid || te.th32ThreadID == me) continue;
        HANDLE h = OpenThread(THREAD_GET_CONTEXT | THREAD_SET_CONTEXT | THREAD_SUSPEND_RESUME, FALSE, te.th32ThreadID);
        if (!h) continue;
        if (SuspendThread(h) != (DWORD)-1) {
            CONTEXT c{}; c.ContextFlags = CONTEXT_DEBUG_REGISTERS;
            if (GetThreadContext(h, &c)) {
                c.Dr7 &= ~((3ull << 4) | (0xFull << 24));
                if (on) { c.Dr2 = a; c.Dr7 |= (1ull << 4) | (1ull << 24) | (3ull << 26); }  // L2; RW2=write; LEN2=4 bytes
                else c.Dr2 = 0;
                if (SetThreadContext(h, &c)) ++n;
            }
            ResumeThread(h);
        }
        CloseHandle(h);
    }
    CloseHandle(snap);
    return n;
}
// YwThread helpers (split #162736)
static __forceinline void YwFrameText(const YwHit& h, char (&fr)[256], int& o) {
    for (int k = 0; k < 7 && h.fr[k] && o < 200; ++k) {
        const uint64_t x = h.fr[k];
        if (x >= g_base && x < g_base + 0x8000000) o += sprintf_s(fr + o, sizeof(fr) - o, " +%llX", (unsigned long long)(x - g_base));
        else o += sprintf_s(fr + o, sizeof(fr) - o, " %llX", (unsigned long long)x);
    }
}
DWORD WINAPI YwThread(LPVOID) {
    const uint64_t a = g_ywAddr;
    if (!g_ywVeh) g_ywVeh = AddVectoredExceptionHandler(1, &YwVeh);
    InterlockedExchange(&g_ywN, 0);
    const int n = YwSetAll(true, a);
    Sleep(400);
    YwSetAll(false, a);
    const LONG hits = g_ywN;
    Log("YawWatch: seal fwd.x %llX watched on %d threads for 0.4 s, %ld distinct writers", (unsigned long long)a, n, hits);
    for (LONG i = 0; i < hits && i < 24; ++i) {
        const YwHit& h = g_ywHits[i];
        char fr[256]; int o = 0; fr[0] = 0;
        YwFrameText(h, fr, o);
        Log("YawWatch writer #%ld x%ld yaw after first write %.1f rip+stack:%s", i, h.cnt, h.yaw, fr);
        if (!(h.fr[0] >= g_base && h.fr[0] < g_base + 0x8000000)) continue;
        const uint64_t seal = a - 0x140;
        for (int r = 0; r < 2; ++r) {
            const uint64_t pp = r ? h.rdi : h.rbx;
            uint64_t p0 = 0, comp = 0, vt = 0;
            if (!Rd(pp, p0) || p0 != seal || !Rd(pp + 0x30, comp) || !Rd(comp, vt)) continue;
            uint64_t v[8] = {};
            for (int k = 0; k < 8; ++k) { uint64_t fn = 0; Rd(vt + 0x280 + k * 8, fn); v[k] = fn >= g_base && fn < g_base + 0x8000000 ? fn - g_base : fn; }
            Log("YawComp: %s=param %llX -> comp [+30] %llX vt +%llX; vt+280..2B8: %llX %llX %llX %llX %llX %llX %llX %llX", r ? "rdi" : "rbx",
                (unsigned long long)pp, (unsigned long long)comp, (unsigned long long)(vt - g_base), (unsigned long long)v[0], (unsigned long long)v[1],
                (unsigned long long)v[2], (unsigned long long)v[3], (unsigned long long)v[4], (unsigned long long)v[5], (unsigned long long)v[6], (unsigned long long)v[7]);
            for (int so = 0; so < 0x1000; so += 8) { uint64_t q = 0; if (Rd(seal + so, q) && q == pp) Log("YawComp: seal+%X points at param", so); }
            for (int so = 0; so < 0x1000; so += 8) { uint64_t q = 0; if (Rd(seal + so, q) && q == comp) Log("YawComp: seal+%X points at comp", so); }
            float m[3] = {}; Copy(m, seal + 0x140, 12);
            const float rowyaw = std::atan2(m[0], m[2]) * 57.29578f;
            for (int o = 0; o + 16 <= 0x400; o += 4) {
                float q[4] = {}; if (!Copy(q, comp + o, 16)) break;
                const float n2 = q[0]*q[0] + q[1]*q[1] + q[2]*q[2] + q[3]*q[3];
                if (n2 < 0.98f || n2 > 1.02f) continue;
                if (std::fabs(q[0]) < 0.05f && std::fabs(q[2]) < 0.05f && std::fabs(q[1]) > 0.01f)
                    Log("YawComp: comp+%X yaw quat (%.3f %.3f %.3f %.3f) yaw %.1f (rows %.1f)", o, q[0], q[1], q[2], q[3], 2.f * std::atan2(q[1], q[3]) * 57.29578f, rowyaw);
            }
            for (int o = 0; o + 12 <= 0x400; o += 4) {
                float q[3] = {}; if (!Copy(q, comp + o, 12)) break;
                if (std::fabs(q[0] - m[0]) < 1e-3f && std::fabs(q[1] - m[1]) < 1e-3f && std::fabs(q[2] - m[2]) < 1e-3f) Log("YawComp: comp+%X = fwd row", o);
            }
            for (int o = 0; o < 0x400; o += 4) { float y = 0; if (Copy(&y, comp + o, 4) && std::fabs(y) > 0.01f && std::fabs(y) < 6.3f && std::fabs(y * 57.29578f - rowyaw) < 0.3f) Log("YawComp: comp+%X = yaw radians %.3f", o, y); }
            break;
        }
    }
    g_ywAddr = 0;
    InterlockedExchange(&g_ywBusy, 0);
    return 0;
}
void YwArm(uint64_t seal) {
    if (g_ywLeft.load() <= 0 || !seal || InterlockedCompareExchange(&g_ywBusy, 1, 0) != 0) return;
    g_ywLeft.fetch_sub(1);
    g_ywAddr = seal + 0x140;
    HANDLE t = CreateThread(nullptr, 0, &YwThread, nullptr, 0, nullptr);
    if (t) CloseHandle(t);
    else { g_ywAddr = 0; InterlockedExchange(&g_ywBusy, 0); }
}
// pc #54959: [Spirit] SlotProbe=1 - for 3 s after the FormSlot0 apply, sample the player's first kind-0 slot (and the seal's kind-0 slot for
// contrast) every ~10 ms on a side thread: state [slot+18] (0 idle 1 requested 2/3/4 building 5 = no asset), +2F8 staged, +2F9 defer, +40 staged
// id, +20 cached id, +48 asset key (from 406668), +10 live resource, +328 visual handle; a line on every change. Plus 406668([G+58], id) with
// G = [+45B9E30] (the part/asset DB lookup 3FD610 uses at +3FE11F) for the seal id and the player's original kind-0 id: rax 0 => state 5, nothing loads.
std::atomic<int> g_spMode{0};
std::atomic<uint64_t> g_spSealSlot{0};
std::atomic<uint32_t> g_spOrigId{0};
volatile LONG g_spBusy = 0;
uint64_t SpLookup(uint32_t id, uint32_t* key0) {
    uint64_t g = 0, db = 0;
    *key0 = 0;
    const uintptr_t fn = GFn(Grva(0x406668), "spirit lookup 406668 (game address not found)");
    if (!fn || !Grva(kDataDbGlobal) || !Rd(GameAt(Grva(kDataDbGlobal)), g) || !g || !Rd(g + 0x58, db) || !db) return 0;
    uint64_t r = 0;
    __try {
        r = ((uint64_t(*)(uint64_t, uint32_t))fn)(db, id);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 1;
    }
    if (r) Rd(r + 0x3C, *key0);
    return r;
}
void SpLookupLog(const char* tag) {
    const uint32_t ids[2] = {g_fs0Id.load(), g_spOrigId.load()};
    for (int i = 0; i < 2; ++i) {
        if (!ids[i] || ids[i] == 0xFFFFFFFF) continue;
        uint32_t k = 0;
        const uint64_t r = SpLookup(ids[i], &k);
        Log("SlotProbe %s 406668(DB, %s id %X) = %llX%s key[+3C]=%X t=%.3f", tag, i ? "player orig" : "seal", ids[i], (unsigned long long)r,
            r == 0 ? " NULL -> state 5 (asset not in DB)" : r == 1 ? " (fault)" : "", k, Now());
    }
}
struct SpSnap { uint32_t st, v40, v20, v48; uint8_t f8, f9; uint64_t p10, p328; };
bool SpRead(uint64_t slot, SpSnap& s) {
    s = {};
    return slot && Rd(slot + 0x18, s.st) && Rd(slot + 0x40, s.v40) && Rd(slot + 0x20, s.v20) && Rd(slot + 0x48, s.v48) && Rd(slot + 0x2F8, s.f8) &&
           Rd(slot + 0x2F9, s.f9) && Rd(slot + 0x10, s.p10) && Rd(slot + 0x328, s.p328);
}
// SpThread helpers (split #163430)
static __forceinline void SpObjDump(const uint64_t (&slots)[2], const char* (&nm)[2]) {   // ally #55089: the player slot commits a new 40244A obj but the body stays human - dump both slot objects (player vs seal) to diff
    for (int i = 0; i < 2; ++i) {
        uint64_t o = 0;
        if (!slots[i] || !Rd(slots[i] + 0x10, o) || !o) { Log("SlotProbe OBJ %s [slot+10]=0", nm[i]); continue; }
        char h[0x40 * 3 + 4];
        for (uint64_t off = 0; off < 0x400; off += 0x40) {
            Hex(h, sizeof(h), o + off, 0x40);
            Log("SlotProbe OBJ %s %llX+%03llX %s", nm[i], (unsigned long long)o, (unsigned long long)off, h);
        }
    }
}
DWORD WINAPI SpThread(LPVOID) {
    const uint64_t slots[2] = {g_fs0FirstK0.load(), g_spSealSlot.load()};
    const char* nm[2] = {"PLAYER", "SEAL"};
    SpSnap last[2];
    bool have[2] = {false, false};
    int lines = 0;
    const double t0 = Now();
    Log("SlotProbe start player slot=%llX seal slot=%llX seal id=%X player orig id=%X t=%.3f", (unsigned long long)slots[0], (unsigned long long)slots[1],
        g_fs0Id.load(), g_spOrigId.load(), t0);
    SpLookupLog("start");
    int samples = 0, st5 = 0;
    while (Now() - t0 < 3.0) {
        for (int i = 0; i < 2; ++i) {
            SpSnap s;
            if (!SpRead(slots[i], s)) continue;
            if (i == 0) { ++samples; if (s.st == 5) ++st5; }
            if (!have[i] || memcmp(&s, &last[i], sizeof(s)) != 0) {
                if (++lines <= 250)
                    Log("SlotProbe %s slot=%llX state[+18]=%u +2F8=%u +2F9=%u +40=%X +20=%X +48=%X +10=%llX +328=%llX dt=%.3f", nm[i], (unsigned long long)slots[i],
                        s.st, s.f8, s.f9, s.v40, s.v20, s.v48, (unsigned long long)s.p10, (unsigned long long)s.p328, Now() - t0);
                last[i] = s;
                have[i] = true;
            }
        }
        Sleep(10);
    }
    SpLookupLog("end");
    {
        SpObjDump(slots, nm);
    }
    Log("SlotProbe done: %d player samples, %d in state 5, final player state=%u +40=%X +10=%llX lines=%d", samples, st5, last[0].st, last[0].v40,
        (unsigned long long)last[0].p10, lines);
    InterlockedExchange(&g_spBusy, 0);
    return 0;
}
void SpArm() {
    if (!g_spMode.load() || InterlockedCompareExchange(&g_spBusy, 1, 0) != 0) return;
    HANDLE t = CreateThread(nullptr, 0, &SpThread, nullptr, 0, nullptr);
    if (t) CloseHandle(t);
    else InterlockedExchange(&g_spBusy, 0);
}
// HkPpF3D78 helpers (split #164821)
static __forceinline void HfCapture(const uint64_t slot, const uint32_t id, const uint64_t chr, const int m, const bool leftAgain) {  // human #61869: forms OFF = no capture
    if (leftAgain) {
        g_fs0CapLeftT = g_fkLeftT;
        g_fs0CapChr.store(chr);
    }
    g_fs0Id.store(id);
    g_spSealSlot.store(slot);
    g_fs0CapT = Now();
    g_fs0Active.store(1);
    Log("FormSlot0 CAPTURE seal chr=%llX kind-0 id=%X mode=%d (player slots known %ld, first kind-0 %llX) t=%.3f", (unsigned long long)chr, id, m,
        g_fs0N, (unsigned long long)g_fs0FirstK0.load(), g_fs0CapT);
}
static __forceinline void HfSwapLog(uint32_t& id, const uint32_t nid, const uint32_t to, const uint64_t slot, const uint32_t kind, const int m) {
    InterlockedIncrement(nid == to ? &g_fs0Swaps : &g_fs0Clears);
    if (InterlockedIncrement(&g_fs0Lines) <= 300)
        Log("FormSlot0 player slot=%llX kind=%X id %X -> %X (mode %d) t=%.3f", (unsigned long long)slot, kind, id, nid, m, Now());
    id = nid;
}
uint64_t HkPpF3D78(uint64_t slot, uint32_t id, uint64_t chr, uint64_t r9) {
    if (g_swMode.load() && id != 0xFFFFFFFF && chr) {
        static bool bootArmed = false;
        uint32_t kind = 0xFFFFFFFF, key = 0;
        Rd(slot, kind);
        Rd(chr, key);
        if (!bootArmed && kind == 0 && (key >> 4) == 0x64) { bootArmed = true; SwArm(slot, "boot"); }
    }
    if (g_ppOn.load()) PpLogF3(slot, id, chr, r9, (uint64_t)_ReturnAddress());
    if (const int m = g_fs0Mode.load(); m && chr) {
        uint32_t kind = 0xFFFFFFFF;
        Rd(slot, kind);
        // human #58838: a dead seal's chr address is reused by other actors (A9F39 2.6 s after a 30744 ghost exit) - only a capture
        // right after a seal spawn hit is a core use (every real capture lands <0.1 s after it); a stale one hid+locked the player 25 s
        const bool fresh = g_fkSealT >= 0 && Now() - g_fkSealT < g_fs0FreshSec.load();
        if (fresh && (chr == g_fkSealChr.load() || chr == g_fkAppSeal.load())) {
            // ally #57758: a fresh LEFT spawn hit on a reused chr address is a new use - capture it again (once per spawn hit)
            const bool leftAgain = chr == g_fkLeftChr.load() && g_fkLeftT > g_fs0CapLeftT;
            if (ScOn() && kind == 0 && id != 0xFFFFFFFF && ((chr != g_fs0DoneChr.load() && g_fs0CapChr.exchange(chr) != chr) || leftAgain)) {
                HfCapture(slot, id, chr, m, leftAgain);
            }
        } else if (chr == FkPlayer()) {
            Fs0Note(slot, kind, chr);
            if (const uint32_t to = g_fs0Id.load(); to && g_fs0Active.load() && m != 9) {  // 9 = capture only (pc2 FormHide control: no player swap)
                uint32_t nid = id;
                if (kind == 0 && slot == g_fs0FirstK0.load()) {
                    nid = to;
                    if (id != to && id != 0xFFFFFFFF) g_spOrigId.store(id);
                }
                else if (m == 2 && (kind <= 3 || kind == 0xD || kind == 0xE)) nid = 0xFFFFFFFF;
                if (nid != id) {
                    HfSwapLog(id, nid, to, slot, kind, m);
                }
            }
        }
    }
    return ((uint64_t(*)(uint64_t, uint32_t, uint64_t, uint64_t))g_ppF3Orig)(slot, id, chr, r9);
}
uint64_t HkPp2C4450(uint64_t chr, uint32_t kind, uint32_t st, uint64_t r9) {
    if (g_ppOn.load()) {
        const LONG n = InterlockedIncrement(&g_ppC4Hits);
        if (InterlockedIncrement(&g_ppLines) <= 4000) {
            const uint64_t pl = FkPlayer();
            uint32_t key = 0, c20 = 0, c1fc = 0;
            Rd(chr, key);
            Rd(chr + 0x20, c20);
            Rd(chr + 0x1FC, c1fc);
            void* bt[8] = {};
            const USHORT nb = RtlCaptureStackBackTrace(1, 8, bt, nullptr);
            char st2[160];
            int o = 0;
            st2[0] = 0;
            for (USHORT k = 0; k < nb && o < 140; ++k) {
                const uint64_t a = (uint64_t)bt[k];
                if (a >= g_base && a < g_base + 0x8000000) o += sprintf_s(st2 + o, sizeof(st2) - o, " +%llX", (unsigned long long)(a - g_base));
            }
            Log("PartProbe 2C4450 #%ld stack:%s", n, st2);
            Log("PartProbe 2C4450 #%ld site=+%llX who=%s chr=%llX chrId=%X kind(edx)=%X r8d=%X [chr+20]=%X [chr+1FC]=%X%s t=%.3f", n,
                (unsigned long long)((uint64_t)_ReturnAddress() - g_base - 5), PpWho(chr, pl), (unsigned long long)chr, key >> 4, kind, st, c20, c1fc,
                c1fc == kind ? " (skip: same)" : "", Now());
        }
    }
    return ((uint64_t(*)(uint64_t, uint32_t, uint32_t, uint64_t))g_ppC4Orig)(chr, kind, st, r9);
}
// #anybuild: no fixed call-site list. Both callees by pattern (Grva F3D78 / 2C4450); every direct `call <callee>` in the executable
// sections is a probe site (each one byte-checked: E8 + rel32 landing exactly on the callee). On v2.02 this finds exactly the former
// lists (F3D78: 10 sites, +F38AE among them = the FormKey part-47 hook, skipped here; 2C4450: 8), on 3.00.01 / 3.00.02 11 and 8.
static int PpCallSites(uint64_t target, uint8_t** out, int cap) {
    const auto* dos = (const IMAGE_DOS_HEADER*)g_img.base;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(g_img.base + dos->e_lfanew);
    const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    int n = 0;
    __try {
        for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
            if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE) || sec->Misc.VirtualSize < 5) continue;
            const uint8_t* lo = (const uint8_t*)(g_img.base + sec->VirtualAddress);
            const uint8_t* hi = lo + sec->Misc.VirtualSize;
            for (const uint8_t* p = lo; p + 5 <= hi;) {
                const uint8_t* f = (const uint8_t*)memchr(p, 0xE8, (size_t)(hi - p) - 4);
                if (!f) break;
                int32_t rel = 0;
                memcpy(&rel, f + 1, 4);
                DWORD64 ib = 0;
                if ((uint64_t)(f + 5) + (int64_t)rel == target && RtlLookupFunctionEntry((DWORD64)f, &ib, nullptr)) {  // inside a .pdata function
                    if (n >= cap) return -1;  // more callers than any known build: not the function we know
                    out[n++] = const_cast<uint8_t*>(f);
                }
                p = f + 1;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return n;
}
void PartProbeInstall() {
    static std::atomic<int> done{0};
    if (done.exchange(1)) return;
    if (!g_base) g_base = g_img.base;
    const uint64_t f3 = GameAt(Grva(0xF3D78)), c4 = GameAt(Grva(0x2C4450)), part47 = GameAt(Grva(0xF38AE));
    if (!f3 || !c4) {
        Log("PartProbe: F3D78 / 2C4450 not found on this build - off");
        PSkip_Off("BossRematch", "PartProbe (F3D78 / 2C4450 not found)", "PartProbe");
        return;
    }
    uint8_t* sF3[24] = {};
    uint8_t* sC4[24] = {};
    const int kF3 = PpCallSites(f3, sF3, 24), kC4 = PpCallSites(c4, sC4, 24);
    if (kF3 <= 0 || kC4 <= 0) {
        Log("PartProbe: call sites of F3D78 / 2C4450 not found (%d / %d) - off", kF3, kC4);
        PSkip_Off("BossRematch", "PartProbe (call sites)", "PartProbe");
        return;
    }
    int nf = 0, nc = 0, tf = 0;
    auto one = [&](uint8_t* p, void* fn, void** orig, const char* name) {
        const char* w = nullptr;
        void* o = nullptr;
        if (!InstallCallRetargetAt(p, name, fn, &o, &w)) { Log("PartProbe: +%llX failed: %s", (unsigned long long)((uint64_t)p - g_base), w ? w : "?"); return false; }
        *orig = o;
        return true;
    };
    for (int i = 0; i < kF3; ++i)
        if ((uint64_t)sF3[i] != part47) { ++tf; nf += one(sF3[i], (void*)&HkPpF3D78, &g_ppF3Orig, "call:PartProbeF3D78"); }  // +F38AE = HkPart47 (FormKey)
    for (int i = 0; i < kC4; ++i) nc += one(sC4[i], (void*)&HkPp2C4450, &g_ppC4Orig, "call:PartProbe2C4450");
    Log("PartProbe: F3D78 hooked on %d/%d sites (+F38AE via FormKey part-47 hook), 2C4450 on %d/%d callers", nf, tf, nc, kC4);
}
uint64_t HkPart47(uint64_t part, uint32_t id, uint64_t chr, uint64_t r9) {
    if (g_ppOn.load()) PpLogF3(part, id, chr, r9, (uint64_t)_ReturnAddress());
    const uint32_t in = id;
    if (g_fkOn.load()) {
        const uint64_t pl = FkPlayer();
        const LONG n = InterlockedIncrement(&g_fkPartHits);
        const uint64_t schr = g_fkMSchr.load();
        const bool armed = g_fkMVal != 0;
        const uint32_t sb = FkSealBody(schr);
        if (armed && g_fkPartMode.load() && chr && chr == pl && sb && sb != 0xFFFFFFFF && id != 0xFFFFFFFF && id != sb) {
            id = sb;
            InterlockedIncrement(&g_fkPartSwaps);
        }
        static uint32_t lastIn = 0xFFFFFFFE;
        if (n <= 40 || in != lastIn || id != in) {
            uint32_t cached = 0;
            Rd(part + 0x20, cached);
            Log("FormKey PART47 #%ld part=%llX chr=%llX player=%d id=%X%s%X cached[part+20]=%X armed=%d FormPart=%d F26C4(player)=%X F26C4(seal)=%X sealBody[[schr+E8]+248]=%X schr=%llX t=%.3f",
                n, (unsigned long long)part, (unsigned long long)chr, chr && chr == pl, in, id != in ? " -> REPLACED " : " kept ", id, cached, armed,
                g_fkPartMode.load(), FkBodyId(pl), FkBodyId(schr), sb, (unsigned long long)schr, Now());
            lastIn = in;
        }
    }
    return ((uint64_t(*)(uint64_t, uint32_t, uint64_t, uint64_t))g_fkPartOrig)(part, id, chr, r9);
}
bool FkRebuildParts(uint64_t chr) {
    const uintptr_t fn = GFn(Grva(0xF3478), "form part rebuild F3478 (game address not found)");
    if (!fn) return false;
    __try {
        ((void (*)(uint64_t, uint64_t))fn)(chr + ActorHiOff(0x9F0), 0);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
void Fs0Reload(uint64_t pchr, const char* why) {  // the game's reload trigger on every player slot, then one parts rebuild
    const LONG n = g_fs0N < 64 ? g_fs0N : 64;
    const uint32_t m1 = 0xFFFFFFFF;
    int w = 0;
    for (LONG i = 0; i < n; ++i)
        if (WrBytes(g_fs0Slot[i] + 0x20, &m1, 4)) ++w;
    const LONG s0 = g_fs0Swaps, c0 = g_fs0Clears;
    const bool ok = FkRebuildParts(pchr);
    Log("FormSlot0 %s: cached[slot+20]=-1 on %d/%ld slots, rebuild F3478(chr+9F0,0) ok=%d swaps %ld -> %ld clears %ld -> %ld t=%.3f", why, w, n, ok, s0,
        g_fs0Swaps, c0, g_fs0Clears, Now());
    FkAppearLog(why, pchr);
}
// pc #54948: [Spirit] FormApply - after the FormSlot0 swap + rebuild, run the chr-level part apply 2C4450(obj, 0, -1) the way 902C00 applies
// the seal yokai's own part object (902E40: rcx = [slot+10] = part object made by 902C00 from the slot, edx = 2C68B4 kind (0 for 40244A),
// r8d = -1). 2C4450 skips when [obj+1FC] == kind (except chr ids 83DB1 / 909C3), so [obj+1FC] is set to -1 first. FormApply=1: target = the
// player's first kind-0 slot object [slot+10] (player chr if that is null); 2: target = the player chr. Two tries: 0.1 s and 1.0 s after the
// rebuild. Logs the slot state, target id ([obj]>>4), +1FC before/after and [slot+10] after.
std::atomic<int> g_faMode{0};
std::atomic<int> g_foxMode{0};  // ally #55149 FormObjFix
std::atomic<int> g_fzsMode{0};  // pc #55150 FormZeroSlot
bool FaCall(uint64_t obj) {
    const uintptr_t fn = GFn(Grva(0x2C4450), "form apply call 2C4450 (game address not found)");
    if (!fn) return false;
    __try {
        ((void (*)(uint64_t, uint32_t, uint32_t))fn)(obj, 0, 0xFFFFFFFFu);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
void FaApply(uint64_t pchr, int round) {
    const uint64_t slot = g_fs0FirstK0.load();
    uint64_t obj = 0;
    uint32_t st = 0, v40 = 0, v20 = 0;
    if (slot) { Rd(slot + 0x10, obj); Rd(slot + 0x18, st); Rd(slot + 0x40, v40); Rd(slot + 0x20, v20); }
    const int m = g_faMode.load();
    const uint64_t tgt = m == 2 || !obj ? pchr : obj;
    uint32_t key = 0, k1fc = 0, a1fc = 0;
    Rd(tgt, key);
    Rd(tgt + 0x1FC, k1fc);
    const bool w = WrU32(tgt + 0x1FC, 0xFFFFFFFFu);
    const bool ok = FaCall(tgt);
    Rd(tgt + 0x1FC, a1fc);
    uint64_t obj2 = 0;
    if (slot) Rd(slot + 0x10, obj2);
    Log("FormApply #%d mode=%d slot=%llX state[+18]=%u +40=%X +20=%X obj[+10]=%llX -> target=%llX (%s) id[t]>>4=%X +1FC %X -> -1 (w%d) -> call 2C4450(t,0,-1) ok=%d +1FC after=%X obj after=%llX t=%.3f",
        round, m, (unsigned long long)slot, st, v40, v20, (unsigned long long)obj, (unsigned long long)tgt, tgt == pchr ? "player chr" : "slot obj", key >> 4,
        k1fc, w, ok, a1fc, (unsigned long long)obj2, Now());
}
// pc #55034: [Spirit] FormCommit=1 - the seal yokai's kind-0 slot is committed by the per-frame appearance tick 3FD37C(chr, dl force, r8b)
// -> 3FD3E8(chr+9F0) -> 3FD610(slot) state machine (yokai stack +3FD482 <- +3FD3E2 <- +F2D07). The player's staged slot never gets there
// (pc2 #55031: 0 writes to +2F8 in 4 s). F2D02 is gated by chr+106 / [chr+AB84]==-1 / chr+886 / chr+A02 / chr+B313. FormCommit: (a) all 20
// 3FD37C call sites are retargeted to log the chr walk (first 80 distinct chrs + every player call, site, dl, r8b); (b) for ~1 s after the
// FormSlot0 kick, call 3FD37C(player, 1, 0) once per game frame and log the first kind-0 slot [+18]/+2F8/+2F9/+40/+20/+10/+328 before/after.
std::atomic<int> g_fcMode{0};
void* g_fcOrig = nullptr;
volatile LONG g_fcLines = 0, g_fcPlayerCalls = 0, g_fcCalls = 0, g_fcDistinct = 0;
uint64_t g_fcSeen[80] = {};
std::atomic<int> g_fcWindow{0};
void FcGate(const char* tag, uint64_t c) {
    uint8_t b106 = 0, b886 = 0, bA02 = 0, bB313 = 0, b9D4 = 0, b109 = 0, bA03 = 0;
    uint32_t ab84 = 0, key = 0;
    float f8e4 = 0;
    Rd(c, key); Rd(c + 0x106, b106); Rd(c + ActorHiOff(0xAB84), ab84); Rd(c + ActorHiOff(0x886), b886); Rd(c + ActorHiOff(0xA02), bA02); Rd(c + ActorHiOff(0xB313), bB313);
    Rd(c + Actor9D4Off(), b9D4); Rd(c + 0x109, b109); Rd(c + ActorHiOff(0xA03), bA03); Rd(c + Actor8E4Off(), f8e4);
    Log("FormCommit gate %s chr=%llX id=%X F2D02 gate: +106=%u +AB84=%X +886=%u +A02=%u +B313=%u (all 0/-1 -> F2D02 skipped) +9D4(dl)=%u 3FD37C: +109=%u +8E4=%.3f +A03=%u",
        tag, (unsigned long long)c, key >> 4, b106, ab84, b886, bA02, bB313, b9D4, b109, f8e4, bA03);
}
uint64_t HkFc3FD37C(uint64_t chr, uint64_t dl, uint64_t r8, uint64_t r9) {
    const uint64_t site = (uint64_t)_ReturnAddress() - g_base - 5;
    InterlockedIncrement(&g_fcCalls);
    const uint64_t pl = FkPlayer();
    const bool isPl = chr && chr == pl;
    bool fresh = false;
    if (!isPl && g_fcDistinct < 80) {
        bool seen = false;
        const LONG n = g_fcDistinct;
        for (LONG i = 0; i < n; ++i) if (g_fcSeen[i] == chr) { seen = true; break; }
        if (!seen) { const LONG k = InterlockedIncrement(&g_fcDistinct) - 1; if (k < 80) { g_fcSeen[k] = chr; fresh = true; } }
    }
    if (isPl) InterlockedIncrement(&g_fcPlayerCalls);
    const bool sealish = chr && (chr == g_fkSealChr.load() || chr == g_fkAppSeal.load() || chr == g_fs0CapChr.load());
    if ((fresh || (isPl && (g_fcPlayerCalls <= 20 || g_fcWindow.load())) || sealish) && InterlockedIncrement(&g_fcLines) <= 600) {
        uint32_t key = 0;
        Rd(chr, key);
        Log("FormCommit walk site=+%llX chr=%llX id=%X %s dl=%u r8b=%u calls=%ld playerCalls=%ld t=%.3f", (unsigned long long)site, (unsigned long long)chr,
            key >> 4, isPl ? "PLAYER" : sealish ? "SEAL" : "other", (unsigned)(dl & 0xFF), (unsigned)(r8 & 0xFF), g_fcCalls, g_fcPlayerCalls, Now());
    }
    return ((uint64_t(*)(uint64_t, uint64_t, uint64_t, uint64_t))g_fcOrig)(chr, dl, r8, r9);
}
void FormCommitInstall() {
    static std::atomic<int> done{0};
    if (done.exchange(1)) return;
    if (!g_base) g_base = g_img.base;
    static const uint32_t kS[] = {0xF2D02, 0x2BD04B, 0x3FC663, 0x485A70, 0x60370B, 0x603782, 0x66AB6A, 0x10C46A5, 0x10C4712, 0x1C0A659,
                                  0x1C0F6D2, 0x1F5D682, 0x200388B, 0x2052E9F, 0x208B0E1, 0x238C945, 0x239441B, 0x23947B1, 0x23C419E, 0x23C41FC};
    int n = 0;
    char skipped[256];
    int o = 0;
    skipped[0] = 0;
    for (uint32_t rva : kS) {
        uint8_t* p = (uint8_t*)(GameAt(Grva(rva)));
        uint8_t b[5] = {};
        int32_t rel = 0;
        if (Copy(b, (uint64_t)p, 5)) memcpy(&rel, b + 1, 4);
        if (b[0] != 0xE8 || (uint64_t)(p + 5 + rel) != GameAt(Grva(kAppearanceTickFn))) { if (o < 230) o += sprintf_s(skipped + o, sizeof(skipped) - o, " +%X(%02X)", rva, b[0]); continue; }
        const char* w = nullptr;
        void* orig = nullptr;
        if (!InstallCallRetargetAt(p, "call:FormCommit3FD37C", (void*)&HkFc3FD37C, &orig, &w)) { Log("FormCommit: +%X failed: %s", rva, w ? w : "?"); continue; }
        g_fcOrig = orig;
        ++n;
    }
    Log("FormCommit: 3FD37C hooked on %d/20 call sites; not a direct call:%s", n, o ? skipped : " none");
    if (o) PSkip_Off("BossRematch", "FormCommit (3FD37C call guard, some sites)", "FormCommit");  // #163749
}
struct FcSnap { uint32_t st, v40, v20; uint8_t f8, f9; uint64_t p10, p328; };
void FcRead(uint64_t s, FcSnap& x) {
    x = {};
    if (!s) return;
    Rd(s + 0x18, x.st); Rd(s + 0x40, x.v40); Rd(s + 0x20, x.v20); Rd(s + 0x2F8, x.f8); Rd(s + 0x2F9, x.f9); Rd(s + 0x10, x.p10); Rd(s + 0x328, x.p328);
}
bool FcCall(uint64_t chr) {
    const uintptr_t fn = GFn(Grva(kAppearanceTickFn), "form create call 3FD37C (game address not found)");
    if (!fn) return false;
    __try {
        ((uint64_t(*)(uint64_t, uint64_t, uint64_t))fn)(chr, 1, 0);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
void FcTick(uint64_t pchr, double dt) {  // game thread, inside the kick window
    static int frames = 0, faults = 0;
    static uint64_t lastCap = 0;
    const uint64_t cap = g_fs0CapChr.load();
    if (cap != lastCap) {
        lastCap = cap; frames = 0; faults = 0;
        FcGate("player", pchr);
        if (cap) FcGate("seal", cap);
    }
    if (dt < 0.35 || dt > 1.35 || frames >= 120) {
        if (g_fcWindow.load() && dt > 1.35) {
            g_fcWindow.store(0);
            FcSnap a;
            FcRead(g_fs0FirstK0.load(), a);
            Log("FormCommit done: %d forced 3FD37C(player,1,0) calls, %d faults, player calls through the 20 sites so far %ld; final slot state[+18]=%u +2F8=%u +2F9=%u +40=%X +20=%X +10=%llX +328=%llX t=%.3f",
                frames, faults, g_fcPlayerCalls, a.st, a.f8, a.f9, a.v40, a.v20, (unsigned long long)a.p10, (unsigned long long)a.p328, Now());
        }
        return;
    }
    g_fcWindow.store(1);
    const uint64_t s = g_fs0FirstK0.load();
    FcSnap b, a;
    FcRead(s, b);
    const bool ok = FcCall(pchr);
    if (!ok) ++faults;
    FcRead(s, a);
    ++frames;
    if (frames <= 8 || memcmp(&a, &b, sizeof(a)) != 0 || !ok)
        Log("FormCommit #%d 3FD37C(player,1,0) ok=%d slot=%llX state %u->%u +2F8 %u->%u +2F9 %u->%u +40 %X->%X +20 %X->%X +10 %llX->%llX +328 %llX->%llX dt=%.3f", frames, ok,
            (unsigned long long)s, b.st, a.st, b.f8, a.f8, b.f9, a.f9, b.v40, a.v40, b.v20, a.v20, (unsigned long long)b.p10, (unsigned long long)a.p10,
            (unsigned long long)b.p328, (unsigned long long)a.p328, dt);
}
// pc #55111: [Spirit] FormAttach=1 - FormCommit showed the forced 3FD37C(player,1,0) commits the staged slot through the state-0 fast path only
// (+20=40244A, new [slot+10], state stays 0), so 903088 (state 1: mesh create/attach, +3FE010) and 2C5FBC (state 2, +3FDE7C) never run for the
// player. FormAttach: for dt 0.35..2.5 s after capture call 3FD37C(player,1,0) once per frame; once the slot holds the seal id (+20) with no
// stage pending, copy the seal slot's load request [+60..+7F] ({id,+68,+70,+78}, what state 1 hands 3FE9D0 / 903088) into the player slot and set
// state [+18]=1, so the next ticks take the slow path 1 -> 2 -> 3 -> 4. Logs every player slot change and the 903088 / 2C5FBC calls in the window.
std::atomic<int> g_fatMode{0};
std::atomic<int> g_fatWin{0};
void* g_fat903Orig = nullptr;
void* g_fat2C5Orig = nullptr;
volatile LONG g_fatLines = 0;
uint64_t HkFat903088(uint64_t slot, uint64_t rdx, uint64_t r8, uint64_t r9, uint64_t a5) {
    const bool pl = slot && slot == g_fs0FirstK0.load();
    if ((pl || g_fatWin.load()) && InterlockedIncrement(&g_fatLines) <= 200) {
        uint32_t rid = 0;
        Rd(r9, rid);
        Log("FormAttach 903088 slot=%llX%s rdx=%llX chr(r8)=%llX req.id=%X t=%.3f", (unsigned long long)slot, pl ? " PLAYER" : "", (unsigned long long)rdx,
            (unsigned long long)r8, rid, Now());
    }
    // pc #55177 FormAttach=2/3/4 (on b75c4d66): probe the 903088 inputs for player vs seal (406668 entry kind e[+4], chr+560 appearance blk),
    // =2 zero player [slot+10] before 903088 so it must create, =4 hand 903088 the seal chr (seal chr+560 blk) for the player slot,
    // =3 after 903088 point player [slot+10] at the seal slot's obj (borrow seal obj).
    const int fm = g_fatMode.load();
    const uint64_t sc = g_fs0CapChr.load();
    if ((pl || (sc && r8 == sc)) && InterlockedIncrement(&g_fatLines) <= 200) {
        uint32_t rid = 0, ek = 0, ekind = 0;
        Rd(r9, rid);
        const uint64_t e = SpLookup(rid, &ek);
        if (e > 1) Rd(e + 4, ekind);
        uint64_t b560 = 0, p10 = 0;
        Rd(r8 + 0x560, b560);
        Rd(slot + 0x10, p10);
        Log("FormAttach probe %s slot=%llX chr=%llX [chr+560]=%llX 406668(%X)=%llX e[+4]=%X key[+3C]=%X +10=%llX mode=%d t=%.3f", pl ? "PLAYER" : "SEAL",
            (unsigned long long)slot, (unsigned long long)r8, (unsigned long long)b560, rid, (unsigned long long)e, ekind, ek, (unsigned long long)p10, fm, Now());
    }
    if (pl && fm == 2) {
        const bool ok = [&] { const uint64_t z = 0; return WrBytes(slot + 0x10, &z, 8); }();
        Log("FormAttach=2 player [slot+10] zeroed before 903088 ok=%d", ok);
    }
    if (pl && fm == 4 && sc) {
        Log("FormAttach=4 903088 player slot gets seal chr %llX instead of %llX", (unsigned long long)sc, (unsigned long long)r8);
        r8 = sc;
    }
    const uint64_t r = ((uint64_t(*)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t))g_fat903Orig)(slot, rdx, r8, r9, a5);
    if (pl && fm == 3) {
        uint64_t so = 0;
        const uint64_t ss = g_spSealSlot.load();
        if (ss) Rd(ss + 0x10, so);
        const bool ok = so && WrBytes(slot + 0x10, &so, 8);
        Log("FormAttach=3 player [slot+10] -> seal obj %llX ok=%d", (unsigned long long)so, ok);
    }
    if ((pl || (sc && r8 == sc)) && InterlockedIncrement(&g_fatLines) <= 200) {
        uint64_t p10 = 0;
        uint32_t st = 0;
        Rd(slot + 0x10, p10);
        Rd(slot + 0x18, st);
        Log("FormAttach 903088 %s returned %llX -> +10=%llX state=%u t=%.3f", pl ? "PLAYER" : "SEAL", (unsigned long long)r, (unsigned long long)p10, st, Now());
    }
    return r;
}
uint64_t HkFat2C5FBC(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f) {
    if (g_fatWin.load() && InterlockedIncrement(&g_fatLines) <= 200)
        Log("FormAttach 2C5FBC (state 2) rcx=%llX rdx=%llX r8=%llX r9=%llX t=%.3f", (unsigned long long)a, (unsigned long long)b, (unsigned long long)c,
            (unsigned long long)d, Now());
    return ((uint64_t(*)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t))g_fat2C5Orig)(a, b, c, d, e, f);
}
void FormAttachInstall() {
    static std::atomic<int> done{0};
    if (done.exchange(1)) return;
    if (!g_base) g_base = g_img.base;
    auto one = [&](uint32_t rva, uint32_t tgt, void* fn, void** orig, const char* name) {
        const uint32_t r = Grva(rva), t = Grva(tgt);
        if (!r || !t) {
            Log("FormAttach: +%X/%X unresolved - skipped", rva, tgt);
            char f[64]; snprintf(f, sizeof f, "FormAttach (unresolved +%X)", rva); PSkip_Off("BossRematch", f, "FormAttach");  // #163749
            return false;
        }
        uint8_t* p = (uint8_t*)(g_base + r);
        uint8_t b[5] = {};
        int32_t rel = 0;
        if (Copy(b, (uint64_t)p, 5)) memcpy(&rel, b + 1, 4);
        if (b[0] != 0xE8 || (uint64_t)(p + 5 + rel) != g_base + t) {
            Log("FormAttach: +%X is not 'call %X' - skipped", r, t);
            char f[64]; snprintf(f, sizeof f, "FormAttach (call guard +%X)", rva); PSkip_Off("BossRematch", f, "FormAttach");  // #163749
            return false;
        }
        const char* w = nullptr;
        if (!InstallCallRetargetAt(p, name, fn, orig, &w)) { Log("FormAttach: +%X failed: %s", r, w ? w : "?"); return false; }
        return true;
    };
    const bool a = one(0x3FE010, 0x903088, (void*)&HkFat903088, &g_fat903Orig, "call:FormAttach903088");
    const bool b = one(0x3FDE7C, 0x2C5FBC, (void*)&HkFat2C5FBC, &g_fat2C5Orig, "call:FormAttach2C5FBC");
    Log("FormAttach: hooks 903088@+3FE010=%d 2C5FBC@+3FDE7C=%d", a, b);
}
// FatTick helpers (split #163592)
static __forceinline void FatTickStateLog(const FcSnap& a, const int& frames, const double dt, FcSnap& last, bool& have) {
    if (!have || memcmp(&a, &last, sizeof(a)) != 0) {
        if (InterlockedIncrement(&g_fatLines) <= 200)
            Log("FormAttach tick #%d player slot state=%u +2F8=%u +2F9=%u +40=%X +20=%X +10=%llX +328=%llX dt=%.3f", frames, a.st, a.f8, a.f9, a.v40, a.v20,
                (unsigned long long)a.p10, (unsigned long long)a.p328, dt);
        last = a;
        have = true;
    }
}
void FatTick(uint64_t pchr, double dt) {  // game thread, inside the kick window
    static uint64_t lastCap = 0;
    static int frames = 0, faults = 0, forced = 0;
    static FcSnap last;
    static bool have = false;
    const uint64_t cap = g_fs0CapChr.load();
    const uint64_t s = g_fs0FirstK0.load(), ss = g_spSealSlot.load();
    if (cap != lastCap) { lastCap = cap; frames = faults = forced = 0; have = false; }
    if (dt < 0.35 || dt > 2.5 || frames >= 400) {
        if (g_fatWin.exchange(0) && dt > 2.5) {
            FcSnap a;
            FcRead(s, a);
            Log("FormAttach done: %d forced ticks, %d faults, state-1 forced=%d; final player slot state=%u +20=%X +40=%X +10=%llX +328=%llX t=%.3f", frames, faults,
                forced, a.st, a.v20, a.v40, (unsigned long long)a.p10, (unsigned long long)a.p328, Now());
        }
        return;
    }
    g_fatWin.store(1);
    if (!FcCall(pchr)) ++faults;
    ++frames;
    FcSnap a;
    FcRead(s, a);
    if (!forced && s && ss && a.v20 == g_fs0Id.load() && a.f8 == 0 && a.st == 0) {
        uint8_t mine[0x20] = {}, seal[0x20] = {};
        Copy(mine, s + 0x60, 0x20);
        const bool rs = Copy(seal, ss + 0x60, 0x20);
        uint32_t sst = 0;
        Rd(ss + 0x18, sst);
        const bool w1 = rs && WrBytes(s + 0x60, seal, 0x20);
        const bool w2 = w1 && WrU32(s + 0x18, 1);
        forced = 1;
        Log("FormAttach FORCE state 1: player slot %llX req[+60] was id=%X +68=%X +70=%llX +78=%X -> seal slot %llX (state %u) id=%X +68=%X +70=%llX +78=%X; copy=%d state=1 w=%d dt=%.3f",
            (unsigned long long)s, *(uint32_t*)mine, *(uint32_t*)(mine + 8), (unsigned long long)*(uint64_t*)(mine + 0x10), *(uint32_t*)(mine + 0x18),
            (unsigned long long)ss, sst, *(uint32_t*)seal, *(uint32_t*)(seal + 8), (unsigned long long)*(uint64_t*)(seal + 0x10), *(uint32_t*)(seal + 0x18), w1, w2, dt);
        FcRead(s, a);
    }
    FatTickStateLog(a, frames, dt, last, have);
}
// pc #55327 [Spirit] FormHide=1 - hide+puppet fallback step 1: 0.5 s after the FormSlot0 seal capture call the game's own SetHideModel A550E8(chr, 1)
// on the player (writes [chr+B440]=1; the part code 3FFFEC/40343C/406EDC and 8591B read that byte; Tenshin end 1AB4C5C uses it) and show it again
// with A550E8(chr, 0) 20 s later. Logs [chr+B440] before/after. 2 = also pin the seal chr position [+110] to the player's every frame while hidden.
std::atomic<int> g_fhMode{0};
// pc #55492: read-only end observation. Native LA end clears bit 1 of ext+188
// (Tenshin controller ext+178, flags +10); actor removal unlinks actor+E0 from the 16-bucket table.
std::atomic<int> g_fhUntilEnd{0};
struct FormHideEndWatch {
    uint64_t player = 0, seal = 0, actorGlobal = 0;
    bool active = false, laGuard = false, laSeen = false, sealSeen = false;
    double nextPoll = 0;
    const char* ended = nullptr;
};
FormHideEndWatch g_fhEnd;

bool FormHideCodeMatches(uint64_t rva, const uint8_t* want, size_t n) {
    uint8_t bytes[128] = {}; // shellWriter guard is 75 bytes (#56115: 64 made mode 4 never install)
    return n <= sizeof(bytes) && Copy(bytes, GameAt(Grva((uint32_t)rva)), n) && memcmp(bytes, want, n) == 0;
}
bool FormHideCodeMatchesMasked(uint64_t rva, const uint8_t* want, const uint8_t* mask, size_t n) {
    const uint32_t resolved = Grva((uint32_t)rva);
    uint8_t bytes[128] = {};
    if (!resolved || n > sizeof(bytes) || !Copy(bytes, g_base + resolved, n)) return false;
    for (size_t i = 0; i < n; ++i)
        if ((!mask || mask[i]) && bytes[i] != want[i]) return false;
    return true;
}
// Unknown is -1, never 'absent'. Only a complete, bounded walk can establish absence.
int FormHideSealPresent(uint64_t global, uint64_t seal) {
    uint64_t mgr = 0, buckets = 0;
    if (!global || !Rd(global, mgr) || !mgr || !Rd(mgr + 0xBA0, buckets) || !buckets) return -1;
    unsigned budget = 4096;
    for (unsigned i = 0; i < 16; ++i) {
        uint64_t node = 0, count = 0;
        if (!Rd(buckets + i * 16, node) || !Rd(buckets + i * 16 + 8, count) || count > budget) return -1;
        budget -= (unsigned)count;
        for (uint64_t n = 0; n < count; ++n) {
            if (!node) return -1;
            if (node == seal + 0xE0) return 1;  // no dereference of the borrowed seal actor
            if (!Rd(node, node)) return -1;
        }
        if (node) return -1;  // count/list mismatch or cycle; do not infer despawn
    }
    return 0;
}
// report #19 v2 (#66107): a form may only bind to an actor that was NOT alive when this soul core was pressed. Test C (#66091): DOWN uses
// 2/3 began on a C17E3 actor at the same address as use 1's. One rule for every core (#61094/#61123): at each press the whole actor
// table (same 16-bucket walk as FormHideSealPresent) is snapshot; any seal found in it is rejected. Resolved on its own (g_fhEnd.actorGlobal
// is only set once a form began with FormHideUntilEnd on).
static uint64_t ResolveActorTableGlobal() {
    const uint32_t r = Grva(0x2BF7E8);
    if (!r) return 0;
    // sub rsp,28; mov rdx,rcx; mov rcx,[rip+disp32]; test rcx,rcx; je +C; add rcx,0xB98; call +0x11
    static const uint8_t h0[] = {0x48,0x83,0xEC,0x28,0x48,0x8B,0xD1,0x48,0x8B,0x0D};
    static const uint8_t h1[] = {0x48,0x85,0xC9,0x74,0x0C,0x48,0x81,0xC1,0x98,0x0B,0,0,0xE8,0x11,0,0,0};
    uint8_t b[31] = {};
    if (!Copy(b, g_base + r, sizeof(b)) || memcmp(b, h0, sizeof(h0)) != 0 || memcmp(b + 14, h1, sizeof(h1)) != 0) return 0;
    int32_t rel = 0;
    memcpy(&rel, b + 10, 4);
    return g_base + r + 14 + (int64_t)rel;
}
uint64_t ActorTableGlobal() {
    static uint64_t g = 0; static bool tried = false;
    if (tried) return g;
    tried = true;
    g = ResolveActorTableGlobal();
    if (!g) PSkip_Off("BossRematch", "actor table lookup (2BF7E8 guard)", nullptr);  // #163749: seal presence checks read 'unknown'
    return g;
}
// TASK #148163 (pc2 FAIL #148163: all 194 fired entities read 'actor table 0' while still firing - the +0xBA0 table holds characters
// only). Fired projectile / effect entities are looked up in the game's object registry, the same table its own exists-check uses
// (lookup 1182160: key = qword [obj] (type nibble | sub<<4, id), 0x1000 buckets at [reg+0x10], node = obj+0xE0). 1 in, 0 gone, -1 unread.
uint64_t ObjRegGlobal() {
    static uint64_t g = 0; static bool tried = false;
    if (tried) return g;
    tried = true;
    static const uint8_t lookupHead[] = {0xC1,0xE2,0x04,0x44,0x8B,0xC9,0x41,0x83,0xE1,0x0F,0x44,0x89,0x44,0x24,0x24,0x44,0x0B,0xCA,
        0x44,0x89,0x4C,0x24,0x20,0x41,0x83,0xE1,0xF0,0x48,0x8B,0x4C,0x24,0x20,0x41,0xC1,0xE1,0x0C,0x45,0x0B,0xC8,0x43,0x8D,0x04,0xC9,
        0x41,0xC1,0xE9,0x10,0x8B,0xD0,0xC1,0xEA,0x0B,0x33,0xD0,0x48,0x8B,0x05};
    int32_t rel = 0;
    if (FormHideCodeMatches(0x1182160, lookupHead, sizeof(lookupHead)) && GrvaRel(0x1182199, 0x1182160) && GrvaRel(0x118219D, 0x1182160) &&
        Rd(GameAt(Grva(0x1182199)), rel))  // #anybuild: disp + next ip inside the byte-checked head (not a second, unrelated match) g = GameAt(Grva(0x118219D)) + rel;
    if (!g) PSkip_Off("BossRematch", "object registry lookup (1182160 guard)", nullptr);  // #163749
    return g;
}
int ObjRegPresent(uint64_t obj, uint64_t key) {  // never dereferences obj itself; the stored key also rejects a reused address
    const uint64_t gl = ObjRegGlobal(); uint64_t reg = 0, tbl = 0, node = 0;
    if (!obj || !key || !gl || !Rd(gl, reg) || !reg || !Rd(reg + 0x10, tbl) || !tbl) return -1;
    const uint32_t h = (((uint32_t)key & ~0xFu) << 12) | (uint32_t)(key >> 32), e = h * 9u;
    const uint32_t b = (((e >> 11) ^ e) + (h >> 16)) & 0xFFFu;
    if (!Rd(tbl + (uint64_t)b * 16, node)) return -1;
    for (unsigned s = 0; node; ++s) {
        if (s > 512) return -1;
        if (node == obj + 0xE0) { uint64_t k = 0; return Rd(node - 0xE0, k) ? (k == key ? 1 : 0) : -1; }
        if (!Rd(node, node)) return -1;
    }
    return 0;
}
struct PressSnap { std::vector<uint64_t> nodes; double t = -100; bool ok = false; uint64_t player = 0; float groundY = 0; };
PressSnap g_pressSnap;
double PressSnapT() { return g_pressSnap.t; }  // #136367
void SealExitReplayPressReset();
bool PressSnapTake(double now) {  // false = table unreadable (then nothing is rejected by it; the other guards still apply)
    SealExitReplayPressReset();
    g_pressSnap.nodes.clear(); g_pressSnap.t = now; g_pressSnap.ok = false;
    g_pressSnap.player = 0;
    const uint64_t player = FkPlayer(); float pos[4] = {};
    if (player && Copy(pos, player + 0x110, sizeof(pos)) && std::isfinite(pos[1])) {
        g_pressSnap.player = player; g_pressSnap.groundY = pos[1];
    }
    uint64_t mgr = 0, buckets = 0; const uint64_t global = ActorTableGlobal();
    if (!global || !Rd(global, mgr) || !mgr || !Rd(mgr + 0xBA0, buckets) || !buckets) return false;
    unsigned budget = 4096;
    for (unsigned i = 0; i < 16; ++i) {
        uint64_t node = 0, count = 0;
        if (!Rd(buckets + i * 16, node) || !Rd(buckets + i * 16 + 8, count) || count > budget) return false;
        budget -= (unsigned)count;
        for (uint64_t n = 0; n < count; ++n) {
            if (!node) return false;
            g_pressSnap.nodes.push_back(node);
            if (!Rd(node, node)) return false;
        }
    }
    std::sort(g_pressSnap.nodes.begin(), g_pressSnap.nodes.end());
    g_pressSnap.ok = true;
    return true;
}
bool AliveAtPress(uint64_t chr) {  // chr was in the actor table when the current press was snapshot
    return chr && g_pressSnap.ok && std::binary_search(g_pressSnap.nodes.begin(), g_pressSnap.nodes.end(), chr + 0xE0);
}
void FormHideEndBegin(uint64_t player, uint64_t seal) {
    g_fhEnd = {};
    if (!g_fhUntilEnd.load()) return;
    g_fhEnd.player = player;
    g_fhEnd.seal = seal;
    g_fhEnd.active = true;
    static const uint8_t endHead[] = {0x48,0x8B,0xC4,0x48,0x89,0x58,0x08,0x48,0x89,0x70,0x10,0x57,0x48,0x81,0xEC,0xC0,0,0,0,0x80,0x61,0x10,0xFD};
    static const uint8_t beginBit[] = {0x24,0xEF,0x33,0xD2,0x0C,0x02,0x88,0x41,0x10};
    g_fhEnd.laGuard = FormHideCodeMatches(0x1AB4C5C, endHead, sizeof(endHead)) && FormHideCodeMatches(0x843040, beginBit, sizeof(beginBit));
    // Verify the removal wrapper including its RIP-relative manager load (disp32 masked), bucket offset and unlink-call target.
    g_fhEnd.actorGlobal = ResolveActorTableGlobal();
    static bool laNoted = false, atNoted = false;  // #163749: once per process (runs at every form start)
    if (!g_fhEnd.laGuard && !laNoted) { laNoted = true; PSkip_Off("BossRematch", "FormHideUntilEnd LA guard (1AB4C5C/843040)", "FormHideUntilEnd"); }
    if (!g_fhEnd.actorGlobal && !atNoted) { atNoted = true; PSkip_Off("BossRematch", "FormHideUntilEnd actor table guard (2BF7E8)", "FormHideUntilEnd"); }
    Log("FormHideUntilEnd begin player=%llX seal=%llX LAguard=%d actorTableGuard=%d (unobserved signals fall back to 20s)",
        (unsigned long long)player, (unsigned long long)seal, g_fhEnd.laGuard, g_fhEnd.actorGlobal != 0);
}
const char* FormHideEndReason(uint64_t player, uint64_t seal, double hideT) {
    const double now = Now();
    if (!g_fhUntilEnd.load()) return now - hideT >= 20.0 ? "timer" : nullptr;
    if (!g_fhEnd.active || g_fhEnd.player != player || g_fhEnd.seal != seal) return "end-context-change";
    if (g_fhEnd.ended) return g_fhEnd.ended;
    if (now >= g_fhEnd.nextPoll) {
        g_fhEnd.nextPoll = now + 0.1;
        uint64_t ext = 0;
        uint8_t flags = 0;
        const bool laRead = g_fhEnd.laGuard && Rd(player + 0x3A0, ext) && ext && Rd(ext + 0x188, flags);
        if (laRead && (flags & 2)) {
            if (!g_fhEnd.laSeen) Log("FormHideUntilEnd observed LA active player=%llX", (unsigned long long)player);
            g_fhEnd.laSeen = true;
        } else if (g_fhEnd.laSeen) {
            g_fhEnd.ended = laRead ? "LA-ended" : "LA-state-unreadable";
        } else {
            const int present = FormHideSealPresent(g_fhEnd.actorGlobal, seal);
            if (present == 1) {
                if (!g_fhEnd.sealSeen) Log("FormHideUntilEnd observed seal in actor table seal=%llX", (unsigned long long)seal);
                g_fhEnd.sealSeen = true;
            } else if (g_fhEnd.sealSeen) g_fhEnd.ended = present == 0 ? "seal-despawn" : "seal-table-unreadable";
        }
    }
    if (!g_fhEnd.ended && !g_fhEnd.laSeen && !g_fhEnd.sealSeen && now - hideT >= 20.0) g_fhEnd.ended = "unobserved-end-fallback-20s";
    return g_fhEnd.ended;
}
bool FormHideEndHolding(uint64_t player, uint64_t seal) {
    return g_fhUntilEnd.load() && g_fhMode.load() && g_fhEnd.active && !g_fhEnd.ended && g_fhEnd.player == player && g_fhEnd.seal == seal &&
        (g_fhEnd.laSeen || g_fhEnd.sealSeen);
}
// pc #55665: pin the seal chr onto the player's spot every tick while hidden: position [+110] (16 B) and the 3x3 rotation rows at
// [+FormPinRot] (default 0x120: +120 right, +130 up, +140 forward; ally chr dumps #55310) when every row of both chrs is a unit vector,
// so the yokai turns with the stick. LA can outlive its seal: in end-driven mode never write onto a removed actor.
std::atomic<int> g_fhRotOff{0x120};
// pc #55842 [Spirit] FormPinWarp=1 (default): +110 alone is re-driven every frame from the physics controller [[chr+3B0]+30] (ally: 5129B
// 1.9 m off after 2034 +110 pins). Move it like the game's own warp: CharacterSetPositionYaw 1C27010 = 669AB8(chr, pos, 0) (sets +110 via
// 3578E0, the controller [[chr+3B0]+30] pos, history +260/+2B0, +340) + rotation rows +120..+14C + [[chr+3B0]+8]+D8 |= 11h. 0 = old +110 write.
std::atomic<int> g_fhWarp{1};
static bool FormPinWarpCall(uint64_t cap, const float* pos) {
    static const uint8_t want[29] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57,
                                     0x48, 0x83, 0xEC, 0x30, 0x41, 0x8A, 0xE8, 0x48, 0x8B, 0xFA, 0x48, 0x8B, 0xD9};
    static int guard = -1;
    if (guard < 0) {
        uint8_t b[sizeof(want)] = {};
        guard = Copy(b, GameAt(Grva(kSetPositionYawFn)), sizeof(b)) && memcmp(b, want, sizeof(b)) == 0;
        Log("FormPinWarp: 669AB8 guard %s", guard ? "ok" : "differs - falling back to the +110 write");
        if (!guard) PSkip_Off("BossRematch", "FormPinWarp (669AB8 guard)", "FormPinWarp");  // #163749
    }
    if (!guard) return false;
    alignas(16) float p[4] = {pos[0], pos[1], pos[2], 1.0f};  // 3578E0 / 669C40 use movaps
    __try {
        ((void (*)(uint64_t, float*, uint8_t))(GameAt(Grva(kSetPositionYawFn))))(cap, p, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        guard = 0;
        Log("FormPinWarp: 669AB8 faulted on chr %llX - disabled", (unsigned long long)cap);
        return false;
    }
    return true;
}
std::atomic<int> g_fh4Mask{0x7F};  // pc #56435 [Spirit] FH4Mask bits: 1 B440, 2 B444, 4 root+3A8, 8 root+248, 16 shell46 alpha, 32 FormPin, 64 pin warp
bool FormPin(uint64_t pchr, uint64_t cap) {
    if (!(g_fh4Mask.load() & 32)) return true;
    if (g_fhUntilEnd.load() && FormHideSealPresent(g_fhEnd.actorGlobal, cap) != 1) return false;
    float pos[4] = {};
    if (!Copy(pos, pchr + 0x110, 16)) return false;
    uint64_t ag = g_fhEnd.actorGlobal;  // only call into the game on a chr that is provably still in the actor table
    if (!ag) {  // FormHideUntilEnd off: same RIP-relative actor manager load as FormHideEndBegin, opcode-checked
        static const uint8_t mov[3] = {0x48, 0x8B, 0x0D};
        int32_t rel = 0;
        if (FormHideCodeMatches(0x2BF7EF, mov, 3) && GrvaRel(kActorTableDisp, 0x2BF7EF) && GrvaRel(kActorTableNext, 0x2BF7EF) && Rd(GameAt(Grva(kActorTableDisp)), rel)) ag = GameAt(Grva(kActorTableNext)) + rel;
        static bool noted = false;  // #163749: per frame - one note per process
        if (!ag && !noted) { noted = true; PSkip_Off("BossRematch", "FormPinWarp (2BF7EF actor manager guard)", "FormPinWarp"); }
    }
    const bool warped = g_fhWarp.load() && (g_fh4Mask.load() & 64) && FormHideSealPresent(ag, cap) == 1 && FormPinWarpCall(cap, pos);
    if (!warped && !WrBytes(cap + 0x110, pos, 16)) return false;
    static uint64_t loggedCap = 0;
    float m[12] = {}, sm[12] = {};
    const int ro = g_fhRotOff.load();
    if (ro > 0 && Copy(m, pchr + ro, sizeof(m)) && Copy(sm, cap + ro, sizeof(sm))) {
        bool unit = true;
        for (int r = 0; r < 3; ++r) {
            const float* a = m + r * 4; const float* b = sm + r * 4;
            const float n = a[0] * a[0] + a[1] * a[1] + a[2] * a[2], sn = b[0] * b[0] + b[1] * b[1] + b[2] * b[2];
            unit = unit && n > 0.98f && n < 1.02f && sn > 0.98f && sn < 1.02f;
        }
        const bool rot = unit && WrBytes(cap + ro, m, sizeof(m));
        uint64_t comp = 0, xf = 0;
        if (rot && warped && Rd(cap + 0x3B0, comp) && comp && Rd(comp + 8, xf) && xf) {  // 1C27010's transform-dirty mark after the rows
            uint32_t fl = 0;
            if (Rd(xf + 0xD8, fl)) { fl |= 0x11; WrBytes(xf + 0xD8, &fl, 4); }
        }
        if (loggedCap != cap) {
            loggedCap = cap;
            Log("FormPin first: rot +%X player fwd=%.3f %.3f %.3f seal fwd=%.3f %.3f %.3f copied=%d warp=%d pos=%.2f %.2f %.2f", ro,
                m[8], m[9], m[10], sm[8], sm[9], sm[10], rot, warped, pos[0], pos[1], pos[2]);
        }
    }
    return true;
}
// human #130649: once the stick is allowed, the attack keeps playing but must not walk the yokai.
// The player position is the only position. Facing follows the player every frame, not the press yaw.
// The input tick runs before that root motion, so HkMotionSpeed calls this again once the move is in the body.
static void FormSteerHold(uint64_t player, uint64_t seal, double now) {
    // TASK #140119 (Gaki Chief 92E03 hung the game thread 0.07 s after its seal despawned by itself, 3 of 3 runs): the steer hold kept
    // writing position/yaw into the freed seal before the seal-despawn end ran. Same rule as 4d94344b: never write a seal that is not
    // provably in the actor table (unreadable table = no write).
    if (!seal || FormHideSealPresent(ActorTableGlobal(), seal) != 1) {
        static uint64_t goneLogged = 0;
        if (goneLogged != seal) { goneLogged = seal; Log("FormSteer hold: seal %llX is not in the actor table - no pin/write t=%.3f", (unsigned long long)seal, now); }
        return;
    }
    FormPin(player, seal);
    float pos[4] = {};
    if (!Copy(pos, player + 0x110, 12) || !std::isfinite(pos[0]) || !std::isfinite(pos[1]) || !std::isfinite(pos[2])) return;
    uint64_t prm = 0, comp = 0;
    if (Rd(seal + 0x3B0, prm) && prm && Rd(prm + 0x30, comp) && comp)
        WrBytes(comp + 0x70, pos, 12);
    const int ro = g_fhRotOff.load();
    float rows[12] = {};
    if (ro <= 0 || !Copy(rows, player + ro, sizeof(rows))) return;
    const float yaw = std::atan2(rows[8], rows[10]);
    if (!std::isfinite(yaw)) return;
    if (comp) {
        WrBytes(comp + 0xA4, &yaw, 4);
        WrBytes(comp + 0x200, &yaw, 4);
    }
    static double next = 0;
    static uint64_t logged = 0;
    if (logged != seal || now >= next) {
        Log("FormSteer hold: body pinned, facing %.1f deg (live) t=%.3f", yaw * 57.29578f, now);
        logged = seal;
        next = now + 1.0;
    }
}
// pc #56910 [Spirit] FormFollowSeal: traveling soul cores (d-pad DOWN) move their yokai away from the player, so FormPin (seal -> player)
// would hold it in place. 1 = every frame warp the hidden player onto the seal (669AB8 on the player + its rotation rows), camera keeps
// following the player, who reappears where the yokai stops. 2 = auto: seal bound from the spawn hit (no FormSlot0 capture) -> follow; else no pin for the first FormFollowProbeMs after the seal is bound;
// seal moved >= FormFollowCm (default 400, was 150) from its first position -> follow, else pin as before. 0 = off (pin only).
std::atomic<int> g_fhFollow{0}, g_fhFollowProbeMs{600}, g_fhFollowCm{400};
// human #130495 / #130513 / #130570 / #130619: [Spirit] FormSteer=1.
// The attack does not arm the stick. Idle is action 0x1. FormSteerCm arms only after that, if the
// physics body has then moved. A landing of 46-83 cm stays off. 0 = off.
// The character root (chr+0x110) is the spot the player follows. On 11-22 11:12 pm the still core
// 5129B moved 93-154 cm there, and the moving core 5216E moved 430-1300 cm while the stick stayed
// off, because that travel happened during the attack. FormSteerTravelCm (default 300) arms the
// stick when the root leaves its start by that far, attack or not. Attacks stay blocked.
// FormBlockLS is put back when the form ends. The keys are re-read about twice a second.
std::atomic<int> g_formSteer{0}, g_formSteerCm{10}, g_formSteerTravelCm{300}, g_formSteerMove{5};
// human #139904/#139906 (TASK #139948): [Spirit] FormSteerSpeed=<cm/s> (0 = off, old fixed FormSteerMove multiplier). While the stick
// steers, each step is scaled so the player moves at this speed: a slow yokai is boosted (at most FormSteerMove x), a fast one is
// slowed (down to x0.2). One rule for every core; the baseline is Whirlmonk's steered speed.
std::atomic<int> g_formSteerSpeed{1500};  // human #141255 1300 -> 1500  // TASK #140882 (human #140742): on by default, Wheelmonk 5216E native 262 cm/s x5 (spawn-139948 log)
// TASK #136197 / #136987: any Transform use may steer; the travel / idle-body detection below decides (still cores never arm).
// TASK #137000 (human #136998): cores whose yokai the travel / idle detection has armed at least once (overlay shows TM). Same id table as
// FormCoreCalls (call 1 = moved), saved [Spirit] FormCoresMoved. Guarded by g_coreEditLock.
ScCallTable g_movedTab;
bool g_movedLoaded = false;
static void MovedLoadLocked() {
    if (g_movedLoaded) return;
    g_movedLoaded = true;
    wchar_t b[SC_TABLE_MAX * 16] = L"";
    GetPrivateProfileStringW(L"Spirit", L"FormCoresMoved", L"", b, (DWORD)(sizeof b / sizeof b[0]), IniPath());
    sc_table_parse(&g_movedTab, b);
}
static void FormCoreMarkMoved(uint32_t id) {
    if (!id) return;
    AcquireSRWLockExclusive(&g_coreEditLock);
    MovedLoadLocked();
    const bool add = sc_table_get(&g_movedTab, id) < 0 && sc_table_set(&g_movedTab, id, 1);
    if (add) {
        wchar_t b[SC_TABLE_MAX * 16] = L"";
        sc_table_format(&g_movedTab, b, sizeof b / sizeof b[0]);
        WritePrivateProfileStringW(L"Spirit", L"FormCoresMoved", b, IniPath());
    }
    ReleaseSRWLockExclusive(&g_coreEditLock);
    if (add) Log("FormCore %X: yokai moves (detected) -> overlay TM (TASK #137000)", id);
}
static bool FormCoreMovedImpl(uint32_t id) {
    if (!id) return false;
    AcquireSRWLockExclusive(&g_coreEditLock);
    MovedLoadLocked();
    const bool m = sc_table_get(&g_movedTab, id) > 0;
    ReleaseSRWLockExclusive(&g_coreEditLock);
    return m;
}
static bool FormCoreEquippedIdsImpl(uint32_t out[2]) {
    out[0] = g_equippedCore[0].load(); out[1] = g_equippedCore[1].load();
    return g_equippedReady.load();
}
static bool FormSteerForCore(uint64_t seal) {
    const uint32_t core = FormCoreOf(seal);  // TASK #142639
    int c = -1;
    if (core) { AcquireSRWLockShared(&g_coreEditLock); c = sc_table_get(&g_callTab, core); ReleaseSRWLockShared(&g_coreEditLock); }
    return sc_call_moveable(c, g_formSteer.load(std::memory_order_relaxed) > 0);
}
int g_fbLSIni = 1;
// human #61127: every soul-core yokai spawned turned off to the right of where the player faced. [Spirit] FormFaceOnSpawn=1: on the first
// follow frame of a seal, write the player's facing rows (the facing at the press) into the seal before the player starts copying the seal.
std::atomic<int> g_fhFaceOnSpawn{1};
std::atomic<int> g_pressSlot{0};  // #61200 d-pad slot of the current form's press (1 LEFT, 2 DOWN)
// #61127 v2: the game reuses one seal object across uses, so turn once per bound form (set at SealEndOnHit bind), not once per address
std::atomic<bool> g_fhFaceReq{false};
// #61152: the row write alone did not hold (human: yokai still face right). Also turn it through the game's own setter
// CharacterSetPositionYaw (Player::SetPos tail, rematch.cpp F_SETPOSYAW, yaw deg = atan2(fwd.x, fwd.z)), and log the seal's yaw
// after 0.1/0.5/1.0 s to see whether the game turns it back.
static bool FormFaceSetYaw(uint64_t chr, const float* pos, float yawDeg) {
    static uintptr_t fn = 1;  // 1 = not resolved yet; same resolve + check as rematch.cpp ResolveWarp (E8 at tail_a+0xB, in the image)
    if (fn == 1) {
        fn = 0;
        const uintptr_t a = Site("chk:SetPos_tail_a");
        uint8_t e = 0; int32_t rel = 0;
        if (a && Copy(&e, a + 0xB, 1) && e == 0xE8 && Rd(a + 0xC, rel)) fn = a + 0xB + 5 + rel;
        Log("FormFace: game yaw setter %s", fn ? "found" : "not found - rows only");
        if (!fn) PSkip_Off("BossRematch", "FormFace yaw setter", "FormFaceOnSpawn");  // #163749
    }
    if (!fn) return false;
    alignas(16) float p[4] = {pos[0], pos[1], pos[2], 1.0f};
    __try { ((void (*)(uint64_t, const float*, float))fn)(chr, p, yawDeg); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    return true;
}
struct { uint64_t cap; double t; float yaw; int n; } g_faceChk = {};  // game thread
std::atomic<int> g_fhFaceSetter{0};
// #61168 hold: offset d measured at bind, last = the yaw we left the seal at; fixes/kept = frames re-turned / frames the game kept ours
struct { uint64_t cap; float d; float last; int fixes; int kept; } g_faceHold = {};  // game thread
// turn a 3-row (right, up, fwd; 4 floats each) matrix about world Y by a degrees: yaw = atan2(fwd.x, fwd.z) grows by a
static void FormRotYaw(float* r, float a) {
    const float c = std::cos(a * 0.01745329f), s = std::sin(a * 0.01745329f);
    for (int i = 0; i < 3; ++i) { float* v = r + i * 4; const float x = v[0], z = v[2]; v[0] = x * c + z * s; v[2] = -x * s + z * c; }
}
// write the turned rows to the seal at ro and to its mirror copy at +0x210 (Temp/yawfind out4: same layout, same yaw) when the
// mirror really holds the same facing; mark the transform dirty like the player copy does
// #83188: never infer writable quaternions from float-shaped heap bytes.
// The old scan selected [seal+20]+44C and wrote +450/+458, which are
// native timed-lerp list metadata (27E92C), causing the 468FC null-node crash.
// Facing uses the known movement yaw fields and transform rows below only.
static bool FormFaceWrite(uint64_t cap, int ro, const float* r) {
    if (!WrBytes(cap + ro, r, 48)) return false;
    float mr[12] = {};
    if (ro == 0x120 && Copy(mr, cap + 0x210, sizeof(mr)) && std::isfinite(mr[8]) && std::isfinite(mr[10])) {
        const float n = mr[8] * mr[8] + mr[10] * mr[10];
        if (n > 0.9f && n < 1.1f) WrBytes(cap + 0x210, r, 48);
    }
    uint64_t comp = 0, xf = 0;
    if (Rd(cap + 0x3B0, comp) && comp && Rd(comp + 8, xf) && xf) { uint32_t fl = 0; if (Rd(xf + 0xD8, fl)) { fl |= 0x11; WrBytes(xf + 0xD8, &fl, 4); } }
    return true;
}
// #82256: form-start player height is a conservative ceiling, never the leaping seal's height.
// No terrain query is inferred: horizontal following and downward movement remain native.
// human #140988/#140992 (stuck in the ground after turning back on a ledge): the start height alone is wrong once the yokai has walked
// up or down. Its physics body ([[seal+3B0]+30]+70, the controller that collides with the ground) is where it really stands, so that height
// is tracked during the form: the follow ceiling is the higher of the start and the body, and the exit puts the player back on the body's
// last ground height (start height only if the body was never readable). One rule for every core.
// TASK #138833 (human #138827): safe = last spot this press stood within 80 cm of the ground height (live yokai body, else start). A
// Transform warps the player with 669AB8 (no collision), so a lunge can carry it under the map (44A82 live 11-26 3:07 pm: 735 m down).
// Same rule for every core; [Spirit] FormMaxDropCm (0 = off).
struct FormFollowGroundState { uint64_t owner = 0; float y = 0; bool used = false; float bodyY = 0; bool bodyHave = false;
    float safe[3] = {}; bool haveSafe = false; int falls = 0; };
FormFollowGroundState g_followGround;
static bool FormSteerBodyPos(uint64_t seal, float* p);
uint64_t ActorTableGlobal();
static bool FormFollowGroundBody();  // defined after g_fh4
std::atomic<int> g_formMaxDropCm{1000};
std::atomic<ULONGLONG> g_formStickAt{0};  // last raw left-stick push past the XInput deadzone (read before FormBlockPad clears it)
bool FormFollowWrite(uint64_t player, const float* target, bool* didWarp = nullptr) {
    const bool warped = g_fhWarp.load() && FormPinWarpCall(player,target);
    if (didWarp) *didWarp=warped;
    if (!warped) return WrBytes(player+0x110,target,16);
    float actual[4]={};
    if (!Copy(actual,player+0x110,16) || !std::isfinite(actual[0]) || !std::isfinite(actual[1]) || !std::isfinite(actual[2])) return false;
    if (actual[1] > target[1]) { actual[1]=target[1]; return WrBytes(player+0x110,actual,16); }
    return true;
}
void FormFollowGroundBegin(uint64_t player) {
    // Each press owns its height; never reuse a previous form or area baseline.
    g_followGround = {};
    float p[4] = {};
    if (Copy(p, player + 0x110, sizeof(p)) && std::isfinite(p[0]) && std::isfinite(p[1]) && std::isfinite(p[2]))
        g_followGround = {player,
            g_pressSnap.player == player && g_pressSnap.t > 0 && Now() >= g_pressSnap.t && Now() - g_pressSnap.t <= 8.5
                ? g_pressSnap.groundY : p[1], false};
    if (g_followGround.owner) { memcpy(g_followGround.safe, p, 12); g_followGround.haveSafe = true; }
}
// TASK #138833: once per tick during a form. On the ground -> remember the spot. Fallen more than FormMaxDropCm under
// the start height -> put the player back on the last ground spot (the yokai may keep going; the player does not).
void FormFallGuard(uint64_t player, double now) {
    const int drop = g_formMaxDropCm.load();
    if (drop <= 0 || !player || player != g_followGround.owner) return;
    float p[4] = {};
    if (!Copy(p, player + 0x110, sizeof(p)) || !std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) return;
    // human #140988: the yokai walks up and down; its live body height is the ground (start height only without a body read)
    const float ground = FormFollowGroundBody() ? g_followGround.bodyY : g_followGround.y;
    if (std::fabs(p[1] - ground) <= 80.f) { memcpy(g_followGround.safe, p, 12); g_followGround.haveSafe = true; return; }
    if (!g_followGround.haveSafe || p[1] >= ground - (float)drop) return;
    float back[4] = { g_followGround.safe[0], g_followGround.safe[1], g_followGround.safe[2], p[3] };
    const bool ok = FormFollowWrite(player, back);
    if (g_followGround.falls++ < 3)
        Log("FormFallGuard: player %.1f %.1f %.1f is %.0f cm under the ground -> back to %.1f %.1f %.1f ok=%d t=%.3f",
            p[0], p[1], p[2], ground - p[1], back[0], back[1], back[2], ok, now);
}
bool FormFollowGroundTarget(uint64_t player, float* pos) {
    if (!player || player != g_followGround.owner || !std::isfinite(pos[0]) || !std::isfinite(pos[1]) || !std::isfinite(pos[2])) return false;
    FormFollowGroundBody();
    const float ceil = g_followGround.bodyHave ? (std::max)(g_followGround.y, g_followGround.bodyY) : g_followGround.y;
    pos[1] = (std::min)(pos[1], ceil);
    return true;
}
bool FormFollowGroundRestore(uint64_t player) {
    if (player != g_followGround.owner || !g_followGround.used) return true;
    float pos[4] = {};
    if (!Copy(pos, player + 0x110, sizeof(pos))) return false;
    const float before = pos[1];
    if (!std::isfinite(pos[0]) || !std::isfinite(pos[1]) || !std::isfinite(pos[2])) return false;
    // TASK #136113: a small end snap is the camera bump. Live 5:07-5:09 pm the restore moved Y by 1 to 53
    // (E0E94 and 5129B). Leave those. A real miss (more than 80, the camera's own spike hold) still goes back.
    // human #141230/#141250: the player ends where the yokai stands NOW, never at an old sample. Live 05:07:16 (BR b44165d0): the seal
    // had left the actor table, the restore used a body Y read earlier (23097.4) and pulled the player down from 23250.0 into the
    // ground. No live body read = no height of ours: the player stays where the game put them (no ground check of our own).
    if (!FormFollowGroundBody()) {
        Log("FormFollow restore Y: player=%llX before=%.1f - yokai body not readable now (last %s %.1f), player left where the game put them",
            (unsigned long long)player, before, g_followGround.bodyHave ? "body" : "start", g_followGround.bodyHave ? g_followGround.bodyY : g_followGround.y);
        return true;
    }
    const float ground = g_followGround.bodyY;  // human #140988: where the yokai stands
    // TASK #138833: more than FormMaxDropCm under the live yokai ground = under the map (pushed through a wall): X/Z back to the last
    // spot the player stood on, not Y alone at an off-map X/Z.
    const int drop = g_formMaxDropCm.load();
    const bool fell = drop > 0 && g_followGround.haveSafe && before < ground - (float)drop;
    if (!fell && std::fabs(before - ground) <= 80.f) {
        Log("FormFollow restore Y: player=%llX before=%.1f ground=%.1f (%s) start=%.1f dY=%.1f skipped (under 80)", (unsigned long long)player,
            before, ground, g_followGround.bodyHave ? "yokai body" : "start", g_followGround.y, before - ground);
        return true;
    }
    if (fell) { memcpy(pos, g_followGround.safe, 12);
        Log("FormFollow restore: fell %.0f cm -> last ground spot %.1f %.1f %.1f", ground - before, pos[0], pos[1], pos[2]); }
    else pos[1] = ground; // exit puts the player on the yokai body's last ground height (start height only without a body read)
    const bool changed = pos[1] != before || fell;
    const bool ok = !changed || FormFollowWrite(player,pos);
    Log("FormFollow restore Y: player=%llX before=%.1f restored=%.1f start=%.1f changed=%d ok=%d", (unsigned long long)player,
        before, pos[1], g_followGround.y, changed, ok);
    return ok;
}
// FormFollow helpers (split #164023)
static __forceinline void FfFaceCheckLog(const float (&sm)[12], const uint64_t cap) {
    if (g_faceChk.cap == cap && g_faceChk.n < 3) {
        static const double at[3] = {0.1, 0.5, 1.0};
        const double el = Now() - g_faceChk.t;
        if (el >= at[g_faceChk.n]) {
            float d = std::atan2(sm[8], sm[10]) * 57.29578f - g_faceChk.yaw; while (d > 180.f) d -= 360.f; while (d < -180.f) d += 360.f;
            Log("FormFace check: seal %llX %.2f s after the turn is %+.1f deg off the press facing (hold: %d re-turns, %d frames kept)",
                (unsigned long long)cap, el, d, g_faceHold.cap == cap ? g_faceHold.fixes : -1, g_faceHold.cap == cap ? g_faceHold.kept : -1);
            ++g_faceChk.n;
        }
    }
}
bool FormFollow(uint64_t pchr, uint64_t cap) {
    uint64_t ag = g_fhEnd.actorGlobal;  // never read a removed seal (same actor-table lookup as FormPin)
    if (!ag) {
        static const uint8_t mov[3] = {0x48, 0x8B, 0x0D};
        int32_t rel = 0;
        if (FormHideCodeMatches(0x2BF7EF, mov, 3) && GrvaRel(kActorTableDisp, 0x2BF7EF) && GrvaRel(kActorTableNext, 0x2BF7EF) && Rd(GameAt(Grva(kActorTableDisp)), rel)) ag = GameAt(Grva(kActorTableNext)) + rel;
        static bool noted = false;  // #163749: per frame - one note per process
        if (!ag && !noted) { noted = true; PSkip_Off("BossRematch", "FormFollowSeal (2BF7EF actor manager guard)", "FormFollowSeal"); }
    }
    if (FormHideSealPresent(ag, cap) != 1) return false;
    float pos[4] = {};
    if (!Copy(pos, cap + 0x110, 16) || !std::isfinite(pos[0]) || !std::isfinite(pos[1]) || !std::isfinite(pos[2])) return false;
    float followPos[4]; memcpy(followPos, pos, sizeof(followPos));
    if (!FormFollowGroundTarget(pchr, followPos)) return false;
    bool warped=false;
    if (!FormFollowWrite(pchr,followPos,&warped)) return false;
    g_followGround.used = true;
    float m[12] = {}, sm[12] = {};
    const int ro = g_fhRotOff.load();
    bool rot = false;
    static uint64_t facedCap = 0;
    if (g_fhFaceReq.load()) facedCap = 0;
    if (facedCap != cap && ro > 0 && Copy(sm, cap + ro, sizeof(sm)) && Copy(m, pchr + ro, sizeof(m))) {
        facedCap = cap; g_fhFaceReq.store(false);
        const float yawP = std::atan2(m[8], m[10]) * 57.29578f, yawS = std::atan2(sm[8], sm[10]) * 57.29578f;
        float d = yawS - yawP; while (d > 180.f) d -= 360.f; while (d < -180.f) d += 360.f;
        bool unit = true;
        for (int r = 0; r < 3; ++r) { const float* a = m + r * 4; const float n = a[0] * a[0] + a[1] * a[1] + a[2] * a[2]; unit = unit && n > 0.98f && n < 1.02f; }
        bool faced = false, setter = false;
        // human #61168: the game setter (SetPos tail) froze the yokai (no attacks) and did not turn it (a1de5c8d: still -48/-28 off for 1 s).
        // Off by default ([Spirit] FormFaceSetter=1 brings it back). Instead: hold the yaw every follow frame (FormFaceHold below).
        float tgt = yawP - d; while (tgt > 180.f) tgt -= 360.f; while (tgt < -180.f) tgt += 360.f;
        if (g_fhFaceOnSpawn.load() > 0 && g_fhFaceSetter.load() > 0 && unit && std::fabs(d) > 2.f) setter = FormFaceSetYaw(cap, pos, tgt);
        g_faceChk = {cap, Now(), yawP, 0};
        g_faceHold = {};
        if (setter) faced = true;
        else if (g_fhFaceOnSpawn.load() > 0 && unit && std::fabs(d) > 2.f) {
            Log("FormFace: typed yaw/rows only; heuristic quaternion writes disabled (83188)");
            YwArm(cap);
            // human #61219/#61241 (probe 78649ff8): the game rebuilds rows +120 every frame from the seal's movement component
            // comp=[[seal+3B0]+30] (vt+2A0 builds the matrix from the euler at comp+A0, yaw radians at +A4; +200 holds the same yaw).
            // Turn that source by -offset once: the yokai is then drawn, aims and hits along the player's facing (its own turning still applies).
            {
                uint64_t prm = 0, comp = 0;
                if (g_fhFaceComp.load() > 0 && Rd(cap + 0x3B0, prm) && prm && Rd(prm + 0x30, comp) && comp) {
                    static const int offs[2] = {0xA4, 0x200};
                    char cd[160]; int co = 0; cd[0] = 0; int nt = 0;
                    for (int k = 0; k < 2; ++k) {
                        float y = 0;
                        if (!Copy(&y, comp + offs[k], 4) || !std::isfinite(y)) continue;
                        float e = y * 57.29578f - yawS; while (e > 180.f) e -= 360.f; while (e < -180.f) e += 360.f;
                        if (std::fabs(e) > 1.5f) { co += sprintf_s(cd + co, sizeof(cd) - co, " +%X=%.1f(not spawn yaw, left)", offs[k], y * 57.29578f); continue; }
                        float ny = y - d * 0.01745329f; while (ny > 3.1415927f) ny -= 6.2831855f; while (ny < -3.1415927f) ny += 6.2831855f;
                        if (WrBytes(comp + offs[k], &ny, 4)) { ++nt; co += sprintf_s(cd + co, sizeof(cd) - co, " +%X %.1f->%.1f", offs[k], y * 57.29578f, ny * 57.29578f); }
                    }
                    Log("FormFace: movement comp %llX yaw turned at %d place(s):%s", (unsigned long long)comp, nt, cd);
                }
            }
            FormRotYaw(sm, -d);
            faced = FormFaceWrite(cap, ro, sm);
            if (faced) g_faceHold = {cap, d, yawP, 1, 0};
        }
        Log("FormFace: seal %llX spawned yaw %.1f, player yaw %.1f (seal off by %+.1f deg) -> %s", (unsigned long long)cap, yawS, yawP, d,
            faced ? (setter ? "base yaw set to player - offset (game setter)" : "seal rows + mirror turned by -offset, held every frame") : "left as is");
        return true;  // next frame copies the (now turned) seal back to the player as usual
    }
    if (ro > 0 && Copy(sm, cap + ro, sizeof(sm)) && Copy(m, pchr + ro, sizeof(m))) {
        if (g_faceHold.cap == cap) {
            // the game rebuilds the seal rows each frame as (its base yaw + motion) = our last yaw + offset -> turn back by -offset again.
            // If it kept our yaw (only the yokai's own turning moved it), leave it: no double turn, no spin.
            const float yS = std::atan2(sm[8], sm[10]) * 57.29578f;
            float dl = yS - g_faceHold.last; while (dl > 180.f) dl -= 360.f; while (dl < -180.f) dl += 360.f;
            if (std::fabs(dl - g_faceHold.d) < 6.f) {
                FormRotYaw(sm, -g_faceHold.d);
                if (FormFaceWrite(cap, ro, sm)) ++g_faceHold.fixes;
                g_faceHold.last = std::atan2(sm[8], sm[10]) * 57.29578f;
            } else { g_faceHold.last = yS; ++g_faceHold.kept; }
        }
        FfFaceCheckLog(sm, cap);
        bool unit = true;
        for (int r = 0; r < 3; ++r) {
            const float* a = m + r * 4; const float* b = sm + r * 4;
            const float n = a[0] * a[0] + a[1] * a[1] + a[2] * a[2], sn = b[0] * b[0] + b[1] * b[1] + b[2] * b[2];
            unit = unit && n > 0.98f && n < 1.02f && sn > 0.98f && sn < 1.02f;
        }
        rot = unit && WrBytes(pchr + ro, sm, sizeof(sm));
        uint64_t comp = 0, xf = 0;
        if (rot && warped && Rd(pchr + 0x3B0, comp) && comp && Rd(comp + 8, xf) && xf) {
            uint32_t fl = 0;
            if (Rd(xf + 0xD8, fl)) { fl |= 0x11; WrBytes(xf + 0xD8, &fl, 4); }
        }
    }
    static uint64_t loggedCap = 0;
    static double nextLog = 0;
    const double now = Now();
    if (loggedCap != cap || now >= nextLog) {
        Log("FormFollow %s: player %llX -> seal %llX pos=%.1f %.1f %.1f warp=%d rot=%d t=%.3f", loggedCap != cap ? "first" : "at",
            (unsigned long long)pchr, (unsigned long long)cap, followPos[0], followPos[1], followPos[2], warped, rot, now);
        loggedCap = cap; nextLog = now + 1;
    }
    return true;
}
// pc #55469: mode 3 writes only the guarded hide byte, without SetHideModel's fade or seal-position pinning.
// Keep its saved byte separate from the native modes; never invoke native unhide for a direct-byte hide.
// pc #55704 [Spirit] FormHidePress=1 (mode 3): hide on the d-pad LEFT (seal) press edge so the throw is never drawn; the capture ~1.3 s
// later adopts the hide. No capture within 2.5 s = not a seal -> restore. FormHideExtra=1: a second seal chr loaded while hidden
// (EE49E, ~0.5 s after the capture) gets the same hide byte, restored at the end only if it is still in the actor table.
std::atomic<int> g_fhPress{0}, g_fhExtra{1};
// pc #55814: pc2's pipe pad never reaches XInputGetState, so PadButtons() misses LEFT. Also fire the press-hide on the seal ACTION: the
// player's current action id = dword [[ctrl+0xE8]], ctrl = [[pchr+0x3B0]+8] (358528 inlined; Training frame_probe_game.h), read every frame
// from the 2E6C34 input tick. A change to a seal-use id hides on that frame. Ids: [Spirit] FormHideSealAct (hex list, up to 4) plus one
// learned live: the action that started 0.6..2.0 s before a seal capture (nearest to the ~1.27 s press->capture gap). FormHideActLog=1 logs
// every player action change (20/s cap) so the seal id shows in the log.
std::atomic<uint32_t> g_fhActIds[4];
std::atomic<int> g_fhActN{0}, g_fhActLog{1}, g_fhActLearn{0};
std::atomic<uint32_t> g_fhActLearned{0};
uint32_t PlayerActId(uint64_t pchr) {
    uint64_t ai = 0, ctrl = 0, p = 0;
    uint32_t id = 0xFFFFFFFF;
    if (!pchr || !Rd(pchr + 0x3B0, ai) || !ai || !Rd(ai + 8, ctrl) || !ctrl || !Rd(ctrl + 0xE8, p)) return 0xFFFFFFFF;
    if (!p) return 0xFFFF;
    return Rd(p, id) ? id : 0xFFFFFFFF;
}
bool FhIsSealAct(uint32_t id) {
    if (id == 0xFFFF || id == 0xFFFFFFFF || id == 0) return false;
    if (id == g_fhActLearned.load()) return true;
    for (int i = 0, n = g_fhActN.load(); i < n; ++i)
        if (g_fhActIds[i].load() == id) return true;
    return false;
}
// Returns true on the frame the player's action changes to a seal-use id. Keeps a 16-entry start history for the learner.
// human #58733: cores that summon a human ally (A9F39: action 0x28B6, no seal throw) spawn a live "seal" too; only a capture that follows
// the seal throw (0x28FD family) within FormNeedSealActSec may begin a form, so those cores behave like the plain game. 0 = off.
bool FormSealExited(uint64_t actor);
bool FormSealContinuation(uint64_t actor);
void RetireFormSeals(uint64_t seal);
double g_sealEdgeT = -100;
double g_formEndT = -100;  // TASK #144253: when the last form ended (a snapshot taken before it belongs to a finished press)
extern std::atomic<uint32_t> g_ftActs[4];
extern std::atomic<int> g_ftN;
std::atomic<int> g_formNeedSealActMs{0};
std::atomic<int> g_formNeedUseMs{2200};  // report #19, see FormNeedUseMs  // human #58806: 0 = off - a running core use has no throw action, so the guard dropped real forms
std::atomic<int> g_sealEndMinMs{1500};
std::atomic<int> g_sealCancelEndMs{600};  // pc2 #59480: 0 = off (>0 = on)
double g_throwCutT = -100; uint32_t g_throwCutAct = 0;
// report #19 (human 11-04): a soul-core throw that ends with no yokai (trap/buff core, or a refused use) kept the player hidden + frozen
// 2.5 s. g_throwDoneT = when the player's action left the seal/FastThrow throw family; [Spirit] SealNoSpawnEndMs after it with no seal
// spawn hit since the press, the press hide ends. Universal: keyed on the game's own action change, no core list. 0 = off.
double g_throwDoneT = -100;
std::atomic<int> g_noSpawnEndMs{400};
// report #22 (human 11-04 8:02 pm): the game's own proof that it really used a soul core is the seal orb (effect 0x6254D, the same orb
// object for every core; OrbSkip hooks see it ~70-90 ms after the accept). Accepts the game refused (cooldown / state: 7 of 9 DOWN
// presses, no item used, no throw) never make one. g_orbT = last time the orb was seen; g_orbHooked = the OrbSkip hooks are in, so its
// absence means something. Universal, no core list.
std::atomic<double> g_orbT{-100};
std::atomic<bool> g_orbHooked{false};
std::atomic<int> g_orbSpawnMs{1800};  // [Spirit] SealOrbSpawnMs: after the orb, how long a press hide waits for the yokai (16127: 0.6-1.73 s)
const char* g_fh4EndWhy = "";  // reason of the last FormHide=4 end (game thread), read by the learners at the form-off edge
bool UseConfirmedSince(double t) {  // the game threw the seal orb, or the player entered a seal action, since t
    return (g_orbHooked.load() && g_orbT.load() >= t - 0.05) || g_sealEdgeT >= t - 0.05;
}
// #82145: cold-load known cores can spawn at +5.49 s; allow up to eight seconds. Only a confirmed transform press gets extra time.
// Use an absolute press deadline so repeated ticks / late orb events cannot extend it indefinitely.
double KnownTransformWaitUntil(double start) {
    const double press = g_pickT.load();
    return g_pickCore.load() && ScOn() && press >= start - 1.5 && press <= start + .05 && UseConfirmedSince(press)
        ? press + 8.0 : -100.0;
}
bool UseFamilyAct(uint32_t id) {  // a seal-use action (learned/configured) or a FastThrow throw id
    if (FhIsSealAct(id)) return true;
    for (int i = 0, n = g_ftN.load(); i < n; ++i) if (g_ftActs[i].load() == id) return true;
    return false;
}
bool UseCategoryAct(uint32_t id) {  // same action category (high byte) as the configured throw ids, e.g. the running throw 0x28B2
    if (UseFamilyAct(id)) return true;
    if (id > 0xFFFF || g_ftN.load() <= 0) return false;
    return (id >> 8) == (g_ftActs[0].load() >> 8);
}
// pc #59670 TEST ONLY: [Spirit] DebugForceThrowCut=N fakes a hit cut on every Nth seal throw: DebugForceThrowCutMs (default 150) after the
// seal action starts, the throw is marked cut as if the player had gone straight to 0x271F, and the seal that still comes out of that
// throw is despawned with no form (a real cut throws no seal). 0 = off (release).
std::atomic<int> g_dbgForceCut{0}, g_dbgForceCutMs{150};
double g_dbgCutSuppress = -1;  // until then a new seal / seal action begins no form (the faked cut's leftover seal)
bool FhSealActTick(uint64_t pchr, uint64_t cap, double capT, double now) {
    if (FormSealExited(cap) || FormSealContinuation(cap)) return false;
    static double dbgCutAt = 0;
    static int dbgThrows = 0;
    if (dbgCutAt > 0 && now >= dbgCutAt) {
        dbgCutAt = 0;
        g_throwCutT = now; g_throwCutAct = 0x271F; g_dbgCutSuppress = now + 3.0;
        Log("DebugForceThrowCut: throw %d marked cut by a faked hit (0x271F) t=%.3f", dbgThrows, now);
    }
    static uint32_t last = 0xFFFFFFFF;
    static uint64_t lastChr = 0;
    static struct { uint32_t id; double t; } hist[16] = {};
    static int hn = 0;
    static double learnedFor = -1;
    static int64_t sec = -1;
    static int inSec = 0;
    const uint32_t id = PlayerActId(pchr);
    if (pchr != lastChr) { lastChr = pchr; last = id; hn = 0; return false; }
    bool edge = false;
    if (id != last && id != 0xFFFFFFFF) {
        const uint32_t prev = last;
        last = id;
        hist[hn % 16] = {id, now};
        ++hn;
        edge = FhIsSealAct(id);
        if (edge) {
            g_sealEdgeT = now; g_throwCutT = -100;
            if (const int n = g_dbgForceCut.load(); n > 0 && now >= g_dbgCutSuppress && ++dbgThrows % n == 0) dbgCutAt = now + g_dbgForceCutMs.load() / 1000.0;
        }
        else if (FhIsSealAct(prev) && id != 0xFFFF) {  // pc2 #59533: normal 28FD -> 28FB (a FastThrow id); straight to e.g. 0x271F = cut by a hit
            bool ft = false;
            for (int i = 0, n = g_ftN.load(); !ft && i < n; ++i) ft = g_ftActs[i].load() == id;
            if (!ft) { g_throwCutT = now; g_throwCutAct = id; }
        }
        // human #58738: some yokai cores (30744, bottom slot) throw with 0x28FB only, never 0x28FD; any FastThrow throw id counts as the seal throw
        else for (int i = 0, n = g_ftN.load(); i < n; ++i) if (g_ftActs[i].load() == id) { g_sealEdgeT = now; break; }
        if (id != 0xFFFF && UseFamilyAct(prev) && !UseFamilyAct(id)) g_throwDoneT = now;
        if (g_fhActLog.load()) {
            if ((int64_t)now != sec) { sec = (int64_t)now; inSec = 0; }
            if (++inSec <= 20 || edge) Log("FormHide=3 player action 0x%X -> 0x%X%s t=%.3f", prev, id, edge ? " (seal action)" : "", now);
        }
    } else if (id == 0xFFFFFFFF) {
        last = id;
    }
    if (g_fhActLearn.load() && cap && capT != learnedFor && now - capT < 1.0) {
        learnedFor = capT;
        int best = -1;
        double bestD = 9;
        bool knownNear = false;  // pc #56639: FastThrow ends the throw early, so an attack nearer 1.27 s got learned (0x7ED); a known seal act wins
        for (int k = 0; k < 16 && k < hn; ++k) {
            const auto& h = hist[(hn - 1 - k) % 16];
            if (capT - h.t >= 0 && capT - h.t <= 2.5 && FhIsSealAct(h.id)) knownNear = true;
        }
        for (int k = 0; k < 16 && k < hn && !knownNear; ++k) {
            const auto& h = hist[(hn - 1 - k) % 16];
            const double gap = capT - h.t;
            if (gap < 0.6 || gap > 2.0 || h.id == 0xFFFF) continue;
            const double d = gap > 1.27 ? gap - 1.27 : 1.27 - gap;
            if (d < bestD) { bestD = d; best = (hn - 1 - k) % 16; }
        }
        if (best >= 0) {
            const uint32_t cand = hist[best].id;
            const bool known = FhIsSealAct(cand);
            if (!known && !g_fhActLearned.load()) g_fhActLearned.store(cand);
            Log("FormHide=3 seal action learn: capture %llX, action 0x%X started %.3f s before it (%s) learned=0x%X", (unsigned long long)cap, cand,
                capT - hist[best].t, known ? "already known" : "new", g_fhActLearned.load());
        } else {
            Log("FormHide=3 seal action learn: capture %llX, no player action start 0.6..2.0 s before it", (unsigned long long)cap);
        }
    }
    return edge;
}
// pc #55953 / ally #55928: experimental full-blend + root-multiplier hold.
// Keep the native +240 fade controller intact (FE37A0 consumes its +248).
struct Fh4State {
    uint64_t owner = 0, seal = 0, root = 0;
    double started = 0, capT = -1, nextLog = 0, nextShellLog = 0;
    uint8_t hide = 0;
    float blend = 0, multiplier = 0, fade = 1;
    uint64_t sealRoot = 0;  // pc #56435: seal's model root, refreshed by the tick at 10 Hz (hooks used to walk the actor table per call)
    double nextSealPoll = 0;
    bool fromSpawn = false;  // pc #56910: seal bound from the spawn hit, not a FormSlot0 capture
    bool keepSeal = false;  // #66107: the begin kept its first armed seal over a later capture -> a newer capture is not a capture-change
    int follow = -1;  // pc #56910 FormFollowSeal: -1 undecided (auto probe), 0 pin seal to player, 1 player follows seal
    float sealP0[4] = {};
    double followT0 = 0;
    bool steer = false;  // human #130495: yokai body left its spawn spot, left stick steers
    float steerD = 0;    // farthest cm the body moved from that spot this form
    float steerP0[4] = {};  // human #130536: body spawn, not the attack root and not the follow probe
    bool steerHave = false;
    bool steerAtkNoted = false;  // one log per form while the attack moves the spot and the body is not idle
    float steerRoot0[4] = {};    // human #130619: chr+0x110 at the first sample, not slid during the attack
    float steerRootD = 0;        // farthest cm that root moved from steerRoot0
    bool steerRootHave = false;
};
Fh4State g_fh4;
// human #140988: the yokai body's ground height for FormFollowGroundTarget / FormFollowGroundRestore
static bool FormFollowGroundBody() {  // true = the yokai body was read live this call
    const uint64_t seal = g_fh4.seal;
    float b[4] = {};
    if (!seal || FormHideSealPresent(ActorTableGlobal(), seal) != 1 || !FormSteerBodyPos(seal, b)) return false;
    if (!g_followGround.bodyHave) Log("FormFollow ground: yokai body at Y %.1f (start %.1f) t=%.3f", b[1], g_followGround.y, Now());
    g_followGround.bodyY = b[1]; g_followGround.bodyHave = true;
    return true;
}
bool PickFormActive() { return g_fh4.owner != 0; }
bool FormSealContinuation(uint64_t actor) { return actor && g_fh4.owner && actor == g_fh4.seal; }
// pc #56938 (human #56933): no attacks or items while FormHide=4 owns the player (press/capture -> restore). [Spirit] FormBlockPad = XInput
// button mask dropped from the game's XInputGetState for that window (default 0xFF4F = every button except Start, Back and R3: attacks,
// items, dodge/sprint, d-pad, guard), FormBlockRT=1 zeroes both triggers, FormBlockLS=1 zeroes the left stick (no walking; pc #56964 /
// human #56935: no actions at all, camera free -> right stick untouched). The IAT slot is taken on the FIRST form start, not at load, so this hook sits outside EngineFix's PadLatency/VPad hooks
// and also masks the harness pipe pad. Keyboard (DirectInput) is not masked. 0 = off.
std::atomic<int> g_fbMask{0xFF4F}, g_fbRT{1}, g_fbLS{1};
// GH #332: [Spirit] FormShortcutTabs = 1 (default): the shortcut-tab chord (RB held + d-pad LEFT / RIGHT) reaches the game during a
// form (common/form_tab_chord.h); RB alone, a bare d-pad press (a soul core use) and every other masked button stay hidden. 0 = off.
std::atomic<int> g_fbTabs{1};
formtab::State g_fbTab[4];
// human #122288: [Spirit] FormCrouchCancel = window in ms (default 200 per human #122339, 0 = off). From the soul-core press (d-pad LEFT/DOWN edge or the
// game's accept) until press + window, FormBlockPad lets L3 (0x0040) and the left stick through, so the game's own crouch (and its seal
// cancel) is never masked. FccPadTick (below) decides the cancel itself.
std::atomic<int> g_fccMs{200};  // human #122339: 200 ms default
std::atomic<ULONGLONG> g_fccPassUntil{0};  // GetTickCount64 deadline of the left-stick pass-through window
// human #122339: the crouch press inside the window only cancels - the game never sees it (no real crouch). L3 is eaten from the press
// until press + window, and a press that went down inside the window stays eaten until it is released.
std::atomic<ULONGLONG> g_fccEatUntil{0};
bool g_fccEatHeld[4] = {};
std::atomic<long> g_fccEaten{0};
std::atomic<bool> g_fbActive{false};
std::atomic<long> g_fbDropped{0};
std::atomic<ULONGLONG> g_fbSince{0};  // safety: never mask longer than 30 s even if the restore never runs
// ally #57627 (human #57621): [Spirit] FormStyleSwitch=1 - a samurai<->ninja style shift pressed during the form is remembered (the
// pad stays masked, the form is not disturbed) and replayed right after the form ends, so the player comes back in the new style.
// The chord is replayed as pressed: RT alone (Type A: RT tap) or RT held + A (Type E / Nioh 2 layout: RT+A). RT+B/X/Y (burst break,
// guardian skills) are ignored. Each style press toggles the queue (two presses = no change). Tracked per XInput user (ally has the
// built-in pad and the virtual pad, read in turn every frame). 0 = off.
std::atomic<int> g_fbStyle{1};
// human #58381: [Spirit] FormStyleLive=1 - the style chord (RT, and A while RT is held) is NOT masked during the form, so the game can
// switch at once (the replay after a DOWN form landed 1-2 s late: the game ignores it while the player recovers). At the form end the
// replay only runs if the style did not change live. 0 = mask it and replay (old way).
std::atomic<int> g_fbStyleLive{1};
// human #58422: the style switch's own effect (flash on the hidden player) ruins the form visuals -> [Spirit] FormStyleFxHide=1: while a
// form is up, every effect the game creates ON THE PLAYER within FormStyleFxHideMs of a style chord is moved far below the floor
// (no id list: whatever the switch spawns, also on new styles/cores). 0 = off.
std::atomic<int> g_fbStyleFx{1}, g_fbStyleFxMs{1000};
std::atomic<double> g_fbStyleT{-1e9};
std::atomic<int> g_fbStyleQ{0}, g_fbInjUser{0};  // queued chord: 0 none, 1 RT tap, 2 RT+A
struct FbUserSt { bool rt = false, chordA = false, other = false; ULONGLONG lastRt = 0; };
FbUserSt g_fbUser[4];
std::atomic<ULONGLONG> g_fbInjT0{0};
std::atomic<int> g_fbStyle0{-1}, g_fbTries{0};  // human #58307: style (chr+A95C, 0 samurai / 1 ninja) at the form end, replay attempts
uint64_t FkPlayer();
std::atomic<int> g_styleFree{-1}, g_fbPressStyle{-1}, g_fbPressArm{-1};  // human #58330: style read outside forms (A95C is not the real style mid-form)
int FbStyleNow() { const uint64_t pl = FkPlayer(); uint32_t v = 0; return pl && Rd(pl + ActorHiOff(0xA95C), v) && v <= 1 ? (int)v : -1; }
using FbXGet = DWORD(WINAPI*)(DWORD, void*);
FbXGet g_fbPrev = nullptr;
struct FbPad { WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; };
struct FbState { DWORD packet; FbPad pad; };
DWORD WINAPI HkFormBlockPad(DWORD user, void* st) {
    const DWORD r = g_fbPrev ? g_fbPrev(user, st) : ERROR_DEVICE_NOT_CONNECTED;
    if (r == ERROR_SUCCESS && st && user < 4) {  // human #122339: eat the crouch-cancel L3 (form up or not)
        FbState* s = (FbState*)st;
        if (s->pad.buttons & 0x0040) {
            if (g_fccEatHeld[user] || GetTickCount64() < g_fccEatUntil.load(std::memory_order_relaxed)) {
                if (!g_fccEatHeld[user]) { g_fccEatHeld[user] = true; g_fccEaten.fetch_add(1, std::memory_order_relaxed); }
                s->pad.buttons &= (WORD)~0x0040;
            }
        } else g_fccEatHeld[user] = false;
    }
    if (r == ERROR_SUCCESS && st && g_fbActive.load(std::memory_order_relaxed) && GetTickCount64() - g_fbSince.load(std::memory_order_relaxed) < 30000) {
        FbState* s = (FbState*)st;
        if (g_fbStyle.load(std::memory_order_relaxed) && user < 4) {  // ally #57627: watch for a style shift chord (raw, before masking)
            FbUserSt& u = g_fbUser[user];
            const ULONGLONG now = GetTickCount64();
            const bool rt = s->pad.rt > 128;
            if (rt) { if (!u.rt) { u.rt = true; u.chordA = false; u.other = false; } u.lastRt = now; }
            if (u.rt) {
                if ((s->pad.buttons & 0x1000) && !u.chordA && !u.other) g_fbStyleT.store(Now(), std::memory_order_relaxed);  // human #58445: the switch fires on A
                if (s->pad.buttons & 0x1000) u.chordA = true;   // XINPUT_GAMEPAD_A
                if (s->pad.buttons & 0xE000) u.other = true;    // B / X / Y: burst break or guardian skill, not a style shift
            }
            if (!rt && u.rt && now - u.lastRt >= 60) {  // released for 60 ms: a read in between that misses RT is not a release
                u.rt = false;
                if (!u.other) {
                    const int c = u.chordA ? 2 : 1, q = g_fbStyleQ.load() ? 0 : c;
                    g_fbStyleQ.store(q); g_fbInjUser.store((int)user);
                    Log("FormStyleSwitch: %s during the form (pad %u) -> %s", c == 2 ? "RT+A" : "RT tap", user, q ? "queued" : "cancelled");
                }
            }
        }
        const BYTE rawRt = s->pad.rt; const WORD rawA = s->pad.buttons & 0x1000, rawB = s->pad.buttons;
        WORD m = (WORD)g_fbMask.load(std::memory_order_relaxed);
        const bool trig = g_fbRT.load(std::memory_order_relaxed);
        bool ls = g_fbLS.load(std::memory_order_relaxed);
        if (std::abs((int)s->pad.lx) > 7849 || std::abs((int)s->pad.ly) > 7849) g_formStickAt.store(GetTickCount64(), std::memory_order_relaxed);  // TASK #138833
        if (GetTickCount64() < g_fccPassUntil.load(std::memory_order_relaxed)) ls = false;  // human #122288 window: stick free; L3 eaten above (#122339)
        if ((s->pad.buttons & m) || (trig && (s->pad.rt || s->pad.lt)) || (ls && (s->pad.lx || s->pad.ly))) g_fbDropped.fetch_add(1, std::memory_order_relaxed);
        s->pad.buttons &= (WORD)~m;
        if (g_fbTabs.load(std::memory_order_relaxed) && user < 4) s->pad.buttons |= (WORD)(formtab::Step(g_fbTab[user], rawB) & rawB);  // GH #332
        if (trig) { s->pad.rt = 0; s->pad.lt = 0; }
        if (ls) { s->pad.lx = 0; s->pad.ly = 0; }
        if (g_fbStyle.load(std::memory_order_relaxed) && g_fbStyleLive.load(std::memory_order_relaxed) && rawRt > 128) {  // human #58381
            s->pad.rt = rawRt; s->pad.buttons |= rawA;
        }
    } else if (r == ERROR_SUCCESS && user == 0 && !g_fbActive.load(std::memory_order_relaxed) && !g_fbInjT0.load(std::memory_order_relaxed)) {
        static ULONGLONG nextRd = 0; const ULONGLONG t = GetTickCount64();
        if (t >= nextRd) { nextRd = t + 50; const int v = FbStyleNow(); if (v >= 0) g_styleFree.store(v); }
    }
    if (r == ERROR_SUCCESS && st && !g_fbActive.load(std::memory_order_relaxed) && g_fbInjT0.load(std::memory_order_relaxed) && (int)user == g_fbInjUser.load()) {  // ally #57627: replay
        const ULONGLONG t0 = g_fbInjT0.load(), t = GetTickCount64();
        const int c = g_fbStyleQ.load();
        FbState* s = (FbState*)st;
        // human #58373: 800 ms between tries made the switch land 1-2 s after the form (felt like a late queued switch). Now a short
        // pulse every 400 ms (RT 30..150, A 60..120), style checked from 150 ms on, so it lands on the first frame the game accepts it.
        if (t >= t0 + 150) {  // human #58307: the game often drops the replay (player not actionable yet) -> confirm via chr+A95C, retry
            const int cur = FbStyleNow(), s0 = g_fbStyle0.load();
            if (s0 < 0 || cur < 0 || cur != s0) {
                Log("FormStyleSwitch: %s after try %d (style %d -> %d) t=%.3f", s0 < 0 || cur < 0 ? "done, style unreadable" : "style changed", g_fbTries.load(), s0, cur, Now());
                g_fbInjT0.store(0); g_fbStyleQ.store(0);
            } else if (t >= t0 + 400) {
                if (g_fbTries.load() < 8) { g_fbTries.fetch_add(1); g_fbInjT0.store(t); Log("FormStyleSwitch: style still %d, retry %d t=%.3f", cur, g_fbTries.load(), Now()); }
                else { Log("FormStyleSwitch: style still %d after %d tries - gave up", cur, g_fbTries.load()); g_fbInjT0.store(0); g_fbStyleQ.store(0); }
            }
        }
        else if (t >= t0 + 30) {     // RT held 30..150 ms after the try starts
            s->pad.rt = 255;
            if (c == 2 && t >= t0 + 60 && t < t0 + 120) s->pad.buttons |= 0x1000;  // + A while RT is held
        }
    }
    if (r == ERROR_SUCCESS && st) {  // #83466: replay of a press that was queued during the old seal's ghost exit
        if (const WORD b = pressq::Buttons(g_pressQ, GetTickCount64())) ((FbState*)st)->pad.buttons |= b;
    }
    return r;
}
void** FbXInputSlot() {
    if (!ControllerFeaturesOn()) return nullptr;
    uint8_t* base = (uint8_t*)g_img.base;
    __try {
        auto nt = (IMAGE_NT_HEADERS64*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
        const IMAGE_DATA_DIRECTORY& dd = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        if (!dd.VirtualAddress) return nullptr;
        for (auto d = (IMAGE_IMPORT_DESCRIPTOR*)(base + dd.VirtualAddress); d->Name; ++d) {
            const char* dll = (const char*)(base + d->Name);
            if (_strnicmp(dll, "xinput", 6) != 0 || !d->OriginalFirstThunk || !d->FirstThunk) continue;
            const bool ord2 = _strnicmp(dll, "xinput1_", 8) == 0;
            auto names = (IMAGE_THUNK_DATA64*)(base + d->OriginalFirstThunk);
            auto iat = (void**)(base + d->FirstThunk);
            for (int i = 0; names[i].u1.AddressOfData; ++i) {
                const ULONGLONG e = names[i].u1.AddressOfData;
                if (IMAGE_SNAP_BY_ORDINAL64(e)) { if (ord2 && IMAGE_ORDINAL64(e) == 2) return &iat[i]; }
                else if (!strcmp(((IMAGE_IMPORT_BY_NAME*)(base + e))->Name, "XInputGetState")) return &iat[i];
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return nullptr;
}
// #81339: PadButtons() asks xinput's export, which the pipe pad (game IAT patch) never reaches; the pick reads the game's import
// instead (the one below any FormBlockPad hook: no masking / style injection), falling back to PadButtons().
int PickMenuGate() {
    using Fn = int (*)();
    static const Fn f = [] { HMODULE m = N3ModW(L"Nioh3EngineFix"); return m ? (Fn)GetProcAddress(m, "Nioh3EngineFix_GameMenuGate") : nullptr; }();
    return f ? f() & 3 : 0;
}
WORD PickPadButtons() {
    static void** slot = FbXInputSlot();
    FbXGet f = g_fbPrev ? g_fbPrev : (slot ? (FbXGet)*slot : nullptr);
    if (!f || f == (FbXGet)&HkFormBlockPad) return PadButtons(nullptr, nullptr);
    struct { DWORD pkt; WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; } st = {};
    for (DWORD u = 0; u < 4; ++u) if (f(u, &st) == 0) return st.buttons;
    return PadButtons(nullptr, nullptr);  // #81425: import sees no pad: the export path (Proton / real pad) decides
}
// pc #97485: EngineFix's PadDebug row asks whether FormBlockPad is hiding the pad from the game right now (same test as HkFormBlockPad).
extern "C" __declspec(dllexport) int Nioh3BossRematch_PadBlockActive() {
    return g_fbActive.load(std::memory_order_relaxed) && GetTickCount64() - g_fbSince.load(std::memory_order_relaxed) < 30000 ? 1 : 0;
}
// human #122339: the hook install, shared by the first form start and the crouch-cancel press (L3 must be eaten before any form).
bool FbEnsureHooked() {
    static bool hooked = false, tried = false;
    if (!tried) {
        tried = true;
        void** slot = FbXInputSlot();
        DWORD old = 0, t = 0;
        if (slot && *slot && VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old)) {
            g_fbPrev = (FbXGet)*slot;  // published before the swap so the hook never calls a null original
            InterlockedExchangePointer(slot, (void*)&HkFormBlockPad);
            VirtualProtect(slot, sizeof(void*), old, &t);
            hooked = true;
        }
        Log("FormBlockPad: %s mask=%04X triggers=%d leftStick=%d", hooked ? "XInputGetState hooked (outermost)" : "no XInputGetState import - off", g_fbMask.load(), g_fbRT.load(), g_fbLS.load());
    }
    return hooked;
}
void FormBlockSet(bool on) {
    if (!g_fbMask.load() && !g_fbRT.load() && !g_fbLS.load()) return;
    const bool hooked = on ? FbEnsureHooked() : g_fbPrev != nullptr;
    if (!hooked || g_fbActive.exchange(on) == on) return;
    if (on) { g_fbPressStyle.store(g_fbPressArm.load() >= 0 ? g_fbPressArm.load() : g_styleFree.load()); g_fbDropped.store(0); g_fbSince.store(GetTickCount64()); g_fbStyleQ.store(0); g_fbInjT0.store(0);
        for (auto& u : g_fbUser) u.rt = true, u.chordA = false, u.other = true, u.lastRt = GetTickCount64();  // an RT held at the press is not a style shift
        for (auto& tb : g_fbTab) formtab::Reset(tb);  // GH #332: a d-pad held at the form start counts as pressed without RB
        for (DWORD u = 0; u < 4; ++u) g_fbTab[u].eaten = formtab::kTabs;
        Log("FormBlockPad: all actions + walking blocked (camera free) t=%.3f", Now()); }
    else {
        Log("FormBlockPad: released, %ld blocked pad reads t=%.3f", g_fbDropped.load(), Now());
        const int live = FbStyleNow(), ps = g_fbPressStyle.load();
        if (g_fbStyle.load() && g_fbStyleQ.load() && g_fbStyleLive.load() && ps >= 0 && live >= 0 && live != ps) {  // human #58381
            Log("FormStyleSwitch: switched live during the form (style %d -> %d), no replay t=%.3f", ps, live, Now());
            g_fbStyleQ.store(0);
        }
        if (g_fbStyle.load() && g_fbStyleQ.load()) {  // ally #57627: replay the chord 50..250 ms after the form ends
            g_fbStyle0.store(g_fbPressStyle.load() >= 0 ? g_fbPressStyle.load() : FbStyleNow()); g_fbTries.store(1);
            g_fbInjT0.store(GetTickCount64());
            Log("FormStyleSwitch: replaying the style shift (%s, pad %d, style %d) at the form end t=%.3f", g_fbStyleQ.load() == 2 ? "RT+A" : "RT tap", g_fbInjUser.load(), g_fbStyle0.load(), Now());
        }
    }
}
// pc #56435: per-second cost counters (hook calls, real writes, QPC ticks inside our code, game ticks = frames)
struct Fh4Perf { std::atomic<long> parts{0}, mult{0}, alpha{0}, writes{0}, ticks{0}; std::atomic<long long> qpc{0}; };
Fh4Perf g_fh4Perf;
struct Fh4Timer { long long t0 = (long long)Qpc(); ~Fh4Timer() { g_fh4Perf.qpc.fetch_add((long long)Qpc() - t0); } };
// Heap fields: plain SEH write, and only when the value differs (no VirtualQuery/VirtualProtect, no needless store).
template <class T>
static bool Fh4Set(uint64_t a, T v) {
    T cur{};
    if (!Rd(a, cur)) return false;
    if (cur == v) return true;
    __try { *(volatile T*)a = v; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    g_fh4Perf.writes.fetch_add(1);
    return true;
}
SRWLOCK g_fh4Lock = SRWLOCK_INIT;
std::atomic<bool> g_fh4Ready{false}, g_fh4Fault{false};
void* g_fh4PartsOrig = nullptr;
void* g_fh4MultiplierOrig = nullptr;
void* g_fh4AlphaOrig = nullptr;

// human #58205: the player's own k8/k6 before the start fade-out (PlayerFadeOut), so FormHide never adopts the faded 0 as the restore value
float g_plOutK8 = 0.f, g_plOutK6 = 0.f;
// All helpers below run with g_fh4Lock held. No stale-root restore on replacement.
void Fh4Restore(uint64_t player) {
    if (g_fh4.steer) g_fbLS.store(g_fbLSIni);  // human #130495: next form blocks the stick again
    FormBlockSet(false);  // input comes back even when the hide restore below has to retry
    bool ok = true;
    if (player == g_fh4.owner && player == FkPlayer()) {
        if (!FormFollowGroundRestore(player)) ok = false;
        uint64_t root = 0; float current = 0; uint8_t h = 0;
        if (!Rd(player + 0x20, root)) ok = false;
        else if (root && root == g_fh4.root) {
            if (!Rd(root + 0x3A8, current)) ok = false;
            else if (current == 0 && !Fh4Set(root + 0x3A8, g_fh4.multiplier)) ok = false;
            if (!Rd(root + 0x248, current)) ok = false;
            else if (current == 0 && !Fh4Set(root + 0x248, g_fh4.fade)) ok = false;
        }
        const uint32_t ho = g_fh4HideOff.load(), bo = g_fh4BlendOff.load();
        if (!Rd(player + ho, h)) ok = false;
        else if (h == 1 && !Fh4Set(player + ho, g_fh4.hide)) ok = false;
        if (!Rd(player + bo, current)) ok = false;
        else if (current == 1.f && !Fh4Set(player + bo, g_fh4.blend)) ok = false;
    }
    Log("FormHide=4 restore owner=%llX current=%llX root=%llX ok=%d",
        (unsigned long long)g_fh4.owner, (unsigned long long)player, (unsigned long long)g_fh4.root, ok);
    if (!ok) { g_fh4Fault.store(true); return; } // retain backup for retry
    if (FormSteerForCore(g_fh4.seal) && g_fh4.owner && !g_fh4.steer && (g_fh4.steerD > 0.5f || g_fh4.steerAtkNoted || g_fh4.steerRootD > 0.5f))
        Log("FormSteer: stick stayed off (body %.0f cm, root %.0f cm, need %d, travel %d, attack-only=%d)",
            g_fh4.steerD, g_fh4.steerRootD, g_formSteerCm.load(), g_formSteerTravelCm.load(), g_fh4.steerAtkNoted ? 1 : 0);
    g_fh4 = {}; g_fhEnd.active = false; g_followGround = {};
}
bool Fh4ClampRoot(uint64_t chr, uint64_t root, bool nativeFresh) {
    uint64_t actual = 0;
    if (!chr || chr != g_fh4.owner || chr != FkPlayer() || !root ||
        !Rd(chr + 0x20, actual) || actual != root) return false;
    // #56154: the seal chr is captured ~1.2 s after the press, before its model root exists;
    // a missing/unknown seal is the end-reason's job, so only refuse a real shared root here.
    if (g_fh4.sealRoot && g_fh4.sealRoot == root) return false;
    float k8 = 0;
    if (!Rd(root + 0x3A8, k8) || !std::isfinite(k8)) return false;
    // ally #56104: k6=[root+248]=0 also hides slots 6/16-19 (dark throw layer, head, weapon) that k8=0 leaves.
    float k6 = 0;
    if (!Rd(root + 0x248, k6) || !std::isfinite(k6)) return false;
    if (!g_fh4.root) {
        g_fh4.root = root; g_fh4.multiplier = k8; g_fh4.fade = k6;
        if (k8 == 0 && g_plOutK8 > 0) g_fh4.multiplier = g_plOutK8;  // human #58205: faded out by us, not by the game
        if (k6 == 0 && g_plOutK6 > 0) g_fh4.fade = g_plOutK6;
    }
    else if (g_fh4.root != root) return false; // do not adopt a new model while holding the old one
    else {
        if (nativeFresh || k8 != 0) g_fh4.multiplier = k8;
        if (k6 != 0) g_fh4.fade = k6;
    }
    const int m = g_fh4Mask.load();
    return (!(m & 4) || Fh4Set(root + 0x3A8, 0.f)) && (!(m & 8) || Fh4Set(root + 0x248, 0.f));
}
// pc #56223: the seal yokai fades itself out ~5 s after its spawn: its own model root fade [[seal+20]+248] goes 1 -> 0 at +5.0..+5.5 s
// (ally trace, B440/B444/+3A8 of the seal never change), then it asks for despawn at +5.7 s (held by SealDefer). Nobody was visible from
// then until the SealDefer deadline. [Spirit] FormSealKeep=1 (default) holds the seal root +248 at 1.0 while FormHide=4 owns a captured
// seal that is still in the actor table, with its own root (never the player's).
std::atomic<int> g_fhSealKeep{1};
// human #140631 (TASK #140634/#140408), default raised #177825: [Spirit] SealBodyOpacity=<0..100> (default 80). The transformed yokai body is drawn at this opacity
// for the whole form, every core alike: the hold value of its own model root fade [[seal+20]+248] (the fade it vanishes with) is 0.80
// instead of 1.0, the start fade-in ramps 0 -> 0.80 and the exit fade starts from it. Body only: effects/projectiles are not this root.
// 100 = the game's full body. Re-read from the ini file every 0.5 s (FormSteerPoll), so an edit applies in the running game.
std::atomic<int> g_sealBodyPct{80};
static float SealBodyAlpha() { const int p = (std::clamp)(g_sealBodyPct.load(std::memory_order_relaxed), 0, 100); return p / 100.f; }
uint64_t PressPrimarySeal(double* at);
bool NativeSealExitReady(uint64_t seal, double captureAt, uint64_t player);
bool g_nativeExitPending = false;

// pc #57569 (human #57567): [Spirit] SealGhostExit=1 (with SealEndOnHit): a despawn at the last hit also kills the yokai's projectiles / hit
// effects. Instead, at the last-hit close the form ends (FormHide4Tick reason "ghost-exit": Fh4Restore = player visible + input back, pin and
// follow stop) while the seal lives on, invisible (its model root fade [[seal+20]+248] held at 0, the same fade it uses to vanish by itself,
// ally #56223), at SealTailSpeed until its own despawn, so everything it already threw keeps flying and hitting.
std::atomic<int> g_ghostOn{0};
std::atomic<double> g_ghostReqAt{0};  // human #58053: smoke first, the player shows SealExitRevealMs later
std::atomic<uint64_t> g_ghostReq{0};   // seal whose form should end now (set by SealEndOnHitTick, consumed by FormHide4Tick)
std::atomic<uint64_t> g_ghostSeal{0};  // seal held invisible until it leaves the actor table
bool PickGhostAlive() { return g_ghostSeal.load() != 0; }
std::atomic<double> g_ghostT{0};
// pc #59670 (pc2 #59665): seal whose form must end now whatever the end settings are (FormCapTick at FormMaxSec, SealEndOnIdle when the
// queued despawn did not take). Consumed by FormHide4Tick: the form ends, the seal is held invisible (g_ghostSeal) until it really leaves.
std::atomic<uint64_t> g_fh4ForceEnd{0};
const char* g_fh4ForceWhy = "forced";
int SealQueueDespawn(uint64_t cap);
// human #58146: the smoke covers the swap. Start (LEFT press): our smoke at once (SealCoverSmoke=1), the player is hidden FormHideDelayMs
// later and the yokai body is held invisible until SealShowMs after the press (then fades in over 150 ms). Exit: the smoke, the yokai
// hidden SealExitYokaiHideMs later, the player back SealExitRevealMs after the smoke (never before the yokai is gone).
std::atomic<int> g_coverOn{1}, g_sealShowMs{400}, g_ghostHideMs{0};
std::atomic<double> g_coverT{0}, g_sealShowAt{0}, g_ghostHideAt{0};
// human #58173: the exit smoke starts while the yokai still attacks (SealExitSmokeAtMs after the press, or when its last hit burst opens,
// whichever first); at the last-hit close it fades out (SealGhostFadeMs) and the player's body fades in over SealPlayerFadeMs.
std::atomic<int> g_exitSmokeAtMs{1450}, g_plFadeMs{250}, g_exitLeadMs{600}, g_lastHitGraceMs{150};  // lead: human #60302 natural-end exit smoke
std::atomic<int> g_exitAtLastHitMs{0};  // #81898: last burst OPEN + offset; -9999 restores close-based exit
// human #107984/#107991: [Spirit] SealExitOnHelperMs (-1 = off). A hit burst whose source is a separate spawned actor (not the bound seal)
// means the yokai handed its attack to a projectile/helper; the form ends this many ms after that burst opens. The seal hides as before,
// the helper is NOT ghosted, so its projectiles stay visible and finish the attack. No per-core table.
std::atomic<int> g_exitOnHelperMs{150};  // live test #108072: 150 ms
// TASK #135613: [Spirit] SealExitEndPct (0..100, default 90, 0 = off): a hit count that is not a certain data count exits no earlier than
// this % of the core's attack duration (seal_data_hits.h SdhExitAtMs). Atomic: the Soul core tuning page changes it live.
std::atomic<int> g_exitEndPct{90};
// TASK #141441: [Spirit] SealExitZero (default 1, 0 = off): turn back on the tick the last hitbox closed and the last thrown actor is gone,
// once the seal's own action data has nothing left (SdhSealSourcesDone). Releases the EndPct / idle hold. Same rule for every core.
std::atomic<int> g_exitZero{1};
// TASK #135803: [Spirit] SealExitSettleMs (default 200, -1 = off): the EndPct hold ends this long after the last hit closes once the
// game data says every hit is in (seal_data_hits.h SdhHitsSettled). Atomic: the Soul core tuning page changes it live.
std::atomic<int> g_exitSettleMs{200};
// TASK #136113: after the last hit / projectile closes, turn back this many ms later, even while EndPct would hold for the yokai's idle.
// -1 = off (the older hold). TASK #141441: default 0 (was 700): a certain count turns back on the tick its last hit closes.
std::atomic<int> g_exitAfterShotMs{-1};
std::atomic<double> g_plFadeT0{0};
std::atomic<uint64_t> g_plFadeChr{0};
uint64_t g_plFadeRoot = 0; float g_plFadeK8 = 1.f, g_plFadeK6 = 1.f;
void PlayerFadeIn(uint64_t chr) {  // multiplier hook, after the game's own write
    const double t0 = g_plFadeT0.load(std::memory_order_relaxed);
    if (t0 <= 0 || chr != g_plFadeChr.load(std::memory_order_relaxed)) return;
    const double f = (Now() - t0) * 1000.0 / (g_plFadeMs.load() > 0 ? g_plFadeMs.load() : 1);
    uint64_t root = 0;
    if (f >= 1 || !Rd(chr + 0x20, root) || root != g_plFadeRoot) { g_plFadeT0.store(0); return; }
    float k8 = 0, k6 = 0;
    if (Rd(root + 0x3A8, k8) && k8 > g_plFadeK8 * f) { const float v = (float)(g_plFadeK8 * (f > 0 ? f : 0)); WrBytes(root + 0x3A8, &v, 4); }
    if (Rd(root + 0x248, k6) && k6 > g_plFadeK6 * f) { const float v = (float)(g_plFadeK6 * (f > 0 ? f : 0)); WrBytes(root + 0x248, &v, 4); }
}
// human #58203/#58205: the start mirrors the exit: the player's body fades out inside the start smoke (SealPlayerOutAtMs after the press,
// over SealPlayerOutMs) before FormHide hides it; the yokai then fades in over SealShowFadeMs (was a fixed 150 ms).
extern std::atomic<int> g_runFadeMs;
extern std::atomic<double> g_runFadeAt;
std::atomic<int> g_plOutAtMs{150}, g_plOutMs{250}, g_showFadeMs{250};
std::atomic<double> g_plOutT0{0};
std::atomic<uint64_t> g_plOutChr{0};
void PlayerFadeOut(uint64_t chr) {  // multiplier hook, after the game's own write; holds 0 until FormHide takes over (or 1.5 s)
    const double t0 = g_plOutT0.load(std::memory_order_relaxed);
    if (t0 <= 0 || chr != g_plOutChr.load(std::memory_order_relaxed)) return;
    const double now = Now();
    const double rf = g_runFadeAt.load();  // human #61327: moving use -> fade from the accept over RunFadeMs
    const bool run = rf > 0 && t0 - rf < 1.0 && t0 - rf > -1.0 && now >= rf;
    if (now < t0 && !run) return;
    if (now - t0 > 1.5 || g_fh4.owner == chr) { g_plOutT0.store(0); return; }  // FormHide holds it hidden from here
    double f = run ? 1.0 - (now - rf) * 1000.0 / (g_runFadeMs.load() > 0 ? g_runFadeMs.load() : 1)
                   : 1.0 - (now - t0) * 1000.0 / (g_plOutMs.load() > 0 ? g_plOutMs.load() : 1);
    if (f < 0) f = 0;
    uint64_t root = 0;
    if (!Rd(chr + 0x20, root) || !root) return;
    static double baseT = -1;
    float k8 = 0, k6 = 0;
    if (baseT != t0) {  // first frame of this fade: the game's own values
        baseT = t0; g_plOutK8 = Rd(root + 0x3A8, k8) && std::isfinite(k8) ? k8 : 0.f; g_plOutK6 = Rd(root + 0x248, k6) && std::isfinite(k6) ? k6 : 0.f;
        Log("SealCover: player fade-out from k8 %.3f k6 %.3f over %d ms t=%.3f", g_plOutK8, g_plOutK6, g_plOutMs.load(), now);
    }
    if (Rd(root + 0x3A8, k8) && std::isfinite(k8) && k8 > g_plOutK8 * f) { const float v = (float)(g_plOutK8 * f); WrBytes(root + 0x3A8, &v, 4); }
    if (Rd(root + 0x248, k6) && std::isfinite(k6) && k6 > g_plOutK6 * f) { const float v = (float)(g_plOutK6 * f); WrBytes(root + 0x248, &v, 4); }
}
void CoverStartSmoke(uint64_t player, double now);  // SealExitReplay section, game thread
// pc #57618 (human #57615): per-core exit smoke. Only cores listed in [Spirit] SealExitFxCore (hex list, default 5129B = Ibaraki LEFT) get it;
// every other core (DOWN A2ACB) keeps the plain ghost exit. For a listed core: SealGhostFadeMs > 0 ramps the seal root fade [[seal+20]+248]
// from its value at the last hit down to 0 over that time (the same fade the seal dissolves in with at its spawn, run backwards) instead of
// the instant 0, and SealExitFx=1 also spawns the SealExitFxId effects (on SealExitFxOwner) at the ghost exit.
uint32_t g_sxcCore[8] = {0x5129B, 0xA2ACB};  // human #58208: DOWN (traveling) A2ACB gets the same exit
int g_sxcN = 2, g_ghostFadeMs = 250;
std::atomic<int> g_formMaxSec{25};  // [Spirit] FormMaxSec (human #58729), 0 = off
bool g_sxcAll = true;  // human #58710: SealExitFxCore=all (default) gives every soul core the exit smoke, no id list to keep up
std::atomic<uint64_t> g_ghostFadeSeal{0};
float g_ghostFade0 = 1.f;
bool SealExitCore(uint32_t sid) {
    if (g_sxcAll) return sid != 0;
    for (int i = 0; i < g_sxcN; ++i) if (g_sxcCore[i] == sid) return true;
    return false;
}
// #82327: every actor of the exiting press retains its own fade and tail lifetime.
struct PressGhost { uint64_t actor=0, root=0; uint32_t key=0; double at=0, hideAt=0; float fade=1, tail=2, base=1, ramp=0; int fadeMs=0; };
// #108161: a helper exit keeps the hidden seal at its form speed (no x2 tail): the seal's x2 tail ended its life ~1.2 s early and the
// helper's last bursts (natural +5.4..6.2 s) never came (live 01:27: 3/3/3/2 bursts, despawn 3.7 s after exit vs 4-5 natural).
std::atomic<bool> g_ghostKeepSpeed{false};
SRWLOCK g_pressGhostLock = SRWLOCK_INIT;
std::vector<PressGhost> g_pressGhosts;
bool PressGhostGet(uint64_t actor, PressGhost& out) {
    bool found = false;
    AcquireSRWLockShared(&g_pressGhostLock);
    for (const auto& g : g_pressGhosts) if (g.actor == actor) { out = g; found = true; break; }
    ReleaseSRWLockShared(&g_pressGhostLock);
    if (!found || Now() - out.at > 20) return false;
    uint32_t key=0; uint64_t root=0;
    return Rd(actor,key) && key==out.key && Rd(actor+0x20,root) && root==out.root;
}
void PressGhostForget(uint64_t actor) {
    AcquireSRWLockExclusive(&g_pressGhostLock);
    g_pressGhosts.erase(std::remove_if(g_pressGhosts.begin(),g_pressGhosts.end(),
        [actor](const PressGhost& g){return g.actor==actor;}),g_pressGhosts.end());
    ReleaseSRWLockExclusive(&g_pressGhostLock);
}
void PressGhostBegin(const std::vector<uint64_t>& actors, bool smoke);
void PressGhostTick();
// TASK #138995 (crashes 11-26 4:01/4:17 pm, the second at Nioh3.exe+12B678 like #136075): #136075 only guarded PressGhostBegin. The ghost tick
// still wrote fade 0 into a seal whose actor-table walk came back unreadable (-1) - the table is mid-change exactly while a seal despawns - and
// the force-end / exit-smoke paths wrote with no check at all. One rule for every caller: a seal is written only while it is provably in the
// actor table (FormHideSealPresent == 1). GhostHideSealLive is for callers that already hold that proof or get chr from the game's own update.
void GhostHideSealLive(uint64_t seal);
void GhostHideSeal(uint64_t seal) {
    if (!seal || FormHideSealPresent(ActorTableGlobal(), seal) != 1) return;
    GhostHideSealLive(seal);
}
void GhostHideSealLive(uint64_t seal) {
    uint64_t sr = 0; float k6 = 1;
    if (!seal || !Rd(seal + 0x20, sr) || !sr || !Rd(sr + 0x248, k6) || k6 == 0.f) return;
    PressGhost ghost;
    if (PressGhostGet(seal, ghost)) {
        if (Now() < ghost.hideAt) return;
        const double f = ghost.fadeMs > 0 ? 1.0 - (Now()-ghost.at)*1000.0/ghost.fadeMs : 0;
        const float v = f > 0 ? (float)(ghost.fade*f) : 0.f;
        if (v < k6) WrBytes(sr+0x248,&v,4);
        return;
    }
    if (Now() < g_ghostHideAt.load(std::memory_order_relaxed)) return;  // human #58146: the yokai stays a moment inside the exit smoke
    float v = 0.f;
    if (g_ghostFadeMs > 0 && g_ghostFadeSeal.load(std::memory_order_relaxed) == seal) {
        const double f = 1.0 - (Now() - g_ghostT.load()) * 1000.0 / g_ghostFadeMs;
        if (f > 0) v = (float)(g_ghostFade0 * f);
        else g_ghostFadeSeal.store(0);
        if (v >= k6) return;  // never push it back up
    }
    WrBytes(sr + 0x248, &v, 4);
}
void Fh4KeepSeal() {
    if (!g_fhSealKeep.load() || !g_fh4.owner || !g_fh4.seal) return;
    if (FormHideSealPresent(g_fhEnd.actorGlobal, g_fh4.seal) != 1) return;
    uint64_t sr = 0; float k6 = 0;
    const float body = SealBodyAlpha();  // human #140631: held at SealBodyOpacity, not 1.0
    if (!Rd(g_fh4.seal + 0x20, sr) || !sr || sr == g_fh4.root || !Rd(sr + 0x248, k6) || !std::isfinite(k6) || std::fabs(k6 - body) < 1e-4f) return;
    if (WrBytes(sr + 0x248, &body, 4)) {
        static uint64_t logged = 0;
        if (logged != g_fh4.seal) { logged = g_fh4.seal; Log("FormSealKeep: seal %llX root %llX fade %.3f -> %.2f (SealBodyOpacity, held until the form ends) t=%.3f",
            (unsigned long long)g_fh4.seal, (unsigned long long)sr, k6, body, Now()); }
    }
}
// human #140631: with FormSealKeep=0 the game's own fade runs, but never above SealBodyOpacity
void Fh4CapSeal() {
    const float body = SealBodyAlpha();
    if (body >= 1.f || !g_fh4.owner || !g_fh4.seal || FormHideSealPresent(g_fhEnd.actorGlobal, g_fh4.seal) != 1) return;
    uint64_t sr = 0; float k6 = 0;
    if (!Rd(g_fh4.seal + 0x20, sr) || !sr || sr == g_fh4.root || !Rd(sr + 0x248, k6) || !std::isfinite(k6) || k6 <= body) return;
    WrBytes(sr + 0x248, &body, 4);
}
bool Fh4Apply(uint64_t chr) {
    if (!chr || chr != g_fh4.owner || chr != FkPlayer()) return false;
    uint64_t root = 0;
    if (!Rd(chr + 0x20, root) || !Fh4ClampRoot(chr, root, false)) return false;
    const int m = g_fh4Mask.load();
    const uint32_t ho = g_fh4HideOff.load(), bo = g_fh4BlendOff.load();
    return (!(m & 1) || Fh4Set(chr + ho, (uint8_t)1)) && (!(m & 2) || Fh4Set(chr + bo, 1.f));
}
void FormSizeApply(uint64_t seal, uint64_t player);  // TASK #143133, defined with its settings below
void FormSizeRestoreIfShrunk(uint64_t chr);
void FormSizeForget(uint64_t chr);  // regression #143392: the actor is gone, drop its entry unwritten
void HkFh4Parts(uint64_t chr) {
    g_fh4Perf.parts.fetch_add(1);
    if (!g_fh4.owner || chr != g_fh4.owner) { ((void(*)(uint64_t))g_fh4PartsOrig)(chr); return; }  // pc #56435: no lock for other actors
    {
    Fh4Timer tm;
    AcquireSRWLockExclusive(&g_fh4Lock);
    if (g_fh4.owner && chr == g_fh4.owner && !Fh4Apply(chr)) g_fh4Fault.store(true);
    ReleaseSRWLockExclusive(&g_fh4Lock);
    }
    // Before EFC30: b=1 makes ordinary alpha=0; k8=0 makes both special branches zero.
    ((void(*)(uint64_t))g_fh4PartsOrig)(chr);
    Fh4Timer tm;
    AcquireSRWLockExclusive(&g_fh4Lock);
    if (g_fh4.owner && chr == g_fh4.owner && !Fh4Apply(chr)) g_fh4Fault.store(true);
    ReleaseSRWLockExclusive(&g_fh4Lock);
}
// human #58146: the fresh seal (spawned after the LEFT press) stays invisible until g_sealShowAt, then fades in over 150 ms
void SealShowHold(uint64_t chr, double at) {
    const double now = Now(), ramp = (g_showFadeMs.load() > 0 ? g_showFadeMs.load() : 1) / 1000.0, press = g_coverT.load(std::memory_order_relaxed);
    if (now >= at + ramp) { g_sealShowAt.store(0); return; }
    if (!chr || chr == FkPlayer()) return;
    if (!(chr == g_fkSealChr.load() && g_fkSealT >= press - .05) && !(chr == g_fs0CapChr.load() && g_fs0CapT >= press - .05)) return;
    uint64_t sr = 0; float k6 = 0;
    if (!Rd(chr + 0x20, sr) || !sr || !Rd(sr + 0x248, k6) || !std::isfinite(k6)) return;
    const float v = now < at ? 0.f : (float)((now - at) / ramp) * SealBodyAlpha();  // human #140631: fades in to SealBodyOpacity
    if (k6 > v) WrBytes(sr + 0x248, &v, 4);
}
void HkFh4Multiplier(uint64_t chr, uint64_t root) {
    ((void(*)(uint64_t, uint64_t))g_fh4MultiplierOrig)(chr, root);
    g_fh4Perf.mult.fetch_add(1);
    PlayerFadeIn(chr);  // human #58173
    PlayerFadeOut(chr);  // human #58205
    if (const uint64_t fo = g_fh4.owner, fs = g_fh4.seal; fo && fs && chr == fs && chr != fo) FormSizeApply(chr, fo);  // TASK #143133 shrink big forms
    else FormSizeRestoreIfShrunk(chr);  // regression #143249: a form that ended (or a reused seal address) gets its own size back
    if (const double sa = g_sealShowAt.load(std::memory_order_relaxed); sa > 0) {
        SealShowHold(chr, sa);
        if (Now() < sa + g_showFadeMs.load() / 1000.0 && chr && chr == g_fh4.seal && chr != g_fh4.owner) return;  // no FormSealKeep (fade 1) while held / fading in
    }
    PressGhost pg;
    if (PressGhostGet(chr, pg)) { GhostHideSealLive(chr); return; }  // chr comes from the game's own update: live
    if (const uint64_t gs = g_ghostSeal.load(std::memory_order_relaxed); gs && chr == gs) { GhostHideSealLive(chr); return; }
    if (!g_fh4.owner || (chr != g_fh4.owner && chr != g_fh4.seal)) return;  // the seal call feeds FormSealKeep
    Fh4Timer tm;
    AcquireSRWLockExclusive(&g_fh4Lock);
    if (g_fh4.owner && g_fh4.seal && chr == g_fh4.seal) { if (g_fhSealKeep.load()) Fh4KeepSeal(); else Fh4CapSeal(); }
    if (g_fh4.owner && chr == g_fh4.owner && !Fh4ClampRoot(chr, root, true)) g_fh4Fault.store(true);
    ReleaseSRWLockExclusive(&g_fh4Lock);
}
// #56049: B444 is a crossfade TO the fixed part-46 armour shell, not invisibility.
// EFC30 writes this derived alpha every update. Clamp its output at the actual
// writer, without editing model pointers, equipment state, or the fade controller.
bool Fh4ClampShell(uint64_t parts, uint64_t context) {
    uint64_t chr = 0, root = 0, active = 0, part = 0, render = 0, sealRoot = 0;
    uint32_t enabled = 0, handle = 0; uint8_t hide = 0; float blend = 0, alpha = 0;
    const uint32_t ho = g_fh4HideOff.load(), bo = g_fh4BlendOff.load();
    if (!Rd(parts, chr) || !chr || chr != g_fh4.owner || chr != FkPlayer() || parts != chr + ActorHiOff(0x9F0) ||
        !Rd(chr + 0x20, root) || root != g_fh4.root || !root || context != root ||
        !Rd(chr + ho, hide) || hide != 1 || !Rd(chr + bo, blend) || blend != 1.f) return false;
    sealRoot = g_fh4.sealRoot;
    if (sealRoot && sealRoot == root) return false; // #56154: unloaded seal root is not a fault
    if (!Rd(parts + 0x9F60, active) || !Rd(parts + 0x9F6C, enabled)) return false;
    if (!active || !enabled) active = parts + 0x20; // exact F5358/EFD74 selection
    if (!Rd(active + 0x9590, part)) return false;
    if (!part) return true; // no shell loaded
    if (!Rd(part + 0x20, render)) return false;
    if (!render) return true;
    if (render == root || render == sealRoot || !Rd(part, handle) || !Rd(render + 0xC, alpha) || !std::isfinite(alpha)) return false;
    // Four native type-5 models from F3CD6..F3D62; never clamp an arbitrary FormBody replacement.
    const uint32_t id = handle >> 4;
    if (id != 0x58C2A4 && id != 0x76D58 && id != 0x6CCDE0 && id != 0x295A89) return false;
    // Recheck identity immediately before the write; keep no attachment pointer across frames.
    uint64_t check = 0;
    if (!Rd(active + 0x9590, check) || check != part || !Rd(part + 0x20, check) || check != render) return false;
    const bool ok = !(g_fh4Mask.load() & 16) || Fh4Set(render + 0xC, 0.f);
    const double now = Now();
    if (now >= g_fh4.nextShellLog) {
        Log("FormHide=4 shell46 id=%X part=%llX render=%llX nativeAlpha=%.6f zero=%d t=%.3f",
            id, (unsigned long long)part, (unsigned long long)render, alpha, ok, now);
        g_fh4.nextShellLog = now + 1;
    }
    return ok;
}
void HkFh4Alpha(uint64_t parts, uint8_t flag, uint64_t context) {
    // Preserve native updates and all arguments, including calls on unrelated actors.
    ((void(*)(uint64_t, uint8_t, uint64_t))g_fh4AlphaOrig)(parts, flag, context);
    g_fh4Perf.alpha.fetch_add(1);
    if (!g_fh4.owner || parts != g_fh4.owner + ActorHiOff(0x9F0)) return;
    Fh4Timer tm;
    AcquireSRWLockExclusive(&g_fh4Lock);
    uint64_t chr = 0;
    if (g_fh4Ready.load() && g_fhMode.load() == 4 && !g_fh4Fault.load() &&
        g_fh4.owner && Rd(parts, chr) && chr == g_fh4.owner && !Fh4ClampShell(parts, context))
        g_fh4Fault.store(true);
    ReleaseSRWLockExclusive(&g_fh4Lock);
    // No retained alpha override: after release the next native EFC30 call
    // computes the ordinary value. The clamped field is an output, not fade state.
}
static bool Fh4CheckSetHide(uint32_t* hideOffOut) {
    const uint32_t r = Grva(kSetHideModelFn);
    if (!r) return false;
    uint8_t b[29] = {};
    if (!Copy(b, g_base + r, sizeof(b))) return false;
    static const uint8_t p0[] = {0x48,0x89,0x5C,0x24,0x10,0x57,0x48,0x83,0xEC,0x20,0x80,0xB9};
    static const uint8_t p1[] = {0x00,0x40,0x8A,0xFA,0x48,0x8B,0xD9,0x88,0x91};
    uint32_t flagOff = 0, hideOff = 0;
    memcpy(&flagOff, b + 12, 4);
    memcpy(&hideOff, b + 25, 4);
    if (memcmp(b, p0, sizeof(p0)) != 0 || memcmp(b + 16, p1, sizeof(p1)) != 0) return false;
    if ((flagOff != 0x9D4u && flagOff != 0x9E5u) || (hideOff != 0xB440u && hideOff != 0xB450u)) return false;
    if (hideOffOut) *hideOffOut = hideOff;
    return true;
}
static bool Fh4CheckBlendGetter(uint64_t callSite, uint32_t blendOff) {
    uint8_t c[5] = {};
    if (!Copy(c, callSite, sizeof(c)) || c[0] != 0xE8) return false;
    int32_t rel = 0;
    memcpy(&rel, c + 1, 4);
    const uint64_t fn = callSite + 5 + rel;
    uint8_t f[38] = {};
    if (!Copy(f, fn, sizeof(f))) return false;
    static const uint8_t h0[] = {0x48,0x83,0xEC,0x28,0x4C,0x8B,0xC1,0x41,0x8B,0x00,0x83,0xE0,0xF0,0x3D,0x50,0x4D,0x2F,0x00,0x0F,0x84};
    static const uint8_t h1[] = {0xF3,0x41,0x0F,0x10,0x80};
    static const uint8_t h2[] = {0x48,0x83,0xC4,0x28,0xC3};
    uint32_t off = 0;
    memcpy(&off, f + 29, 4);
    return memcmp(f, h0, sizeof(h0)) == 0 && memcmp(f + 24, h1, sizeof(h1)) == 0 && off == blendOff && memcmp(f + 33, h2, sizeof(h2)) == 0;
}
// FormHide4Install helpers (split #164464)
static __forceinline bool Fh4LayoutGuards(uint32_t& hideOff, uint32_t& blendOff) {
    static const uint8_t g0[] = {0x48,0x8B,0x81,0x60,0x9F,0x00,0x00,0x48,0x85,0xC0,0x75,0x05,0x48,0x8D,0x41,0x20,0xC3,0x83,0xB9,0x6C,0x9F,0x00,0x00,0x00,0x75,0xF6,0xEB,0xF0};
    if (!FormHideCodeMatches(0xF5358, g0, sizeof(g0))) { Log("FormHide=4 layout guard +F5358 failed"); PSkip_Off("BossRematch", "FormHide=4 layout guard +F5358", "FormHide"); return true; }  // #163749
    if (!Fh4CheckSetHide(&hideOff)) { Log("FormHide=4 layout guard +A550E8 failed"); PSkip_Off("BossRematch", "FormHide=4 layout guard +A550E8", "FormHide"); return true; }  // #163749
    {
        uint8_t b[8] = {};
        static const uint8_t g6p[] = {0xF3,0x0F,0x11,0x8E};
        const uint32_t r = Grva(0x403E99);
        if (!r || !Copy(b, g_base + r, sizeof(b)) || memcmp(b, g6p, sizeof(g6p)) != 0) {
            Log("FormHide=4 layout guard +403E99 failed"); PSkip_Off("BossRematch", "FormHide=4 layout guard +403E99", "FormHide"); return true;
        }
        memcpy(&blendOff, b + 4, 4);
        if (blendOff != hideOff + 4u) {
            Log("FormHide=4 layout guard +403E99 offset mismatch (%X vs %X+4)", blendOff, hideOff);
            PSkip_Off("BossRematch", "FormHide=4 layout guard +403E99", "FormHide"); return true;
        }
    }
    {
        static const uint8_t g1v[] = {0x48,0x8B,0x53,0x20,0x48,0x85,0xD2,0x74,0x2A,0xF3,0x0F,0x10,0x83,0x44,0xB4,0x00,0x00,0x0F,0x2F,0xC6,0x73,0x04,0xF3,0x0F,0x5C,0xF0,0xF3,0x0F,0x11,0x72,0x0C};
        bool ok1 = blendOff == 0xB444u && FormHideCodeMatches(0x401985, g1v, sizeof(g1v));
        if (!ok1) {
            const uint32_t r = Grva(0x401985);
            uint8_t b[43] = {};
            static const uint8_t d0[] = {0x4C,0x8B,0x5B,0x20,0x4D,0x85,0xDB,0x74,0x36,0x48,0x8B,0xCB};
            static const uint8_t d1[] = {0x0F,0x2F,0xC6,0x73,0x0C,0x48,0x8B,0xCB};
            static const uint8_t d2[] = {0xF3,0x0F,0x5C,0xF0,0x48,0x8B,0xCB,0xF3,0x41,0x0F,0x11,0x73,0x0C};
            ok1 = r && Copy(b, g_base + r, sizeof(b)) &&
                  memcmp(b, d0, sizeof(d0)) == 0 && Fh4CheckBlendGetter(g_base + r + 12, blendOff) &&
                  memcmp(b + 17, d1, sizeof(d1)) == 0 && Fh4CheckBlendGetter(g_base + r + 25, blendOff) &&
                  memcmp(b + 30, d2, sizeof(d2)) == 0;
        }
        if (!ok1) { Log("FormHide=4 layout guard +401985 failed"); PSkip_Off("BossRematch", "FormHide=4 layout guard +401985", "FormHide"); return true; }  // #163749
    }
    static const uint8_t g2[] = {0xF3,0x0F,0x10,0xB7,0x48,0x02,0x00,0x00,0xF3,0x44,0x0F,0x10,0x87,0xA8,0x03,0x00,0x00};
    if (!FormHideCodeMatches(0xEFD5A, g2, sizeof(g2))) { Log("FormHide=4 layout guard +EFD5A failed"); PSkip_Off("BossRematch", "FormHide=4 layout guard +EFD5A", "FormHide"); return true; }  // #163749
    static const uint8_t g3[] = {0x49,0x8B,0x50,0x10,0x48,0x85,0xD2,0x74,0x3D,0x4C,0x8B,0x4A,0x20,0x4D,0x85,0xC9,0x74,0x34,0x49,0x8B,0x43,0x08,0x8B,0x08,0x41,0x89,0x49,0x0C};
    if (!FormHideCodeMatches(0xFDE6A2, g3, sizeof(g3))) { Log("FormHide=4 layout guard +FDE6A2 failed"); PSkip_Off("BossRematch", "FormHide=4 layout guard +FDE6A2", "FormHide"); return true; }  // #163749
    {
        static const uint8_t g5v[] = {0xF3,0x41,0x0F,0x10,0x8B,0x44,0xB4,0x00,0x00,0x48,0x8D,0x45,0x20,0xF3,0x0F,0x10};
        bool ok5 = blendOff == 0xB444u && FormHideCodeMatches(0xEFC99, g5v, sizeof(g5v));
        if (!ok5) {
            const uint32_t r = Grva(0xEFC99);
            uint8_t b[25] = {};
            static const uint8_t d0[] = {0xF3,0x0F,0x10,0x0D};
            static const uint8_t d1[] = {0x48,0x8D,0x45,0x20,0x48,0x89,0x45,0xB0,0xF3,0x0F,0x5C,0xC8};
            ok5 = r && Copy(b, g_base + r, sizeof(b)) && Fh4CheckBlendGetter(g_base + r, blendOff) &&
                  memcmp(b + 5, d0, sizeof(d0)) == 0 && memcmp(b + 13, d1, sizeof(d1)) == 0;
        }
        if (!ok5) { Log("FormHide=4 layout guard +EFC99 failed"); PSkip_Off("BossRematch", "FormHide=4 layout guard +EFC99", "FormHide"); return true; }  // #163749
    }
    static const uint8_t g7[] = {0x48,0x8B,0xC4,0x48,0x89,0x58,0x08,0x48,0x89,0x70,0x10,0x57,0x48,0x83,0xEC,0x50,0x80,0xB9,0x08,0x01,0x00,0x00,0x00,0x48,0x8B,0xF2,0x0F,0x29,0x70,0xE8};
    if (!FormHideCodeMatches(0x567568, g7, sizeof(g7))) { Log("FormHide=4 layout guard +567568 failed"); PSkip_Off("BossRematch", "FormHide=4 layout guard +567568", "FormHide"); return true; }  // #163749
    static const uint8_t g8[] = {0xF3,0x0F,0x11,0xB6,0xA8,0x03,0x00,0x00};
    if (!FormHideCodeMatches(0x56778C, g8, sizeof(g8))) { Log("FormHide=4 layout guard +56778C failed"); PSkip_Off("BossRematch", "FormHide=4 layout guard +56778C", "FormHide"); return true; }  // #163749
    {
        const uint32_t r = Grva(0x1621FA), tgt = Grva(0x567568);
        uint8_t b[16] = {};
        static const uint8_t p0[] = {0x48,0x8B,0xD6,0x48,0x8B};
        int32_t rel = 0;
        bool ok9 = r && tgt && Copy(b, g_base + r, sizeof(b)) &&
                   memcmp(b, p0, sizeof(p0)) == 0 && (b[5] == 0xCF || b[5] == 0xCB) && b[6] == 0xE8 &&
                   memcmp(b + 11, p0, sizeof(p0)) == 0;
        if (ok9) { memcpy(&rel, b + 7, 4); ok9 = g_base + r + 11 + rel == g_base + tgt; }
        if (!ok9) { Log("FormHide=4 layout guard +1621FA failed"); PSkip_Off("BossRematch", "FormHide=4 layout guard +1621FA", "FormHide"); return true; }  // #163749
    }
    return false;
}
static __forceinline bool Fh4ShellGuards() {
    {
        static const uint8_t shellWriter[] = {0x48,0x8B,0x83,0x60,0x9F,0x00,0x00,0x48,0x85,0xC0,0x74,0x09,0x83,0xBB,0x6C,0x9F,0x00,0x00,0x00,0x75,0x04,0x48,0x8D,0x43,0x20,0x48,0x8B,0x88,0x90,0x95,0x00,0x00,0x48,0x85,0xC9,0x74,0x76,0x4C,0x8B,0x41,0x20,0x4D,0x85,0xC0,0x74,0x6D,0x0F,0x28,0xC6,0xF3,0x0F,0x59,0x45,0x20,0xF3,0x41,0x0F,0x59,0xC0,0xF3,0x41,0x0F,0x11,0x40,0x0C,0x8B,0x01,0xC1,0xE8,0x04,0x3D,0xA4,0xC2,0x58,0x00};
        bool okW = FormHideCodeMatches(0xEFD74, shellWriter, sizeof(shellWriter));
        if (!okW) {
            const uint32_t r = Grva(0xEFD74);
            uint8_t b[70] = {}, cold[9] = {};
            static const uint8_t w0[] = {0x48,0x8B,0x83,0x60,0x9F,0x00,0x00,0x48,0x85,0xC0,0x0F,0x85};
            static const uint8_t wc[] = {0x83,0xBB,0x6C,0x9F,0x00,0x00,0x00,0x0F,0x85};
            static const uint8_t w1[] = {0x48,0x8D,0x43,0x20,0x48,0x8B,0x88,0x90,0x95,0x00,0x00,0x48,0x85,0xC9,0x74};
            static const uint8_t w2[] = {0x4C,0x8B,0x41,0x20,0x4D,0x85,0xC0,0x74};
            static const uint8_t w3[] = {0x0F,0x28,0xC6,0xF3,0x0F,0x59,0x45,0x20,0xF3,0x41,0x0F,0x59,0xC0,0xF3,0x41,0x0F,0x11,0x40,0x0C,0x8B,0x01,0xC1,0xE8,0x04,0x3D,0xA4,0xC2,0x58,0x00};
            if (r && Copy(b, g_base + r, sizeof(b)) && memcmp(b, w0, sizeof(w0)) == 0 &&
                memcmp(b + 16, w1, sizeof(w1)) == 0 && memcmp(b + 32, w2, sizeof(w2)) == 0 && memcmp(b + 41, w3, sizeof(w3)) == 0) {
                int32_t jrel = 0;
                memcpy(&jrel, b + 12, 4);
                okW = Copy(cold, g_base + r + 16 + jrel, sizeof(cold)) && memcmp(cold, wc, sizeof(wc)) == 0;
            }
        }
        if (!okW) { Log("FormHide=4 shell guard +EFD74 failed"); PSkip_Off("BossRematch", "FormHide=4 shell guard +EFD74", "FormHide"); return true; }  // #163749
    }
    {
        const uint32_t r = Grva(0xF5CA2), tgt = Grva(0xEFC30);
        uint8_t b[22] = {};
        static const uint8_t c0v[] = {0x48,0x8B,0x7C,0x24,0x38,0x41,0x8A,0xD4,0x4C,0x8B,0xC7,0x48,0x8B,0xCB,0xE8};
        static const uint8_t c0d[] = {0x48,0x8B,0x5C,0x24,0x38,0x41,0x8A,0xD4,0x4C,0x8B,0xC3,0x48,0x8B,0xCF,0xE8};
        static const uint8_t c1v[] = {0x48,0x8B,0x0B};
        static const uint8_t c1d[] = {0x48,0x8B,0x0F};
        int32_t rel = 0;
        bool okC = r && tgt && Copy(b, g_base + r, sizeof(b)) &&
                   ((memcmp(b, c0v, sizeof(c0v)) == 0 && memcmp(b + 19, c1v, sizeof(c1v)) == 0) ||
                    (memcmp(b, c0d, sizeof(c0d)) == 0 && memcmp(b + 19, c1d, sizeof(c1d)) == 0));
        if (okC) { memcpy(&rel, b + 15, 4); okC = g_base + r + 19 + rel == g_base + tgt; }
        if (!okC) { Log("FormHide=4 shell guard +F5CA2 failed"); PSkip_Off("BossRematch", "FormHide=4 shell guard +F5CA2", "FormHide"); return true; }  // #163749
    }
    {
        const uint32_t r = Grva(0xEFC41);
        uint8_t b[25] = {};
        static const uint8_t s1[] = {0x49,0x8B,0xF8,0x0F,0x29,0x70,0xD8,0x40,0x8A,0xF2,0x0F,0x29,0x78,0xC8,0x48,0x8B,0xD9,0x44,0x0F,0x29,0x40,0xB8};
        const bool okO = r && Copy(b, g_base + r, sizeof(b)) && b[0] == 0x4C && b[1] == 0x8B && (b[2] == 0x19 || b[2] == 0x11) && memcmp(b + 3, s1, sizeof(s1)) == 0;
        if (!okO) { Log("FormHide=4 shell guard +EFC41 failed"); PSkip_Off("BossRematch", "FormHide=4 shell guard +EFC41", "FormHide"); return true; }  // #163749
    }
    return false;
}
static __forceinline bool Fh4CallGuards(const uint32_t (&calls)[8]) {
    for (uint32_t rva : calls) {
        // TASK #194914: the expected callee through Grva too (was the fixed v2.02 rva; the originals below are GameAt(Grva(callee))), both found
        const uint32_t target = rva == 0xF5CB0 ? Grva(0xEFC30) : rva == 0x162200 ? Grva(0x567568) : Grva(0x40169C);
        uint8_t b[5] = {}; int32_t rel = 0;
        if (!Grva(rva) || !target) { Log("FormHide=4 call guard +%X: game address not found on this build", rva); PSkip_Off("BossRematch", "FormHide=4 call guard (game address not found)", "FormHide"); return true; }
        if (!Copy(b, GameAt(Grva(rva)), 5)) { PSkip_Off("BossRematch", "FormHide=4 call guard (unreadable)", "FormHide"); return true; }  // #163749
        memcpy(&rel, b + 1, 4);
        if (b[0] != 0xE8 || GameAt(Grva(rva)) + 5 + rel != g_base + target) {
            Log("FormHide=4 call guard +%X failed", rva);
            char f[64]; snprintf(f, sizeof f, "FormHide=4 call guard +%X", rva); PSkip_Off("BossRematch", f, "FormHide");  // #163749
            return true;
        }
    }
    return false;
}
void FormHide4Install() {
    if (g_fhMode.load() != 4 || g_fh4Ready.load()) return;
    static bool attempted = false;
    if (attempted) return;
    attempted = true;
    // Check the actual offset-bearing instructions on both v2.02 (+B440/+B444) and DLC2 (+B450/+B454), never fake a known executable.
    uint32_t hideOff = 0, blendOff = 0;
    if (Fh4LayoutGuards(hideOff, blendOff)) return;
    if (Fh4ShellGuards()) return;
    static const uint32_t calls[] = {0x403495,0x403EC6,0x1A219A6,0x1C3687E,0x2052EA7,0x2055969,0x162200,0xF5CB0};
    if (Fh4CallGuards(calls)) return;
    g_fh4HideOff.store(hideOff);
    g_fh4BlendOff.store(blendOff);
    // Set originals before installing any live retarget; partial installation never arms writes. Each is the callee the guard above just
    // verified at every call site (GameAt(Grva(callee)), nonzero), so it is the same address InstallCallRetargetAt reports as the original.
    g_fh4PartsOrig = (void*)(GameAt(Grva(0x40169C)));
    g_fh4MultiplierOrig = (void*)(GameAt(Grva(0x567568)));
    g_fh4AlphaOrig = (void*)(GameAt(Grva(0xEFC30)));
    unsigned n = 0;
    for (uint32_t rva : calls) {
        const bool mult = rva == 0x162200, alpha = rva == 0xF5CB0;
        const char* why = nullptr; void* original = nullptr;
        if (!InstallCallRetargetAt((uint8_t*)(g_base + Grva(rva)),  // Fh4CallGuards: every Grva(rva) nonzero and byte-checked
                alpha ? "call:FormHide4ShellAlpha" : mult ? "call:FormHide4Multiplier" : "call:FormHide4Parts",
                alpha ? (void*)&HkFh4Alpha : mult ? (void*)&HkFh4Multiplier : (void*)&HkFh4Parts, &original, &why)) {
            Log("FormHide=4 hook +%X failed (%s)", rva, why ? why : "unknown"); break;
        }
        ++n;
    }
    g_fh4Ready.store(n == 8);
    Log("FormHide=4 hooks=%u/8 ready=%d (+%X=1 +%X=1 root+3A8=0 shell46+C=0)", n, g_fh4Ready.load(), hideOff, blendOff);
}
// pc #56436 [Spirit] FastThrow=<x> (0 = off): the seal throw is the player's actions 0x28FD (~1.0 s, native play rate 2.2) then 0x28FB;
// the yokai spawns from that motion's timeline ~1.2 s after the press. Poking the play-rate fields [chr+40]+324.. directly is undone every
// frame (ally live test: layer refresh recomputes them), so all 18 calls of ComputeMotionSpeed 134E68(ctrl, layer, flag) -> xmm0
// (notes/boss-speed-lever-22389.md, [ctrl+E0] = actor) are retargeted: while the player's current action is in FastThrowActs (default
// 28FD,28FB) the rate is multiplied by FastThrow, so the throw is over in a few frames and the timeline still spawns the yokai.
std::atomic<float> g_ftMul{0};
// pc #57162 (human #57147/#57150): [Spirit] SealTailSpeed=<x> (default 3, <=1 off). SealEndOnHit no longer despawns the seal at its last hit
// burst; the seal actor's motion rate (same 134E68 hooks) is multiplied by x from that point until its natural end/despawn, so the yokai
// plays its whole animation, only faster, and the form then ends on seal-despawn as before.
// pc #57226 (human #57218/#57219): [Spirit] SealSpeed=<x> (default 1.4, <=1 off) = the bound seal's motion rate x from bind/spawn until it
// despawns, SealTailSpeed default 4, and at the last hit the rate ramps linearly from SealSpeed to SealTailSpeed over SealTailRampMs (250)
// instead of a step jump, so the whole move is a bit faster and the end smooth.
std::atomic<float> g_tailMul{4.f};
std::atomic<float> g_sealMul{1.4f};
std::atomic<float> g_tailRampMs{250.f};
std::atomic<double> g_tailT0{0};
// human #143437: [Spirit] FormAfterHitSpeed (default 3, 1 = off). From the tick the form's last hit closes until it turns back, the form's
// animation plays at this speed (ramped over SealTailRampMs, never below Transform speed), so the wait from the last hitbox to the turn back
// is shorter. Same rule for every core: the hit count and the close come from the live burst count (SealEndOnHitTick), no per-core list.
std::atomic<float> g_afterHitMul{3.f};
std::atomic<uint64_t> g_afterHitSeal{0};
std::atomic<double> g_afterHitFormT{-1}, g_afterHitT0{0}, g_afterHitSess{-1};  // sess = the SealEndOnHitTick press session it sped
// regression #143747: the press session that was EVER sped after a last hit. The undo (a later burst) clears g_afterHitSess to re-arm,
// but the form already played partly sped, so its duration must still not be learned; only this flag guards duration learning.
std::atomic<double> g_afterHitSpedSess{-1};
std::atomic<uint64_t> g_tailSeal{0};
std::atomic<bool> g_ftHooked{false};  // human #58117: all 18 134E68 hooks in, so a menu SealSpeed / SealTailSpeed change applies live
// TASK #136502: yokai of the current Fast summon press. Every chr the seal spawn note sees next to the player (< 15 m, not foreign) within 5 s
// of a Fast summon press: the core's own yokai and its helpers. Each plays at x FastSummonSpeed until the next press, or until the address
// holds another chr (key changed), or 30 s. Nothing else is touched: the game spawns, plays and ends it.
std::atomic<int> g_fastSmoke{0}, g_fastFxLog{0};  std::atomic<int> g_fastTrace{0}, g_fastTraceQuietMs{0};  // TASK #137616 [Spirit] FastSummonTrace (FastSummonTraceTick)  // TASK #137013 [Spirit] FastSummonSmoke (0 = no smoke), fx log cap per press
std::atomic<int> g_fastSpeed{SC_FAST_SPEED_DEFAULT};  // [Spirit] FastSummonSpeed x10, 0 = same as Transform speed
std::atomic<float> g_sealIniMul{1.4f};                // [Spirit] SealSpeed from the ini (g_sealMul is 0 when FormHide != 4)
constexpr int kFastMax = 4;
std::atomic<uint64_t> g_fastChr[kFastMax];
std::atomic<uint32_t> g_fastKey[kFastMax];
std::atomic<double> g_fastAt[kFastMax];
std::atomic<int> g_fastN{0};
// TASK #137323 (human #137208): [Spirit] FastSummonStartSpeed / FastSummonEndSpeed (<= 1 = off). FastSummonPhaseTick (game thread) sets the
// press phase; FastActorMul applies start / attack / end rate (soul_core_api.h sc_fast_phase_mul).
extern std::atomic<int> g_fastEarlyF;  // human #143939 [Spirit] FastSummonSpawnEarlyF (FastSpawnEarlyTick)
std::atomic<int> g_fastSpawnSide{0};  // human #143826 [Spirit] FastSummonSpawnSideCm: + right / - left of the spawn, seen from the player
std::atomic<int> g_fastSpawnCm{0};  // human #143782 [Spirit] FastSummonSpawnCm: push a Fast summon yokai this many cm farther out (0 = game spot)
std::atomic<float> g_fastPlayerMul{2.f};  // human #143572 [Spirit] FastSummonPlayerSpeed: the player's own Fast summon actions before the toss (1 = off)
// human #143756 ('fast summon I just wanna see the thing in bros arm with gold glow and soul core spawns in smooth'): live 23:52 the
// Fast summon gesture 28FD (core in the arm, arm effect 62548 at +53 ms) and toss 28FB played at FastThrow x8 (the Transform throw
// speed): 118 ms + 77 ms, so the arm/glow moment was gone. During a Fast summon press the throw ids play at FastSummonPlayerSpeed
// (1 = the game's own speed) instead; Transform keeps FastThrow. Multiplier for a player action, 1 = untouched.
std::atomic<uint32_t> g_poseActId{0xFFFFFFFF};  // TASK #142704: the Fast summon pose toss action (learned)
float ThrowMul(uint32_t id, float m) {
    bool ft = false;
    for (int i = 0, n = g_ftN.load(); i < n && !ft; ++i) ft = g_ftActs[i].load() == id;
    if (!ft) return 1.f;
    // human #143939: the yokai-earlier row no longer speeds the gesture (FastSummonEarlySpeed, #143831, only made the whole gesture faster);
    // FastSpawnEarlyTick moves the spawn event inside the gesture instead.
    if (FastPress()) return g_fastPlayerMul.load(std::memory_order_relaxed);
    return m > 1.f ? m : 1.f;
}
// human #143939 ('fast summon yokai earlier isn't actually the difference between the fast summon player animation and yokai summoning in.
// Wanted adjust so yokai summon start earlier into fast summon animation player has'): FastSummonEarlySpeed (#143831) only sped the whole
// gesture, so the yokai still appeared at the same frame of the player's arm animation. The player's seal-use actions (28FD, 28FB, ...)
// carry their own timed event list in the action file row (row +0x40 + 6*e: u16 event, u16 frame, u16; the layout SealDataHits reads for
// the yokai), and an event 20000+ is a spawn. During a Fast summon press those spawn events' frames are moved FastSummonSpawnEarlyF frames
// earlier (never below 0), so the game spawns the yokai at an earlier point of the same animation; the player animation itself is not
// sped. The rows are put back when the press ends (or on the next press / a value change), only where they still hold the value written.
// Same rule for every core: rows come from the player's own action file, no per-core or per-action list.
std::atomic<int> g_fastEarlyF{0};  // [Spirit] FastSummonSpawnEarlyF, frames, 0 = the game's spawn frame
std::atomic<double> g_gestT0{-1};  // start of the first seal-use action of the current Fast summon press
std::atomic<uint32_t> g_gestAct{0};
struct FastEarlyPatch { uint64_t addr; uint16_t orig, now; };
static FastEarlyPatch g_earlyPatch[48];
static int g_earlyN = 0, g_earlyLogs = 0;
static double g_earlyPress = -1;
static int g_earlyShift = 0;
static void FastSpawnEarlyRestore(const char* why) {
    int back = 0;
    for (int i = 0; i < g_earlyN; ++i) {
        uint16_t cur = 0;
        if (Rd(g_earlyPatch[i].addr, cur) && cur == g_earlyPatch[i].now && WrBytes(g_earlyPatch[i].addr, &g_earlyPatch[i].orig, 2)) ++back;
    }
    if (g_earlyN) Log("FastSummon early: %d/%d spawn event frames put back (%s) t=%.3f", back, g_earlyN, why, Now());
    g_earlyN = 0;
}
void FastSpawnEarlyTick(uint64_t pchr) {
    if (!FastPress()) { if (g_earlyN) FastSpawnEarlyRestore("press over"); g_earlyPress = -1; return; }
    const double press = g_pickT.load(std::memory_order_relaxed), now = Now();
    const uint32_t id = PlayerActId(pchr);
    if (id != 0xFFFFFFFF && UseFamilyAct(id) && g_gestT0.load(std::memory_order_relaxed) < press) { g_gestT0.store(now); g_gestAct.store(id); }
    const int sh = g_fastEarlyF.load(std::memory_order_relaxed);
    if (g_earlyPress == press && g_earlyShift == sh) return;
    if (g_earlyN) FastSpawnEarlyRestore(g_earlyPress == press ? "value changed" : "new press");
    g_earlyPress = press; g_earlyShift = sh;
    uint64_t ai = 0, ctrl = 0, P = 0, X = 0, RP = 0; uint16_t n = 0;
    if (!Rd(pchr + 0x3B0, ai) || !ai || !Rd(ai + 8, ctrl) || !ctrl || !Rd(ctrl + 0xE8, P) || !P || !Rd(P + 0x30, X) || !X || !Rd(X + 0x90, RP) || !RP ||
        !Rd(X + 0x98, n) || !n || n > 4096) {
        Log("FastSummon early: player action file unreadable (X %llX n %u) t=%.3f", (unsigned long long)X, n, now); return;
    }
    const bool logRows = g_earlyLogs < 6; if (logRows) ++g_earlyLogs;
    int rowsSeen = 0, spawns = 0;
    for (int k = 0; k < n; ++k) {
        uint64_t row = 0; uint16_t aid = 0;
        if (!Rd(RP + 8u * (uint64_t)k, row) || !row || !Rd(row + 0xC, aid) || !UseFamilyAct(aid)) continue;
        ++rowsSeen;
        char ev[220]; int o = 0; ev[0] = 0;
        for (int e = 0; e < 16; ++e) {
            uint16_t evId = 0, fr = 0, x2 = 0;
            const uint64_t ea = row + 0x40 + 6u * (uint64_t)e;
            if (!Rd(ea, evId) || !Rd(ea + 2, fr) || !Rd(ea + 4, x2) || !evId || evId == 0xFFFF) continue;
            if (o < 200) o += snprintf(ev + o, sizeof ev - o, " %u@f%u/%u", evId, fr, x2);
            if (evId < 20000 || sh <= 0 || g_earlyN >= 48) continue;
            const uint16_t nf = (uint16_t)(fr > sh ? fr - sh : 0);
            if (nf == fr) continue;
            if (WrBytes(ea + 2, &nf, 2)) { g_earlyPatch[g_earlyN++] = {ea + 2, fr, nf}; ++spawns;
                Log("FastSummon early: action 0x%X spawn event %u f%u -> f%u (FastSummonSpawnEarlyF %d) t=%.3f", aid, evId, fr, nf, sh, now); }
        }
        if (logRows) Log("FastSummon early: player action 0x%X events%s t=%.3f", aid, o ? ev : " none", now);
    }
    if (logRows || spawns) Log("FastSummon early: press +%.0f ms, %d seal-use rows of %u, %d spawn frames moved %d earlier t=%.3f", (now - press) * 1000.0,
        rowsSeen, n, spawns, sh, now);
}
std::atomic<int> g_fastPoseMs{200};  // TASK #142414 [Spirit] FastSummonPoseMs (0 = off; default 200, human #142804)
// TASK #143133 (human #143083/#143099/#143119/#143086): soul core form size. A form whose body is more than FormSizeTriggerX times the
// player's width or height is drawn FormShrinkPct smaller (FormShrink on/off); FormScaleAttacks scales its attacks the same; FormAttackOpacity
// draws its attack effects at that opacity. Menu rows 26-29 (SoulTune), read per tick.
std::atomic<int> g_formShrink{1}, g_formShrinkPct{30}, g_formScaleAtk{1}, g_formAtkPct{60};
std::atomic<float> g_formSizeTrigger{2.5f};
// human #143481/#143486: a huge form (more than FormHugeTriggerX, default 6, times the player's width or height, read from the game: Otoroshi
// 9.2x) shrinks FormHugeShrinkPct (default 15) more on top of FormShrinkPct. Same rule for every core. Menu row "Extra shrink, huge forms".
std::atomic<float> g_formHugeTrigger{6.f};
std::atomic<int> g_formHugePct{15};
std::atomic<int> g_formSizeWatch{0};  // human #144446: [Debug] FormSizeWatch=1 logs the writers of the shrunk form Obj+0x158 for 1.5 s
// TASK #143133 (human #143083/#143099/#143119): shrink a big soul core form. Live 11-27 (D:/nioh3-re/formsize-143133/probe): the form's
// drawn size is the character's own scale float3 at chr+0x160 (Ibaraki-type form 0.85 natively; writing 0.425 there drew it at half size,
// screenshots base.png / w160.png). The model scene-node scale (Obj+0x40, vfunc +0x80) and the joint pose do NOT change the drawn body
// (live modes 1 / 2 in the same run). Size is measured from the model bounds (Obj vfunc +0xE8, 0x72730) on the player and the form the same
// way, divided by each one's scale, so no per-core list. The scale is written on the form's own update (game thread) and put back when the
// actor is no longer the form (regression #143249: never left shrunk, never compounded).
// human #144446 (crash core 72E4F/C286, live-proven 11-28 06:42 with the Dr2 flags watch): the game keeps a reference scale at chr+0x1BC and
// every update (+483DE8) scales one named bone (id 0xC, looked up by +89478) by chr+0x1BC / chr+0x160.x when that ratio is not 1. Natively the
// two match, so the path never runs. Shrinking only chr+0x160 made the ratio 1.82; on a skeleton without bone 0xC the lookup returns -1 and
// +10E2690 (signed bound check) scaled 'bone -1' = the skeleton's +0x90 flags (4 -> 7), so +CC490 picked buffer slot 3 = skel+0x40 = the model
// Obj and wrote bone 7 over Obj+0x150 (the resource pointer +203BF0 reads -> crash). The shrink now scales chr+0x1BC by the same factor, so the
// actor's two scale fields keep their native ratio, as when the game itself sizes an actor.
struct FormSizeEnt { uint64_t seal = 0; double formT = -1; float orig[3] = {}, applied = 1.f, ref = 0.f, size = 1.f; bool big = false, huge = false, hasRef = false; };
static FormSizeEnt g_formSizeEnt[8];
static std::atomic<int> g_formSizeShrunk{0};  // entries with applied < 1 (fast exit for every other actor)
static SRWLOCK g_formSizeLock = SRWLOCK_INIT;
static uint64_t FormSizeObj(uint64_t chr) {
    uint64_t m = 0, n = 0, o = 0, vt = 0, f = 0;
    if (!Rd(chr + 0x20, m) || !m || !Rd(m + 0x1B0, n) || !n || !Rd(n + 0x28, o) || !o || !Rd(o, vt) || !vt) return 0;
    if (!Rd(vt + 0xE8, f) || f != GameAt(Grva(0x72730))) return 0;  // vtable family guard: the bounds getter must be the mapped one
    return o;
}
typedef bool (*FormObjBounds)(uint64_t, uint64_t, float*, float*);
static bool FormSizeBounds(uint64_t obj, float* mn, float* mx) {  // game thread only (called from the form's own update)
    __try { return ((FormObjBounds)(*(const uint64_t*)(*(const uint64_t*)obj + 0xE8)))(obj, 0, mn, mx); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static bool FormSizeScale(uint64_t chr, float* sc) {
    return Copy(sc, chr + 0x160, 12) && std::isfinite(sc[0]) && std::isfinite(sc[1]) && std::isfinite(sc[2]) && sc[0] > 0.01f && sc[1] > 0.01f && sc[2] > 0.01f && sc[1] < 100.f;
}
// Bounds width (larger of x / z) and height. The bounds already carry the drawn scale (live: Obj scale follows chr+0x160), so no extra factor.
static bool FormSizeMeasure(uint64_t chr, float& w, float& h) {
    const uint64_t obj = FormSizeObj(chr);
    alignas(16) float mn[4] = {}, mx[4] = {};
    if (!obj || !FormSizeBounds(obj, mn, mx)) return false;
    w = (std::max)(mx[0] - mn[0], mx[2] - mn[2]); h = mx[1] - mn[1];
    return std::isfinite(w) && std::isfinite(h) && w > 1.f && h > 1.f;
}
// human #144446 (crash 11-28 03:51:52, core 72E4F/C286, BR e2c392c8): 26 ms after FormSize wrote 0.442 at chr+0x160, a worker crashed at
// Nioh3+0x203C26 reading [obj+0x158] = 0x3EE24DD3 (== 0.442f, high dword 0): the model Obj's resource handle held our shrunk scale z.
// Candidate writer (offline RE): ObjectTransformSyncFromParent 0x4074F8 copies parent chr+0x160 float4 * child+0x2A0 to child+0x150 (16 B)
// at +0x407666. FormSizeWatch arms Dr3 (write, 8 B) on [obj+0x158] of the shrunk form's model Obj for 1.5 s and logs each distinct writer
// (rip + 6 frames) and the value written, plus the actor class, so the next run proves which game code makes the Obj take the scale.
struct FswHit { uint64_t fr[7]; uint64_t val, rbx, rcx, rdi; LONG cnt;
    // run 05:47 RE (+CC490 world-bone update): bone base r13, skel [rbp+0x40], its slots/flags, header counts, owner X [rbp+0x20] and X's Obj
    uint64_t r13, skel, sk[6], hdr, x, xobj; uint32_t skfl, hw[5]; };
static FswHit g_fswHits[16];
static volatile LONG g_fswN = 0, g_fswBusy = 0;
static volatile uint64_t g_fswSeal = 0;
static volatile uint64_t g_fswAddr = 0;
// run 06:36 (A shrink on vs B FormShrink=0): the bad write came from skel+0x90 slot index 3 (flags 6 -> 7, slot 3 = skel+0x40 = the Obj).
// Dr2 watches skel+0x90 (4 B) for the same 3 s and logs every writer but the native rotation store at +CC876, with the value it wrote.
struct FswFl { uint64_t fr[7]; uint32_t before, after; LONG cnt; };
static FswFl g_fswFl[16];
static volatile LONG g_fswFlN = 0;
static volatile uint64_t g_fswFlAddr = 0;
static volatile uint32_t g_fswFlLast = 0;
static volatile uint64_t g_fswArmedSeal = 0;  // run 05:32 (0 writers, value already 0.374f): the watch is armed BEFORE the first shrink write
static PVOID g_fswVeh = nullptr;
// FswVeh helpers (split #164678)
static __forceinline void FswFlHit(CONTEXT* const& c, const uint32_t& v, const uint32_t& was, const uint64_t& rip) {
    if (rip != GameAt(Grva(0xCC87D)) || ((v & 3) == 3)) {  // native rotation store skipped unless it produced slot 3
        const LONG n = g_fswFlN; bool seen = false;
        for (LONG i = 0; i < n && i < 16; ++i) if (g_fswFl[i].fr[0] == rip && g_fswFl[i].after == v) { InterlockedIncrement(&g_fswFl[i].cnt); seen = true; break; }
        if (!seen) { const LONG i = InterlockedIncrement(&g_fswFlN) - 1;
            if (i < 16) { FswFl& f = g_fswFl[i]; f.cnt = 1; f.before = was; f.after = v; CONTEXT k = *c;
                for (int fi = 0; fi < 7; ++fi) f.fr[fi] = 0;
                for (int fi = 0; fi < 7; ++fi) { f.fr[fi] = k.Rip; DWORD64 ib = 0; PRUNTIME_FUNCTION rf = RtlLookupFunctionEntry(k.Rip, &ib, nullptr);
                    if (!rf) { uint64_t r = 0; if (!Rd(k.Rsp, r)) break; k.Rip = r; k.Rsp += 8; }
                    else { PVOID hd = nullptr; DWORD64 ef = 0; RtlVirtualUnwind(UNW_FLAG_NHANDLER, ib, k.Rip, rf, &k, &hd, &ef, nullptr); }
                    if (!k.Rip) break; } } }
    }
}
static __forceinline void FswHitRec(CONTEXT* const& c, const LONG& i) {
    if (i < 16) {
        FswHit& h = g_fswHits[i];
        h.cnt = 1; h.rbx = c->Rbx; h.rcx = c->Rcx; h.rdi = c->Rdi; h.val = 0;
        Rd(g_fswAddr, h.val);
        h.r13 = c->R13; h.skel = h.hdr = h.x = h.xobj = 0; h.skfl = 0; memset(h.sk, 0, sizeof(h.sk)); memset(h.hw, 0, sizeof(h.hw));
        if (Rd(c->Rbp + 0x40, h.skel) && h.skel) {
            static const int so[6] = {0x08, 0x20, 0x28, 0x30, 0x38, 0x40};
            for (int q = 0; q < 6; ++q) Rd(h.skel + so[q], h.sk[q]);
            Rd(h.skel + 0x90, h.skfl);
            if (h.sk[0] && Rd(h.sk[0], h.hdr) && h.hdr) {
                uint16_t w[5] = {}; Copy(w, h.hdr, 10); for (int q = 0; q < 5; ++q) h.hw[q] = w[q];  // words +0/+2/+4/+6/+8
            }
        }
        if (Rd(c->Rbp + 0x20, h.x) && h.x) { uint64_t n = 0; if (Rd(h.x + 0x1B0, n) && n) Rd(n + 0x28, h.xobj); }
        CONTEXT k = *c;
        for (int fi = 0; fi < 7; ++fi) h.fr[fi] = 0;
        for (int fi = 0; fi < 7; ++fi) {
            h.fr[fi] = k.Rip;
            DWORD64 ib = 0;
            PRUNTIME_FUNCTION rf = RtlLookupFunctionEntry(k.Rip, &ib, nullptr);
            if (!rf) { uint64_t r = 0; if (!Rd(k.Rsp, r)) break; k.Rip = r; k.Rsp += 8; }
            else { PVOID hd = nullptr; DWORD64 ef = 0; RtlVirtualUnwind(UNW_FLAG_NHANDLER, ib, k.Rip, rf, &k, &hd, &ef, nullptr); }
            if (!k.Rip) break;
        }
    }
}
static LONG CALLBACK FswVeh(EXCEPTION_POINTERS* e) {
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP) return EXCEPTION_CONTINUE_SEARCH;
    CONTEXT* c = e->ContextRecord;
    if ((c->Dr6 & 4) && g_fswFlAddr) {  // Dr2: skel+0x90 flags write
        uint32_t v = 0; Rd(g_fswFlAddr, v);
        const uint32_t was = g_fswFlLast; g_fswFlLast = v;
        const uint64_t rip = c->Rip;
        FswFlHit(c, v, was, rip);
        if (!(c->Dr6 & 8)) { c->Dr6 = 0; return EXCEPTION_CONTINUE_EXECUTION; }  // Dr3 did not fire on the same instruction
    }
    if (!(c->Dr6 & 8)) return EXCEPTION_CONTINUE_SEARCH;
    if (!g_fswAddr) { c->ContextFlags |= CONTEXT_DEBUG_REGISTERS; c->Dr3 = 0; c->Dr7 &= ~((3ull << 6) | (0xFull << 28)); c->Dr6 = 0; return EXCEPTION_CONTINUE_EXECUTION; }
    const uint64_t rip = c->Rip;
    const LONG n = g_fswN;
    for (LONG i = 0; i < n && i < 16; ++i) if (g_fswHits[i].fr[0] == rip) { InterlockedIncrement(&g_fswHits[i].cnt); c->Dr6 = 0; return EXCEPTION_CONTINUE_EXECUTION; }
    const LONG i = InterlockedIncrement(&g_fswN) - 1;
    FswHitRec(c, i);
    c->Dr6 = 0;
    return EXCEPTION_CONTINUE_EXECUTION;
}
static int FswSetAll(bool on, uint64_t a, uint64_t fl = 0) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return -1;
    THREADENTRY32 te{}; te.dwSize = sizeof(te);
    const DWORD pid = GetCurrentProcessId(), me = GetCurrentThreadId();
    int n = 0;
    for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
        if (te.th32OwnerProcessID != pid || te.th32ThreadID == me) continue;
        HANDLE h = OpenThread(THREAD_GET_CONTEXT | THREAD_SET_CONTEXT | THREAD_SUSPEND_RESUME, FALSE, te.th32ThreadID);
        if (!h) continue;
        if (SuspendThread(h) != (DWORD)-1) {
            CONTEXT c{}; c.ContextFlags = CONTEXT_DEBUG_REGISTERS;
            if (GetThreadContext(h, &c)) {
                c.Dr7 &= ~((3ull << 6) | (0xFull << 28) | (3ull << 4) | (0xFull << 24));
                if (on) { c.Dr3 = a; c.Dr7 |= (1ull << 6) | (1ull << 28) | (2ull << 30); }  // L3; RW3=write; LEN3=8 bytes
                else c.Dr3 = 0;
                if (on && fl) { c.Dr2 = fl; c.Dr7 |= (1ull << 4) | (1ull << 24) | (3ull << 26); }  // L2; RW2=write; LEN2=4 bytes
                else c.Dr2 = 0;
                if (SetThreadContext(h, &c)) ++n;
            }
            ResumeThread(h);
        }
        CloseHandle(h);
    }
    CloseHandle(snap);
    return n;
}
// FswThread helpers (split #162736)
static __forceinline void FswLogFlagWriters() {
    for (LONG i = 0; i < g_fswFlN && i < 16; ++i) {
        const FswFl& f = g_fswFl[i]; char fr[256]; int o = 0; fr[0] = 0;
        for (int k = 0; k < 7 && f.fr[k] && o < 200; ++k) { const uint64_t x = f.fr[k];
            if (x >= g_base && x < g_base + 0x8000000) o += sprintf_s(fr + o, sizeof(fr) - o, " +%llX", (unsigned long long)(x - g_base));
            else o += sprintf_s(fr + o, sizeof(fr) - o, " %llX", (unsigned long long)x); }
        Log("FormSizeWatch flags writer #%ld x%ld %08X -> %08X rip+stack:%s", i, f.cnt, f.before, f.after, fr);
    }
}
static __forceinline void FswLogWriters(const uint64_t a, const LONG hits) {
    for (LONG i = 0; i < hits && i < 16; ++i) {
        const FswHit& h = g_fswHits[i];
        char fr[256]; int o = 0; fr[0] = 0;
        for (int k = 0; k < 7 && h.fr[k] && o < 200; ++k) {
            const uint64_t x = h.fr[k];
            if (x >= g_base && x < g_base + 0x8000000) o += sprintf_s(fr + o, sizeof(fr) - o, " +%llX", (unsigned long long)(x - g_base));
            else o += sprintf_s(fr + o, sizeof(fr) - o, " %llX", (unsigned long long)x);
        }
        Log("FormSizeWatch writer #%ld x%ld wrote %llX rbx %llX rcx %llX rdi %llX rip+stack:%s", i, h.cnt, (unsigned long long)h.val,
            (unsigned long long)h.rbx, (unsigned long long)h.rcx, (unsigned long long)h.rdi, fr);
        Log("FormSizeWatch writer #%ld bones r13 %llX (watched-r13 %llX = bone %lld) skel %llX +08 %llX +20 %llX +28 %llX +30 %llX +38 %llX +40 %llX +90 %08X"
            " hdr %llX w0 %u w2 %u w4(bones) %u w6 %u w8 %u X %llX X.Obj %llX watched Obj %llX", i, (unsigned long long)h.r13,
            (unsigned long long)(a - 8 - h.r13), (long long)((int64_t)(a - 8 - h.r13) / 0x30), (unsigned long long)h.skel, (unsigned long long)h.sk[0],
            (unsigned long long)h.sk[1], (unsigned long long)h.sk[2], (unsigned long long)h.sk[3], (unsigned long long)h.sk[4], (unsigned long long)h.sk[5],
            h.skfl, (unsigned long long)h.hdr, h.hw[0], h.hw[1], h.hw[2], h.hw[3], h.hw[4], (unsigned long long)h.x, (unsigned long long)h.xobj,
            (unsigned long long)(a - 0x158));
    }
}
static DWORD WINAPI FswThread(LPVOID p) {
    const uint64_t a = (uint64_t)p + 8;  // [obj+0x158] (the crash qword)
    if (!g_fswVeh) g_fswVeh = AddVectoredExceptionHandler(1, &FswVeh);
    InterlockedExchange(&g_fswN, 0); InterlockedExchange(&g_fswFlN, 0);
    g_fswAddr = a;
    uint64_t skel = 0; Rd(a + 8, skel);  // [obj+0x160]
    uint32_t fl0 = 0; if (skel) Rd(skel + 0x90, fl0);
    g_fswFlLast = fl0; g_fswFlAddr = skel ? skel + 0x90 : 0;
    const int n = FswSetAll(true, a, g_fswFlAddr);
    g_fswArmedSeal = g_fswSeal;  // FormSizeApply writes the shrink only now
    Sleep(3000);
    FswSetAll(false, a);
    g_fswAddr = 0;
    const uint64_t flA = g_fswFlAddr; g_fswFlAddr = 0;
    uint32_t fl1 = 0; if (flA) Rd(flA, fl1);
    Log("FormSizeWatch: skel+0x90 %llX flags %08X -> %08X, %ld non-rotation writers", (unsigned long long)flA, fl0, fl1, (long)g_fswFlN);
    FswLogFlagWriters();
    const LONG hits = g_fswN;
    uint64_t now = 0; Rd(a, now);
    uint64_t sk160 = 0; Rd(a + 8, sk160);
    Log("FormSizeWatch: [obj+0x158] %llX watched on %d threads for 3 s, %ld distinct writers, value now %llX, [obj+0x160] now %llX", (unsigned long long)a, n, hits,
        (unsigned long long)now, (unsigned long long)sk160);
    FswLogWriters(a, hits);
    InterlockedExchange(&g_fswBusy, 0);
    return 0;
}
static void FormSizeWatchArm(uint64_t seal) {
    const uint64_t obj = FormSizeObj(seal);
    if (!obj) { g_fswSeal = seal; g_fswArmedSeal = seal; return; }  // no model Obj to watch: shrink without the watch
    if (InterlockedCompareExchange(&g_fswBusy, 1, 0) != 0) return;  // another form's watch still running: retried next tick
    uint64_t h = 0, cv = 0, vt20 = 0; uint32_t fl = 0; float w = 0.f;
    Rd(obj + 0x158, h); Rd(obj + 0x4C, fl); Copy(&w, seal + 0x16C, 4);
    uint64_t sk = 0, s8 = 0, s28 = 0, s30 = 0, s38 = 0; uint32_t s90 = 0; Rd(obj + 0x160, sk);
    if (sk) { Rd(sk + 8, s8); Rd(sk + 0x28, s28); Rd(sk + 0x30, s30); Rd(sk + 0x38, s38); Rd(sk + 0x90, s90); }
    Log("FormSizeWatch: obj %llX skel [obj+0x160] %llX +08 %llX slots %llX %llX %llX +90 %08X (RE 05:47: is Obj+0x150 inside a slot?)", (unsigned long long)obj,
        (unsigned long long)sk, (unsigned long long)s8, (unsigned long long)s28, (unsigned long long)s30, (unsigned long long)s38, s90);
    if (Rd(seal + 8, cv) && cv) Rd(cv + 0x20, vt20);
    Log("FormSizeWatch: seal %llX obj %llX [obj+0x158] %llX [obj+0x4C] %08X chr+0x16C w %.3f class vt+0x20 %s%llX t=%.3f", (unsigned long long)seal,
        (unsigned long long)obj, (unsigned long long)h, fl, (double)w, vt20 >= g_base && vt20 < g_base + 0x8000000 ? "+" : "",
        (unsigned long long)(vt20 >= g_base && vt20 < g_base + 0x8000000 ? vt20 - g_base : vt20), Now());
    g_fswSeal = seal; g_fswArmedSeal = 0;
    if (HANDLE t = CreateThread(nullptr, 0, &FswThread, (LPVOID)(obj + 0x150), 0, nullptr)) CloseHandle(t);  // 8 B at +0x150 and the qword after: see FswSetAll
    else { InterlockedExchange(&g_fswBusy, 0); g_fswSeal = 0; }
}
static void FormSizeWrite(FormSizeEnt& e, float want) {
    float cur[3] = {}, t[3] = {e.orig[0] * want, e.orig[1] * want, e.orig[2] * want};
    const bool rd = Copy(cur, e.seal + 0x160, 12);
    // regression #143392: a restore writes only while chr+0x160 still holds our shrunk value; otherwise the address now belongs
    // to another actor (freed + reused), whose own scale must not get this form's orig.
    const bool ours = rd && e.applied < 1.f && std::fabs(cur[0] - e.orig[0] * e.applied) < 1e-4f && std::fabs(cur[1] - e.orig[1] * e.applied) < 1e-4f &&
                      std::fabs(cur[2] - e.orig[2] * e.applied) < 1e-4f;
    if (rd && (want < 1.f || ours) && (std::fabs(cur[0] - t[0]) > 1e-5f || std::fabs(cur[1] - t[1]) > 1e-5f || std::fabs(cur[2] - t[2]) > 1e-5f))
        WrBytes(e.seal + 0x160, t, 12);
    if (e.hasRef) {  // human #144446: the reference scale chr+0x1BC follows, same ownership rule as the scale
        float rc = 0.f; const float rt = e.ref * want;
        const bool rrd = Copy(&rc, e.seal + 0x1BC, 4);
        const bool rOurs = rrd && e.applied < 1.f && std::fabs(rc - e.ref * e.applied) < 1e-4f;
        if (rrd && (want < 1.f ? rd : rOurs && ours) && std::fabs(rc - rt) > 1e-5f) WrBytes(e.seal + 0x1BC, &rt, 4);
    }
    const bool was = e.applied < 1.f, now = want < 1.f;
    e.applied = want;
    if (was != now) g_formSizeShrunk.fetch_add(now ? 1 : -1);
}
void FormSizeRestoreIfShrunk(uint64_t chr) {
    if (!chr || g_formSizeShrunk.load(std::memory_order_relaxed) <= 0) return;
    if (chr == g_ghostSeal.load(std::memory_order_relaxed)) return;  // the exit ghost still shows this body: keep its drawn size until it is gone
    AcquireSRWLockExclusive(&g_formSizeLock);
    for (auto& e : g_formSizeEnt) {
        if (e.seal != chr || e.applied >= 1.f) continue;
        FormSizeWrite(e, 1.f);  // the game is updating this actor (alive): its own scale goes back
        Log("FormSize: seal %llX no longer the form: own size %.3f restored t=%.3f", (unsigned long long)chr, (double)e.orig[1], Now());
        e = FormSizeEnt{};
    }
    ReleaseSRWLockExclusive(&g_formSizeLock);
}
void FormSizeForget(uint64_t chr) {
    if (!chr) return;
    AcquireSRWLockExclusive(&g_formSizeLock);
    for (auto& e : g_formSizeEnt) {
        if (e.seal != chr) continue;
        if (e.applied < 1.f) g_formSizeShrunk.fetch_sub(1);
        Log("FormSize: seal %llX despawned while drawn at %.0f%%: entry dropped, nothing written t=%.3f", (unsigned long long)chr, e.applied * 100.0, Now());
        e = FormSizeEnt{};
    }
    ReleaseSRWLockExclusive(&g_formSizeLock);
}
// FormSizeApply helpers (split #164821)
static __forceinline void FsWantLog(const FormSizeEnt* const e, const uint64_t seal, const float want, const double now) {
    if (want != e->applied)
        Log("FormSize: seal %llX drawn at %.0f%% (chr+0x160 %.3f -> %.3f, FormShrink %d, %d%%) t=%.3f", (unsigned long long)seal, want * 100.0,
            (double)e->orig[1], (double)(e->orig[1] * want), g_formShrink.load(), g_formShrinkPct.load(), now);
}
void FormSizeApply(uint64_t seal, uint64_t player) {
    const double now = Now(), formT = g_fh4.started;
    AcquireSRWLockExclusive(&g_formSizeLock);
    FormSizeEnt* e = nullptr;
    for (auto& x : g_formSizeEnt) if (x.seal == seal) { e = &x; break; }
    if (e && e->formT != formT) { FormSizeWrite(*e, 1.f); *e = FormSizeEnt{}; e = nullptr; }  // new use of this actor: start from its own size
    if (!e) {  // first call of this form use: capture the actor's own scale, then measure
        float sc[3] = {}, ps[3] = {};
        if (!FormSizeScale(seal, sc)) { ReleaseSRWLockExclusive(&g_formSizeLock); return; }
        for (auto& x : g_formSizeEnt) if (!x.seal) { e = &x; break; }
        if (!e) { ReleaseSRWLockExclusive(&g_formSizeLock); return; }  // 8 shrunk actors alive at once: leave this one alone
        e->seal = seal; e->formT = formT; memcpy(e->orig, sc, 12);
        float rf = 0.f;
        e->hasRef = Copy(&rf, seal + 0x1BC, 4) && std::isfinite(rf) && rf > 0.01f && rf < 100.f;
        e->ref = e->hasRef ? rf : 0.f;
        Log("FormSize: seal %llX reference scale chr+0x1BC %.3f vs chr+0x160.x %.3f (ratio %.3f; follows the shrink: %d) (human #144446)", (unsigned long long)seal,
            (double)rf, (double)sc[0], sc[0] > 0 ? (double)(rf / sc[0]) : 0.0, e->hasRef ? 1 : 0);
        float fw = 0, fh = 0, pw = 0, ph = 0;
        const float k = g_formSizeTrigger.load();
        e->big = FormSizeScale(player, ps) && FormSizeMeasure(seal, fw, fh) && FormSizeMeasure(player, pw, ph) && (fw > k * pw || fh > k * ph);
        const float hk = g_formHugeTrigger.load();
        e->huge = e->big && (fw > hk * pw || fh > hk * ph);  // human #143481
        if (pw > 0 && ph > 0) e->size = (std::max)(fw / pw, fh / ph);  // pc2 #148479: camera distance follows the drawn size
        Log("FormSize: seal %llX body %.0fx%.0f vs player %.0fx%.0f (x%.2f / x%.2f, trigger x%.2f) -> %s, own scale %.3f t=%.3f", (unsigned long long)seal,
            fw, fh, pw, ph, pw > 0 ? fw / pw : 0.0, ph > 0 ? fh / ph : 0.0, (double)k, e->huge ? "huge" : e->big ? "big" : "normal", (double)sc[1], now);
    }
    const int pct = (std::clamp)(g_formShrinkPct.load() + (e->huge ? (std::clamp)(g_formHugePct.load(), 0, 85) : 0), 5, 90);  // human #143481
    const float want = g_formShrink.load() && e->big ? 1.f - pct / 100.f : 1.f;
    FsWantLog(e, seal, want, now);
    const bool firstShrink = want < 1.f && e->applied >= 1.f;
    // human #144446: with the watch on, the first shrink waits (later ticks of this form) until the watch is armed, so it sees the first write
    // control run (RE 05:47): with FormShrink=0 the watch still arms once per form use, to see whether the native write happens unshrunk
    if ((firstShrink || (want >= 1.f && e->applied >= 1.f)) && g_formSizeWatch.load(std::memory_order_relaxed) && g_fswArmedSeal != seal) {
        const bool arm = g_fswSeal != seal;
        ReleaseSRWLockExclusive(&g_formSizeLock);
        if (arm) FormSizeWatchArm(seal);
        return;
    }
    FormSizeWrite(*e, want);
    ReleaseSRWLockExclusive(&g_formSizeLock);
}
// pc2 #148479: the yokai camera sat inside big forms (Otoroshi, Itsumade). Drawn size of the form vs the player (bounds ratio x the shrink
// actually applied), 0 if this seal has no measured entry. Read by SoulCameraVerticalTick for the CamKi distance scale.
float FormDrawnSize(uint64_t seal) {
    float r = 0.f;
    AcquireSRWLockShared(&g_formSizeLock);
    for (auto& x : g_formSizeEnt) if (x.seal && x.seal == seal) { r = x.size * x.applied; break; }
    ReleaseSRWLockShared(&g_formSizeLock);
    return r;
}
// g_poseActId is defined above ThrowMul (#143935)  // TASK #142704: the Fast summon pose toss action (learned) and its own length in anim ms
std::atomic<double> g_poseLenMs{0};
void FastPoseSave() {
    wchar_t b[48]; swprintf_s(b, L"%X:%.0f", g_poseActId.load(), g_poseLenMs.load());
    WritePrivateProfileStringW(L"Spirit", L"FastSummonPoseLearned", b, IniPath());
}
void FastPoseLoad() {
    wchar_t b[48] = {}; GetPrivateProfileStringW(L"Spirit", L"FastSummonPoseLearned", L"", b, 48, IniPath());
    wchar_t* c = nullptr; const unsigned long id = wcstoul(b, &c, 16);
    if (c && *c == L':' && id) { g_poseActId.store((uint32_t)id); g_poseLenMs.store(wcstod(c + 1, nullptr)); }
}
std::atomic<float> g_fastStartMul{1.f}, g_fastEndMul{SC_FAST_EDGE_DEFAULT};  // TASK #137616: startup off by default
std::atomic<int> g_fastChrPh[kFastMax];  // TASK #137616: per-chr phase (FastSummonPhaseTick); every write path sets ATTACK first, never START by default
float FastSummonMul() {
    if (const int x = CoreSpeedX10(g_pickCore.load(std::memory_order_relaxed)); x) return sc_core_speed(x, 1.f);  // human #141378: core's own speed
    const float sm = g_sealMul.load(std::memory_order_relaxed);
    return sc_fast_speed_mul(g_fastSpeed.load(std::memory_order_relaxed), sm > 0.f ? sm : g_sealIniMul.load(std::memory_order_relaxed));
}
void FastActorsClear() {
    const int n = g_fastN.exchange(0);
    for (int i = 0; i < kFastMax; ++i) { g_fastChr[i].store(0); g_fastChrPh[i].store(SC_FAST_PH_ATTACK); }
    if (n) Log("FastSummon: speed-up of %d yokai chr(s) ended by the next press t=%.3f", n, Now());
}
void FastActorNote(uint64_t chr) {
    if (!chr || !FastPress() || Now() - g_pickT.load() > 5.0) return;
    uint32_t key = 0;
    if (!Rd(chr, key)) return;
    for (int i = 0; i < kFastMax; ++i) if (g_fastChr[i].load() == chr) { g_fastKey[i].store(key); g_fastAt[i].store(Now()); return; }
    const int k = g_fastN.load();
    if (k >= kFastMax) return;
    g_fastChrPh[k].store(SC_FAST_PH_ATTACK);  // TASK #137616: a new yokai starts at attack speed until its own data says otherwise
    g_fastKey[k].store(key); g_fastAt[k].store(Now()); g_fastChr[k].store(chr); g_fastN.store(k + 1);
    const double gt = g_gestT0.load();  // human #143939: the spawn moment inside the player's gesture
    Log("FastSummon: core %X yokai chr=%llX id=%X +%d ms after the press, +%d ms after player action 0x%X began (FastSummonSpawnEarlyF %d), rate x%.2f (game's own summon, game's own end) t=%.3f",
        g_pickCore.load(), (unsigned long long)chr, key >> 4, (int)((Now() - g_pickT.load()) * 1000.0), gt >= g_pickT.load() ? (int)((Now() - gt) * 1000.0) : -1,
        g_gestAct.load(), g_fastEarlyF.load(), FastSummonMul(), Now());
}
float FastActorMul(uint64_t a) {  // 1 = not a Fast summon yokai
    const int n = g_fastN.load(std::memory_order_relaxed);
    for (int i = 0; i < n && i < kFastMax; ++i) {
        if (g_fastChr[i].load(std::memory_order_relaxed) != a) continue;
        uint32_t key = 0;
        if (Now() - g_fastAt[i].load(std::memory_order_relaxed) > 30.0 || !Rd(a, key) || key != g_fastKey[i].load(std::memory_order_relaxed)) {
            g_fastChr[i].store(0); return 1.f;  // the yokai is gone (address reused / too old): never speed another chr
        }
        return sc_fast_phase_mul(g_fastChrPh[i].load(std::memory_order_relaxed), FastSummonMul(), g_fastStartMul.load(std::memory_order_relaxed),
                                 g_fastEndMul.load(std::memory_order_relaxed));  // TASK #137616: this chr's own phase (0 = START never set by default: see the tick)
    }
    return 1.f;
}
float SealRateMul(uint64_t a) {  // 1 = leave the rate alone
    if (const float fm = FastActorMul(a); fm != 1.f) return fm;  // TASK #136502, before the forms-OFF rule below (Fast summon is vanilla)
    const float sm0 = g_sealMul.load();  // human #58117: 0 = off; the menu may also slow it (0.5..1)
    PressGhost ghost;
    if (PressGhostGet(a, ghost)) {
        const double e = ghost.ramp > 0 ? (Now()-ghost.at)*1000.0/ghost.ramp : 1;
        return e >= 1 ? ghost.tail : e <= 0 ? ghost.base : ghost.base+(ghost.tail-ghost.base)*(float)e;
    }
    const uint64_t ts = g_tailSeal.load(std::memory_order_relaxed);
    // human #61869: forms OFF - only the form still up / its ghost tail keeps its speed (a stale tail seal address may be a vanilla yokai now)
    if (!ScOn() && !g_fh4.owner && !(ts && ts == g_ghostSeal.load(std::memory_order_relaxed))) return 1.f;
    const bool mine = (ts && a == ts) || (g_fh4.owner && a == g_fh4.seal);
    if (!mine) return 1.f;
    // human #141378: the form's core may have its own speed ([Spirit] FormCoreSpeed) in place of Transform speed
    const float base = sm0 > 0.f ? CoreSpeedFor(FormCoreOf(a), sm0) : 1.f;  // TASK #142639: this yokai's own core
    if (g_fh4.owner && a == g_fh4.seal && a == g_afterHitSeal.load(std::memory_order_relaxed) && g_afterHitFormT.load(std::memory_order_relaxed) == g_fh4.started) {
        const float t = (std::max)(base, g_afterHitMul.load(std::memory_order_relaxed)), ms = g_tailRampMs.load();  // human #143437
        const double e = ms > 0.f ? (Now() - g_afterHitT0.load()) * 1000.0 / ms : 1.0;
        return e >= 1.0 ? t : e <= 0.0 ? base : base + (t - base) * (float)e;
    }
    if (ts && a == ts) {
        const float t = g_tailMul.load() > 1.f ? g_tailMul.load() : base, ms = g_tailRampMs.load();
        const double e = ms > 0.f ? (Now() - g_tailT0.load()) * 1000.0 / ms : 1.0;
        return e >= 1.0 ? t : e <= 0.0 ? base : base + (t - base) * (float)e;
    }
    return base;
}
std::atomic<uint32_t> g_ftActs[4];
std::atomic<int> g_ftN{0};
std::atomic<double> g_rtT0{-100};
// #29: HasSkill is an item query, not proof that a soul core was used.
std::atomic<double> g_rtPendingT{-100};
std::atomic<uint32_t> g_rtPendingAct{0xFFFFFFFF};
std::atomic<double> g_rtAcceptT{-100};  // #66107: time of the last accept; unlike g_rtT0 never reset when the x8 window closes
std::atomic<int> g_rtMaxMs{1200};  // [Spirit] RunThrowMaxMs (0 = off)
// report #19: an accept the game did not follow with a throw (0x6310 -> attack 0x6224) ran the player's attacks at x8 for 1.2 s. The window
// closes as soon as the player enters an action that is neither the one at the accept nor in the throw category.
std::atomic<uint32_t> g_rtAct{0xFFFFFFFF}, g_rtClosedAct{0xFFFFFFFF};
std::atomic<double> g_rtClosedT{-100};
// report #22: an accept the game refused while the player kept the same action (idle 0x7D0 / ninja 0x6224) ran that action at x8 for up to
// 1.2 s (log 20:01:59.985 -> 20:02:01.109). [Spirit] RunThrowConfirmMs (default 200, 0 = off): if by then the game showed no use (no seal
// orb, no seal/throw action since the first ask), the window closes. A real use shows the throw action after ~13 ms and the orb after <= 92 ms.
std::atomic<double> g_rtFirstT{-100};
std::atomic<int> g_rtConfirmMs{200};
void* g_ftOrig = nullptr;
// human #61290/#61347: soul cores must not start in the air (jump/fall). Our attack cancel (gate patch + HasSkill(0xEDC9) = yes)
// also let them through mid-air. Generic in-air test from the player's position (chr+0x110, cm) sampled each frame from the base
// motion layer: compared with every sample of the last AirBlockMs (default 600), a height difference of more than AirBlockCm
// (default 40, 0 = off) that is steeper than AirBlockSlope (default 0.7 = 35 deg) against the ground distance moved = jumping or
// falling (a jump apex is still ~1-2 m above its take-off). Stairs/slopes stay below the slope limit, so they don't count.
std::atomic<int> g_airCm{40};
std::atomic<int> g_airMs{600};
std::atomic<float> g_airSlope{0.7f};
struct AirSample { double t; float y, x, z; };
AirSample g_airRing[128];
std::atomic<int> g_airHead{0};
void AirGateTick();
static void FormSteerBoost(uint64_t player);
void AirSampleTick(uint64_t pchr) {
    float q[3] = {};
    if (!Copy(q, pchr + 0x110, 12) || !std::isfinite(q[1])) return;
    const float y = q[1];
    const double now = Now();
    const int h = g_airHead.load(std::memory_order_relaxed);
    if (now - g_airRing[(h + 127) & 127].t < 0.008) return;  // ~1 sample per frame even with several layer-0 calls
    g_airRing[h & 127] = {now, y, q[0], q[2]};
    g_airHead.store((h + 1) & 127, std::memory_order_relaxed);
    AirGateTick();
}
// #61372: a running jump moved ~4x farther along the ground than up, so the slope test alone missed every real jump. Also in the air
// when the height curve bends like a throw (gravity): mean vertical speed of the last AirBendMs (150) differs from the 150 ms before
// it by more than AirBendCmS (150 cm/s). Stairs/slopes climb at a steady rate, so they don't bend.
std::atomic<int> g_airBend{150}, g_airBendMs{150};
bool AirAt(double t0, double t1, float& y0, float& y1) {  // heights nearest to t0 and t1
    const AirSample* a = nullptr; const AirSample* b = nullptr;
    for (const auto& s : g_airRing) {
        if (!(s.t > 0)) continue;
        if (!a || std::fabs(s.t - t0) < std::fabs(a->t - t0)) a = &s;
        if (!b || std::fabs(s.t - t1) < std::fabs(b->t - t1)) b = &s;
    }
    if (!a || !b || std::fabs(a->t - t0) > 0.03 || std::fabs(b->t - t1) > 0.03) return false;
    y0 = a->y; y1 = b->y; return true;
}
bool PlayerInAir(float* dyOut, float* bendOut = nullptr) {
    const int cm = g_airCm.load();
    if (cm <= 0) return false;
    const double now = Now(), win = g_airMs.load() / 1000.0;
    const AirSample* c = nullptr;
    for (const auto& s : g_airRing) if (s.t > 0 && (!c || s.t > c->t)) c = &s;
    if (!c || now - c->t > 0.1) return false;  // no fresh sample (menu/loading) = unknown = not in air
    float best = 0; bool air = false;
    for (const auto& s : g_airRing) {
        if (!(s.t > 0) || &s == c || c->t - s.t > win) continue;
        const float dy = std::fabs(c->y - s.y), dh = std::sqrt((c->x - s.x) * (c->x - s.x) + (c->z - s.z) * (c->z - s.z));
        if (dy > best) best = dy;
        if (dy > (float)cm && dy > g_airSlope.load() * dh) air = true;
    }
    const double h = g_airBendMs.load() / 1000.0;
    float ya = 0, ym = 0, yb = 0, yc = 0, bend = 0;
    if (h > 0 && AirAt(c->t - 2 * h, c->t - h, ya, ym) && AirAt(c->t - h, c->t, yb, yc)) {
        bend = std::fabs((yc - yb) - (ym - ya)) / (float)h;
        if (bend > (float)g_airBend.load() && best > 20.f) air = true;
    }
    if (dyOut) *dyOut = best;
    if (bendOut) *bendOut = bend;
    return air;
}
// human #61276: the running throw plays on the base layer 0 too, and x FastThrow there also ran the run's root motion 8x = the player
// shot forward (teleport). [Spirit] RunThrowDrag=1: while the sped-up window is open, each frame's ground move (x/z at chr+0x110) is cut
// back to 1/FastThrow of what the game applied, so the throw stays fast but the body keeps (about) its normal pace.
std::atomic<int> g_rtDrag{1};
void RunThrowDrag(uint64_t pchr, float m) {
    static float lx = 0, lz = 0; static bool have = false; static double lt = 0; static int n = 0; static float moved = 0, cut = 0;
    if (!(m > 1.f) || !g_rtDrag.load()) {
        if (have && n) Log("RunThrowDrag: %d frames, game moved %.0f cm, kept %.0f cm t=%.3f", n, moved, moved - cut, Now());
        have = false; n = 0; moved = cut = 0; return;
    }
    const double now = Now();
    if (have && now - lt < 0.004) return;  // several layer-0 calls per frame
    float p[3] = {};
    if (!Copy(p, pchr + 0x110, 12) || !std::isfinite(p[0]) || !std::isfinite(p[2])) return;
    if (have) {
        const float dx = p[0] - lx, dz = p[2] - lz, d = std::sqrt(dx * dx + dz * dz);
        if (d > 0.01f && d < 2000.f) {
            const float nx = lx + dx / m, nz = lz + dz / m;
            const float np[3] = {nx, p[1], nz};  // chr+0x110 alone is a copy the game rebuilds - move through the game's warp (as FormPin)
            if (!FormPinWarpCall(pchr, np)) { WrBytes(pchr + 0x110, &nx, 4); WrBytes(pchr + 0x118, &nz, 4); }
            moved += d; cut += d - d / m; p[0] = nx; p[2] = nz; ++n;
        }
    }
    lx = p[0]; lz = p[2]; lt = now; have = true;
}
float PlayerGroundSpeed() {  // cm/s over the last ~150 ms from the same samples (0 = unknown / standing)
    const double now = Now(); const AirSample* o = nullptr; const AirSample* n = nullptr;
    for (const auto& s : g_airRing) if (s.t > 0 && now - s.t <= 0.15) { if (!o || s.t < o->t) o = &s; if (!n || s.t > n->t) n = &s; }
    if (!o || !n || n->t - o->t < 0.05) return 0.f;
    return std::sqrt((n->x - o->x) * (n->x - o->x) + (n->z - o->z) * (n->z - o->z)) / (float)(n->t - o->t);
}
// human #61327: the 8x run start twitches (legs at 8x + the drag) for the ~0.3 s before the yokai is out. A soul core used while moving
// (>= RunFadeSpeed cm/s, default 200) fades the player's body out from the press over RunFadeMs (default 100) instead of 150+250 ms,
// so the start smoke hides it. Standing uses keep the normal fade.
std::atomic<int> g_runFadeMs{100}, g_runFadeSpeed{200};
std::atomic<double> g_runFadeAt{0};
// split from HkMotionSpeed (#160495): FormSteer pins the yokai after the attack's root motion; reads the action owner into a
static void MsSteerTick(uint64_t ctrl, uint8_t layer, uint64_t& a) {
    // human #130649: pin after the attack's root motion. Still cores never set steer, so they stay locked.
    if (Rd(ctrl + 0xE0, a) && a && layer == 0 && g_fh4.steer && g_fh4.owner && a == g_fh4.seal) {
        static thread_local int planting = 0;
        static double loggedStart = -1;
        if (!planting) {
            planting = 1;
            if (loggedStart != g_fh4.started) {
                loggedStart = g_fh4.started;
                Log("FormSteer: attack cannot move the yokai; the player position holds it t=%.3f", Now());
            }
            FormSteerBoost(g_fh4.owner);
            FormSteerHold(g_fh4.owner, a, Now());
            planting = 0;
        }
    }
}
// split from HkMotionSpeed (#160495): RunThrow pending item query confirm / cancel, and close on leaving the throw
static void RtPendingTick(uint64_t a) {
    if (a == FkPlayer()) {
        const double now = Now(), pending = g_rtPendingT.load();
        const uint32_t cur = PlayerActId(a);
        if (!ScOn() || g_fh4.owner) g_rtPendingT.store(-100);
        else if (pending >= 0) {
            const int configured = g_rtConfirmMs.load();
            const int timeout = configured > 0 ? (std::min)(configured, 200) : 200;
            const auto decision = sealuse::Check(now, pending, g_rtPendingAct.load(), cur, timeout);
            if (decision == sealuse::Decision::Confirm) {
                double expected = pending;
                if (g_rtPendingT.compare_exchange_strong(expected, -100)) {
                    g_rtAct.store(cur); g_rtFirstT.store(now);
                    g_rtAcceptT.store(now); g_rtT0.store(now);
                    Log("RunThrow: confirmed seal action 0x%X after pending item query t=%.3f", cur, now);
                    const float speed = PlayerGroundSpeed();
                    if (g_runFadeMs.load() > 0 && speed >= (float)g_runFadeSpeed.load()) {
                        g_runFadeAt.store(now);
                        Log("RunFade: confirmed moving seal %.0f cm/s t=%.3f", speed, now);
                    }
                }
            } else if (decision == sealuse::Decision::Cancel) {
                g_rtPendingT.store(-100);
            }
        }
        // The multiplier is returned, never written into persistent game rate state.
        // Leaving the verified throw immediately returns the game's original rate and disables drag/fade.
        if (!sealuse::ThrowAction(cur) || !ScOn()) {
            g_rtT0.store(-100);
            g_runFadeAt.store(0);
        }
    }
}
// split from HkMotionSpeed (#160495): is RunThrow still open for this call (closes on Fast summon, throw end, foreign act, no orb)
static bool RtOpenTick(uint64_t a, float m) {
    bool rtOn = m > 1.f && g_rtMaxMs.load() > 0 && a == FkPlayer() && !g_fh4.owner && (Now() - g_rtT0.load()) * 1000.0 < g_rtMaxMs.load();
    if (rtOn && FastPress()) {  // human #144164: RunThrow is Transform only; a press the spawn hit turned into Fast summon plays at FastSummonPlayerSpeed
        rtOn = false;
        if (g_rtT0.exchange(-100) > -50) Log("RunThrow: closed - this press is Fast summon (FastSummonPlayerSpeed rules its arm animation) t=%.3f", Now());
    }
    if (rtOn && g_throwDoneT > g_rtT0.load()) {  // #66107: the throw of this accept is over (player left the throw actions) -> no more x8
        rtOn = false;
        if (g_rtT0.exchange(-100) > -50) Log("RunThrow: closed - the throw ended %.2f s ago, normal speed t=%.3f", Now() - g_throwDoneT, Now());
    }
    if (rtOn) {
        const uint32_t cur = PlayerActId(a), at = g_rtAct.load();
        if (cur != at && cur != 0xFFFF && cur != 0xFFFFFFFF && !UseCategoryAct(cur)) {
            rtOn = false;
            g_rtClosedAct.store(cur); g_rtClosedT.store(Now());
            if (g_rtT0.exchange(-100) > -50) Log("RunThrow: closed - act 0x%X -> 0x%X is not a soul-core throw, normal speed t=%.3f", at, cur, Now());
        } else if (const int cms = g_rtConfirmMs.load(); cms > 0 && g_orbHooked.load() && !UseCategoryAct(cur)) {
            const double t1 = g_rtFirstT.load(), now = Now();
            if ((now - t1) * 1000.0 >= cms && !UseConfirmedSince(t1)) {
                rtOn = false;
                g_rtClosedAct.store(cur); g_rtClosedT.store(now);  // the game's repeated asks in this same action do not re-open it
                if (g_rtT0.exchange(-100) > -50)
                    Log("RunThrow: closed - no seal orb / throw %.0f ms after the accept (the game did not use the core), normal speed (act 0x%X) t=%.3f",
                        (now - t1) * 1000.0, cur, now);
            }
        }
    }
    return rtOn;
}
// FastPoseRate helpers (split #163592)
static __forceinline void FastPoseProgress(const uint8_t layer, const int& intLayer, const double now, double& lastT, double& prog, const float& lastRate) {
    if ((int)layer == intLayer) {
        const double dt = now - lastT;
        if (dt > 0 && dt < 0.25) prog += dt * 1000.0 * lastRate;
        lastT = now;
    }
}
// split from HkMotionSpeed (#160495): Fast summon pose hold / player speed; returns the rate to use, 0 = no override
static float FastPoseRate(uint64_t a, uint8_t layer, float r, float m) {
    if (a == FkPlayer()) {
        FastSpawnEarlyTick(a);  // human #143939
        static uint32_t poseLast = 0xFFFFFFFF; static double actT0 = 0, lastT = 0, prog = 0; static float lastRate = 1.f; static int intLayer = -1;
        static bool held = false; static double holdT0 = 0;
        const uint32_t id = PlayerActId(a);
        const double now = Now();
        if (id != poseLast && id != 0xFFFFFFFF) {
            if (poseLast != 0xFFFFFFFF && UseFamilyAct(poseLast) && UseCategoryAct(id) && !UseFamilyAct(id) && FastPress()) {
                const uint32_t was = g_poseActId.load();
                const double old = g_poseLenMs.load(), len = was == poseLast ? (std::max)(old, prog) : prog;  // anim ms, true whether held or not
                g_poseActId.store(poseLast); g_poseLenMs.store(len);
                if (was != poseLast || std::fabs(len - old) > 0.5) FastPoseSave();
                Log("FastSummon pose: toss 0x%X ended after %.0f ms (%s %.0f ms, own length %.0f anim ms, hold %d ms) -> 0x%X t=%.3f", poseLast,
                    (now - actT0) * 1000.0, held ? "held" : "not held", held ? (now - holdT0) * 1000.0 : 0.0, len, g_fastPoseMs.load(), id, now);
            }
            poseLast = id; actT0 = lastT = now; prog = 0; lastRate = 1.f; intLayer = -1; held = false;
        }
        if (intLayer < 0) intLayer = layer;
        FastPoseProgress(layer, intLayer, now, lastT, prog, lastRate);
        if (id == g_poseActId.load() && FastPress()) {
            if (const float tr = sc_fast_pose_tail_rate(g_fastPoseMs.load(std::memory_order_relaxed), g_poseLenMs.load(), prog, held ? (now - holdT0) * 1000.0 : 0.0); tr > 0.f) {
                if (!held) { held = true; holdT0 = now;
                    Log("FastSummon pose: holding toss 0x%X end at %.0f/%.0f anim ms for %d ms (rate %.3f) t=%.3f", id, prog, g_poseLenMs.load(), g_fastPoseMs.load(), tr, now); }
                if ((int)layer == intLayer) lastRate = tr;
                return tr;
            }
        }
        // human #143572: after a Fast summon press the player plays the game's own use action (live 0x7D0 -> 0x28B2, 1012 ms at x1 before the
        // toss 0x28FB) before the hand-out pose; neither FastThrow (toss ids only) nor RunThrow (Transform only) covers it. Every use-category
        // action that is not a toss, from the press until the first toss, plays x FastSummonPlayerSpeed. Same rule for every core.
        {
            static double tossT = -100;
            const double press = g_pickT.load(std::memory_order_relaxed);
            if (UseFamilyAct(id)) { if (tossT < press) tossT = now; }
            else if (const float pm = g_fastPlayerMul.load(std::memory_order_relaxed); pm > 1.f && FastPress() && tossT < press && UseCategoryAct(id)) {
                static uint32_t lid = 0; static double lpress = -1;
                if (id != lid || press != lpress) { lid = id; lpress = press;
                    Log("FastSummon player: action 0x%X layer %u rate %.3f -> %.3f (FastSummonPlayerSpeed, +%.0f ms after the press) t=%.3f", id, layer, r, r * pm, (now - press) * 1000.0, now); }
                if ((int)layer == intLayer) lastRate = r * pm;
                return r * pm;
            }
        }
        if ((int)layer == intLayer) lastRate = r * ThrowMul(id, m);
    }
    return 0.f;
}
float HkMotionSpeed(uint64_t ctrl, uint8_t layer, uint8_t flag) {
    const float r = ((float (*)(uint64_t, uint8_t, uint8_t))g_ftOrig)(ctrl, layer, flag);
    uint64_t a = 0;
    MsSteerTick(ctrl, layer, a);
    if (!(r > 0.f) || r > 50.f) return r;
    if (!a) return r;
    if (layer == 0 && a == FkPlayer()) AirSampleTick(a);
    if (const float sm = SealRateMul(a); sm != 1.f) {
        static uint64_t loggedA = 0; static float loggedM = 0; static double loggedT = 0;
        if (a != loggedA || (std::fabs(sm - loggedM) >= 0.5f && Now() - loggedT > 0.05) || (sm != loggedM && Now() - loggedT > 2) || (sm != loggedM && sm == g_tailMul.load())) {
            loggedA = a; loggedM = sm; loggedT = Now();
            Log("SealSpeed: seal %llX rate %.3f x%.2f t=%.3f", (unsigned long long)a, r, sm, Now());
        }
        return r * sm;
    }
    const float m = (ScOn() || FastPress()) ? g_ftMul.load() : 0.f;  // human #61869: forms OFF = no FastThrow / RunThrow; TASK #136502 Fast summon keeps the toss speed
    RtPendingTick(a);
    bool rtOn = RtOpenTick(a, m);
    if (layer == 0 && a == FkPlayer()) RunThrowDrag(a, rtOn ? m : 0.f);
    if (rtOn) {
        static double lt = 0;
        if (Now() - lt > 1.0) { lt = Now(); Log("RunThrow: player layer %u rate %.3f -> %.3f (act 0x%X) t=%.3f", layer, r, r * m, PlayerActId(a), Now()); }
        return r * m;
    }
    // TASK #142414/#142704 (human #142412/#142702): FastSummonPoseMs holds the END of the last toss action of a Fast summon (the action the
    // player leaves straight into a same-category non-toss action, live 28FD -> 28FB -> 28AF: 28FB is the pose, 28AF only blends to idle).
    // Its own length is learned in animation ms (time x the rate it played at) and kept in the ini; its last quarter plays over the hold.
    if (const float o = FastPoseRate(a, layer, r, m); o > 0.f) return o;
    if (a != FkPlayer()) return r;
    const uint32_t id = PlayerActId(a);
    const float tm = ThrowMul(id, m);
    if (tm == 1.f) return r;
    static uint32_t loggedId = 0; static double loggedT = 0;
    if (id != loggedId || Now() - loggedT > 5) { loggedId = id; loggedT = Now();
        Log("FastThrow: player action 0x%X layer %u rate %.3f -> %.3f (%s) t=%.3f", id, layer, r, r * tm, FastPress() ? "Fast summon: FastSummonPlayerSpeed" : "FastThrow", Now()); }
    return r * tm;
}
void FastThrowInstall() {
    const int pct = IniInt(L"Spirit", L"FastThrow", 0);
    g_rtMaxMs.store(IniInt(L"Spirit", L"RunThrowMaxMs", 1200));
    g_formSizeWatch.store(IniInt(L"Debug", L"FormSizeWatch", 0));  // diagnostic only (Dr2/Dr3 watch), off by default  // human #144446
    g_rtConfirmMs.store(IniInt(L"Spirit", L"RunThrowConfirmMs", 200));
    g_rtDrag.store(IniInt(L"Spirit", L"RunThrowDrag", 1));
    g_runFadeMs.store(IniInt(L"Spirit", L"RunFadeMs", 100)); g_runFadeSpeed.store(IniInt(L"Spirit", L"RunFadeSpeed", 200));
    g_airCm.store(IniInt(L"Spirit", L"AirBlockCm", 40)); g_airMs.store(IniInt(L"Spirit", L"AirBlockMs", 600)); g_airSlope.store(IniInt(L"Spirit", L"AirBlockSlopePct", 70) / 100.f); g_airBend.store(IniInt(L"Spirit", L"AirBendCmS", 150)); g_airBendMs.store(IniInt(L"Spirit", L"AirBendMs", 150));  // human #61234: running soul-core throw sped up too
    { wchar_t tb[32]; GetPrivateProfileStringW(L"Spirit", L"SealTailSpeed", L"2", tb, 32, IniPath()); g_tailMul.store((float)wcstod(tb, nullptr)); }
    { wchar_t tb[32]; GetPrivateProfileStringW(L"Spirit", L"SealSpeed", L"1.6", tb, 32, IniPath()); g_sealMul.store((float)wcstod(tb, nullptr)); }
    g_sealIniMul.store(g_sealMul.load());
    { wchar_t tb[32]; GetPrivateProfileStringW(L"Spirit", L"FastSummonSpeed", L"0", tb, 32, IniPath());  // TASK #136502
      g_fastSpeed.store(sc_fast_speed_clamp((int)std::lround(wcstod(tb, nullptr) * 10.0))); }
    g_tailRampMs.store((float)IniInt(L"Spirit", L"SealTailRampMs", 250));
    const bool tail = g_tailMul.load() > 1.f && IniInt(L"Spirit", L"SealEndOnHit", 0) > 0;
    const bool sspeed = g_sealMul.load() > 1.f && IniInt(L"Spirit", L"FormHide", 0) == 4;
    const bool fastOwn = g_fastSpeed.load() > SC_FAST_SPEED_MIN;  // TASK #136502: Fast summon's own speed needs the same hooks
    g_fastSmoke.store(IniInt(L"Spirit", L"FastSummonSmoke", 0));
    g_fastTrace.store(IniInt(L"Spirit", L"FastSummonTrace", 0)); g_fastTraceQuietMs.store(IniInt(L"Spirit", L"FastSummonTraceQuietMs", 0));  // TASK #137616  // TASK #137013: 0 = Fast summon has no smoke
    { wchar_t tb[32]; GetPrivateProfileStringW(L"Spirit", L"FastSummonStartSpeed", L"1", tb, 32, IniPath()); g_fastStartMul.store(sc_fast_edge_clamp((float)wcstod(tb, nullptr)));
      GetPrivateProfileStringW(L"Spirit", L"FastSummonEndSpeed", L"6", tb, 32, IniPath()); g_fastEndMul.store(sc_fast_edge_clamp((float)wcstod(tb, nullptr))); }  // TASK #137323
    { wchar_t tb[32]; GetPrivateProfileStringW(L"Spirit", L"FastSummonPlayerSpeed", L"2", tb, 32, IniPath()); g_fastPlayerMul.store((std::clamp)((float)wcstod(tb, nullptr), 1.f, 8.f)); }  // human #143572
    g_fastSpawnCm.store((std::clamp)(IniInt(L"Spirit", L"FastSummonSpawnCm", 0), 0, 600));  // human #143782
    g_fastSpawnSide.store((std::clamp)(IniInt(L"Spirit", L"FastSummonSpawnSideCm", 0), -300, 300));  // human #143826
    g_fastEarlyF.store((std::clamp)((int)GetPrivateProfileIntW(L"Spirit", L"FastSummonSpawnEarlyF", 0, IniPath()), 0, 60));  // human #143939
    Log("FastSummon player: your own actions through the toss x%.1f [Spirit] FastSummonPlayerSpeed (1 = the game's speed, FastThrow not used, human #143572/#143756)", g_fastPlayerMul.load());
    g_fastPoseMs.store(sc_fast_pose_ms_clamp(IniInt(L"Spirit", L"FastSummonPoseMs", 200)));  // TASK #142414 (human #142412)
    FastPoseLoad();  // TASK #142704
    Log("FastSummon pose: hold %d ms (FastSummonPoseMs, 0 = off), toss 0x%X own length %.0f anim ms (%s) (TASK #142748)", g_fastPoseMs.load(),
        g_poseActId.load(), g_poseLenMs.load(), g_poseActId.load() == 0xFFFFFFFF ? "not learned yet: the first Fast summon measures it" : "learned");
    const bool fastEdge = g_fastStartMul.load() > 1.f || g_fastEndMul.load() > 1.f || g_fastPlayerMul.load() > 1.f;  // human #143572
    Log("FastSummon: yokai speed %s (x%.2f now) [Spirit] FastSummonSpeed (TASK #136502), smoke %s (FastSummonSmoke, TASK #137013)",
        g_fastSpeed.load() > 0 ? "own value" : "= 90% of Transform speed", FastSummonMul(), g_fastSmoke.load() ? "kept" : "off");
    Log("FastSummon: startup x%.1f [Spirit] FastSummonStartSpeed, end pose x%.1f FastSummonEndSpeed (1 = off, attack keeps x%.2f) (TASK #137323)",
        g_fastStartMul.load(), g_fastEndMul.load(), FastSummonMul());
    if (pct <= 1 && !tail && !sspeed && !fastOwn && !fastEdge) return;
    wchar_t ab[128] = {};
    GetPrivateProfileStringW(L"Spirit", L"FastThrowActs", L"28FD,28FB,28B6", ab, 128, IniPath());
    int n = 0;
    for (wchar_t* q = ab; *q && n < 4;) {
        while (*q == L',' || *q == L' ') ++q;
        if (!*q) break;
        wchar_t* e = nullptr;
        const unsigned long v = wcstoul(q, &e, 16);
        if (e == q) break;
        if (v) g_ftActs[n++].store((uint32_t)v);
        q = e;
    }
    g_ftN.store(n);
    static const uint8_t pro[] = {0x48,0x8B,0xC4,0x48,0x89,0x58,0x08,0x48,0x89,0x68,0x10,0x48,0x89,0x70,0x18,0x48,0x89,0x78,0x20};
    const uint32_t fnRva = Grva(kComputeMotionSpeedFn);
    if (!fnRva || !FormHideCodeMatches(kComputeMotionSpeedFn, pro, sizeof(pro))) { Log("FastThrow: 134E68 prologue differs - off"); PSkip_Off("BossRematch", "FastThrow", "FastThrow"); return; }  // #163749
    const uint64_t target = g_base + fnRva;
    std::vector<uint32_t> calls;
    {   // Scan executable sections for direct E8 callers of ComputeMotionSpeed (18 on v2.02, 19 on DLC2) inside .pdata functions.
        const auto* dos = (const IMAGE_DOS_HEADER*)g_base;
        const auto* nt = (const IMAGE_NT_HEADERS64*)(g_base + dos->e_lfanew);
        const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
        for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
            if ((sec->Characteristics & (IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_READ)) != (IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_READ)) continue;
            if (sec->Misc.VirtualSize < 5) continue;
            const uint8_t* lo = (const uint8_t*)(g_base + sec->VirtualAddress);
            const uint8_t* hi = lo + sec->Misc.VirtualSize;
            for (const uint8_t* p = lo; p + 5 <= hi;) {
                const uint8_t* f = (const uint8_t*)memchr(p, 0xE8, (size_t)(hi - p) - 4);
                if (!f) break;
                int32_t rel = 0;
                memcpy(&rel, f + 1, 4);
                if ((uint64_t)(f + 5) + (int64_t)rel == target) {
                    DWORD64 ib = 0;
                    if (RtlLookupFunctionEntry((DWORD64)f, &ib, nullptr))
                        calls.push_back((uint32_t)((uint64_t)f - g_base));
                }
                p = f + 1;
            }
        }
    }
    if (calls.size() < 12 || calls.size() > 64) {
        Log("FastThrow: found %zu callers of +%X (expected 12..64) - off", calls.size(), fnRva);
        PSkip_Off("BossRematch", "FastThrow", "FastThrow"); return;  // #163749
    }
    g_ftOrig = (void*)target;
    unsigned k = 0;
    for (uint32_t rva : calls) {
        const char* why = nullptr; void* original = nullptr;
        if (!InstallCallRetargetAt((uint8_t*)(g_base + rva), "call:FastThrow134E68", (void*)&HkMotionSpeed, &original, &why)) {
            Log("FastThrow: hook +%X failed (%s)", rva, why ? why : "?"); break;
        }
        ++k;
    }
    g_ftMul.store(pct > 1 ? (float)pct : 0.f);
    Log("FastThrow: x%d on actions %d ids, hooks %u/%zu; SealSpeed x%.2f%s; SealTailSpeed x%.2f%s ramp %.0f ms", pct, n, k, calls.size(), g_sealMul.load(),
        sspeed ? "" : " (off)", g_tailMul.load(), tail ? "" : " (off)", g_tailRampMs.load());
    if (!sspeed) g_sealMul.store(0.f);
    if (k != calls.size()) { g_tailMul.store(0.f); g_sealMul.store(0.f); }  // partial hook set: no tail speedup, SealEndOnHit falls back to the despawn
    else g_ftHooked.store(true);
}
// pc #56515 [Spirit] OrbSkip=1: the seal item throws an orb object (322468 per-frame update, notes/soulcore-orb-56515.md) that shows
// effect 0x6254D and flies until the ground test 6A3BB0 (call 322DD9) hits; only then does the landing object burst and spawn the yokai
// (+0.67 s on ally, +2.6 s on pc). Two call retargets inside 322468, both only for the seal orb (orb effect param O+0x644 == 0x6254D):
// 322DD9 ground test returns 1 on the first flying tick (lands next to the player), 322958 skips creating the orb effect (zero handle,
// the game's own failure result at 29F0E7). Ally live /proc test #56515: no 0x6254D, burst +0.13 s, yokai +0.41 s (was +0.67 s).
void* g_orbLandOrig = nullptr;
void* g_orbFxOrig = nullptr;
std::atomic<uint32_t> g_orbHits{0};
uint64_t HkOrbGround(uint64_t o, uint64_t edx, uint64_t r8, uint64_t r9) {
    uint32_t fx = 0;
    if ((ScOn() || FastPress()) && o > 0x10000 && Rd(o + OrbFxOff(), fx) && fx == 0x6254D) {  // human #61869; TASK #136502 Fast summon
        g_orbT.store(Now());
        if (g_orbHits.fetch_add(1) < 4) Log("OrbSkip: seal orb %llX lands on its first tick t=%.3f", (unsigned long long)o, Now());
        return 1;
    }
    return ((uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t))g_orbLandOrig)(o, edx, r8, r9);
}
uint64_t HkOrbFx(uint64_t ctrl, uint64_t out, uint64_t fx, uint64_t r9, uint64_t s5, uint64_t s6, uint64_t s7, uint64_t s8) {
    if ((uint32_t)fx == 0x6254D && out > 0x10000 && (ScOn() || FastPress())) {  // human #61869; TASK #136502 Fast summon
        *(volatile uint32_t*)out = 0;
        g_orbT.store(Now());
        Log("OrbSkip: orb effect 0x6254D skipped (ctrl %llX) t=%.3f", (unsigned long long)ctrl, Now());
        return out;
    }
    return ((uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t))g_orbFxOrig)(ctrl, out, fx, r9, s5, s6, s7, s8);
}
void OrbSkipInstall() {
    if (IniInt(L"Spirit", L"OrbSkip", 0) <= 0) return;
    const uint32_t landRva = Grva(0x322DD3), landCallRva = Grva(0x322DD9);
    const uint32_t fxRva = Grva(0x322955), fxCallRva = Grva(0x322958);
    // Verify surrounding opcodes (ignoring build-specific rel32) and both callee prologues (ground test + orb-effect spawn).
    static const uint8_t landPre[] = {0x81,0xC2,0x32,0x05,0x00,0x00,0xE8};
    static const uint8_t landPost[] = {0x84,0xC0,0x74,0x21};
    static const uint8_t landPro[] = {0x48,0x8B,0xC4,0x55,0x53,0x56,0x57,0x41,0x54,0x41,0x56,0x41,0x57,0x48,0x8D,0xA8,0x08,0xFE,0xFF,0xFF,0x48,0x81,0xEC,0xC0};
    static const uint8_t fxPre[] = {0x48,0x8B,0xCF,0xE8};
    static const uint8_t fxPost[] = {0x8B,0x08,0x89,0x4F,0x78};
    static const uint8_t fxPro[] = {0x40,0x55,0x53,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8D,0x6C,0x24,0xA8,0x48,0x81,0xEC,0x58,0x01,0x00};
    uint8_t lb[15] = {}, fb[13] = {}, lp[sizeof(landPro)] = {}, fp[sizeof(fxPro)] = {};
    int32_t landRel = 0, fxRel = 0;
    bool ok = landRva && landCallRva == landRva + 6 && fxRva && fxCallRva == fxRva + 3 &&
              Copy(lb, g_base + landRva, sizeof(lb)) && Copy(fb, g_base + fxRva, sizeof(fb)) &&
              memcmp(lb, landPre, sizeof(landPre)) == 0 && memcmp(lb + 11, landPost, sizeof(landPost)) == 0 &&
              memcmp(fb, fxPre, sizeof(fxPre)) == 0 && memcmp(fb + 8, fxPost, sizeof(fxPost)) == 0;
    if (ok) {
        memcpy(&landRel, lb + 7, 4);
        memcpy(&fxRel, fb + 4, 4);
        const uint64_t landCallee = g_base + landCallRva + 5 + (int64_t)landRel;
        const uint64_t fxCallee = g_base + fxCallRva + 5 + (int64_t)fxRel;
        ok = Copy(lp, landCallee, sizeof(lp)) && memcmp(lp, landPro, sizeof(landPro)) == 0 &&
             Copy(fp, fxCallee, sizeof(fp)) && memcmp(fp, fxPro, sizeof(fxPro)) == 0;
    }
    if (!ok) {
        Log("OrbSkip: 322468 call bytes differ (not this game build) - off");
        PSkip_Off("BossRematch", "OrbSkip", "OrbSkip");  // #163749
        return;
    }
    const char* why = nullptr;
    if (!InstallCallRetargetAt((uint8_t*)(g_base + landCallRva), "call:OrbSkipGround", (void*)&HkOrbGround, &g_orbLandOrig, &why)) {
        Log("OrbSkip: ground hook failed (%s) - off", why ? why : "?"); return;
    }
    if (!InstallCallRetargetAt((uint8_t*)(g_base + fxCallRva), "call:OrbSkipFx", (void*)&HkOrbFx, &g_orbFxOrig, &why))
        Log("OrbSkip: orb effect hook failed (%s) - orb lands at once but its effect may flash", why ? why : "?");
    g_orbHooked.store(true);  // report #22: the ground hook alone sees every seal orb (first flying tick)
    Log("OrbSkip: on (seal orb lands on its first tick, orb effect 0x6254D off)");
}
// human #61347: in the air the item gate patch is put back to the game's own 'test al,al' (so the gate asks HasSkill, which says no
// in the air), and re-applied on landing. Flipped only when the state changes (one 2-byte CAS).
std::atomic<uint64_t> g_acGate{0};
int AcGateSet(bool want);
void AirGateTick() {
    PickPoll();  // human #81220: per-core pick at the d-pad edge
    if (!g_acGate.load()) return;
    const bool air = PlayerInAir(nullptr), off = !ScOn();  // human #61869: forms OFF = game's check too
    const bool want = !air && !off;
    if (AcGateSet(want) == 1) {
        static int n = 0;
        if (n++ < 20) Log("AirBlock: item gate %s (%s) t=%.3f", want ? "attack-cancel patch on" : "back to the game's check", off ? "soul core forms OFF" : air ? "in the air" : "landed", Now());
    }
}
// pc #58429 [Spirit] AttackCancel=1: soul-core use (d-pad item whose itemdef+54 != 0 = yokai charId) cancels any attack.
// Item gate 236361C (IsEnableItemAction) lets items through only in actions with data+18 bit24; its soul-core path (deny bits
// data+0 b18 / +18 b33 / +110 b37 / +F8 b11, cond 2, next action too) is gated by HasSkill(0xEDC9) (vt+D0 = 28A88C).
// `test al,al` after that call -> `or al,1` = skill treated as learned; every other check stays (notes/attack-cancel-re.md).
// Found by AOB (site chk:AttackCancelGate, group ACANCEL), so it follows the code across game patches; no soul-core id lists.
bool AcPatch2(uint64_t a, uint8_t b0, uint8_t b1) {  // 2 bytes inside one aligned qword: single CAS
    const uint64_t w = a & ~7ull;
    if (a + 2 > w + 8) return false;
    DWORD old = 0;
    if (!VirtualProtect((void*)w, 8, PAGE_EXECUTE_READWRITE, &old)) return false;
    volatile LONG64* q = (volatile LONG64*)w;
    const LONG64 cur = *q;
    LONG64 nw = cur;
    ((uint8_t*)&nw)[a - w] = b0; ((uint8_t*)&nw)[a - w + 1] = b1;
    const bool ok = InterlockedCompareExchange64(q, nw, cur) == cur;
    VirtualProtect((void*)w, 8, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void*)w, 8);
    return ok;
}
// human #61869: the item gate bytes as wanted (true = 'or al,1' attack cancel, false = the game's 'test al,al'), from the game thread
// (AirGateTick) or the menu. 1 = changed, 0 = already so / no gate, -1 = the write failed.
std::atomic<int> g_acGateOn{0};
SRWLOCK g_acGateLock = SRWLOCK_INIT;
int AcGateSet(bool want) {
    const uint64_t g = g_acGate.load();
    if (!g) return 0;
    AcquireSRWLockExclusive(&g_acGateLock);
    int r = 0;
    if ((g_acGateOn.load() != 0) != want) {
        r = AcPatch2(g, want ? 0x0C : 0x84, want ? 0x01 : 0xC0) ? 1 : -1;
        if (r > 0) g_acGateOn.store(want ? 1 : 0);
    }
    ReleaseSRWLockExclusive(&g_acGateLock);
    return r;
}
// pc #58506: the gate patch alone did not cancel (human #58502: item queued, the running attack ignored pad cmd 0x18). The attack's
// action data checks the same skill, so answer HasSkill(0xEDC9) = yes at its source: the ctrl class's vt+D0 (28A88C, found by
// AOB fn:HasSkill; its one .rdata vtable slot is found by scanning for the pointer). Only id 0xEDC9 is changed; logs which
// callers ask (first 16 return addresses) so a test shows whether the action graph uses this path.
using HasSkillFn = uint64_t (*)(uint64_t, uint32_t, uint32_t);
HasSkillFn g_hasSkillOrig = nullptr;
std::atomic<uint64_t> g_acCallers[16];
std::atomic<uint32_t> g_acCalls{0};
uint64_t HkHasSkill(uint64_t ctrl, uint32_t id, uint32_t p3) {
    const uint64_t r = g_hasSkillOrig(ctrl, id, p3);
    if ((uint16_t)id == 0xEDC9) PickPoll();  // human #81220: the accept is the press: decide before any gate below
    if (!ScOn()) return r;  // human #61869: forms OFF = the game's own answer (no AirBlock / RunThrow / RunFade)
    if ((uint16_t)id != 0xEDC9) return r;
    const uint64_t ra = (uint64_t)_ReturnAddress() - g_base;
    for (auto& c : g_acCallers) {
        uint64_t cur = c.load();
        if (cur == ra) break;
        if (!cur && c.compare_exchange_strong(cur, ra)) { Log("AttackCancel: HasSkill(0xEDC9) asked from +%llX (game says %d) -> 1", (unsigned long long)ra, (int)(r & 0xFF)); break; }
    }
    g_acCalls.fetch_add(1);
    if (uint64_t a = 0; Rd(ctrl + 0xE0, a) && a && a == FkPlayer() && !g_fh4.owner) {
        float dy = 0;
        if (PlayerInAir(&dy)) {  // human #61290/#61347: no attack-cancel yes in the air (the item gate patch is off in the air too)
            // 2026-12-20: answer with the GAME's own value, never 'no'. Forcing 'no' broke the vanilla seal + crouch cancel of an
            // aerial during its landing recovery (0x6272, game said 1): the in-air test keeps 'air' for AirBlockMs (600) after landing.
            static double lt = 0;
            if (Now() - lt > 1.0) { lt = Now(); float bd = 0; PlayerInAir(nullptr, &bd); Log("AirBlock: in the air -> the game's own answer %d (height range %.0f cm, bend %.0f cm/s, act 0x%X) t=%.3f", (int)(r & 0xFF), dy, bd, PlayerActId(a), Now()); }
            return r;
        }
    }
    if (uint64_t a = 0; Rd(ctrl + 0xE0, a) && a && a == FkPlayer() && !g_fh4.owner) {
        // #29: every d-pad item reaches this query. Arm only; no rate, drag, fade,
        // or accepted-use timestamp changes until HkMotionSpeed observes a seal action.
        const double now = Now();
        if (now - g_rtPendingT.load() > 0.2 && now - g_rtT0.load() > 0.2) {
            g_rtPendingAct.store(PlayerActId(a));
            g_rtPendingT.store(now);
        }
    }
    return (r & 0xFF) ? r : 1;
}
// TASK #197728: the one .rdata vtable slot of HasSkill. Stock: the slot holds fn. When another module swapped that slot first
// (a vtable hook), it holds a pointer into that module, which keeps fn as its original (8-byte aligned, in its non-code
// sections). So: a slot pointing into another loaded module, between two game-code pointers (inside a vtable), whose module
// holds fn. Returns the number of slots found (1 = *slot set, *cur = what it holds).
static bool ModHoldsQword(uint64_t addrIn, uint64_t want) {
    HMODULE m = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)addrIn, &m) || !m) return false;
    if ((uint64_t)m == g_base) return false;
    const auto* nt = (const IMAGE_NT_HEADERS64*)((uint64_t)m + ((const IMAGE_DOS_HEADER*)m)->e_lfanew);
    const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        if (sec->Characteristics & IMAGE_SCN_MEM_EXECUTE) continue;
        if (!(sec->Characteristics & IMAGE_SCN_MEM_READ)) continue;
        const uint64_t a0 = ((uint64_t)m + sec->VirtualAddress + 7) & ~7ull, a1 = (uint64_t)m + sec->VirtualAddress + sec->Misc.VirtualSize;
        for (uint64_t a = a0; a + 8 <= a1; a += 8) {
            uint64_t v = 0;
            if (!Copy(&v, a, 8)) break;
            if (v == want) return true;
        }
    }
    return false;
}
static int HasSkillSlot(uint64_t fn, uint64_t* slotOut, uint64_t* curOut) {
    const auto* dos = (const IMAGE_DOS_HEADER*)g_base;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(g_base + dos->e_lfanew);
    const uint64_t end = g_base + nt->OptionalHeader.SizeOfImage;
    uint64_t tx0 = 0, tx1 = 0;
    const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec)
        if (!memcmp(sec->Name, ".text", 5)) { tx0 = g_base + sec->VirtualAddress; tx1 = tx0 + sec->Misc.VirtualSize; }
    int hits = 0;
    sec = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        if (memcmp(sec->Name, ".rdata", 6)) continue;
        const uint64_t a0 = (g_base + sec->VirtualAddress + 7) & ~7ull, a1 = g_base + sec->VirtualAddress + sec->Misc.VirtualSize;
        for (uint64_t a = a0; a + 8 <= a1; a += 8)
            if (*(const uint64_t*)a == fn) { *slotOut = a; *curOut = fn; ++hits; }
    }
    if (hits || !tx0) return hits;
    sec = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        if (memcmp(sec->Name, ".rdata", 6)) continue;
        const uint64_t a0 = (g_base + sec->VirtualAddress + 15) & ~7ull, a1 = g_base + sec->VirtualAddress + sec->Misc.VirtualSize - 8;
        for (uint64_t a = a0; a + 8 <= a1; a += 8) {
            const uint64_t v = *(const uint64_t*)a;
            if (v >= g_base && v < end) continue;
            if (v < 0x10000 || v >= 0x7FFFFFFF0000ull) continue;
            const uint64_t lo = *(const uint64_t*)(a - 8), hi = *(const uint64_t*)(a + 8);
            if (lo < tx0 || lo >= tx1 || hi < tx0 || hi >= tx1) continue;
            if (!ModHoldsQword(v, fn)) continue;
            *slotOut = a; *curOut = v; ++hits;
        }
    }
    if (hits) Log("AttackCancel: HasSkill slot holds another module's hook (%d slot(s) found by their saved original)", hits);
    return hits;
}
void AttackCancelSkillInstall() {
    static const uint8_t want[] = {0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x6C,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,
                                   0x48,0x83,0xEC,0x20,0x48,0x8B,0x99,0xE0,0x00,0x00,0x00,0x45,0x33,0xED,0x0F,0xB7,0xF2,0x4C,0x8B,0xF9,0x48,0x85,0xDB};
    const uint64_t fn = (uint64_t)Site("fn:HasSkill");
    uint8_t b[sizeof(want)] = {};
    // v2.02 allocates movzx esi,dx / mov r15,rcx (F2 / F9); DLC2 allocates edi / r14 (FA / F1).
    const bool ok = fn && Copy(b, fn, sizeof(b)) && memcmp(b, want, 40) == 0 && b[41] == 0x4C && b[42] == 0x8B &&
                    ((b[40] == 0xF2 && b[43] == 0xF9) || (b[40] == 0xFA && b[43] == 0xF1)) && memcmp(b + 44, want + 44, 3) == 0;
    if (!ok) { Log("AttackCancel: HasSkill pattern not found - skill hook off"); PSkip_Off("BossRematch", "AttackCancel skill hook", "AttackCancel"); return; }  // #163749
    uint64_t slot = 0, cur = fn;
    int hits = HasSkillSlot(fn, &slot, &cur);
    if (hits != 1) { Log("AttackCancel: HasSkill vtable slots=%d (want 1) - skill hook off", hits); PSkip_Off("BossRematch", "AttackCancel skill hook", "AttackCancel"); return; }  // #163749
    DWORD old = 0;
    if (!VirtualProtect((void*)slot, 8, PAGE_READWRITE, &old)) { Log("AttackCancel: vtable slot not writable - skill hook off"); return; }
    // TASK #197728: chain, never assume the slot is stock. Keep whatever pointer the slot holds now (the game's HasSkill, or another
    // module's hook that calls HasSkill itself) and swap only if it is still that pointer; a module that swaps it in between is
    // re-read and chained too.
    bool done = false;
    for (int tries = 0; tries < 16 && !done; ++tries) {
        cur = *(volatile uint64_t*)slot;
        if (cur == (uint64_t)&HkHasSkill) { done = true; break; }
        g_hasSkillOrig = (HasSkillFn)cur;
        MemoryBarrier();
        done = (uint64_t)InterlockedCompareExchange64((volatile LONG64*)slot, (LONG64)(uint64_t)&HkHasSkill, (LONG64)cur) == cur;
    }
    VirtualProtect((void*)slot, 8, old, &old);
    if (!done) { Log("AttackCancel: vtable slot kept changing - skill hook off"); PSkip_Off("BossRematch", "AttackCancel skill hook", "AttackCancel"); return; }
    if (cur != fn) Log("AttackCancel: skill hook on, chained onto another module's hook (vtable +%llX holds %p, HasSkill +%llX)", (unsigned long long)(slot - g_base), (void*)cur, (unsigned long long)(fn - g_base));
    else Log("AttackCancel: skill hook on (vtable +%llX -> HasSkill +%llX, id 0xEDC9 answers yes)", (unsigned long long)(slot - g_base), (unsigned long long)(fn - g_base));
}
void AttackCancelInstall() {
    if (IniInt(L"Spirit", L"AttackCancel", 0) <= 0) return;
    const uint64_t s = (uint64_t)Site("chk:AttackCancelGate");
    uint8_t b[4] = {};
    if (!s || !Copy(b, s + 20, 4)) { Log("AttackCancel: item gate pattern not found (game patch?) - off"); PSkip_Off("BossRematch", "AttackCancel", "AttackCancel"); return; }  // #163749
    if (b[0] == 0x0C && b[1] == 0x01) {
        Log("AttackCancel: already on at +%llX", (unsigned long long)(s + 20 - g_base));
        g_acGateOn.store(1); g_acGate.store(s + 20);
        if (!g_scForms.load()) AcGateSet(false);  // human #61869
        return;
    }
    if (b[0] != 0x84 || b[1] != 0xC0 || b[2] != 0x0F || b[3] != 0x84) { Log("AttackCancel: +%llX is not 'test al,al; jz' - off", (unsigned long long)(s + 20 - g_base)); PSkip_Off("BossRematch", "AttackCancel", "AttackCancel"); return; }  // #163749
    g_acGateOn.store(0); g_acGate.store(s + 20);
    // human #61869: with SoulCoreForms=0 the gate stays the game's own until the menu turns forms ON (AcGateSet), the skill hook passes through
    if (g_scForms.load() && AcGateSet(true) < 0) { g_acGate.store(0); Log("AttackCancel: patch +%llX failed - off", (unsigned long long)(s + 20 - g_base)); return; }
    Log("AttackCancel: %s at +%llX (soul cores skip HasSkill(0xEDC9) in the item gate; deny bits kept)", g_scForms.load() ? "on" : "ready, soul core forms OFF (gate unpatched)", (unsigned long long)(s + 20 - g_base));
    AttackCancelSkillInstall();
}
// human #130513: the profile API caches the ini, so an outside edit would not show up. Read the file itself.
static int FormSteerFileInt(const char* key, int fallback) {
    const wchar_t* path = IniPath();
    if (!path || !path[0]) return fallback;
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return fallback;
    char buf[32768];
    DWORD n = 0;
    const BOOL ok = ReadFile(h, buf, sizeof(buf) - 1, &n, nullptr);
    CloseHandle(h);
    if (!ok || n == 0 || n >= sizeof(buf)) return fallback;
    if (n >= 2 && (unsigned char)buf[0] == 0xFF && (unsigned char)buf[1] == 0xFE) return fallback;
    buf[n] = 0;
    const size_t klen = strlen(key);
    for (char* line = buf; line && *line; ) {
        char* nl = strchr(line, '\n');
        if (nl) *nl = 0;
        char* s = line;
        while (*s == ' ' || *s == '\t' || *s == '\r') ++s;
        if (*s != ';' && *s != '[' && strncmp(s, key, klen) == 0) {
            s += klen;
            while (*s == ' ' || *s == '\t') ++s;
            if (*s == '=') {
                ++s;
                while (*s == ' ' || *s == '\t') ++s;
                return (int)strtol(s, nullptr, 0);
            }
        }
        line = nl ? nl + 1 : nullptr;
    }
    return fallback;
}
static void FormSteerPoll(double now) {
    static double next = 0;
    if (now < next) return;
    next = now + 0.5;
    const int on = FormSteerFileInt("FormSteer", g_formSteer.load()) > 0 ? 1 : 0;
    int cm = FormSteerFileInt("FormSteerCm", g_formSteerCm.load());
    int travel = FormSteerFileInt("FormSteerTravelCm", g_formSteerTravelCm.load());
    int move = FormSteerFileInt("FormSteerMove", g_formSteerMove.load());
    if (cm < 0) cm = 0;
    if (cm > 100000) cm = 100000;
    if (travel < 0) travel = 0;
    if (travel > 100000) travel = 100000;
    if (move < 1) move = 1;
    if (move > 8) move = 8;
    { int op = (std::clamp)(FormSteerFileInt("SealBodyOpacity", g_sealBodyPct.load()), 0, 100);  // human #140631 live opacity
      if (op != g_sealBodyPct.load()) { Log("SealBodyOpacity live %d (was %d)", op, g_sealBodyPct.load()); g_sealBodyPct.store(op); } }
    { int sp = FormSteerFileInt("FormSteerSpeed", g_formSteerSpeed.load()); sp = (std::clamp)(sp, 0, 5000);  // TASK #139948 live tuning
      if (sp != g_formSteerSpeed.load()) { Log("FormSteerSpeed live %d (was %d)", sp, g_formSteerSpeed.load()); g_formSteerSpeed.store(sp); } }
    const int wasOn = g_formSteer.load(), wasCm = g_formSteerCm.load(), wasTravel = g_formSteerTravelCm.load(), wasMove = g_formSteerMove.load();
    if (on == wasOn && cm == wasCm && travel == wasTravel && move == wasMove) return;
    g_formSteer.store(on);
    g_formSteerCm.store(cm);
    g_formSteerTravelCm.store(travel);
    g_formSteerMove.store(move);
    Log("FormSteer live on=%d cm=%d travel=%d move=%d (was on=%d cm=%d travel=%d move=%d)", on, cm, travel, move, wasOn, wasCm, wasTravel, wasMove);
}
// TASK #141407 (escape walls #141235/#141194, RE notes/collision-move-141253.md). The game casts WorldRaycast 19BB08 before it moves
// a character (2043E84: from pos+(0,100,0) to from+step, mask 70EEA8(team chr+91C, kind B9E50(chr), ..), flag 1, ignore 0; a hit = no
// step). FormSteerBoost casts the same ray before its extra stick step. 1 = hit (hit point / normal out), 0 = clear, -1 = the ray is not
// available (code bytes differ, no collision world, fault) - the caller then skips the extra step, it never steps unchecked.
static int FormSteerWallRay(uint64_t chr, const float* from3, const float* to3, float* hitOut, float* nrmOut) {
    static int guard = -1;
    if (guard < 0) {
        static const uint8_t ray[16] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x70, 0x10, 0x48, 0x89, 0x78, 0x18, 0x4C};
        static const uint8_t msk[16] = {0x41, 0xB9, 0xD7, 0x40, 0x00, 0x00, 0x83, 0xF9, 0x02, 0x74, 0x61, 0x83, 0xF9, 0x01, 0xB8, 0xD7};
        static const uint8_t kind0[8] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x83, 0xB9};
        static const uint8_t kind1[4] = {0xFF, 0x48, 0x8B, 0xD9};
        static const uint8_t extra[16] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x81, 0xE8, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xD9};
        auto kindOk = [&]() {
            const uint32_t r = Grva(0xB9E50);
            uint8_t kb[16] = {};
            uint32_t off = 0;
            if (!r || !Copy(kb, g_base + r, sizeof(kb)) || memcmp(kb, kind0, sizeof(kind0)) != 0 || memcmp(kb + 12, kind1, sizeof(kind1)) != 0) return false;
            memcpy(&off, kb + 8, 4);
            return off == 0xAB84u || off == 0xAB94u;
        };
        const bool ok = FormHideCodeMatches(0x19BB08, ray, 16) && FormHideCodeMatches(0x70EEA8, msk, 16) &&
                        kindOk() && FormHideCodeMatches(0xB9C74, extra, 16);
        guard = ok ? 1 : 0;
        Log("FormSteerWall: world ray 19BB08 + mask 70EEA8 %s", ok ? "ok - the stick step is wall-checked" : "code differs - no extra stick step");
        if (!ok) PSkip_Off("BossRematch", "FormSteerWall", "FormSteer");  // #163749
    }
    if (!guard || !chr) return -1;
    uint64_t ctx = 0;
    if (!Rd(GameAt(Grva(0x45B9E50)), ctx) || !ctx) {
        static bool noted = false;
        if (!noted) { noted = true; Log("FormSteerWall: no collision world (45B9E50 = 0) - no extra stick step"); }
        return -1;
    }
    int team = 0;
    if (!Rd(chr + ActorHiOff(0x91C), team)) return -1;
    alignas(16) float from[4] = {from3[0], from3[1], from3[2], 1.f};
    alignas(16) float to[4] = {to3[0], to3[1], to3[2], 1.f};
    alignas(16) float hit[4] = {}, nrm[4] = {};
    uint64_t rec = 0;
    __try {
        const int kd = ((int (*)(uint64_t))(GameAt(Grva(0xB9E50))))(chr);
        const bool noExtra = ((uint64_t (*)(uint64_t))(GameAt(Grva(0xB9C74))))(chr) == 0;  // as 0xB1410's per-frame character cast
        const uint64_t mask = ((uint64_t (*)(int, int, bool))(GameAt(Grva(0x70EEA8))))(team, kd, noExtra);
        rec = ((uint64_t (*)(uint64_t, const float*, const float*, float*, float*, uint64_t, bool, uint64_t))(GameAt(Grva(0x19BB08))))(
            ctx, from, to, hit, nrm, mask, true, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        guard = 0;
        Log("FormSteerWall: the world ray faulted on chr %llX - no extra stick step from now on", (unsigned long long)chr);
        return -1;
    }
    if (!rec) return 0;
    if (hitOut) memcpy(hitOut, hit, 12);
    if (nrmOut) memcpy(nrmOut, nrm, 12);
    return 1;
}
// human #130685 / #130692 / #130698 / #130704. While the stick steers, one ground step of the player is multiplied by
// FormSteerBoost helpers (split #161686)
static void FormSteerSpeedScale(double dt, float d, int spd, int mul, double now, float& k) {   // native step speed of this yokai (cm/s), logged once a second so the baseline can be read from any core
    const float v = dt > 0.0005 ? d / (float)dt : 0.f;
    static double sumT = 0, logT = 0; static float sumD = 0;
    sumT += dt; sumD += d;
    if (v > 0.f && spd > 0) k = (std::clamp)((float)spd / v, 0.2f, (float)(std::max)(mul, 1)) - 1.f;
    if (now - logT > 1.0 && sumT > 0.05) {
        Log("FormSteerSpeed: native %.0f cm/s, scale x%.2f -> %.0f cm/s (FormSteerSpeed %d, FormSteerMove %d) t=%.3f",
            sumD / sumT, k + 1.f, sumD / sumT * (k + 1.f), spd, mul, now);
        logT = now; sumT = 0; sumD = 0;
    }
}
static void FormSteerWallStep(uint64_t player, const float (&from)[3], float (&to)[4], float (&hit)[3], float (&nrm)[3], double now, float& sx, float& sz, int& r) {
    if (r == 1) {
        float ox = 0, oz = 0;
        const bool slid = SteerWallSlide(sx, sz, nrm[0], nrm[2], &ox, &oz) && (ox * ox + oz * oz) > 0.0004f;
        int r2 = -1;
        if (slid) { SteerWallProbeEnd(from, ox, oz, 30.f, to); r2 = FormSteerWallRay(player, from, to, nullptr, nullptr); }
        static double wallLogT = 0;
        if (now - wallLogT > 0.5) {
            wallLogT = now;
            Log("FormSteerWall: step %.0f,%.0f hits at %.0f/%.0f/%.0f n=%.2f,%.2f,%.2f -> %s t=%.3f", sx, sz, hit[0], hit[1], hit[2], nrm[0], nrm[1], nrm[2],
                r2 == 0 ? "slides along the wall" : "no extra step", now);
        }
        if (r2 == 0) { sx = ox; sz = oz; } else r = -1;
    }
}
// FormSteerMove (5 = five times as far). 1 leaves the game's own step. The attack still cannot walk the yokai.
static void FormSteerBoost(uint64_t player) {
    const int mul = g_formSteerMove.load();
    float p[4] = {};
    if (!player || !Copy(p, player + 0x110, 12) || !std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) return;
    static uint64_t who = 0;
    static float lx = 0, lz = 0;
    static double lt = 0;
    const double now = Now();
    if (who == player && now - lt < 0.008) return;
    const bool fresh = who != player || now - lt > 0.25;
    const double dt = now - lt;
    who = player;
    lt = now;
    const int spd = g_formSteerSpeed.load();
    if (fresh || (mul <= 1 && spd <= 0)) { lx = p[0]; lz = p[2]; return; }
    // TASK #138833: boost only what the player steers. No stick/move key in the last 150 ms, or off the ground (falling or
    // carried by the lunge) -> the game's own step stays x1. Before, a yokai push with no input was multiplied into walls.
    const ULONGLONG tk = GetTickCount64();
    const bool keys = (GetAsyncKeyState('W') | GetAsyncKeyState('A') | GetAsyncKeyState('S') | GetAsyncKeyState('D')) & 0x8000;
    const bool steering = tk - g_formStickAt.load(std::memory_order_relaxed) < 150 || keys;
    const float groundY = g_followGround.bodyHave ? g_followGround.bodyY : g_followGround.y;  // human #140988: the yokai may walk up/down
    const bool grounded = player != g_followGround.owner || std::fabs(p[1] - groundY) <= 80.f;
    if (!steering || !grounded) { lx = p[0]; lz = p[2]; return; }
    const float dx = p[0] - lx, dz = p[2] - lz;
    const float d = std::sqrt(dx * dx + dz * dz);
    if (!(d > 0.02f) || d > 250.f) { lx = p[0]; lz = p[2]; return; }
    float k = (float)(mul - 1);
    {
        FormSteerSpeedScale(dt, d, spd, mul, now, k);
    }
    if (std::fabs(k) < 0.01f) { lx = p[0]; lz = p[2]; return; }
    // TASK #141407: the extra step is cast against the world first (the game's own 2043E84 rule: chest height 100, the step plus its
    // 30 cm recovery lead). A wall hit slides the step along the wall; if the slide hits too, this tick adds nothing (the game's own
    // step still runs). No ray available = no extra step, never an unchecked one.
    float sx = dx * k, sz = dz * k;
    {
        const float from[3] = { p[0], p[1] + 100.f, p[2] };
        float to[4] = {}, hit[3] = {}, nrm[3] = {};
        SteerWallProbeEnd(from, sx, sz, 30.f, to);
        int r = FormSteerWallRay(player, from, to, hit, nrm);
        FormSteerWallStep(player, from, to, hit, nrm, now, sx, sz, r);
        if (r < 0) { lx = p[0]; lz = p[2]; return; }
    }
    const float np[3] = { p[0] + sx, p[1], p[2] + sz };
    if (!FormPinWarpCall(player, np)) {
        WrBytes(player + 0x110, &np[0], 4);
        WrBytes(player + 0x118, &np[2], 4);
    }
    float got[4] = {};
    if (Copy(got, player + 0x110, 12) && std::isfinite(got[0]) && std::isfinite(got[2])) { lx = got[0]; lz = got[2]; }
    else { lx = np[0]; lz = np[2]; }
}
// human #130536. chr+0x110 is the attack root (the lunge). The yokai body is the physics controller
// [[chr+3B0]+30], and 669C40 writes its position at +0x70. A missing body does not fall back to the attack.
static bool FormSteerBodyPos(uint64_t seal, float* p) {
    uint64_t ai = 0, comp = 0;
    if (!seal || !Rd(seal + 0x3B0, ai) || !ai || !Rd(ai + 0x30, comp) || !comp) return false;
    if (!Copy(p, comp + 0x70, 16)) return false;
    if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) return false;
    // human #130553: +0x70 is still 0 on the first sample. That read is ~2.5 km from the actor
    // (log 22:40:25, 253808 cm) and armed the stick at the spawn. The body stays near the actor;
    // a not-ready controller does not. A real lunge is about 1 m.
    float root[4] = {};
    if (!Copy(root, seal + 0x110, 12) || !std::isfinite(root[0]) || !std::isfinite(root[1]) || !std::isfinite(root[2])) return false;
    const float rx = p[0] - root[0], ry = p[1] - root[1], rz = p[2] - root[2];
    if (sqrtf(rx * rx + ry * ry + rz * rz) > 500.f) return false;
    return true;
}
// human #130495. True once this form's yokai body has moved FormSteerCm from its first spot. Does not move anyone.
// M12l (#160923): FormSteerTick blocks, moved verbatim. Root travel: true once the root moved FormSteerTravelCm.
static bool FormSteerRootArm(double now) {
    // human #130619. chr+0x110 is the spot the player follows. 5129B stayed under 160 cm.
    // 5216E passed 400 cm in the first second, during the attack, and the stick stayed off.
    float root[4] = {};
    if (Copy(root, g_fh4.seal + 0x110, 12) && std::isfinite(root[0]) && std::isfinite(root[1]) && std::isfinite(root[2])) {
        if (!g_fh4.steerRootHave) {
            memcpy(g_fh4.steerRoot0, root, sizeof(root));
            g_fh4.steerRootHave = true;
        } else {
            const float rdx = root[0] - g_fh4.steerRoot0[0], rdy = root[1] - g_fh4.steerRoot0[1], rdz = root[2] - g_fh4.steerRoot0[2];
            const float rootD = sqrtf(rdx * rdx + rdy * rdy + rdz * rdz);
            if (rootD > g_fh4.steerRootD && rootD < 3000.f) g_fh4.steerRootD = rootD;
            const int travelCm = g_formSteerTravelCm.load();
            if (travelCm > 0 && rootD >= (float)travelCm && rootD < 3000.f) {
                g_fh4.steer = true;
                g_fh4.steerD = rootD;
                FormCoreMarkMoved(g_pickCore.load(std::memory_order_relaxed));  // TASK #137000
                Log("FormSteer: yokai moved %.0f cm from where it started -> left stick steers t=%.3f", rootD, now);
                return true;
            }
        }
    }
    return false;
}
// the yokai is in an attack action: slide the anchor with the landing, note an attack move once
static void FormSteerAttackSlide(const float (&p)[4], float d, int cm, uint32_t act, double now) {
    // human #130570: the 46-83 cm (log 22:44-22:56) is this attack landing. Slide the spot with it
    // so idle measures travel after the landing, not the drop onto the player.
    if (act != 0 && act != 0xFFFF && act != 0xFFFFFFFF) {
        memcpy(g_fh4.steerP0, p, sizeof(p));
        g_fh4.steerD = 0;
    }
    if (cm > 0 && d >= (float)cm && !g_fh4.steerAtkNoted) {
        g_fh4.steerAtkNoted = true;
        Log("FormSteer: attack 0x%X moved %.0f cm, not the body, stick stays off t=%.3f", act, d, now);
    }
}
// idle body moved FormSteerCm: steer from here on
static void FormSteerIdleArm(const float (&p)[4], float d, double now) {
    g_fh4.steer = true;
    FormCoreMarkMoved(g_pickCore.load(std::memory_order_relaxed));  // TASK #137000
    float gap = -1.f;
    float atk[4] = {};
    if (Copy(atk, g_fh4.seal + 0x110, 12) && std::isfinite(atk[0]) && std::isfinite(atk[1]) && std::isfinite(atk[2])) {
        const float ax = atk[0] - p[0], ay = atk[1] - p[1], az = atk[2] - p[2];
        gap = sqrtf(ax * ax + ay * ay + az * az);
    }
    Log("FormSteer: idle body moved %.0f cm from the landing (attack root %.0f cm off) -> left stick steers, attacks stay off t=%.3f", d, gap, now);
}
static bool FormSteerTick(double now) {
    if (!FormSteerForCore(g_fh4.seal) || !g_fh4.seal) {  // TASK #136987: Transform steers only once detection arms it
        if (g_fh4.steer) { g_fh4.steer = false; g_fbLS.store(g_fbLSIni); }
        return false;
    }
    if (g_fh4.steer) return true;
    // human #141372: [Spirit] FormCoresMove - this core steers from the start, no travel detection.
    if (const uint32_t core = FormCoreOf(g_fh4.seal); CoreMoveForced(core)) {  // TASK #142639
        g_fh4.steer = true;
        Log("FormSteer: core %X in FormCoresMove -> left stick steers from the start t=%.3f", core, now);
        return true;
    }
    if (FormSteerRootArm(now)) return true;
    float p[4] = {};
    if (!FormSteerBodyPos(g_fh4.seal, p)) return false;
    if (!g_fh4.steerHave) { memcpy(g_fh4.steerP0, p, sizeof(p)); g_fh4.steerHave = true; return false; }
    const float dx = p[0] - g_fh4.steerP0[0], dy = p[1] - g_fh4.steerP0[1], dz = p[2] - g_fh4.steerP0[2];
    const float d = sqrtf(dx * dx + dy * dy + dz * dz);
    if (d > 1500.f) {  // the saved point was still the zero controller; start over at the real body
        memcpy(g_fh4.steerP0, p, sizeof(p));
        g_fh4.steerD = 0;
        g_fh4.steerAtkNoted = false;
        Log("FormSteer: ignored a %.0f cm jump and re-anchored on the body t=%.3f", d, now);
        return false;
    }
    if (d > g_fh4.steerD) g_fh4.steerD = d;
    const int cm = g_formSteerCm.load();
    // human #130570. The attack action moves this spot (22:45:40, act 0xC53, 46 cm, gap 0) while the
    // yokai they see stays put. Idle is action 0x1. Arm only after the landing, if the body then moves.
    const uint32_t act = PlayerActId(g_fh4.seal);
    if (act != 1) {
        FormSteerAttackSlide(p, d, cm, act, now);
        return false;
    }
    if (cm > 0 && d >= (float)cm) {
        FormSteerIdleArm(p, d, now);
        return true;
    }
    return false;
}
// 0 = pin seal to player, 1 = follow the seal, 2 = neither (auto probe running). Runs under g_fh4Lock.
int Fh4FollowDecide(double now) {
    const int m = g_fhFollow.load();
    if (m <= 0) return 0;
    if (m == 1) return 1;
    if (g_fh4.follow >= 0) return g_fh4.follow;
    // pc #57103: auto misfired on LEFT 5129B (lunge moved the seal 151 cm in 0.32 s vs 150 -> the player was warped = "teleport"). A seal
    // FormSlot0 captured (LEFT) is probed against FormFollowCm (default now 400); a spawn-hit seal (DOWN A2ACB) follows at once.
    if (g_fh4.fromSpawn && g_fh4.seal && g_fh4.seal == g_fkLeftChr.load()) {  // ally #57758: LEFT (5129B) never rides the seal, even when bound from the spawn hit
        g_fh4.follow = 0;
        Log("FormFollowSeal auto: LEFT seal %llX (5129B) -> pin (never follow)", (unsigned long long)g_fh4.seal);
        return 0;
    }
    if (g_fh4.fromSpawn) {  // no FormSlot0 kind-0 capture = not the LEFT (5129B) body: traveling core (DOWN A2ACB), follow at once
        g_fh4.follow = 1;
        Log("FormFollowSeal auto: seal bound from the spawn hit (no FormSlot0 capture) -> FOLLOW");
        return 1;
    }
    float p[4] = {};
    if (!Copy(p, g_fh4.seal + 0x110, 16)) return 2;
    if (g_fh4.followT0 <= 0) { memcpy(g_fh4.sealP0, p, sizeof(p)); g_fh4.followT0 = now; return 2; }
    const float dx = p[0] - g_fh4.sealP0[0], dy = p[1] - g_fh4.sealP0[1], dz = p[2] - g_fh4.sealP0[2];
    const float d = sqrtf(dx * dx + dy * dy + dz * dz);
    if (d >= (float)g_fhFollowCm.load()) g_fh4.follow = 1;
    else if ((now - g_fh4.followT0) * 1000.0 >= g_fhFollowProbeMs.load()) g_fh4.follow = 0;
    else return 2;
    Log("FormFollowSeal auto: seal moved %.0f cm in %.2f s -> %s", d, now - g_fh4.followT0, g_fh4.follow ? "FOLLOW (player rides the seal)" : "pin");
    return g_fh4.follow;
}
// human #60993: GetTickCount of the last soul-core form start (any core, any start path: d-pad, attack cancel, spawn hit).
// Nioh3Training's infinite soul core reads it with GetProcAddress, so a core used through a path whose throw act it never sees is put back.
static std::atomic<unsigned> g_formUseTick{0};
extern "C" __declspec(dllexport) unsigned Nioh3BossRematch_FormUseTick() { return g_formUseTick.load(); }
// human #58117: [Spirit] FormHideDelayMs (default 0 = unchanged) postpones the FormHide=4 begin (player hidden + input blocked) by this
// long after its trigger (LEFT press edge or the fresh seal capture), so the player stays visible a little longer at the form start.
// Read on every trigger; the Soul core tuning menu page writes it live. A pending begin is dropped if the mode/player changes meanwhile.
std::atomic<int> g_fhDelayMs{400};
// #72299 / #72586 / #72621: while a form is live, a later spawn replaces the seal only when it is a new seal.
// The game's own spawn note carries that: a real seal has a motion, or it appears away from the player.
// A motion-0 spawn under 1 m is the extra body of the same call. On the main pc that body landed at
// 0.0, 0.2, and 0.7 m. The moving seal in the same call was 1.5 m and had a motion. No id list.
// #73244: a missing distance is not far. The note slot holds one spawn, and the next spawn in the world
// replaces it. That must not turn a body we already kept into a new seal.
static bool LaterSpawnReplacesLiveSeal(uint32_t motion, float dist) {
    if (motion != 0) return true;
    if (dist >= 1.f) return true;
    return false;
}
static uint64_t g_keptFor = 0;
static uint64_t g_keptChr[4] = {};
static float g_keptDist[4] = {};
static void ClearKeptExtras() {
    g_keptFor = 0;
    for (int i = 0; i < 4; ++i) { g_keptChr[i] = 0; g_keptDist[i] = 0.f; }
}
static bool KeptExtra(uint64_t seal, uint64_t chr, float* distOut) {
    if (!seal || !chr || g_keptFor != seal) return false;
    for (int i = 0; i < 4; ++i) if (g_keptChr[i] == chr) { if (distOut) *distOut = g_keptDist[i]; return true; }
    return false;
}
static void RememberKeptExtra(uint64_t seal, uint64_t chr, float dist) {
    if (!seal || !chr) return;
    if (g_keptFor != seal) { ClearKeptExtras(); g_keptFor = seal; }
    float ignored = 0.f;
    if (KeptExtra(seal, chr, &ignored)) return;
    for (int i = 0; i < 4; ++i) if (!g_keptChr[i]) { g_keptChr[i] = chr; g_keptDist[i] = dist; return; }
}
// human #122288: crouch cancel at the soul core transformation start. [Spirit] FormCrouchCancel = window in ms (default 200 per human #122339, 0 = off).
// An L3 (crouch) press within the window after the soul-core press (PickPoll: d-pad LEFT/DOWN edge or the game's accept) cancels the
// transformation of that press, for every core (no id list):
//  1. FormBlockPad lets L3 + the left stick through during the window (g_fccPassUntil), so the game's own crouch reaches it and cuts the
//     seal throw where the game allows it (vanilla quick-crouch cancel). x8 RunThrow and the start fade-out are stopped at once.
//  2. FormHide4Tick: a pending begin is dropped; a form already up ends through the normal end path (reason "crouch-cancel":
//     Fh4Restore = player visible, pad released) - no fade, no ghost exit. A seal the press still spawned (bound or later, up to the
//     cold-spawn limit) is despawned through SealQueueDespawn and begins no form.
//  3. Core count guard ([Spirit] FormCrouchCancelKeepCore=1). human #122360: the first guard read the equipped-core records (inv+10+i*F0)
//     and could not see the count. Now it uses the table Training's infinite soul cores puts back live (pc #57367, live 11-20 01:55):
//     records inv+0x1E0AD0 + i*0xE8 (i < 1200, u16 id == u16 base id at +0/+2, u32 count at +4). The press snapshots id + count of every
//     record; from the cancel until 3 s after it, a record with the same id whose count is exactly one below its press value gets the
//     press value written back (absolute value: idempotent with Training's own put-back). No id list: works for every core.
std::atomic<int> g_fccKeepCore{1};
std::atomic<bool> g_fccEndReq{false};
constexpr uint64_t kFccInvArr = 0x1E0AD0, kFccInvStride = 0xE8;
constexpr int kFccInvN = 1200;
struct FccInv { bool ok = false; int have = 0; uint16_t id[kFccInvN] = {}; uint32_t n[kFccInvN] = {}; bool done[kFccInvN] = {}; };
struct FccState {
    double pressT = -100, cancelT = -100, watchUntil = -100, suppressUntil = -100;
    int dir = 0; uint32_t core = 0; bool transform = false, decided = false;
    int putBack = 0, other = 0;  // core guard counts of the current cancel
};
FccState g_fcc;  // game thread only (PickPoll / FormHide4Tick)
FccInv g_fccInv;
bool FccReadInvRec(uint64_t inv, int i, uint16_t& id, uint32_t& n) {
    uint8_t h[8];
    if (!Copy(h, inv + kFccInvArr + uint64_t(i) * kFccInvStride, sizeof h)) return false;
    uint16_t base = 0; memcpy(&id, h, 2); memcpy(&base, h + 2, 2); memcpy(&n, h + 4, 4);
    if (!id || id != base || n > 999) id = 0;
    return true;
}
bool FccSnapInv() {
    FccInv& v = g_fccInv; v.ok = false; v.have = 0;
    if (!gamerva::g_known && !IsDlc2()) return false;  // structure offsets verified for v2.02 + DLC2
    const uint64_t inv = InvBase();
    if (!inv) return false;
    for (int i = 0; i < kFccInvN; ++i) {
        v.done[i] = false;
        if (!FccReadInvRec(inv, i, v.id[i], v.n[i])) { v.id[i] = 0; continue; }
        if (v.id[i]) ++v.have;
    }
    v.ok = v.have > 0;
    return v.ok;
}
// TASK #140431 (human #140428): survey equip check. Reads the same count table as the core count guard and reports how many records
// carry this item id (u16) and their count, plus the total live records, so the survey can tell an empty / unusable slot before it
// presses use. No id list. Returns -1 when the table is unreadable.
static int SurveyCoreRecordImpl(unsigned item, uint32_t* count, int* total) {
    if (count) *count = 0;
    if (total) *total = 0;
    if (!gamerva::g_known && !IsDlc2()) return -1;
    const uint64_t inv = InvBase();
    if (!inv) return -1;
    int match = 0, have = 0;
    for (int i = 0; i < kFccInvN; ++i) {
        uint16_t id = 0; uint32_t c = 0;
        if (!FccReadInvRec(inv, i, id, c) || !id) continue;
        ++have;
        if (id == (uint16_t)item) { ++match; if (count) *count += c; }
    }
    if (total) *total = have;
    return match;
}
void FccPress(double now, int dir) {
    const int ms = g_fccMs.load();
    g_fcc.pressT = now; g_fcc.dir = dir; g_fcc.core = g_pickCore.load(); g_fcc.decided = false;
    g_fccEndReq.store(false);
    g_fcc.watchUntil = -100;      // a new press closes the old count guard (its own use must stay spent)
    if (g_fcc.suppressUntil > now) Log("FormCrouchCancel: new press ends the despawn window of the cancelled press t=%.3f", now);
    g_fcc.suppressUntil = -100;
    g_fcc.transform = ms > 0 && ScOn() && g_fhMode.load() == 4;
    if (!g_fcc.transform) { g_fccPassUntil.store(0); return; }
    g_fccPassUntil.store(GetTickCount64() + (ULONGLONG)ms);
    const bool eat = FbEnsureHooked();  // human #122339: L3 in the window cancels only, never crouches
    if (eat) g_fccEatUntil.store(GetTickCount64() + (ULONGLONG)ms);
    const bool snap = g_fccKeepCore.load() && FccSnapInv();
    Log("FormCrouchCancel: press dir=%c core=%X t=%.3f window=%d ms (stick free, L3 eaten until %.3f) guard=%s (%d inventory records)",
        dir == 1 ? 'L' : 'D', g_fcc.core, now, ms, now + ms / 1000.0, !g_fccKeepCore.load() ? "off" : snap ? "snapshot" : "unreadable", g_fccInv.have);
}
void FccShowPlayer(uint64_t player, double now);
void FccPadTick(WORD bt, double now) {
    static bool l3Was = false;
    const bool l3 = (bt & 0x0040) != 0, rise = l3 && !l3Was;
    l3Was = l3;
    if (!rise || g_fcc.pressT < 0) return;
    const double d = now - g_fcc.pressT;
    if (d < 0 || d > 3.0) return;  // no soul-core press in the last 3 s: an ordinary crouch, not logged
    const int ms = g_fccMs.load(), dms = (int)(d * 1000.0 + 0.5);
    const char* why = ms <= 0 ? "FormCrouchCancel=0 (off)" : g_fcc.decided ? "this press was already decided"
                    : !g_fcc.transform ? "not a transformation press (forms OFF, core set to game summon or FormHide != 4)"
                    : dms > ms ? "late (outside the window)" : nullptr;
    if (why) {
        Log("FormCrouchCancel: L3 t=%.3f press t=%.3f delta=%d ms window=%d ms -> ignored: %s", now, g_fcc.pressT, dms, ms, why);
        if (ms > 0 && g_fcc.transform) g_fcc.decided = true;
        return;
    }
    g_fcc.decided = true; g_fcc.cancelT = now; g_fcc.putBack = g_fcc.other = 0;
    g_fcc.suppressUntil = g_fcc.pressT + 8.5;  // a cold-loaded core spawns up to ~5.5 s late (KnownTransformWaitUntil: press + 8 s)
    g_fcc.watchUntil = now + 3.0;
    g_fccPassUntil.store(GetTickCount64() + 300);  // left stick stays free a moment; the held L3 stays eaten until released (#122339)
    g_fccEndReq.store(true);
    if (g_rtT0.exchange(-100) > -50) Log("FormCrouchCancel: x8 RunThrow closed t=%.3f", now);
    g_runFadeAt.store(0);
    const bool fading = g_plOutT0.load() > 0 && now >= g_plOutT0.load();
    g_plOutT0.store(0);
    Log("FormCrouchCancel: L3 t=%.3f press t=%.3f delta=%d ms window=%d ms -> CANCELLED (form %s, start fade %s) core=%X, L3 eaten from the game %ld (no crouch)",
        now, g_fcc.pressT, dms, ms, g_fh4.owner ? "up: ends now" : "not begun: begin dropped", fading ? "undone" : "not started", g_fcc.core, g_fccEaten.load());
    if (fading) FccShowPlayer(g_plOutChr.load(), now);
}
// The start fade-out (PlayerFadeOut) may already have lowered the player's root multipliers before FormHide took over: put back the
// values it saved at its first frame, only where the current value is lower (the game rewrites +3A8 itself on the next update anyway).
void FccShowPlayer(uint64_t player, double now) {
    uint64_t root = 0; float k8 = 0, k6 = 0; bool ok = true;
    if (!player || player != FkPlayer() || !Rd(player + 0x20, root) || !root) ok = false;
    else {
        if (Rd(root + 0x3A8, k8) && std::isfinite(k8) && g_plOutK8 > 0 && k8 < g_plOutK8) ok &= WrBytes(root + 0x3A8, &g_plOutK8, 4);
        if (Rd(root + 0x248, k6) && std::isfinite(k6) && g_plOutK6 > 0 && k6 < g_plOutK6) ok &= WrBytes(root + 0x248, &g_plOutK6, 4);
    }
    Log("FormCrouchCancel: start fade undone k8 %.3f -> %.3f k6 %.3f -> %.3f ok=%d t=%.3f", k8, g_plOutK8, k6, g_plOutK6, ok, now);
}
// Core count guard poll (game thread, every FormHide4Tick).
void FccCoreTick(double now) {
    if (g_fcc.watchUntil < 0) return;
    const bool last = now >= g_fcc.watchUntil;
    const uint64_t inv = g_fccKeepCore.load() && g_fccInv.ok ? InvBase() : 0;
    for (int i = 0; i < kFccInvN && inv; ++i) {
        if (!g_fccInv.id[i] || g_fccInv.done[i]) continue;
        uint16_t id = 0; uint32_t n = 0;
        if (!FccReadInvRec(inv, i, id, n) || n == g_fccInv.n[i]) continue;
        g_fccInv.done[i] = true;
        if (id == g_fccInv.id[i] && n + 1 == g_fccInv.n[i]) {
            const bool ok = WrBytes(inv + kFccInvArr + uint64_t(i) * kFccInvStride + 4, &g_fccInv.n[i], 4);
            uint32_t back = 0; Rd(inv + kFccInvArr + uint64_t(i) * kFccInvStride + 4, back);
            ++g_fcc.putBack;
            Log("FormCrouchCancel: item %X slot %d count %u -> %u after the cancel: put back ok=%d (now %u) t=%.3f",
                id, i, g_fccInv.n[i], n, ok && back == g_fccInv.n[i], back, now);
        } else {
            ++g_fcc.other;
            Log("FormCrouchCancel: item %X slot %d changed id %X count %u -> %u (not a drop by 1) - not touched t=%.3f", g_fccInv.id[i], i, id, g_fccInv.n[i], n, now);
        }
    }
    if (!last) return;
    Log("FormCrouchCancel: core guard done %.1f s after the cancel: %d put back, %d other changes%s t=%.3f", now - g_fcc.cancelT, g_fcc.putBack, g_fcc.other,
        !g_fccKeepCore.load() ? " (FormCrouchCancelKeepCore=0)" : g_fccInv.ok ? "" : " (no press snapshot)", now);
    g_fcc.watchUntil = -100;
}
// Fh4NoSealReason helpers (split #163508)
static __forceinline void Fh4ColdWaitLog(const double coldUntil, const double normalNoSpawnAt) {
    if (coldUntil > normalNoSpawnAt) {
        static double loggedPress = -100;
        if (loggedPress != g_pickT.load()) {
            loggedPress = g_pickT.load();
            Log("FormCore cold-wait core=%X confirmed=1 deadline=%.3f press=%.3f (8000 ms)", g_pickCore.load(), coldUntil, loggedPress);
        }
    }
}
// ---- FormHide4Tick parts (M12e #160111: split out of FormHide4Tick, same text; its statics/locals passed by reference) ----
// split from Fh4OwnerTick (#160571): no seal bound yet -> bind the first fresh seal or pick the no-seal end reason
static const char* Fh4NoSealReason(uint64_t player, double now, uint64_t& attempted, double& attemptedT, uint64_t cap, double capT) {
    const char* reason = nullptr;
    if (cap && capT >= g_fh4.started - .05 && AliveAtPress(cap)) {
        static uint64_t rejLogged = 0;
        if (rejLogged != cap) { rejLogged = cap; Log("FormHide=4 skip: seal %llX was already alive at the press (%.2f s ago) - not spawned by it, no form t=%.3f", (unsigned long long)cap, now - g_pressSnap.t, now); }
        attempted = cap; attemptedT = capT;
    }
    // report #22: the seal orb of this press landed -> the game used the core and its yokai is on the way (DOWN 16127 spawns 0.6-1.73 s
    // after the orb, i.e. after the throw ended). v2 gave the player back 0.4 s after the throw, so every DOWN use popped the samurai
    // back and hid it again 0.5-1.3 s later. Then wait SealOrbSpawnMs from the orb; with no orb, the throw-end rule stays.
    const bool orbOut = g_orbHooked.load() && g_orbT.load() >= g_fh4.started - .05 && g_orbSpawnMs.load() > 0;
    // #81879: a cold LEFT spawn arrived 1.97 s after its orb, inside the accepted use window but after
    // the old 1.8 s end. Keep one hide alive for the entire window in which this use can still bind a seal.
    const double useT = (std::max)(g_orbT.load(), g_sealEdgeT);
    const double normalNoSpawnAt = orbOut ? (std::max)(g_orbT.load() + g_orbSpawnMs.load() / 1000.0,
                                                useT + (std::max)(0, g_formNeedUseMs.load()) / 1000.0)
                                   : g_throwDoneT + g_noSpawnEndMs.load() / 1000.0;
    const double coldUntil = KnownTransformWaitUntil(g_fh4.started);
    Fh4ColdWaitLog(coldUntil, normalNoSpawnAt);
    const double noSpawnAt = (std::max)(normalNoSpawnAt, coldUntil);
    const double pressTimeoutAt = (std::max)(coldUntil, orbOut ? (std::max)(g_fh4.started + 2.5, noSpawnAt) : g_fh4.started + 2.5);
    if (cap && !FormSealExited(cap) && capT >= g_fh4.started - .05 && (coldUntil < 0 || capT <= noSpawnAt) && !(cap == attempted && capT == attemptedT)) {
        g_fh4.seal = attempted = cap; g_fh4.capT = attemptedT = capT;
        // report #22: the first fresh actor after the press is this form's seal (same rule as the delayed begin, #66107): a later capture
        // (C17E3 0.26 s after 16127, 20:02:16.38) must not end the form as a capture-change
        g_fh4.keepSeal = true;
        Log("FormHide=4 press hide binds the first fresh seal %llX %.2f s after the press (later captures are not adopted) t=%.3f",
            (unsigned long long)cap, now - g_fh4.started, now);
        g_fh4.started = now; FormHideEndBegin(player, cap);
        FormHideEndReason(player, cap, now);
    } else if (g_noSpawnEndMs.load() > 0 && g_sealEdgeT >= g_fh4.started - 1.5 && g_throwDoneT > g_sealEdgeT &&
               !(g_fkSealChr.load() && g_fkSealT >= g_fh4.started - .05) && now >= noSpawnAt) {
        reason = "throw-done-no-seal";  // report #19: throw over, no yokai came out -> give the player back now, not after 2.5 s
        if (orbOut) Log("FormHide=4 seal orb landed %.2f s ago and no seal spawned (%.2f s after the press)", now - g_orbT.load(), now - g_fh4.started);
        else Log("FormHide=4 throw ended %.2f s ago with no seal orb and no seal spawn (%.2f s after the press)", now - g_throwDoneT, now - g_fh4.started);
    } else if (now > pressTimeoutAt) reason = "press-no-seal";
    else if (g_sealCancelEndMs.load() > 0 && g_throwCutT >= g_fh4.started - 1.5) {
        // pc2 #59480/#59533: a hit (0x271F) cut the throw before the yokai spawned -> player hidden 2.1 s with no yokai.
        // FhSealActTick marks a seal action that went straight to a non-throw action; the hide begins ~0.3 s after that.
        reason = "throw-cancelled"; Log("FormHide=4 throw cut by action 0x%X %.2f s before the hide", g_throwCutAct, g_fh4.started - g_throwCutT);
    }
    return reason;
}
// split from Fh4OwnerTick (#160571): a later capture: keep it as an extra body of this seal or end as capture-change
    // #72299 / #72586 / #72621 / #72747 / #73244: a later motion-0 spawn under 1 m is the extra body of this press.
    // The 12:01 am press ended in 42 ms because that body was 0.2 m away and the old gate was 0.05 m.
    // At 1:49 am the same body was kept, then cut 1.8 s later: another spawn replaced the one note,
    // FormSlot0 still showed the kept body, and the missing note was treated as a new seal.
    // A body already kept for this seal stays kept. A missing distance is not far.
    // A capture of a different body still ends the form. No id list.
static const char* Fh4CaptureChangeReason(uint64_t player, double now, uint64_t& cap, double& capT) {
    const char* reason = nullptr;
    const uint64_t noteChr = g_fkSealChr.load();
    const uint32_t noteMot = g_fkSealMotion.load();
    const float noteDist = g_fkSealDist;
    const bool noted = noteChr == cap && g_fkSealT >= g_fh4.started - .05f;
    float remembered = -1.f;
    const bool already = KeptExtra(g_fh4.seal, cap, &remembered);
    const bool keep = already || (noted && !LaterSpawnReplacesLiveSeal(noteMot, noteDist));
    if (keep) {
        const float shownDist = noted ? noteDist : remembered;
        const uint32_t shownMot = noted ? noteMot : 0;
        if (!already) RememberKeptExtra(g_fh4.seal, cap, shownDist);
        static uint64_t emptyLogged = 0;
        static uint64_t alreadyLogged = 0;
        if (already && alreadyLogged != cap) {
            alreadyLogged = cap;
            Log("FormHide=4 later spawn %llX motion=%X dist=%.2f keep (gate 1 m, already kept) seal %llX t=%.3f",
                (unsigned long long)cap, shownMot, shownDist, (unsigned long long)g_fh4.seal, now);
        } else if (!already && emptyLogged != cap) {
            emptyLogged = cap;
            Log("FormHide=4 later spawn %llX motion=%X dist=%.2f keep (gate 1 m) seal %llX t=%.3f",
                (unsigned long long)cap, shownMot, shownDist, (unsigned long long)g_fh4.seal, now);
        }
        cap = g_fh4.seal; capT = g_fh4.capT;
        reason = FormHideEndReason(player, cap, g_fh4.started);
    } else {
        const uint32_t shownMot = noted ? noteMot : 0;
        const float shownDist = noted ? noteDist : -1.f;
        Log("FormHide=4 later spawn %llX motion=%X dist=%.2f new seal (gate 1 m%s) was %llX t=%.3f",
            (unsigned long long)cap, shownMot, shownDist, noted ? "" : ", no spawn note",
            (unsigned long long)g_fh4.seal, now);
        reason = "capture-change";
    }
    return reason;
}
// split from Fh4OwnerTick (#160571): the form ends: retire seals, drop requests, restore the player
static void Fh4EndForm(uint64_t player, double now, const char* reason, double& pendAt, double& pendTrig, bool& pendEdge, uint64_t& pendPlayer, uint64_t& pendCap, double& pendCapT, bool& pendSpawn, uint64_t& attempted, double& attemptedT, uint64_t& spawnUsed, double& spawnUsedT) {
    // #82145/#82155: retire only pending begin metadata on a failed press. Existing restore owns pad/player cleanup.
    const bool fcc = !strcmp(reason, "crouch-cancel");
    if (!strcmp(reason, "throw-done-no-seal") || !strcmp(reason, "press-no-seal") || !strcmp(reason, "throw-cancelled") || fcc) {
        pendAt = pendTrig = 0; pendEdge = pendSpawn = false; pendPlayer = pendCap = 0; pendCapT = -1;
    }
    if (fcc && g_fh4.seal) {  // human #122288: the press's yokai is already out -> it leaves with the cancel (never one alive at the press)
        const int ok = AliveAtPress(g_fh4.seal) ? -3 : SealQueueDespawn(g_fh4.seal);
        Log("FormCrouchCancel: bound seal %llX despawn ok=%d (-3 = alive at the press, left alone) t=%.3f", (unsigned long long)g_fh4.seal, ok, now);
    }
    RetireFormSeals(g_fh4.seal);
    ClearKeptExtras();
    Log("FormHide=4 end %s", reason);
    // pc2 #148386: the game reuses a despawned seal's chr address for the next form (Joro-gumo 279612DBFD0, uses #13/#14).
    // A ghost-exit or forced-end request keyed by that address and not consumed (#13 ended by seal-despawn first) ended
    // the next form at its begin (+0.42 s, 0 bursts). Requests belong to this form only: drop them at every end.
    if (const uint64_t gq = g_ghostReq.exchange(0)) Log("FormHide=4 end: dropped unconsumed ghost-exit request for seal %llX", (unsigned long long)gq);
    g_ghostReqAt.store(0);
    if (const uint64_t fq = g_fh4ForceEnd.exchange(0)) Log("FormHide=4 end: dropped unconsumed forced-end request for seal %llX", (unsigned long long)fq);
    ScUseEnd(reason, now);  // TASK #146237
    g_formEndT = now;  // TASK #144253
    g_fh4EndWhy = reason; g_nativeExitPending = false;
    if ((!strcmp(reason, "ghost-exit") || !strcmp(reason, "seal-despawn")) && g_plFadeMs.load() > 0 && g_fh4.root) {  // human #58173: the body fades in, no pop
        g_plFadeRoot = g_fh4.root; g_plFadeK8 = g_fh4.multiplier; g_plFadeK6 = g_fh4.fade;
        g_plFadeChr.store(player); g_plFadeT0.store(now);
    }
    Fh4Restore(player);
    if (fcc) Log("FormCrouchCancel: restore %s (player visible, FormBlockPad %s) t=%.3f", g_fh4.owner ? "FAILED - retried by the tick" : "ok",
                 g_fbActive.load() ? "still on" : "released", now);
    // pc #57103: the FormSlot0 capture outlives the form (cleared only at 60 s). A spawn-hit form (DOWN A2ACB) never consumed it, so
    // the same tick re-began a form on the stale LEFT seal -> hidden + locked 20 s. Every end consumes whatever capture is current.
    attempted = g_fs0CapChr.load(); attemptedT = g_fs0CapT;
    spawnUsed = g_fkSealChr.load(); spawnUsedT = g_fkSealT;  // pc #58825: the spawn hit of the seal that just ended never re-begins a form
}
// split from Fh4OwnerTick (#160571): the form stays up: seal root cache, apply, steer / follow / pin
static void Fh4LiveTick(uint64_t player, double now) {
    if (g_fh4.seal && now >= g_fh4.nextSealPoll) {  // pc #56435: hooks read this cache instead of walking the actor table per call
        uint64_t sr = 0;
        g_fh4.sealRoot = FormHideSealPresent(g_fhEnd.actorGlobal, g_fh4.seal) == 1 && Rd(g_fh4.seal + 0x20, sr) ? sr : 0;
        g_fh4.nextSealPoll = now + 0.1;
    }
    if (!Fh4Apply(player)) g_fh4Fault.store(true);
    if (g_fh4.seal) {
        Fh4Timer tm;
        const bool steer = FormSteerTick(now);
        const int fd = Fh4FollowDecide(now);
        // human #58223: in the SealExitRevealMs wait after the last hit the player stays where the yokai was at that hit (the
        // old instant ghost exit = the player left airborne), instead of riding it down for 200 ms
        const uint64_t gq = g_ghostReq.load();
        // human #58318: only NINJA style (chr+A95C=1) keeps the airborne end; SAMURAI rides the seal down to the ground
        static double styleAt = -1; static int heldStyle = -1;
        if (gq) {  // human #58330: style at the press, flipped by a switch queued during the form (re-read every tick)
            // human #58396: with FormStyleLive the game switches during the form, so chr+A95C is the real style (log 12:46 am:
            // A95C 1 with no queued chord -> player was ninja but got the samurai ground end)
            const int ps = g_fbPressStyle.load(), live = g_fbStyleLive.load() ? FbStyleNow() : -1;
            const int hs = live >= 0 ? live : ps >= 0 ? ps ^ (g_fbStyleQ.load() ? 1 : 0) : FbStyleNow();
            if (styleAt != g_ghostReqAt.load() || hs != heldStyle) { styleAt = g_ghostReqAt.load(); heldStyle = hs;
                Log("FormFollow end: style %d (press %d, switch %s, A95C %d) %s t=%.3f", hs, ps, g_fbStyleQ.load() ? "queued" : "none", FbStyleNow(), hs == 0 ? "samurai -> ground" : "ninja -> airborne", now); } }
        const bool exitHold = gq && gq == g_fh4.seal && now < g_ghostReqAt.load();
        if (steer && !exitHold) { g_fbLS.store(0); FormSteerHold(player, g_fh4.seal, now); }
        else if (fd == 1 && exitHold && heldStyle != 0) {
            static double heldAt = -1; static float hold[4] = {};
            if (heldAt != g_ghostReqAt.load() && Copy(hold, player + 0x110, 16)) {
                heldAt = g_ghostReqAt.load();
                Log("FormFollow hold: player kept at the last-hit spot %.1f %.1f %.1f until the reveal t=%.3f", hold[0], hold[1], hold[2], now);
            }
            if (heldAt == g_ghostReqAt.load() && FormFollowGroundTarget(player, hold)) {
                if (FormFollowWrite(player,hold)) g_followGround.used = true;
            }
        } else if (fd == 1) FormFollow(player, g_fh4.seal);
        else if (fd == 0) FormPin(player, g_fh4.seal);
        FormFallGuard(player, now);  // TASK #138833: every core, every mode (follow, pin, steer)
        Fh4KeepSeal();
    }  // timed: FH4perf ours= includes the pin + warp
}
// a form is up: end reasons, restore, pin/follow
static void Fh4OwnerTick(uint64_t player, double now, bool fccEnd, double& pendAt, double& pendTrig, bool& pendEdge, uint64_t& pendPlayer, uint64_t& pendCap, double& pendCapT, bool& pendSpawn, uint64_t& attempted, double& attemptedT, uint64_t& spawnUsed, double& spawnUsedT, uint64_t& cap, double& capT) {
    const char* reason = nullptr;
    if (fccEnd) reason = "crouch-cancel";  // human #122288: same end path as every other end (Fh4Restore)
    else if (const uint64_t gr = g_ghostReq.load(); gr && gr == g_fh4.seal && now >= g_ghostReqAt.load()) { g_ghostReq.store(0); reason = "ghost-exit"; }
    else if (const uint64_t fe = g_fh4ForceEnd.load(); fe && fe == g_fh4.seal) {
        g_fh4ForceEnd.store(0); reason = g_fh4ForceWhy;
        g_ghostFadeSeal.store(0); g_ghostHideAt.store(0); g_ghostT.store(now); g_ghostSeal.store(fe);
        if (FormHideSealPresent(g_fhEnd.actorGlobal, fe) == 1) GhostHideSeal(fe);  // #139042: a forced end (form-cap / idle-despawn-stuck) queued the despawn first; never read or write a freed seal (same rule as 05eb07e7)
    }
    else if (g_fhMode.load() != 4) reason = "mode-change";
    else if (player != g_fh4.owner) reason = "player-change";
    else if (g_fh4Fault.load()) reason = "apply-fault";
    else if (!g_fh4.seal) reason = Fh4NoSealReason(player, now, attempted, attemptedT, cap, capT);
    else if (cap != g_fh4.seal || capT != g_fh4.capT) reason = Fh4CaptureChangeReason(player, now, cap, capT);
    else reason = FormHideEndReason(player, cap, g_fh4.started);
    if (reason && !strcmp(reason, "seal-despawn") &&
        !NativeSealExitReady(g_fh4.seal, g_fh4.capT, player)) reason = nullptr;
    if (reason) Fh4EndForm(player, now, reason, pendAt, pendTrig, pendEdge, pendPlayer, pendCap, pendCapT, pendSpawn, attempted, attemptedT, spawnUsed, spawnUsedT);
    else Fh4LiveTick(player, now);
}
// no form up: arm/begin a form on a fresh seal capture or a pending delayed begin
static void Fh4CrouchCancelSeal(double now, bool fresh, uint64_t cap, double capT, uint64_t& attempted, double& attemptedT, uint64_t& spawnUsed, double& spawnUsedT) {
    const uint64_t sc = g_fkSealChr.load(); const double st = g_fkSealT;
    const bool spawnNew = sc && now >= st && now - st < 2.5 && (sc != spawnUsed || st != spawnUsedT);
    if (fresh || spawnNew) {
        const uint64_t s = fresh ? cap : sc;
        if (fresh) { attempted = cap; attemptedT = capT; }
        if (spawnNew) { spawnUsed = sc; spawnUsedT = st; }
        const int ok = AliveAtPress(s) ? -3 : SealQueueDespawn(s);
        Log("FormCrouchCancel: seal %llX of the cancelled press despawned ok=%d (-3 = alive at the press, left alone), no form t=%.3f",
            (unsigned long long)s, ok, now);
    }
}
static bool Fh4FreshOk(double now, double leftT, bool fresh, bool spawnBegin, uint64_t cap, double capT, uint64_t& attempted, double& attemptedT, uint64_t& spawnUsed, double& spawnUsedT) {
    const int needMs = g_formNeedSealActMs.load();
    const bool sealActOk = needMs <= 0 || now - g_sealEdgeT <= needMs / 1000.0;
    static uint64_t skipLogged = 0;
    if (fresh && !sealActOk && skipLogged != cap) { skipLogged = cap; Log("FormHide=4 skip: seal %llX captured without a seal throw in the last %d ms (summon-type core) - no form t=%.3f", (unsigned long long)cap, needMs, now); }
    // report #19: a trap-type core's yokai came out 10 s after its throw (2.4 s after the last use) 7 m away - the form grabbed and
    // teleported the player. A seal begins a form only within [Spirit] FormNeedUseMs of a soul-core use (the game's accept
    // HasSkill(0xEDC9), a seal/throw action start, or a d-pad LEFT/DOWN press). Universal, 0 = off.
    const int useMs = g_formNeedUseMs.load();
    // report #22: with the orb hooks in, only a use the game really made counts (its seal orb or a seal/throw action). The accept
    // and the d-pad edge are also there for refused presses: 20:02:02.35 a 16127 came out 2.37 s after a refused accept (no orb,
    // no throw, no item used) and v2 rejected it only by 0.17 s.
    const double useT = g_orbHooked.load() ? (std::max)(g_orbT.load(), g_sealEdgeT)
                                           : (std::max)((std::max)(g_rtAcceptT.load(), g_sealEdgeT), leftT);
    const bool useOk = useMs <= 0 || capT - useT <= useMs / 1000.0 || capT <= KnownTransformWaitUntil(useT);
    static uint64_t useSkipLogged = 0;
    if (fresh && !useOk) {
        if (useSkipLogged != cap) { useSkipLogged = cap; Log("FormHide=4 skip: seal %llX came out %.2f s after the last soul-core use (> %d ms) - not this press, no form t=%.3f", (unsigned long long)cap, capT - useT, useMs, now); }
        if (spawnBegin) { spawnUsed = cap; spawnUsedT = capT; } else { attempted = cap; attemptedT = capT; }
    }
    // #66107: an actor that was already in the actor table at the press was not spawned by it (DOWN uses 2/3 began a 9 s form on
    // such a C17E3 and dragged the player 10 m). Rejected for every core, no list.
    const bool bornOk = !AliveAtPress(cap);
    static uint64_t bornSkipLogged = 0;
    if (fresh && useOk && !bornOk) {
        if (bornSkipLogged != cap) { bornSkipLogged = cap; Log("FormHide=4 skip: seal %llX was already alive at the press (%.2f s ago) - not spawned by it, no form t=%.3f", (unsigned long long)cap, now - g_pressSnap.t, now); }
        if (spawnBegin) { spawnUsed = cap; spawnUsedT = capT; } else { attempted = cap; attemptedT = capT; }
    }
    bool freshOk = fresh && sealActOk && useOk && bornOk;
    return freshOk;
}
static void Fh4ArmBegin(uint64_t player, double now, bool padLeft, bool edge, bool freshOk, bool spawnBegin, uint64_t cap, double capT, double& pendAt, double& pendTrig, bool& pendEdge, uint64_t& pendPlayer, uint64_t& pendCap, double& pendCapT, bool& pendSpawn) {
    if ((edge || freshOk) && pendAt <= 0) {
        pendAt = now + (spawnBegin ? 0 : g_fhDelayMs.load() / 1000.0); pendTrig = now; pendEdge = edge; pendPlayer = player;  // the spawn-hit seal is already out: no press delay
        // #66107: the first fresh actor after the press is the one the form binds. In test C a 2nd actor (C17E3) captured during
        // the 400 ms delay replaced the first (16127) and its 9 s life dragged the player. Remember the armed actor.
        pendCap = freshOk ? cap : 0; pendCapT = capT; pendSpawn = spawnBegin;
        { const int fs = g_styleFree.load(), sn = FbStyleNow(); g_fbPressArm.store(fs >= 0 ? fs : sn);  // human #58330
          Log("FormStyle press: free %d A95C %d -> %d", fs, sn, g_fbPressArm.load()); }
        if (padLeft) CoverStartSmoke(player, now);  // human #58146: smoke first, the player vanishes inside it
    }
}
// Fh4BeginGate helpers (split #164678)
static __forceinline bool Fh4DbgCut(const double& now, const bool& fresh, double& pendAt, uint64_t& attempted, double& attemptedT, uint64_t& spawnUsed, double& spawnUsedT, const uint64_t& cap, const double& capT) {
    if (now < g_dbgCutSuppress) {  // pc #59670 DebugForceThrowCut: the faked-cut throw still makes a seal - remove it, no form
        const uint64_t sc = g_fkSealChr.load(); const double st = g_fkSealT;
        const bool spawnNew = sc && now >= st && now - st < 2.5 && (sc != spawnUsed || st != spawnUsedT);
        if (fresh || spawnNew) {
            const uint64_t s = fresh ? cap : sc;
            if (fresh) { attempted = cap; attemptedT = capT; }
            if (spawnNew) { spawnUsed = sc; spawnUsedT = st; }
            const int ok = SealQueueDespawn(s);
            Log("DebugForceThrowCut: seal %llX from the cut throw despawned ok=%d, no form t=%.3f", (unsigned long long)s, ok, now);
            g_dbgCutSuppress = now + 0.5;
            pendAt = 0;
            return true;
        }  // the press itself still begins the hide (as a real cut does), so the throw-cancelled end is what gets tested
    }
    return false;
}
static __forceinline void Fh4SpawnCap(const double& now, const bool& edge, bool& fresh, bool& spawnBegin, const uint64_t& spawnUsed, const double& spawnUsedT, uint64_t& cap, double& capT) {
    if (!fresh && !edge) {  // human #58738/#58746: no FormSlot0 capture for some cores (30744) -> the seal spawn hit is the capture (every core, every slot)
        const uint64_t sc = g_fkSealChr.load(); const double st = g_fkSealT;
        if (sc && !FormSealExited(sc) && now >= st && now - st < 2.5 && (sc != spawnUsed || st != spawnUsedT) && FormHideSealPresent(g_fhEnd.actorGlobal, sc) != 0) {
            cap = sc; capT = st; fresh = true; spawnBegin = true;
        }
    }
}
static __forceinline bool Fh4FormsOff(const bool& fresh, const bool& spawnBegin, double& pendAt, uint64_t& attempted, double& attemptedT, uint64_t& spawnUsed, double& spawnUsedT, const uint64_t& cap, const double& capT) {
    if (!ScOn() && (pendAt <= 0 || g_pickOff.load())) {  // #81275: a pick-OFF core cancels an already armed begin too
        pendAt = 0;
        // human #61869: forms OFF - the game's own use; mark it so ON later never begins on it
        if (fresh) { if (spawnBegin) { spawnUsed = cap; spawnUsedT = capT; } else { attempted = cap; attemptedT = capT; } }
        return true;
    }
    return false;
}
static __forceinline void Fh4Adopt(const double& now, const bool& fresh, bool& keepArmed, bool& spawnBegin, double& pendTrig, uint64_t& pendCap, double& pendCapT, bool& pendSpawn, uint64_t& attempted, double& attemptedT, uint64_t& spawnUsed, double& spawnUsedT, uint64_t& cap, double& capT, bool& freshOk) {
    if (pendCap && (pendCap != cap || pendCapT != capT) && FormHideSealPresent(g_fhEnd.actorGlobal, pendCap) != 0) {
        Log("FormHide=4 begin keeps the first fresh seal %llX (armed %.2f s ago); later actor %llX is not adopted t=%.3f",
            (unsigned long long)pendCap, now - pendTrig, (unsigned long long)cap, now);
        if (fresh && !spawnBegin) { attempted = cap; attemptedT = capT; }  // the later capture never begins its own form
        if (const uint64_t sc = g_fkSealChr.load(); sc && sc != pendCap) { spawnUsed = sc; spawnUsedT = g_fkSealT; }
        cap = pendCap; capT = pendCapT; spawnBegin = pendSpawn; freshOk = true; keepArmed = true;
    }
}
static bool Fh4BeginGate(uint64_t player, double now, const double& leftT, bool padLeft, bool& edge, bool& keepArmed, bool& spawnBegin, double& pendAt, double& pendTrig, bool& pendEdge, uint64_t& pendPlayer, uint64_t& pendCap, double& pendCapT, bool& pendSpawn, uint64_t& attempted, double& attemptedT, uint64_t& spawnUsed, double& spawnUsedT, uint64_t& cap, double& capT) {
    if (FormSealExited(cap)) return false;
    bool fresh = cap && now >= capT && now - capT < 2.5 && (cap != attempted || capT != attemptedT) &&
                       FormHideSealPresent(g_fhEnd.actorGlobal, cap) != 0;  // pc #57103: only a fresh capture of a live seal begins a form
    spawnBegin = false;
    if (now < g_fcc.suppressUntil) {  // human #122288: a crouch-cancelled press begins no form; a seal it still spawned leaves
        Fh4CrouchCancelSeal(now, fresh, cap, capT, attempted, attemptedT, spawnUsed, spawnUsedT);
        pendAt = 0;
        return false;
    }
    if (Fh4DbgCut(now, fresh, pendAt, attempted, attemptedT, spawnUsed, spawnUsedT, cap, capT)) return false;
    Fh4SpawnCap(now, edge, fresh, spawnBegin, spawnUsed, spawnUsedT, cap, capT);
    if (Fh4FormsOff(fresh, spawnBegin, pendAt, attempted, attemptedT, spawnUsed, spawnUsedT, cap, capT)) return false;
    bool freshOk = Fh4FreshOk(now, leftT, fresh, spawnBegin, cap, capT, attempted, attemptedT, spawnUsed, spawnUsedT);
    // human #58117: the trigger arms pendAt; the begin runs once it is due (delay 0 = same tick, exactly as before)
    Fh4ArmBegin(player, now, padLeft, edge, freshOk, spawnBegin, cap, capT, pendAt, pendTrig, pendEdge, pendPlayer, pendCap, pendCapT, pendSpawn);
    if (pendAt <= 0) return false;
    if (pendPlayer != player || now - pendAt > 2.5) { pendAt = 0; return false; }
    if (now < pendAt) return false;
    Fh4Adopt(now, fresh, keepArmed, spawnBegin, pendTrig, pendCap, pendCapT, pendSpawn, attempted, attemptedT, spawnUsed, spawnUsedT, cap, capT, freshOk);
    pendCap = 0;
    edge = pendEdge && !(freshOk && g_fhDelayMs.load() > 0);  // a capture that came in during the delay is adopted as a capture begin
    pendAt = 0;
    return edge || freshOk;
}
static void Fh4BeginApply(uint64_t player, double now, bool edge, bool keepArmed, bool spawnBegin, double pendTrig, uint64_t cap, double capT, uint64_t& attempted, double& attemptedT, uint64_t& spawnUsed, double& spawnUsedT) {
    if (Rd(player + g_fh4HideOff.load(), g_fh4.hide) && Rd(player + g_fh4BlendOff.load(), g_fh4.blend) && std::isfinite(g_fh4.blend)) {
        // human #58208: started = the trigger, not the delayed begin: the DOWN seal's spawn hit lands inside the delay and was missed
        FormFollowGroundBegin(player);
        g_fh4.owner = player; g_fh4.started = pendTrig > 0 && pendTrig <= now ? pendTrig : now; g_fh4Fault.store(false);
        g_formUseTick.store(GetTickCount());  // human #60993: Training's infinite soul core keys off any form start
        // #66107: the x8 RunThrow window belongs to this accept only up to the hide. Test C: after a no-seal press hide ended at 0.58 s the
        // window (1.2 s) came back -> a 2nd 'rate 1.000 -> 8.000' on the idle player. Close it here so no end can re-open it.
        if (g_rtT0.exchange(-100) > -50) Log("RunThrow: closed at the form/hide begin - normal speed after it t=%.3f", now);
        FormBlockSet(true);
        if (!edge) {
            g_fh4.seal = attempted = cap; g_fh4.capT = attemptedT = capT;
            if (keepArmed && !spawnBegin) g_fh4.keepSeal = true;
            if (spawnBegin) { g_fh4.fromSpawn = true; spawnUsed = cap; spawnUsedT = capT; Log("FormHide=4 begin from the seal spawn hit (no FormSlot0 capture) seal=%llX desc=%X t=%.3f", (unsigned long long)cap, g_fkSealDesc.load(), now); }
            FormHideEndBegin(player, cap); FormHideEndReason(player, cap, now);
        }
        if (!Fh4Apply(player)) { g_fh4Fault.store(true); Fh4Restore(player); }
        else Log("FormHide=4 begin player=%llX seal=%llX root=%llX t=%.3f",
            (unsigned long long)player, (unsigned long long)g_fh4.seal, (unsigned long long)g_fh4.root, now);
    }
}
static __forceinline void Fh4BeginTick(uint64_t player, double now, const double& leftT, bool padLeft, bool& edge, bool& keepArmed, bool& spawnBegin, double& pendAt, double& pendTrig, bool& pendEdge, uint64_t& pendPlayer, uint64_t& pendCap, double& pendCapT, bool& pendSpawn, uint64_t& attempted, double& attemptedT, uint64_t& spawnUsed, double& spawnUsedT, uint64_t& cap, double& capT) {
    if (g_fhMode.load() == 4 && g_fh4Ready.load() && player && Fh4BeginGate(player, now, leftT, padLeft, edge, keepArmed, spawnBegin, pendAt, pendTrig, pendEdge, pendPlayer, pendCap, pendCapT, pendSpawn, attempted, attemptedT, spawnUsed, spawnUsedT, cap, capT)) {
        Fh4BeginApply(player, now, edge, keepArmed, spawnBegin, pendTrig, cap, capT, attempted, attemptedT, spawnUsed, spawnUsedT);
    }
}
static void Fh4PressQueueTick() {
    PressGhostTick();
    switch (pressq::Tick(g_pressQ, GetTickCount64(), g_ghostSeal.load() != 0, g_fh4.owner != 0 || g_fbActive.load(), g_pickLearned.load(), [](bool first) {
        const double now = Now();
        // The physical press can snapshot the dying old seal. Once it unlinks, its pooled address
        // may be reused by this replay's new seal. Capture actors still alive BEFORE publishing input.
        // Retries are the same logical press: recapturing could blacklist its delayed new spawn.
        if (first) {
            const bool ok = PressSnapTake(now);
            Log("FormCore queued press snapshot: %zu live actors%s t=%.3f", g_pressSnap.nodes.size(),
                ok ? "" : " - actor table unreadable, no snapshot", now);
        }
        g_pickT.store(now); g_pickLearned.store(false);
    })) {
    case pressq::Step::Pulse:
        Log("FormCore queued press fired: dir=%c try %d t=%.3f", g_pressQ.dir.load() == 1 ? 'L' : 'D', g_pressQ.tries.load(), Now());
        break;
    case pressq::Step::Done: Log("FormCore queued press: new seal spawned t=%.3f", Now()); break;
    case pressq::Step::Expired: Log("FormCore queued press: dropped after %d ms t=%.3f", (int)pressq::kWindowMs, Now()); break;
    case pressq::Step::GaveUp: Log("FormCore queued press: no seal after %d tries, gave up t=%.3f", pressq::kMaxTries, Now()); break;
    default: break;
    }
}
static void Fh4GhostSealTick(double now) {
    if (const uint64_t gs = g_ghostSeal.load()) {  // pc #57569: keep the ghost seal hidden; drop it once it is gone (or after 20 s)
        const int pr = FormHideSealPresent(g_fhEnd.actorGlobal, gs);
        if (pr == 0 || now - g_ghostT.load() > 20) {
            g_ghostSeal.store(0);
            if (g_tailSeal.load() == gs) g_tailSeal.store(0);
            if (pr == 0) FormSizeForget(gs);  // regression #143392: freed while the ghost, it never updates again, so no restore runs
            Log("SealGhostExit: seal %llX %s %.3f s after the last hit t=%.3f", (unsigned long long)gs, pr == 0 ? "despawned by itself" : "timeout (20 s)",
                now - g_ghostT.load(), now);
        } else if (pr == 1) GhostHideSealLive(gs);
    }
}
static void Fh4PrimarySeal(uint64_t player, uint64_t& cap, double& capT) {
    double primaryAt = 0;
    const uint64_t primary = PressPrimarySeal(&primaryAt);
    if (primary) {
        cap = primary; capT = primaryAt;
        AcquireSRWLockExclusive(&g_fh4Lock);
        if (g_fh4.owner && g_fh4.seal && g_fh4.seal != primary && !g_ghostReq.load()) {
            Log("FormPrimary: promote %llX -> %llX for pressed core %X", (unsigned long long)g_fh4.seal,
                (unsigned long long)primary, g_pickCore.load());
            g_fh4.seal = primary; g_fh4.capT = primaryAt; g_fh4.keepSeal = true;
            FormHideEndBegin(player, primary);
        }
        ReleaseSRWLockExclusive(&g_fh4Lock);
    }
}
// pc #56435: 1 line/s cost report (ticks/s ~ game frames/s)
static void Fh4PerfTick(double now) {
    static double nextPerf = 0;
    g_fh4Perf.ticks.fetch_add(1);
    if (now >= nextPerf) {
        LARGE_INTEGER fq; QueryPerformanceFrequency(&fq);
        if (nextPerf > 0 && (g_scProbes.load() || g_sieLog.load()))
            Log("FH4perf ticks=%ld parts=%ld mult=%ld alpha=%ld writes=%ld ours=%.0fus holding=%d mask=%X t=%.3f", g_fh4Perf.ticks.exchange(0),
                g_fh4Perf.parts.exchange(0), g_fh4Perf.mult.exchange(0), g_fh4Perf.alpha.exchange(0), g_fh4Perf.writes.exchange(0),
                g_fh4Perf.qpc.exchange(0) * 1e6 / (double)fq.QuadPart, g_fh4.owner != 0, g_fh4Mask.load(), now);
        nextPerf = now + 1;
    }
}
static void Fh4HoldLog(uint64_t player, double now) {
    if (g_fh4.owner && player == g_fh4.owner && now >= g_fh4.nextLog) {
        uint8_t h = 255; float b = -1, k6 = -1, k8 = -1;
        Rd(player + g_fh4HideOff.load(), h); Rd(player + g_fh4BlendOff.load(), b);
        uint64_t root = 0;
        if (Rd(player + 0x20, root) && root && root == g_fh4.root) {
            Rd(root + 0x248, k6); Rd(root + 0x3A8, k8);
        }
        float sp[4] = {}, pp[4] = {};
        if (g_fh4.seal) Copy(sp, g_fh4.seal + 0x110, 16);
        Copy(pp, player + 0x110, 16);
        Log("FormHide=4 hold B440=%u B444=%.6f k6=%.6f k8=%.6f age=%.3f fault=%d player=%.0f %.0f %.0f seal=%.0f %.0f %.0f follow=%d",
            (unsigned)h, b, k6, k8, now - g_fh4.started, g_fh4Fault.load(), pp[0], pp[1], pp[2], sp[0], sp[1], sp[2], g_fh4.follow);
        g_fh4.nextLog = now + 1;
    }
}
void FormHide4Tick(uint64_t player) {
    static bool leftWas = false;
    static double pendAt = 0, pendTrig = 0; static bool pendEdge = false; static uint64_t pendPlayer = 0;  // human #58117
    static uint64_t pendCap = 0; static double pendCapT = -1; static bool pendSpawn = false;  // #66107: the actor a fresh begin was armed with
    bool keepArmed = false;
    static uint64_t attempted = 0;
    static double attemptedT = -1;
    bool spawnBegin = false;
    static uint64_t spawnUsed = 0; static double spawnUsedT = -1;  // a spawn-hit seal begins one form only (the end resets 'attempted' to the FormSlot0 capture)
    Fh4PressQueueTick();
    if (g_fhMode.load() != 4 && !g_fh4.owner && !g_ghostSeal.load()) return;
    uint64_t cap = g_fs0CapChr.load(); double capT = g_fs0CapT; const double now = Now();
    FormSteerPoll(now);  // human #130513: FormSteer / FormSteerCm follow the ini while the game stays open
    Fh4GhostSealTick(now);
    if (g_fhMode.load() != 4 && !g_fh4.owner) return;
    Fh4PrimarySeal(player, cap, capT);
    if (g_fh4.owner && (g_fh4.fromSpawn || g_fh4.keepSeal)) { cap = g_fh4.seal; capT = g_fh4.capT; }  // keep the spawn-hit seal (FormSlot0 never captures it)
    else if (g_fh4.owner && !g_fh4.seal) {  // #81879: binding is required even when follow is OFF (pin mode).
        const uint64_t sc = g_fkSealChr.load(); const double st = g_fkSealT;
        if (sc && st >= g_fh4.started - .05 && !(cap && capT >= g_fh4.started - .05) && now - st >= 0.3 && !AliveAtPress(sc)) {
            Log("FormHide=4 seal from spawn hit (no FormSlot0 capture) chr=%llX desc=%X t=%.3f", (unsigned long long)sc, g_fkSealDesc.load(), now);
            cap = sc; capT = st; g_fh4.fromSpawn = true;
        }
    }
    Fh4PerfTick(now);
    const bool left = (PadButtons(nullptr, nullptr) & 4) != 0;
    bool edge = g_fhPress.load() &&  // human #58117: not const, a delayed begin restores the edge it was armed with
        ((left && !leftWas && g_fhPress.load() != 2) || FhSealActTick(player, cap, capT, now));
    static double leftT = -9;  // human #58146: only a form started within 1 s of a d-pad LEFT press gets the cover
    if (left && !leftWas) leftT = now;
    static bool downWas = false;  // human #58208: the DOWN (traveling) core gets the same cover
    const bool down = (PadButtons(nullptr, nullptr) & 2) != 0;  // XINPUT_GAMEPAD_DPAD_DOWN
    if (down && !downWas) leftT = now;
    if (left && !leftWas) g_pressSlot.store(1);  // #61200: which d-pad slot this form came from (its own start-smoke template)
    if (down && !downWas) g_pressSlot.store(2);
    downWas = down;
    const bool padLeft = now - leftT < 1.0;
    leftWas = left;
    {   // #66107: the first soul-core use signal of a press (d-pad edge, the game's accept, the seal/throw action) snapshots the live actors
        static double lastSig = -100;
        const double rt = g_rtAcceptT.load(), sig = (std::max)((std::max)(rt, g_sealEdgeT), leftT);
        if (sig > lastSig + 1e-6) {
            lastSig = sig;
            // report #22: a refused press (no orb, no throw) still took a snapshot, and the 2.5 s rule then kept it for the next real press
            // (20:01:40.58 refused -> 42.86 real, 2.3 s). Its actors may die and their pooled addresses come back as the real yokai
            // (214C6A523F0 was B18D3, then 16127) -> wrongly 'alive at the press'. A snapshot the game never followed with a use is replaced.
            const bool unused = g_pressSnap.t > 0 && sig - g_pressSnap.t > 0.3 && g_orbHooked.load() && !UseConfirmedSince(g_pressSnap.t);
            // TASK #144253 (human #144249 'teleported into another entity mid transformation'): live 02:39:11.65 snapshot, 92E03 yokai
            // 1584937F360 spawned 11.73 and its form ended 13.62; the next press (13.65, Transform 17D62) came 2.2 s after the snapshot, so the
            // 2.5 s rule kept it. That address, freed and reused by another actor 86 m away, was 'spawned after the press' and the form bound it
            // (14.23), warping the player there. A snapshot is one press: once a form has ended after it, the next signal takes a new one.
            const bool finished = g_pressSnap.t > 0 && g_formEndT > g_pressSnap.t;
            if ((sig - g_pressSnap.t > 2.5 || unused || finished) && now - sig < 0.25) {
                const bool ok = PressSnapTake(now);
                Log("FormHide=4 press snapshot: %zu live actors%s (a form binds only an actor spawned after this) t=%.3f",
                    g_pressSnap.nodes.size(), ok ? "" : " - actor table unreadable, no snapshot", now);
                if (ScOn()) ScUseGameStart(now);  // TASK #146224: a use without a d-pad edge still gets its SoulCoreUse lines
            }
        }
    }
    FccCoreTick(now);  // human #122288: core count guard after a crouch cancel
    const bool fccEnd = g_fccEndReq.exchange(false) && now - g_fcc.cancelT < 1.0;  // never a stale request on a later form
    AcquireSRWLockExclusive(&g_fh4Lock);
    if (fccEnd && !g_fh4.owner) {  // human #122288: crouch inside the window before the begin -> the armed begin is dropped
        Log("FormCrouchCancel: no form up yet - armed begin %s dropped, no hide t=%.3f", pendAt > 0 ? "(pending)" : "(none)", now);
        pendAt = pendTrig = 0; pendEdge = pendSpawn = false; pendPlayer = pendCap = 0; pendCapT = -1;
    }
    if (g_fh4.owner) {
        Fh4OwnerTick(player, now, fccEnd, pendAt, pendTrig, pendEdge, pendPlayer, pendCap, pendCapT, pendSpawn, attempted, attemptedT, spawnUsed, spawnUsedT, cap, capT);
    } else {
        Fh4BeginTick(player, now, leftT, padLeft, edge, keepArmed, spawnBegin, pendAt, pendTrig, pendEdge, pendPlayer, pendCap, pendCapT, pendSpawn, attempted, attemptedT, spawnUsed, spawnUsedT, cap, capT);
    }
    Fh4HoldLog(player, now);
    ReleaseSRWLockExclusive(&g_fh4Lock);
}

void FormHideDirectTick(uint64_t pchr) {
    static uint64_t owner = 0, seal = 0, attempted = 0, extra = 0, extraDone = 0, sealAtHide = 0;  // sealAtHide: g_fkSealChr when the seal was bound
    static double attemptedT = -1, hideT = 0, pressT = 0;
    static uint8_t saved = 0, extraSaved = 0;
    static int pins = 0;
    static bool wasLeft = false;
    const int mode = g_fhMode.load();
    const uint64_t cap = g_fs0CapChr.load();
    const double capT = g_fs0CapT;
    const double now = Now();
    if (!owner && mode != 3) return;
    uint32_t hideOff = g_fh4HideOff.load();
    auto guarded = [&]() {
        uint32_t ho = 0;
        if (!Fh4CheckSetHide(&ho)) return false;
        hideOff = ho;
        g_fh4HideOff.store(ho);
        g_fh4BlendOff.store(ho + 4u);
        return true;
    };
    bool leftEdge = false, actEdge = false;
    if (g_fhPress.load() && mode == 3) {
        const bool left = (PadButtons(nullptr, nullptr) & 0x0004) != 0;  // XINPUT_GAMEPAD_DPAD_LEFT
        const bool padEdge = left && !wasLeft;
        wasLeft = left;
        if (padEdge) Log("FormHide=3 pad LEFT edge (XInput) t=%.3f", now);
        leftEdge = padEdge && g_fhPress.load() != 2;  // FormHidePress=2: seal action only, the pad edge is logged for timing
        actEdge = FhSealActTick(pchr, cap, capT, now);  // pc #55814: pad-independent
    }
    if (owner) {
        if (pchr != owner) {
            Log("FormHide=3 abandon: player changed %llX -> %llX; no stale-pointer restore", (unsigned long long)owner, (unsigned long long)pchr);
            owner = 0;
            g_fhEnd.active = false;
            return;
        }
        const char* reason = nullptr;
        if (!seal) {  // press-hide waiting for the seal capture
            if (mode == 3 && cap && capT >= pressT - 0.05) {
                seal = attempted = cap;
                sealAtHide = g_fkSealChr.load();
                attemptedT = capT;
                hideT = now;
                pins = 0;
                FormHideEndBegin(pchr, cap);
                FormHideEndReason(pchr, cap, hideT);
                Log("FormHide=3 press-hide adopted seal=%llX %.3f s after the press t=%.3f", (unsigned long long)cap, capT - pressT, now);
                return;
            }
            reason = mode != 3 ? "mode-change" : now - pressT > 2.5 ? "press-no-seal-2.5s" : nullptr;
        } else {
            reason = mode != 3 ? "mode-change" : cap != seal || capT != attemptedT ? "capture-change" : FormHideEndReason(pchr, seal, hideT);
        }
        if (!reason) {
            if (!seal) return;
            if (FormPin(pchr, seal) && (++pins == 1 || pins % 600 == 0)) Log("FormHide=3 pin #%d t=%.3f", pins, now);
            const uint64_t sc = g_fkSealChr.load();
            if (g_fhExtra.load() && sc && sc != seal && sc != pchr && sc != sealAtHide && sc != extraDone && guarded()) {  // only a chr loaded after binding
                extraDone = sc;
                uint8_t eb = 0xFF, ea = 0xFF;
                const uint8_t hide = 1;
                const bool ok = Rd(sc + hideOff, eb) && WrBytes(sc + hideOff, &hide, 1) && Rd(sc + hideOff, ea) && ea == 1;
                if (ok) { extra = sc; extraSaved = eb; }
                Log("FormHide=3 EXTRA seal chr=%llX hide byte %u->%u ok=%d t=%.3f", (unsigned long long)sc, (unsigned)eb, (unsigned)ea, ok, now);
            }
            return;
        }
        uint8_t current = 0xFF, after = 0xFF;
        if (!guarded() || !Rd(owner + hideOff, current)) return;  // keep ownership so a later tick can retry
        if (extra) {  // only touch the extra chr while it is provably still a live actor
            // TASK #164655: g_fhEnd.actorGlobal is only set by FormHideEndBegin with FormHideUntilEnd=1; with UntilEnd=0 it stayed 0, the
            // walk read -1 and the EXTRA seal chr kept its hide byte forever. Resolve the actor table on its own (same guard as the begin).
            const int present = FormHideSealPresent(ActorTableGlobal(), extra);
            uint8_t ec = 0xFF;
            const bool eok = present == 1 && Rd(extra + hideOff, ec) && ec == 1 && WrBytes(extra + hideOff, &extraSaved, 1);
            Log("FormHide=3 EXTRA restore chr=%llX present=%d byte=%u ok=%d", (unsigned long long)extra, present, (unsigned)ec, eok);
            extra = 0;
        }
        if (current != 1) {
            Log("FormHide=3 restore skipped (%s): byte changed externally to %u; saved=%u", reason, (unsigned)current, (unsigned)saved);
            owner = 0;
            g_fhEnd.active = false;
            return;
        }
        const bool ok = WrBytes(owner + hideOff, &saved, 1) && Rd(owner + hideOff, after) && after == saved;
        Log("FormHide=3 RESTORE (%s) player=%llX saved=%u byte=%u->%u ok=%d pins=%d t=%.3f", reason, (unsigned long long)owner,
            (unsigned)saved, (unsigned)current, (unsigned)after, ok, pins, now);
        if (ok) { owner = 0; g_fhEnd.active = false; }
        return;
    }
    const bool press = (leftEdge || actEdge) && pchr;
    if (!press && (mode != 3 || !pchr || !cap || now < capT || (attempted == cap && attemptedT == capT))) return;
    if (!press) { attempted = cap; attemptedT = capT; }
    if (!ScOn()) return;  // human #61869: forms OFF = no new mode-3 hide
    if (!guarded()) { Log("FormHide=3: full 29-byte A550E8 guard differs - skipped"); static bool s_off = false; if (!s_off) { s_off = true; PSkip_Off("BossRematch", "FormHide=3", "FormHide"); } return; }  // #163749
    uint8_t before = 0xFF, after = 0xFF;
    if (!Rd(pchr + hideOff, before)) { Log("FormHide=3: hide-byte read failed - skipped"); return; }
    const uint8_t hide = 1;
    const bool wrote = WrBytes(pchr + hideOff, &hide, 1);
    if (wrote) {  // retain the backup even if the readback fails
        owner = pchr;
        saved = before;
        hideT = now;
        pins = 0;
        extra = 0;
        if (press) {
            seal = 0;
            pressT = now;
        } else {
            seal = cap;
            sealAtHide = g_fkSealChr.load();
            FormHideEndBegin(pchr, cap);
            FormHideEndReason(pchr, cap, hideT);  // observe the initial live state immediately
        }
    }
    const bool ok = wrote && Rd(pchr + hideOff, after) && after == hide;
    Log("FormHide=3 APPLY (%s) player=%llX saved=%u byte=%u->%u ok=%d seal=%llX untilEnd=%d t=%.3f", press ? (actEdge ? "seal action" : "seal press") : "capture",
        (unsigned long long)pchr, (unsigned)before, (unsigned)before, (unsigned)after, ok, (unsigned long long)(press ? 0 : cap), g_fhUntilEnd.load(), now);
}
// FormHideTick helpers (split #163701)
static __forceinline void FormHideOwnerChangedEnd(uint64_t& undone, const uint64_t& done) {
    Log("FormHideUntilEnd abandon: native player changed; no unhide on replacement player");
    g_fhEnd.active = false;
    undone = done;
}
void FormHideTick(uint64_t pchr) {
    static uint64_t done = 0, undone = 0;
    static double hideT = 0;
    static int pins = 0;
    const uint64_t cap = g_fs0CapChr.load();
    if (!pchr || !cap) return;
    if (!ScOn() && done != cap) { done = undone = cap; return; }  // human #61869: forms OFF = no new native hide
    if (g_fhUntilEnd.load() && g_fhEnd.active && g_fhEnd.player != pchr) {
        FormHideOwnerChangedEnd(undone, done);
        return;
    }
    auto call = [&](uint8_t h) {
        uint32_t ho = 0;
        if (!Fh4CheckSetHide(&ho)) { Log("FormHide: A550E8 bytes differ - skipped"); static bool s_off = false; if (!s_off) { s_off = true; PSkip_Off("BossRematch", "FormHide", "FormHide"); } return false; }  // #163749
        g_fh4HideOff.store(ho);
        g_fh4BlendOff.store(ho + 4u);
        uint8_t before = 0xFF, after = 0xFF;
        Rd(pchr + ho, before);
        bool ok = true;
        __try {
            ((void (*)(uint64_t, uint8_t))(GameAt(Grva(kSetHideModelFn))))(pchr, h);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            ok = false;
        }
        Rd(pchr + ho, after);
        Log("FormHide A550E8(player %llX, %u) ok=%d [chr+%X] %u->%u seal chr %llX t=%.3f", (unsigned long long)pchr, h, ok, ho, before, after,
            (unsigned long long)cap, Now());
        return ok;
    };
    if (done != cap) {  // pc #55665: hide on the capture frame (was +0.5 s, the throw showed)
        done = cap;
        hideT = Now();
        pins = 0;
        if (call(1)) {
            FormHideEndBegin(pchr, cap);
            FormHideEndReason(pchr, cap, hideT);
        }
    }
    if (done == cap && undone != cap) {
        if (const char* reason = FormHideEndReason(pchr, cap, hideT)) {
            const bool ok = call(0);
            if (ok || !g_fhUntilEnd.load()) { undone = cap; g_fhEnd.active = false; }
            Log("FormHide: unhide (%s) ok=%d, %d seal pins", reason, ok, pins);
        } else if (g_fhMode.load() >= 2) {
            if (FormPin(pchr, cap)) ++pins;
        }
    }
}
// pc #55633 [Spirit] SealLife=1: why the seal chr despawns ~5 s after capture. (a) 2BFC90 (actor registry unlink, rdx = actor) logs every
// actor removed 0..40 s after a capture with a deep return chain, marking the captured / spawn seal chrs; (b) snapshots the captured seal chr
// [0,C000) and its [+3A0] ext [0,2000) at capture +0.3/+1.3/+2.3/+3.3/+4.3 s and logs 4-byte fields that move like a clock (float +-0.5..1.5/s,
// steady; or int +20..200/s). SealKeepOff=<hex>[,<hex>..] (offsets into the seal chr, 'e' prefix = ext) + SealKeepSec: hold those floats at their
// capture +0.5 s value until capture + SealKeepSec (default 25).
std::atomic<int> g_slMode{0};
uint32_t g_slKeepOff[8] = {};
bool g_slKeepExt[8] = {};
int g_slKeepN = 0;
double g_slKeepSec = 25;
double g_slScanAt = 0.3;  // SealLifeScanAtMs: first clock-scan sample after capture
std::atomic<int> g_slLoop{0};
uint32_t g_slLoopMotion = 0;
double g_slLoopAt = 4.0, g_slLoopEvery = 4.0;
void HkSealUnlink(uint64_t, uint64_t actor, uint64_t, uint64_t, const uint64_t* sp) {
    if (!g_slMode.load() || !actor) return;
    const uint64_t cap = g_fs0CapChr.load();
    const double t = Now(), dt = t - g_fs0CapT;
    if (!cap || dt < 0 || dt > 40) return;
    const bool isCap = actor == cap, isSeal = actor == g_fkSealChr.load() || actor == g_fkAppSeal.load();
    static std::atomic<int> n{0};
    if (!isCap && !isSeal && n.load() >= 30) return;
    if (n.fetch_add(1) >= 60) return;
    uint32_t key = 0;
    Rd(actor, key);
    char via[600] = "";
    size_t vl = 0;
    int found = 0;
    for (int k = 0; k < 400 && found < 14 && vl + 40 < sizeof(via); ++k) {
        const uint64_t v = StackArg(sp, k);
        if (!LooksLikeRet(v)) continue;
        vl += (size_t)snprintf(via + vl, sizeof(via) - vl, " +%llX(fn %X)", (unsigned long long)(v - g_base), FnStart(v));
        ++found;
    }
    Log("SealLife UNLINK actor=%llX key>>4=%X cap=%d seal=%d dtCap=%.3f via%s t=%.3f", (unsigned long long)actor, key >> 4, isCap, isSeal, dt,
        vl ? via : " -", t);
}
// SealDefer=1 (pc #55633): the seal chr leaves through the despawn queue: 681044(mgr+BD0, actor) (callers: wrapper 681E9C at 681EB6, and
// E462E1), drained by 5BC9A0 -> 2BF7E8 unlink. Both E8 sites are retargeted; while capture < SealKeepSec a request for the captured seal chr is
// held (not queued) and re-issued by SealLifeTick at the deadline or on a new capture. Other actors pass straight through.
std::atomic<int> g_sdMode{0};
uint64_t g_seoForce = 0;  // SealEndOnIdle: this seal's own despawn request passes SealDefer
void (*g_sdOrig)(uint64_t, uint64_t) = nullptr;
uint64_t g_sdHeld = 0, g_sdList = 0;
int g_sdSkips = 0;
double g_sdHeldT = 0;
// pc #59670 TEST ONLY: [Spirit] DebugHoldSeal=N swallows every despawn request (the game's and ours) for the seal of every Nth form, for
// up to DebugHoldSealSec (default 35) after its capture, then re-issues the last one - a yokai that will not leave, to prove FormMaxSec and
// the SealEndOnIdle retry / forced end. 0 = off (release).
std::atomic<int> g_dbgHoldSeal{0}, g_dbgHoldSec{35};
uint64_t g_dbgHeld = 0, g_dbgHoldFor = 0;
int g_dbgHeldN = 0;
void HkDespawnEnq(uint64_t list, uint64_t actor) {
    const uint64_t cap = g_fs0CapChr.load();
    // not in the first 0.5 s: a request then is for the previous object at a reused address (swallowing it crashed the game, pc2 run A)
    if (actor && actor == g_dbgHoldFor && Now() - g_fs0CapT >= 0.5 && Now() - g_fs0CapT < g_dbgHoldSec.load()) {
        if (!g_dbgHeldN++) Log("DebugHoldSeal: despawn request for seal %llX swallowed (caller +%llX) t=%.3f", (unsigned long long)actor,
            (unsigned long long)((uint64_t)_ReturnAddress() - g_base), Now());
        g_dbgHeld = actor;
        return;
    }
    if (actor && actor == cap) {
        const double dt = Now() - g_fs0CapT;
        if (g_sdMode.load() && dt >= 0 && dt < g_slKeepSec && actor != g_seoForce) {
            if (!g_sdHeld) {
                g_sdHeldT = Now();
                Log("SealDefer HOLD despawn request seal=%llX list=%llX caller=+%llX dtCap=%.3f", (unsigned long long)actor, (unsigned long long)list,
                    (unsigned long long)((uint64_t)_ReturnAddress() - g_base), dt);
            }
            g_sdHeld = actor;
            g_sdList = list;
            ++g_sdSkips;
            return;
        }
        Log("SealDefer pass despawn request seal=%llX caller=+%llX dtCap=%.3f", (unsigned long long)actor, (unsigned long long)((uint64_t)_ReturnAddress() - g_base), dt);
    }
    g_sdOrig(list, actor);
}
void SealDeferRelease(const char* why) {
    if (!g_sdHeld || !g_sdOrig) return;
    const uint64_t a = g_sdHeld, l = g_sdList;
    g_sdHeld = 0;
    const int pr = FormHideSealPresent(ActorTableGlobal(), a);  // report #67: a held request must not queue a seal the game already freed
    if (pr != 1) {
        Log("SealDefer RELEASE (%s) seal=%llX dropped, present=%d (already gone or table unreadable), %d requests swallowed", why,
            (unsigned long long)a, pr, g_sdSkips);
        g_sdSkips = 0;
        return;
    }
    int ok = 1;
    __try { g_sdOrig(l, a); } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
    Log("SealDefer RELEASE (%s) seal=%llX queued ok=%d held %.1f s, %d requests swallowed", why, (unsigned long long)a, ok, Now() - g_sdHeldT, g_sdSkips);
    g_sdSkips = 0;
}
// Queue the seal's despawn through 681E9C (the game's own wrapper: [4745348]+BD0 -> 681044, natural caller +681EBB), byte-checked.
// Returns 1 ok, 0 fault, -1 bytes not found (off). A SealDefer hold lets this request through (g_seoForce).
int SealQueueDespawn(uint64_t cap) {
    static int bytesOk = -1;
    if (bytesOk < 0) {
        static const uint8_t want[] = {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0xD1, 0x48, 0x8B, 0x0D};
        uint8_t b[sizeof(want)] = {};
        bytesOk = Copy(b, GameAt(Grva(kSealDespawnFn)), sizeof(b)) && !memcmp(b, want, sizeof(want));
        if (!bytesOk) { Log("SealEnd: 681E9C bytes not found in this update - off"); PSkip_Off("BossRematch", "SealEnd", "SealEndOnHit"); }  // #163749
    }
    if (!bytesOk) return -1;
    // report #67: never queue an actor that is not in the actor table. FormCap queued seal 25243899130 in the frame the game had already
    // despawned it; the despawn drain (5BC9A0 -> 2BF7E8) then read the freed chr's +3B0 and crashed (Nioh3.exe+2BF847). -1 (table
    // unreadable) is not proof of life either. -2 = not queued (gone or unknown).
    const int pr = FormHideSealPresent(ActorTableGlobal(), cap);
    if (pr != 1) {
        Log("SealQueueDespawn: seal %llX not queued, present=%d (already gone or table unreadable) t=%.3f", (unsigned long long)cap, pr, Now());
        return -2;
    }
    int ok = 1;
    g_seoForce = cap;
    __try { ((void (*)(uint64_t))(GameAt(Grva(kSealDespawnFn))))(cap); } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
    g_seoForce = 0;
    return ok;
}
// SealEndOnIdle=1 (pc #56896, ally trace #56896): the captured seal yokai plays its attack action(s) and, for some cores, then idles until the
// game's own despawn request. Ibaraki 5129B: action C53 for 4.87 s, then 0x1 (idle) 0.84 s, then despawn. A2ACB: C53 -> C56 -> C57 (multi-part)
// and despawn with no idle. Action id = PlayerActId(seal) ([[[[chr+3B0]+8]+E8]]). On the first attack -> idle (0x1) edge we queue the despawn
// ourselves through 681E9C (the game's wrapper: [4745348]+BD0 -> 681044, same path as the natural caller +681EBB), so FormHide=4 ends on
// seal-despawn. Never on a hit: only when the action itself becomes idle. A held SealDefer request is released instead.
std::atomic<int> g_seoMode{0};
// SealEndOnIdleTick helpers (split #164821)
static __forceinline void SeoStuckCheck(const uint64_t cap, const double& queuedT, int& stuck) {
    const double now = Now();
    const int pr = FormHideSealPresent(g_fhEnd.actorGlobal, cap);
    if (pr == 0) { Log("SealEndOnIdle seal=%llX gone %.3f s after our despawn%s", (unsigned long long)cap, now - queuedT, stuck ? " (after the retry)" : ""); stuck = 2; }
    else if (pr == 1 && stuck == 0 && now - queuedT >= 1.0) {
        stuck = 1;
        const int ok = SealQueueDespawn(cap);
        Log("SealEndOnIdle seal=%llX still alive %.3f s after the despawn - retry queued ok=%d t=%.3f", (unsigned long long)cap, now - queuedT, ok, now);
    } else if (pr == 1 && stuck == 1 && now - queuedT >= 2.0) {
        stuck = 2;
        const bool form = g_fh4.owner && g_fh4.seal == cap;
        if (form) { g_fh4ForceWhy = "idle-despawn-stuck"; g_fh4ForceEnd.store(cap); }
        Log("SealEndOnIdle seal=%llX still alive %.3f s after despawn + retry - %s t=%.3f", (unsigned long long)cap, now - queuedT,
            form ? "forcing the form end (seal held invisible)" : "no form on it, left alone", now);
    }
}
void SealEndOnIdleTick() {
    if (!g_seoMode.load()) return;
    static uint64_t lastCap = 0;
    static bool seenAtk = false, fired = false;
    static uint32_t lastId = 0;
    static double queuedT = 0;  // pc #59670 (pc2 #59665): our despawn was queued ok=1 but the yokai stayed 45 s - check it really went
    static int stuck = 0;       // 0 watching, 1 retried, 2 done
    const uint64_t cap = g_fs0CapChr.load();
    if (cap != lastCap) { lastCap = cap; seenAtk = false; fired = false; lastId = 0; queuedT = 0; stuck = 0; }
    if (cap && fired && queuedT > 0 && stuck < 2) {
        SeoStuckCheck(cap, queuedT, stuck);
    }
    if (!cap || fired) return;
    const uint32_t id = PlayerActId(cap);
    if (id == 0xFFFF || id == 0xFFFFFFFF || id == 0) return;
    if (id != 1) { seenAtk = true; lastId = id; return; }
    if (!seenAtk) return;
    fired = true;
    const double dt = Now() - g_fs0CapT;
    if (g_sdHeld == cap) {
        Log("SealEndOnIdle seal=%llX action 0x%X -> idle 0x1 dtCap=%.3f: releasing held SealDefer request", (unsigned long long)cap, lastId, dt);
        SealDeferRelease("idle");
        return;
    }
    const int ok = SealQueueDespawn(cap);
    if (ok < 0) return;
    if (ok > 0) queuedT = Now();
    Log("SealEndOnIdle seal=%llX action 0x%X -> idle 0x1 dtCap=%.3f: despawn queued via 681E9C ok=%d t=%.3f", (unsigned long long)cap, lastId, dt, ok, Now());
}
// human #61026 (#61000): [Spirit] SealIdleEnd=1 - ONE end rule for every soul core, no per-core table: the form ends (the existing ghost exit +
// exit smoke, same path as the last-hit end) the moment the seal yokai's attack animation is over, before it shows its idle pose.
// Signals, read every frame from the bound seal chr:
//   action id [[ctrl+E8]] (ctrl = [[chr+3B0]+8], PlayerActId), its row motion u16 [[[ctrl+E8]+20]+20] and file act u16 [row+C]
//   (Nioh3CamKiProbe ReadAction), and the main motion player of mo = [chr+40]: frame float +290, end frame float +320, play rate +324,
//   loop byte +339 (notes boss-speed-lever-22389: 93B66C does mo+290 += dt * mo+324, end +320, loop +339).
// The attack is over on the first of (after a non-idle attack action was seen and SealIdleMinMs after the bind):
//   act  : the action becomes 0x1 (idle; Ibaraki 5129B C53 -> 0x1, ally trace #56896)
//   loop : (SealIdleLoop=1) a looping motion starts right after a non-looping one that played to its end frame (idle motions loop)
//   hold : (SealIdleHold=1) a non-looping motion sits on its end frame, rate > 0, frame not moving, for SealIdleHoldMs (default 100)
// SealIdleEnd=1: these are the only end rule (the hit / [SealLastHit] ends and the early lead smoke are off; FormMaxSec stays, a core
// whose idle edge is never seen ends on its own despawn). 2: hit rules stay as well, whichever is first. The old SealEndOnIdle despawn
// is skipped while SealIdleEnd is on (the ghost exit lets the hidden yokai finish by itself). SealIdleLog=1 (default) logs every
// action / motion change of the seal from the bind until it is gone ('SealMotion' lines), so one session shows the real signal.
std::atomic<int> g_sieMode{0}, g_sieMinMs{300}, g_sieLoop{1}, g_sieHold{1}, g_sieHoldMs{100};
bool g_sieNativeEnd = false;
uint64_t g_sieFireSeal = 0;  // game thread: SealEndOnHitTick ends this seal's form
const char* g_sieWhy = "";
struct SieSample { uint32_t act = 0xFFFFFFFF; uint16_t mot = 0, fact = 0; float f = 0, e = 0, rate = 0; uint8_t loop = 0; bool moOk = false; };
void SieRead(uint64_t chr, SieSample& s) {
    s = SieSample{};
    uint64_t ai = 0, ctrl = 0, obj = 0, row = 0, mo = 0;
    if (Rd(chr + 0x3B0, ai) && ai && Rd(ai + 8, ctrl) && ctrl && Rd(ctrl + 0xE8, obj)) {
        if (!obj) s.act = 0xFFFF;
        else {
            uint32_t id = 0;
            if (Rd(obj, id)) s.act = id;
            if (Rd(obj + 0x20, row) && row) { Rd(row + 0x0C, s.fact); Rd(row + 0x20, s.mot); }
        }
    }
    if (Rd(chr + 0x40, mo) && mo && Rd(mo + 0x290, s.f) && Rd(mo + 0x320, s.e) && Rd(mo + 0x324, s.rate) && Rd(mo + 0x339, s.loop))
        s.moOk = std::isfinite(s.f) && std::isfinite(s.e) && std::isfinite(s.rate) && s.f > -1.f && s.f < 1e6f && s.e >= 0.f && s.e < 1e6f && s.loop <= 1;
    // pc live read #61061: mo+290/+320 stay 0 on every seal; the action frame counter that does run is float [ctrl+78] (resets to ~0 at each
    // action change, ~60/s x rate; Gaki C53, Dweller C5B/C5C/C5D). No end frame was found, so it is logged only (loop/hold rules stay idle).
    if (ctrl) { float af = 0; if (Rd(ctrl + 0x78, af) && std::isfinite(af)) s.f = af; }
}
// TASK #146322: the seal's live next-move state (seal_data_hits.h SdhQueue; offsets from notes/next-act-146322.md, offline RE of v2.02).
static bool SdqRec(uint64_t a, uint64_t row, SdhTrans& r) {
    uint8_t b[0x80];
    if (!a || !Copy(b, a, sizeof b)) return false;
    for (int i = 0; i < SDH_TR_TGT; ++i) { uint16_t v; memcpy(&v, b + 2 * i, 2); r.tgt[i] = v; r.w[i] = b[0x54 + i]; }
    uint32_t fl; memcpy(&fl, b + 0x48, 4);
    r.kind = b[0x19]; r.enabled = r.kind != 0xFF && !(fl & 0x2000040u); r.remap = b[0x2B] != 0;
    // bounds: -100..-106 name a word of the live action row (+0x100, +0x24, +0x102, +0xE8, +0xEA, +0x26, +0xEE); a word with its sign bit
    // set is an invalid bound (the game skips the window test); a resolved negative value counts as 0
    static const uint16_t kRef[7] = {0x100, 0x24, 0x102, 0xE8, 0xEA, 0x26, 0xEE};
    int bnd[2];
    for (int j = 0; j < 2; ++j) {
        int16_t v; memcpy(&v, b + 0x0C + 2 * j, 2);
        if (j == 1 && (uint16_t)v == SDH_TR_END_OF_MOVE) { bnd[j] = SDH_TR_END_OF_MOVE; continue; }
        if (v <= -100 && v >= -106) {
            int16_t w = -1;
            if (!row || !Rd(row + kRef[-100 - v], w)) return false;  // regression #146415: an unread bound is not the game's invalid bound
            if (w < 0) { bnd[j] = -1; continue; }  // sign bit set in the row word: the game skips the window test
            v = w;
        }
        bnd[j] = v < 0 ? 0 : v;
    }
    r.start = bnd[0]; r.end = bnd[1];
    return true;
}
static uint64_t SdqCommonTable(uint32_t off) {  // [[g]+off], g = the game's action-system global (0x47452E0)
    uint64_t g = 0, t = 0;
    if (!Rd(GameAt(Grva(0x47452E0)), g) || !g || !Rd(g + off, t)) return 0;
    return t;
}
// TASK #146620 (human #146616/#146622; pc2 RESULT #146829, 6 Doji 5129B uses on BR 87a8500f): the hit rows' frames run on the ACTIVE motion
// clip's clock, not on the action frame ctrl+0x60. Doji C53 hits at row f356 while ctrl+0x60 reads f154 (clip slot BC0 on, frame 356.1/620),
// so 'before its last source' compared the wrong clock and the form ended only at idle. The game's own clip pick (0x4814F4 / 0x481414,
// notes/move-end-146620.md): the first slot whose flag byte is set (+0x10D7 -> +0x1060, +0x1183 -> +0x10F0, +0xBC0 -> +0xB38), else the
// default frame +0x290. With no extra slot on, ctrl+0x60 stays the clock (proven on E268E / EF258 / A42D: live end on the hit close).
float SealHitFrame(uint64_t chr, float actionFrame) {
    uint64_t mo = 0;
    if (!chr || !Rd(chr + 0x40, mo) || !mo) return actionFrame;
    static const uint32_t slot[3][2] = {{0x10D7, 0x1060}, {0x1183, 0x10F0}, {0xBC0, 0xB38}};
    for (const auto& sl : slot) {
        uint8_t on = 0; float f = 0;
        if (Rd(mo + sl[0], on) && on && Rd(mo + sl[1], f) && f == f && f >= 0.f) return f;
    }
    return actionFrame;
}
void SealQueueRead(uint64_t chr, SdhQueue& q) {
    q = SdhQueue{};
    uint64_t ai = 0, ctrl = 0, P = 0, row = 0, flags = 0;
    if (!chr || !Rd(chr + 0x3B0, ai) || !ai || !Rd(ai + 8, ctrl) || !ctrl || !Rd(ctrl + 0xE8, P) || !P) return;
    uint32_t id = 0;
    if (!Rd(P, id) || !Rd(P + 0x20, row) || !row) return;
    q.act = id;
    float af = 0; q.frame = Rd(ctrl + 0x78, af) && std::isfinite(af) ? af : 0.f;  // the live action frame (SieRead, proven vs hitbox rows)
    uint16_t lk = 0xFFFF; if (Rd(row + 0xE0, lk)) q.link = lk;
    if (!Rd(ctrl + 0x758, q.resv) || !Rd(ctrl + 0xA8, flags) || !Rd(ctrl + 0x2E8, q.overlay) || !Rd(ctrl + 0x348, q.cache)) return;
    q.held = (flags & 0x8000ull) != 0; q.fireNow = (flags & (1ull << 30)) != 0;
    if (q.resv && !SdqRec(q.resv, row, q.resvT)) return;
    auto add = [&](uint64_t rec) {
        if (q.nt >= SDH_TR_MAX) { q.listCut = true; return; }
        if (!SdqRec(rec, row, q.t[q.nt])) { q.listCut = true; return; }
        ++q.nt;
    };
    uint64_t base = 0; uint16_t first = 0, cnt = 0;  // own list: action+0x50 pointer array, first +0x58, count +0x5A
    if (!Rd(P + 0x50, base) || !Rd(P + 0x58, first) || !Rd(P + 0x5A, cnt)) return;
    if (cnt > 512) return;
    if (cnt && !base) q.listCut = true;  // regression #146415: records counted but no array: not proven empty
    for (int i = 0; i < cnt && base; ++i) { uint64_t rec = 0; if (!Rd(base + 8ull * (first + i), rec) || !rec) { q.listCut = true; break; } add(rec); }
    // common lists (layer 0): u16 id vectors at action+0xD8/+0xE0 and +0xC0/+0xC8, records [tbl+0x468] + id*0x80 (< [tbl+0x470])
    static const uint32_t kVec[2][2] = {{0xD8, 0x5BE0}, {0xC0, 0x5BF8}};
    for (const auto& v : kVec) {
        uint64_t b0 = 0, b1 = 0;
        if (!Rd(P + v[0], b0) || !Rd(P + v[0] + 8, b1)) { q.listCut = true; continue; }
        if (!b0 || b1 <= b0) continue;
        if (b1 - b0 > 2 * 256) { q.listCut = true; continue; }
        const uint64_t tbl = SdqCommonTable(v[1]); uint64_t recs = 0, recEnd = 0;
        if (!tbl || !Rd(tbl + 0x468, recs) || !recs || !Rd(tbl + 0x470, recEnd)) { q.listCut = true; continue; }
        for (uint64_t a = b0; a < b1; a += 2) {
            uint16_t cid = 0; if (!Rd(a, cid)) { q.listCut = true; break; }
            const uint64_t rec = recs + 0x80ull * cid;
            if (recEnd && (recEnd < recs ? cid >= recEnd : rec >= recEnd)) { q.listCut = true; break; }  // +0x470: end pointer (or a count)
            add(rec);
        }
    }
    q.ok = true;
}
void SealIdleEndTick() {
    const int mode = g_sieMode.load(), lg = g_sieLog.load();
    const bool hitFallback = g_ghostOn.load() > 0 && g_coverOn.load() > 0;
    if (mode <= 0 && lg <= 0 && !hitFallback) return;
    static uint64_t seal = 0;
    static uint32_t sid = 0;
    static double t0 = 0, segT = 0, holdT = 0, nextPresent = 0;
    static SieSample prev;
    static bool seenAtk = false, fired = false, segEnded = false, prevSegEnded = false, oddLogged = false;
    static float lastDf = 0;
    static int lines = 0, segs = 0;
    const double now = Now();
    const uint64_t cur = g_fh4.owner ? g_fh4.seal : 0;
    auto over = [&](const char* why) {
        Log("SealMotion core=%X seal=%llX watch over (%s) +%d ms: %d motion segments, idle end %s%s", sid, (unsigned long long)seal, why,
            (int)((now - t0) * 1000.0), segs, fired ? "fired: " : "not fired", fired ? g_sieWhy : "");
        seal = 0;
    };
    static bool wasOn = false;
    const bool on = g_fh4.owner != 0;
    if (on && !wasOn && seal) over("new form");  // the same chr address can come back for the next form
    // report #22: the watch belongs to one form. It kept logging the seal's motions (form=0) until its despawn 1.5-10 s later, which read
    // like a form state that was never cleared. It ends with the form now and names the end that made the idle rule unnecessary.
    if (!on && wasOn && seal) { char w[64]; snprintf(w, sizeof(w), "form ended: %s", g_fh4EndWhy); over(w); }
    wasOn = on;
    if (cur && cur != seal) {
        if (seal) over("new seal");
        seal = cur; g_sieFireSeal = 0; g_sieNativeEnd = false; t0 = now; segT = now; holdT = 0; nextPresent = now + 0.1;
        uint32_t k = 0; Rd(seal, k); sid = k >> 4;
        seenAtk = fired = segEnded = prevSegEnded = oddLogged = false; lastDf = 0; lines = 0; segs = 1;
        SieRead(seal, prev);
        if (lg) Log("SealMotion core=%X seal=%llX bind act 0x%X mot %X file %X f=%.2f/%.2f loop=%d rate=%.3f mo=%d (SealIdleEnd=%d) t=%.3f", sid,
            (unsigned long long)seal, prev.act, prev.mot, prev.fact, prev.f, prev.e, prev.loop, prev.rate, prev.moOk, mode, now);
        if (prev.act != 1 && prev.act != 0 && prev.act != 0xFFFF && prev.act != 0xFFFFFFFF) seenAtk = true;
        return;
    }
    if (!seal) return;
    if (now >= nextPresent) {
        nextPresent = now + 0.1;
        if (FormHideSealPresent(g_fhEnd.actorGlobal, seal) == 0) { over("seal gone"); return; }
        if (now - t0 > 15.0) { over("15 s"); return; }
    }
    SieSample s;
    SieRead(seal, s);
    const bool formOn = g_fh4.owner && g_fh4.seal == seal;
    const int ms = (int)((now - t0) * 1000.0);
    if (!s.moOk && prev.moOk && !oddLogged && lg) {
        oddLogged = true;
        Log("SealMotion core=%X +%d ms motion fields odd/unreadable f=%.3f e=%.3f rate=%.3f loop=%u (loop/hold rules need them)", sid, ms, s.f, s.e, s.rate, s.loop);
    }
    const bool both = s.moOk && prev.moOk;
    const bool change = s.act != prev.act || s.mot != prev.mot || (both && (fabsf(s.e - prev.e) > 0.01f || s.f < prev.f - 0.5f || s.loop != prev.loop));
    if (change) {
        ++segs;
        if (lg && ++lines <= 60)
            Log("SealMotion core=%X +%d ms act 0x%X->0x%X mot %X->%X file %X->%X f=%.2f/%.2f loop %d->%d rate=%.3f (prev ran %d ms, left at f=%.2f/%.2f%s) form=%d t=%.3f",
                sid, ms, prev.act, s.act, prev.mot, s.mot, prev.fact, s.fact, s.f, s.e, prev.loop, s.loop, s.rate, (int)((now - segT) * 1000.0), prev.f, prev.e,
                segEnded ? ", had reached its end" : "", formOn, now);
        prevSegEnded = segEnded;
        segEnded = false; holdT = 0; segT = now; lastDf = 0;
    } else if (both) {
        const float df = s.f - prev.f;
        if (df > 1e-4f) lastDf = df;
        const bool atEnd = !s.loop && s.e > 0.f && s.e - s.f <= (2.f * lastDf > 0.5f ? 2.f * lastDf : 0.5f);
        if (atEnd && !segEnded) {
            segEnded = true;
            if (lg && ++lines <= 60) Log("SealMotion core=%X +%d ms end frame reached act 0x%X mot %X f=%.2f/%.2f rate=%.3f (motion ran %d ms) form=%d t=%.3f", sid, ms, s.act,
                s.mot, s.f, s.e, s.rate, (int)((now - segT) * 1000.0), formOn, now);
        }
        if (atEnd && fabsf(df) < 1e-4f && s.rate > 0.f) { if (!holdT) holdT = now; }
        else holdT = 0;
    }
    const uint32_t pa = prev.act;
    const SieSample was = prev;
    prev = s;
    if (s.act != 1 && s.act != 0 && s.act != 0xFFFF && s.act != 0xFFFFFFFF) seenAtk = true;
    // A resumed attack invalidates a latched terminal edge while a helper was still active.
    if (fired && change && s.act != 1 && s.act != 0 && s.act != 0xFFFF && s.act != 0xFFFFFFFF) {
        fired = false; g_sieFireSeal = 0; g_sieNativeEnd = false;
    }
    if (fired || !formOn || (mode <= 0 && !hitFallback) || !seenAtk || ms < g_sieMinMs.load()) return;
    const char* why = nullptr;
    if (s.act == 1 && pa != 1) why = "act->idle 0x1";
    else if (g_sieLoop.load() > 0 && change && both && s.loop && !was.loop && prevSegEnded) why = "looping motion after the attack motion ended";
    else if (g_sieHold.load() > 0 && holdT > 0 && (now - holdT) * 1000.0 >= g_sieHoldMs.load()) why = "attack motion held on its end frame";
    if (!why) return;
    fired = true;
    g_sieWhy = why;
    g_sieNativeEnd = s.act == 1; // only native idle, not a predicted motion end, can teach counts
    g_sieFireSeal = seal;
    Log("seal idle end core=%X t=%dms act 0x%X->0x%X mot %X->%X f=%.2f/%.2f loop=%d (%s): ghost exit + exit smoke now t=%.3f", sid, ms, pa, s.act, was.mot, s.mot,
        s.f, s.e, s.loop, why, now);
}
// SealEndOnHit=1 (pc #57014, human #57010): end the form right after the seal's LAST hit window closes, not at the idle edge: the recovery
// pose sits inside the attack action (Ibaraki C53 = 4.9 s, its last hit closes at 2.57 s). Hit windows = attack collision objects in the
// pool [45C6F38]+0x20+i*8 (0xFA0 slots, obj+8 = owner actor; freed slot = window end, Training FRAMEPROBE) owned by the seal or by an actor
// spawned through 65A8A8 after it (Ibaraki throws a helper EE49E that owns the first burst). A "burst" = the pool going from none to some of
// those colliders. The gaps between bursts (0.7 s Ibaraki, 1.2 s A2ACB) are as long as the recovery, so a quiet-time rule cannot tell them
// apart; instead each core has a burst count: [SealHits] <chrId hex>=N (seeded 5129B=2, A2ACB=2, ally trace #57014). When burst N closes we
// queue the despawn (681E9C). A core with no count is learned: the bursts of a form that ended by itself are written to [SealHits], so its
// next form ends on the hit; until then SealEndOnIdle stays the fallback.
// human #135146 / TASK #135148: [Spirit] SealHitsData (default 1): the core's hit count is read from the seal's loaded action data at bind
// (seal_data_hits.h; same memory path as Training auto_moves_game.h AmLoadImg: action object P = [[[chr+0x3B0]+8]+0xE8], file descriptor
// X = [P+0x30], X +0x88 action objects / +0x90 row pointers / u16 +0x98 count, object +0x40 hitbox row pointer array, u16 +0x48 first,
// +0x4A count). 1 = a certain data count is used before (and over) a learned one; 2 = logged only; 0 = off. Read only.
std::atomic<int> g_sealHitsData{1};
std::atomic<int> g_sealLiveEnd{1};  // TASK #146322: [Spirit] SealLiveEnd (default 1, 0 = the count rules): the form ends from the seal's live next-move state (SdhLiveDone); hit / helper counts only log
std::atomic<int> g_sealEndFrame{1};  // TASK #140119: [Spirit] SealEndFrame (default 1, 0 = off): data-mapped forms end on the seal's action frame (SdhEndFrameOf)
SdhResult g_sdhLastRead; bool g_sdhLastReadOk = false;  
SdhLiveTab g_sdhLive;  // TASK #146322: per-action table of the last file read
bool g_sdhDumpAll = false;  int g_sdhKindN = 0; uint16_t g_sdhKindId[64]; uint8_t g_sdhKind[64]; uint16_t g_sdhKindEnd[64];  // TASK #138533: last damaging row end frame, SC_FAST_NO_END = not certain  // TASK #137616: last file read, per action can-hit  // TASK #137616: SealDataHits logs every action of the file (Fast summon trace)  // TASK #135803: shape of the last SealDataHits read (bind copies it)
SdhDurTable g_sealDurs;  // TASK #135613: per-core attack duration (bind -> live end) of full forms this session, game thread only
SdhDurTable g_sealLastHit;  // TASK #136328: per-core last hit close (bind -> close) of full forms this session, game thread only
// TASK #144038 (human #144019 'speed up after last hit not working'): the last hit closes BEFORE the after-hit speed-up starts, so a sped
// form still gives a true full-form last hit. Regression #143747 put this learn under the sped-session guard with the duration: after one
// slow first form (live 01:11:57 92E03 976 ms) every sped form closed at ~780 ms, was judged short and never turned back early. Only a burst
// that closed after the speed-up (played sped) is not learned. lastCloseSess = s after the press.
bool SealLastHitUnsped(double sess, double lastCloseSess) {
    return g_afterHitSpedSess.load() != sess || lastCloseSess <= g_afterHitT0.load() - sess + 0.001;
}
void SealLastHitNote(uint32_t sid, double lastCloseSess, double boundSess, const char* why) {
    if (!sid || lastCloseSess <= 0 || boundSess < 0 || lastCloseSess <= boundSess) return;
    const int ms = (int)((lastCloseSess - boundSess) * 1000.0), was = g_sealLastHit.Get(sid);
    Log("SealExitAfterShot core %X: full-form last hit closed %d ms after bind (%s, x1 %d ms, was %d)", sid, ms, why, g_sealLastHit.Note(sid, ms, g_sealMul.load()), was);
}
int SealDataHits(uint64_t seal, uint32_t sid, char* desc, size_t cap) {
    desc[0] = 0; g_sdhLastReadOk = false;
    uint64_t ai = 0, ctrl = 0, P = 0, X = 0, A = 0, RP = 0; uint32_t curId = 0; uint16_t n = 0;
    if (!Rd(seal + 0x3B0, ai) || !ai || !Rd(ai + 8, ctrl) || !ctrl || !Rd(ctrl + 0xE8, P) || !P || !Rd(P, curId)) { snprintf(desc, cap, "no action object"); return -1; }
    if (!Rd(P + 0x30, X) || !X || !Rd(X + 0x88, A) || !A || !Rd(X + 0x90, RP) || !RP || !Rd(X + 0x98, n) || !n || n > 2048) {
        snprintf(desc, cap, "descriptor %llX unreadable (n %u)", (unsigned long long)X, n); return -1;
    }
    std::vector<uint64_t> rp(n);
    if (!Copy(rp.data(), RP, 8u * n)) { snprintf(desc, cap, "row pointers unreadable"); return -1; }
    uint64_t stride = 0, r0 = 0;
    if (Rd(A + 0x20, r0) && r0 == rp[0]) {
        if (n == 1) stride = 0xF0;
        else for (uint64_t sd = 8; sd <= 0x800 && !stride; sd += 8) { uint64_t r1 = 0; if (Rd(A + sd + 0x20, r1) && r1 == rp[1]) stride = sd; }
    }
    if (!stride) { snprintf(desc, cap, "action objects do not match the row pointers"); return -1; }
    std::vector<SdhAction> acts(n);
    std::vector<std::vector<uint8_t>> rows(n);
    for (int k = 0; k < n; ++k) {
        const uint64_t o = A + (uint64_t)k * stride; uint8_t row[SDH_ROW]; uint64_t rk = 0, h = 0; uint16_t fc[2] = {0, 0};
        if (!Rd(o + 0x20, rk) || rk != rp[k] || !Copy(row, rp[k], SDH_ROW)) { snprintf(desc, cap, "action %d unreadable", k); return -1; }
        SdhAction& a = acts[k];
        a.id = SdhU16(row, 0xC); a.next = SdhU16(row, 0xE0);
        for (int e = 0; e < SDH_EVENTS; ++e) { a.ev[e] = SdhU16(row, 0x40 + 6 * e); a.evFrame[e] = SdhU16(row, 0x42 + 6 * e); }
        Rd(o + 0x40, h); Copy(fc, o + 0x48, 4);
        const int cnt = fc[1] > SDH_MAXROWS ? SDH_MAXROWS : fc[1];
        if (h) rows[k].resize((size_t)cnt * SDH_HB);
        for (int i = 0; i < cnt && h; ++i) {
            uint64_t q = 0;
            if (!Rd(h + 8u * (uint64_t)(fc[0] + i), q) || !q || !Copy(rows[k].data() + (size_t)i * SDH_HB, q, SDH_HB)) { snprintf(desc, cap, "action %X hitbox row %d unreadable", a.id, i); return -1; }
            ++a.nhb;
        }
        a.hb = rows[k].empty() ? nullptr : rows[k].data();
    }
    if (g_sdhDumpAll) {  // TASK #137616: one line per action: id, finish link, damaging timed bursts, first start / last end, untimed, events
        for (int k = 0; k < n; ++k) {
            const SdhAction& a = acts[k]; int ut = 0, w = 0; uint16_t le = 0;
            const int b = SdhActionBursts(a, &ut, &w, &le);
            char ev[160]; int o = 0; ev[0] = 0;
            for (int e = 0; e < SDH_EVENTS && o < 150; ++e) if (a.ev[e] && a.ev[e] != 0xFFFF) o += snprintf(ev + o, sizeof ev - o, " %u@f%u", a.ev[e], a.evFrame[e]);
            Log("FastSummon file chr %llX action[%d] %X -> %X: rows %d, bursts %d (first f%u, last ends f%u), untimed %d, events%s%s", (unsigned long long)seal, k,
                a.id, a.next, a.nhb, b, b ? SdhActionFirstStart(a) : 0, le, ut, ev, a.id == (uint16_t)curId ? " <- current" : "");
            // TASK #146620 (human #146616/#146622, Doji 5129B: data window C53 f356..366, live seal hit ~f156..166, action left at f315):
            // the raw hitbox rows and the frame words of the current action's row, to prove which frame base the game tests them against.
            if (a.id == (uint16_t)curId) {
                uint8_t ar[SDH_ROW];
                if (Copy(ar, rp[k], SDH_ROW))
                    Log("SealRowDump core %X act %X row words +24=%d +26=%d +E8=%d +EA=%d +EC=%d (move end, <0 = clip end; notes/move-end-146620.md) +EE=%d +100=%d +102=%d", sid, a.id, (int16_t)SdhU16(ar, 0x24),
                        (int16_t)SdhU16(ar, 0x26), (int16_t)SdhU16(ar, 0xE8), (int16_t)SdhU16(ar, 0xEA), (int16_t)SdhU16(ar, 0xEC), (int16_t)SdhU16(ar, 0xEE), (int16_t)SdhU16(ar, 0x100), (int16_t)SdhU16(ar, 0x102));
                for (int i = 0; i < a.nhb; ++i) {
                    const uint8_t* r = a.hb + (size_t)i * SDH_HB;
                    Log("SealRowDump core %X act %X hitbox %d: start %u end %u len %u power %u element %u group %u", sid, a.id, i, SdhU16(r, 8), SdhU16(r, 0xA),
                        SdhU16(r, 0xC), SdhU16(r, 0x10), SdhU16(r, 0x12), r[0xA5]);
                }
            }
        }
    }
    g_sdhKindN = 0;  // TASK #137616: can this action hit (damaging row timed / untimed, or a spawn event 20000+)
    for (int k = 0; k < n && g_sdhKindN < 64; ++k) {
        int ut = 0, w = 0; uint16_t le = 0; bool sp = false;
        const int b = SdhActionBursts(acts[k], &ut, &w, &le);
        for (int e = 0; e < SDH_EVENTS; ++e) sp |= acts[k].ev[e] >= 20000 && acts[k].ev[e] != 0xFFFF;
        g_sdhKindEnd[g_sdhKindN] = (uint16_t)(b > 0 && !ut && !sp && le > 0 ? le : SC_FAST_NO_END);  // TASK #138533
        g_sdhKindId[g_sdhKindN] = acts[k].id; g_sdhKind[g_sdhKindN++] = (uint8_t)(b || ut || sp ? SC_FAST_ACT_HIT : SC_FAST_ACT_NOHIT);
    }
    // TASK #141728: spawned objects (sub-table 7, 336-byte rows) and components (sub-table 8, 80-byte rows) of the same descriptor, the
    // pointer-array + u16 count form Nioh3Training auto_moves_game.h AmLoadImg reads (X +0x1A0 / +0x1A8, +0x1B0 / +0x1B8, found live on
    // Yamagata 2026-11-20). Each array must be contiguous at its record size; anything else leaves the objects out (every spawn may hit).
    {
        uint64_t a7 = 0, a8 = 0; uint16_t c7 = 0, c8 = 0; bool ok = false;
        std::vector<uint8_t> o7, o8;
        if (Rd(X + 0x1A0, a7) && a7 && Rd(X + 0x1A8, c7) && c7 && c7 <= 4096 && Rd(X + 0x1B0, a8) && Rd(X + 0x1B8, c8) && c8 <= 8192 && (!c8 || a8)) {
            o7.resize((size_t)c7 * SDH_OBJ); o8.resize((size_t)c8 * SDH_OBJC); ok = true;
            uint64_t b7 = 0, b8 = 0;
            for (int i = 0; ok && i < c7; ++i) { uint64_t q = 0; ok = Rd(a7 + 8u * (uint64_t)i, q) && q && (i ? q == b7 + (uint64_t)i * SDH_OBJ : (b7 = q, true)) && Copy(o7.data() + (size_t)i * SDH_OBJ, q, SDH_OBJ); }
            for (int i = 0; ok && i < c8; ++i) { uint64_t q = 0; ok = Rd(a8 + 8u * (uint64_t)i, q) && q && (i ? q == b8 + (uint64_t)i * SDH_OBJC : (b8 = q, true)) && Copy(o8.data() + (size_t)i * SDH_OBJC, q, SDH_OBJC); }
        }
        if (ok) { std::vector<uint8_t> memo(c7, 0); SdhMarkSpawnHits(acts.data(), (int)n, o7.data(), c7, c8 ? o8.data() : nullptr, c8, memo.data()); }
        else if (c7) {
            static uint64_t objLogX = 0;
            if (objLogX != X) { objLogX = X; Log("SealHitsData file %llX: spawned objects unreadable (%u objects, %u components) - every spawn counts as a hit source", (unsigned long long)X, c7, c8); }
        }
    }
    {   // TASK #146322: per action of this file (the seal's own, not chained): can it hit, its last source frame, untimed rows, finish link
        SdhLiveTab lt; std::vector<SdhAction> one(acts);
        for (int k = 0; k < n && lt.n < SDH_LT_MAX; ++k) {
            const uint16_t nx = one[k].next; one[k].next = 0xFFFF;
            const SdhResult s1 = SdhCount(one.data(), (int)n, acts[k].id); one[k].next = nx;
            const int i = lt.n++;
            lt.id[i] = acts[k].id; lt.next[i] = acts[k].next; lt.hit[i] = s1.srcIdx == 0; lt.srcEnd[i] = s1.srcEnd; lt.untimed[i] = s1.srcUntimed;
            lt.rowEnd[i] = acts[k].id != SDH_IDLE_ACT ? SdhActionLastRowEnd(acts[k]) : 0;  // TASK #148301
            if (lt.rowEnd[i] > lt.srcEnd[i]) Log("SealLiveTab file %llX act %X: last hitbox row ends f%u, damaging sources f%u", (unsigned long long)X, acts[k].id, lt.rowEnd[i], lt.srcEnd[i]);
        }
        g_sdhLive = lt;
    }
    const SdhResult r = SdhCount(acts.data(), (int)n, (uint16_t)curId);
    g_sdhLastRead = r; g_sdhLastReadOk = r.chain > 0;  // TASK #135803
    char d[200]; SdhDescribe(r, d, sizeof d);
    snprintf(desc, cap, "bound in %X, file %llX %u actions: %s", curId, (unsigned long long)X, n, d);
    (void)sid;
    return r.certain() ? r.bursts : 0;
}
std::atomic<int> g_sehMode{0};
uint64_t g_sehKid[8] = {};
double g_sehKidT[8] = {};
struct PressHitSource { uint64_t actor; double at; };
std::vector<PressHitSource> g_pressHitSources;
double g_hitSourceSnapshot = -100;
struct RetiredFormSeal { uint64_t actor, root; uint32_t key; };
std::vector<RetiredFormSeal> g_retiredFormSeals;
bool FormSealExited(uint64_t actor) {
    if (!actor) return false;
    for (auto it=g_retiredFormSeals.begin();it!=g_retiredFormSeals.end();) {
        uint32_t key=0; uint64_t root=0;
        const int present=FormHideSealPresent(ActorTableGlobal(),it->actor);
        const bool reused=(Rd(it->actor,key) && key!=it->key) || (Rd(it->actor+0x20,root) && root!=it->root);
        if (present==0 || reused) it=g_retiredFormSeals.erase(it);
        else { if(it->actor==actor)return true; ++it; }
    }
    return false;
}
void RetireFormSeals(uint64_t seal) {
    std::vector<uint64_t> actors{seal};
    if(g_hitSourceSnapshot==g_pressSnap.t) for(const auto& entry:g_pressHitSources) actors.push_back(entry.actor);
    for(uint64_t actor:actors) {
        if(!actor || actor==FkPlayer() || FormSealExited(actor))continue;
        uint32_t key=0;uint64_t root=0;
        if(Rd(actor,key)&&Rd(actor+0x20,root))g_retiredFormSeals.push_back({actor,root,key});
    }
}
uint64_t PressPrimarySeal(double* at) {
    if (g_hitSourceSnapshot != g_pressSnap.t || g_pressSnap.t <= 0) return 0;
    const uint32_t wanted = g_pickT.load() >= g_pressSnap.t - 1.5 ? g_pickCore.load() : 0;
    const PressHitSource* first = nullptr;
    for (const auto& entry : g_pressHitSources) {
        if (entry.at < g_pressSnap.t || AliveAtPress(entry.actor) || FormSealExited(entry.actor)) continue;
        if (!first) first = &entry;
        uint32_t key = 0;
        if (wanted && Rd(entry.actor, key) && (key >> 4) == wanted) { *at = entry.at; return entry.actor; }
    }
    // GH #127: a pressed core read from the equipped Yang slots (game tables) is certain: no blind first-spawn fallback then (that is how
    // an unrelated actor near the player became the form). A core only learned from an earlier use may be stale (new equip): keep the fallback.
    if (wanted && g_equippedReady.load()) return 0;
    if (first) { *at = first->at; return first->actor; }
    return 0;
}
void SealEndOnHitNoteSpawn(uint64_t chr) {  // 65A8A8 spawn path (FormKeySealNote), any chr near the player
    if (!chr) return;  // human #60327: natural mode counts bursts too
    if (g_hitSourceSnapshot != g_pressSnap.t) {
        g_pressHitSources.clear(); g_hitSourceSnapshot = g_pressSnap.t;
    }
    if (g_pressSnap.t > 0 && Now() >= g_pressSnap.t) {
        auto found = std::find_if(g_pressHitSources.begin(), g_pressHitSources.end(),
            [chr](const PressHitSource& s) { return s.actor == chr; });
        if (found == g_pressHitSources.end()) {
            g_retiredFormSeals.erase(std::remove_if(g_retiredFormSeals.begin(),g_retiredFormSeals.end(),
                [chr](const RetiredFormSeal& r){return r.actor==chr;}),g_retiredFormSeals.end());
            PressGhostForget(chr); g_pressHitSources.push_back({chr, Now()}); }
    }
    static int n = 0;
    // pc2 #57781: a chr address the game reuses (LEFT's helper EE49E, from the 6th form on) gets its time refreshed; a stale time made
    // the burst test skip its colliders, so burst 1 (28 colliders) was never counted and the ghost exit never fired
    for (int i = 0; i < 8; ++i) if (g_sehKid[i] == chr) { g_sehKidT[i] = Now(); return; }
    g_sehKid[n % 8] = chr; g_sehKidT[n % 8] = Now(); ++n;
}
// human #61056 (pc live read #61061): [Spirit] SealHitAtkOnly=1 (default) - only ATTACK colliders count as a hit: pool objects with an attack
// data pointer [o+B0] != 0. The bottom core 56359 keeps 5 body colliders ([o+B0]=0, [o+1E8]=-1) alive from the bind to its despawn (4.06 s),
// so its burst never closed and the form ran into the idle pose; its real hits are one extra collider at 0.64 / 0.97 / 1.69 s. Counts learned
// with the old rule are kept apart: [SealHitsA] / [SealLastHitA] are learned fresh (first use of each core plays in full once).
std::atomic<int> g_sehAtk{1};
// #82127: old aggregate/appearance counts must never seed the corrected observer.
// regression #143031: version 5 since 7fd8d140 counts projectile/effect hits via the owner chain; counts learned in v4 missed them, so
// they are too low and learn only lowers them (a form would end mid-attack). Version 4 sections are left unread; each core relearns once.
const wchar_t* SecHits() { return g_sehAtk.load() > 0 ? L"SealHitsA5" : L"SealHits5"; }
// per-core learned ints: key = the core id in hex, in the mod ini section `sec`
int CoreIniGet(const wchar_t* sec, uint32_t id, int def) {
    wchar_t k[16]; swprintf_s(k, L"%X", id);
    return (int)GetPrivateProfileIntW(sec, k, def, IniPath());
}
void CoreIniSet(const wchar_t* sec, uint32_t id, int v) {
    wchar_t k[16], w[16]; swprintf_s(k, L"%X", id); swprintf_s(w, L"%d", v);
    WritePrivateProfileStringW(sec, k, w, IniPath());
}
// TASK #142009: lowest burst count of COMPLETE forms (idle edge / own despawn) only; caps the tail-watch raise (SdhTailRaise).
const wchar_t* SecHitsFull() { return g_sehAtk.load() > 0 ? L"SealHitsFullA5" : L"SealHitsFull5"; }
int SealFullMinFor(uint32_t id) { return CoreIniGet(SecHitsFull(), id, 0); }
void SealFullMinNote(uint32_t id, int bursts, const char* why) {
    if (!id) return;
    const int was = SealFullMinFor(id), v0 = SdhFullMinNote(was, bursts);
    if (!v0) return;
    CoreIniSet(SecHitsFull(), id, v0);
    Log("SealEndOnHit learn core %X: complete-form minimum %d hit bursts (was %d) -> [%ls] (%s)", id, v0, was, SecHitsFull(), why);
}
// TASK #142146: highest complete count ([SealHitsFullMax*]); with [SealHitsFull*] it tells a constant core from a variable one (SdhCountAgreed).
const wchar_t* SecHitsFullMax() { return g_sehAtk.load() > 0 ? L"SealHitsFullMaxA5" : L"SealHitsFullMax5"; }
int SealFullMaxFor(uint32_t id) { return CoreIniGet(SecHitsFullMax(), id, 0); }
void SealFullMaxNote(uint32_t id, int bursts, const char* why) {
    if (!id) return;
    const int was = SealFullMaxFor(id), v0 = SdhFullMaxNote(was, bursts);
    if (!v0) return;
    CoreIniSet(SecHitsFullMax(), id, v0);
    Log("SealEndOnHit learn core %X: complete-form maximum %d hit bursts (was %d) -> [%ls] (%s)", id, v0, was, SecHitsFullMax(), why);
}
// TASK #142184: lowest complete count from ALL complete sources (idle edge, own despawn, tail up to the despawn), the pair of
// [SealHitsFullMax*] for SdhCountAgreed. [SealHitsFull*] (idle edge / own despawn only) stays the cap of the tail raise.
const wchar_t* SecHitsFullLow() { return g_sehAtk.load() > 0 ? L"SealHitsFullLowA5" : L"SealHitsFullLow5"; }
int SealFullLowFor(uint32_t id) { return CoreIniGet(SecHitsFullLow(), id, 0); }
void SealFullLowNote(uint32_t id, int bursts, const char* why) {
    if (!id) return;
    const int was = SealFullLowFor(id), v0 = SdhFullMinNote(was, bursts);
    if (!v0) return;
    CoreIniSet(SecHitsFullLow(), id, v0);
    Log("SealEndOnHit learn core %X: complete-form lowest %d hit bursts (was %d) -> [%ls] (%s)", id, v0, was, SecHitsFullLow(), why);
}
int SealHitsFor(uint32_t id) { return CoreIniGet(SecHits(), id, 0); }
// #108189: who owned the core's LAST burst in a natural (unfired) form: 1 = only helper actors, 0 = the seal took part, -1 = not learned.
// SealExitOnHelperMs fires only for 1, so a core is played in full once, and a core whose count is merely unknown is never cut.
const wchar_t* SecHelperLast() { return g_sehAtk.load() > 0 ? L"SealHelperLastA5" : L"SealHelperLast5"; }
int SealHelperLastFor(uint32_t id) { return CoreIniGet(SecHelperLast(), id, -1); }
// #108262: the flag is read from the ini once per form at seal bind (like SealHitsFor) and kept here; the per-tick check reads the cache.
// Packed (core id << 8) | (flag + 1); 0 = empty. SealHelperLastLearn updates it so a flag learned this form is seen without a re-read.
std::atomic<uint64_t> g_helperLastCache{0};
int SealHelperLastBind(uint32_t id) {
    const int v = SealHelperLastFor(id);
    g_helperLastCache.store(((uint64_t)id << 8) | (uint64_t)(v + 1));
    return v;
}
int SealHelperLastCached(uint32_t id) {
    const uint64_t c = g_helperLastCache.load();
    return c && (uint32_t)(c >> 8) == id ? (int)(c & 0xFF) - 1 : SealHelperLastBind(id);
}
void SealHelperLastLearn(uint32_t id, int owner, const char* why) {  // owner: 1 helper only, 2 seal took part (0 = no burst, nothing learned)
    if (!id || !owner) return;
    const int v = owner == 1 ? 1 : 0, had = SealHelperLastFor(id);
    g_helperLastCache.store(((uint64_t)id << 8) | (uint64_t)(v + 1));
    if (had == v) return;
    CoreIniSet(SecHelperLast(), id, v);
    Log("SealEndOnHit learn core %X: last burst owned by %s (was %d) -> [%ls] (%s)", id, v ? "a helper only" : "the seal", had, SecHelperLast(), why);
}
// TASK #146170 (human #146168, #145059 "people de transform after throwing the final hitbox whatever it is", projectile may stay active):
// how many distinct thrown helpers (actors the yokai's attack spawns after the form began) open hit bursts in one complete form. Kasha 78A8D
// throws one cart that then hits 4 times on its own (owner order HHHH, one actor); the hit-count guard of TASK #140119 held the form until the
// cart's 4th hit (5.76 s). Once every helper the form throws is out, the form has thrown its final hitbox: the helper exit may fire.
// 0 = not learned (the count guard decides, as before). Learned only from a form that saw the core's whole hit count.
const wchar_t* SecHelperSpawns() { return g_sehAtk.load() > 0 ? L"SealHelperSpawnsA5" : L"SealHelperSpawns5"; }
int SealHelperSpawnsFor(uint32_t id) { return CoreIniGet(SecHelperSpawns(), id, 0); }
void SealHelperSpawnsLearn(uint32_t id, int helpers, const char* order, const char* why) {
    if (!id || helpers <= 0 || !order || !*order || strchr(order, 'S')) return;  // only a form whose every burst came from helpers alone
    const int had = SealHelperSpawnsFor(id);
    if (helpers <= had) return;  // keep the largest: waiting for one helper too many is the safe side
    CoreIniSet(SecHelperSpawns(), id, helpers);
    Log("SealEndOnHit learn core %X: %d thrown helper(s) open its hit bursts (was %d, owner order %s) -> [%ls] (%s)", id, helpers, had, order, SecHelperSpawns(), why);
}
// pc #57269 (human #57262): [Spirit] SealExitFx=1 - exit transition instead of the sped-up tail: at the last-hit close the dark appear
// effects the seal yokai shows when it first spawns (Ibaraki 5129B spawn hit: 63056 63047 6304A 6304D 63050 63053 6307E 63027, from its motion
// timeline 2C72D0 -> 2C6CE0 -> EffectCreate 4CE90C) are spawned on the player through the same wrapper 2C6CE0 the way the Ki pulse 844313 does
// it (P = 0x58 block from 48E97C: +0 bone id, +10 offset, +20 rotation, +30 scale; rcx = effect manager [45B9E38], [rsp+20] = owner chr),
// then after SealExitFxMs the seal is despawned (681E9C) under it and the player restored inside. SealExitFxId = comma list (hex),
// SealExitFxBone = attach bone id (default 0), SealExitFxOwner 0 = player, 1 = seal. SealSpeed still applies; the tail speedup is skipped.
std::atomic<int> g_sxfOn{0};
uint32_t g_sxfIds[12] = {};
int g_sxfN = 0, g_sxfBone = 0, g_sxfOwner = 0, g_sxfMs = 150;
void SealExitFxLoad() {
    g_sxfOn.store(IniInt(L"Spirit", L"SealExitFx", 0));
    wchar_t b[256] = {};
    GetPrivateProfileStringW(L"Spirit", L"SealExitFxId", L"63056,63047,6304A,6304D,63050,63053,6307E,63027", b, 256, IniPath());
    g_sxfN = 0;
    for (wchar_t* q = b; *q && g_sxfN < 12;) {
        while (*q == L',' || *q == L' ') ++q;
        if (!*q) break;
        wchar_t* e = nullptr;
        const unsigned long v = wcstoul(q, &e, 16);
        if (e == q) break;
        if (v) g_sxfIds[g_sxfN++] = (uint32_t)v;
        q = e;
    }
    g_sxfBone = IniInt(L"Spirit", L"SealExitFxBone", 0);
    g_sxfOwner = IniInt(L"Spirit", L"SealExitFxOwner", 0);
    g_sxfMs = IniInt(L"Spirit", L"SealExitFxMs", 150);
    GetPrivateProfileStringW(L"Spirit", L"SealExitFxCore", L"all", b, 256, IniPath());
    g_sxcAll = _wcsnicmp(b, L"all", 3) == 0;
    g_sxcN = 0;
    for (wchar_t* q = b; *q && g_sxcN < 8;) {
        while (*q == L',' || *q == L' ') ++q;
        if (!*q) break;
        wchar_t* e = nullptr;
        const unsigned long v = wcstoul(q, &e, 16);
        if (e == q) break;
        if (v) g_sxcCore[g_sxcN++] = (uint32_t)v;
        q = e;
    }
    g_ghostFadeMs = IniInt(L"Spirit", L"SealGhostFadeMs", 250);  // human #58173: the yokai fades out in the exit smoke
    g_formMaxSec.store(IniInt(L"Spirit", L"FormMaxSec", 25));
    g_formNeedUseMs.store(IniInt(L"Spirit", L"FormNeedUseMs", 2200)); g_formHelperMs.store(IniInt(L"Spirit", L"FormHelperMs", 1500)); g_noSpawnEndMs.store(IniInt(L"Spirit", L"SealNoSpawnEndMs", 400)); g_formPreload.store(IniInt(L"Spirit", L"FormPreloadCores", 1));  // #136368
    g_orbSpawnMs.store(IniInt(L"Spirit", L"SealOrbSpawnMs", 1800));
    g_formNeedSealActMs.store(IniInt(L"Spirit", L"FormNeedSealActMs", 0)); g_fs0FreshSec.store(IniInt(L"Spirit", L"FormCaptureFreshMs", 1000) / 1000.0); g_sealEndMinMs.store(IniInt(L"Spirit", L"SealEndMinMs", 700)); g_sealCancelEndMs.store(IniInt(L"Spirit", L"SealCancelEndMs", 600));
}
int SealExitFxSpawn(uint64_t owner) {  // game thread; returns effects created
    static int bytesOk = -1;
    if (bytesOk < 0) {
        static const uint8_t w1[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x40};
        static const uint8_t w2[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x83, 0x21, 0x00, 0x48, 0x8B};
        uint8_t b1[sizeof(w1)] = {}, b2[sizeof(w2)] = {};
        bytesOk = Copy(b1, GameAt(Grva(kFxSpawnFn)), sizeof(b1)) && !memcmp(b1, w1, sizeof(w1)) && Copy(b2, GameAt(Grva(kFxParamInitFn)), sizeof(b2)) && !memcmp(b2, w2, sizeof(w2));
        if (!bytesOk) { Log("SealExitFx: 2C6CE0/48E97C bytes not found in this update - off"); PSkip_Off("BossRematch", "SealExitFx", "SealExitFx"); }  // #163749
    }
    if (!bytesOk || !owner) return 0;
    uint64_t mgr = 0;
    if (!Rd(GameAt(Grva(kFxMgrGlobal)), mgr) || !mgr) return 0;
    int made = 0;
    for (int i = 0; i < g_sxfN; ++i) {
        alignas(16) uint8_t P[0x60] = {};
        alignas(16) uint8_t out[0x20] = {};
        __try {
            ((void (*)(void*))(GameAt(Grva(kFxParamInitFn))))(P);
            *(int32_t*)P = g_sxfBone;
            ((void* (*)(uint64_t, void*, uint32_t, void*, uint64_t, uint64_t))(GameAt(Grva(kFxSpawnFn))))(mgr, out, g_sxfIds[i], P, owner, 0);
            ++made;
        } __except (EXCEPTION_EXECUTE_HANDLER) { Log("SealExitFx: effect %X faulted", g_sxfIds[i]); }
    }
    return made;
}
// pc2 #57781 (human #57731): [Spirit] SealExitReplay=1 - a SealExitFxCore core (LEFT 5129B) ends its ghost exit with the same big black
// fog its transform starts with. That fog is not one of the seal's own appear effects on a player bone (#4297/#57334: those look like
// sparks on the feet): the landing object of the seal orb places effect 62557 in WORLD space (2A06B4 -> 29EF38 -> EffectCreate 4CE90C with
// r9 = a 4x4 world matrix and no P block), plus the seal's appear effects once the yokai spawns. So every EffectCreate of the form's start
// (press .. seal bind + SealExitReplayTailMs, at most SealExitReplayMaxMs) is recorded with its exact arguments: world-matrix calls keep the
// matrix (moved by how far the player is from where they stood then), bone-attached calls keep their P block and get their owner remapped
// (player -> player, the seal -> the seal, anything else -> skipped). At the ghost exit they are replayed with the same spacing.
// SealExitReplayBone=0 (default, pc #57943): only the world-space fx (62557 big smoke, one-shot) are replayed - the bone-attached ones
// loop on the player and never end. SealExitReplaySkip = hex ids never recorded (default 3E8, the per-hit spark), SealExitReplayIds = if set, only these ids are recorded.
struct FxRec { double t; uint32_t id; uint8_t world; uint64_t d, owner, a7; float pl[4]; alignas(16) uint8_t blk[0x60]; uint64_t replayTarget = 0; };
constexpr int kFxRecMax = 24;
FxRec g_fxRec[kFxRecMax];
int g_fxRecN = 0;
SRWLOCK g_fxRecLock = SRWLOCK_INIT;
std::atomic<int> g_fxrOn{0};
std::atomic<double> g_fxrT0{0}, g_fxrUntil{0};
int g_fxrTailMs = 300, g_fxrMaxMs = 2500;
uint32_t g_fxrSkip[12] = {0x3E8}, g_fxrOnly[12] = {};
int g_fxrSkipN = 1, g_fxrOnlyN = 0;
int g_fxrBone = 0;
// human #58053: SealExitSmokeCenter=1 puts the big smoke (SealExitSmokeCenterIds, default 62557) on the player's x/z at the form start and
// at the exit; SealExitRevealMs = how long after the exit smoke the player shows up (like the start: smoke first, then the yokai).
int g_fxrCenter = 1;
std::atomic<int> g_revealMs{200};  // human #58117: atomics, the Soul core tuning menu page writes them live (UI thread)
// human #58081 debug: SealExitSmokeFwd = units in front of the player (along the smoke matrix z row) for the centred smoke, start + exit;
// SealExitSmokeRepeatMs > 0 = the exit smoke is spawned once more that long after the first (looks ~2x longer).
// human #58117: SealExitSmokeSide = units to the side (perpendicular to that z row, (fz,-fx)); all three live from the Soul core tuning page.
std::atomic<float> g_fxrFwd{0.f}, g_fxrSide{0.f}; std::atomic<int> g_fxrRepeatMs{0};
void FxFwd(float* m, float px, float pz) {
    const float fx = m[8], fz = m[10], l = sqrtf(fx * fx + fz * fz), fw = g_fxrFwd.load(), sd = g_fxrSide.load();
    m[12] = px; m[14] = pz;
    if ((fw != 0.f || sd != 0.f) && l > 1e-3f && std::isfinite(l)) { m[12] += (fx * fw + fz * sd) / l; m[14] += (fz * fw - fx * sd) / l; }
}
uint32_t g_fxrCtr[12] = {};
int g_fxrCtrN = 0;
bool FxCenterId(uint32_t id) { for (int i = 0; i < g_fxrCtrN; ++i) if (g_fxrCtr[i] == id) return g_fxrCenter > 0; return false; }
FxRec g_coverTpl = {};  // human #58146: the last game-made big smoke (under g_fxRecLock)
bool g_coverTplOk = false;
// human #61152: one global template made the next core's exit smoke the size of the last big one (LEFT big yokai -> bottom core got the
// big smoke). Each core keeps its own: the game smoke seen since this form's press is bound to the core at SealEndOnHit bind; the exit
// fallback only uses the smoke of the same core (none recorded for it -> no template smoke, as on a fresh session).
double g_coverTplT = 0;  // under g_fxRecLock
struct CoreTpl { uint32_t sid; FxRec r; };
CoreTpl g_coreTpl[16]; int g_coreTplN = 0;  // under g_fxRecLock
std::atomic<uint32_t> g_formSid{0};
// human #61200: the START smoke (at the press, core not known yet) also used the one global template -> bottom core after LEFT got the big
// smoke. Keep one template per d-pad slot (1 LEFT, 2 DOWN), filled at bind from this form's own game smoke; empty -> the game's own smoke.
FxRec g_slotTpl[3]; bool g_slotTplOk[3] = {};  // under g_fxRecLock
void CoreTplBind(uint32_t sid, double press) {
    g_formSid.store(sid);
    AcquireSRWLockExclusive(&g_fxRecLock);
    if (g_coverTplOk && g_coverTplT >= press - 0.5) {
        int i = 0;
        while (i < g_coreTplN && g_coreTpl[i].sid != sid) ++i;
        if (i == g_coreTplN) i = g_coreTplN < 16 ? g_coreTplN++ : 15;
        g_coreTpl[i].sid = sid; g_coreTpl[i].r = g_coverTpl;
        const int sl = g_pressSlot.load();
        if (sl >= 1 && sl <= 2) { g_slotTpl[sl] = g_coverTpl; g_slotTplOk[sl] = true; }
    }
    ReleaseSRWLockExclusive(&g_fxRecLock);
}
std::atomic<int> g_frz[2] = {}; int g_frzMs = 600;
FxRec g_frzRec[2]; bool g_frzOk[2] = {}; double g_frzNext[2] = {};  // game thread
std::atomic<int> g_coverMade{0};  // our cover smoke is up for the press at g_coverT
// the template moved onto the player (height over the player kept, x/z = player + SealExitSmokeFwd/Side)
bool CoverAt(FxRec& r, const float* p, uint32_t sid = 0) {
    AcquireSRWLockShared(&g_fxRecLock);
    bool ok = false;
    if (!sid) { ok = g_coverTplOk; if (ok) r = g_coverTpl; }
    else if (sid >= 0xFFFFFFF0u) { const int sl = (int)(sid - 0xFFFFFFF0u); ok = sl >= 1 && sl <= 2 && g_slotTplOk[sl]; if (ok) r = g_slotTpl[sl]; }
    else for (int i = 0; i < g_coreTplN && !ok; ++i) if (g_coreTpl[i].sid == sid) { ok = true; r = g_coreTpl[i].r; }
    ReleaseSRWLockShared(&g_fxRecLock);
    if (!ok) return false;
    float* m = (float*)r.blk;
    m[13] = p[1] + (m[13] - r.pl[1]);
    FxFwd(m, p[0], p[2]);
    memcpy(r.pl, p, sizeof(r.pl));
    r.owner = 0; r.a7 = 0; r.d = 0;  // replayed world smoke: owner 0 (pc2 #58074)
    return true;
}
thread_local bool t_fxReplaying = false;
thread_local bool t_coldCover = false;  // native first-use smoke: observe, but never learn the player's scale as a core template
struct FxPlay { double at; FxRec r; };
FxPlay g_fxPlay[kFxRecMax];
int g_fxPlayN = 0;  // game thread only
int HexList(const wchar_t* key, const wchar_t* def, uint32_t* out, int cap) {
    wchar_t b[256] = {};
    GetPrivateProfileStringW(L"Spirit", key, def, b, 256, IniPath());
    int n = 0;
    for (wchar_t* q = b; *q && n < cap;) {
        while (*q == L',' || *q == L' ') ++q;
        if (!*q) break;
        wchar_t* e = nullptr;
        const unsigned long v = wcstoul(q, &e, 16);
        if (e == q) break;
        if (v) out[n++] = (uint32_t)v;
        q = e;
    }
    return n;
}
std::atomic<int> g_cameraFollowVertical{1};
std::atomic<int> g_cameraOnYokai{1};
std::atomic<float> g_cameraSizeMax{3.f};
void SealExitReplayLoad() {
    g_cameraFollowVertical.store(IniInt(L"SoulCore", L"CameraFollowVertical", 1) != 0);
    g_cameraOnYokai.store(IniInt(L"SoulCore", L"CameraOnYokai", 1) != 0);
    g_cameraSizeMax.store((std::clamp)(IniInt(L"SoulCore", L"CameraSizeMaxPct", 300), 100, 600) / 100.f);
    g_fxrOn.store(IniInt(L"Spirit", L"SealExitReplay", 1));
    g_fxrTailMs = IniInt(L"Spirit", L"SealExitReplayTailMs", 300);
    g_fxrMaxMs = IniInt(L"Spirit", L"SealExitReplayMaxMs", 2500);
    g_fxrSkipN = HexList(L"SealExitReplaySkip", L"3E8", g_fxrSkip, 12);
    g_fxrOnlyN = HexList(L"SealExitReplayIds", L"", g_fxrOnly, 12);
    g_fxrBone = IniInt(L"Spirit", L"SealExitReplayBone", 0);
    g_fxrCenter = IniInt(L"Spirit", L"SealExitSmokeCenter", 1);
    g_fxrCtrN = HexList(L"SealExitSmokeCenterIds", L"62557", g_fxrCtr, 12);
    g_revealMs = IniInt(L"Spirit", L"SealExitRevealMs", 100);  // human #60522 200->100
    g_fxrFwd = (float)IniInt(L"Spirit", L"SealExitSmokeFwd", 100);  // human #58200: 100 = the cloud's visual centre on the player
    g_fxrSide = (float)IniInt(L"Spirit", L"SealExitSmokeSide", 0);  // human #58117
    g_fxrRepeatMs = IniInt(L"Spirit", L"SealExitSmokeRepeatMs", 0);
    g_coverOn = IniInt(L"Spirit", L"SealCoverSmoke", 1);  // human #58146
    g_sealShowMs = IniInt(L"Spirit", L"SealShowMs", 400);  // human #58205: after the player's fade-out
    g_plOutAtMs = IniInt(L"Spirit", L"SealPlayerOutAtMs", 150);
    g_plOutMs = IniInt(L"Spirit", L"SealPlayerOutMs", 250);
    g_showFadeMs = IniInt(L"Spirit", L"SealShowFadeMs", 250);
    g_ghostHideMs = IniInt(L"Spirit", L"SealExitYokaiHideMs", 0);
    g_exitSmokeAtMs = IniInt(L"Spirit", L"SealExitSmokeAtMs", 1450);  // human #58173
    g_exitLeadMs = IniInt(L"Spirit", L"SealExitLeadMs", 600);  // human #60302
    g_lastHitGraceMs = IniInt(L"Spirit", L"SealLastHitGraceMs", 50);  // human #60327, #60522 150->50
    const int lastHitMs = IniInt(L"Spirit", L"SealExitAtLastHitMs", 0);
    g_exitAtLastHitMs = lastHitMs == -9999 ? -9999 : (std::clamp)(lastHitMs, -500, 1000);
    { const int h = IniInt(L"Spirit", L"SealExitOnHelperMs", 0); g_exitOnHelperMs = h < 0 ? -1 : (std::min)(h, 5000); }
    g_exitEndPct = (std::clamp)(IniInt(L"Spirit", L"SealExitEndPct", 100), 0, 100);  // TASK #135613
    { const int st = IniInt(L"Spirit", L"SealExitSettleMs", 200); g_exitSettleMs = st < 0 ? -1 : (std::min)(st, 3000); }  // TASK #135803
    g_exitZero = IniInt(L"Spirit", L"SealExitZero", 1) > 0 ? 1 : 0;  // TASK #141441
    { const int a = IniInt(L"Spirit", L"SealExitAfterShotMs", 0); g_exitAfterShotMs = a < 0 ? -1 : (std::min)(a, 3000); }  // TASK #136113
    g_plFadeMs = IniInt(L"Spirit", L"SealPlayerFadeMs", 250);
    g_frzMs = IniInt(L"Spirit", L"SmokeFreezeMs", 600);
    if (g_frzMs < 100) g_frzMs = 100;
}
// human #58481: EffectCreate's own early-out: if ([g_fxTbl]+30 lookup(id))->flags & 0x800000 the game writes *out = 0 and spawns nothing.
// Resolved from the EffectCreate body (bytes checked; off if the update changed them). Muted entries are unmuted by the tick ~80 ms later.
struct FxMuteE { uint64_t e; double t; };
FxMuteE g_fxMute[16];
int g_fxMuteN = 0;
SRWLOCK g_fxMuteLock = SRWLOCK_INIT;
std::atomic<uint64_t> g_fxMuteAll{0};
std::atomic<LONG> g_fxMuteAllV{0};
std::atomic<double> g_fxMuteAllT{0};
bool FxMute(uint32_t id) {
    static int ok = -1;
    static uint64_t tblCell = 0, lookup = 0, allCell = 0;
    if (ok < 0) {
        ok = 0;
        const uint64_t f = Site("EffectCreate");
        // v2.02: +5D (44 39 2D disp32, 7B) / +94 (je +0x11). DLC2: +5C (39 3D disp32, 6B) / +91 (je +0x12).
        static const uint8_t w1[] = {0x8B, 0xD3, 0x48, 0x8B, 0x49, 0x30, 0xE8};
        static const uint8_t w2[] = {0x48, 0x85, 0xC0, 0x74};
        static const uint8_t w3[] = {0xF7, 0x40, 0x0C, 0x00, 0x00, 0x80, 0x00};
        for (uint32_t off2 : {0x94u, 0x91u}) {
            uint8_t b[0x40] = {};
            if (f && Copy(b, f + off2, sizeof(b)) && b[0] == 0x48 && b[1] == 0x8B && b[2] == 0x0D && !memcmp(b + 7, w1, sizeof(w1)) &&
                !memcmp(b + 18, w2, sizeof(w2)) && (b[22] == 0x11 || b[22] == 0x12) && !memcmp(b + 23, w3, sizeof(w3))) {
                int32_t r1 = 0, r2 = 0, r0 = 0;
                memcpy(&r1, b + 3, 4); memcpy(&r2, b + 14, 4);
                tblCell = f + off2 + 7 + r1; lookup = f + off2 + 18 + r2;
                uint8_t c[7] = {};
                if (Copy(c, f + 0x5D, 7) && c[0] == 0x44 && c[1] == 0x39 && c[2] == 0x2D) {
                    memcpy(&r0, c + 3, 4); allCell = f + 0x5D + 7 + r0; ok = 1;
                } else if (Copy(c, f + 0x5C, 6) && c[0] == 0x39 && c[1] == 0x3D) {
                    memcpy(&r0, c + 2, 4); allCell = f + 0x5C + 6 + r0; ok = 1;
                }
                break;
            }
        }
        Log("FormStyleFx: effect mute %s (table %llX lookup %llX)", ok ? "ready" : "bytes not found in this update - falls back to detach", tblCell - g_base, lookup - g_base);
        if (!ok) PSkip_Off("BossRematch", "FormStyleFx effect mute", "FormStyleFxHide");  // #163749
    }
    if (!ok) return false;
    uint64_t t = 0;
    if (!Rd(tblCell, t) || !t || !Rd(t + 0x30, t) || !t) return false;
    // d4608146 never muted: the retail game keeps this global at 1 (= skip the disabled check). Drop it to 0 for the same ~80 ms; the
    // tick puts the game's value back (only effects the data marks disabled are affected meanwhile).
    {
        const LONG prev = InterlockedExchange((volatile LONG*)allCell, 0);
        if (prev) { g_fxMuteAllV = prev; g_fxMuteAll = allCell; }
        g_fxMuteAllT = Now();
    }
    uint64_t e = 0;
    __try { e = ((uint64_t(*)(uint64_t, uint32_t))lookup)(t, id); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    if (!e) return false;
    volatile LONG* fl = (volatile LONG*)(e + 0xC);
    if (InterlockedOr(fl, 0x800000) & 0x800000) return true;  // already off (game or another of ours)
    AcquireSRWLockExclusive(&g_fxMuteLock);
    if (g_fxMuteN < 16) g_fxMute[g_fxMuteN++] = {e, Now()};
    else InterlockedAnd(fl, ~0x800000);
    ReleaseSRWLockExclusive(&g_fxMuteLock);
    return true;
}
void FxMuteTick() {  // game thread: give the effects back once this spawn is past
    const double now = Now();
    if (const uint64_t a = g_fxMuteAll.load(); a && now - g_fxMuteAllT.load() > 0.08) {
        InterlockedExchange((volatile LONG*)a, g_fxMuteAllV.load()); g_fxMuteAll.store(0);
    }
    if (!g_fxMuteN) return;
    AcquireSRWLockExclusive(&g_fxMuteLock);
    int k = 0;
    for (int i = 0; i < g_fxMuteN; ++i)
        if (now - g_fxMute[i].t > 0.08) InterlockedAnd((volatile LONG*)(g_fxMute[i].e + 0xC), ~0x800000);
        else g_fxMute[k++] = g_fxMute[i];
    g_fxMuteN = k;
    ReleaseSRWLockExclusive(&g_fxMuteLock);
}
// EffectCreate 4CE90C(mgr, out, id, r9 = world matrix | shared default, P block, owner, p7); any thread
bool ExitSmokeId(uint32_t id);
// TASK #137013 (human #137006): Fast summon has no smoke. While a Fast summon press is live (FastPress, 10 s), every smoke effect
// (the exit/cover smoke ids ExitSmokeId + SealExitFxId, no per-core list) on the player or on that press's yokai is not spawned (the
// game's own "effect disabled" flag, FxMute) or moved below the floor. Other effects (attacks) stay. [Spirit] FastSummonSmoke=1 keeps it.
// TASK #141218: effects attached to the player (the arm effect of the summon gesture) always stay; only seal / yokai / unowned smoke goes.
bool FxMute(uint32_t id);
bool FastChr(uint64_t a) {
    const int n = g_fastN.load(std::memory_order_relaxed);
    for (int i = 0; i < n && i < kFastMax; ++i) if (a && g_fastChr[i].load(std::memory_order_relaxed) == a) return true;
    return false;
}
bool FastSmokeHide(uint32_t id, uint64_t owner, uint64_t d, const uint64_t* sp) {
    if (g_fastSmoke.load(std::memory_order_relaxed) || !FastPress()) return false;
    bool smoke = ExitSmokeId(id);
    for (int i = 0; i < g_sxfN && !smoke; ++i) smoke = g_sxfIds[i] == id;
    const uint64_t pl = FkPlayer();
    const int ms = (int)((Now() - g_pickT.load()) * 1000.0);
    // live 11-26 (3B1AB): the big summon smoke 62557 is made on the seal's own object (not the player, not the yokai) +110 ms after the
    // press, so any smoke id in the first 2 s of the press counts as this summon's; later only the player's / the yokai's own.
    const bool ours = !owner || owner == pl || FastChr(owner) || (ms >= 0 && ms < 2000);
    // TASK #141218 (human #141215 'u removed the smoke but also removed the piece effect that's on players arm I liked'): an effect the
    // game attaches to the PLAYER is the player's own summon effect (live 05:3x: 62548 owner player at +55/+413 ms = the arm effect, the
    // only player-owned id this filter muted), never the summon smoke (62557 sits on the seal object). Owner rule, no id list: keep it.
    const bool onPlayer = owner && owner == pl;
    if (!smoke || !ours || onPlayer) {
        if (onPlayer && smoke) Log("FastSummon fx %X owner player +%d ms: kept (player's own effect, TASK #141218)", id, ms);
        else if (g_fastFxLog.fetch_add(1) < 40) Log("FastSummon fx %X owner %llX (%s) +%d ms: kept", id, (unsigned long long)owner,
            owner == pl ? "player" : FastChr(owner) ? "yokai" : owner ? "other" : "none", ms);
        return false;
    }
    const bool world = d > (uint64_t)sp - 0x10000 && d < (uint64_t)sp + 0x10000;
    const bool muted = FxMute(id);
    if (!muted && world) ((float*)d)[13] -= 100000.f;
    Log("FastSummon smoke %X owner %s +%d ms: %s", id, owner == pl ? "player" : FastChr(owner) ? "yokai" : owner ? "other" : "none", ms, muted ? "not spawned" : world ? "moved away" : "kept (no handle)");
    return muted || world;
}
void HkFxRec(uint64_t a, uint64_t b, uint64_t c, uint64_t d, const uint64_t* sp) {
    (void)a; (void)b;
    if (t_coldCover && (uint32_t)c == 0x62557) {
        const uint64_t p = StackArg(sp, 5);
        const bool world = !p && d > (uint64_t)sp - 0x10000 && d < (uint64_t)sp + 0x10000;
        float m[16] = {};
        const bool read = world && Copy(m, d, sizeof(m));
        if (read) {
            Log("FormCore first-press native-fx id=%X shape=world scale=%.4f,%.4f,%.4f pos=%.1f,%.1f,%.1f owner=%llX",
                (uint32_t)c, sqrtf(m[0]*m[0]+m[1]*m[1]+m[2]*m[2]),
                sqrtf(m[4]*m[4]+m[5]*m[5]+m[6]*m[6]), sqrtf(m[8]*m[8]+m[9]*m[9]+m[10]*m[10]),
                m[12], m[13], m[14], (unsigned long long)StackArg(sp, 6));
        } else {
            int32_t bone = -1;
            const bool boneRead = p && Copy(&bone, p, sizeof(bone));
            Log("FormCore first-press native-fx id=%X shape=%s bone=%d boneRead=%d scale=unavailable native-descriptor-scale=1 owner=%llX",
                (uint32_t)c, p ? "bone" : "unknown", bone, boneRead ? 1 : 0, (unsigned long long)StackArg(sp, 6));
        }
    }
    if (!t_fxReplaying && FastSmokeHide((uint32_t)c, StackArg(sp, 6), d, sp)) return;  // TASK #137013
    if (t_fxReplaying || g_fxrOn.load(std::memory_order_relaxed) <= 0) return;
    if (g_fbStyleFx.load(std::memory_order_relaxed) && g_fbActive.load(std::memory_order_relaxed) &&
        Now() - g_fbStyleT.load(std::memory_order_relaxed) < g_fbStyleFxMs.load(std::memory_order_relaxed) / 1000.0) {  // human #58422
        const uint64_t pl = FkPlayer();
        if (pl && (StackArg(sp, 6) == pl || (uint32_t)c == 0x3E8)) {  // 3E8 = the style-switch flash, spawned on a weapon/sub-object too (#58494 log)
            const bool world = d > (uint64_t)sp - 0x10000 && d < (uint64_t)sp + 0x10000;
            // human #58481: moving / detaching (78fe5da3) still showed the flash -> use the game's own "effect disabled" early-out
            // (EffectCreate: table entry flag 0x800000 -> *out = 0, nothing spawned). The flag is set just for this call, cleared ~80 ms later.
            const bool muted = FxMute((uint32_t)c);
            if (!muted) {
                if (world) ((float*)d)[13] -= 100000.f;
                else if (StackArg(sp, 5)) ((uint64_t*)sp)[5] = 0;
            }
            Log("FormStyleFx: effect %X on the player during the form %s", (uint32_t)c, muted ? "not spawned (muted)" : world ? "moved away" : "detached to the origin");
            return;
        }
        Log("FormStyleFx: effect %X in the switch window, owner %llX (not the player) - kept", (uint32_t)c, StackArg(sp, 6));
    }
    if (FxCenterId((uint32_t)c) && !StackArg(sp, 5) && d > (uint64_t)sp - 0x10000 && d < (uint64_t)sp + 0x10000) {
        // human #58146: every game-made big smoke is the template of our cover smoke (its matrix and height over the player)
        const uint64_t pl = FkPlayer();
        FxRec t = {};
        if (pl && Copy(t.blk, d, 0x40) && Copy(t.pl, pl + 0x110, 16)) {
            t.world = 1; t.id = (uint32_t)c;
            AcquireSRWLockExclusive(&g_fxRecLock); g_coverTpl = t; g_coverTplOk = true; g_coverTplT = Now(); ReleaseSRWLockExclusive(&g_fxRecLock);
        }
        const double ct = g_coverT.load(std::memory_order_relaxed);
        if (ct > 0 && Now() - ct < 2.0 && g_coverMade.load()) {  // ours is already up for this press: the game's own goes far below the floor
            ((float*)d)[13] -= 100000.f;
            Log("SealCover: game smoke %X moved away (ours is up, %.3f s after the press)", (uint32_t)c, Now() - ct);
            return;
        }
    }
    const double t0 = g_fxrT0.load(std::memory_order_relaxed);
    if (t0 <= 0) return;
    const double now = Now();
    const double until = g_fxrUntil.load(std::memory_order_relaxed);
    if (now - t0 > g_fxrMaxMs / 1000.0 || (until > 0 && now > until)) return;
    const uint32_t id = (uint32_t)c;
    if (FxCenterId(id) && !StackArg(sp, 5) && d > (uint64_t)sp - 0x10000 && d < (uint64_t)sp + 0x10000 && g_fh4.owner) {
        float pc[4] = {};  // human #58053: the form-start smoke on the player's centre (x/z), height kept
        if (Copy(pc, g_fh4.owner + 0x110, 16) && std::isfinite(pc[0]) && std::isfinite(pc[2])) { FxFwd((float*)d, pc[0], pc[2]); const float* q = (const float*)d; Log("SmokeCenter start fx %X at %.0f %.0f %.0f rows x %.2f %.2f %.2f z %.2f %.2f %.2f", id, q[12], q[13], q[14], q[0], q[1], q[2], q[8], q[9], q[10]); }
    }
    for (int i = 0; i < g_fxrSkipN; ++i) if (g_fxrSkip[i] == id) return;
    if (g_fxrOnlyN) {
        bool ok = false;
        for (int i = 0; i < g_fxrOnlyN && !ok; ++i) ok = g_fxrOnly[i] == id;
        if (!ok) return;
    }
    FxRec r = {};
    r.t = now; r.id = id; r.d = d;
    const uint64_t P = StackArg(sp, 5);
    r.owner = StackArg(sp, 6);
    r.a7 = StackArg(sp, 7);
    const uint64_t spv = (uint64_t)sp;
    const bool dStack = d > spv - 0x10000 && d < spv + 0x10000;
    if (!P && dStack) { r.world = 1; if (!Copy(r.blk, d, 0x40)) return; }
    else if (P && !dStack) { r.world = 0; if (!Copy(r.blk, P, 0x60)) return; }
    else return;  // a shape we have not seen: do not replay it
    const uint64_t pl = g_fh4.owner ? g_fh4.owner : FkPlayer();
    if (!pl || !Copy(r.pl, pl + 0x110, 16)) return;
    if (!r.world || !ExitSmokeId(r.id)) return;
    int n;
    AcquireSRWLockExclusive(&g_fxRecLock);
    for (int i = 0; i < g_fxRecN; ++i) if (g_fxRec[i].id == r.id) {
        ReleaseSRWLockExclusive(&g_fxRecLock); return;
    }
    n = g_fxRecN;
    if (g_fxRecN < kFxRecMax) g_fxRec[g_fxRecN++] = r;
    ReleaseSRWLockExclusive(&g_fxRecLock);
    if (n < kFxRecMax) {
        const float* m = (const float*)r.blk;
        if (r.world) Log("SealExitReplay rec #%d fx %X world +%.3f s pos %.0f %.0f %.0f (player %.0f %.0f %.0f) owner %llX", n, id, now - t0, m[12], m[13], m[14],
            r.pl[0], r.pl[1], r.pl[2], (unsigned long long)r.owner);
        else Log("SealExitReplay rec #%d fx %X bone %d +%.3f s owner %llX%s", n, id, *(const int32_t*)r.blk, now - t0, (unsigned long long)r.owner,
            r.owner == pl ? " (player)" : "");
    }
}
// game thread: a new form session starts (FormHide=4 owner set) / the seal got bound
bool ExitSmokeId(uint32_t id) {
    if (id == 0x62557 || id == 0x62DF5) return true;
    for (int i = 0; i < g_fxrCtrN; ++i) if (g_fxrCtr[i] == id) return true;
    return false;
}
std::set<uint32_t> g_exitReplayIds;
void SealExitReplayPressReset() {
    AcquireSRWLockExclusive(&g_fxRecLock);
    g_fxRecN = 0;
    ReleaseSRWLockExclusive(&g_fxRecLock);
    g_exitReplayIds.clear();
    g_fxrT0.store(0); g_fxrUntil.store(0);
    // Drop only old EXIT entries; an already queued start-cover must survive Begin.
    int kept = 0;
    for (int i = 0; i < g_fxPlayN; ++i) if (!g_fxPlay[i].r.replayTarget) g_fxPlay[kept++] = g_fxPlay[i];
    g_fxPlayN = kept; g_frzOk[1] = false;
}
void SealExitReplayBegin(double t) {
    SealExitReplayPressReset();
    g_fxrUntil.store(0);
    g_fxrT0.store(t);
}
void SealExitReplayBound(double t) { g_fxrUntil.store(t + g_fxrTailMs / 1000.0); }
// SealExitReplayQueue helpers (split #164678)
static __forceinline void SerSnap(FxRec (&rec)[kFxRecMax], int& n) {
    AcquireSRWLockShared(&g_fxRecLock);
    n = g_fxRecN;
    memcpy(rec, g_fxRec, sizeof(FxRec) * n);
    ReleaseSRWLockShared(&g_fxRecLock);
}
static __forceinline void SerCover(FxRec (&rec)[kFxRecMax], int& n, float (&pn)[4]) {
    FxRec r = {};
    const uint32_t fsid = g_formSid.load();
    if (CoverAt(r, pn, fsid ? fsid : 0xFFFFFFFF)) {
        r.t = n ? rec[0].t : 0;
        for (int i = 0; i < n; ++i) r.t = rec[i].t < r.t ? rec[i].t : r.t;
        rec[n++] = r;
        Log("SealCover: exit smoke %X from core %X's own template (none recorded this form)", r.id, fsid);
    } else Log("SealCover: no smoke of core %X recorded yet - no template exit smoke (another core's size would be wrong)", fsid);
}
// game thread, at the ghost exit of a smoke core: schedule the recorded start effects from now on
int SealExitReplayQueue(uint64_t seal, uint64_t player, bool append = false) {
    (void)seal;
    g_fxrT0.store(0);
    if (g_fxrOn.load() <= 0) return 0;
    static FxRec rec[kFxRecMax];
    int n;
    SerSnap(rec, n);
    float pn[4] = {};
    if (!player || !Copy(pn, player + 0x110, 16)) return 0;
    bool haveSmoke = false;  // human #58146: no big smoke recorded this form (game skipped it / ours is not recorded) -> the template one
    for (int i = 0; i < n && !haveSmoke; ++i) haveSmoke = rec[i].world && FxCenterId(rec[i].id);
    if (!haveSmoke && n < kFxRecMax && g_fxrCtrN > 0) {
        SerCover(rec, n, pn);
    }
    if (!n) return 0;
    const double now = Now();
    if (!append && g_exitReplayIds.empty()) g_fxPlayN = 0;
    const int begin = g_fxPlayN;
    for (int i = 0; i < n && g_fxPlayN < kFxRecMax; ++i) {
        FxRec r = rec[i];
        if (!r.world || !ExitSmokeId(r.id) || g_exitReplayIds.count(r.id)) continue;
        if (r.world) {
            float* m = (float*)r.blk;
            const float dx = m[12] - r.pl[0], dy = m[13] - r.pl[1], dz = m[14] - r.pl[2];
            if (dx * dx + dy * dy + dz * dz > 800.f * 800.f) { Log("SealExitReplay: fx %X too far from the player at its start - skipped", r.id); continue; }
            m[12] = pn[0] + dx; m[13] = pn[1] + dy; m[14] = pn[2] + dz;
            if (FxCenterId(r.id)) FxFwd(m, pn[0], pn[2]);  // human #58053/#58081
            r.owner = 0; r.d = 0; r.a7 = 0; // one-shot world smoke has no bone owner
        }
        r.replayTarget = player;
        memcpy(r.pl,pn,sizeof(pn));  // queued world origin; playback follows any further travel
        if (r.a7 > 0x10000) r.a7 = 0;
        g_exitReplayIds.insert(r.id);
        g_fxPlay[g_fxPlayN].at = rec[i].t;
        g_fxPlay[g_fxPlayN].r = r;
        ++g_fxPlayN;
    }
    double t0 = 1e300;  // the first replayed fx (the smoke) plays right now, the rest keep their spacing
    for (int i = begin; i < g_fxPlayN; ++i) t0 = g_fxPlay[i].at < t0 ? g_fxPlay[i].at : t0;
    for (int i = begin; i < g_fxPlayN; ++i) g_fxPlay[i].at = now + (g_fxPlay[i].at - t0);
    for (int i = begin; i < g_fxPlayN; ++i) if (g_fxPlay[i].r.world && FxCenterId(g_fxPlay[i].r.id)) { g_frzRec[1] = g_fxPlay[i].r; memcpy(g_frzRec[1].pl, pn, sizeof(pn)); g_frzOk[1] = true; break; }
    return g_fxPlayN - begin;
}
// human #58146: freeze switches (Soul core tuning): 0 = start smoke, 1 = end smoke. ON = that smoke is spawned again every SmokeFreezeMs
// at the spot it last appeared, so it stays up until switched off.
void SmokeFreezeTick() {
    if (!ScOn() && !g_fh4.owner) return;  // human #61869
    const double now = Now();
    for (int i = 0; i < 2; ++i) {
        if (!g_frz[i].load(std::memory_order_relaxed) || !g_frzOk[i] || now < g_frzNext[i] || g_fxPlayN >= kFxRecMax) continue;
        FxRec r = g_frzRec[i];  // on the player where they stand now, with the live forward/sideways sliders
        float p[4] = {};
        if (const uint64_t pl = FkPlayer(); pl && Copy(p, pl + 0x110, 16) && std::isfinite(p[0]) && std::isfinite(p[2])) {
            float* m = (float*)r.blk;
            m[13] = p[1] + (m[13] - r.pl[1]);
            FxFwd(m, p[0], p[2]);
        }
        g_fxPlay[g_fxPlayN].at = now; g_fxPlay[g_fxPlayN++].r = r;
        g_frzNext[i] = now + g_frzMs / 1000.0;
    }
}
// #81598, pc2 RE a678c375: general native play-effect-on-actor API, called only on the game thread.
bool CoverNativeSmoke(uint64_t player) {
    if (!player) return false;
    static const uint8_t getHead[] = {0x48,0x83,0xEC,0x28,0x48,0x85,0xC9,0x74,0x2D,0xE8,0xCE,0x0E,0x00,0x00,0x48,0x85,0xC0,0x74,0x05,0x48,0x83,0xC4,0x28,0xC3,0xE8,0xC3,0x8B,0x74,0x00,0x48,0x85,0xC0};
    // Mask the two E8 rel32 call displacements ([10..13] and [25..28]).
    static const uint8_t getMask[] = {1,1,1,1,1,1,1,1,1,1, 0,0,0,0, 1,1,1,1,1,1,1,1,1,1,1, 0,0,0,0, 1,1,1};
    static const uint8_t playHead[] = {0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x48,0x89,0x7C,0x24,0x18,0x41,0x56,0x48,0x81,0xEC,0xF0,0x00,0x00,0x00,0x48,0x83,0x79,0x10,0x00,0x41,0x8B,0xF9};
    if (!FormHideCodeMatchesMasked(0x2C7E90, getHead, getMask, sizeof(getHead)) ||
        !FormHideCodeMatches(0x2A10B4, playHead, sizeof(playHead))) {
        Log("FormCore first-press native-smoke guard failed; keeping game smoke");
        static bool noted = false;  // #163749: per press - one note per process
        if (!noted) { noted = true; PSkip_Off("BossRematch", "FormCore first-press native smoke (2C7E90/2A10B4 guard)", nullptr); }
        return false;
    }
    const bool wasReplay = t_fxReplaying, wasCold = t_coldCover;
    uint64_t comp = 0;
    int handle = -1;
    bool called = false, fault = false;
    t_fxReplaying = true; t_coldCover = true;
    __try {
        comp = ((uint64_t(*)(uint64_t))(GameAt(Grva(0x2C7E90))))(player);
        if (comp) {
            ((void(*)(uint64_t,int*,uint32_t,int,uint8_t))(GameAt(Grva(0x2A10B4))))(comp, &handle, 0x62557, 0, 0);
            called = true;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { fault = true; }
    t_fxReplaying = wasReplay; t_coldCover = wasCold;
    Log("FormCore first-press native-smoke called=%d fault=%d component=%llX handle=%d t=%.3f",
        called ? 1 : 0, fault ? 1 : 0, (unsigned long long)comp, handle, Now());
    return called && !fault && handle != -1 && handle != 0;  // #81879: zero is failure too; keep the game's fallback smoke
}
// Start smoke uses the learned slot template, or the native actor effect API on a cold slot.
// The yokai is held invisible until SealShowMs after the press.
void CoverStartSmoke(uint64_t player, double now) {
    g_coverMade.store(0);
    g_coverT.store(now);
    if (g_coverOn.load() <= 0) return;
    g_sealShowAt.store(g_sealShowMs.load() > 0 ? now + g_sealShowMs.load() / 1000.0 : 0);
    if (player && g_plOutMs.load() > 0) { g_plOutChr.store(player); g_plOutT0.store(now + g_plOutAtMs.load() / 1000.0); }  // human #58205
    float p[4] = {};
    FxRec r = {};
    const int sl = g_pressSlot.load();
    const bool coverReady = player && Copy(p, player + 0x110, 16) &&
        CoverAt(r, p, 0xFFFFFFF0u + (uint32_t)(sl >= 1 && sl <= 2 ? sl : 0));
    // #81537: distinguish the per-core pick from the independently cold smoke cache.
    // This describes the first observed cover request per direction in this process,
    // not a claimed save-load boundary (the game can load another save without exiting).
    static unsigned observedSlots = 0;
    const unsigned bit = 1u << (sl >= 1 && sl <= 2 ? sl : 0);
    if (!(observedSlots & bit)) {
        observedSlots |= bit;
        Log("FormCore first-press scope=process dir=%c core=%X transform=%d smokeReady=%d source=%s t=%.3f",
            sl == 1 ? 'L' : sl == 2 ? 'D' : '?', g_pickCore.load(),
            ScOn() ? 1 : 0, coverReady ? 1 : 0, coverReady ? "slot-template" : "native-smoke", now);
    }
    if (!coverReady) {
        if (CoverNativeSmoke(player)) {
            g_coverMade.store(1);  // suppress later seal smoke only after a nonzero, non-sentinel native handle
            Log("SealCover: press t=%.3f native start smoke 62557 for cold d-pad slot %d", now, sl);
            return;
        }
        Log("SealCover: press t=%.3f, no smoke template for d-pad slot %d yet - the game's own smoke this time", now, sl); return; }
    if (g_fxPlayN >= kFxRecMax) g_fxPlayN = 0;
    g_fxPlay[g_fxPlayN].at = now;
    g_fxPlay[g_fxPlayN++].r = r;
    g_coverMade.store(1);
    g_frzRec[0] = r; g_frzOk[0] = true;
    const float* m = (const float*)r.blk;
    Log("SealCover: press t=%.3f start smoke %X at %.0f %.0f %.0f, player fades out at %d ms over %d, hidden at %d ms, yokai shown at %d ms over %d",
        now, r.id, m[12], m[13], m[14], g_plOutAtMs.load(), g_plOutMs.load(), g_fhDelayMs.load(), g_sealShowMs.load(), g_showFadeMs.load());
}
void RelocateExitReplay(FxRec& r) {
    if (!r.replayTarget) return;
    if (!r.world) { r.owner=FkPlayer(); return; }
    float now[4]={};
    if(!Copy(now,r.replayTarget+0x110,16))return;
    float* m=(float*)r.blk;
    for(int i=0;i<3;++i) m[12+i]+=now[i]-r.pl[i];
    memcpy(r.pl,now,sizeof(now));
    Log("SealExitReplay placement: fx=%X target=%llX world=%.1f/%.1f/%.1f",r.id,
        (unsigned long long)r.replayTarget,m[12],m[13],m[14]);
}
void SealExitReplayTick() {  // game thread
    if (!g_fxPlayN) return;
    static int bytesOk = -1;
    if (bytesOk < 0) {
        // from +5: the first 5 bytes are our own EffectCreate hook's jump (the call below goes through it, HkFxRec skips it via t_fxReplaying)
        static const uint8_t w[] = {0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0xA8, 0x88, 0xFC, 0xFF, 0xFF};
        uint8_t b[sizeof(w)] = {};
        bytesOk = Copy(b, GameAt(Grva(kEffectCreateFn)) + 5, sizeof(b)) && !memcmp(b, w, sizeof(w));
        if (!bytesOk) { Log("SealExitReplay: 4CE90C bytes not found in this update - off"); PSkip_Off("BossRematch", "SealExitReplay", "SealExitReplay"); }  // #163749
    }
    uint64_t mgr = 0;
    if (!bytesOk || !Rd(GameAt(Grva(kFxMgrGlobal)), mgr) || !mgr) { g_fxPlayN = 0; return; }
    const double now = Now();
    int k = 0;
    for (int i = 0; i < g_fxPlayN; ++i) {
        FxPlay& p = g_fxPlay[i];
        if (now < p.at) { g_fxPlay[k++] = p; continue; }
        RelocateExitReplay(p.r);
        alignas(16) uint8_t blk[0x60];
        memcpy(blk, p.r.blk, sizeof(blk));
        alignas(16) uint8_t out[0x20] = {};
        t_fxReplaying = true;
        __try {
            ((void* (*)(uint64_t, void*, uint32_t, uint64_t, uint64_t, uint64_t, uint64_t))(GameAt(Grva(kEffectCreateFn))))(
                mgr, out, p.r.id, p.r.world ? (uint64_t)blk : p.r.d, p.r.world ? 0 : (uint64_t)blk, p.r.owner, p.r.a7);
            Log("SealExitReplay: fx %X %s replayed owner %llX t=%.3f", p.r.id, p.r.world ? "world" : "bone", (unsigned long long)p.r.owner, now);
        } __except (EXCEPTION_EXECUTE_HANDLER) { Log("SealExitReplay: fx %X faulted", p.r.id); }
        t_fxReplaying = false;
    }
    g_fxPlayN = k;
}
// human #60302: SealEndOnHit=0 forms end on the seal's own despawn and skipped the whole exit smoke (pc log: 18/18 forms, 0 exit smoke).
// report #22: the learned per-core timings [SealDur] / [SealLastHit] (#60302/#60327) are gone (human #61089: no stored timings); natural mode
// #81898: default exit is THIS form's last live burst OPEN + SealExitAtLastHitMs, with the yokai finishing invisibly.
// -9999 restores the close+grace rule. Unknown counts keep the idle/despawn fallback; no predicted hit timetable.
void PressGhostBegin(const std::vector<uint64_t>& actors, bool smoke) {
    std::set<uint64_t> unique(actors.begin(), actors.end());
    for (uint64_t actor : unique) {
        PressGhost g; g.actor=actor; g.at=Now(); g.hideAt=g_ghostHideAt.load();
        if (!actor || actor==FkPlayer()) continue;
        // TASK #136075 (crash 11-25 4:54 pm, 0xC0000005 Nioh3.exe+12B678 right after 'native despawn transition' of E0E94 whose seal was
        // already gone): never read or write a despawned actor. Its memory is freed/reused, so GhostHideSeal's +0x20 -> +0x248 write
        // landed in another game object. Only an actor still in the actor table (1) gets a ghost; gone (0) or unreadable (-1) is skipped.
        if (const int pr = FormHideSealPresent(ActorTableGlobal(), actor); pr != 1) {
            Log("PressGhost: actor=%llX skipped (%s) - no hide/fade/speed on it", (unsigned long long)actor, pr == 0 ? "despawned" : "actor table unreadable");
            continue;
        }
        if (!Rd(actor,g.key) || !Rd(actor+0x20,g.root) || !g.root) continue;
        float fade=1; if (Rd(g.root+0x248,fade) && std::isfinite(fade) && fade>=0) g.fade=fade;
        g.fadeMs=smoke?g_ghostFadeMs:0; g.tail=2.f;
        g.base=g_sealMul.load()>0?CoreSpeedFor(FormCoreOf(actor),g_sealMul.load()):1.f;  /* TASK #142639 */ g.ramp=g_tailRampMs.load();  // human #141378
        if (g_ghostKeepSpeed.load()) g.tail=g.base;
        PressGhostForget(actor);
        AcquireSRWLockExclusive(&g_pressGhostLock); g_pressGhosts.push_back(g); ReleaseSRWLockExclusive(&g_pressGhostLock);
        GhostHideSealLive(actor);  // present == 1 checked above
        Log("PressGhost: actor=%llX desc=%X tail=x%.2f hide/fade=%d/%d", (unsigned long long)actor,g.key>>4,g.tail,g_ghostHideMs.load(),g.fadeMs);
    }
}
void PressGhostTick() {
    std::vector<PressGhost> snapshot;
    AcquireSRWLockShared(&g_pressGhostLock); snapshot=g_pressGhosts; ReleaseSRWLockShared(&g_pressGhostLock);
    for (const auto& g : snapshot) {
        PressGhost valid;
        const int pr = FormHideSealPresent(ActorTableGlobal(), g.actor);
        if (!PressGhostGet(g.actor,valid) || pr==0) PressGhostForget(g.actor);
        else if (pr==1) GhostHideSealLive(g.actor);  // -1 (table mid-change): no write this tick (TASK #138995)
    }
}
bool SealTimingIdentityMatches(uint64_t seal, uint32_t sid) {
    uint32_t key = 0;
    return sid && Rd(seal, key) && (key >> 4) == sid;
}
struct SealTailHitWatch {
    uint64_t seal = 0, player = 0;
    uint32_t sid = 0, boundId = 0;
    double sess = 0, started = 0, sourceSince = 0;
    int bursts = 0, atExit = 0;
    bool open = false, atkOnly = true;
    bool census = true;  // regression #145325: the form's census was complete and every tail tick read the pool
    std::vector<uint64_t> kids;
    std::map<uint64_t, uint64_t> appearance;
    std::set<uint64_t> previous;
    double lastNew = -100;
    std::set<uint64_t> clusterOwners;
    // Human #145719 (TASK #145723): a CERTAIN data count whose chain is cut (Yasha 5B402: C53 3 timed bursts, finish link to C54 outside
    // the file). The tail counts only while the seal plays an action of that mapped chain (or idle); once it plays an action the map does
    // not name (C54, the projectile throw that held the form 3.8 s), later bursts are that follow-up attack, not this form's count.
    bool chainCap = false, leftChain = false;
    SdhResult map;
};
std::vector<SealTailHitWatch> g_tailHitWatches;
// TASK #142938: Rd as a plain callback for HitOwnerChar (shared/hit_owner.h).
static bool HoRd(uint64_t a, uint64_t* o) { return Rd(a, *o); }
static int g_chainHitLines = 0;

// Hit-collider pool: game global 45C6F38 -> object slots at +0x20. Fills `objects` (resized to kColliderPoolN) only when the pool
// pointer reads non-zero; false = no pool or the copy faulted. (Was written out at 4 call sites.)
constexpr int kColliderPoolN = 0xFA0;
bool ReadColliderPool(std::vector<uint64_t>& objects) {
    uint64_t pb = 0;
    if (!(Rd(GameAt(Grva(0x45C6F38)), pb) && pb)) return false;
    objects.resize(kColliderPoolN);
    return Copy(objects.data(), pb + 0x20, kColliderPoolN * 8);
}
// body collider (no attack data, no attack id) = not a hit
bool IsBodyCollider(uint64_t o) {
    uint64_t ad = 0; uint32_t aid = 0;
    return Rd(o + 0xB0, ad) && !ad && Rd(o + 0x1E8, aid) && aid == 0xFFFFFFFFu;
}
// M12l (#160923): SealTailHitTick blocks, moved verbatim. The watch ended: log it and learn the count up to the despawn.
static void SealTailFinish(SealTailHitWatch& w, int present) {
    Log("SealTailHits core %X finished: %d bursts (exit at %d), %s", w.sid, w.bursts, w.atExit,
        present == 0 ? "despawn" : "identity/30s guard");
    // TASK #139948 (98AB/55141: data 2 windows, 7 more hits after the exit): the seal's own despawn closes the attack, so every
    // burst it dealt up to then is the core's count; raise the learned count so the next use ends at the real last hit's spawn.
    if (present == 0 && w.sid) { SealFullMaxNote(w.sid, w.bursts, "tail up to the despawn"); SealFullLowNote(w.sid, w.bursts, "tail up to the despawn"); }  // TASK #142146 max, #142184 low
    // TASK #145111: a core with no count yet also learns here when its last hitbox was still open at the idle edge (9B2ED Koroka:
    // 3 bursts, all open at idle, 0 learned on use 2): the seal's own despawn is the completion evidence the idle edge lacked
    // regression #145325: the no-count learn needs the same evidence as the idle edge (complete census, readable pool every tick)
    if (present == 0 && w.sid && (w.bursts > w.atExit || (w.census && (w.bursts > 0 && !SealHitsFor(w.sid)))) && w.bursts <= 32) {
        const int had = SealHitsFor(w.sid), full = SealFullMinFor(w.sid), to = SdhTailRaise(had, w.bursts, full);  // TASK #142009
        if (to) {
            CoreIniSet(SecHits(), w.sid, to);
            Log("SealTailHits learn core %X: %d hit bursts up to the seal's despawn (was %d, exit at %d, complete-form minimum %d) -> %d [%ls]",
                w.sid, w.bursts, had, w.atExit, full, to, SecHits());
        } else if (w.bursts > had)
            Log("SealTailHits core %X: %d bursts up to the despawn not learned: complete forms of this core land %d (was %d)", w.sid, w.bursts, full, had);
    }
}
static void SealTailAdoptKids(SealTailHitWatch& w) {
    // Only add fresh helper candidates while this original form still owns the player.
    // A later form cannot donate its helpers to an older invisible seal.
    if (g_fh4.owner == w.player && g_fh4.seal == w.seal) {
        if (g_hitSourceSnapshot == w.sourceSince) for (const auto& entry : g_pressHitSources)
            if (entry.at >= w.sourceSince && std::find(w.kids.begin(), w.kids.end(), entry.actor) == w.kids.end())
                w.kids.push_back(entry.actor);
        for (int k = 0; k < 8; ++k)
            if (g_sehKid[k] && g_sehKidT[k] >= w.sourceSince &&
                std::find(w.kids.begin(), w.kids.end(), g_sehKid[k]) == w.kids.end()) w.kids.push_back(g_sehKid[k]);
    }
}
// one pool pass: colliders this form owns (n live, fresh new since last tick)
static void SealTailCensus(SealTailHitWatch& w, std::vector<uint64_t>& objects, std::map<uint64_t, uint64_t>& remaining,
                           std::set<uint64_t>& current, int& n, int& fresh, std::set<uint64_t>& freshOwners) {
    for (uint64_t o : objects) {
        const auto excluded = w.appearance.find(o);
        if (excluded != w.appearance.end()) { remaining.emplace(*excluded); continue; }
        uint64_t owner = 0;
        if (!o || !Rd(o + 8, owner) || !owner || owner == w.player) continue;
        // TASK #142938: a projectile / effect collider counts for the character that fired it (the game's 325F40 chain).
        owner = HitOwnerMine(owner, HoRd, [&](uint64_t a) {
            return a == w.seal || std::find(w.kids.begin(), w.kids.end(), a) != w.kids.end(); }, nullptr);
        if (!owner) continue;
        if (w.atkOnly) {
            if (IsBodyCollider(o)) continue;
        }
        ++n; current.insert(o);
        if (!w.previous.count(o)) { ++fresh; freshOwners.insert(owner); }
    }
    w.appearance.swap(remaining);
}
static void SealTailChainCheck(SealTailHitWatch& w, int present, double now) {
    if (w.chainCap && !w.leftChain && present > 0) {  // TASK #145723
        SieSample ts; SieRead(w.seal, ts);
        if (SdhNeedsRemap(true, w.map, ts.act)) {
            w.leftChain = true;
            Log("SealTailHits core %X: seal plays act %X outside its certain cut chain at +%.3f - later bursts are not this form's count (%d so far)",
                w.sid, ts.act, now - w.sess, w.bursts);
        }
    }
}
static void SealTailCluster(SealTailHitWatch& w, double now, int fresh, std::set<uint64_t>& freshOwners,
                            std::set<uint64_t>& current) {
    const bool newSource = std::any_of(freshOwners.begin(),freshOwners.end(),[&](uint64_t owner){return !w.clusterOwners.count(owner);});
    const bool newCluster = fresh && (now >= w.lastNew + 0.150 || newSource);
    if (newCluster) w.clusterOwners.clear();
    w.clusterOwners.insert(freshOwners.begin(),freshOwners.end());
    if (fresh) w.lastNew = now;
    w.previous.swap(current);
    if (newCluster && w.leftChain) {
        Log("SealTailHits core %X: post-exit burst at +%.3f outside the mapped chain, not counted (diagnostic only)", w.sid, now - w.sess);
    } else if (newCluster) {
        ++w.bursts;
        // Post-exit effects/actor reuse are diagnostic only, never training data.
        Log("SealTailHits core %X: post-exit burst %d at +%.3f (diagnostic only)",w.sid,w.bursts,now-w.sess);
    }
}
void SealTailHitTick() {
    if (g_tailHitWatches.empty()) return;
    const double now = Now();
    static std::vector<uint64_t> objects(kColliderPoolN);
    const bool poolOk = ReadColliderPool(objects);
    for (auto it = g_tailHitWatches.begin(); it != g_tailHitWatches.end();) {
        auto& w = *it;
        const int present = FormHideSealPresent(ActorTableGlobal(), w.seal);
        uint32_t id = 0;
        if (present == 0 || now - w.started > 30.0 || (present > 0 && Rd(w.seal, id) && (id >> 4) != w.boundId)) {
            SealTailFinish(w, present);
            it = g_tailHitWatches.erase(it); continue;
        }
        if (!poolOk) w.census = false;  // regression #145325: an unread tick may hide a burst
        if (present < 0 || !poolOk) { ++it; continue; }
        SealTailAdoptKids(w);
        std::map<uint64_t, uint64_t> remaining;
        std::set<uint64_t> current;
        int n = 0, fresh = 0;
        std::set<uint64_t> freshOwners;
        SealTailCensus(w, objects, remaining, current, n, fresh, freshOwners);
        SealTailChainCheck(w, present, now);
        SealTailCluster(w, now, fresh, freshOwners, current);
        w.open = n > 0;
        ++it;
    }
}
// M12f (#160179): SealEndOnHitTick's former function statics, one object so the tick can be split into helpers.
// Same names, types and initial values; the tick binds each as a reference where the static used to be.
struct AppearCollider { uint64_t owner; bool seen; };
struct SealEndState {
    uint64_t sxfSeal = 0;
    double sxfAt = 0;
    double sess = 0;
    uint64_t seal = 0;
    int bursts = 0;
    int want = 0;
    int speedWant = 0;
    SdhLiveTab liveTab;
    SdhWant sdh;
    bool open = false;
    bool fired = false;
    bool countedOpen = false;
    std::set<uint64_t> previous;
    double lastNew = -100;
    std::set<uint64_t> clusterOwners;
    bool censusComplete = true;
    double boundAt = 0;
    std::map<uint64_t, AppearCollider> appearance;
    int prevRaw = -1;
    int prevMasked = -1;
    int censusLines = 0;
    uint32_t sid = 0;
    uint32_t boundId = 0;
    double sourceSince = 0;
    std::vector<uint64_t> sources;
    std::map<uint64_t, int> sourceCensus;
    std::vector<uint64_t> pool;
    double earlySess = -1;
    int earlyN = 0;
    SdhResult shape;
    bool shapeOk = false;
    double lastClose = 0;
    double lastOpen = -1;
    double exitOpen = -1;
    int lastBurstOwner = 0;
    char ownerOrder[33] = {};
    int ownerLen = 0;
    std::set<uint64_t> thrownHit;
    int helperSpawns = 0;
    std::set<uint64_t> linkDone;
    double linkSess = -1;
    bool efSeen = false;
    bool efMissed = false;
    double efReachT = -1;
    int efState = -2;
    std::set<uint32_t> dumped;
    std::map<uint64_t, double> srcAt;
    double srcAtSess = -1;
    double settleLogged = -1;
    double firedSrcSess = -1;
    std::map<uint64_t, uint64_t> firedSrc;
    std::map<uint64_t, uint64_t> firedKey;
    std::set<uint64_t> firedSrcSaid;
    double hitBornSess = -1;
    std::map<uint64_t, double> hitBorn;
    std::set<uint64_t> chainSaid;
    double helperSess = -1;
    double helperOpen = -1;
    double sealHitSess = -1;
    std::set<uint64_t> helpers;
    double bodyLogSess = -1;
    int afterHitBursts = 0;
    double overLogged2 = -1;
    double holdLogged = -1;
    double heldLogged = -1;
    double shotLogged = -1;
    double zeroSess = -1;
    bool zeroSeen = false;
    std::set<uint64_t> zeroHit;
    int zeroWhy = -1;
    SdhResult zmap;
    bool zmapOk = false;
    bool zmapLive = false;
    bool zPassed = false;
    uint32_t zmapTried = 0xFFFFFFFF;
    int zFullMin = 0;
    int zFullMax = 0;
    uint32_t zFullSid = 0;
    bool zAgreeSaid = false;
    double zWant0Sess = -1;
    double liveSess = -1;
    int liveWhy = -1;
    uint32_t liveAct = 0xFFFFFFFF;
    double dumpSess = -1;
    double dumpAt = -1;
    int dumps = 0;
    int dumpLines = 0;
    std::set<uint64_t> dumpSaid;
    double nativeLearnSess = -1;
    double idleHeldSess = -1;
    double capLogged = -1;
};
SealEndState g_sealEndSt;
// M12f (#160179): SealEndOnHitTick parts, moved verbatim (state through g_sealEndSt, the tick's locals as parameters).
void SealHelperDataJoin(uint64_t actor, const char* why) {
    auto& seal = g_sealEndSt.seal; auto& want = g_sealEndSt.want; auto& speedWant = g_sealEndSt.speedWant; auto& sdh = g_sealEndSt.sdh;
    auto& sid = g_sealEndSt.sid;
    if (!seal || actor == seal || !sdh.Take(actor)) return;
    char hd[320]; const int h = SealDataHits(actor, sid, hd, sizeof hd);
    const int before = want;
    sdh.Join(h); speedWant = sdh.want; want = g_sealLiveEnd.load() > 0 ? 0 : sdh.want; ScUseWant(sdh.want, sdh.fromData);  // TASK #146237, #146322 count logs only
    Log("SealHitsData core %X: helper actor %llX joined (%s), its data %d -> want %d (was %d, learned %d) (%s)", sid, (unsigned long long)actor,
        why, h, want, before, sdh.learned, hd);
}
// TASK #137052 (human #137047): log only. Pointer links between one spawned part and the bound seal (the part's first 0x4000 bytes
// holding the seal chr / its root, and the seal's holding the part's), once per part per form, so live logs show the game's own link.
void SealSetLinkProbe(uint64_t actor) {
    auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal; auto& sid = g_sealEndSt.sid; auto& linkDone = g_sealEndSt.linkDone;
    auto& linkSess = g_sealEndSt.linkSess;
    if (!seal || !actor || actor == seal) return;
    if (linkSess != sess) { linkDone.clear(); linkSess = sess; }
    if (linkDone.size() >= 8 || !linkDone.insert(actor).second) return;
    uint64_t sealRoot = 0, partRoot = 0; uint32_t key = 0;
    Rd(seal + 0x20, sealRoot); Rd(actor + 0x20, partRoot); Rd(actor, key);
    char out[360]; size_t ol = 0; int hits = 0; out[0] = 0;
    auto scan = [&](uint64_t from, uint64_t chr, uint64_t root, const char* tag) {
        uint64_t buf[0x200];
        for (uint64_t off = 0; off < 0x4000 && hits < 10; off += sizeof buf) {
            if (!Copy(buf, from + off, sizeof buf)) break;
            for (int i = 0; i < 0x200 && hits < 10; ++i) {
                if (!buf[i] || (buf[i] != chr && buf[i] != root)) continue;
                if (ol + 32 < sizeof out) ol += (size_t)snprintf(out + ol, sizeof out - ol, " %s+%llX=%s", tag,
                                                                 (unsigned long long)(off + 8u * (uint64_t)i), buf[i] == chr ? "chr" : "root");
                ++hits;
            }
        }
    };
    scan(actor, seal, sealRoot, "part");
    scan(seal, actor, partRoot, "seal");
    Log("SealSetLink core %X: part %llX id %X%s", sid, (unsigned long long)actor, key >> 4,
        hits ? out : " - no pointer to or from the seal in 0x4000 bytes");
}
// SealEndSessionEdge helpers (split #164562)
static __forceinline void SeLearnDur(bool complete) {
    auto& sess = g_sealEndSt.sess;
    auto& seal = g_sealEndSt.seal;
    auto& fired = g_sealEndSt.fired;
    auto& censusComplete = g_sealEndSt.censusComplete;
    auto& boundAt = g_sealEndSt.boundAt;
    auto& sid = g_sealEndSt.sid;
    if (seal && sid && !fired && complete && censusComplete && boundAt > 0 && g_afterHitSpedSess.load() != sess) {  // regression #143747
        const int ms = (int)((Now() - boundAt) * 1000.0), was = g_sealDurs.Get(sid);
        const int now1x = g_sealDurs.Note(sid, ms, g_sealMul.load());
        Log("SealExitEndPct core %X: attack duration %d ms (bind -> own despawn, x1 %d ms, was %d)", sid, ms, now1x, was);
    }
}
static __forceinline void SeResetState(bool on) {
    auto& sxfSeal = g_sealEndSt.sxfSeal;
    auto& sess = g_sealEndSt.sess;
    auto& seal = g_sealEndSt.seal;
    auto& bursts = g_sealEndSt.bursts;
    auto& want = g_sealEndSt.want;
    auto& speedWant = g_sealEndSt.speedWant;
    auto& liveTab = g_sealEndSt.liveTab;
    auto& sdh = g_sealEndSt.sdh;
    auto& open = g_sealEndSt.open;
    auto& fired = g_sealEndSt.fired;
    auto& countedOpen = g_sealEndSt.countedOpen;
    auto& previous = g_sealEndSt.previous;
    auto& lastNew = g_sealEndSt.lastNew;
    auto& clusterOwners = g_sealEndSt.clusterOwners;
    auto& censusComplete = g_sealEndSt.censusComplete;
    auto& boundAt = g_sealEndSt.boundAt;
    auto& appearance = g_sealEndSt.appearance;
    auto& prevRaw = g_sealEndSt.prevRaw;
    auto& prevMasked = g_sealEndSt.prevMasked;
    auto& censusLines = g_sealEndSt.censusLines;
    auto& sid = g_sealEndSt.sid;
    auto& boundId = g_sealEndSt.boundId;
    auto& sourceSince = g_sealEndSt.sourceSince;
    auto& sources = g_sealEndSt.sources;
    auto& sourceCensus = g_sealEndSt.sourceCensus;
    auto& shapeOk = g_sealEndSt.shapeOk;
    auto& lastClose = g_sealEndSt.lastClose;
    auto& lastOpen = g_sealEndSt.lastOpen;
    auto& exitOpen = g_sealEndSt.exitOpen;
    auto& lastBurstOwner = g_sealEndSt.lastBurstOwner;
    auto& ownerOrder = g_sealEndSt.ownerOrder;
    auto& ownerLen = g_sealEndSt.ownerLen;
    auto& thrownHit = g_sealEndSt.thrownHit;
    auto& helperSpawns = g_sealEndSt.helperSpawns;
    auto& efSeen = g_sealEndSt.efSeen;
    auto& efMissed = g_sealEndSt.efMissed;
    auto& efReachT = g_sealEndSt.efReachT;
    auto& efState = g_sealEndSt.efState;
    sdh.Reset(); liveTab = SdhLiveTab{}; shapeOk = false; sess = on ? Now() : 0; g_formSid.store(0); seal = 0; sid = 0; want = 0; speedWant = 0; bursts = 0; open = false; fired = false; sxfSeal = 0; lastClose = 0; lastOpen = -1; exitOpen = -1; lastBurstOwner = 0; ownerLen = 0; ownerOrder[0] = 0;
    thrownHit.clear(); helperSpawns = 0;
    countedOpen = false; boundAt = 0; appearance.clear(); previous.clear(); clusterOwners.clear(); lastNew = -100; prevRaw = prevMasked = -1; censusLines = 0;
    efSeen = efMissed = false; efReachT = -1; efState = -2;  // TASK #140119
    sources.clear(); sourceCensus.clear(); boundId = 0; censusComplete = true;
    // Spawn callbacks can precede the first observer tick (and the bound actor).
    // Use the accepted press snapshot, not observer/bind time, for source admission.
    sourceSince = on && g_pressSnap.t > 0 && g_pressSnap.t <= sess && sess - g_pressSnap.t <= 8.5
        ? g_pressSnap.t : sess;
    if (on) SealExitReplayBegin(sess); else g_fxrT0.store(0);
}
void SealEndSessionEdge(bool on) {
    auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal; auto& bursts = g_sealEndSt.bursts;
    auto& fired = g_sealEndSt.fired;
    auto& censusComplete = g_sealEndSt.censusComplete; auto& boundAt = g_sealEndSt.boundAt;
    auto& sid = g_sealEndSt.sid;
    auto& lastClose = g_sealEndSt.lastClose;
    auto& lastBurstOwner = g_sealEndSt.lastBurstOwner; auto& ownerOrder = g_sealEndSt.ownerOrder;
    auto& thrownHit = g_sealEndSt.thrownHit;
    if (on != (sess > 0)) {
        // report #22: learn only from a form the seal itself finished (it despawned). 20:02:04.48 a form cut by a capture-change after 1.7 s
        // wrote [SealDur] 16127=1717 (was 2140, also from a cut form) and the next use smoked its exit 1.5 s in, mid-attack. Stored per-core
        // timings ([SealDur], [SealLastHit]) are no longer written or used (human #61089/#61094: no learned timings); the end comes from
        // THIS form's live hit bursts. Learn a minimum only at natural/terminal completion with readable samples; cut forms cannot lower it.
        const bool complete = !on && !strcmp(g_fh4EndWhy, "seal-despawn");
        // TASK #135613: a full form (the seal ended it by its own despawn) gives this core's attack duration for SealExitEndPct
        // human #143437: a form sped up after its last hit did not play at one known speed: its duration is not learned
        SeLearnDur(complete);
        if (seal && sid && !fired && complete && censusComplete && boundAt > 0 && SealLastHitUnsped(sess, lastClose))  // TASK #144038
            SealLastHitNote(sid, lastClose, boundAt - sess, "own despawn");  // TASK #136328
        if (!on && seal && sid && !fired && !complete)
            Log("SealEndOnHit core %X: form ended by %s after %.3f s with %d bursts - not a complete form, nothing learned", sid, g_fh4EndWhy,
                Now() - sess, bursts);
        if (seal && sid && !fired && bursts > 0 && complete && censusComplete) {  // the seal finished the form by itself: learn this core's burst count
            // TASK #145111: no identity re-read here: the seal has despawned and its memory can be reused (F2527 Jailer Oni use 1 learned
            // nothing, use 2 did); every tick of the form already checked it (a mismatch clears censusComplete)
            const int had = SealHitsFor(sid);
            if (!had || bursts < had) {
                CoreIniSet(SecHits(), sid, bursts);
                Log("SealEndOnHit learn core %X: %d hit bursts (was %d) -> [%ls]", sid, bursts, had, SecHits());
            }
            SealFullMinNote(sid, bursts, "own despawn"); SealFullMaxNote(sid, bursts, "own despawn"); SealFullLowNote(sid, bursts, "own despawn");  // TASK #142009 min, #142146 max, #142184 low
            SealHelperLastLearn(sid, lastBurstOwner, "seal despawn");
            SealHelperSpawnsLearn(sid, (int)thrownHit.size(), ownerOrder, "seal despawn");
        }
        if (const uint64_t ts = g_tailSeal.load(); ts && ts != g_ghostSeal.load()) {
            g_tailSeal.store(0);
            Log("SealTailSpeed: form over, seal %llX back to normal speed t=%.3f", (unsigned long long)ts, Now());
        }
        SeResetState(on);
    }
}
// SealEndBind helpers (split #163508)
static __forceinline void SealTransDumpLog(const uint64_t& seal, const uint32_t& sid) {
    SdhQueue tq; SealQueueRead(seal, tq);
    Log("SealTransDump core %X act %X f%.1f: ok %d, %d transitions%s, link %X, reserved %llX", sid, tq.act, tq.frame, tq.ok, tq.nt, tq.listCut ? " (cut)" : "",
        tq.link, (unsigned long long)tq.resv);
    for (int i = 0; i < tq.nt && i < SDH_TR_MAX; ++i) {
        const SdhTrans& r = tq.t[i];
        Log("SealTransDump core %X t%d: kind %u enabled %d remap %d window f%d..f%d targets %X/%u %X/%u %X/%u %X/%u %X/%u %X/%u", sid, i, r.kind, r.enabled,
            r.remap, r.start, r.end, r.tgt[0], r.w[0], r.tgt[1], r.w[1], r.tgt[2], r.w[2], r.tgt[3], r.w[3], r.tgt[4], r.w[4], r.tgt[5], r.w[5]);
    }
}
bool SealEndBind(double now, bool liveEnd) {
    auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal; auto& bursts = g_sealEndSt.bursts; auto& want = g_sealEndSt.want;
    auto& speedWant = g_sealEndSt.speedWant; auto& liveTab = g_sealEndSt.liveTab; auto& sdh = g_sealEndSt.sdh;
    auto& censusComplete = g_sealEndSt.censusComplete; auto& boundAt = g_sealEndSt.boundAt; auto& sid = g_sealEndSt.sid;
    auto& boundId = g_sealEndSt.boundId; auto& sources = g_sealEndSt.sources; auto& shape = g_sealEndSt.shape;
    auto& shapeOk = g_sealEndSt.shapeOk; auto& helperSpawns = g_sealEndSt.helperSpawns;
    if (!seal && g_fh4.seal) {
        seal = g_fh4.seal; boundAt = now;
        uint32_t k = 0;
        if (!Rd(seal, k) || !(k >> 4)) { seal = 0; censusComplete = false; return true; }
        boundId = k >> 4; sid = boundId; want = SealHitsFor(sid); // spawned actor is authoritative, never the latest pad event
        if (const int dm = g_sealHitsData.load(); dm > 0) {  // TASK #135148: count from game data, before the first use
            // TASK #146620: the first form of each core this session dumps its action file, the bound action's raw rows and its live
            // transition list (SealRowDump / SealTransDump), so one use proves where its hits and its move end come from.
            auto& dumped = g_sealEndSt.dumped; const bool dump = dumped.insert(sid).second;
            char dd[320]; g_sdhDumpAll = dump; const int learned = want, data = SealDataHits(seal, sid, dd, sizeof dd); g_sdhDumpAll = false;
            if (dump) {
                SealTransDumpLog(seal, sid);
            }
            // live #135148 (13:19, 5129B): data 1 < learned 2, the second burst came from a helper actor, the form ended 1.79 s in with the
            // attack still going. Data never lowers a learned count; a data-only count is dropped when a helper actor joins (below).
            sdh.Bind(learned, data, dm);
            shape = g_sdhLastRead; shapeOk = g_sdhLastReadOk;  // TASK #135803 (read before any helper read overwrites it)
            liveTab = g_sdhLastReadOk ? g_sdhLive : SdhLiveTab{};  // TASK #146322 (same read; a helper read overwrites g_sdhLive)
            want = sdh.want;
            Log("SealHitsData core %X: data %d%s, learned %d -> want %d (%s)", sid, data, data > 0 ? "" : data == 0 ? " (not certain)" : " (unread)",
                learned, want, dd);
            // #135408: helper actors noted BEFORE the seal bound (spawn callbacks precede the bind) are in sources already: read them now.
            for (const uint64_t actor : sources) SealHelperDataJoin(actor, "before bind");
        }
        speedWant = g_sealHitsData.load() > 0 ? sdh.want : want;  // regression #146695: a helper join before bind already zeroed want
        if (liveEnd) want = 0;  // TASK #146322: no count ends the form (the counts above only log); SdhLiveDone below decides
        SealHelperLastBind(sid);  // #108262: one ini read per form
        helperSpawns = SealHelperSpawnsFor(sid);  // TASK #146170
        ScUseBind(sid, want, sdh.fromData, g_sealHitsData.load() > 0 ? sdh.sealData : -1, g_sealHitsData.load() > 0 ? sdh.learned : want, helperSpawns);  // TASK #146237
        SealExitReplayBound(now);
        g_fhFaceReq.store(true);
        CoreTplBind(sid, sess);
        Log("SealEndOnHit seal=%llX core %X bound %.3f s after the press, %d bursts seen so far: %d hit bursts known%s", (unsigned long long)seal, sid, now - sess,
            bursts, want, want ? " - live last-burst exit timing" : " - no future burst count in live collision pool; idle fallback");
    }
    return false;
}
void SealEndFrameState(double now, int exitAtLastHitMs, int efFrame, bool& frameDue) {
    auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal; auto& bursts = g_sealEndSt.bursts; auto& want = g_sealEndSt.want;
    auto& sdh = g_sealEndSt.sdh; auto& open = g_sealEndSt.open; auto& sid = g_sealEndSt.sid; auto& shape = g_sealEndSt.shape;
    auto& shapeOk = g_sealEndSt.shapeOk; auto& efSeen = g_sealEndSt.efSeen; auto& efMissed = g_sealEndSt.efMissed;
    auto& efReachT = g_sealEndSt.efReachT; auto& efState = g_sealEndSt.efState;
    if (seal && efFrame != efState) {
        if (efState != -2 || efFrame >= 0)
            Log("SealEndFrame core %X: %s (data %d, learned %d, want %d, helper data %d, chain last act %X, last window opens f%d, burst starts f%d%s%s%s)", sid,
                efFrame >= 0 ? "frame exit armed, the live count only logs" : "frame exit off, live count decides", sdh.sealData, sdh.learned, want, sdh.helperData,
                shapeOk && shape.lastIdx >= 0 ? shape.ids[shape.lastIdx] : 0xFFFF, shapeOk ? (int)shape.lastStart : -1, shapeOk ? (int)shape.lastBurstStart : -1,
                shapeOk && !shape.certain() ? ", not certain" : "", shapeOk && shape.loopHits ? ", loops" : "", shapeOk && shape.cut ? ", chain cut" : "");
        efState = efFrame;
    }
    if (efFrame >= 0) {
        SieSample es; SieRead(seal, es);
        const uint16_t lastAct = shape.ids[shape.lastIdx];
        if (es.act == lastAct) efSeen = true;
        if (efReachT < 0 && SdhEndFrameReached(shape, efFrame, es.act, es.f)) {
            efReachT = now;
            Log("SealEndFrame core %X: last window opens f%d, seal at f%.1f in act %X -> exit (%.3f s after the press, live burst %d/%d %s)", sid, efFrame, es.f,
                es.act, now - sess, bursts, want, open ? "open" : "closed");
        } else if (efReachT < 0 && efSeen && es.act != lastAct && es.act != 0xFFFFFFFF) {
            efMissed = true;
            Log("SealEndFrame core %X: seal left act %X for %X at f%.1f before f%d - live count decides (burst %d/%d) t=%.3f", sid, lastAct, es.act, es.f, efFrame,
                bursts, want, now);
        }
        // TASK #145804 (pc2 #145767, Main PC 83-run 13:25/13:26: A2ACB and CEF83 'NO HITS' every use): bound in C53, map 'C53 > idle' with
        // one window f20..f900; the frame exit fired at f20 with 0/1 live bursts and SealEndMinMs held it, then the seal played C56 (not
        // in the map, its real hit window f65) and the hold ended the form before that hit. Once the seal plays an action the map does not
        // name before the live count reaches the wanted count, the reached frame proves nothing: the live count (and the map SealExitZero
        // rebuilds from the live action) decides, as when the seal leaves before the frame. Of 24 frame-exit cores in that run only these 2.
        if (efReachT >= 0 && !efMissed && bursts < want && SdhNeedsRemap(shapeOk, shape, es.act)) {
            efMissed = true; efReachT = -1;
            Log("SealEndFrame core %X: seal plays act %X outside the mapped chain before its hit (burst %d/%d) - frame exit dropped, live count decides t=%.3f",
                sid, es.act, bursts, want, now - sess);
        }
        frameDue = !efMissed && efReachT >= 0 && now - efReachT >= (exitAtLastHitMs > 0 ? exitAtLastHitMs : 0) / 1000.0;
    }
}
// SealEndZeroRule helpers (split #162824)
static __forceinline void SealZeroWant0Note(double now) {
    auto& sess = g_sealEndSt.sess;
    auto& want = g_sealEndSt.want;
    auto& sid = g_sealEndSt.sid;
    auto& zmapLive = g_sealEndSt.zmapLive;
    auto& zWant0Sess = g_sealEndSt.zWant0Sess;
    if (zmapLive && want <= 0 && zWant0Sess != sess) {
        zWant0Sess = sess;
        Log("SealExitZero core %X: map rebuilt from the live action, hit count unknown (want %d) - no 0 ms proof, the yokai's own end decides t=%.3f",
            sid, want, now - sess);
    }
}
static __forceinline void SealZeroAgreeNote(double now, const bool zAgreed) {
    auto& sess = g_sealEndSt.sess;
    auto& want = g_sealEndSt.want;
    auto& sid = g_sealEndSt.sid;
    auto& zmapLive = g_sealEndSt.zmapLive;
    auto& zFullMin = g_sealEndSt.zFullMin;
    auto& zFullMax = g_sealEndSt.zFullMax;
    auto& zAgreeSaid = g_sealEndSt.zAgreeSaid;
    if (zmapLive && want > 0 && !zAgreed && !zAgreeSaid) {
        zAgreeSaid = true;
        Log("SealExitZero core %X: map rebuilt from the live action, complete forms land %d..%d (want %d) - no 0 ms proof in the source action, waits for the action to change t=%.3f",
            sid, zFullMin, zFullMax, want, now - sess);
    }
}
static __forceinline void SealZeroWhyNote(double now, const int why, const SieSample& zs, const uint64_t blocker) {
    auto& sess = g_sealEndSt.sess;
    auto& bursts = g_sealEndSt.bursts;
    auto& sid = g_sealEndSt.sid;
    auto& lastClose = g_sealEndSt.lastClose;
    auto& zeroWhy = g_sealEndSt.zeroWhy;
    auto& zmap = g_sealEndSt.zmap;
    if (why != zeroWhy) {
        zeroWhy = why;
        if (why == 2) Log("SealExitZero core %X: seal data done (act %X f%.1f, last source act %X f%u), hit %d closed at %.3f s - waits for source %llX to be gone t=%.3f",
                          sid, zs.act, zs.f, zmap.srcIdx >= 0 ? zmap.ids[zmap.srcIdx] : 0, zmap.srcEnd, bursts, lastClose, (unsigned long long)blocker, now - sess);
    }
}
static __forceinline void SealZeroFire(double now, bool lowConf, bool& fire, bool& zeroFire, const int why, const SieSample& zs) {
    auto& sess = g_sealEndSt.sess;
    auto& bursts = g_sealEndSt.bursts;
    auto& want = g_sealEndSt.want;
    auto& sid = g_sealEndSt.sid;
    auto& lastClose = g_sealEndSt.lastClose;
    auto& zmap = g_sealEndSt.zmap;
    auto& zmapLive = g_sealEndSt.zmapLive;
    if (!why) {
        fire = zeroFire = true;
        Log("SealExitZero core %X: last hitbox closed at %.3f s (hit %d, want %d%s), seal act %X f%.1f past its last source f%u in act %X%s, no thrown actor left - turning back %.3f s after the press (+%d ms)",
            sid, lastClose, bursts, want, lowConf ? ", count not certain" : "", zs.act, zs.f, zmap.srcEnd, zmap.srcIdx >= 0 ? zmap.ids[zmap.srcIdx] : 0,
            zmapLive ? " (map rebuilt from the live action)" : "", now - sess,
            (int)((now - sess - lastClose) * 1000.0));
    }
}
void SealEndZeroRule(double now, bool liveEnd, bool idleOnly, bool lowConf, bool poolOk, int n, bool minHeld, bool& fire, bool& zeroFire) {
    auto& seal = g_sealEndSt.seal; auto& bursts = g_sealEndSt.bursts; auto& want = g_sealEndSt.want;
    auto& open = g_sealEndSt.open; auto& boundAt = g_sealEndSt.boundAt; auto& sources = g_sealEndSt.sources;
    auto& lastClose = g_sealEndSt.lastClose; auto& srcAt = g_sealEndSt.srcAt; auto& zeroSeen = g_sealEndSt.zeroSeen;
    auto& zeroHit = g_sealEndSt.zeroHit; auto& zmap = g_sealEndSt.zmap;
    auto& zmapOk = g_sealEndSt.zmapOk; auto& zmapLive = g_sealEndSt.zmapLive; auto& zPassed = g_sealEndSt.zPassed;
    auto& zFullMin = g_sealEndSt.zFullMin; auto& zFullMax = g_sealEndSt.zFullMax;
    if (!liveEnd && g_exitZero.load() > 0 && (!fire || minHeld) && !idleOnly && seal && poolOk && !n && !open && bursts > 0 && lastClose > 0) {
        SieSample zs; SieRead(seal, zs);
        // TASK #141995: a rebuilt map needs a known hit count; say once per form when it cannot prove the end
        SealZeroWant0Note(now);
        const bool zAgreed = SdhCountAgreed(zFullMin, zFullMax, want);  // TASK #142184: zFullMin = [SealHitsFullLow*]
        SealZeroAgreeNote(now, zAgreed);
        int why = (zmapLive ? SdhRemapDone(zmapOk, zmap, zs.act, zs.f, zeroSeen, zPassed, bursts, want, zAgreed)
                            : SdhSealSourcesDone(zmapOk, zmap, zs.act, zs.f, zeroSeen, bursts, want)) ? 0 : 1;
        uint64_t blocker = 0;
        if (!why) {
            const uint64_t tbl = ActorTableGlobal();
            for (const uint64_t actor : sources) {
                if (!actor || actor == seal || actor == g_fh4.owner) continue;
                const auto at = srcAt.find(actor);
                const bool thrown = at != srcAt.end() && boundAt > 0 && at->second > boundAt;
                if (!thrown && !zeroHit.count(actor)) continue;  // a body part / standing object that never hit is not a hit source
                if (FormHideSealPresent(tbl, actor) != 0) { why = 2; blocker = actor; break; }  // still there (or unreadable): its hit can come
            }
        }
        SealZeroWhyNote(now, why, zs, blocker);
        SealZeroFire(now, lowConf, fire, zeroFire, why, zs);
    }
}
void SealEndNativeLearn(double now, bool poolOk, int n, bool fire) {
    auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal; auto& bursts = g_sealEndSt.bursts; auto& open = g_sealEndSt.open;
    auto& censusComplete = g_sealEndSt.censusComplete; auto& boundAt = g_sealEndSt.boundAt; auto& sid = g_sealEndSt.sid;
    auto& lastClose = g_sealEndSt.lastClose; auto& lastBurstOwner = g_sealEndSt.lastBurstOwner; auto& ownerOrder = g_sealEndSt.ownerOrder;
    auto& thrownHit = g_sealEndSt.thrownHit; auto& nativeLearnSess = g_sealEndSt.nativeLearnSess;
    if (seal && g_sieFireSeal == seal && g_sieNativeEnd && nativeLearnSess != sess && poolOk && censusComplete && sid && bursts > 0 &&
        SealTimingIdentityMatches(seal, sid)) {
        nativeLearnSess = sess;
        const int had = SealHitsFor(sid);
        const bool closedAll = !n && !open && lastClose > 0;
        if (closedAll && (!had || bursts < had)) {
            CoreIniSet(SecHits(), sid, bursts);
            Log("SealEndOnHit learn core %X: %d hit bursts (was %d) -> [%ls], attack complete at idle edge (%s, %s)",
                sid, bursts, had, SecHits(), g_sieWhy, fire ? "exit already fired this tick" : "idle fallback");
        }
        if (closedAll) { SealFullMinNote(sid, bursts, "idle edge"); SealFullMaxNote(sid, bursts, "idle edge"); SealFullLowNote(sid, bursts, "idle edge"); }  // TASK #142009 min, #142146 max, #142184 low
        // #108262: always visible in live logs, so an idle edge that falls between a helper and a later seal burst can be spotted
        Log("SealHelperLast core %X: native idle edge %.3f s after the press, %d bursts, owner order %s (S seal, H helper only) -> last %s",
            sid, now - sess, bursts, ownerOrder, lastBurstOwner == 1 ? "helper" : "seal");
        SealHelperLastLearn(sid, lastBurstOwner, "idle edge");
        SealHelperSpawnsLearn(sid, (int)thrownHit.size(), ownerOrder, "idle edge");  // like the owner flag: a helper still hitting at the edge needs no closed window (human 21:00:19, 3 bursts, cart mid-hit)  // #108189: the owner of the last burst needs no closed window
        // TASK #135613: the idle edge is the attack's live end: this core's duration for SealExitEndPct (memory only)
        if (boundAt > 0 && g_afterHitSpedSess.load() != sess) {  // regression #143747 / human #143437: not when sped after the last hit
            const int ms = (int)((now - boundAt) * 1000.0), was = g_sealDurs.Get(sid);
            Log("SealExitEndPct core %X: attack duration %d ms (bind -> idle edge, x1 %d ms, was %d)", sid, ms, g_sealDurs.Note(sid, ms, g_sealMul.load()), was);
        }
        if (boundAt > 0 && lastClose > 0 && SealLastHitUnsped(sess, lastClose))  // TASK #144038
            SealLastHitNote(sid, lastClose, boundAt - sess, "idle edge");  // TASK #136328
    }
}
void SealEndFire(double now, bool idleOnly, int exitAtLastHitMs, bool frameDue, bool atkOnly, bool helperDue, bool openDue) {
    auto& sxfSeal = g_sealEndSt.sxfSeal; auto& sxfAt = g_sealEndSt.sxfAt; auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal;
    auto& bursts = g_sealEndSt.bursts; auto& want = g_sealEndSt.want; auto& open = g_sealEndSt.open; auto& fired = g_sealEndSt.fired;
    auto& previous = g_sealEndSt.previous; auto& lastNew = g_sealEndSt.lastNew; auto& clusterOwners = g_sealEndSt.clusterOwners;
    auto& censusComplete = g_sealEndSt.censusComplete; auto& appearance = g_sealEndSt.appearance; auto& sid = g_sealEndSt.sid;
    auto& boundId = g_sealEndSt.boundId; auto& sourceSince = g_sealEndSt.sourceSince; auto& sources = g_sealEndSt.sources;
    auto& shape = g_sealEndSt.shape; auto& shapeOk = g_sealEndSt.shapeOk; auto& exitOpen = g_sealEndSt.exitOpen;
    auto& helpers = g_sealEndSt.helpers;
    fired = true;
    if (openDue && !idleOnly) Log("SealCover: core %X last burst %d/%d opened %.3f s after press, exit +%d ms (observed %.3f s, minimum %d ms)",
        sid, bursts, want, exitOpen, exitAtLastHitMs, now - sess, g_sealEndMinMs.load());
    if (g_sdHeld == seal && !openDue && !frameDue) { Log("SealEndOnHit: releasing held SealDefer request"); SealDeferRelease("last-hit"); return; }
    if (g_ghostOn.load() > 0) {  // pc #57569: end the form now, the seal runs on invisible (tail speed) until its own despawn
        // Copy the already-filtered state before the visible form resets; never replay exit effects.
        if (g_tailHitWatches.size() >= 8) {
            Log("SealTailHits: observer capacity reached; discard oldest without learning a terminal count");
            g_tailHitWatches.erase(g_tailHitWatches.begin());
        }
        SealTailHitWatch watch;
        watch.seal = seal; watch.player = g_fh4.owner; watch.sid = sid; watch.boundId = boundId; watch.sess = sess; watch.sourceSince = sourceSince;
        watch.previous = previous; watch.lastNew = lastNew; watch.clusterOwners = clusterOwners;
        watch.started = now; watch.bursts = watch.atExit = bursts; watch.open = open; watch.atkOnly = atkOnly; watch.census = censusComplete;
        for (const auto& a : appearance) watch.appearance.emplace(a.first, a.second.owner);
        watch.kids = sources;
        watch.chainCap = shapeOk && shape.certain() && shape.cut; watch.map = shape;  // TASK #145723
        g_tailHitWatches.push_back(watch);
        Log("SealTailHits core %X: watching after ghost exit from burst %d until despawn", sid, bursts);
        g_tailT0.store(now);
        if (g_tailMul.load() > 1.f && !helperDue) g_tailSeal.store(seal);  // #108161: helper exit, seal keeps its form speed
        g_ghostT.store(now);
        const bool smoke = SealExitCore(sid);
        int made = 0;
        if (smoke && g_ghostFadeMs > 0) {
            uint64_t sr = 0; float k6 = 1.f;
            g_ghostFade0 = Rd(seal + 0x20, sr) && sr && Rd(sr + 0x248, k6) && std::isfinite(k6) && k6 > 0.f ? k6 : 1.f;
            g_ghostFadeSeal.store(seal);
        } else g_ghostFadeSeal.store(0);
        if (smoke && g_sxfOn.load() > 0 && g_sxfN > 0) made = SealExitFxSpawn(g_sxfOwner == 1 ? seal : FkPlayer());
        int replay = smoke ? SealExitReplayQueue(seal, FkPlayer()) : 0;
        if (smoke) for (uint64_t actor : sources) if (actor && actor != seal && !(helperDue && helpers.count(actor))) {
            replay += SealExitReplayQueue(actor, actor, true);
            if (g_sxfOn.load()>0 && g_sxfN>0) made += SealExitFxSpawn(actor);
        }
        if (smoke) Log("SealExitReplay: %d start effects queued for the exit of core %X", replay, sid);
        const int hideMs = smoke && replay > 0 && g_coverOn.load() > 0 ? g_ghostHideMs.load() : 0;  // human #58146: smoke > yokai gone > player
        g_ghostHideAt.store(hideMs > 0 ? now + hideMs / 1000.0 : 0);
        g_ghostSeal.store(seal);
        std::vector<uint64_t> ghosts = sources;
        if (helperDue) ghosts.erase(std::remove_if(ghosts.begin(), ghosts.end(), [&](uint64_t a) { return a != seal && helpers.count(a); }), ghosts.end());
        if (std::find(ghosts.begin(),ghosts.end(),seal)==ghosts.end()) ghosts.push_back(seal);
        g_ghostKeepSpeed.store(helperDue);
        PressGhostBegin(ghosts,smoke);
        g_ghostKeepSpeed.store(false);
        GhostHideSeal(seal);
        const int revMs = g_revealMs.load() > hideMs ? g_revealMs.load() : hideMs;
        g_ghostReqAt.store(smoke && replay > 0 ? now + revMs / 1000.0 : 0);
        if (smoke) Log("SealCover: exit smoke now, yokai hidden in %d ms, player back in %d ms", hideMs, smoke && replay > 0 ? revMs : 0);
        g_ghostReq.store(seal);
        Log("SealEndOnHit seal=%llX core %X hit burst %d exit %.3f s after the press: ghost exit (seal hidden, form ends, tail x%.2f) exit smoke %s fade %d ms from %.3f fx %d/%d t=%.3f",
            (unsigned long long)seal, sid, bursts, now - sess, g_tailMul.load(), smoke ? "ON" : "off (core not in SealExitFxCore)", smoke ? g_ghostFadeMs : 0,
            g_ghostFade0, made, smoke && g_sxfOn.load() > 0 ? g_sxfN : 0, now);
        return;
    }
    if (g_sxfOn.load() > 0 && g_sxfN > 0) {  // pc #57269: shadow exit instead of the tail
        const uint64_t ow = g_sxfOwner == 1 ? seal : FkPlayer();
        const int made = SealExitFxSpawn(ow);
        sxfSeal = seal; sxfAt = now + g_sxfMs / 1000.0;
        Log("SealEndOnHit seal=%llX core %X last hit burst %d closed %.3f s after the press: exit fx %d/%d on %s %llX bone %d, despawn in %d ms t=%.3f",
            (unsigned long long)seal, sid, bursts, now - sess, made, g_sxfN, g_sxfOwner == 1 ? "seal" : "player", (unsigned long long)ow, g_sxfBone, g_sxfMs, now);
        return;
    }
    if (g_tailMul.load() > 1.f) {  // pc #57162: no early cut - the rest of the animation plays at x speed until the seal's natural end
        g_tailT0.store(now);
        g_tailSeal.store(seal);
        Log("SealEndOnHit seal=%llX core %X last hit burst %d closed %.3f s after the press: tail speedup x%.2f (ramp from x%.2f over %.0f ms) until its natural end t=%.3f",
            (unsigned long long)seal, sid, bursts, now - sess, g_tailMul.load(), g_sealMul.load() > 1.f ? g_sealMul.load() : 1.f, g_tailRampMs.load(), now);
        return;
    }
    const int ok = SealQueueDespawn(seal);
    Log("SealEndOnHit seal=%llX core %X last hit burst %d closed %.3f s after the press: despawn queued via 681E9C ok=%d t=%.3f", (unsigned long long)seal, sid,
        bursts, now - sess, ok, now);
}
// M12f step 3 (#160221): SealEndOnHitTick's per-tick locals of the collider-pool census, one object per tick.
struct OpenHitObj { uint64_t o, raw8, own; int slot; bool chain; };
struct SealTickLocals {
    int n = 0, body = 0, raw = 0, masked = 0, direct = 0, helper = 0, fresh = 0;
    std::set<uint64_t> current;
    std::map<uint64_t, int> actorRaw, freshActors;
    // human #146610 (Kasha stayed transformed 4 s after her throw): actorRaw also counts the colliders the actor already had at its bind /
    // spawn (appearance, masked) and plain body colliders. Those stay out while the yokai exists, so the live end read 'seal hit objects
    // still open' until idle on every use. actorHit counts only the hit objects the burst count counts (n).
    std::map<uint64_t, int> actorHit;
    // TASK #147156 (pc2 diag #147091: 310 of 321 objects that blocked the live end were projectile/effect objects, aid 0, hits 0, untimed
    // rows, open 0.5-1.4 s after the seal's last source frame): the hit objects of the actor's OWN body, not those it fired. A fired object
    // (obj+8 = projectile / effect, chain 325F40) lives on its own after the ghost exit (2B9A8 post-exit burst 17 at +4.124, ghost exit
    // +4.04), like a thrown helper; only the body's objects end with the form.
    std::map<uint64_t, int> actorBodyHit, actorFired;
    // TASK #147337 (pc2 #147336): a fired object still blocks while its row can still hit (SdhHitObjCanHit); actorFired keeps only the
    // fired objects with no hit left, actorFiredLive the ones that can still hit (493B / BEF02 / 2B9A8: they make the attack's later hits).
    std::map<uint64_t, int> actorFiredLive;
    // TASK #147060: the objects actorHit counts, kept for the live end's 'hit objects still open' diagnostic (SealEndLiveEnd)
    std::vector<OpenHitObj> openObjs;
    // TASK #147986: recorded fired entities with no collider open this tick that are still in the actor table (unreadable table = still
    // out: unread is not proof of 'no hit left'). An entity that left the table is dropped for the rest of the form.
    std::map<uint64_t, int> actorFiredOut;
};
void SealReadHitObj(uint64_t o, SdhHitObjDiag& d) {
    d.obj = o;
    if (Rd(o, d.shape) && d.shape) d.shapeOk = Rd(d.shape + 0x10, d.mask);
    Rd(o + 0xD4, d.d4); Rd(o + 0xD8, d.d8); Rd(o + 0x1E8, d.aid);
    if (Rd(o + 0xB0, d.h) && d.h) {
        d.hOk = Rd(d.h + 0xE4, d.hits); Rd(d.h + 0x13C, d.hbits);
        if (Rd(d.h, d.row) && d.row)
            d.rowOk = Rd(d.row + 0x08, d.start) && Rd(d.row + 0x0A, d.end) && Rd(d.row + 0x0C, d.len) && Rd(d.row + 0x10, d.power) &&
                      Rd(d.row + 0x12, d.elem) && Rd(d.row + 0x14, d.type) && Rd(d.row + 0x21, d.cap) && Rd(d.row + 0x48, d.r48);
    }
}
void SealEndPoolScan(SealTickLocals& tl, double now, bool poolOk, bool bindWindow, bool spawnWindow, bool atkOnly) {
    auto& n = tl.n; auto& body = tl.body; auto& raw = tl.raw; auto& masked = tl.masked; auto& direct = tl.direct; auto& helper = tl.helper;
    auto& fresh = tl.fresh; auto& current = tl.current; auto& actorRaw = tl.actorRaw; auto& freshActors = tl.freshActors;
    auto& actorHit = tl.actorHit; auto& actorBodyHit = tl.actorBodyHit; auto& actorFired = tl.actorFired;
    auto& actorFiredLive = tl.actorFiredLive; auto& openObjs = tl.openObjs; auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal;
    auto& previous = g_sealEndSt.previous; auto& appearance = g_sealEndSt.appearance; auto& sid = g_sealEndSt.sid;
    auto& sources = g_sealEndSt.sources; auto& pool = g_sealEndSt.pool; auto& firedSrc = g_sealEndSt.firedSrc;
    auto& firedKey = g_sealEndSt.firedKey; auto& hitBorn = g_sealEndSt.hitBorn; auto& chainSaid = g_sealEndSt.chainSaid;
    auto& readHitObj = SealReadHitObj;
    for (int i = 0; poolOk && i < kColliderPoolN; ++i) {
        const uint64_t o = pool[i];
        if (!o) continue;
        auto excluded = appearance.find(o);
        if (excluded != appearance.end()) excluded->second.seen = true; // preserve identity across owner/attack-data changes
        uint64_t own = 0;
        if (!Rd(o + 8, own) || !own || own == g_fh4.owner) continue;
        // TASK #142938 (human #142934: core 1's flames had a hitbox the count missed): [obj+8] can be a projectile / effect object;
        // resolve it to the firing character like the game's own hit apply (325F40), then test seal / helpers. No per-core list.
        bool viaChain = false;
        const uint64_t raw8 = own;
        const uint64_t res = HitOwnerMine(own, HoRd, [&](uint64_t a) {
            return (seal && a == seal) || std::find(sources.begin(), sources.end(), a) != sources.end(); }, &viaChain);
        bool mine = res != 0;
        if (mine) own = res;
        if (viaChain && g_chainHitLines < 48 && chainSaid.insert(o).second) {
            ++g_chainHitLines;
            Log("SealHitChain core %X +%.3f collider %llX owner %llX -> %s %llX (projectile/effect counted)", sid, now - sess,
                (unsigned long long)o, (unsigned long long)raw8, own == seal ? "seal" : "helper", (unsigned long long)own);
        }
        if (mine) ++actorRaw[own];
        if (mine && (bindWindow || spawnWindow) && excluded == appearance.end())
            excluded = appearance.emplace(o, AppearCollider{own, true}).first;
        if (mine && atkOnly) {  // body collider (no attack data, no attack id) = not a hit
            if (IsBodyCollider(o)) { ++body; mine = false; }
        }
        if (mine) {
            ++raw;
            if (excluded != appearance.end()) { ++masked; }
            else {
                ++n; ++actorHit[own]; if (own == seal) ++direct; else ++helper;
                if (!viaChain) ++actorBodyHit[own];
                else {
                    SdhHitObjDiag fd; readHitObj(o, fd); const bool canHit = SdhHitObjCanHit(fd);
                    ++(canHit ? actorFiredLive : actorFired)[own];
                    if (canHit && raw8 != own) {  // TASK #147986: this entity can fire again; #148163: its registry key is read while its collider is open
                        firedSrc[raw8] = own; uint64_t k = 0; if (!firedKey.count(raw8) && Rd(raw8, k)) firedKey[raw8] = k; }
                }
                openObjs.push_back(OpenHitObj{o, raw8, own, i, viaChain}); hitBorn.emplace(o, now);
                current.insert(o); if (!previous.count(o)) { ++fresh; ++freshActors[own]; }
            }
        }
    }
}
// SealEndLiveEnd helpers (split #163783)
static __forceinline void SealLiveWhyLog(const int ld, const SdhQueue& lq, const char (&lw)[200], int& liveWhy, uint32_t& liveAct, const uint32_t& sid, const int& bursts, const double now, const double& sess) {
    liveWhy = ld; liveAct = lq.act;
    Log("SealLiveEnd core %X: %s | act %X f%.1f, reserved %llX%s, list %d%s, link %X, bursts %d t=%.3f", sid, lw, lq.act, lq.frame,
        (unsigned long long)lq.resv, lq.held ? " (held)" : "", lq.nt, lq.listCut ? " cut" : "", lq.link, bursts, now - sess);
}
void SealEndLiveEnd(SealTickLocals& tl, double now, bool liveEnd, bool idleOnly, bool poolOk, int firedCanHit, bool lastThrown, bool& fire, bool& zeroFire) {
    auto& actorBodyHit = tl.actorBodyHit; auto& actorFired = tl.actorFired; auto& actorFiredLive = tl.actorFiredLive;
    auto& openObjs = tl.openObjs; auto& actorFiredOut = tl.actorFiredOut; auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal;
    auto& bursts = g_sealEndSt.bursts; auto& liveTab = g_sealEndSt.liveTab; auto& boundAt = g_sealEndSt.boundAt; auto& sid = g_sealEndSt.sid;
    auto& sources = g_sealEndSt.sources; auto& lastOpen = g_sealEndSt.lastOpen; auto& srcAt = g_sealEndSt.srcAt;
    auto& hitBorn = g_sealEndSt.hitBorn; auto& afterHitBursts = g_sealEndSt.afterHitBursts; auto& zeroHit = g_sealEndSt.zeroHit;
    auto& readHitObj = SealReadHitObj;
    auto& liveSess = g_sealEndSt.liveSess; auto& liveWhy = g_sealEndSt.liveWhy; auto& liveAct = g_sealEndSt.liveAct;
    if (liveSess != sess) { liveSess = sess; liveWhy = -1; liveAct = 0xFFFFFFFF; }
    if (liveEnd && seal && !fire && !idleOnly && poolOk) {
        SdhQueue lq; SealQueueRead(seal, lq);
        char lw[200];
        int ld = liveTab.n > 0 ? SdhLiveDone(liveTab, lq.act, SealHitFrame(seal, lq.frame), lq, lw, sizeof lw) : SDH_LD_UNREAD;  // TASK #146620: hit rows on the clip clock
        if (liveTab.n <= 0) snprintf(lw, sizeof lw, "the seal's action file was not read at bind");
        uint64_t blocker = 0;
        const bool stateDone = !ld;  // the seal's own state has no hit left to play
        if (!ld) {
            const auto me = actorBodyHit.find(seal); const auto mf = actorFiredLive.find(seal);
            if (me != actorBodyHit.end() && me->second > 0) { ld = 100; blocker = seal; snprintf(lw, sizeof lw, "seal hit objects still open"); }
            else if (mf != actorFiredLive.end() && mf->second > 0) {
                ld = 100; blocker = seal; snprintf(lw, sizeof lw, "%d fired projectile/effect objects of the seal can still hit", mf->second); }
            else if (actorFiredOut.count(seal) && actorFiredOut[seal] > 0) {  // TASK #147986
                ld = 100; blocker = seal; snprintf(lw, sizeof lw, "%d fired projectile/effect entities of the seal are still out (they fire again)", actorFiredOut[seal]); }
        }
        if (!ld) for (const uint64_t actor : sources) {
            if (!actor || actor == seal || actor == g_fh4.owner || !zeroHit.count(actor)) continue;
            const auto at = srcAt.find(actor);
            if (at != srcAt.end() && boundAt > 0 && at->second > boundAt) continue;  // thrown helper: out, stays visible
            const auto ar = actorBodyHit.find(actor); const auto af = actorFiredLive.find(actor);
            if (ar != actorBodyHit.end() && ar->second > 0) { ld = 101; blocker = actor; snprintf(lw, sizeof lw, "body part %llX hit objects still open", (unsigned long long)actor); break; }
            if (af != actorFiredLive.end() && af->second > 0) {
                ld = 101; blocker = actor; snprintf(lw, sizeof lw, "body part %llX fired objects can still hit", (unsigned long long)actor); break; }
            if (actorFiredOut.count(actor) && actorFiredOut[actor] > 0) {  // TASK #147986
                ld = 101; blocker = actor; snprintf(lw, sizeof lw, "body part %llX fired entities are still out", (unsigned long long)actor); break; }
        }
        if (!ld && bursts <= 0) { ld = 102; snprintf(lw, sizeof lw, "no hit yet this form"); }
        // TASK #147060 (diagnostic only): which objects keep the live end blocked. Each blocking object once when it first blocks, then the
        // whole blocking set again every 500 ms while the block lasts (its hit count / row can change), at most 8 dumps and 48 lines a form.
        auto& dumpSess = g_sealEndSt.dumpSess; auto& dumpAt = g_sealEndSt.dumpAt; auto& dumps = g_sealEndSt.dumps; auto& dumpLines = g_sealEndSt.dumpLines; auto& dumpSaid = g_sealEndSt.dumpSaid;
        if (dumpSess != sess) { dumpSess = sess; dumpAt = -1; dumps = 0; dumpLines = 0; dumpSaid.clear(); }
        if ((ld == 100 || ld == 101) && blocker) {
            bool newObj = false;
            for (const auto& h : openObjs) if (h.own == blocker && !dumpSaid.count(h.o)) newObj = true;
            const bool again = dumpAt >= 0 && now - dumpAt >= 0.5;
            if ((newObj || again) && dumps < 8 && dumpLines < 48) {
                ++dumps; dumpAt = now; int k = 0;
                for (const auto& h : openObjs) {
                    if (h.own != blocker || dumpLines >= 48) continue;
                    SdhHitObjDiag d; readHitObj(h.o, d); d.raw8 = h.raw8; d.own = h.own; d.slot = h.slot; d.chain = h.chain;
                    const auto hb = hitBorn.find(h.o); d.age = hb != hitBorn.end() ? (float)(now - hb->second) : -1.f;
                    char ol[400]; SdhHitObjLine(d, ol, sizeof ol);
                    Log("SealLiveEnd open core %X dump %d #%d %s: %s | seal act %X f%.1f, bursts %d, last open %.3f t=%.3f", sid, dumps, k++,
                        dumpSaid.insert(h.o).second ? "new" : "still", ol, lq.act, lq.frame, bursts, lastOpen, now - sess);
                    ++dumpLines;
                }
            }
        }
        if (ld != liveWhy || (ld && lq.act != liveAct)) {
            SealLiveWhyLog(ld, lq, lw, liveWhy, liveAct, sid, bursts, now, sess);
        }
        // human #146609 ('I want the speed up applying for sure'): with the live end the hit count is 0 (want), so FormAfterHitSpeed above
        // never armed. Same rule from the live state: the seal has no hit left to play, a hit landed, and its last hit object is out
        // (closed or no new object for 150 ms, lastThrown) but still open -> the form plays at FormAfterHitSpeed until it turns back.
        // A later burst undoes it and re-arms, as above (#143512). Every core, no count.
        if (stateDone && (ld == 100 || ld == 101) && bursts > 0 && lastThrown && !firedCanHit && g_afterHitMul.load() > 1.f && g_fh4.owner &&
            seal == g_fh4.seal && g_afterHitSess.load() != sess) {
            ScUseAfterHit(now);
            g_afterHitT0.store(now); g_afterHitFormT.store(g_fh4.started); g_afterHitSess.store(sess); g_afterHitSpedSess.store(sess); g_afterHitSeal.store(seal); afterHitBursts = bursts;
            Log("FormAfterHit core %X: live state has no hit left, hit %d is out (%s) - form plays at x%.2f until it turns back (ramp %.0f ms) t=%.3f",
                sid, bursts, lw, (double)g_afterHitMul.load(), (double)g_tailRampMs.load(), now);
        }
        if (!ld) {
            fire = zeroFire = true;
            int fired = 0; for (const auto& f : actorFired) fired += f.second;
            char fw[96] = "";
            if (fired > 0) snprintf(fw, sizeof fw, ", %d fired projectile/effect objects with no hit left stay open (they outlive the form)", fired);
            Log("SealLiveEnd core %X: attack over from live state (%s), %d bursts - turning back %.3f s after the press%s", sid, lw, bursts, now - sess, fw);
        }
        (void)blocker;
    }
}
// M12f step 4 (#160318): more SealEndOnHitTick blocks, moved verbatim (tick locals as parameters, state and tick locals bound by name).
void SealEndNoteSources(double now) {
    auto& seal = g_sealEndSt.seal; auto& boundAt = g_sealEndSt.boundAt; auto& sid = g_sealEndSt.sid;
    auto& sourceSince = g_sealEndSt.sourceSince; auto& sources = g_sealEndSt.sources; auto& srcAt = g_sealEndSt.srcAt;
    // Retain every noted actor from this press, including actors preceding the bound seal.
    for (int k = 0; k < 8; ++k) {
        const uint64_t actor = g_sehKid[k];
        if (!actor || actor == g_fh4.owner || g_sehKidT[k] < sourceSince || g_sehKidT[k] > now) continue;
        if (std::find(sources.begin(), sources.end(), actor) == sources.end()) {
            sources.push_back(actor);
            // live #135318: 5129B's real hit comes from an actor the seal spawns (65A8A8). Its hits are in ITS loaded action data: read it the
            // same way and add it. Not certain / unreadable -> the data count is dropped (learned count or idle fallback).
            SealHelperDataJoin(actor, "spawn");
            srcAt.emplace(actor, g_sehKidT[k]);
            Log("SealHitSource core %X actor=%llX spawn=%.3f snapshot=%.3f bound=%llX set=%s", sid,
                (unsigned long long)actor, g_sehKidT[k], sourceSince, (unsigned long long)seal, !boundAt || g_sehKidT[k] <= boundAt ? "body" : "thrown");
        }
    }
    if (g_hitSourceSnapshot == sourceSince) for (const auto& entry : g_pressHitSources) {
        if (entry.at < sourceSince || entry.at > now || entry.actor == g_fh4.owner) continue;
        if (std::find(sources.begin(), sources.end(), entry.actor) == sources.end()) {
            sources.push_back(entry.actor);
            SealHelperDataJoin(entry.actor, "press source");  // #135408: this list's helpers were never read
            srcAt.emplace(entry.actor, entry.at);
            Log("SealHitSource core %X actor=%llX spawn=%.3f snapshot=%.3f bound=%llX set=%s", sid,
                (unsigned long long)entry.actor, entry.at, sourceSince, (unsigned long long)seal, !boundAt || entry.at <= boundAt ? "body" : "thrown");
        }
    }
    if (seal) for (const uint64_t actor : sources) SealSetLinkProbe(actor);  // TASK #137052, log only
}
void SealEndSettle(double now, int nowMs, int endAtMs, bool& endHold) {
    auto& sess = g_sealEndSt.sess; auto& bursts = g_sealEndSt.bursts; auto& want = g_sealEndSt.want; auto& open = g_sealEndSt.open;
    auto& sid = g_sealEndSt.sid; auto& shape = g_sealEndSt.shape; auto& shapeOk = g_sealEndSt.shapeOk;
    auto& lastClose = g_sealEndSt.lastClose;
    // TASK #135803: every hit the game data allows is in and closed for SealExitSettleMs -> the attack is over, no idle wait to EndPct
    if (endHold && SdhHitsSettled(shapeOk, shape, bursts, want, open, (int)(lastClose * 1000.0), nowMs, g_exitSettleMs.load())) {
        endHold = false;
        auto& settleLogged = g_sealEndSt.settleLogged;
        if (settleLogged != sess) {
            settleLogged = sess;
            Log("SealExitSettle core %X: hit %d/%d closed at %.3f s, data minimum %d (own %d, spawns %d, untimed %d) - hold released %.3f s after the press (EndPct exit was %.3f s)",
                sid, bursts, want, lastClose, SdhMinBursts(shape), shape.bursts, shape.spawns, shape.untimed, now - sess, endAtMs / 1000.0);
        }
    }
}
void SealEndEarlySmoke(bool natural, double now, bool idleOnly, bool atOpen, bool& endHold) {
    auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal; auto& bursts = g_sealEndSt.bursts; auto& want = g_sealEndSt.want;
    auto& open = g_sealEndSt.open; auto& sid = g_sealEndSt.sid; auto& earlySess = g_sealEndSt.earlySess; auto& earlyN = g_sealEndSt.earlyN;
    auto& lastClose = g_sealEndSt.lastClose;
    if (natural && !idleOnly && !atOpen) {
        // human #61113/#61119: with a known hit count the smoke starts at THIS form's real last close, never from a learned time
        const bool lastDone = want && bursts >= want && !open && lastClose > 0 && !endHold;  // TASK #135613
        const int endMs = lastDone ? (int)(lastClose * 1000.0) + g_lastHitGraceMs.load() : 0;
        if (endMs && earlySess != sess && SealExitCore(sid) && (lastDone || (now - sess) * 1000.0 >= endMs - g_exitLeadMs.load())) {
            earlySess = sess;
            earlyN = SealExitReplayQueue(seal, FkPlayer());
            Log("SealCover: exit smoke %.3f s after the press, form ends at %.3f s (last hit %d/%d closed + %d ms), %d effects", now - sess,
                endMs / 1000.0, bursts, want, g_lastHitGraceMs.load(), earlyN);
        }
    }
}
void SealEndCensusReset(SealTickLocals& tl, bool& poolOk) {
    auto& actorRaw = tl.actorRaw; auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal; auto& appearance = g_sealEndSt.appearance;
    auto& sources = g_sealEndSt.sources;
    // TASK #147986 (pc2 FAIL #147986 on 8f82e0cc: 493B ended at 4 of 9 bursts with 'nothing open'): a fired projectile / effect entity
    // ([collider+8], type 4 / 2 / 6) fires a NEW collider for each of its hits (493B: entity 1AB1C0DA1F0 fired colliders at +1.32 and
    // +1.44 s, the tail bursts 5-6 came after the pool had drained to 1 dead object). Between two hits none of its colliders is open, so
    // the pool alone reads 'no hit left'. Every entity that fired a collider that can hit is kept for the form (owner = firing actor);
    // while it is still in the actor table it can fire again and blocks like an open collider. Gone from the table = its hits are over.
    auto& firedSrcSess = g_sealEndSt.firedSrcSess; auto& firedSrc = g_sealEndSt.firedSrc; auto& firedKey = g_sealEndSt.firedKey; auto& firedSrcSaid = g_sealEndSt.firedSrcSaid;
    if (firedSrcSess != sess) { firedSrcSess = sess; firedSrc.clear(); firedKey.clear(); firedSrcSaid.clear(); }
    auto& hitBornSess = g_sealEndSt.hitBornSess; auto& hitBorn = g_sealEndSt.hitBorn;  // first tick each counted object was seen this form
    auto& chainSaid = g_sealEndSt.chainSaid;  // TASK #147060: SealHitChain once per collider per form (48 lines of one Yasha collider starved every later core)
    if (hitBornSess != sess) { hitBornSess = sess; hitBorn.clear(); chainSaid.clear(); g_chainHitLines = 0; }
    for (uint64_t actor : sources) actorRaw[actor] = 0;
    if (seal) actorRaw[seal] = 0;
    if (poolOk) for (auto& entry : appearance) entry.second.seen = false;
}
void SealEndCensusLog(SealTickLocals& tl, double now, bool& poolOk) {
    auto& n = tl.n; auto& body = tl.body; auto& raw = tl.raw; auto& masked = tl.masked; auto& direct = tl.direct; auto& helper = tl.helper;
    auto& current = tl.current; auto& actorRaw = tl.actorRaw; auto& sess = g_sealEndSt.sess; auto& appearance = g_sealEndSt.appearance;
    auto& prevRaw = g_sealEndSt.prevRaw; auto& prevMasked = g_sealEndSt.prevMasked; auto& censusLines = g_sealEndSt.censusLines;
    auto& sid = g_sealEndSt.sid; auto& sourceSince = g_sealEndSt.sourceSince; auto& sourceCensus = g_sealEndSt.sourceCensus;
    auto& hitBorn = g_sealEndSt.hitBorn;
    if (poolOk) {
        for (auto a = appearance.begin(); a != appearance.end();) {
            if (!a->second.seen) a = appearance.erase(a); else ++a;
        }
        for (auto b = hitBorn.begin(); b != hitBorn.end();) { if (!current.count(b->first)) b = hitBorn.erase(b); else ++b; }  // TASK #147060
        if ((raw != prevRaw || masked != prevMasked) && censusLines < 64) {
            Log("SealHitPool core %X +%.3f raw=%d appearance=%d attack=%d seal=%d helper=%d body=%d", sid,
                now - sess, raw, masked, n, direct, helper, body);
            ++censusLines;
        }
        prevRaw = raw; prevMasked = masked;
        for (const auto& a : actorRaw) {
            auto prior = sourceCensus.find(a.first);
            if (prior == sourceCensus.end() || prior->second != a.second)
                Log("SealHitSource census core %X actor=%llX +%.3f raw=%d", sid,
                    (unsigned long long)a.first, now - sourceSince, a.second);
        }
        sourceCensus = actorRaw;
    }
}
void SealEndFiredScan(SealTickLocals& tl, double now, bool& poolOk) {
    auto& openObjs = tl.openObjs; auto& actorFiredOut = tl.actorFiredOut; auto& sess = g_sealEndSt.sess; auto& sid = g_sealEndSt.sid;
    auto& firedSrc = g_sealEndSt.firedSrc; auto& firedKey = g_sealEndSt.firedKey; auto& firedSrcSaid = g_sealEndSt.firedSrcSaid;
    if (poolOk && !firedSrc.empty()) {
        std::set<uint64_t> openNow; for (const auto& h : openObjs) if (h.chain) openNow.insert(h.raw8);
        for (auto f = firedSrc.begin(); f != firedSrc.end();) {
            const auto fk = firedKey.find(f->first);
            const int in = ObjRegPresent(f->first, fk != firedKey.end() ? fk->second : 0);  // TASK #148163: object registry, not the actor table
            if (firedSrcSaid.insert(f->first).second)
                Log("SealFiredSrc core %X +%.3f entity %llX -> %llX fired a collider that can hit, registry %d (1 in, 0 gone, -1 unread)", sid,
                    now - sess, (unsigned long long)f->first, (unsigned long long)f->second, in);
            if (in == 0 && !openNow.count(f->first)) {
                Log("SealFiredSrc core %X +%.3f entity %llX left the object registry - its hits are over", sid, now - sess, (unsigned long long)f->first);
                f = firedSrc.erase(f); continue;
            }
            if (!openNow.count(f->first)) ++actorFiredOut[f->second];
            ++f;
        }
    }
}
void SealEndBurstOpen(SealTickLocals& tl, double now, bool& poolOk, bool newSource, int dataWindows, bool reopen, bool newCluster) {
    auto& n = tl.n; auto& masked = tl.masked; auto& fresh = tl.fresh; auto& current = tl.current; auto& freshActors = tl.freshActors;
    auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal; auto& bursts = g_sealEndSt.bursts; auto& want = g_sealEndSt.want;
    auto& previous = g_sealEndSt.previous; auto& lastNew = g_sealEndSt.lastNew; auto& clusterOwners = g_sealEndSt.clusterOwners;
    auto& sid = g_sealEndSt.sid; auto& sourceSince = g_sealEndSt.sourceSince; auto& lastOpen = g_sealEndSt.lastOpen;
    auto& lastBurstOwner = g_sealEndSt.lastBurstOwner; auto& ownerOrder = g_sealEndSt.ownerOrder; auto& ownerLen = g_sealEndSt.ownerLen;
    if (reopen && now < lastNew + 0.150 && !newSource) Log("SealEndOnHit core %X: window re-opened %.3f s after the press inside the merge time - counted as burst %d (want %d, data windows %d)", sid, now - sess, bursts + 1, want, dataWindows);
    if (poolOk) {
        if (newCluster) clusterOwners.clear();
        for(const auto& a:freshActors) if(a.second>0) clusterOwners.insert(a.first);
    }
    if (poolOk) { if (fresh) lastNew = now; previous.swap(current); }
    if (newCluster) {
        ++bursts; lastOpen = now - sess;
        { auto me = freshActors.find(seal); lastBurstOwner = !seal || (me != freshActors.end() && me->second > 0) ? 2 : 1; }  // unbound seal = cannot prove helper-only
        if (ownerLen < 32) { ownerOrder[ownerLen++] = lastBurstOwner == 1 ? 'H' : 'S'; ownerOrder[ownerLen] = 0; }
        ScUseBurst(bursts, lastBurstOwner == 1 ? 'H' : 'S', now);  // TASK #146237
        for (const auto& a : freshActors) Log("SealHitSource core %X burst %d actor=%llX new=%d +%.3f", sid,
            bursts, (unsigned long long)a.first, a.second, now - sourceSince);
        Log("SealEndOnHit core %X burst %d opens (%d NEW objects, %d active, %d excluded) %.3f s after the press", sid,
            bursts, fresh, n, masked, now - sess);
        if (seal) {
            SdhQueue bq; SealQueueRead(seal, bq);
            // TASK #146620: the motion clock too (the game's end-of-move test compares the motion frame with row+0xEC, notes/move-end-146620.md);
            // the active clip slot is picked by the flag bytes +0x10D7 / +0x1183 / +0xBC0 before the default +0x290 / +0x320.
            uint64_t mo = 0; float mf = -1, me = -1, mr = -1, f1 = -1, e1 = -1, f2 = -1, e2 = -1, f3 = -1, e3 = -1; uint8_t s1 = 0, s2 = 0, s3 = 0;
            if (Rd(seal + 0x40, mo) && mo) {
                Rd(mo + 0x290, mf); Rd(mo + 0x320, me); Rd(mo + 0x324, mr);
                Rd(mo + 0x10D7, s1); Rd(mo + 0x1060, f1); Rd(mo + 0x10BC, e1);
                Rd(mo + 0x1183, s2); Rd(mo + 0x10F0, f2); Rd(mo + 0x116C, e2);
                Rd(mo + 0xBC0, s3); Rd(mo + 0xB38, f3); Rd(mo + 0xBA4, e3);
            }
            Log("SealBurstFrame core %X burst %d: seal act %X f%.1f | motion f%.1f end %.1f rate %.3f, slots 10D7=%u f%.1f/%.1f 1183=%u f%.1f/%.1f BC0=%u f%.1f/%.1f (TASK #146620)",
                sid, bursts, bq.act, bq.frame, mf, me, mr, s1, f1, e1, s2, f2, e2, s3, f3, e3);
        }
    }
}
// SealEndHelperBurst helpers (split #162824)
static __forceinline void SealHelperThrownMark(bool newCluster, std::map<uint64_t, int>& freshActors) {
    auto& seal = g_sealEndSt.seal;
    auto& thrownHit = g_sealEndSt.thrownHit;
    auto& boundAt = g_sealEndSt.boundAt;
    auto& srcAt = g_sealEndSt.srcAt;
    if (newCluster)
        for (const auto& a : freshActors) if (a.second > 0 && a.first != seal && a.first != g_fh4.owner) {
            const auto hs = srcAt.find(a.first);
            if (hs != srcAt.end() && boundAt > 0 && hs->second > boundAt) thrownHit.insert(a.first);
        }
}
static __forceinline void SealHelperExitScan(bool liveEnd, double now, bool newCluster, std::map<uint64_t, int>& freshActors, const bool helperLast, const bool helpersOut, const bool helperCountOk) {
    auto& sess = g_sealEndSt.sess;
    auto& seal = g_sealEndSt.seal;
    auto& bursts = g_sealEndSt.bursts;
    auto& want = g_sealEndSt.want;
    auto& boundAt = g_sealEndSt.boundAt;
    auto& sid = g_sealEndSt.sid;
    auto& srcAt = g_sealEndSt.srcAt;
    auto& helperSess = g_sealEndSt.helperSess;
    auto& helperOpen = g_sealEndSt.helperOpen;
    auto& helpers = g_sealEndSt.helpers;
    if (!liveEnd && newCluster && seal && g_exitOnHelperMs.load() >= 0 && helperLast && helperCountOk)
        for (const auto& a : freshActors) if (a.second > 0 && a.first != seal && a.first != g_fh4.owner) {
            // TASK #137052 (human #137047, replaces the 100 ms rule of #136981): the form is the WHOLE set the summon spawns. Every actor
            // the game spawned for this press before the form began (bound seal) is part of the yokai's body (Sukuna CF875 = CF875 + 42FB
            // + 730D7, spawned 10 ms apart, bound 0.4 s later); only an actor spawned after that, by the yokai's attack (Kasha's cart,
            // 1.3 s in), is a thrown helper. A body part's hit never ends the form: its bursts count with the seal's toward the core's
            // hit count, so the form lasts until the whole set's last hit (the player escaped the form when part 42FB hit first).
            { const auto hs = srcAt.find(a.first);
              if (hs == srcAt.end() || hs->second <= boundAt) {
                  auto& bodyLogSess = g_sealEndSt.bodyLogSess;
                  if (bodyLogSess != sess) { bodyLogSess = sess; Log("SealExitOnHelper core %X: burst %d source %llX is a body part (spawned %.3f s before the form began) - no helper exit, the form waits for the whole set", sid, bursts, (unsigned long long)a.first, hs == srcAt.end() ? 0.0 : boundAt - hs->second); }
                  continue; } }
            helpers.insert(a.first);
            if (helperSess != sess) {
                helperSess = sess; helperOpen = now - sess;
                Log("SealExitOnHelper core %X: burst %d comes from helper %llX (not the seal %llX) %.3f s after the press - form ends in %d ms, helper stays visible%s",
                    sid, bursts, (unsigned long long)a.first, (unsigned long long)seal, helperOpen, g_exitOnHelperMs.load(),
                    helpersOut && !(want <= 0 || bursts >= want) ? " (every thrown helper is out, TASK #146170)" : "");
            }
        }
}
void SealEndHelperBurst(SealTickLocals& tl, bool liveEnd, double now, bool newCluster) {
    auto& freshActors = tl.freshActors; auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal; auto& bursts = g_sealEndSt.bursts;
    auto& want = g_sealEndSt.want; auto& sid = g_sealEndSt.sid;
    auto& ownerOrder = g_sealEndSt.ownerOrder; auto& thrownHit = g_sealEndSt.thrownHit; auto& helperSpawns = g_sealEndSt.helperSpawns;
    // human #107991: first burst from a helper actor (not the seal) -> end the form SealExitOnHelperMs later, helper left visible
    // #108105/#108189 guard (universal, no core ids): the helper must own the core's LAST burst, learned per core from one natural form
    // ([SealHelperLastA5], see SealHelperLastLearn). 5129B's last burst is the seal's -> 0, never cut; Kasha's is the cart's -> 1.
    auto& helperSess = g_sealEndSt.helperSess; auto& sealHitSess = g_sealEndSt.sealHitSess;
    auto& helpers = g_sealEndSt.helpers;
    if (helperSess != sess) helpers.clear();
    if (newCluster && seal) { auto me = freshActors.find(seal); if (me != freshActors.end() && me->second > 0) sealHitSess = sess; }
    // #108189: the learned flag decides - only a core seen in a full natural form with a helper-only last burst (an unknown or a learned
    // count alone is not enough), and only while the seal itself has not hit this form.
    const bool helperLast = sealHitSess != sess && seal && sid && SealHelperLastCached(sid) == 1;
    // TASK #140119 (Biwa Boku-boku DCDAB: learned 3, helper exit fired at burst 1 of 5): a helper burst ends the form only once the
    // count is reached (or no count is known); an earlier helper burst is not the last hitbox, so the form keeps playing.
    // TASK #146170: a burst actor spawned after the form began (not the seal, not the player) is a thrown helper; count the distinct ones.
    SealHelperThrownMark(newCluster, freshActors);
    // TASK #146170 (human #145059/#146168): the count guard waits only for hitboxes the form has not thrown yet. Once the learned number of
    // thrown helpers is out, their later bursts need no form (Kasha's cart hits 4 times on its own): the form ends after the throw.
    const bool helpersOut = helperSpawns > 0 && (int)thrownHit.size() >= helperSpawns;
    const bool helperCountOk = want <= 0 || bursts >= want || helpersOut;
    // the core's whole count was seen this form (every burst so far from helpers): learn how many helpers it throws
    if (newCluster && seal && sid && want > 0 && bursts >= want && sealHitSess != sess) SealHelperSpawnsLearn(sid, (int)thrownHit.size(), ownerOrder, "count reached");
    SealHelperExitScan(liveEnd, now, newCluster, freshActors, helperLast, helpersOut, helperCountOk);
}
void SealEndCloseEdge(SealTickLocals& tl, bool natural, double now, bool atOpen, bool& fire) {
    auto& n = tl.n; auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal; auto& bursts = g_sealEndSt.bursts;
    auto& want = g_sealEndSt.want; auto& open = g_sealEndSt.open; auto& countedOpen = g_sealEndSt.countedOpen; auto& sid = g_sealEndSt.sid;
    auto& lastClose = g_sealEndSt.lastClose;
    if (n) { open = true; countedOpen = true; }
    if (!n && open) {
        open = false;
        if (countedOpen) {
            Log("SealEndOnHit core %X burst %d closes %.3f s after the press (want %d)", sid, bursts, now - sess, want);
            lastClose = now - sess;
            fire = !atOpen && !natural && seal && want && bursts >= want;
        }
        countedOpen = false;
    } else if (!atOpen && !natural && !n && !open && seal && want && bursts >= want) fire = true;  // every burst was over before the seal got bound
}
void SealEndAfterHitUndo(SealTickLocals& tl, double now) {
    auto& n = tl.n; auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal; auto& bursts = g_sealEndSt.bursts;
    auto& sid = g_sealEndSt.sid;
    // human #143437: the last hit is over and the form is still up: speed its animation until it turns back (every core, same rule)
    // regression #143512: a burst that opens after the latch (the count was short) puts the form back to its own speed at once and
    // re-arms the latch, so the speed-up starts again after the real last hit. human #143684: the game-data-only gate (sdh.fromData) left
    // every core whose count is learned (data 0) without the speed-up. human #145066 (first use worse than the second, 9 cores + Kasha):
    // 7e78b059 also required a full-speed duration of the core in g_sealDurs, which is memory only (per launch) and nothing reads its value
    // (SdhLowConfExitMs returns -1), so the first use of every learned-count core after each launch played to the yokai's own end
    // (survey 11-28: 1361D use 1 seal-despawn 3.1 s, use 2 sped at hit 0.95 s), and a core whose full form ends by another exit than the
    // idle fallback / own despawn (8D11D SealExitZero, CA2E9) never got one and never sped up. A count (data or learned) latches on the
    // first use; a burst that opens after the latch puts the form back to its own speed and re-arms (#143512), as on later uses.
    // TASK #145336: the undo needs a NEW burst after the latch, not any active hit object: a last hit whose object stays out (latched
    // once thrown) is still active, and 'n' undid the speed-up on the same tick it started (live 12:55, 9B2ED re-latched every tick).
    auto& afterHitBursts = g_sealEndSt.afterHitBursts;
    if (n && bursts > afterHitBursts && g_afterHitSeal.load() == seal && seal && g_afterHitSess.load() == sess) {
        g_afterHitSeal.store(0); g_afterHitSess.store(-1);
        Log("FormAfterHit core %X: burst %d opened after the speed-up - back to form speed, waits for the next last hit t=%.3f", sid, bursts, now);
    }
}
void SealEndFiredCanHit(SealTickLocals& tl, double now, int& firedCanHit) {
    auto& actorFiredLive = tl.actorFiredLive; auto& actorFiredOut = tl.actorFiredOut; auto& sess = g_sealEndSt.sess;
    auto& seal = g_sealEndSt.seal; auto& boundAt = g_sealEndSt.boundAt; auto& sid = g_sealEndSt.sid; auto& srcAt = g_sealEndSt.srcAt;
    // TASK #147909 (pc2 FAIL #147450: 493B 4 of 9 bursts, 2B9A8 1 of 16, 9B2ED 2 of 3): the x5 sped the yokai's animation while the
    // projectile / effect objects it fired could still hit, so the form turned back before those objects made the attack's later hits.
    // The speed-up waits until no fired object of the seal or of a body part (thrown helpers excluded, as in the live end) can still hit,
    // and a running speed-up goes back to form speed when one can (re-armed by the rule below once they are spent). Every core, no rows.
    for (const auto* fm : {&actorFiredLive, &actorFiredOut}) for (const auto& f : *fm) {  // TASK #147986: entities still out fire again
        if (f.second <= 0 || !f.first || f.first == g_fh4.owner) continue;
        if (f.first != seal) { const auto at = srcAt.find(f.first); if (at != srcAt.end() && boundAt > 0 && at->second > boundAt) continue; }
        firedCanHit += f.second;
    }
    if (firedCanHit > 0 && seal && g_afterHitSeal.load() == seal && g_afterHitSess.load() == sess) {
        g_afterHitSeal.store(0); g_afterHitSess.store(-1);
        Log("FormAfterHit core %X: %d fired projectile/effect objects can still hit - back to form speed until they are spent t=%.3f", sid, firedCanHit, now);
    }
}
void SealEndAfterHitStart(bool liveEnd, double now, int& firedCanHit, bool lastThrown) {
    auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal; auto& bursts = g_sealEndSt.bursts; auto& want = g_sealEndSt.want;
    auto& speedWant = g_sealEndSt.speedWant; auto& sdh = g_sealEndSt.sdh; auto& open = g_sealEndSt.open; auto& sid = g_sealEndSt.sid;
    auto& lastClose = g_sealEndSt.lastClose; auto& lastOpen = g_sealEndSt.lastOpen; auto& afterHitBursts = g_sealEndSt.afterHitBursts;
    const int ahWant = liveEnd ? speedWant : want;  // human #146609: speed only, the count never ends a live-end form
    if (seal && ahWant > 0 && bursts >= ahWant && lastThrown && !firedCanHit && g_afterHitMul.load() > 1.f && g_fh4.owner && seal == g_fh4.seal &&
        g_afterHitSess.load() != sess) {
        ScUseAfterHit(now);  // TASK #146237
        g_afterHitT0.store(now); g_afterHitFormT.store(g_fh4.started); g_afterHitSess.store(sess); g_afterHitSpedSess.store(sess); g_afterHitSeal.store(seal); afterHitBursts = bursts;
        if (open) Log("FormAfterHit core %X: hit %d/%d thrown at %.3f s, its hit object stays out (%s count) - form plays at x%.2f until it turns back (ramp %.0f ms) t=%.3f",
                      sid, bursts, ahWant, lastOpen, sdh.fromData ? "data" : "learned", (double)g_afterHitMul.load(), (double)g_tailRampMs.load(), now);
        else Log("FormAfterHit core %X: hit %d/%d closed at %.3f s (%s count) - form plays at x%.2f until it turns back (ramp %.0f ms) t=%.3f", sid, bursts, ahWant, lastClose, sdh.fromData ? "data" : "learned, any use #145066",
            (double)g_afterHitMul.load(), (double)g_tailRampMs.load(), now);
    }
}
void SealEndLastHitGrace(SealTickLocals& tl, bool natural, double now, bool idleOnly, bool atOpen, bool& fire) {
    auto& n = tl.n; auto& sess = g_sealEndSt.sess; auto& bursts = g_sealEndSt.bursts; auto& want = g_sealEndSt.want;
    auto& open = g_sealEndSt.open; auto& sid = g_sealEndSt.sid; auto& lastClose = g_sealEndSt.lastClose;
    // human #61113/#61119/#61124: one rule for every core - end a fixed SealLastHitGraceMs after THIS form's real last hit close
    // (last = the core's hit count, counted live per form); the learned [SealLastHit] time is only used before the count is known
    if (!atOpen && natural && !idleOnly && !n && !open && want && bursts >= want && lastClose > 0 && (now - sess) >= lastClose + g_lastHitGraceMs.load() / 1000.0) {
        fire = true;
        auto& overLogged2 = g_sealEndSt.overLogged2;
        if (overLogged2 != sess) { overLogged2 = sess; Log("SealCover: core %X last hit over (hit %d/%d closed at %.3f s) - ending the form %.3f s after the press (+%d ms)", sid, bursts, want, lastClose, now - sess, (int)((now - sess - lastClose) * 1000.0)); }
    }
}
void SealEndHoldLowConf(double now, int endPct, int endDur, int boundMs, int endAtMs, bool& endHold, bool& fire) {
    auto& sess = g_sealEndSt.sess; auto& bursts = g_sealEndSt.bursts; auto& want = g_sealEndSt.want; auto& sdh = g_sealEndSt.sdh;
    auto& sid = g_sealEndSt.sid;
    // TASK #135613: the hit-N exit of a low-confidence count is held (the helper exit, idle edge and FormMaxSec below are not)
    if (fire && endHold) {
        fire = false;
        auto& holdLogged = g_sealEndSt.holdLogged;
        if (holdLogged != sess) {
            holdLogged = sess;
            if (endAtMs < 0) Log("SealExitEndPct core %X: hit %d/%d at %.3f s but the count is not certain (data %d, learned %d) and no attack duration is known yet - the form ends on the yokai's own end (idle edge / despawn)",
                                 sid, bursts, want, now - sess, sdh.sealData, sdh.learned);
            else Log("SealExitEndPct core %X: hit %d/%d at %.3f s, count not certain (data %d, learned %d) - exit held until %.3f s (bind +%.3f + %d%% of %d ms attack)",
                     sid, bursts, want, now - sess, sdh.sealData, sdh.learned, endAtMs / 1000.0, boundMs / 1000.0, endPct, endDur);
        }
    }
}
void SealEndAfterShot(double now, bool idleOnly, bool frameRule, bool lowConf, bool noHitSource, bool& fire) {
    auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal; auto& bursts = g_sealEndSt.bursts; auto& want = g_sealEndSt.want;
    auto& open = g_sealEndSt.open; auto& boundAt = g_sealEndSt.boundAt; auto& sid = g_sealEndSt.sid; auto& shape = g_sealEndSt.shape;
    auto& shapeOk = g_sealEndSt.shapeOk; auto& lastClose = g_sealEndSt.lastClose;
    // TASK #136113: the last projectile is already out. Turn back after SealExitAfterShotMs instead of waiting out the idle.
    // Does not delay a certain-count exit that already fired. -1 leaves the EndPct / idle hold as it is.
    const int afterShotMs = g_exitAfterShotMs.load();
    const bool afterShotTime = afterShotMs >= 0 && !idleOnly && !frameRule && seal && want > 0 && bursts >= want && !open && lastClose > 0 &&  // TASK #140119
                               (now - sess) >= lastClose + afterShotMs / 1000.0;
    // TASK #136328: a count that is not certain may be short (early escape between two bursts); see SdhAfterShotOk.
    const int closeFromBindMs = (int)((lastClose - (boundAt - sess)) * 1000.0), lastHitMs = lowConf ? g_sealLastHit.At(sid, g_sealMul.load()) : 0;
    const bool afterShotDue = afterShotTime && SdhAfterShotOk(!lowConf, bursts, want, shapeOk ? SdhMinBursts(shape) : 0, closeFromBindMs, lastHitMs, 150, noHitSource);
    if (afterShotTime && !afterShotDue) {
        auto& heldLogged = g_sealEndSt.heldLogged;
        if (heldLogged != sess) {
            heldLogged = sess;
            Log("SealExitAfterShot core %X: hit %d/%d closed at %.3f s but the count is not certain (data min %d, full-form last hit %d ms, this close %d ms after bind) - no early turn back, the hold decides",
                sid, bursts, want, lastClose, shapeOk ? SdhMinBursts(shape) : 0, lastHitMs, closeFromBindMs);
        }
    }
    if (afterShotDue) {
        fire = true;
        auto& shotLogged = g_sealEndSt.shotLogged;
        if (shotLogged != sess) {
            shotLogged = sess;
            Log("SealExitAfterShot core %X: last hit %d/%d closed at %.3f s, turning back after %d ms (%.3f s after the press)",
                sid, bursts, want, lastClose, afterShotMs, now - sess);
        }
    }
}
void SealEndZeroMap(SealTickLocals& tl, double now, bool idleOnly, bool& fire, bool minHeld) {
    auto& freshActors = tl.freshActors; auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal; auto& sid = g_sealEndSt.sid;
    auto& shape = g_sealEndSt.shape; auto& shapeOk = g_sealEndSt.shapeOk;
    auto& zeroSess = g_sealEndSt.zeroSess; auto& zeroSeen = g_sealEndSt.zeroSeen; auto& zeroHit = g_sealEndSt.zeroHit; auto& zeroWhy = g_sealEndSt.zeroWhy;
    // TASK #141883: the map the proof uses. It is the bind map until the seal is live in an action that map does not name (the finish
    // link is not the chain the seal plays: CA2E9 C56 cut -> plays C57; 16127 C80 -> C81 -> C82); then it is rebuilt from that live action.
    auto& zmap = g_sealEndSt.zmap; auto& zmapOk = g_sealEndSt.zmapOk; auto& zmapLive = g_sealEndSt.zmapLive; auto& zPassed = g_sealEndSt.zPassed; auto& zmapTried = g_sealEndSt.zmapTried;
    auto& zFullMin = g_sealEndSt.zFullMin; auto& zFullMax = g_sealEndSt.zFullMax; auto& zFullSid = g_sealEndSt.zFullSid; auto& zAgreeSaid = g_sealEndSt.zAgreeSaid;
    if (zeroSess != sess) { zeroSess = sess; zeroSeen = false; zeroHit.clear(); zeroWhy = -1; zmapLive = false; zPassed = false; zmapTried = 0xFFFFFFFF;
                            zFullSid = 0; zAgreeSaid = false; }
    if (sid && sid != zFullSid) { zFullSid = sid; zFullMin = SealFullLowFor(sid); zFullMax = SealFullMaxFor(sid); }  // TASK #142146: once per form and core
    for (const auto& a : freshActors) if (a.second > 0) zeroHit.insert(a.first);
    if (g_exitZero.load() > 0 && !idleOnly && seal && (!fire || minHeld)) {
        SieSample zs; SieRead(seal, zs);
        if (!zmapLive) { zmap = shape; zmapOk = shapeOk; }
        if (zs.act != zmapTried && SdhNeedsRemap(zmapOk, zmap, zs.act)) {
            zmapTried = zs.act;
            char zd[320]; SealDataHits(seal, sid, zd, sizeof zd);
            if (g_sdhLastReadOk && g_sdhLastRead.chain > 0 && g_sdhLastRead.ids[0] == zs.act) {
                zmap = g_sdhLastRead; zmapOk = zmapLive = true; zeroSeen = false;
                Log("SealExitZero core %X: seal plays act %X, not in the mapped chain - map rebuilt from it: %s t=%.3f", sid, zs.act, zd, now - sess);
            } else Log("SealExitZero core %X: seal plays act %X, not in the mapped chain - rebuild failed (%s) t=%.3f", sid, zs.act, zd, now - sess);
        }
        if (zmapOk) for (int i = 0; i < zmap.chain && i <= zmap.srcIdx; ++i)
            if (zs.act == zmap.ids[i] && (zmap.perAct[i] > 0 || i == zmap.srcIdx)) zPassed = true;
        if (zmapOk && zmap.srcIdx >= 0 && zs.act == zmap.ids[zmap.srcIdx]) zeroSeen = true;
    }
}
void SealEndIdleFallback(SealTickLocals& tl, double now, bool idleFire, bool& poolOk, bool& fire) {
    auto& n = tl.n; auto& actorFiredLive = tl.actorFiredLive; auto& actorFiredOut = tl.actorFiredOut; auto& sess = g_sealEndSt.sess;
    auto& seal = g_sealEndSt.seal; auto& bursts = g_sealEndSt.bursts; auto& open = g_sealEndSt.open;
    auto& censusComplete = g_sealEndSt.censusComplete; auto& boundAt = g_sealEndSt.boundAt; auto& sid = g_sealEndSt.sid;
    auto& sources = g_sealEndSt.sources; auto& lastClose = g_sealEndSt.lastClose; auto& srcAt = g_sealEndSt.srcAt;
    auto& nativeLearnSess = g_sealEndSt.nativeLearnSess;
    // Default hit fallback needs a real observed hit and a readable, empty attack pool.
    // An idle edge alone can precede a helper attack; never truncate active attack windows.
    const bool terminalFallback = g_sieMode.load() > 0 ||
        (g_ghostOn.load() > 0 && g_coverOn.load() > 0 && poolOk && bursts > 0 && !n && !open && lastClose > 0);
    // TASK #147986 (pc2 #147986: 2B9A8 ended at 7-8 of 16 bursts on 'act->idle' while 5 fired objects of the seal could still hit; the
    // ghost exit despawned them): the seal's idle edge ends its OWN state, not the projectiles it fired. The edge waits until no fired
    // collider of the seal / a non-thrown body part can hit and no fired entity of theirs is still out. FormMaxSec still caps the form.
    int firedHold = 0;
    if (seal && poolOk) {
        auto add = [&](uint64_t a) {
            const auto l = actorFiredLive.find(a); if (l != actorFiredLive.end()) firedHold += l->second;
            const auto o = actorFiredOut.find(a); if (o != actorFiredOut.end()) firedHold += o->second; };
        add(seal);
        for (const uint64_t actor : sources) {
            if (!actor || actor == seal || actor == g_fh4.owner) continue;
            const auto at = srcAt.find(actor);
            if (at != srcAt.end() && boundAt > 0 && at->second > boundAt) continue;  // thrown helper: outlives the form
            add(actor);
        }
    }
    auto& idleHeldSess = g_sealEndSt.idleHeldSess;
    if (idleFire && terminalFallback && !fire && firedHold > 0 && idleHeldSess != sess) {
        idleHeldSess = sess;
        Log("SealIdleEnd core %X: idle edge %.3f s after the press held - %d fired projectile/effect objects can still hit (%d bursts)", sid, now - sess,
            firedHold, bursts);
    }
    if (idleFire && terminalFallback && !fire && firedHold <= 0) {
        // TASK #145111: a native idle edge was learned above (native idle learn), on every end path; a predicted motion end (loop/hold)
        // still gives the duration and last-hit time here, as before
        if (nativeLearnSess != sess && censusComplete && sid && boundAt > 0 && SealTimingIdentityMatches(seal, sid) && g_afterHitSpedSess.load() != sess) {  // regression #143747, human #143437
            const int ms = (int)((now - boundAt) * 1000.0), was = g_sealDurs.Get(sid);
            Log("SealExitEndPct core %X: attack duration %d ms (bind -> idle edge, x1 %d ms, was %d)", sid, ms, g_sealDurs.Note(sid, ms, g_sealMul.load()), was);
        }
        if (nativeLearnSess != sess && censusComplete && sid && boundAt > 0 && SealTimingIdentityMatches(seal, sid) && SealLastHitUnsped(sess, lastClose))  // TASK #144038
            SealLastHitNote(sid, lastClose, boundAt - sess, "idle edge");  // TASK #136328
        fire = true;
        Log("SealIdleEnd seal=%llX core %X: attack over (%s) %.3f s after the press, %d hit bursts this form - ending the form", (unsigned long long)seal, sid,
            g_sieWhy, now - sess, bursts);
    }
}
void SealEndCapSmoke(bool natural, double now, bool idleOnly, bool atOpen, bool& endHold, bool& fire) {
    auto& sess = g_sealEndSt.sess; auto& seal = g_sealEndSt.seal; auto& bursts = g_sealEndSt.bursts; auto& want = g_sealEndSt.want;
    auto& open = g_sealEndSt.open; auto& sid = g_sealEndSt.sid; auto& earlySess = g_sealEndSt.earlySess; auto& earlyN = g_sealEndSt.earlyN;
    auto& capLogged = g_sealEndSt.capLogged;  // human #58729: some cores (A9F39) keep their yokai out with an open burst - never hold the player past FormMaxSec
    if (!fire && seal && g_formMaxSec.load() > 0 && now - sess >= g_formMaxSec.load()) {
        fire = true;
        if (capLogged != sess) { capLogged = sess; Log("SealEndOnHit core %X: form cap %d s reached (burst %d %s, want %d) - ending the form", sid, g_formMaxSec.load(), bursts, open ? "open" : "closed", want); }
    }
    if (!atOpen && !natural && !idleOnly && !endHold && earlySess != sess && g_ghostOn.load() > 0 && g_coverOn.load() > 0 && seal && want && SealExitCore(sid) &&
        ((open && bursts >= want) || fire || (g_exitSmokeAtMs.load() > 0 && now - sess >= g_exitSmokeAtMs.load() / 1000.0))) {
        earlySess = sess;
        earlyN = SealExitReplayQueue(seal, FkPlayer());
        Log("SealCover: exit smoke early %.3f s after the press (burst %d/%d %s), %d effects", now - sess, bursts, want, open ? "open" : "closed", earlyN);
    }
}
void SealEndOnHitTick() {
    SealTailHitTick();  // independent of the visible form, including subsequent forms
    const bool natural = !g_sehMode.load();
    if (natural && (g_ghostOn.load() <= 0 || g_coverOn.load() <= 0)) return;
    SmokeFreezeTick();
    SealExitReplayTick();
    FxMuteTick();
    auto& sxfSeal = g_sealEndSt.sxfSeal;
    auto& sxfAt = g_sealEndSt.sxfAt;
    // Session = one FormHide=4 form (from the press, before the seal exists): A2ACB is bound from its spawn hit only ~0.3 s after it spawns and
    // its first burst can already be over by then (ally #57014 run 3), so bursts are counted from the press for the seal and every actor
    // spawned (65A8A8) since, and the bound seal only picks the core's burst count.
    auto& sess = g_sealEndSt.sess;
    auto& seal = g_sealEndSt.seal;
    auto& bursts = g_sealEndSt.bursts; auto& want = g_sealEndSt.want;
    // human #146609 ('I want the speed up applying for sure'): with the live end on, want is 0 (no count ends the form), but a core whose
    // live state cannot prove its end (untimed hit row, open-ended last source: Yasha 5B402 C54 f65534, 2B9A8, 9B2ED, B0A08 on 11-28) only
    // ended at its idle edge with no speed-up. speedWant keeps the data/learned count for FormAfterHitSpeed only; it never ends a form.
    // TASK #146322: the bound seal's per-action table (SdhLiveDone)
    const bool liveEnd = g_sealLiveEnd.load() > 0;
    auto& sdh = g_sealEndSt.sdh;  // TASK #135148/#135408: wanted burst count from game data (seal + every helper actor, pre-bind ones included)
    auto& open = g_sealEndSt.open; auto& fired = g_sealEndSt.fired;
    auto& lastNew = g_sealEndSt.lastNew;
    auto& clusterOwners = g_sealEndSt.clusterOwners;
    auto& censusComplete = g_sealEndSt.censusComplete;
    auto& boundAt = g_sealEndSt.boundAt;  // #82033: classify only by time since bind, never by action
    auto& sid = g_sealEndSt.sid;
    auto& sourceSince = g_sealEndSt.sourceSince;
    auto& pool = g_sealEndSt.pool;
    // human #58173: exit smoke while the yokai still attacks
    auto& shape = g_sealEndSt.shape; auto& shapeOk = g_sealEndSt.shapeOk;  // TASK #135803: the seal's own action data at bind
    auto& lastClose = g_sealEndSt.lastClose;  // human #60327: latest burst close this form (s after the press)
    auto& lastOpen = g_sealEndSt.lastOpen; auto& exitOpen = g_sealEndSt.exitOpen;  // actual observed open, including opens before the seal is bound
    // #108189: 0 no burst, 1 last burst from helper actors only, 2 the seal took part
    // TASK #146170: thrown helpers that opened a burst this form; learned helper count  // #108262: burst owners this form, S = seal took part, H = helper only
    // #135408: fold one helper actor's own loaded action data into the wanted count, once per actor, only after the seal is bound.
    // TASK #140119: frame exit state (SdhEndFrameOf): seal seen in the last-burst action, left it before the frame (count fallback), reach time
    auto& efMissed = g_sealEndSt.efMissed;
    const bool on = g_fh4.owner != 0;  // not g_fh4.started: it is reset when the seal gets captured
    if (on && g_nativeExitPending) return;
    SealEndSessionEdge(on);
    if (sxfSeal && Now() >= sxfAt) {
        const uint64_t sx = sxfSeal; sxfSeal = 0;
        const int ok = SealQueueDespawn(sx);
        Log("SealExitFx: seal %llX despawn queued under the exit fx ok=%d t=%.3f", (unsigned long long)sx, ok, Now());
    }
    if (!sess || fired) return;
    const double now = Now();
    if (SealEndBind(now, liveEnd)) return;
    if (seal && (g_fh4.seal != seal || !SealTimingIdentityMatches(seal, sid))) {
        censusComplete = false;
        return; // reused/promoted actor cannot donate bursts or learning to this session
    }
    // TASK #136981: spawn time of every source actor this press (the seal too), to tell body parts from thrown helpers below.
    auto& srcAt = g_sealEndSt.srcAt; auto& srcAtSess = g_sealEndSt.srcAtSess;
    if (srcAtSess != sess) { srcAt.clear(); srcAtSess = sess; }
    SealEndNoteSources(now);
    const bool idleOnly = g_sieMode.load() == 1;  // human #61026: SealIdleEnd=1 - the idle edge is the only end rule (no hit timings)
    const int exitAtLastHitMs = g_exitAtLastHitMs.load();
    // Opening a hit must never route to despawn: only enable this early rule with ghost exit available.
    const bool atOpen = exitAtLastHitMs != -9999 && g_ghostOn.load() > 0;
    // TASK #140119: a data-mapped form ends when the seal's action frame reaches the start of its last hit window, not on the live burst
    // count (it flips by one between uses of the same core when a window closes and reopens inside one tick). The count path stays for
    // every other form, and takes over if the seal leaves the last-burst action before that frame. Read every tick (helpers can join).
    const int efFrame = !liveEnd && g_sealEndFrame.load() > 0 && atOpen && !idleOnly && seal && !efMissed ? SdhEndFrameOf(shapeOk, shape, sdh) : -1;
    bool frameDue = false;
    SealEndFrameState(now, exitAtLastHitMs, efFrame, frameDue);
    const bool frameRule = efFrame >= 0 && !efMissed;
    // TASK #135613: a count that is not a certain data count (sdh.fromData) is low-confidence: its hit-N exit waits for
    // max(hit exit, bind + SealExitEndPct % of the core's attack duration); no duration known yet -> only the live end (idle / despawn).
    const int endPct = g_exitEndPct.load();
    const bool lowConf = endPct > 0 && seal && want > 0 && !sdh.fromData;
    const int endDur = lowConf ? g_sealDurs.At(sid, g_sealMul.load()) : 0;
    const int nowMs = (int)((now - sess) * 1000.0), boundMs = (int)((boundAt - sess) * 1000.0);
    // TASK #138494: 3B1AB has no hit source, so the learned want (1) and the first full form's duration must not
    // release EndPct at 80% on the next press (live 14:03 cut at 1.907 s, idle was 2.375 s). Hold for the yokai's own end.
    const bool noHitSource = shapeOk && SdhNoHitSource(shape);
    const int endAtMs = lowConf ? SdhLowConfExitMs(shapeOk, shape, endPct, nowMs, boundMs, endDur) : nowMs;
    bool endHold = lowConf && (endAtMs < 0 || nowMs < endAtMs);
    SealEndSettle(now, nowMs, endAtMs, endHold);
    const bool idleFire = seal && g_sieFireSeal == seal && (!atOpen || !want || idleOnly || bursts < want || lowConf || frameRule);  // TASK #140119
    SealEndEarlySmoke(natural, now, idleOnly, atOpen, endHold);
    bool poolOk = ReadColliderPool(pool);
    if (!poolOk) censusComplete = false;
    if (!poolOk && !idleFire) return;
    SealTickLocals tl;
    auto& n = tl.n; auto& fresh = tl.fresh;
    auto& freshActors = tl.freshActors;
    SealEndCensusReset(tl, poolOk);
    const bool bindWindow = !seal || now <= boundAt + 0.200;
    const bool atkOnly = g_sehAtk.load() > 0;
    // A2ACB can open an appearance collider at +.274 after spawn, beyond bind's .2s window.
    double born = -100;
    if (g_hitSourceSnapshot == sourceSince) for (const auto& entry : g_pressHitSources)
        if (entry.at >= sourceSince && (born < 0 || entry.at < born)) born = entry.at;
    for (int k = 0; k < 8; ++k)
        if (g_sehKid[k] && g_sehKidT[k] >= sourceSince && (born < 0 || g_sehKidT[k] < born)) born = g_sehKidT[k];
    const bool spawnWindow = born >= sourceSince && now <= born + 0.400;
    SealEndPoolScan(tl, now, poolOk, bindWindow, spawnWindow, atkOnly);
    SealEndCensusLog(tl, now, poolOk);
    SealEndFiredScan(tl, now, poolOk);
    // #82179: new eligible objects start a cluster even while earlier attacks remain open.
    // Same-source opens within 150 ms merge; a new attack owner starts a distinct cluster.
    const bool newSource = std::any_of(freshActors.begin(),freshActors.end(),[&](const auto& a){return a.second>0 && !clusterOwners.count(a.first);});
    // TASK #139948 (45FF/3A6A2 data 2, E631/72FA data 4): a hit window that opens again after it fully closed is the game's next
    // window even inside the 150 ms same-source merge; only while the count still expects more, so it can never pass the count.
    // TASK #141682: "expects more" = the CERTAIN game-data window count (seal + joined helpers), never the learned count alone. A learned
    // count can be above the data (5129B Ibaraki: data 1 window, learned 2-3: its 2nd hit is the seal after a helper whose objects split
    // 117 ms apart, #82280), so splitting that merge on the learned count counted the helper twice and ended the form before the real hit.
    const int dataWindows = sdh.fromData ? sdh.sealData + sdh.helperData : 0;
    const bool reopen = poolOk && fresh && !open && bursts > 0 && want > bursts && dataWindows > bursts;
    const bool newCluster = poolOk && fresh && (now >= lastNew + 0.150 || newSource || reopen);
    SealEndBurstOpen(tl, now, poolOk, newSource, dataWindows, reopen, newCluster);
    SealEndHelperBurst(tl, liveEnd, now, newCluster);
    auto& helperSess = g_sealEndSt.helperSess; auto& helperOpen = g_sealEndSt.helperOpen;
    const bool helperDue = seal && helperSess == sess && helperOpen >= 0 && g_ghostOn.load() > 0 && g_exitOnHelperMs.load() >= 0 &&
                           now - sess >= helperOpen + g_exitOnHelperMs.load() / 1000.0;
    bool fire = false;
    SealEndCloseEdge(tl, natural, now, atOpen, fire);
    SealEndAfterHitUndo(tl, now);
    int firedCanHit = 0;
    SealEndFiredCanHit(tl, now, firedCanHit);
    // TASK #145336 (human #145059 "people de transform after throwing the final hitbox whatever it is"; survey 11-28 11:54, 7 of 13 cores:
    // 9B2ED, 78A8D, 2B9A8, 78F80, 4084E: 0 closes; ADC1B, BEF02: only earlier bursts close): their last hit object stays in the collision pool
    // until the yokai goes idle, so 'the last hit closes' never came and the speed-up never started on any use. The last hit is thrown once
    // burst 'want' is complete: it closed, or no new hit object joined it for the burst merge time (the same 150 ms that splits bursts above).
    // A later burst still puts the form back to its own speed and re-arms (#143512). Same rule for every core.
    const bool lastThrown = (!open && lastClose > 0) || (open && poolOk && lastOpen >= 0 && now >= lastNew + 0.150);
    SealEndAfterHitStart(liveEnd, now, firedCanHit, lastThrown);
    SealEndLastHitGrace(tl, natural, now, idleOnly, atOpen, fire);
    // Negative offsets cannot predict a future live open: their deadline is already due when it is first observed.
    if (atOpen && seal && want > 0 && bursts >= want && exitOpen < 0) exitOpen = lastOpen;
    const bool openDue = atOpen && seal && want > 0 && bursts >= want && exitOpen >= 0 && !frameRule &&  // TASK #140119: frame rule owns the exit
                         now - sess >= exitOpen + exitAtLastHitMs / 1000.0;
    if (openDue) fire = true;
    if (frameDue) fire = true;  // TASK #140119
    SealEndHoldLowConf(now, endPct, endDur, boundMs, endAtMs, endHold, fire);
    SealEndAfterShot(now, idleOnly, frameRule, lowConf, noHitSource, fire);
    // TASK #141441 (human #141298/#141299): 0 ms turn-back for every core, read from game state, no per-core rows or timers.
    // The form ends on the tick where (1) the seal's own action data has nothing left to let out (SdhSealSourcesDone: in the chain's last
    // source action past its last hitbox end / spawn frame, chain fully mapped), (2) no hit collider of the press is open (seal + every
    // source actor, the pool census above), and (3) every thrown actor (spawned after the bind) and every body part that hit this form is
    // gone from the actor table (its projectile is over). This also releases the EndPct / idle hold of a count that is not certain: the
    // hold waited for the yokai's idle edge, the recovery time after its last hit. Needs a real hit this form; SealEndMinMs still applies.
    bool zeroFire = false;
    // TASK #141883: a frame / hit exit that SealEndMinMs holds back (30744, D839B, BE8D9: every 1-hit core turned back at 0.70 s, 370 ms
    // after its hitbox closed) must not stop the 0 ms proof from being checked: before, '!fire' skipped it on every held tick.
    const bool minHeld = fire && now - sess < g_sealEndMinMs.load() / 1000.0;
    SealEndZeroMap(tl, now, idleOnly, fire, minHeld);
    SealEndZeroRule(now, liveEnd, idleOnly, lowConf, poolOk, n, minHeld, fire, zeroFire);
    // TASK #146322 (human #146279/#146317): the form ends from the seal's live state, no hit count and nothing learned (SdhLiveDone,
    // seal_data_hits.h): the seal is past the last hit source frame of the action it plays, nothing is reserved / cached / overlaid, and no
    // transition that can still fire (mid-move window not behind the frame, end-of-move pick, finish link) leads to an action that can hit.
    // Its own hit objects must be closed, and so must those of every body part that hit this form. Thrown helpers (spawned after the bind,
    // Kasha's cart) need nothing: their spawn frame is a source frame, so they are out once the seal is past it, and they stay visible.
    // TASK #147156 / #147337: a fired projectile / effect object blocks only while its row can still hit (actorFiredLive); one with no hit
    // left (no damage, hit cap reached, no hit record, not an attack shape) outlives the form like a thrown helper (actorFired).
    SealEndLiveEnd(tl, now, liveEnd, idleOnly, poolOk, firedCanHit, lastThrown, fire, zeroFire);
    // TASK #145111 (human #145066/#145106, first try slower than the second): the game's own idle edge (act->idle 0x1) is the attack's
    // end on EVERY exit path, so it teaches this core's hit count once per form right here. Before, the count was learned only inside the
    // idle fallback below: skipped when SealExitZero/last-hit had already fired that tick (ADC1B Demon of Pride, 9 bursts, never learned)
    // The count still needs every window closed and an empty pool here (an idle signal over open colliders is no completion evidence,
    // #81956); a core whose last hitbox is still open at the idle edge (9B2ED Koroka, 78F80 Waira, BEF02 Hiruko, 4084E Lesser Umi-bozu:
    // 0 learned on use 2) learns from SealTailHits at the seal's own despawn instead (TASK #145111 there).
    // 13-core run 11-28 10:35 am EST (sc-survey-firsttry3-145066): want=0 on both uses for those cores.
    SealEndNativeLearn(now, poolOk, n, fire);
    if (helperDue && !fire) { fire = true; Log("SealExitOnHelper core %X: ending the form %.3f s after the press (burst %d)", sid, now - sess, bursts); }
    // human #58806: core 30744 has colliders at bind (1 learned burst) and ended 0.05 s in; no form ends on hits before SealEndMinMs
    // TASK #141441: a SealExitZero end is proven by the seal's own action frame (past its last hitbox / spawn), not by a bind-time collider
    if (fire && !zeroFire && now - sess < g_sealEndMinMs.load() / 1000.0) fire = false;
    if (idleOnly) fire = false;  // SealIdleEnd=1: hit ends off (the bursts are still counted and learned)
    SealEndIdleFallback(tl, now, idleFire, poolOk, fire);
    SealEndCapSmoke(natural, now, idleOnly, atOpen, endHold, fire);
    if (!fire) return;
    SealEndFire(now, idleOnly, exitAtLastHitMs, frameDue, atkOnly, helperDue, openDue);
}
// #82379: natural despawn uses the same smoke/hide/reveal order before player restore.
// Keep the terminal reason seal-despawn so the complete-run learner can correct a stale high count.
bool NativeSealExitReady(uint64_t seal, double captureAt, uint64_t player) {
    static uint64_t doneSeal = 0; static double doneCapture = -100, revealAt = 0;
    if (!seal || !player) return true;
    if (doneSeal == seal && doneCapture == captureAt) { g_nativeExitPending = Now() < revealAt; return !g_nativeExitPending; }
    doneSeal = seal; doneCapture = captureAt;
    const double now = Now();
    const uint32_t sid = g_formSid.load();
    const bool smoke = SealExitCore(sid);
    int replay = smoke ? SealExitReplayQueue(seal,player) : 0;
    std::vector<uint64_t> actors{seal};
    if (g_hitSourceSnapshot == g_pressSnap.t) for (const auto& entry : g_pressHitSources)
        if (entry.at >= g_pressSnap.t && std::find(actors.begin(),actors.end(),entry.actor)==actors.end()) actors.push_back(entry.actor);
    if (smoke) for (uint64_t actor : actors) {
        if (actor != seal) replay += SealExitReplayQueue(actor,actor,true);
        if (g_sxfOn.load()>0 && g_sxfN>0) SealExitFxSpawn(actor==seal && g_sxfOwner!=1 ? player : actor);
    }
    const int hideMs = smoke && replay>0 && g_coverOn.load()>0 ? g_ghostHideMs.load() : 0;
    g_ghostHideAt.store(hideMs>0 ? now+hideMs/1000.0 : 0);
    PressGhostBegin(actors,smoke);
    revealAt = smoke && replay>0 ? now+(std::max)(hideMs,g_revealMs.load())/1000.0 : now;
    Log("SealCover: native despawn transition core=%X actors=%zu smoke=%d reveal=%dms",sid,actors.size(),replay,(int)((revealAt-now)*1000));
    g_nativeExitPending = now < revealAt;
    return !g_nativeExitPending;
}
struct SlSnap { std::vector<uint8_t> b; std::vector<uint8_t> ok; };
void SlRead(SlSnap& s, uint64_t base, size_t n) {
    s.b.assign(n, 0);
    s.ok.assign(n / 0x1000, 0);
    for (size_t p = 0; p < n / 0x1000; ++p) s.ok[p] = base && Copy(s.b.data() + p * 0x1000, base + p * 0x1000, 0x1000);
}
void SlAnalyse(const char* nm, const SlSnap* s, int ns, const double* ts) {
    int hits = 0;
    const size_t n = s[0].b.size();
    for (size_t o = 0; o + 4 <= n && hits < 60; o += 4) {
        bool okAll = true;
        for (int i = 0; i < ns; ++i) okAll = okAll && s[i].ok[o / 0x1000];
        if (!okAll) continue;
        float f[8]; int32_t v[8];
        for (int i = 0; i < ns; ++i) { memcpy(&f[i], &s[i].b[o], 4); memcpy(&v[i], &s[i].b[o], 4); }
        bool fl = true, in = true;
        double rmin = 1e9, rmax = -1e9, imin = 1e18, imax = -1e18;
        for (int i = 1; i < ns; ++i) {
            const double dtt = ts[i] - ts[i - 1];
            if (!std::isfinite(f[i]) || !std::isfinite(f[i - 1]) || fabsf(f[i]) > 1e6f) fl = false;
            else { const double r = (f[i] - f[i - 1]) / dtt; rmin = std::min(rmin, r); rmax = std::max(rmax, r); }
            const double ri = (double)(v[i] - v[i - 1]) / dtt; imin = std::min(imin, ri); imax = std::max(imax, ri);
        }
        fl = fl && ((rmin > 0.4 && rmax < 1.6) || (rmax < -0.4 && rmin > -1.6)) && rmax - rmin < 0.3;
        in = !fl && ((imin >= 20 && imax <= 200) || (imax <= -20 && imin >= -200)) && imax - imin < 0.35 * fabs(imax);
        if (!fl && !in) continue;
        ++hits;
        if (fl) Log("SealLife CLOCK %s+%zX float %.3f %.3f %.3f %.3f %.3f rate=%.3f..%.3f/s", nm, o, f[0], f[1], f[2], ns > 3 ? f[3] : 0.f, ns > 4 ? f[4] : 0.f, rmin, rmax);
        else Log("SealLife CLOCK %s+%zX int %d %d %d %d %d rate=%.0f..%.0f/s", nm, o, v[0], v[1], v[2], ns > 3 ? v[3] : 0, ns > 4 ? v[4] : 0, imin, imax);
    }
    Log("SealLife scan %s done: %d clock-like fields", nm, hits);
}
// pc #59670 (pc2 #59665): FormMaxSec used to live only in SealEndOnHitTick, so with SealEndOnHit=0 a yokai that never left (SealEndOnIdle
// despawn queued ok=1, seal still there) held the player hidden 45 s. This runs for every FormHide=4 form: at FormMaxSec after the form
// start the seal's despawn is queued and the form ends now (seal held invisible until it goes). With SealEndOnHit on, its own cap exit
// (smoke / ghost) goes first and this is the backstop 2 s later.
void DebugHoldSealTick() {
    const int n = g_dbgHoldSeal.load();
    if (n <= 0 || !g_sdOrig) return;
    static uint64_t lastCap = 0;
    static int forms = 0;
    const uint64_t cap = g_fs0CapChr.load();
    if (cap && cap != lastCap) {
        lastCap = cap;
        if (++forms % n == 0) { g_dbgHoldFor = cap; g_dbgHeld = 0; g_dbgHeldN = 0; Log("DebugHoldSeal: holding seal %llX (capture %d) for %d s t=%.3f", (unsigned long long)cap, forms, g_dbgHoldSec.load(), Now()); }
    }
    if (g_dbgHoldFor && (g_dbgHoldFor != cap || Now() - g_fs0CapT >= g_dbgHoldSec.load())) {
        const uint64_t a = g_dbgHeld;
        g_dbgHoldFor = 0; g_dbgHeld = 0;
        // re-issue through the game's wrapper (fresh list) and only for a seal still in the actor table: the stored list call crashed (run A)
        const int pr = a ? FormHideSealPresent(g_fhEnd.actorGlobal, a) : -2;
        const int ok = pr == 1 ? SealQueueDespawn(a) : -1;
        Log("DebugHoldSeal: hold over, %d requests swallowed, seal present=%d, despawn re-queued ok=%d t=%.3f", g_dbgHeldN, pr, ok, Now());
    }
}
void FormCapTick() {
    static double sess = 0;
    static bool done = false;
    const bool on = g_fh4.owner != 0;
    const double now = Now();
    if (on != (sess > 0)) { sess = on ? now : 0; done = false; }
    const int capSec = g_formMaxSec.load();
    if (!sess || done || capSec <= 0 || !g_fh4.seal) return;
    const bool seh = g_sehMode.load() > 0;
    if (now - sess < capSec + (seh ? 2.0 : 0.0)) return;
    done = true;
    const uint64_t seal = g_fh4.seal;
    const int ok = SealQueueDespawn(seal);
    g_fh4ForceWhy = "form-cap";
    g_fh4ForceEnd.store(seal);
    Log("FormCap: form %.1f s old (FormMaxSec %d, SealEndOnHit %d) - seal %llX despawn queued ok=%d, form ends now t=%.3f", now - sess, capSec,
        g_sehMode.load(), (unsigned long long)seal, ok, now);
}
// hit colliders (not body colliders) per fast-summon chr: cnt[i] += for each pool object owned by chrs[i] (only[i] set, or every i when
// only is null). Nothing counted when the pool is unreadable.
void CountFastHits(std::vector<uint64_t>& pool, const uint64_t* chrs, const bool* only, int* cnt) {
    const bool ok = ReadColliderPool(pool);
    for (int k = 0; ok && k < kColliderPoolN; ++k) {
        const uint64_t o = pool[k]; uint64_t own = 0;
        if (!o || !Rd(o + 8, own) || !own) continue;
        int j = -1;
        for (int i = 0; i < kFastMax; ++i) if ((!only || only[i]) && chrs[i] == own) { j = i; break; }
        if (j < 0) continue;
        if (IsBodyCollider(o)) continue;
        ++cnt[j];
    }
}

// FastSummonTraceTick helpers (split #164681)
struct Tr { uint64_t chr = 0; double t0 = 0, segT = 0, last = 0; SieSample s; bool have = false, dumped = false; int open = 0, segs = 0, lines = 0; };
static __forceinline void FstGoneLog(Tr& x, const uint64_t a, const uint32_t core, const double now) {
    if (x.chr && x.chr != a) {
        Log("FastSummon trace core %X chr %llX gone from the list after %d ms (%d segments, last act %X f%.1f, %d ms in it) t=%.3f", core,
            (unsigned long long)x.chr, (int)((now - x.t0) * 1000.0), x.segs, x.s.act, x.s.f, (int)((x.last - x.segT) * 1000.0), now);
        x = Tr();
    }
}
static __forceinline void FstDataDump(Tr& x, const uint32_t core, const int age, const int ms) {
    x.dumped = true;
    char d[320]; g_sdhDumpAll = true; const int h = SealDataHits(x.chr, core, d, sizeof d); g_sdhDumpAll = false;
    Log("FastSummon trace core %X chr %llX data (%d ms old, +%d ms): %s -> %d", core, (unsigned long long)x.chr, age, ms, d, h);
}
static __forceinline void FstColliderMsg(const Tr& x, const int (&cnt)[kFastMax], const int i, const SieSample& s, const uint32_t core, const int ms, const double now) {
    Log("FastSummon trace core %X chr %llX +%d ms collider %s (%d) in act %X mot %X f=%.1f t=%.3f", core, (unsigned long long)x.chr, ms,
        cnt[i] > 0 ? "opens" : "closes", cnt[i], s.act, s.mot, s.f, now);
}
// TASK #137323 chain / hit-count phase removed by TASK #137616 (see FastSummonPhaseTick below).
// TASK #137616 (human #137208): [Spirit] FastSummonTrace=1 logs, per Fast summon yokai chr, every live action / motion change (act id, motion,
// frame [ctrl+78], rate), its attack colliders opening / closing, and once its whole action file (FastSummon file lines). Read only (SEH-guarded
// reads, no game call, no write); no rate change. FastSummonTraceQuietMs: nothing of a chr is read until it is that old. This is the data for
// phasing by the yokai's own action ids (spawn action -> attack -> end pose) without a per-core list.
// g_fastTrace / g_fastTraceQuietMs: declared with g_fastSmoke
void FastSummonTraceTick() {
    if (g_fastTrace.load(std::memory_order_relaxed) <= 0) return;
    static Tr c[kFastMax];
    const int n = g_fastN.load();
    const double now = Now(), press = g_pickT.load();
    const uint32_t core = g_pickCore.load();
    uint64_t chrs[kFastMax] = {};
    for (int i = 0; i < kFastMax; ++i) {
        const uint64_t a = i < n ? g_fastChr[i].load() : 0;
        chrs[i] = a;
        Tr& x = c[i];
        FstGoneLog(x, a, core, now);
        if (a && !x.chr) { x.chr = a; x.t0 = now; }
    }
    const int quiet = g_fastTraceQuietMs.load();
    bool old[kFastMax] = {}, anyOld = false;
    for (int i = 0; i < kFastMax; ++i) { old[i] = chrs[i] && (now - c[i].t0) * 1000.0 >= quiet; anyOld |= old[i]; }
    if (!anyOld) return;
    int cnt[kFastMax] = {};
    {
        static std::vector<uint64_t> pool;
        CountFastHits(pool, chrs, old, cnt);
    }
    for (int i = 0; i < kFastMax; ++i) {
        if (!old[i]) continue;
        Tr& x = c[i];
        const int ms = (int)((now - press) * 1000.0), age = (int)((now - x.t0) * 1000.0);
        if (!x.dumped) {
            FstDataDump(x, core, age, ms);
        }
        SieSample s; SieRead(x.chr, s);
        const bool change = !x.have || s.act != x.s.act || s.mot != x.s.mot || s.fact != x.s.fact || s.f < x.s.f - 0.5f;
        if (change) {
            ++x.segs;
            if (++x.lines <= 80)
                Log("FastSummon trace core %X chr %llX +%d ms (%d ms old) act %X->%X mot %X->%X fact %X->%X f=%.1f rate=%.3f (prev ran %d ms, left at f%.1f) t=%.3f",
                    core, (unsigned long long)x.chr, ms, age, x.s.act, s.act, x.s.mot, s.mot, x.s.fact, s.fact, s.f, s.rate,
                    x.have ? (int)((now - x.segT) * 1000.0) : 0, x.s.f, now);
            x.segT = now;
        }
        if ((cnt[i] > 0) != (x.open > 0) && ++x.lines <= 80)
            FstColliderMsg(x, cnt, i, s, core, ms, now);
        x.open = cnt[i]; x.s = s; x.have = true; x.last = now;
    }
}

// TASK #137616 (human #137208): replaces the #137323 chain / hit-count phase (it never armed on 3B1AB: its spawn action C53 links straight to
// idle 1, so the chain held no hit). Each yokai chr gets its own phase from its own action file: sc_fast_chr_phase (soul_core_api.h).
// Reads: its action file once (SealDataHits, SEH-guarded, the trace run read it on the spawn tick 3/3 with no stall), its live action id per
// tick (SieRead) and its attack colliders (pool 45C6F38, the SealHitAtkOnly rule). Logs 'FastSummon phase chr'.
constexpr int kFastStartMinMs = 200, kFastStartRunCapMs = 2000;  // TASK #137872: START only in the first 2 s after the spawn pose starts running (pose ~0.52 s at x1.44)
constexpr float kFastStartLeadF = 2.f; constexpr int kFastStartHoldMs = 100;  // TASK #137872: stalled 100+ ms = not moving
// TASK #137872: the spawn counter must be 2+ frames past its spawn value
void FastSummonPhaseTick() {
    struct St { uint64_t chr = 0; double t0 = 0; bool read = false, ok = false, everHit = false; uint32_t spawnAct = 0xFFFFFFFF; int ph = SC_FAST_PH_ATTACK;
                int nk = 0; uint16_t id[64]; uint8_t kind[64]; uint16_t endF[64]; int tailLogged = 0; float f0 = 0, fp = 0; double advT = -1, runT = -1; bool stallLogged = false, movedLogged = false; };  // TASK #137872 spawn counter
    static St c[kFastMax];
    const int n = g_fastN.load();
    const double now = Now(), press = g_pickT.load();
    const float startMul = g_fastStartMul.load(), endMul = g_fastEndMul.load();
    const uint32_t core = g_pickCore.load();
    uint64_t chrs[kFastMax] = {};
    bool anyOn = false;
    for (int i = 0; i < kFastMax; ++i) {
        chrs[i] = i < n ? g_fastChr[i].load() : 0;
        if (c[i].chr != chrs[i]) { c[i] = St(); c[i].chr = chrs[i]; c[i].t0 = now; g_fastChrPh[i].store(SC_FAST_PH_ATTACK); }
        anyOn |= chrs[i] != 0;
    }
    if (!anyOn || (!(startMul > 1.f) && !(endMul > 1.f))) {  // both off: nothing read, rate = FastSummonMul as in 645efbf5
        for (int i = 0; i < kFastMax; ++i) if (c[i].ph != SC_FAST_PH_ATTACK) { c[i].ph = SC_FAST_PH_ATTACK; g_fastChrPh[i].store(SC_FAST_PH_ATTACK); }
        return;
    }
    int cnt[kFastMax] = {};
    {
        static std::vector<uint64_t> pool;
        CountFastHits(pool, chrs, nullptr, cnt);
    }
    for (int i = 0; i < kFastMax; ++i) {
        St& x = c[i];
        if (!x.chr) continue;
        SieSample s; SieRead(x.chr, s);
        if (!x.read) {
            x.read = true;
            char d[320]; const int h = SealDataHits(x.chr, core, d, sizeof d);
            x.ok = (h >= 0 || g_sdhLastReadOk) && g_sdhKindN > 0;
            if (x.ok) { x.nk = g_sdhKindN; memcpy(x.id, g_sdhKindId, sizeof x.id); memcpy(x.kind, g_sdhKind, sizeof x.kind); memcpy(x.endF, g_sdhKindEnd, sizeof x.endF); }  // TASK #138533 endF
            x.spawnAct = s.act; x.f0 = x.fp = s.f;  // TASK #137872: the counter value it spawned at
            char ks[200]; int o = 0; ks[0] = 0;
            for (int k = 0; k < x.nk && o < 190; ++k) o += snprintf(ks + o, sizeof ks - o, " %X:%s", x.id[k], x.kind[k] == SC_FAST_ACT_HIT ? "hit" : "-");
            Log("FastSummon phase chr %llX core %X: file %s (%d actions:%s), spawn action %X +%d ms", (unsigned long long)x.chr, core, x.ok ? "read" : "unreadable",
                x.nk, ks, s.act, (int)((now - press) * 1000.0));
        }
        int kind = SC_FAST_ACT_UNKNOWN, actEnd = SC_FAST_NO_END;  // TASK #138533
        if (x.ok && s.act <= 0xFFFF && s.act != 0xFFFF)
            for (int k = 0; k < x.nk; ++k) if (x.id[k] == (uint16_t)s.act) { kind = x.kind[k]; actEnd = x.endF[k]; break; }
        if (kind == SC_FAST_ACT_HIT) x.everHit = true;
        const int age = (int)((now - x.t0) * 1000.0);
        // TASK #137872: startup speed only while the spawn action's own frame counter runs (attached and playing), never during its attach hold.
        const bool inSpawn = s.act == x.spawnAct;
        if (inSpawn && s.f > x.fp + 0.05f) { x.advT = now; if (x.runT < 0 && s.f >= x.f0 + kFastStartLeadF) x.runT = now; }  // the counter stepped
        const bool moving = inSpawn && sc_fast_spawn_moving(x.f0, s.f, x.advT < 0 ? -1 : (int)((now - x.advT) * 1000.0), kFastStartLeadF, kFastStartHoldMs);
        if (inSpawn && startMul > 1.f && x.ok && kind == SC_FAST_ACT_NOHIT && !x.everHit) {
            if (!moving && !x.movedLogged && !x.stallLogged && age >= kFastStartMinMs) { x.stallLogged = true;
                Log("FastSummon phase chr %llX core %X: spawn act %X counter held at f%.1f (spawned at f%.1f) %d ms old: startup waits t=%.3f", (unsigned long long)x.chr, core, s.act, s.f, x.f0, age, now); }
            if (moving && !x.movedLogged) { x.movedLogged = true;
                Log("FastSummon phase chr %llX core %X: spawn act %X counter runs f%.1f (spawned at f%.1f) %d ms old t=%.3f", (unsigned long long)x.chr, core, s.act, s.f, x.f0, age, now); }
        }
        if (inSpawn) x.fp = s.f;
        // TASK #137872 run 4: the game's own hold at f1.4 ran 8.9-35 s with no rate change, so the startup cap counts from the pose start, not the spawn.
        const int runAge = x.runT < 0 ? 0 : (int)((now - x.runT) * 1000.0);
        int np = sc_fast_chr_phase(x.ok, kind, moving, x.everHit, cnt[i] > 0, age >= kFastStartMinMs ? runAge + kFastStartMinMs : 0,
                                         kFastStartMinMs, kFastStartMinMs + kFastStartRunCapMs, startMul, endMul, x.ph == SC_FAST_PH_END);
        // TASK #138533: the recovery tail of a hit action (past its own last damaging row in the data, no collider open) is end pose too.
        if (np == SC_FAST_PH_ATTACK && endMul > 1.f && x.ok && sc_fast_hit_tail(kind, x.everHit, actEnd, s.f, cnt[i] > 0)) {
            np = SC_FAST_PH_END;
            if (x.ph != SC_FAST_PH_END && x.tailLogged < 8) { ++x.tailLogged;
                Log("FastSummon phase chr %llX core %X: hit act %X past its last hit (data ends f%d, now f%.1f): recovery tail = end pose (TASK #138533) t=%.3f",
                    (unsigned long long)x.chr, core, s.act, actEnd, s.f, now); }
        }
        if (np != x.ph) {
            Log("FastSummon phase chr %llX core %X %s->%s in act %X (%s) f=%.1f, %d colliders, %d ms old, +%d ms after the press, rate x%.2f t=%.3f",
                (unsigned long long)x.chr, core, sc_fast_phase_name(x.ph), sc_fast_phase_name(np), s.act,
                kind == SC_FAST_ACT_HIT ? "can hit" : kind == SC_FAST_ACT_NOHIT ? "no hit" : "unknown", s.f, cnt[i], age, (int)((now - press) * 1000.0),
                sc_fast_phase_mul(np, FastSummonMul(), startMul, endMul), now);
            x.ph = np; g_fastChrPh[i].store(np);
        }
    }
}
// human #143782 ('adjust the soul core summon spot, it's like summon inside me'): live the Fast summon yokai spawns ~1.4 m from the
// player (SpiritBody spawn dist=1.4). Once, right after a Fast summon yokai is registered (FastActorNote), it is moved FastSummonSpawnCm
// farther out along the player -> yokai line on the ground plane (same height), with the game's own warp 669AB8 when the actor is
// provably in the actor table (as FormPin), else the +110 write. Every core, no per-core data. 0 = the game's spot.
void FastSpawnSpotTick() {
    static uint64_t done[kFastMax] = {};
    const int cm = g_fastSpawnCm.load(std::memory_order_relaxed), side = g_fastSpawnSide.load(std::memory_order_relaxed);
    const int n = g_fastN.load();
    for (int i = 0; i < kFastMax; ++i) {
        const uint64_t chr = i < n ? g_fastChr[i].load() : 0;
        if (!chr) { done[i] = 0; continue; }
        if (done[i] == chr) continue;
        done[i] = chr;
        if ((cm <= 0 && side == 0) || Now() - g_fastAt[i].load() > 0.5) continue;
        const uint64_t pl = FkPlayer();
        float pp[4] = {}, cp[4] = {};
        if (!pl || !Copy(pp, pl + 0x110, 16) || !Copy(cp, chr + 0x110, 16)) continue;
        const float dx = cp[0] - pp[0], dz = cp[2] - pp[2], d = sqrtf(dx * dx + dz * dz);
        if (!(d > 1.f)) { Log("FastSummon spawn spot: yokai chr %llX is on the player (%.0f cm) - no direction, left at the game spot", (unsigned long long)chr, d); continue; }
        const float k = (d + (float)cm) / d, ux = dx / d, uz = dz / d;
        // human #143826: sideways on the ground plane, perpendicular to the player -> yokai line. Right of forward (ux, uz) is (uz, -ux)
        // in a right-handed y-up frame; the log names the side so a live run shows if the game's frame is mirrored.
        const float np[4] = {pp[0] + dx * k + uz * (float)side, cp[1], pp[2] + dz * k - ux * (float)side, cp[3]};
        uint64_t ag = g_fhEnd.actorGlobal;
        if (!ag) {
            static const uint8_t mov[3] = {0x48, 0x8B, 0x0D};
            int32_t rel = 0;
            if (FormHideCodeMatches(0x2BF7EF, mov, 3) && GrvaRel(kActorTableDisp, 0x2BF7EF) && GrvaRel(kActorTableNext, 0x2BF7EF) && Rd(GameAt(Grva(kActorTableDisp)), rel)) ag = GameAt(Grva(kActorTableNext)) + rel;
            static bool noted = false;  // #163749: once per process
            if (!ag && !noted) { noted = true; PSkip_Off("BossRematch", "FastSummon spawn spot warp (2BF7EF actor manager guard)", "FastSummonSpawnCm"); }
        }
        const bool warped = FormHideSealPresent(ag, chr) == 1 && FormPinWarpCall(chr, np);
        const bool ok = warped || WrBytes(chr + 0x110, np, 16);
        Log("FastSummon spawn spot: yokai chr %llX %.0f -> %.0f cm from the player (+%d cm FastSummonSpawnCm, %d cm %s FastSummonSpawnSideCm, %s) t=%.3f",
            (unsigned long long)chr, d, d + (float)cm, cm, side < 0 ? -side : side, side < 0 ? "left" : "right", warped ? "game warp" : ok ? "+110 write" : "write failed", Now());
    }
}
// SealLifeTick helpers (split #161446)
static __forceinline void SealLoopTick(uint64_t cap, double now, double dt) {
    static double next = 0;
    static uint64_t loopCap = 0;
    if (loopCap != cap) { loopCap = cap; next = 0; }
    if (now >= next) {
        next = now + g_slLoopEvery;
        const uint32_t mv = g_slLoopMotion ? g_slLoopMotion : g_fkSealMotion.load();
        const int present = FormHideSealPresent(g_fhEnd.actorGlobal, cap);
        int rc = -1;
        if (mv && present != 0) rc = TenshinMoveCall(cap, mv);
        Log("SealLoop 66C4A8(seal %llX, %X) present=%d rc=%d dt=%.2f", (unsigned long long)cap, mv, present, rc, dt);
    }
}
static __forceinline void SealKeepTick(uint64_t cap, double now, double dt, float* keep, bool& kept) {
    uint64_t e = 0;
    Rd(cap + 0x3A0, e);
    if (!kept) {
        for (int i = 0; i < g_slKeepN; ++i) { const uint64_t a = (g_slKeepExt[i] ? e : cap) + g_slKeepOff[i]; keep[i] = 0; Rd(a, keep[i]); Log("SealKeep hold %s+%X = %.3f", g_slKeepExt[i] ? "ext" : "chr", g_slKeepOff[i], keep[i]); }
        kept = true;
    }
    static double nextLog = 0;
    const bool lg = now >= nextLog;
    if (lg) nextLog = now + 2;
    for (int i = 0; i < g_slKeepN; ++i) {
        const uint64_t a = (g_slKeepExt[i] ? e : cap) + g_slKeepOff[i];
        float cur = 0;
        if (!Rd(a, cur)) continue;
        if (lg) Log("SealKeep %s+%X cur=%.3f -> %.3f dt=%.1f", g_slKeepExt[i] ? "ext" : "chr", g_slKeepOff[i], cur, keep[i], dt);
        WrBytes(a, &keep[i], 4);
    }
}
void SealLifeTick() {
    FastSpawnSpotTick();  // human #143782
    FastSummonTraceTick();  // TASK #137616
    FastSummonPhaseTick();  // TASK #137323
    DebugHoldSealTick();
    FormCapTick();
    SealIdleEndTick();  // human #61026: before SealEndOnHitTick, which runs the ghost exit it asks for
    SealEndOnHitTick();
    if (g_sieMode.load() <= 0) SealEndOnIdleTick();  // SealIdleEnd on: no 681E9C despawn at the idle edge, the ghost exit runs instead
    if (g_sdHeld && (g_sdHeld != g_fs0CapChr.load() || Now() - g_fs0CapT >= g_slKeepSec)) SealDeferRelease(g_sdHeld != g_fs0CapChr.load() ? "capture-change" : "deadline");
    if (!g_slMode.load() && !g_slKeepN && !g_slLoop.load()) return;
    static uint64_t cap0 = 0;
    static double capT0 = -1;
    static int ns = 0;
    static SlSnap chr[5], ext[5];
    static double ts[5];
    static uint64_t extP = 0;
    static float keep[8];
    static bool kept = false;
    const uint64_t cap = g_fs0CapChr.load();
    const double capT = g_fs0CapT, now = Now();
    if (cap != cap0 || capT != capT0) { cap0 = cap; capT0 = capT; ns = 0; extP = 0; kept = false; }
    if (!cap) return;
    const double dt = now - capT;
    if (g_slMode.load() && ns < 5 && dt >= g_slScanAt + ns) {
        if (ns == 0) Rd(cap + 0x3A0, extP);
        if (FormHideSealPresent(g_fhEnd.actorGlobal ? g_fhEnd.actorGlobal : 0, cap) == 0) { Log("SealLife: seal gone before sample %d", ns); ns = 5; return; }
        SlRead(chr[ns], cap, 0xC000);
        SlRead(ext[ns], extP, 0x2000);
        ts[ns] = now;
        if (++ns == 5) { Log("SealLife: 5 samples seal=%llX ext=%llX t0=%.3f", (unsigned long long)cap, (unsigned long long)extP, ts[0]); SlAnalyse("chr", chr, 5, ts); if (extP) SlAnalyse("ext", ext, 5, ts); }
    }
    // SealLoop=1: the seal chr goes when its summon motion ends (run 1: no clock field; unlink via the 5BC9A0 queue at +5.9 s). Re-issue
    // its motion (SealLoopMotion, default the spawn motion) with the game's 66C4A8(chr, id, 0, 0.0f) at capture + SealLoopAt, then every
    // SealLoopEvery, while it is still registered and capture < SealKeepSec.
    if (g_slLoop.load() && dt >= g_slLoopAt && dt < g_slKeepSec) {
        SealLoopTick(cap, now, dt);
    }
    if (g_slKeepN && dt >= 0.5 && dt < g_slKeepSec) {
        SealKeepTick(cap, now, dt, keep, kept);
    }
}
// Camera-only publication; CamKiProbe applies it to freshly built third-person output.
std::atomic<float> g_cameraVerticalTarget{0};
std::atomic<ULONGLONG> g_cameraVerticalStamp{0};
std::atomic<uint64_t> g_cameraVerticalSession{0};
std::atomic<float> g_cameraSizeScale{1.f};
float FormDrawnSize(uint64_t seal);
// TASK #148015 (human #148009/#148010/#148016): during a Soul Transformation the game camera is based on the yokai, not the
// hidden player. The camera picks its origin chr in 3B5B88: [topcam+5B8] if set, else PlayerCharacterGet(0); 2AEAA8 copies it
// into cam+4B8 each frame and 2AB9F8 frames the lock-on target from [[origin+3B0]+8]+AE0. The game's own event command
// 20DD72C(chr) sets that override on the top camera and 20D4F28() releases it (66FC28 uses both). Transform only (FormHide4
// hides the player; summons never get here). Game thread.
static int CamOriginCall(uint64_t chr) {
    __try {
        if (chr) ((void (*)(uint64_t))(GameAt(Grva(kCameraFollowFn))))(chr);
        else ((void (*)())(GameAt(Grva(kCameraReleaseFn))))();
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 1; }
}
static uint64_t LockTargetOf(uint64_t chr) {
    uint64_t c = 0, st = 0, t = 0;
    if (chr && Copy(&c, chr + 0x3B0, 8) && c && Copy(&st, c + 8, 8) && st) Copy(&t, st + 0xAE0, 8);
    return t;
}
void SoulCameraOriginTick(uint64_t player, uint64_t seal, bool active) {
    static uint64_t onSeal = 0; static double nextLog = 0;
    const bool want = active && g_cameraOnYokai.load() && Grva(kCameraFollowFn) && Grva(kCameraReleaseFn);
    if (want && onSeal != seal) {
        const int rc = CamOriginCall(seal);
        onSeal = rc == 0 ? seal : 0;
        Log("SoulCamera origin -> yokai %llX rc=%d (lock target player=%llX yokai=%llX)", (unsigned long long)seal, rc,
            (unsigned long long)LockTargetOf(player), (unsigned long long)LockTargetOf(seal));
        nextLog = Now() + 1;
    } else if (!want && onSeal) {
        const int rc = CamOriginCall(0);
        Log("SoulCamera origin -> player (released) rc=%d", rc);
        onSeal = 0;
    } else if (onSeal && Now() >= nextLog) {
        nextLog = Now() + 1;
        Log("SoulCamera origin on yokai %llX: lock target player=%llX yokai=%llX", (unsigned long long)onSeal,
            (unsigned long long)LockTargetOf(player), (unsigned long long)LockTargetOf(onSeal));
    }
}
// SoulCameraVerticalTick helpers (split #163592)
static __forceinline void SoulCameraSessionEndLog(const bool active, const double& cap, const uint64_t& serial, const float& maxY) {
    if(g_cameraVerticalSession.load() && (!active || cap!=g_fh4.capT)) {
        Log("SoulCamera press=%llu max seal dY=%.2f (absolute seal-player Y)",serial,maxY);
        g_cameraVerticalSession.store(0);
    }
}
void SoulCameraVerticalTick(uint64_t player) {
    static soulcamera::Target target;
    float sp[4]={},pp[4]={};
    const uint64_t seal=g_fh4.seal;
    // All reads go through SEH Copy. Membership precedes actor reads; stable
    // key/root checks bracket the position copy to reject a recycled identity.
    static uint64_t boundSeal=0,boundRoot=0;static uint32_t boundKey=0;
    static double boundCap=-1;static bool rejected=false;
    if(boundCap!=g_fh4.capT || boundSeal!=seal) {
        boundCap=g_fh4.capT;boundSeal=seal;boundRoot=0;boundKey=0;rejected=false;
    }
    uint64_t rootBefore=0,rootAfter=0;uint32_t keyBefore=0,keyAfter=0;
    bool valid=g_cameraFollowVertical.load()!=0 && player && g_fh4.owner==player && seal && !rejected &&
        FormHideSealPresent(g_fhEnd.actorGlobal,seal)==1 &&
        Copy(&keyBefore,seal,4) && keyBefore && Copy(&rootBefore,seal+0x20,8) && rootBefore;
    if(valid) {
        if(!boundRoot){boundRoot=rootBefore;boundKey=keyBefore;}
        valid=rootBefore==boundRoot && keyBefore==boundKey &&
            Copy(sp,seal+0x110,16) && Copy(pp,player+0x110,16) &&
            Copy(&keyAfter,seal,4) && Copy(&rootAfter,seal+0x20,8) &&
            keyAfter==boundKey && rootAfter==boundRoot;
        if(!valid)rejected=true; // never adopt recycled storage within this capture
    }
    static uint64_t serial=0; static double cap=-1; static float maxY=0;
    const bool active=valid && std::isfinite(sp[1]) && std::isfinite(pp[1]);
    SoulCameraSessionEndLog(active, cap, serial, maxY);
    if(active && !g_cameraVerticalSession.load()) {
        cap=g_fh4.capT;maxY=0;g_cameraVerticalSession.store(++serial);
    }
    SoulCameraOriginTick(player,seal,active);
    {   // pc2 #148479: camera distance x sqrt(drawn size), 1..CameraSizeMaxPct/100, only while the camera is on the yokai
        float k=1.f; const float r=active && g_cameraOnYokai.load() ? FormDrawnSize(seal) : 0.f;
        if(r>1.f) k=(std::min)(std::sqrt(r),g_cameraSizeMax.load());
        static float logged=1.f; if(std::fabs(k-logged)>0.01f){Log("SoulCamera distance x%.2f (yokai drawn size x%.2f)",k,r);logged=k;}
        g_cameraSizeScale.store(k);
    }
    const float y=target.Sample(player,seal,g_fh4.capT,sp[1],pp[1],active);
    maxY=(std::max)(maxY,std::fabs(y));
    g_cameraVerticalTarget.store(y);g_cameraVerticalStamp.store(GetTickCount64());
}
extern "C" __declspec(dllexport) float Nioh3BossRematch_CameraVerticalTarget() {
    if(!g_cameraFollowVertical.load() || GetTickCount64()-g_cameraVerticalStamp.load()>250)return 0;
    return g_cameraVerticalTarget.load();
}
extern "C" __declspec(dllexport) float Nioh3BossRematch_CameraSizeScale() {
    if(GetTickCount64()-g_cameraVerticalStamp.load()>250)return 1.f;
    return g_cameraSizeScale.load();
}
extern "C" __declspec(dllexport) uint64_t Nioh3BossRematch_CameraVerticalSession() {
    if(!g_cameraFollowVertical.load() || GetTickCount64()-g_cameraVerticalStamp.load()>250)return 0;
    return g_cameraVerticalSession.load();
}
void FkSlot0Tick(uint64_t pchr) {  // game thread
    SealLifeTick();
    FormHideDirectTick(pchr);  // also restores a mode-3 hide after mode/capture changes
    FormHide4Tick(pchr);
    SoulCameraVerticalTick(pchr);
    if (const int mode = g_fhMode.load(); mode && mode != 3 && mode != 4) FormHideTick(pchr);  // pc #55327: native modes unchanged
    static uint64_t kicked = 0;
    const uint64_t cap = g_fs0CapChr.load();
    if (g_fs0Active.load() && cap && kicked != cap && g_fs0Mode.load() != 9 && Now() - g_fs0CapT >= 0.3) {
        kicked = cap;
        if (g_fzsMode.load()) {  // ally/pc #55150 [Spirit] FormZeroSlot=1: zero the player kind-0 slot +2C0..+2F7 (902C00 copies it into obj +190.. / +2A4..)
            const uint64_t ps = g_fs0FirstK0.load();
            char hb[0x38 * 3 + 4];
            Hex(hb, sizeof(hb), ps + 0x2C0, 0x38);
            static const uint8_t z[0x38] = {};
            const bool ok = ps && WrBytes(ps + 0x2C0, z, sizeof(z));
            Log("FormZeroSlot player slot %llX +2C0..+2F7 zeroed ok=%d (was %s)", (unsigned long long)ps, ok, hb);
        }
        Fs0Reload(pchr, "player after FormSlot0 apply");
        SwArm(g_fs0FirstK0.load(), "after-apply");
        SpArm();
    }
    {   // ally #55149 [Spirit] FormObjFix=1: 0.6 s after the capture (the player kind-0 slot has committed its own 40244A obj by then), copy the
        // seal obj's fields that differ onto the player obj: +004 dword (P=1 S=0), +190..+1AF (slot +2C0/+2D0 transform block, P 24.8/20.1/16.1 S 0),
        // +2A4 (slot +2F0), +2AC dword. 2 = also +370..+397 (P 30.0/-4.0/2, S 0/+4.0/-1). Logs before/after.
        static uint64_t fx = 0;
        if (g_foxMode.load() && g_fs0Active.load() && cap && fx != cap && Now() - g_fs0CapT >= 0.6) {
            fx = cap;
            uint64_t po = 0, so = 0;
            const uint64_t ps = g_fs0FirstK0.load(), ss = g_spSealSlot.load();
            if (ps) Rd(ps + 0x10, po);
            if (ss) Rd(ss + 0x10, so);
            uint32_t pid = 0, sid = 0;
            Rd(po, pid);
            Rd(so, sid);
            if (!po || !so || (pid >> 4) != (sid >> 4)) {
                Log("FormObjFix skipped: player obj=%llX id %X, seal obj=%llX id %X (need both, same id)", (unsigned long long)po, pid >> 4, (unsigned long long)so, sid >> 4);
            } else {
                struct { uint32_t off, len; } rg[] = {{0x4, 4}, {0x190, 0x20}, {0x2A4, 4}, {0x2AC, 4}, {0x370, 0x28}};
                const int n = g_foxMode.load() >= 2 ? 5 : 4;
                char hb[0x28 * 3 + 4], ha[0x28 * 3 + 4];
                for (int i = 0; i < n; ++i) {
                    uint8_t buf[0x28];
                    Hex(hb, sizeof(hb), po + rg[i].off, rg[i].len);
                    const bool ok = Copy(buf, so + rg[i].off, rg[i].len) && WrBytes(po + rg[i].off, buf, rg[i].len);
                    Hex(ha, sizeof(ha), po + rg[i].off, rg[i].len);
                    Log("FormObjFix player obj %llX +%03X ok=%d before %s after %s", (unsigned long long)po, rg[i].off, ok, hb, ha);
                }
            }
        }
    }
    {   // pc #54948 FormApply: 0.1 s and 1.0 s after the kick (kick = capture + 0.3 s)
        static uint64_t fa1 = 0, fa2 = 0;
        const double dt = Now() - g_fs0CapT;
        if (g_faMode.load() && g_fs0Active.load() && cap && kicked == cap) {
            if (fa1 != cap && dt >= 0.4) { fa1 = cap; FaApply(pchr, 1); }
            if (fa2 != cap && dt >= 1.3) { fa2 = cap; FaApply(pchr, 2); }
        }
        if (g_fcMode.load() && g_fs0Active.load() && cap && kicked == cap) FcTick(pchr, dt);  // pc #55034 FormCommit
        if (g_fatMode.load() && g_fs0Active.load() && cap && kicked == cap) FatTick(pchr, dt);  // pc #55111 FormAttach
    }
    const bool timeout = g_fs0Active.load() && Now() - g_fs0CapT > 60.0 && !FormHideEndHolding(pchr, cap);
    if (g_fs0Restore.exchange(0) || timeout) {
        if (g_fs0Active.exchange(0)) {
            g_fs0DoneChr.store(cap);
            // pc #56639: mode 9 is capture only (nothing swapped), so nothing to reload; the 60 s reload wrote -1 into 64 cached slots after a
            // shrine/area reload had freed them (crash at title: pointer 27A'FFFFFFFF).
            if (g_fs0Mode.load() != 9 && pchr == g_fs0SlotChr) Fs0Reload(pchr, timeout ? "player after FormSlot0 restore (60 s)" : "player after FormSlot0 restore");
            else Log("FormSlot0 restore%s: capture cleared, no slot reload (mode %d) t=%.3f", timeout ? " (60 s)" : "", g_fs0Mode.load(), Now());
        }
        g_fs0Id.store(0);
        g_fs0CapChr.store(0);
        kicked = 0;
    }
}
uint64_t FkPack(uint64_t key) {
    uint64_t m = 0;
    const uintptr_t fn = GFn(Grva(kTableFindFn), "soul core key pack 133440 (game address not found)");
    if (!fn || !Grva(kTableMgrGlobal) || !Rd(GameAt(Grva(kTableMgrGlobal)), m) || !m) return 0;
    __try {
        return ((uint64_t(*)(uint64_t, uint64_t))fn)(m, key);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
uint64_t FkModel(uint64_t key, int& fault) {
    fault = 0;
    const uintptr_t fn = GFn(Grva(kFormModelFn), "soul core model lookup 1175400 (game address not found)");
    if (!fn) { fault = 1; return 0; }
    __try {
        return ((uint64_t(*)(uint64_t, uint32_t))fn)(key, 3);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        fault = 1;
        return 0;
    }
}
uint64_t FkGameKey(uint32_t id) {  // 0x134314(-, id) = 0x300000000 + id with the game's optional remap (SetForm 74C675)
    const uintptr_t fn = GFn(Grva(0x134314), "soul core game key 134314 (game address not found)");
    if (!fn) return 0;
    __try {
        return ((uint64_t(*)(uint64_t, uint32_t))fn)(0, id);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
// #136368 (human #136365/#136374: 'weird delay' on the first one or two uses after starting the game). Live pid 51048: the first use of
// 5216E bound its yokai 2.06 s after the press (cold-wait, the game loading that character), every later use 0.42 s; no mod work
// in the gap (60 fps held). Fix, every core: once the equipped cores are known, request each one's character resources with the
// game's own Load::Character call (3F9E58(id,2,0), the Training boss preload) and hold that ref while it stays equipped; an
// unequipped core's ref goes back with 1C1DF80(id,0) (exact inverse). Already loaded = no ref taken. [Spirit] FormPreloadCores=0: off.
std::atomic<int> g_formPreload{1};
uint64_t FkGameKey(uint32_t id);
uint64_t FkPack(uint64_t key);
bool CoreResReady(uint32_t id) {
    if (!id) return false;
    const uint64_t key = FkGameKey(id);
    const uint64_t e = key ? FkPack(key) : 0;
    uint8_t v = 0;
    return e && Rd(e + 0x2C8, v) && v != 0;
}
// TASK #143219 (human #143217): soul core smoke preload check. Static RE D:/nioh3-re/formsize-143133/re-smoke.md: EffectCreate 4CE90C
// resolves an id through 0x4CFA64(0, id), a pure map lookup that is non-zero only once a loaded effect file registered that id; a miss
// spawns nothing (no late spawn, no queued load). The smoke comes with the yokai's character pack, which FormPreloadCores already loads
// with 3F9E58, so when each equipped core is ready this checks every smoke id (shared cover/exit smoke 62557 62DF5, the learned exit
// centre ids, SealExitFxId) and logs which are ready before the first use. [Spirit] FormPreloadSmoke=0: off.
std::atomic<int> g_formPreloadSmoke{1};
static bool FxIdRegistered(uint32_t id) {
    const uint32_t r = Grva(0x4CFA64);
    if (!r) return false;
    __try { return ((uint32_t(*)(uint64_t, uint32_t))(g_base + r))(0, id) != 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static void FormPreloadSmokeCheck(int y, uint32_t core) {
    if (!g_formPreloadSmoke.load()) return;
    uint32_t ids[32]; int n = 0;
    auto add = [&](uint32_t v) { if (!v || n >= 32) return; for (int i = 0; i < n; ++i) if (ids[i] == v) return; ids[n++] = v; };
    add(0x62557); add(0x62DF5);
    for (int i = 0; i < g_fxrCtrN; ++i) add(g_fxrCtr[i]);
    for (int i = 0; i < g_sxfN; ++i) add(g_sxfIds[i]);
    int ready = 0; char miss[256] = {}; size_t m = 0;
    for (int i = 0; i < n; ++i) {
        if (FxIdRegistered(ids[i])) ++ready;
        else if (m + 8 < sizeof miss) m += (size_t)snprintf(miss + m, sizeof miss - m, " %X", ids[i]);
    }
    Log("FormPreload smoke Y%d core %X: %d/%d smoke effects ready before the first use%s%s", y + 1, core, ready, n, ready < n ? ", not ready:" : "", miss);
}
struct CorePre { uint32_t id = 0; double reqT = -1; bool held = false, done = false; };
CorePre g_corePre[2];
// #136427 (regression): the live yokai holds no type-3 ref of its own (notes/rva-1C1DF80-2026-10-15.md s3), so an Equip core swap
// mid-form must not drop our ref while that core's yokai is out: a release waits here until no form and no ghost seal are alive.
uint32_t g_preRelease[8]; int g_preReleaseN = 0;
void CorePreloadTick() {  // game thread (PickPoll), 4 Hz
    static double last = -100;
    const double now = Now();
    if (now - last < 0.25) return;
    last = now;
    const bool busy = PickFormActive() || PickGhostAlive();
    if (g_preReleaseN && !busy) {
        for (int i = 0; i < g_preReleaseN; ++i) {
            if (const uint32_t rel = Grva(kCoreReleaseFn)) {
                __try { ((void (*)(uint32_t, uint32_t))(g_base + rel))(g_preRelease[i], 0); } __except (EXCEPTION_EXECUTE_HANDLER) {}
            }
            Log("FormPreload core %X: deferred ref released (1C1DF80), form over", g_preRelease[i]);
        }
        g_preReleaseN = 0;
    }
    const bool on = g_formPreload.load() != 0 && g_equippedReady.load() && (gamerva::g_known || IsDlc2());
    for (int y = 0; y < 2; ++y) {
        CorePre& p = g_corePre[y];
        const uint32_t id = on ? g_equippedCore[y].load() : p.id;  // off / not ready: keep what we hold (a load screen must not drop it)
        if (id == p.id) {
            if (p.held && !p.done && (CoreResReady(id) || now - p.reqT > 30.0)) {
                p.done = true;
                Log("FormPreload Y%d core %X: %s %.0f ms after the request", y + 1, id, CoreResReady(id) ? "ready" : "still not ready", (now - p.reqT) * 1000.0);
                FormPreloadSmokeCheck(y, id);  // TASK #143219
            }
            continue;
        }
        if (p.held && p.id) {
            const uint32_t old = p.id;
            if (busy && g_preReleaseN < (int)(sizeof g_preRelease / sizeof g_preRelease[0])) {
                g_preRelease[g_preReleaseN++] = old;
                Log("FormPreload Y%d core %X unequipped during a form: ref release deferred until the form ends", y + 1, old);
            } else {
                if (const uint32_t rel = Grva(kCoreReleaseFn)) {
                    __try { ((void (*)(uint32_t, uint32_t))(g_base + rel))(old, 0); } __except (EXCEPTION_EXECUTE_HANDLER) {}
                }
                Log("FormPreload Y%d core %X unequipped: ref released (1C1DF80)", y + 1, old);
            }
        }
        p = CorePre{};
        p.id = id;
        if (!id) continue;
        if (CoreResReady(id)) { p.done = true; Log("FormPreload Y%d core %X: already loaded, no request", y + 1, id); FormPreloadSmokeCheck(y, id); continue; }
        bool fault = false;
        const uint32_t reqFn = Grva(0x3F9E58);
        if (!reqFn) fault = true;
        else { __try { ((void (*)(uint32_t, uint32_t, uint32_t))(g_base + reqFn))(id, 2, 0); } __except (EXCEPTION_EXECUTE_HANDLER) { fault = true; } }
        p.held = !fault; p.reqT = now; p.done = fault;
        Log("FormPreload Y%d core %X: %s t=%.3f", y + 1, id, fault ? "request faulted (left to the first use)" : "character resources requested (3F9E58)", now);
    }
}
uint64_t FkRec(uint32_t id) {
    uint64_t ctx = 0, db = 0;
    const uintptr_t fn = GFn(Grva(kSoulCoreRecFn), "soul core record lookup 3748E0 (game address not found)");
    if (!fn || !Grva(kDataDbGlobal) || !Rd(GameAt(Grva(kDataDbGlobal)), ctx) || !ctx || !Rd(ctx + 0x3F0, db) || !db) return 0;
    __try {
        return ((uint64_t(*)(uint64_t, uint32_t))fn)(db, id);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
uint32_t FkPlayerSlot0Off() {
    static std::atomic<uint32_t> cached{0};
    uint32_t v = cached.load(std::memory_order_relaxed);
    if (v) return v;
    v = 0xCDu * 0x18u;
    const uint32_t callRva = Grva(0x23A910B);
    uint8_t c[5] = {}, f[36] = {};
    if (g_base && callRva && Copy(c, g_base + callRva, sizeof(c)) && c[0] == 0xE8) {
        int32_t rel = 0;
        memcpy(&rel, c + 1, 4);
        if (Copy(f, g_base + callRva + 5 + rel, sizeof(f)) && f[19] == 0x48 && f[20] == 0x63 && f[21] == 0xC1) {
            if (f[22] == 0x48 && f[23] == 0x8D && f[24] == 0x0C && f[25] == 0x40 &&
                f[26] == 0x48 && f[27] == 0x8B && f[28] == 0x84 && f[29] == 0xCA) {
                uint32_t off = 0;
                memcpy(&off, f + 30, 4);
                if (off >= 0x100u && off <= 0x4000u) v = off;
            } else if (f[22] == 0x48 && f[23] == 0x05 && f[28] == 0x48 && f[29] == 0x8D && f[30] == 0x04 && f[31] == 0x40) {
                uint32_t idx = 0;
                memcpy(&idx, f + 24, 4);
                if (idx >= 0x10u && idx <= 0x400u) v = idx * 0x18u;
            }
        }
    }
    cached.store(v, std::memory_order_relaxed);
    return v;
}
uint64_t FkPlayer() {
    uint64_t pt = 0, pl = 0;
    return G_PTAB && Rd(G_PTAB, pt) && pt && Rd(pt + FkPlayerSlot0Off(), pl) ? pl : 0;
}
// pc #55219 [Spirit] EquipDiff=1, log only: which player structure changes when one armor piece is equipped. A side thread snapshots every
// 250 ms: player chr 0..0x10000 (incl. the chr+9F0 part slots and the part-46 slot at ~chr+9F90), appearance blk [chr+560] 0..0x840, and the
// first 0x400 of every object pointer found at slot+10 for the 64 slots after chr+A10 (stride 0x340). Trigger = blk dword +814 goes 0 -> !0 or
// the record blk+C..+53C changes. before = snapshot 0.5 s before the trigger, after = 2 s after it; noise = offsets that also differ between two
// pre-trigger snapshots (0.75 s / 0.5 s before). Logs every non-noise differing qword (cap 500 lines per trigger, 3 triggers).
struct EdSnap { uint64_t chr, blk; double t; uint8_t c[0x10000]; uint8_t b[0x840]; uint64_t obj[64]; uint8_t o[64][0x400]; };
static EdSnap* g_edRing = nullptr;  // 4 entries
static void EdTake(EdSnap& s, uint64_t chr) {
    s.chr = chr;
    s.t = Now();
    s.blk = 0;
    Rd(chr + 0x560, s.blk);
    if (!Copy(s.c, chr, sizeof(s.c))) memset(s.c, 0, sizeof(s.c));
    if (!s.blk || !Copy(s.b, s.blk, sizeof(s.b))) memset(s.b, 0, sizeof(s.b));
    const uint32_t slotBase = ActorHiOff(0xA10);
    for (int i = 0; i < 64; ++i) {
        s.obj[i] = 0;
        Rd(chr + slotBase + (uint64_t)i * 0x340 + 0x10, s.obj[i]);
        if (!s.obj[i] || !Copy(s.o[i], s.obj[i], 0x400)) memset(s.o[i], 0, 0x400);
    }
}
static uint32_t EdRecHash(const EdSnap& s) {
    uint32_t h = 2166136261u;
    for (int i = 0xC; i < 0x53C; ++i) h = (h ^ s.b[i]) * 16777619u;
    return h;
}
static int EdDiff(const char* tag, const uint8_t* a, const uint8_t* b, const uint8_t* n0, const uint8_t* n1, size_t len, uint64_t base, int budget) {
    int lines = 0, noisy = 0, diffs = 0;
    for (size_t off = 0; off + 8 <= len; off += 8) {
        if (!memcmp(a + off, b + off, 8)) continue;
        if (memcmp(n0 + off, n1 + off, 8)) { ++noisy; continue; }
        ++diffs;
        if (lines < budget) {
            uint64_t x, y;
            memcpy(&x, a + off, 8);
            memcpy(&y, b + off, 8);
            Log("EquipDiff %s +%05zX (%llX): %016llX -> %016llX", tag, off, (unsigned long long)(base + off), (unsigned long long)x, (unsigned long long)y);
            ++lines;
        }
    }
    Log("EquipDiff %s: %d changed qwords (%d logged), %d noisy skipped", tag, diffs, lines, noisy);
    return lines;
}
// EdThread helpers (split #161540)
static void EdDiffAll(uint64_t chr, const EdSnap& before, const EdSnap* after, const EdSnap& old) {
    int budget = 500;
    budget -= EdDiff("CHR", before.c, after->c, old.c, before.c, sizeof(before.c), chr, budget);
    budget -= EdDiff("BLK", before.b, after->b, old.b, before.b, sizeof(before.b), before.blk, budget > 0 ? budget : 0);
    for (int i = 0; i < 64 && budget > 0; ++i) {
        if (before.obj[i] != after->obj[i]) {
            Log("EquipDiff SLOT %d (+%X) obj %llX -> %llX", i, ActorHiOff(0xA10) + i * 0x340, (unsigned long long)before.obj[i], (unsigned long long)after->obj[i]);
            --budget;
        } else if (before.obj[i]) {
            char tg[32];
            snprintf(tg, sizeof(tg), "SLOT%d.OBJ", i);
            budget -= EdDiff(tg, before.o[i], after->o[i], old.o[i], before.o[i], 0x400, before.obj[i], budget);
        }
    }
}
DWORD WINAPI EdThread(LPVOID) {
    g_edRing = (EdSnap*)VirtualAlloc(nullptr, sizeof(EdSnap) * 6, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!g_edRing) { Log("EquipDiff: no memory"); return 0; }
    EdSnap* after = g_edRing + 4;
    EdSnap* tmp = g_edRing + 5;
    int n = 0, triggers = 0;
    uint32_t lastDirty = 0, lastHash = 0;
    bool haveHash = false;
    Log("EquipDiff: armed (snapshot every 250 ms, trigger = blk+814 0->!0 or record change)");
    while (triggers < 3) {
        Sleep(250);
        const uint64_t chr = FkPlayer();
        if (!chr) { n = 0; haveHash = false; continue; }
        EdSnap& cur = g_edRing[n % 4];
        EdTake(cur, chr);
        ++n;
        uint32_t dirty = 0;
        memcpy(&dirty, cur.b + 0x814, 4);
        const uint32_t h = EdRecHash(cur);
        // ally #55240 run: removing the chest piece fired neither trigger (the player wears a fixed appearance), so also trigger on any chr+A10
        // slot obj change, or by hand: the file EquipDiff.go next to the ASI (deleted when seen; 'touch' it right before the change)
        static uint64_t lastObjSum = 0;
        uint64_t objSum = 0;
        for (int i = 0; i < 64; ++i) objSum = objSum * 31 + cur.obj[i];
        wchar_t gof[MAX_PATH];
        swprintf_s(gof, L"%sEquipDiff.go", ModDir());
        const bool manual = GetFileAttributesW(gof) != INVALID_FILE_ATTRIBUTES && DeleteFileW(gof);
        const bool slotTrig = n > 4 && lastObjSum && objSum != lastObjSum;
        lastObjSum = objSum;
        if (manual) Log("EquipDiff: manual trigger file seen");
        const bool trig = n > 4 && (manual || slotTrig || (cur.blk && ((dirty && !lastDirty) || (haveHash && h != lastHash))));
        const uint32_t ld = lastDirty, lh = lastHash;
        lastDirty = dirty;
        lastHash = h;
        haveHash = cur.blk != 0;
        if (!trig) continue;
        ++triggers;
        // ring: cur = n-1, before = n-3 (0.5 s), noise pair = n-4 (0.75 s) vs n-3
        EdSnap& before = manual ? cur : g_edRing[(n - 3) % 4];
        EdSnap& old = manual ? g_edRing[(n - 2) % 4] : g_edRing[(n - 4) % 4];
        Log("EquipDiff TRIGGER #%d%s chr=%llX blk=%llX +814 %08X -> %08X rec hash %08X -> %08X t=%.3f (before t=%.3f)", triggers,
            manual ? " (manual, after = +12 s)" : slotTrig ? " (slot obj change)" : "", (unsigned long long)chr,
            (unsigned long long)cur.blk, ld, dirty, lh, h, cur.t, before.t);
        Sleep(manual ? 12000 : 2000);  // manual: 12 s to make the change in the menu and close it
        EdTake(*after, chr);
        if (after->chr != before.chr) { Log("EquipDiff: player chr changed, skipped"); continue; }
        EdDiffAll(chr, before, after, old);
        (void)tmp;
        n = 0;  // rebuild the baseline ring
    }
    Log("EquipDiff: done (%d triggers)", triggers);
    return 0;
}
void EdStart() {
    if (!g_base) g_base = g_img.base;
    if (!G_PTAB) G_PTAB = Site("g:PlayerTab");
    HANDLE t = CreateThread(nullptr, 0, &EdThread, nullptr, 0, nullptr);
    if (t) CloseHandle(t);
}
struct FkChr {
    uint64_t chr, M, m8, m10, key, gkey, model, pack;
    uint32_t w0, idx;
    int loaded, fault;
};
void FkRead(uint64_t chr, FkChr& o) {
    memset(&o, 0, sizeof(o));
    o.chr = chr;
    o.loaded = -1;
    if (!chr) return;
    Rd(chr, o.w0);
    o.key = 0x300000000ull + (o.w0 >> 4);
    o.gkey = FkGameKey(o.w0 >> 4);
    if (Rd(chr + 0x50, o.M) && o.M) {
        Rd(o.M + 8, o.m8);
        Rd(o.M + 0x10, o.m10);
        Rd(o.M + 0xA0, o.idx);
    }
    o.pack = FkPack(o.key);
    uint8_t l = 0;
    if (o.pack && Rd(o.pack + 0x2C8, l)) o.loaded = l;
    o.model = FkModel(o.key, o.fault);
}
void FkLogChr(const char* who, const FkChr& c) {
    Log("FormKey %s chr=%llX [chr]=%X id=[chr]>>4=%X key=%llX gamekey(134314)=%llX pack=%llX loaded=%d model=1175400(key,3)=%llX fault=%d M=[chr+50]=%llX [M+8]=%llX [M+10]=%llX idxA0=%u match8=%d match10=%d",
        who, (unsigned long long)c.chr, c.w0, c.w0 >> 4, (unsigned long long)c.key, (unsigned long long)c.gkey, (unsigned long long)c.pack, c.loaded,
        (unsigned long long)c.model, c.fault, (unsigned long long)c.M, (unsigned long long)c.m8, (unsigned long long)c.m10, c.idx & 0xFF,
        c.model && c.model == c.m8, c.model && c.model == c.m10);
}
// 2916C5C entry (rcx = spirit mgr): creator inputs [mgr+0x10] and rec+0x38 charId (logged when mgr/id changes)
void HkFormKeySpawn(uint64_t a, uint64_t, uint64_t, uint64_t, const uint64_t*) {
    if (!g_fkOn.load() || a < 0x10000) return;
    uint32_t id = 0xFFFFFFFF;
    Rd(a + 0x10, id);
    const bool chg = g_fkMgr.exchange(a) != a;
    if (g_fkMgrId.exchange(id) == id && !chg) return;
    const uint64_t rec = id != 0xFFFFFFFF ? FkRec(id) : 0;
    uint32_t charId = 0;
    if (rec) Rd(rec + 0x38, charId);
    g_fkLogged.store(0);  // a new summon: log its chr again once it is loaded
    Log("FormKey creator 2916C5C mgr=%llX [mgr+10]=%u(0x%X) rec=%llX charId[rec+38]=%u(0x%X) t=%.3f", (unsigned long long)a, id, id,
        (unsigned long long)rec, charId, charId, Now());
}
int FkSetFormCall(uint64_t st, uint32_t x, int& ret) {
    const uintptr_t fn = GFn(Grva(kSetFormFn), "soul core SetForm call 74C2FC (game address not found)");
    if (!fn) return 1;
    __try {
        ret = ((uint8_t(*)(uint64_t, uint32_t))fn)(st, x);
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 1;
    }
}
void FkSwap(uint64_t st, uint64_t key) {
    uint64_t pchr = 0, M = 0, m10a = 0, m10b = 0, d8a = 0, d8b = 0;
    uint32_t a68 = 0, a68b = 0;
    Rd(st + 0xE0, pchr);
    if (pchr && Rd(pchr + 0x50, M) && M) Rd(M + 0x10, m10a);
    Rd(st + 0xA68, a68);
    Rd(st + 0x1D8, d8a);
    uint32_t x = g_fkX.load();
    if (!x) x = a68 ? a68 : 0x6E73;
    if (x == a68) WrU32(st + 0xA68, 0);  // 74C608 returns early when id == [state+A68]
    g_fkHits = 0;
    g_fkCell = key;
    Log("FormKey swap called 74C2FC(state=%llX, X=%X) key=%llX A68 was %X chr=[state+E0]=%llX [[chr+50]+10]=%llX state+1D8=%llX", (unsigned long long)st, x,
        (unsigned long long)key, a68, (unsigned long long)pchr, (unsigned long long)m10a, (unsigned long long)d8a);
    int ret = -1;
    const int fault = FkSetFormCall(st, x, ret);
    const uint64_t left = g_fkCell;
    g_fkCell = 0;  // disarm (the stub clears it itself when it fires)
    if (M) Rd(M + 0x10, m10b);
    Rd(st + 0xA68, a68b);
    Rd(st + 0x1D8, d8b);
    if (fault && x == a68) WrU32(st + 0xA68, a68);
    Log("FormKey swap ret al=%d fault=%d overrideHits=%ld cellLeft=%llX A68 %X -> %X [[chr+50]+10] %llX -> %llX state+1D8 %llX -> %llX", ret & 0xFF, fault, g_fkHits,
        (unsigned long long)left, a68, a68b, (unsigned long long)m10a, (unsigned long long)m10b, (unsigned long long)d8a, (unsigned long long)d8b);
}
// pc #56639: the player chr changed (title, area load): forget everything bound to the old one. Never call the game with the old actors.
void FormPlayerChange(uint64_t pchr) {
    static uint64_t last = 0;
    if (pchr == last) return;
    const uint64_t old = last;
    last = pchr;
    if (!old) return;
    const uint64_t held = g_sdHeld;
    g_sdHeld = 0; g_sdSkips = 0;
    g_fs0Active.store(0); g_fs0CapChr.store(0); g_fs0Id.store(0); g_fs0Restore.store(0);
    Log("FormReset player chr %llX -> %llX: dropped held seal %llX, FormSlot0 capture cleared, FormHide=4 owner %llX (ends as player-change)",
        (unsigned long long)old, (unsigned long long)pchr, (unsigned long long)held, (unsigned long long)g_fh4.owner);
}
// pc #56639: the human stayed invincible after a FormHide=4 form. The player's i-frame flag is ctrl+EA0 (Training frame meter, pc #35618;
// dodge sets it ~0.34 s). [Spirit] FormInvulnFix=1 (default): for 10 s after the form ends, an EA0 that stays set > 0.6 s is cleared.
// Also logs EA0 during/after the form and a diff of ctrl 0..0x1000 / chr 0..0xC000 (before the form vs. 1 s and 2 s after, stable values only).
std::atomic<int> g_fiFix{1};
struct FiSnap { uint8_t c[0x1000]; uint8_t p[0xC000]; bool ok; };
static FiSnap* g_fiSnap = nullptr;  // [0] before, [1] end+1 s, [2] end+2 s
static void FiTake(FiSnap& s, uint64_t ctrl, uint64_t chr) { s.ok = Copy(s.c, ctrl, sizeof(s.c)) && Copy(s.p, chr, sizeof(s.p)); }
static void FiDiff(const char* nm, const uint8_t* b, const uint8_t* a1, const uint8_t* a2, size_t n, int& lines) {
    for (size_t o = 0; o + 4 <= n && lines < 120; o += 4) {
        uint32_t vb, v1, v2;
        memcpy(&vb, b + o, 4); memcpy(&v1, a1 + o, 4); memcpy(&v2, a2 + o, 4);
        if (v1 != v2 || v1 == vb) continue;
        ++lines;
        Log("FormInvuln diff %s+%zX before %08X after %08X", nm, o, vb, v1);
    }
}
void FormInvulnTick(uint64_t ctrl, uint64_t pchr) {
    static bool was = false;
    static double endT = -1, stuck = -1, nextLog = 0;
    static int snaps = 0;
    const double now = Now();
    const uint32_t iframeOff = ActCtrlIframeOff();
    uint8_t e = 0;
    Rd(ctrl + iframeOff, e);
    if (g_fh4.owner && g_fh4.owner == pchr) {
        if (!was) {
            was = true;
            if (!g_fiSnap) g_fiSnap = new (std::nothrow) FiSnap[3];
            if (g_fiSnap) FiTake(g_fiSnap[0], ctrl, pchr);
            snaps = 1;
            Log("FormInvuln form start ctrl=%llX EA0=%u act=0x%X", (unsigned long long)ctrl, e, PlayerActId(pchr));
        } else if (now >= nextLog) {
            Log("FormInvuln during form EA0=%u act=0x%X", e, PlayerActId(pchr));
        }
        if (now >= nextLog) nextLog = now + 2;
        return;
    }
    if (was) { was = false; endT = now; stuck = -1; nextLog = 0; Log("FormInvuln form end EA0=%u act=0x%X", e, PlayerActId(pchr)); }
    if (endT < 0) return;
    const double dt = now - endT;
    if (dt > 10) { endT = -1; return; }
    if (g_fiSnap && snaps == 1 && dt >= 1.0) { FiTake(g_fiSnap[1], ctrl, pchr); snaps = 2; }
    if (g_fiSnap && snaps == 2 && dt >= 2.0) {
        FiTake(g_fiSnap[2], ctrl, pchr); snaps = 3;
        int lines = 0;
        if (g_fiSnap[0].ok && g_fiSnap[1].ok && g_fiSnap[2].ok) {
            FiDiff("ctrl", g_fiSnap[0].c, g_fiSnap[1].c, g_fiSnap[2].c, sizeof(g_fiSnap[0].c), lines);
            FiDiff("chr", g_fiSnap[0].p, g_fiSnap[1].p, g_fiSnap[2].p, sizeof(g_fiSnap[0].p), lines);
        }
        Log("FormInvuln diff done: %d stable changed dwords (snap ok %d%d%d)", lines, g_fiSnap[0].ok, g_fiSnap[1].ok, g_fiSnap[2].ok);
    }
    if (now >= nextLog) { nextLog = now + 1; Log("FormInvuln after form +%.1f s EA0=%u act=0x%X", dt, e, PlayerActId(pchr)); }
    if (!e) { stuck = -1; return; }
    if (stuck < 0) { stuck = now; return; }
    if (now - stuck > 0.6 && g_fiFix.load()) {
        const uint8_t z = 0;
        const bool ok = WrBytes(ctrl + iframeOff, &z, 1);
        Log("FormInvuln: ctrl+EA0 stuck at %u for %.2f s after the form - cleared ok=%d act=0x%X", e, now - stuck, ok, PlayerActId(pchr));
        stuck = -1;
    }
}
// 2E6C34 entry (rcx = input state; game thread): spirit chr check + the pending swap
// split from HkFormKeyInputBody (#160413): FormKey model / key-swap arming at the first load of a summon or seal chr
static void FkSpawnArm(uint64_t pchr, uint64_t schr, bool seal, const FkChr& s, const FkChr& p, uint64_t dkey) {
        if (seal && g_fkModelMode.load() && g_fkSwap.load() && ScOn()) {  // human #61869: forms OFF = no model / key swap
            if (s.m10 && s.m10 != p.m8 && s.m10 != p.m10) {
                g_fkSwap.store(0);
                g_fkMHits = 0;
                g_fkMVal = s.m10;
                g_fkMArmT = Now();
                g_fkMCell = s.m10;
                g_fkMSchr.store(schr);
                g_fkPartHits = 0;
                g_fkPartSwaps = 0;
                Log("FormKey PART armed FormPart=%d: seal chr=%llX sealBody[[schr+E8]+248]=%X F26C4(seal)=%X F26C4(player)=%X", g_fkPartMode.load(),
                    (unsigned long long)schr, FkSealBody(schr), FkBodyId(schr), FkBodyId(pchr));
                g_tenReq.store(1);  // the game's own LA transform request on the next 2E6C34 call
                Log("FormKey MODEL armed: 74C79D returns seal [[chr+50]+10]=%llX once (player M+8=%llX M+10=%llX); LA request 0x4E queued",
                    (unsigned long long)s.m10, (unsigned long long)p.m8, (unsigned long long)p.m10);
            } else {
                g_fkLogged.store(0);  // look at the next seal spawn (the 2nd figure)
                Log("FormKey MODEL: seal chr has no own slot-1 model (M+10=%llX) - waiting for the next spawn", (unsigned long long)s.m10);
            }
        } else if (!g_fkAppearMode.load() && ScOn() && g_fkSwap.exchange(0)) {  // FormAppear replaces the key swap
            uint64_t key = s.gkey ? s.gkey : s.key;
            if (dkey && (key == (p.gkey ? p.gkey : p.key) || !s.w0)) key = dkey;
            g_fkPendKey.store(key);
            g_fkPendT = Now();
            g_fkPendPolls = 0;
            Log("FormKey swap armed key=%llX: waiting for its pack (+2C8), timeout 5 s", (unsigned long long)key);
        }
}
// split from HkFormKeyInputBody (#160413): log the loaded summon / seal chr once and arm the swap
static void FkSpawnLoaded(uint64_t pchr, uint64_t mgr, uint64_t inst, uint64_t schr, uint64_t sst, bool seal, uint32_t sealDesc) {
    if (schr && sst == 2 && g_fkLogged.exchange(schr) != schr) {
        FkChr s, p;
        FkRead(schr, s);
        FkRead(pchr, p);
        uint32_t id = 0xFFFFFFFF, charId = 0;
        if (!seal) Rd(mgr + 0x10, id);
        const uint64_t rec = id != 0xFFFFFFFF ? FkRec(id) : 0;
        if (rec) Rd(rec + 0x38, charId);
        if (seal)
            Log("FormKey seal chr loaded (683F74/65A8A8 path) chr=%llX desc[0]=%X motion=%X t=%.3f", (unsigned long long)schr, sealDesc, g_fkSealMotion.load(), Now());
        else
            Log("FormKey summon loaded mgr=%llX inst=%llX state=%llu [mgr+10]=%u(0x%X) rec=%llX charId[rec+38]=%u(0x%X) t=%.3f", (unsigned long long)mgr,
                (unsigned long long)inst, (unsigned long long)sst, id, id, (unsigned long long)rec, charId, charId, Now());
        FkLogChr("spirit", s);
        FkLogChr("player", p);
        FkAppearLog(seal ? "seal" : "spirit", schr);
        FkAppearLog("player", pchr);
        if (seal && !g_fkAppSeal.load() && g_ppOn.load()) {  // pc2 #4045 run: the title screen used all 4000 lines; fresh budget at the first seal chr
            Log("PartProbe: budget reset at first seal chr (so far F3D78 %ld, 2C4450 %ld calls)", g_ppF3Hits, g_ppC4Hits);
            InterlockedExchange(&g_ppLines, 0);
        }
        if (seal && g_fkAppearMode.load() && ScOn()) FkAppearApply(pchr, schr);  // human #61869
        // ally #54204: the seal figures shared the player's model pointer. If the chr key is the player's own, use desc[0] as the body id.
        uint64_t dkey = 0, dpack = 0;
        uint8_t dl = 0;
        if (seal && sealDesc) {
            dkey = FkGameKey(sealDesc);
            if (!dkey) dkey = 0x300000000ull + sealDesc;
            dpack = FkPack(dkey);
            if (dpack) Rd(dpack + 0x2C8, dl);
            int f = 0;
            const uint64_t dm = FkModel(dkey, f);
            Log("FormKey seal desc key=%llX pack=%llX loaded=%u model=1175400(key,3)=%llX fault=%d sameAsPlayerKey=%d", (unsigned long long)dkey,
                (unsigned long long)dpack, dl, (unsigned long long)dm, f, (s.gkey ? s.gkey : s.key) == (p.gkey ? p.gkey : p.key));
        }
        FkSpawnArm(pchr, schr, seal, s, p, dkey);
    }
}
// FkModelSlotTick helpers (split #164678)
static __forceinline void FkRebuild(const uint64_t& pchr, const uint8_t& ix, bool& rebuilt, const double& ixOnT) {
    if (ix && !rebuilt && g_fkPartMode.load() >= 2 && g_fkPartSwaps == 0 && ixOnT && Now() - ixOnT > 0.3) {
        rebuilt = true;
        const LONG h0 = g_fkPartHits;
        const bool ok = FkRebuildParts(pchr);
        Log("FormKey PART forced rebuild F3478(chr+9F0,0) ok=%d part47 loads %ld -> %ld swaps=%ld t+%.2f s", ok, h0, g_fkPartHits, g_fkPartSwaps,
            Now() - g_fkMArmT);
    }
}
static __forceinline void FkIxLog(const uint64_t& a, const uint8_t& ix, uint8_t& lastIx, const uint64_t& slot, const uint64_t& cur) {
    if (ix != lastIx) {
        uint32_t a68 = 0;
        Rd(a + 0xA68, a68);
        Log("FormKey MODEL player idxA0 %u -> %u slot=%llX cur=%llX A68=%X t+%.2f s", lastIx, ix, (unsigned long long)slot, (unsigned long long)cur, a68,
            Now() - g_fkMArmT);
        lastIx = ix;
    }
}
static __forceinline void FkWrite(const uint64_t& slot, const uint64_t& cur, const uint8_t& ix, uint64_t& wSlot, uint64_t& wOld, double& lastRe) {
    if (slot && cur != g_fkMVal) {
        if (wSlot != slot) { wSlot = slot; wOld = cur; }
        const bool ok = WrBytes(slot, (const void*)&g_fkMVal, 8);
        if (Now() - lastRe > 1.0) {
            lastRe = Now();
            Log("FormKey MODEL WRITE active slot idx=%u [%llX] %llX -> %llX ok=%d t+%.2f s", ix, (unsigned long long)slot, (unsigned long long)cur,
                (unsigned long long)g_fkMVal, ok, Now() - g_fkMArmT);
        }
    }
}
static __forceinline void FkRestore(const bool& ended, uint64_t& wSlot, uint64_t& wOld, uint8_t& lastIx) {
    if (ended || Now() - g_fkMArmT > 90.0) {
        if (wSlot && wOld) {
            uint64_t v = 0;
            if (Rd(wSlot, v) && v == g_fkMVal) WrBytes(wSlot, &wOld, 8);
        }
        Log("FormKey MODEL %s: restored [%llX] <- %llX, hits74C79D=%ld part47Loads=%ld part47Swaps=%ld", ended ? "LA ended" : "TIMEOUT 90 s",
            (unsigned long long)wSlot, (unsigned long long)wOld, g_fkMHits, g_fkPartHits, g_fkPartSwaps);
        g_fkMSchr.store(0);
        if (g_fs0Active.load()) g_fs0Restore.store(1);
        wSlot = wOld = 0;
        lastIx = 0xFF;
        g_fkMCell = 0;
        g_fkMVal = 0;
    }
}
// split from HkFormKeyInputBody (#160413): model mode, keep the seal model in the player's active slot and restore it
static void FkModelSlotTick(uint64_t a, uint64_t pchr) {
    if (g_fkMVal) {  // model mode. ally #54340: the LA transform does not pass 74C79D; it switches the player's active slot ([M+A0] 0 -> 2) to
        // the LA model. So while armed, put the seal yokai's model into the ACTIVE slot [M+8+idx*8] (idx != 0) and keep it there; restore at idx 0.
        static uint64_t wSlot = 0, wOld = 0;
        static uint8_t lastIx = 0xFF;
        static double lastRe = 0;
        uint64_t M = 0;
        uint8_t ix = 0;
        if (Rd(pchr + 0x50, M) && M) Rd(M + 0xA0, ix);
        const uint64_t slot = M && ix ? M + 8 + 8ull * ix : 0;
        uint64_t cur = 0;
        if (slot) Rd(slot, cur);
        static double ixOnT = 0;
        static bool rebuilt = false;
        if (!ix) ixOnT = 0;
        else if (!ixOnT) { ixOnT = Now(); rebuilt = false; }
        FkRebuild(pchr, ix, rebuilt, ixOnT);
        FkIxLog(a, ix, lastIx, slot, cur);
        FkWrite(slot, cur, ix, wSlot, wOld, lastRe);
        const bool ended = wSlot && !ix;
        FkRestore(ended, wSlot, wOld, lastIx);
    }
}
// split from HkFormKeyInputBody (#160413): call FkSwap once the pending key's pack is loaded (5 s timeout)
static void FkPendKeyTick(uint64_t a) {
    if (const uint64_t key = g_fkPendKey.load()) {
        const uint64_t pack = FkPack(key);
        uint8_t l = 0;
        if (pack) Rd(pack + 0x2C8, l);
        ++g_fkPendPolls;
        if (l) {
            g_fkPendKey.store(0);
            Log("FormKey pack ready key=%llX pack=%llX after %d polls %.2f s", (unsigned long long)key, (unsigned long long)pack, g_fkPendPolls, Now() - g_fkPendT);
            FkSwap(a, key);
        } else if (Now() - g_fkPendT > 5.0) {
            g_fkPendKey.store(0);
            Log("FormKey swap TIMEOUT key=%llX pack=%llX loaded=%u after %d polls: not called", (unsigned long long)key, (unsigned long long)pack, l, g_fkPendPolls);
        }
    }
}
void HkFormKeyInputBody(uint64_t a) {
    uint64_t pchr = 0;
    Rd(a + 0xE0, pchr);
    const uint64_t pl = FkPlayer();
    if (!pchr || !pl || pchr != pl) return;  // pc #56639: only the live player (playerChr=0 at title/load ran this for every char, every frame)
    FormPlayerChange(pchr);
    FkAppearTick(pchr);
    FkSlot0Tick(pchr);
    FormInvulnTick(a, pchr);
    if (g_fkState.exchange(a) != a) Log("FormKey player state=%llX chr=[state+E0]=%llX playerChr=%llX", (unsigned long long)a, (unsigned long long)pchr, (unsigned long long)pl);
    const uint64_t mgr = g_fkMgr.load();
    uint64_t inst = 0, schr = 0, sst = 0;
    if (mgr && Rd(mgr + 0x128, inst) && inst) {
        Rd(inst + 0x30, schr);
        Rd(inst, sst);
    }
    bool seal = false;
    uint32_t sealDesc = 0;
    if (!(schr && sst == 2)) {  // no guardian spirit: the seal's 65A8A8 spawn
        if (const uint64_t c = g_fkSealChr.load()) {
            schr = c;
            sst = 2;
            seal = true;
            sealDesc = g_fkSealDesc.load();
        }
    }
    FkSpawnLoaded(pchr, mgr, inst, schr, sst, seal, sealDesc);
    FkModelSlotTick(a, pchr);
    FkPendKeyTick(a);
}
void HkFormKeyInput(uint64_t a, uint64_t, uint64_t, uint64_t, const uint64_t*) {
    if (!g_fkOn.load()) return;
    __try {
        HkFormKeyInputBody(a);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_fkCell = 0;
        g_fkPendKey.store(0);
        Log("FormKey: exception in the input hook (swap disarmed; the game continues)");
    }
}
#endif  // BR_SOULCORE

}  // namespace

#if BR_SOULCORE
// human #58117: Soul core tuning menu page (rematch.cpp soul_core_tuning_menu.h). Each value is the live global the effect reads at use time,
// so a change applies on the next LEFT soul core use; it is also written to [Spirit] of Nioh3BossRematch.ini. *live = false: the hooks it
// needs are not installed this session (saved only, applies next launch).
int SealBodyOpacityMenu(int dir) {  // #177762: yokai body opacity, not the overlay. 10% steps, default 80 (#177825).
    static const int st[] = {0, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100};
    const int n = (int)(sizeof st / sizeof st[0]);
    int v = (std::clamp)(g_sealBodyPct.load(), 0, 100);
    if (dir == 2) v = 80;
    else if (dir > 0) { int i = 0; while (i < n && st[i] <= v) ++i; v = i < n ? st[i] : st[n - 1]; }
    else if (dir < 0) { int i = n - 1; while (i >= 0 && st[i] >= v) --i; v = i >= 0 ? st[i] : st[0]; }
    else return v;
    g_sealBodyPct.store(v);
    wchar_t b[16]; swprintf(b, 16, L"%d", v);
    WritePrivateProfileStringW(L"Spirit", L"SealBodyOpacity", b, IniPath());
    Log("SealBodyOpacity menu %d (human #177762)", v);
    return v;
}
double SoulTune(int which, int dir, bool* live) {
    struct T { const wchar_t* key; double step, lo, hi; bool flt; };
    static const T k[] = {{L"SealExitRevealMs", 50, 0, 2000, false}, {L"SealExitSmokeFwd", 10, -200, 200, false}, {L"SealExitSmokeSide", 10, -200, 200, false},
                          {L"SealExitSmokeRepeatMs", 100, 0, 2000, false}, {L"FormHideDelayMs", 50, 0, 1000, false}, {L"SealSpeed", .1, .5, 3, true},
                          {L"SealTailSpeed", .5, 1, 8, true}, {L"SmokeFreezeStart", 1, 0, 1, false}, {L"SmokeFreezeEnd", 1, 0, 1, false}, {L"SealExitAtLastHitMs", 50, -500, 1000, false},
                          {L"FormCrouchCancel", 50, 0, 1000, false},  // human #122288
                          {L"FastThrow", 1, 1, 16, false}, {L"RunThrowMaxMs", 100, 0, 3000, false}, {L"SealTailRampMs", 50, 0, 1000, false},  // human #128855 throw layers
                          {nullptr, 0, 0, 0, false},  // 14 = the menu's Start + end speed row (no value of its own, #129070)
                          {L"SealGhostExit", 1, 0, 1, false}, {L"SealIdleMinMs", 50, 0, 3000, false}, {L"SealExitOnHelperMs", 50, -1, 5000, false},
                          {L"SealExitEndPct", 5, 0, 100, false}, {L"SealExitAfterShotMs", 50, -1, 3000, false},
                          {L"FormSteerMove", 1, 1, 8, false},
                          {L"FastSummonSpeed", .1, 0, 3, true},
                          {L"FastSummonStartSpeed", .5, 1, 12, true}, {L"FastSummonEndSpeed", .5, 1, 12, true},
                          {L"FormSteerSpeed", 100, 0, 5000, false},
                          {L"FastSummonPoseMs", 100, 0, SC_FAST_POSE_MS_MAX, false},
                          {L"FormShrink", 1, 0, 1, false}, {L"FormShrinkPct", 5, 5, 90, false}, {L"FormScaleAttacks", 1, 0, 1, false}, {L"FormAfterHitSpeed", .5, 1, 8, true}, {L"FormHugeShrinkPct", 5, 0, 85, false}, {L"FastSummonPlayerSpeed", .5, 1, 8, true}, {L"FastSummonSpawnCm", 25, 0, 600, false}, {L"FastSummonSpawnSideCm", 25, -300, 300, false}, {L"FastSummonSpawnEarlyF", 1, 0, 60, false}};  // human #143831: 34  // human #143826: 33  // human #143782: 32  // human #143572: 31  // human #143486: 30  // human #143437: 29 (was Attack opacity, hidden #143310)  // TASK #143133 26-29  // TASK #142639 (human #142609): 25 Fast summon pose hold  // human #141255: 24 Move speed  // TASK #137323 (human #137208): 22 / 23 Fast summon startup / end pose speed, 1 = off  // TASK #136502 (human #136500): 21 = Fast summon yokai speed, 0 = same as Transform speed  // TASK #136492 (human #136487): one move sensitivity for every Transform moveable core  // TASK #135613 / #136113 exit knobs, live atomics
    if (which < 0 || which >= (int)(sizeof k / sizeof *k) || !k[which].key) return 0;
    if (live) *live = which < 5 || (which >= 7 && which < 11) || (which >= 15 && which < 21) || which == 24 || which == 25 || (which >= 26 && which != 31 && which != 34) || g_ftHooked.load();  // 34 rides the speed hooks too (human #143831)  // 31 rides the speed hooks (human #143572)  // TASK #143133: 26-29 read per tick  // 22 / 23 ride the speed hooks too (TASK #137323)  // 21 rides the speed hooks  // 11..13 ride the FastThrow speed hooks too
    double v = which == 0 ? g_revealMs.load() : which == 1 ? g_fxrFwd.load() : which == 2 ? g_fxrSide.load() : which == 3 ? g_fxrRepeatMs.load()
             : which == 4 ? g_fhDelayMs.load() : which == 5 ? g_sealMul.load() : which == 6 ? g_tailMul.load() : which == 9 ? g_exitAtLastHitMs.load()
             : which == 10 ? g_fccMs.load() : which == 11 ? (double)g_ftMul.load() : which == 12 ? (double)g_rtMaxMs.load()
             : which == 13 ? (double)g_tailRampMs.load() : which == 15 ? (double)g_ghostOn.load() : which == 16 ? (double)g_sieMinMs.load()
             : which == 17 ? (double)g_exitOnHelperMs.load() : which == 18 ? (double)g_exitEndPct.load()
             : which == 19 ? (double)g_exitAfterShotMs.load() : which == 20 ? (double)g_formSteerMove.load()
             : which == 21 ? g_fastSpeed.load() / 10.0 : which == 22 ? (double)g_fastStartMul.load() : which == 23 ? (double)g_fastEndMul.load() : which == 24 ? (double)g_formSteerSpeed.load() : which == 25 ? (double)g_fastPoseMs.load()
             : which == 26 ? (double)g_formShrink.load() : which == 27 ? (double)g_formShrinkPct.load() : which == 28 ? (double)g_formScaleAtk.load() : which == 29 ? (double)g_afterHitMul.load() : which == 30 ? (double)g_formHugePct.load() : which == 31 ? (double)g_fastPlayerMul.load() : which == 32 ? (double)g_fastSpawnCm.load() : which == 33 ? (double)g_fastSpawnSide.load() : which == 34 ? (double)g_fastEarlyF.load()  // TASK #143133
             : g_frz[which - 7].load();
    if (which == 11 && v <= 1) v = 1;  // g_ftMul 0 = off = x1
    if ((which == 5 || which == 6) && v <= 0) {  // 0 = off this session (FormHide != 4 / partial hooks): step from the ini value
        wchar_t tb[32]; GetPrivateProfileStringW(L"Spirit", k[which].key, which == 5 ? L"1.6" : L"2", tb, 32, IniPath()); v = wcstod(tb, nullptr);
    }
    if (!dir) return v;
    const T& t = k[which];
    if (which == 9 && v == -9999) v = 0;  // editing the legacy sentinel returns to the new default
    if (dir == 2) { // explicit page reset, values from the shipped [Spirit] INI
        static const double shipped[] = {100, 100, 0, 0, 400, 1.6, 2, 0, 0, 0, 200, 8, 1200, 250, 0, 1, 0, 0, 100, 0, 5, 0, 1, 6, 1500, 200, 1, 20, 1, 3, 15, 2, 0, 0, 0};  // regression FAIL on e156107f: rows 32-34 (spawn distance, left/right, yokai earlier) were past the end
        static_assert(sizeof(shipped) / sizeof(shipped[0]) == sizeof(k) / sizeof(k[0]), "shipped[] needs one value per SoulTune row");
        v = shipped[which];
    } else if ((which == 17 || which == 19) && v < 0) v = dir > 0 ? 0 : -1;  // -1 = off: Right turns it on at 0 ms
    else if (which == 21 && v <= 0) v = dir > 0 ? SC_FAST_SPEED_MIN / 10.0 : 0;  // TASK #136502: 0 (= Transform speed) <-> x1.0 <-> .. x3.0
    else if (which == 21 && dir < 0 && v - t.step < SC_FAST_SPEED_MIN / 10.0 - 1e-6) v = 0;
    else v = std::round(v / t.step) * t.step + (dir > 0 ? t.step : -t.step);
    v = v < t.lo ? t.lo : v > t.hi ? t.hi : v;
    if (t.flt) v = std::round(v * 10) / 10;
    switch (which) {
    case 0: g_revealMs.store((int)v); break;
    case 1: g_fxrFwd.store((float)v); break;
    case 2: g_fxrSide.store((float)v); break;
    case 3: g_fxrRepeatMs.store((int)v); break;
    case 4: g_fhDelayMs.store((int)v); break;
    case 5: if (g_ftHooked.load()) g_sealMul.store((float)v); break;
    case 6: if (g_ftHooked.load()) g_tailMul.store((float)v); break;
    case 9: g_exitAtLastHitMs.store((int)v); break;
    case 10: g_fccMs.store((int)v); break;  // human #122288
    case 11: if (g_ftHooked.load()) g_ftMul.store(v > 1 ? (float)v : 0.f); break;  // human #128855 (read per frame by HkMotionSpeed)
    case 12: g_rtMaxMs.store((int)v); break;
    case 13: g_tailRampMs.store((float)v); break;
    case 15: g_ghostOn.store((int)v); break;       // TASK #135613: read every tick by SealEndOnHitTick / SealIdleEndTick
    case 16: g_sieMinMs.store((int)v); break;
    case 17: g_exitOnHelperMs.store((int)v); break;
    case 18: g_exitEndPct.store((int)v); break;
    case 19: g_exitAfterShotMs.store((int)v); break;  // TASK #136113
    case 20: g_formSteerMove.store((int)v); break;  // TASK #136492: FormSteerBoost reads it per step; FormSteerPoll reads the same ini key
    case 21: g_fastSpeed.store(sc_fast_speed_clamp((int)std::lround(v * 10))); break;  // TASK #136502: FastActorMul reads it per frame
    case 22: g_fastStartMul.store(sc_fast_edge_clamp((float)v)); break;  // TASK #137323: FastActorMul reads it per frame
    case 23: g_fastEndMul.store(sc_fast_edge_clamp((float)v)); break;
    case 24: g_formSteerSpeed.store((int)v); break;
    case 25: g_fastPoseMs.store(sc_fast_pose_ms_clamp((int)v)); break;
    case 26: g_formShrink.store((int)v); break;  // TASK #143133: FormSizeTick reads these per tick
    case 27: g_formShrinkPct.store((int)v); break;
    case 28: g_formScaleAtk.store((int)v); break;
    case 29: g_afterHitMul.store((float)v); break;
    case 31: g_fastPlayerMul.store((float)v); break;
    case 32: g_fastSpawnCm.store((int)v); break;
    case 34: g_fastEarlyF.store((int)v); break;  // human #143939: FastSpawnEarlyTick re-applies on the change
    case 33: g_fastSpawnSide.store((int)v); break;  // human #143826  // human #143782: read by FastSpawnSpotTick  // human #143572: the rate hook reads it per frame
    case 30: g_formHugePct.store((int)v); break;  // human #143486: read on the next form use  // human #143437: SealRateMul reads it per tick  // TASK #142639: the Fast summon pose tick reads it per frame  // human #141255: FormSteerBoost reads it per step
    default: g_frz[which - 7].store((int)v); break;  // human #58146 freeze switches
    }
    wchar_t b[32];
    if (t.flt) swprintf(b, 32, L"%.1f", v); else swprintf(b, 32, L"%d", (int)v);
    WritePrivateProfileStringW(L"Spirit", t.key, b, IniPath());
    Log("SoulTune: [Spirit] %ls = %ls%s (menu, human #58117)", t.key, b, (which == 5 || which == 6 || (which >= 11 && which <= 13) || which == 21) && !g_ftHooked.load() ? " (saved; speed hooks off this session)" : "");
    return v;
}

void SoulTuneReset() {
    for (int which = 0; which < 22; ++which) if (which != 14) SoulTune(which, 2, nullptr);  // TASK #136502: 21 Fast summon speed  // 14 = Start + end speed (no value)
}

// human #61869: Player settings 'Soul core transformations'. dir 0 flips, > 0 ON, < 0 OFF; live + saved to [Spirit] SoulCoreForms.
// *formUp = a form (or its ghost exit) is still running and ends normally; *hooked = FormKey hooks are in this session.
// human #81220: menu API for the per-core transformation picks.
int FormCoreChrOf(const uint16_t* items, int n, uint32_t* chr) {  // human #143767
    int k = 0;
    AcquireSRWLockShared(&g_coreMapLock);
    for (int i = 0; i < n; ++i) { chr[i] = formcore::Lookup(g_coreMap, items[i]); k += chr[i] != 0; }
    ReleaseSRWLockShared(&g_coreMapLock);
    return k;
}
int FormCoreSeen(uint32_t* ids, int* dirs, int max) {
    if (!ids || !dirs || max <= 0) return 0;
    AcquireSRWLockShared(&g_coreEditLock);
    int n = 0;
    if (g_equippedReady.load()) {
        for (int y = 0; y < 2 && n < max; ++y) {
            const uint32_t id = g_equippedCore[y].load();
            if (!id) continue;
            if (n && ids[0] == id) { dirs[0] |= 4 << y; continue; }
            ids[n] = id; dirs[n++] = 4 << y;  // Yang position flags, independent of d-pad directions
        }
    }
    // Current-session directions first; id 0 is a real, selectable placeholder. Duplicate IDs are a single core row.
    for (int d = 1; d <= 2 && n < max; ++d) {
        if (g_equippedReady.load() && g_pendingPick[d].load() < 0) continue;
        const uint32_t id = g_slotSeen[d].load() ? g_slotCore[d].load() : 0;
        bool present = false;
        for (int i = 0; i < n; ++i) if (id && ids[i] == id) { dirs[i] |= d; present = true; break; }
        if (present) continue;
        ids[n] = id; dirs[n++] = d;
    }
    for (auto& s : g_seen) if (const uint32_t id = s.id.load(); id && n < max) {
        bool present = false;
        for (int i = 0; i < n; ++i) if (ids[i] == id) present = true;
        if (!present) { ids[n] = id; dirs[n++] = 0; }
    }
    ReleaseSRWLockShared(&g_coreEditLock);
    return n;
}
bool FormCoreTransforms(uint32_t id) { return !CoreIsOff(id); }
bool FormCorePendingTransforms(int dir) {
    if (dir < 1 || dir > 2) return true;
    const int pending = g_pendingPick[dir].load();
    return pending >= 0 ? pending != 0 : !CoreIsOff(g_slotCore[dir].load());
}
bool FormCorePendingSet(int dir, bool transforms) {
    if (dir < 1 || dir > 2) return true;
    AcquireSRWLockExclusive(&g_coreEditLock);
    // A spawn may have replaced the placeholder between the UI snapshot and this click.
    bool actual = transforms;
    if (g_slotSeen[dir].load()) actual = CoreSetTransformsLocked(g_slotCore[dir].load(), transforms);
    else if (!transforms && g_offN.load() >= kOffMax) {  // cannot promise to save another unknown OFF ID
        actual = true; g_pendingPick[dir].store(-1); PendingPickSave(dir);
    }
    else { g_pendingPick[dir].store(transforms ? 1 : 0); PendingPickSave(dir); }
    ReleaseSRWLockExclusive(&g_coreEditLock);
    Log("FormCore pending dir=%c: menu -> transform=%d", dir == 1 ? 'L' : 'D', actual ? 1 : 0);
    return actual;
}
// flips one core; returns the new transform state (true = transforms).
bool FormCoreToggle(uint32_t id) {
    AcquireSRWLockExclusive(&g_coreEditLock);
    const bool actual = CoreSetTransformsLocked(id, CoreIsOff(id));
    ReleaseSRWLockExclusive(&g_coreEditLock);
    Log("FormCore %X: menu -> transform=%d (FormCoresOff saved)", id, actual ? 1 : 0);
    return actual;
}
void FormCoreReset() {
    AcquireSRWLockExclusive(&g_coreEditLock);
    g_offN.store(0);
    for (auto& id : g_offIds) id.store(0);
    CoreOffSave();
    sc_table_clear(&g_callTab); CoreCallSave();  // TASK #136197
    for (int dir = 1; dir <= 2; ++dir) { g_pendingPick[dir].store(-1); PendingPickSave(dir); }
    ReleaseSRWLockExclusive(&g_coreEditLock);
    // An ongoing form/press keeps its decision; the next press sees the shipped all-ON policy.
}
// TASK #138870 (human #138862): the item -> yokai map built from the game's own item + param tables (BuildMap), for the
// all-cores survey. Copies at most cap rows; returns the full count, -1 while the worker has not built it.
int FormCoreMapCopy(uint16_t* items, uint32_t* chrs, int cap) {
    AcquireSRWLockShared(&g_coreMapLock);
    const int all = g_coreMap.empty() ? -1 : (int)g_coreMap.size();
    for (int i = 0; i < all && i < cap; ++i) { if (items) items[i] = g_coreMap[i].item; if (chrs) chrs[i] = g_coreMap[i].chr; }
    ReleaseSRWLockShared(&g_coreMapLock);
    return all;
}
// TASK #136197: soul core API (mod/shared/soul_core_api.h). The call this core uses on its next use.
int FormCoreCallGet(uint32_t id) {
    AcquireSRWLockShared(&g_coreEditLock);
    const bool off = CoreIsOff(id);
    const int c = sc_table_get(&g_callTab, id);
    ReleaseSRWLockShared(&g_coreEditLock);
    if (off) return c == SC_CALL_FAST_SUMMON ? SC_CALL_FAST_SUMMON : SC_CALL_GAME;  // TASK #136502
    return SC_CALL_TRANSFORM;  // TASK #136987: one Transform call; moving is detected per use (FormSteerTick)
}
// Returns the call now in effect (Game's own cannot be saved when the FormCoresOff list is full).
int FormCoreCallSet(uint32_t id, int call) {
    if (!id || !sc_call_valid(call)) return id ? FormCoreCallGet(id) : SC_CALL_TRANSFORM;
    AcquireSRWLockExclusive(&g_coreEditLock);
    const bool forms = CoreSetTransformsLocked(id, sc_call_forms(call));
    if (forms && sc_call_forms(call)) sc_table_set(&g_callTab, id, sc_call_norm(call));  // TASK #136987: 2 saves as Transform
    else if (!forms) sc_table_set(&g_callTab, id, call == SC_CALL_FAST_SUMMON ? call : -1);  // TASK #136502: Fast summon = OFF + call 3
    CoreCallSave();
    ReleaseSRWLockExclusive(&g_coreEditLock);
    const int now = FormCoreCallGet(id);
    Log("FormCore %X: call -> %s (asked %s, TASK #136197)", id, sc_call_name(now), sc_call_name(call));
    return now;
}
bool SoulCoreForms(bool* hooked) { if (hooked) *hooked = g_fkOn.load() != 0; return g_scForms.load(); }
bool FormCoreMoved(uint32_t id) { return FormCoreMovedImpl(id); }  // TASK #137000
bool FormCoreEquippedIds(uint32_t out[2]) { return FormCoreEquippedIdsImpl(out); }
int SurveyCoreRecord(unsigned item, uint32_t* count, int* total) { return SurveyCoreRecordImpl(item, count, total); }
// TASK #140431: "id:count" list of the live soul core use records (same table), for the survey reply.
int SurveyCoreRecordList(char* out, int cap) {
    if (!out || cap <= 0) return -1;
    out[0] = 0;
    if (!gamerva::g_known && !IsDlc2()) return -1;
    const uint64_t inv = InvBase();
    if (!inv) return -1;
    int k = 0, have = 0;
    for (int i = 0; i < kFccInvN && k + 24 < cap; ++i) {
        uint16_t id = 0; uint32_t c = 0;
        if (!FccReadInvRec(inv, i, id, c) || !id) continue;
        ++have;
        k += snprintf(out + k, cap - k, "%s%d:%X:%u", have > 1 ? "," : "", i, id, c);
    }
    return have;
}
bool SoulCoreFormsSet(int dir, bool* formUp) {
    const bool v = dir ? dir > 0 : !g_scForms.load();
    g_scForms.store(v);
    if (formUp) *formUp = g_fh4.owner != 0 || g_ghostSeal.load() != 0;
    const int gate = AcGateSet(v && !PlayerInAir(nullptr));  // OFF: the game's item gate back at once; ON: patched again (AirGateTick keeps it)
    WritePrivateProfileStringW(L"Spirit", L"SoulCoreForms", v ? L"1" : L"0", IniPath());
    Log("SoulCoreForms: %s (menu, human #61869) gate=%d formUp=%d", v ? "ON" : "OFF - game's own soul cores from the next use", gate,
        formUp ? (int)*formUp : -1);
    return v;
}

void TenshinReq() { g_tenReq.store(1); }  // next 0x2E6C34 call (game thread): fill gauge + fc1a20(state+0x1060, 0x4E, 1)
void TenshinForm(uint32_t v) { g_tenForm.store(v); }
void TenshinPreload(uint32_t id, bool request, char* out, size_t n) {
    static const uint32_t kForms[] = {0x1909, 0x5FFF, 0x6E73, 0x5455, 0x5095, 0x1C17, 0x2D3F, 0x72B1, 0x5E1B, 0x27C, 0xD2F, 0x17D6, 0x4E6, 0x2552, 0x1302, 0x33C9};
    size_t o = 0;
    auto add = [&](const char* f, auto... a) { if (o < n) o += (size_t)snprintf(out + o, n - o, f, a...); };
    const uint64_t keyFn = GameAt(Grva(0x11793F0)), reqFn = GameAt(Grva(0x1A8B990)), findFn = GameAt(Grva(kTableFindFn)), mgrAt = GameAt(Grva(kTableMgrGlobal));
    if (!keyFn || !reqFn || !findFn || !mgrAt) { add(" (game address not found on this build)"); Log("TenshinPreload: %s", out); return; }  // #anybuild
    for (uint32_t f : kForms) {
        if (id && f != id) continue;
        __try {
            const uint32_t key = ((uint32_t(*)(uint32_t))keyFn)(f);
            if (request) ((void (*)(uint32_t, uint32_t))reqFn)(key, 0);
            void* tbl = *(void**)mgrAt;
            uint8_t* e = ((uint8_t * (*)(void*, uint64_t))findFn)(tbl, 0x600000000ull + key);
            add(" %X:key=%X,E=%p,2C8=%d,m20=%llX,a18=%llX,m28=%llX", f, key, (void*)e, e ? (int)e[0x2C8] : -1, e ? *(unsigned long long*)(e + 0x20) : 0ull, e ? *(unsigned long long*)(e + 0x18) : 0ull, e ? *(unsigned long long*)(e + 0x28) : 0ull);
        } __except (EXCEPTION_EXECUTE_HANDLER) { add(" %X:(fault)", f); }
    }
    Log("TenshinPreload(req=%d): %s", request ? 1 : 0, out);
}
// ally #47612: load a form's type-6 body pack the way the game does: 3F9C10(mgr=*(base+45B9E60), key=0x600000000+idx, ctx=29667D8()), then [133440(mgr,key)+2C8] != 0
void TenshinLoad(uint32_t form, char* out, size_t n) {
    static const struct { uint32_t f, idx; } kIdx[] = {{0x5455, 0x99}, {0x72B1, 0x10F}, {0x5E1B, 0x10}, {0x5FFF, 0x5D}, {0x6E73, 0x19F}, {0x1909, 0x184}, {0x17D6, 0x100}, {0x1C17, 0x131},
                                                      {0x2552, 0x139}, {0x2D3F, 0x1EA}, {0x33C9, 0xFD}, {0x4E6, 0x110}, {0x27C, 0x158}, {0xD2F, 0xC5}, {0x1302, 0xD}, {0x5095, 0x154}};
    size_t o = 0;
    auto add = [&](const char* f, auto... a) { if (o < n) o += (size_t)snprintf(out + o, n - o, f, a...); };
    const uint64_t mgrAt = GameAt(Grva(kTableMgrGlobal)), ctxFn = GameAt(Grva(0x29667D8)), loadFn = GameAt(Grva(0x3F9C10)), findFn = GameAt(Grva(kTableFindFn));
    if (!mgrAt || !ctxFn || !loadFn || !findFn) { add(" (game address not found on this build)"); Log("TenshinLoad: %s", out); return; }  // #anybuild
    for (auto& k : kIdx) {
        if (form && k.f != form) continue;
        __try {
            void* mgr = *(void**)mgrAt;
            const uint64_t key = 0x600000000ull + k.idx;
            void* ctx = ((void* (*)())ctxFn)();
            ((void (*)(void*, uint64_t, void*))loadFn)(mgr, key, ctx);
            uint8_t* e = ((uint8_t * (*)(void*, uint64_t))findFn)(mgr, key);
            add(" %X(idx %X):E=%s,2C8=%d", k.f, k.idx, e ? "y" : "n", e ? (int)e[0x2C8] : -1);
        } __except (EXCEPTION_EXECUTE_HANDLER) { add(" %X:(fault)", k.f); }
    }
    Log("TenshinLoad: %s", out);
}
void TenshinSlots(uint64_t ext, char* out, size_t n) {
    size_t o = 0;
    auto add = [&](const char* f, auto... a) { if (o < n) o += (size_t)snprintf(out + o, n - o, f, a...); };
    const uint64_t slotFn = GameAt(Grva(0xF65D8)), recFn = GameAt(Grva(0xF4DBC));
    if (!GameAt(Grva(kDataDbGlobal)) || !slotFn || !recFn) { add(" (game address not found on this build)"); Log("TenshinSlots: %s", out); return; }  // #anybuild
    __try {
        uint8_t* tblp = (uint8_t*)(GameAt(Grva(kDataDbGlobal)));  // [rip+3E6DBB5] at 74C274
        uint8_t* tbl = *(uint8_t**)(*(uint8_t**)tblp + 0x68);
        add("setidx=%d;", *(int32_t*)(ext + 0x590 + 0x1EE0));
        for (int s = 0; s < 0x11; ++s) {
            uint16_t* w = ((uint16_t * (*)(uint64_t, int))slotFn)(ext + 0x590, s);
            const uint32_t id = w ? *w : 0;
            uint8_t* d = id ? ((uint8_t * (*)(void*, uint64_t))recFn)(tbl, id) : nullptr;
            add(" s%X=%X/%X", s, id, d ? *(uint32_t*)(d + 0x58) : 0xFFFFFFFFu);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { add(" (fault)"); }
    Log("TenshinSlots: %s", out);
}
void TenshinBody(int m) { g_tenBody.store(m); g_tenBodyTick = 0; }
void TenshinSetForm(uint32_t v) { g_tenSetForm.store(v); }
void TenshinMove(uint32_t v) { g_tenMove.store(v); }
void TenshinGo() { g_tenGo.store(24); }  // ~6 calls per state: every input state gets the bit once (the first one is not the player's)
void FormKeySealDesc(uint32_t id) { if (PressSpawnForeign(id, 0)) return; g_fkSealDesc.store(id); PickLearn(id); }  // #95567
// TASK #136492 (human #136487): chrs the seal spawn note saw next to the player = soul-core yokai (any core, any call). Training's
// 'Soul core damage' asks Nioh3BossRematch_SoulCoreActorIs(attacker) on each hit (live 11-25: a form hit's attacker is not the player).
// 8 most recent, each counts for 60 s after its last note; Training also requires the player's team.
static std::atomic<uint64_t> g_scActor[8];
static std::atomic<uint32_t> g_scActorTick[8];
static std::atomic<unsigned> g_scActorN{0};
static std::atomic<uint8_t> g_scActorForm[8];  // TASK #148044: 1 = this yokai hit during a Soul Transformation form (ScActorIs)
static void ScActorNote(uint64_t chr) {
    const uint32_t now = GetTickCount();
    for (int i = 0; i < 8; ++i) if (g_scActor[i].load() == chr) { g_scActorTick[i].store(now); return; }
    const unsigned k = g_scActorN.fetch_add(1) % 8;
    g_scActorTick[k].store(now);
    g_scActorForm[k].store(0);  // TASK #148044: a reused slot starts as a summon until a form runs
    g_scActor[k].store(chr);
    static std::atomic<int> logs{0};
    if (logs.fetch_add(1) < 40) Log("SoulCoreActor: %llX is a soul-core yokai for 60 s (Soul core damage, TASK #136492)", (unsigned long long)chr);
}
// TASK #148044 (human #148021/#148041: separate damage for transformations and summons): 2 = the yokai hit while a Soul Transformation
// form was running (PickFormActive: the form owns the player), 1 = a summon (fast summon or the game's own). A yokai seen in a form stays
// 2 for its later hits (fired objects landing after the turn back), so one form's hits never split between the two values.
int ScActorIs(uint64_t chr) {
    if (!chr) return 0;
    const uint32_t now = GetTickCount();
    for (int i = 0; i < 8; ++i) if (g_scActor[i].load() == chr && now - g_scActorTick[i].load() < 60000u) {
        if (PickFormActive()) g_scActorForm[i].store(1);
        return g_scActorForm[i].load() ? 2 : 1;
    }
    return 0;
}
void FormKeySealNote(uint64_t chr, uint32_t motion, float dist) {
    { uint32_t key = 0; if (chr && Rd(chr, key) && PressSpawnForeign(key >> 4, chr)) return; }  // #95567: a wave enemy is never a seal
    if (chr && dist >= 0 && dist < 15.f) ScActorNote(chr);  // TASK #136492, before the FormKey gates: the game's own summon counts too
    if (chr && dist >= 0 && dist < 15.f) FastActorNote(chr);  // TASK #136502: Fast summon yokai (+ helpers) of this press
    if (dist >= 0 && dist < 30.f) SealEndOnHitNoteSpawn(chr);
    // ally #57462: the DOWN core (A2ACB) spawns ONE chr and the game reuses the same chr address on the next use, so a plain
    // 'same chr' skip dropped every DOWN after the first (press-no-seal, human saw the yokai thrown). Skip only a repeat note of the same spawn.
    if (!g_fkOn.load() || !chr || dist < 0 || dist >= 15.f || (g_fkSealChr.load() == chr && Now() - g_fkSealT < 1.0)) return;
    double primaryAt = 0;
    const uint64_t primary = PressPrimarySeal(&primaryAt);
    if (primary && primary != chr) {
        Log("FormPrimary: keep %llX; secondary spawn %llX desc=%X", (unsigned long long)primary,
            (unsigned long long)chr, g_fkSealDesc.load());
        return;
    }
    g_fkSealMotion.store(motion);
    g_fkSealDist = dist;
    g_fkSealT = Now();
    g_fkSealChr.store(chr);
    if (g_fkSealDesc.load() == 0x5129B) { g_fkLeftT = g_fkSealT; g_fkLeftChr.store(chr); }
    else if (chr == g_fkLeftChr.load()) g_fkLeftChr.store(0);  // another core (DOWN A2ACB) took the old LEFT address: not LEFT any more
    Log("FormKey seal spawn hit (65A8A8 -> 66C4A8 from 65ADA6) chr=%llX desc[0]=%X motion=%X dist=%.1f swapArmed=%d", (unsigned long long)chr,
        g_fkSealDesc.load(), motion, dist, g_fkSwap.load());
}
// M12l (#160923): FormKeyInstall blocks, moved verbatim. SealDefer: retarget the two DespawnEnqueue calls.
static void FormKeySealDeferInstall() {
    const uint32_t tgt = Grva(0x681044);
    for (uint32_t rva : {0x681EB6u, 0xE462E1u}) {
        const uint32_t r = Grva(rva);
        void* o = nullptr;
        const char* w = nullptr;
        uint8_t b[5] = {};
        int32_t rel = 0;
        if (!r || !tgt || !Copy(b, g_base + r, 5) || b[0] != 0xE8 || (memcpy(&rel, b + 1, 4), g_base + r + 5 + rel) != g_base + tgt) {
            Log("SealDefer: call %X (resolved +%X) does not target 681044 (+%X) - skipped", rva, r, tgt);
            char f[64]; snprintf(f, sizeof f, "SealDefer (call guard +%X)", rva); PSkip_Off("BossRematch", f, "SealDefer");  // #163749
            continue;
        }
        if (InstallCallRetargetAt((uint8_t*)(g_base + r), "call:DespawnEnqueue", (void*)&HkDespawnEnq, &o, &w)) {
            g_sdOrig = (void (*)(uint64_t, uint64_t))o;
            Log("SealDefer: call %X (+%X) -> hook", rva, r);
        } else Log("SealDefer: call %X (+%X) retarget failed: %s", rva, r, w ? w : "?");
    }
}
// key override on the two callers of 0x11793D0; returns how many installed
static int FormKeyOverrideInstall() {
    int n = 0;
    static const uint32_t kCalls[] = {0x74C698, 0x74C438};  // the only two callers of 0x11793D0 (SetForm / its online sibling)
    for (uint32_t rva : kCalls) {
        uint8_t* p = (uint8_t*)(GameAt(Grva(rva)));
        uint8_t b[5] = {};
        int32_t rel = 0;
        if (Copy(b, (uint64_t)p, 5)) memcpy(&rel, b + 1, 4);
        if (b[0] != 0xE8 || (uint64_t)(p + 5 + rel) != GameAt(Grva(0x11793D0))) {
            Log("FormKey: call +%X is not 'call 11793D0' - key override not installed there", rva);
            char f[64]; snprintf(f, sizeof f, "FormKey key override (call guard +%X)", rva); PSkip_Off("BossRematch", f, "FormKey");  // #163749
            continue;
        }
        const char* w = nullptr;
        if (InstallCallKeyOverride(p, "call:FormKey11793D0", &g_fkCell, &g_fkHits, &w)) ++n;
        else Log("FormKey: key override at +%X failed: %s", rva, w ? w : "?");
    }
    return n;
}
static void FormKeyModelInstall() {
    // model mode: SetForm's model getter call (74C79D call 1175400 -> 74C7B1 write)
    uint8_t* p = (uint8_t*)(GameAt(Grva(0x74C79D)));
    uint8_t b[5] = {};
    int32_t rel = 0;
    if (Copy(b, (uint64_t)p, 5)) memcpy(&rel, b + 1, 4);
    const char* w = nullptr;
    if (b[0] != 0xE8 || (uint64_t)(p + 5 + rel) != GameAt(Grva(kFormModelFn))) {
        Log("FormKey: +74C79D is not 'call 1175400' - model override not installed");
        PSkip_Off("BossRematch", "FormKey model override", "FormKey");  // #163749
    }
    else if (InstallCallKeyOverride(p, "call:FormKeyModel1175400", &g_fkMCell, &g_fkMHits, &w)) Log("FormKey: model override on +74C79D (FormModel=%d)", g_fkModelMode.load());
    else Log("FormKey: model override at +74C79D failed: %s", w ? w : "?");
}
static void FormKeyPart47Install() {
    // pc #54384: part-47 loader call in F3478 (+F38AE call F3D78)
    uint8_t* p = (uint8_t*)(GameAt(Grva(0xF38AE)));
    uint8_t b[5] = {};
    int32_t rel = 0;
    if (Copy(b, (uint64_t)p, 5)) memcpy(&rel, b + 1, 4);
    const char* w = nullptr;
    if (b[0] != 0xE8 || (uint64_t)(p + 5 + rel) != GameAt(Grva(0xF3D78))) {
        Log("FormKey: +F38AE is not 'call F3D78' - part-47 hook not installed");
        PSkip_Off("BossRematch", "FormKey part-47 hook", "FormKey");  // #163749
    }
    else if (InstallCallRetargetAt(p, "call:FormPart47F3D78", (void*)&HkPart47, &g_fkPartOrig, &w)) Log("FormKey: part-47 hook on +F38AE (FormPart=%d)", g_fkPartMode.load());
    else Log("FormKey: part-47 hook at +F38AE failed: %s", w ? w : "?");
}
bool FormKeyInstall() {
    static std::atomic<int> done{0};
    static bool ok = false;
    if (done.exchange(1)) return ok;
    if (!g_base) g_base = g_img.base;
    G_PTAB = Site("g:PlayerTab");
    OnEntry("ScProbe_GSpiritWork", &HkFormKeySpawn);
    OnEntry("ScProbe_TenshinInput", &HkFormKeyInput);
    SealExitReplayLoad();
    if (g_fxrOn.load() > 0) OnEntry("EffectCreate", &HkFxRec);  // pc2 #57781: records the form-start effects (cheap outside a form start)
    if (g_slMode.load()) OnEntry("SealLife_2BFC90", &HkSealUnlink);
    if (g_sdMode.load() || g_dbgHoldSeal.load() > 0) FormKeySealDeferInstall();
    const char* why = nullptr;
    const bool grp = InstallGroup("SC", &why);  // installs only the SC hooks registered so far (InvLog=0: just these two)
    if (grp) Log("FormKey: group SC installed (2916C5C spawn + 2E6C34 input, independent of InvLog)");
    else Log("FormKey: group SC OFF - %s", why ? why : "?");
    const int n = FormKeyOverrideInstall();
    Log("FormKey: key override on %d/2 call sites of 0x11793D0", n);
    FormKeyModelInstall();
    FormKeyPart47Install();
    if (g_ppOn.load() || g_fs0Mode.load() || g_swMode.load()) PartProbeInstall();
    if (g_fcMode.load()) FormCommitInstall();
    if (g_fatMode.load()) FormAttachInstall();
    FormHide4Install();
    FastThrowInstall();
    OrbSkipInstall();
    AttackCancelInstall();
    ok = grp && n > 0;
    return ok;
}
// FormKeyCmd helpers (split #164562)
static __forceinline void FkcOn(const char* p) {
    const uint32_t x = (uint32_t)strtoul(p + 2, nullptr, 16);
    g_fkX.store(x);
    const bool ok = FormKeyInstall();
    g_fkOn.store(1);
    g_fkSwap.store(1);
    g_fkLogged.store(0);
    Log("FormKey on (pipe): swap armed once, X=%X%s, hooks %s", x, x ? "" : " (auto)", ok ? "ok" : "FAILED");
}
static __forceinline void FkcAppear(const char* p) {
    const char* q = p + 6;
    while (*q == ' ') ++q;
    if (!strncmp(q, "off", 3)) {
        g_fkAppearMode.store(0);
        g_fkAppRestore.store(1);
    } else if (!strncmp(q, "on", 2)) {
        g_fkAppearMode.store(1);
        g_fkAppSeal.store(0);  // re-arm: the next first seal chr is used
        g_fkLogged.store(0);
    } else if (!strncmp(q, "kick", 4)) {
        g_fkAppKick.store(atoi(q + 4));
    }
    Log("FormKey appear (pipe): FormAppear=%d kick=%d restorePending=%d blk=%llX old=%X new=%X", g_fkAppearMode.load(), g_fkAppKick.load(), g_fkAppRestore.load(),
        (unsigned long long)g_fkAppBlk, g_fkAppOld, g_fkAppNew);
}
static __forceinline void FkcSlot0(const char* p) {
    const char* q = p + 5;
    while (*q == ' ') ++q;
    if (!strncmp(q, "off", 3)) g_fs0Restore.store(1);
    else {
        g_fs0Mode.store(atoi(q));
        g_fs0DoneChr.store(0);  // re-arm on the current seal chr
        if (g_fs0Mode.load()) PartProbeInstall();
    }
    Log("FormSlot0 (pipe): mode=%d active=%d id=%X restorePending=%d", g_fs0Mode.load(), g_fs0Active.load(), g_fs0Id.load(), g_fs0Restore.load());
}
static __forceinline void FkcOff() {
    g_fs0Restore.store(1);
    g_fkOn.store(0);
    g_fkSwap.store(0);
    g_fkPendKey.store(0);
    g_fkCell = 0;
    Log("FormKey off (pipe)");
}
void FormKeyCmd(const char* line, char* reply, size_t n) {
    const char* p = strstr(line, "formkey");
    p = p ? p + 7 : "";
    while (*p == ' ') ++p;
    if (!strncmp(p, "on", 2)) {
        FkcOn(p);
    } else if (!strncmp(p, "appear", 6)) {
        FkcAppear(p);
    } else if (!strncmp(p, "slot0", 5)) {
        FkcSlot0(p);
    } else if (!strncmp(p, "fhmode", 6)) {  // pc #56435: live FormHide mode for a same-launch FormHide=0 vs 4 A/B
        g_fhMode.store(atoi(p + 6));
        FormHide4Install();
        Log("FormHide mode (pipe) = %d", g_fhMode.load());
    } else if (!strncmp(p, "follow", 6)) {  // pc #56910: live [Spirit] FormFollowSeal
        g_fhFollow.store(atoi(p + 6));
        Log("FormFollowSeal (pipe) = %d", g_fhFollow.load());
    } else if (!strncmp(p, "fh4mask", 7)) {  // pc #56435: live A/B of the FormHide=4 writes (bits as [Spirit] FH4Mask)
        g_fh4Mask.store((int)strtol(p + 7, nullptr, 0));
        Log("FormHide=4 mask (pipe) = %X", g_fh4Mask.load());
    } else if (!strncmp(p, "off", 3)) {
        FkcOff();
    }
    snprintf(reply, n, "ok formkey on=%d swapArmed=%d X=%X mgr=%llX state=%llX pendingKey=%llX lastHits=%ld slot0 mode=%d active=%d id=%X swaps=%ld clears=%ld", g_fkOn.load(), g_fkSwap.load(), g_fkX.load(),
             (unsigned long long)g_fkMgr.load(), (unsigned long long)g_fkState.load(), (unsigned long long)g_fkPendKey.load(), g_fkHits, g_fs0Mode.load(),
             g_fs0Active.load(), g_fs0Id.load(), g_fs0Swaps, g_fs0Clears);
}
#endif  // BR_SOULCORE

// ---- Register parts (M12e #160111: split out of Register, same text) ----
#if BR_SOULCORE
// [Spirit] ini keys read at load
static void SpiritIniFormProbes() {
    g_fkPartMode.store(IniInt(L"Spirit", L"FormPart", 0));  // pc #54384: part-47 body id swap while FormModel is armed
    g_fkAppearMode.store(IniInt(L"Spirit", L"FormAppear", 0));  // pc #54368: seal body id -> player appearance [blk+4] + reload
    g_fkAppKick.store(IniInt(L"Spirit", L"FormAppearKick", 1));
    g_ppOn.store(IniInt(L"Spirit", L"PartProbe", 0));
    g_spMode.store(IniInt(L"Spirit", L"SlotProbe", 0));  // pc #54959: 3 s state sampler of the player kind-0 slot + 406668 DB lookup
    g_swMode.store(IniInt(L"Spirit", L"SlotWatch", 0));  // pc #54925: HW write watch on the staged player kind-0 slot (+2F8/+40)
    g_fs0Mode.store(IniInt(L"Spirit", L"FormSlot0", 0));  // pc2 #54828: player kind-0 part id -> seal's kind-0 id + one rebuild  // pc #54739: log every F3D78 / 2C4450 part load  // pc #54571: 1 = 846B3C reload flags, 2 = +804=1, 0 = none
    g_faMode.store(IniInt(L"Spirit", L"FormApply", 0));  // pc #54948: 2C4450(obj,0,-1) after the FormSlot0 swap (1 = slot obj, 2 = player chr)
    g_foxMode.store(IniInt(L"Spirit", L"FormObjFix", 0));  // ally #55149: copy the seal obj fields onto the player kind-0 obj after the commit
}
static void SpiritIniFormSize() {
    g_fhUntilEnd.store(IniInt(L"Spirit", L"FormHideUntilEnd", 0) != 0);
    g_fhSealKeep.store(IniInt(L"Spirit", L"FormSealKeep", 1));
    g_sealBodyPct.store((std::clamp)(IniInt(L"Spirit", L"SealBodyOpacity", 80), 0, 100));  // human #140631, default 80 (#177825)
    g_formPreloadSmoke.store(IniInt(L"Spirit", L"FormPreloadSmoke", 1) ? 1 : 0);  // TASK #143219
    g_formShrink.store(IniInt(L"Spirit", L"FormShrink", 1) ? 1 : 0); g_formShrinkPct.store((std::clamp)(IniInt(L"Spirit", L"FormShrinkPct", 20), 5, 90));  // TASK #143133
    g_formScaleAtk.store(IniInt(L"Spirit", L"FormScaleAttacks", 1) ? 1 : 0); g_formAtkPct.store((std::clamp)(IniInt(L"Spirit", L"FormAttackOpacity", 60), 0, 100));
    { wchar_t tb[32]; GetPrivateProfileStringW(L"Spirit", L"FormAfterHitSpeed", L"3", tb, 32, IniPath()); const double x = wcstod(tb, nullptr);
      g_afterHitMul.store((float)(std::clamp)(std::isfinite(x) ? x : 3.0, 1.0, 8.0)); Log("FormAfterHit: x%.2f after the last hit until the turn back (human #143437)", (double)g_afterHitMul.load()); }
    { wchar_t tb[32]; GetPrivateProfileStringW(L"Spirit", L"FormSizeTriggerX", L"2.5", tb, 32, IniPath()); const float x = (float)wcstod(tb, nullptr); g_formSizeTrigger.store(x >= 1.f && x <= 20.f ? x : 2.5f); }
    { wchar_t tb[32]; GetPrivateProfileStringW(L"Spirit", L"FormHugeTriggerX", L"6", tb, 32, IniPath()); const float x = (float)wcstod(tb, nullptr); g_formHugeTrigger.store(x >= 1.f && x <= 50.f ? x : 6.f); }
    g_formHugePct.store((std::clamp)(IniInt(L"Spirit", L"FormHugeShrinkPct", 15), 0, 85));
    Log("FormSize: huge forms over x%.2f shrink %d%% more (human #143481)", (double)g_formHugeTrigger.load(), g_formHugePct.load());
    Log("FormSize: shrink %d by %d%% over x%.2f the player, scale attacks %d, attack opacity %d%% (TASK #143133)", g_formShrink.load(), g_formShrinkPct.load(), (double)g_formSizeTrigger.load(), g_formScaleAtk.load(), g_formAtkPct.load());
}
static void SpiritIniFormControl() {
    { wchar_t fb[32]; GetPrivateProfileStringW(L"Spirit", L"FormBlockPad", L"0xFF4F", fb, 32, IniPath()); g_fbMask.store((int)(wcstol(fb, nullptr, 0) & 0xFFFF)); }
    g_fbRT.store(IniInt(L"Spirit", L"FormBlockRT", 1));
    g_fbLS.store(IniInt(L"Spirit", L"FormBlockLS", 1));
    g_fbTabs.store(IniInt(L"Spirit", L"FormShortcutTabs", 1));  // GH #332
    g_fbLSIni = g_fbLS.load();
    g_formSteer.store(IniInt(L"Spirit", L"FormSteer", 0));  // human #130495
    g_formSteerCm.store(IniInt(L"Spirit", L"FormSteerCm", 10));  // human #130513: first try 10 cm, then live edits
    g_formSteerTravelCm.store(IniInt(L"Spirit", L"FormSteerTravelCm", 300));  // human #130619: moving yokai, not the 150 cm attack
    g_formSteerMove.store(IniInt(L"Spirit", L"FormSteerMove", 5));
    g_formSteerSpeed.store((std::clamp)(IniInt(L"Spirit", L"FormSteerSpeed", 1500), 0, 5000));  // TASK #139948  // human #130704: 5 = the stick moves the yokai five times as far
    g_formMaxDropCm.store(IniInt(L"Spirit", L"FormMaxDropCm", 1000));  // TASK #138833: 0 = off
    Log("FormMaxDropCm=%d", g_formMaxDropCm.load());
    Log("FormSteer=%d cm=%d travel=%d move=%d", g_formSteer.load(), g_formSteerCm.load(), g_formSteerTravelCm.load(), g_formSteerMove.load());
    {   // human #122288 crouch cancel window (ms, 0 = off) and the core count guard
        const int ms = IniInt(L"Spirit", L"FormCrouchCancel", 200);
        g_fccMs.store(ms < 0 ? 0 : ms > 1000 ? 1000 : ms);
        g_fccKeepCore.store(IniInt(L"Spirit", L"FormCrouchCancelKeepCore", 1));
        Log("FormCrouchCancel: window %d ms%s, core count guard %s", g_fccMs.load(), g_fccMs.load() ? "" : " (off)", g_fccKeepCore.load() ? "on" : "off");
    }
    g_fbStyle.store(IniInt(L"Spirit", L"FormStyleSwitch", 1));  // ally #57627
    g_fbStyleLive.store(IniInt(L"Spirit", L"FormStyleLive", 1));  // human #58381
    g_fbStyleFx.store(IniInt(L"Spirit", L"FormStyleFxHide", 1));  // human #58422
    g_fbStyleFxMs.store(IniInt(L"Spirit", L"FormStyleFxHideMs", 1000));
}
static void SpiritIniFormHideAct() {
    g_fhPress.store(IniInt(L"Spirit", L"FormHidePress", 0));  // pc #55704
    g_fhDelayMs.store(IniInt(L"Spirit", L"FormHideDelayMs", 400));  // human #58117; 400 = after the player's fade-out in the cover smoke (#58205)
    g_fhExtra.store(IniInt(L"Spirit", L"FormHideExtra", 1));
    g_fhActLog.store(IniInt(L"Spirit", L"FormHideActLog", 1));  // pc #55814
    g_fhActLearn.store(IniInt(L"Spirit", L"FormHideActLearn", 0));  // human #58330: ninja 1-frame throw -> learned 0x82A (run/walk) = fake forms
    {
        wchar_t ab[128] = {};
        // Ally #55835: 0x28FD preceded both seal captures; action-only press 2 applied the hide at +36 ms.
        // This fixes first-press action detection; the human-body visibility failure is a separate, still-open issue.
        GetPrivateProfileStringW(L"Spirit", L"FormHideSealAct", L"28FD,28B6", ab, 128, IniPath());
        int n = 0;
        for (wchar_t* p = ab; *p && n < 4;) {
            while (*p == L',' || *p == L' ') ++p;
            if (!*p) break;
            wchar_t* e = nullptr;
            const unsigned long v = wcstoul(p, &e, 16);
            if (e == p) break;
            if (v) g_fhActIds[n++].store((uint32_t)v);
            p = e;
        }
        g_fhActN.store(n);
    }
}
static void SpiritIniFormFollow() {
    g_fhRotOff.store(IniInt(L"Spirit", L"FormPinRot", 0x120));  // pc #55665: 0 = position-only pin
    g_fhWarp.store(IniInt(L"Spirit", L"FormPinWarp", 1));
    g_fhFollow.store(IniInt(L"Spirit", L"FormFollowSeal", 0));  // pc #56910
    g_fhFollowProbeMs.store(IniInt(L"Spirit", L"FormFollowProbeMs", 600));
    g_fhFaceOnSpawn.store(IniInt(L"Spirit", L"FormFaceOnSpawn", 1));  // human #61127
    g_fhFaceSetter.store(IniInt(L"Spirit", L"FormFaceSetter", 0));  // human #61168: the game setter froze the yokai
    g_fhFaceComp.store(IniInt(L"Spirit", L"FormFaceComp", 1));  // human #61241: facing source = [[seal+3B0]+30]+A4
    g_ywLeft.store(IniInt(L"Spirit", L"YawWatch", 0));  // human #122102: diagnostic off by default (its watchpoint crashed a live game)  // human #61219: find the writer of the seal yaw
    g_fhFollowCm.store(IniInt(L"Spirit", L"FormFollowCm", 400));  // pc #55842: 1 = move via the game's warp setter 669AB8
}
// SpiritIniSealLife helpers (split #162736)
static __forceinline void SpiritIniKeepOff(wchar_t (&kb)[128]) {
    for (wchar_t* p = kb; *p && g_slKeepN < 8;) {
        while (*p == L',' || *p == L' ') ++p;
        if (!*p) break;
        const bool ext = *p == L'e' || *p == L'E';
        if (ext) ++p;
        wchar_t* e = nullptr;
        const unsigned long v = wcstoul(p, &e, 16);
        if (e == p) break;
        g_slKeepExt[g_slKeepN] = ext;
        g_slKeepOff[g_slKeepN++] = (uint32_t)v;
        p = e;
    }
}
static __forceinline void SpiritIniDebugHooks() {
    g_dbgHoldSeal.store(IniInt(L"Spirit", L"DebugHoldSeal", 0)); g_dbgHoldSec.store(IniInt(L"Spirit", L"DebugHoldSealSec", 35));
    g_dbgForceCut.store(IniInt(L"Spirit", L"DebugForceThrowCut", 0)); g_dbgForceCutMs.store(IniInt(L"Spirit", L"DebugForceThrowCutMs", 150));
    if (g_dbgHoldSeal.load() > 0 || g_dbgForceCut.load() > 0)
        Log("Spirit TEST hooks on: DebugHoldSeal=%d (%d s) DebugForceThrowCut=%d (%d ms)", g_dbgHoldSeal.load(), g_dbgHoldSec.load(), g_dbgForceCut.load(), g_dbgForceCutMs.load());
}
static __forceinline void SpiritIniSealHitFlags() {
    g_sehAtk.store(IniInt(L"Spirit", L"SealHitAtkOnly", 1)); Log("SealHitAtkOnly=%d", g_sehAtk.load());  // human #61056
    g_sealHitsData.store(IniInt(L"Spirit", L"SealHitsData", 1)); Log("SealHitsData=%d", g_sealHitsData.load());  // TASK #135148
    g_sealEndFrame.store(IniInt(L"Spirit", L"SealEndFrame", 1)); Log("SealEndFrame=%d", g_sealEndFrame.load());  // TASK #140119
    g_sealLiveEnd.store(IniInt(L"Spirit", L"SealLiveEnd", 1)); Log("SealLiveEnd=%d", g_sealLiveEnd.load());  // TASK #146322
}
static __forceinline void SpiritIniSealIdle() {
    g_sieMode.store(IniInt(L"Spirit", L"SealIdleEnd", 0)); g_sieLog.store(IniInt(L"Spirit", L"SealIdleLog", 1));  // human #61026
    g_sieMinMs.store(IniInt(L"Spirit", L"SealIdleMinMs", 0)); g_sieLoop.store(IniInt(L"Spirit", L"SealIdleLoop", 1));
    g_sieHold.store(IniInt(L"Spirit", L"SealIdleHold", 1)); g_sieHoldMs.store(IniInt(L"Spirit", L"SealIdleHoldMs", 100));
    Log("SealIdleEnd=%d (log %d, min %d ms, loop %d, hold %d/%d ms)", g_sieMode.load(), g_sieLog.load(), g_sieMinMs.load(), g_sieLoop.load(), g_sieHold.load(), g_sieHoldMs.load());
}
static void SpiritIniSealLife() {
    g_slMode.store(IniInt(L"Spirit", L"SealLife", 0));  // pc #55633
    {
        wchar_t kb[128] = {};
        GetPrivateProfileStringW(L"Spirit", L"SealKeepOff", L"", kb, 128, IniPath());
        SpiritIniKeepOff(kb);
        g_slKeepSec = IniInt(L"Spirit", L"SealKeepSec", 25);
        g_slLoop.store(IniInt(L"Spirit", L"SealLoop", 0));
        g_sdMode.store(IniInt(L"Spirit", L"SealDefer", 0));
        SpiritIniDebugHooks();
    g_fiFix.store(IniInt(L"Spirit", L"FormInvulnFix", 1));  // pc #56639
        g_seoMode.store(IniInt(L"Spirit", L"SealEndOnIdle", 0));
        g_sehMode.store(IniInt(L"Spirit", L"SealEndOnHit", 0));
        SpiritIniSealHitFlags();
        SpiritIniSealIdle();
        SealExitFxLoad();
        SealExitReplayLoad();
        g_ghostOn.store(IniInt(L"Spirit", L"SealGhostExit", 0));
        g_slScanAt = IniInt(L"Spirit", L"SealLifeScanAtMs", 300) / 1000.0;
        GetPrivateProfileStringW(L"Spirit", L"SealLoopMotion", L"0", kb, 128, IniPath());
        g_slLoopMotion = (uint32_t)wcstoul(kb, nullptr, 16);
        g_slLoopAt = IniInt(L"Spirit", L"SealLoopAtMs", 4000) / 1000.0;
        g_slLoopEvery = IniInt(L"Spirit", L"SealLoopEveryMs", 4000) / 1000.0;
    }
}
static void RegisterSpiritIni() {
    // report #22 (a): the key swap (game SetForm 74C2FC on the player with the yokai's chr pack key) never installs anything - a chr pack
    // has no kind-3 model (FkModel = 0), log 'swap ret al=0 A68 1909 -> 1909' in every session - but it rewrote the player's A68 form id
    // on the first use of each session. Research only now: [Spirit] FormKeySwap=1 (default 0) or the 'formkey on' pipe command.
    if (IniInt(L"Spirit", L"FormKey", 0)) { g_fkOn.store(1); g_fkSwap.store(IniInt(L"Spirit", L"FormKeySwap", 0) > 0 ? 1 : 0); }
    g_scForms.store(IniInt(L"Spirit", L"SoulCoreForms", 1) != 0);  // human #61869 (read before FormKeyInstall applies the gate patch)
    CoreOffLoad();  // human #81220
    CoreCallLoad();  // TASK #136197
    CoreTuneLoad();  // human #141372
    Log("SoulCoreForms=%d (FormKey=%d)", g_scForms.load() ? 1 : 0, g_fkOn.load());
    SpiritIniFormProbes();
    SpiritIniFormSize();
    SpiritIniFormControl();
    SpiritIniFormHideAct();
    SpiritIniFormFollow();
    SpiritIniSealLife();
    g_fhMode.store(IniInt(L"Spirit", L"FormHide", 0));
    g_fh4Mask.store(IniInt(L"Spirit", L"FH4Mask", 0x7F));  // 1=native hide, 2=+pin seal pos, 3=guarded direct byte hide/restore without fade, 4=full blend + root multiplier hold
    g_fzsMode.store(IniInt(L"Spirit", L"FormZeroSlot", 0));  // pc #55150: zero player kind-0 slot +2C0..+2F7 before the rebuild
    if (IniInt(L"Spirit", L"EquipDiff", 0)) EdStart();  // pc #55219: log what changes in the player chr/blk/slot objs on an equip change
    g_fatMode.store(IniInt(L"Spirit", L"FormAttach", 0));  // pc #55111: forced commit + seal request copy + state 1 -> slow path 903088/2C5FBC attach
    g_fcMode.store(IniInt(L"Spirit", L"FormCommit", 0));  // pc #55034: 3FD37C walk log + forced 3FD37C(player,1,0) per frame for ~1 s after the kick
    g_fkModelMode.store(IniInt(L"Spirit", L"FormModel", 0));  // ally #54309: model-only override + real LA transform  // [Spirit] FormKey=1: log + one swap; main installs via FormKeyInstall
}
#endif  // BR_SOULCORE
// boss log or rematch: fight flags, gauge, clear and every reward entry
static void RegisterRewardHooks() {
    OnEntry("SetMissionFlag", &HkFlag);
    OnEntry("ShowBossGauge", &HkGauge);
    OnEntry("SetMissionClearFlag", &HkClear);
    static const char* const kRew[] = {"Character::AddDropTable", "Character::AddDropFixItem", "Character::AddDropKeyItemDirectGet",
                                       "Character::ForceDropAmurita", "Character::ForceDropItem", "Character::ForceDropItemAndGet",
                                       "Character::EnemyForceKillWithItemDrop", "Item::AddItem", "Item::AddFixItem", "Item::AddMagicItem",
                                       "Item::AddItemNoNotice", "Item::AddEquipment", "Item::AddEquipmentBySlot", "Item::AddEquipmentPreset",
                                       "Player::AddGuardianSpirit", "Player::AddGuardianSpiritNoNotice", "Player::AddGuardianSpiritWithTimer",
                                       "Player::AddSkill", "Player::AddSkillDojo", "Player::AddMoney", "Mission::SetReward",
                                       "Mission::GetGameClearRewardNormal", "Mission::GetGameClearRewardHard"};
    static const Handler kRewH[] = {&HkRew<0>, &HkRew<1>, &HkRew<2>, &HkRew<3>, &HkRew<4>, &HkRew<5>, &HkRew<6>, &HkRew<7>,
                                    &HkRew<8>, &HkRew<9>, &HkRew<10>, &HkRew<11>, &HkRew<12>, &HkRew<13>, &HkRew<14>, &HkRew<15>,
                                    &HkRew<16>, &HkRew<17>, &HkRew<18>, &HkRew<19>, &HkRew<20>, &HkRew<21>, &HkRew<22>};
    for (int i = 0; i < 23; ++i) OnEntry(kRew[i], kRewH[i]);
    OnEntry("GameClearRewardGrant", &HkGrant);
}
// rematch: mission load, replay menu, record and result hooks
static void RegisterRematchHooks() {
    g_rm = true;
    OnEntry("MissionLoadStep", &HkTick);
    OnEntry("EmakiMissionRequest", &HkEmaki);
    OnEntry("MissionSetupEmaki", &HkSetupEmaki);
    OnEntry("MissionRequestById", &HkById);
    OnEntry("MissionRequestEnqueue", &HkEnqueue);
    OnEntry("MissionStartFromSave", &HkStartSave);
    OnEntry("MissionReplayMenu_Setup", &HkReplaySetup);
    OnEntry("MissionReplayMenuOpen_1DDA258", &HkReplayOpen);
    OnEntry("UI::OpenMissionReplayMenu", &HkReplayNative);
    OnEntry("MissionSelectListBuild", &HkSelectList);
    OnEntry("BattleScrollTop_Select", &HkScrollTop);
    OnEntry("EmakiItemUse_MenuHandler", &HkItemUse);
    OnEntry("MissionReplayMenu_Decide", &HkItemUse2);
    OnEntry("MissionRecordGet", &HkRecordGet);
    OnEntry("MissionClearedGetSlot", &HkCleared0);
    OnEntry("MissionClearedGet_37AFC0", &HkCleared1);
    OnEntry("MissionUnlockedGet", &HkUnlocked);
    OnEntry("EmakiUniqueDefeatFlag_Serialize", &HkUniqueFlag);
    OnEntry("ClearMapSetEntry", &HkClearMap);
    OnEntry("TrophyUnlock_body", &HkTrophy);
    OnEntry("MissionResultUpdate", &HkResult);
    OnEntry("RetryGadget_ResurrectPlayers", &HkResurrect);
    OnEntry("SetDecideRetry_impl", &HkDecideRetry);
    OnEntry("Mission::SetMissionResultClearType", &HkEnd2<0>);
    OnEntry("UI::SetGameOverUIDeadType", &HkEnd2<1>);
    OnEntry("UI::SetGameOverUIFailType", &HkEnd2<2>);
    OnEntry("Player::SetRetryPointIDAndSave", &HkEnd2<3>);
    OnEntry("Player::NoGameOver", &HkEnd2<4>);
    OnEntry("BuildSaveFilePath", &HkSavePath);
}
// inventory hooks and the soul-core probes
static void RegisterInvHooks() {
    OnEntry("InventoryAddItem", &HkInvAdd);
#if BR_SOULCORE
    OnEntry("EffectCreate", &HkSc<0>);
    OnEntry("ScProbe_1320F2C", &HkSc<1>);
    OnEntry("ScProbe_23CBF9C", &HkSc<2>);
    OnEntry("ScProbe_GSpiritReq", &HkSc<3>);
    OnEntry("ScProbe_GSpiritWork", &HkSc<4>);
    OnEntry("ScProbe_AsyncLoad", &HkSc<5>);
    OnEntry("ScProbe_MotionReq", &HkSc<6>);
    // pc #56435: the log-only probes cost FPS (~100 log lines/s); [Spirit] Probes=1 installs them, 0 (default) leaves them out entirely
    if (g_scProbes.load()) OnEntry("ScProbe_TenshinInput", &HkTenshinInput);
    if (g_scProbes.load()) OnEntry("ScProbe_786C84", &HkTenshinReq);
    if (g_scProbes.load()) {  // #anybuild: the call at 74C27F must still be `call F4DBC` (item def lookup), both by pattern, before it is retargeted
        void* o = nullptr; const char* w = nullptr;
        const uint64_t at = GameAt(Grva(0x74C27F)), callee = GameAt(Grva(0xF4DBC));
        uint8_t b[5] = {};
        int32_t rel = 0;
        if (at && callee && Copy(b, at, 5)) memcpy(&rel, b + 1, 4);
        if (!at || !callee || b[0] != 0xE8 || at + 5 + rel != callee) { w = "call +74C27F -> F4DBC not found on this build"; PSkip_Off("BossRematch", "TenshinForm itemdef probe (call guard)", nullptr); }
        else if (InstallCallRetargetAt((uint8_t*)at, "call:RefreshFormItemDef", (void*)&HkItemDefForm, &o, &w)) g_itemDefOrig = (void* (*)(void*, uint64_t))o;
        if (!g_itemDefOrig) Log("TenshinForm: itemdef hook failed: %s", w ? w : "?");
    }
    if (g_scProbes.load()) OnEntry("ScProbe_SpiritActive", &HkSpiritActive);
    OnEntry("SealProbe_65A8A8", &HkSeal<0>);  // functional: desc[0] for FormKey; its log part is Probes-gated
    if (g_scProbes.load()) {
        OnEntry("ScProbe_B611BC", &HkCoreProbe<0>);
        OnEntry("ScProbe_29EF38", &HkCoreProbe<1>);
        OnEntry("SealProbe_68157C", &HkSeal<1>);
        OnEntry("SealProbe_5BA648", &HkSeal<2>);
        OnEntry("SealProbe_322468", &HkSeal<3>);
        OnEntry("SealProbe_3203EC", &HkSeal<4>);
        OnEntry("SealProbe_3578E0", &HkChrCreated);
    }
#endif  // BR_SOULCORE
}
void Register(bool boss, bool rm, bool inv) {
    g_base = g_img.base;
#if BR_SOULCORE
    g_scProbes.store(IniInt(L"Spirit", L"Probes", 0));
#endif  // BR_SOULCORE
    g_imgEnd = g_img.end;
    LARGE_INTEGER fq;
    QueryPerformanceFrequency(&fq);
    g_qpcSec = 1.0 / (double)fq.QuadPart;
    G_NET = Site("g:NetMgr");
    G_PM = Site("g:PlayMode");
    G_CH = Site("g:CharMgr");
    G_INV = Site("g:Inventory");
    G_DATA = Site("g:DataDb");
    G_MS = Site("g:MissionMgr");
    G_QUEUE = Site("g:MissionQueue");
    F_CLR0 = Site("MissionClearedGetSlot");
    F_CLR1 = Site("MissionClearedGet_37AFC0");
    F_UNL = Site("MissionUnlockedGet");
    g_logOn = boss || rm;
#if BR_SOULCORE
    RegisterSpiritIni();
#endif  // BR_SOULCORE
    // FIGHT: always (the rematch gates and verify_all read it)
    OnEntry("BossBattleMode", &HkBegin);
    OnEntry("BossBattleModeEnd", &HkEnd);
    OnEntry("Character::Create", &HkCreate);
    if (boss || rm) RegisterRewardHooks();
    if (rm) RegisterRematchHooks();
    if (inv) RegisterInvHooks();
}

}  // namespace bosslog
#if BR_SOULCORE
// TASK #136197: soul core API exports (mod/shared/soul_core_api.h).
extern "C" __declspec(dllexport) int Nioh3BossRematch_SoulCoreApiVersion(void) { return SC_API_VERSION; }
extern "C" __declspec(dllexport) int Nioh3BossRematch_SoulCoreCallCount(void) { return SC_CALL_N; }
extern "C" __declspec(dllexport) const char* Nioh3BossRematch_SoulCoreCallName(int call) { return sc_call_name(call); }
extern "C" __declspec(dllexport) int Nioh3BossRematch_SoulCoreDetected(uint32_t* ids, int max) {
    if (!ids || max <= 0) return 0;
    uint32_t tmp[32]; int dirs[32];
    const int n = bosslog::FormCoreSeen(tmp, dirs, max < 32 ? max : 32);
    int k = 0;
    for (int i = 0; i < n; ++i) if (tmp[i]) ids[k++] = tmp[i];  // id 0 = a seal not identified yet, not a core
    return k;
}
extern "C" __declspec(dllexport) int Nioh3BossRematch_SoulCoreCallGet(uint32_t id) { return bosslog::FormCoreCallGet(id); }
extern "C" __declspec(dllexport) int Nioh3BossRematch_SoulCoreCallSet(uint32_t id, int call) { return bosslog::FormCoreCallSet(id, call); }
// TASK #136492 (human #136487): one move sensitivity for every Transform moveable core ([Spirit] FormSteerMove, menu row Move sensitivity).
// TASK #136492: 1 = chr is a soul-core yokai seen in the last 60 s (Nioh3Training 'Soul core damage' asks this per hit).
extern "C" __declspec(dllexport) int Nioh3BossRematch_SoulCoreActorIs(uint64_t chr) { return bosslog::ScActorIs(chr); }
// TASK #136492: 'Soul core damage' % lives in Nioh3Training ([Practice] SoulCoreDamagePct, practice stat 36); -1 = Training missing / too old.
static int ScTrainingStat(int set, int v) {
    HMODULE t = TrainingModule();
    if (!t) return -1;
    if (set) { const auto f = (int (*)(int, int, int))GetProcAddress(t, "Nioh3Training_PracticeStatSet"); return f ? f(36, v, 1) : -1; }
    const auto g = (int (*)(int))GetProcAddress(t, "Nioh3Training_PracticeStatGet");
    return g ? g(36) : -1;
}
extern "C" __declspec(dllexport) int Nioh3BossRematch_SoulCoreDamageGet(void) { return ScTrainingStat(0, 0); }
extern "C" __declspec(dllexport) int Nioh3BossRematch_SoulCoreDamageSet(int pct) { return ScTrainingStat(1, pct); }
extern "C" __declspec(dllexport) int Nioh3BossRematch_SoulCoreMoveSensGet(void) { return (int)bosslog::SoulTune(20, 0, nullptr); }
extern "C" __declspec(dllexport) int Nioh3BossRematch_SoulCoreMoveSensSet(int x) {
    const int want = sc_move_sens_clamp(x);
    int v = (int)bosslog::SoulTune(20, 0, nullptr);
    for (int i = 0; i < SC_MOVE_SENS_MAX && v != want; ++i) v = (int)bosslog::SoulTune(20, want > v ? 1 : -1, nullptr);  // same path as the menu row (live + ini)
    return v;
}
// TASK #136502 (API 3): Fast summon yokai speed x10, 0 = same as Transform speed.
extern "C" __declspec(dllexport) int Nioh3BossRematch_SoulCoreFastSpeedGet(void) { return (int)std::lround(bosslog::SoulTune(21, 0, nullptr) * 10); }
extern "C" __declspec(dllexport) int Nioh3BossRematch_SoulCoreFastSpeedSet(int x10) {
    const int want = sc_fast_speed_clamp(x10);
    int v = Nioh3BossRematch_SoulCoreFastSpeedGet();
    for (int i = 0; i < 32 && v != want; ++i) v = (int)std::lround(bosslog::SoulTune(21, want > v ? 1 : -1, nullptr) * 10);  // menu path (live + ini)
    return v;
}
#endif

namespace fight {
// 'Leave arena' (user 20261018): the native boss mode was ended outside the script's BossBattleModeEnd: clear the fight state as HkEnd does
void ForceEnd(const char* why) {
    if (bosslog::g_logOn) Log("BossLog: fight state cleared (%s)", why);
    bosslog::g_logToken.store(0); bosslog::g_logMission.store(0);
    bosslog::g_endAt.store(-1e9);  // no post-fight grace: there was no fight
    bosslog::g_active.store(false);
    InterlockedExchange(&g_active, 0);
    bosslog::MaybeEnd();  // Leave arena / forced end: the open story fight is a quit unless it already ended
}
// #107117: the native boss mode ended without BossBattleModeEnd (Leave Boss Match, death / retry reload, mission change). Closes the
// fight flag and the boss-mode-open state together, so the next unmatched BossBattleModeEnd (a Dojo waves win) is not read as the
// left fight's end. No Report row is closed here: ForceEnd does that where the fight is a quit.
bool CloseBossMode(const char* why) {
    const bool was = bosslog::g_active.exchange(false);
    const bool flag = InterlockedExchange(&g_active, 0) != 0;
    if ((was || flag) && bosslog::g_logOn) Log("BossLog: boss mode closed without BossBattleModeEnd (%s)%s", why, was ? "" : " (fight flag only)");
    return was || flag;
}
bool BossModeOpen() { return bosslog::g_active.load(); }
// Called before the save-protection veto: observe victory without performing a save write.
void ConfirmNativeWin(uint32_t mission) {
    if (bosslog::RosterPending()) return; // preserve token; Training validates every named kill
    if (!mission || mission != bosslog::g_logMission.load()) return;
    if (!bosslog::g_active.load() && Now() - bosslog::g_endAt.load() >= 20.0) return;
    const uint64_t token = bosslog::g_logToken.exchange(0);
    if (!token) return;
    bosslog::g_clearWin.store(1);
    HMODULE tr = TrainingModule();
    auto confirm = tr ? (void (*)(uint64_t))GetProcAddress(tr, "Nioh3Training_FightConfirmWin") : nullptr;
    if (confirm) confirm(token);
}
void LastFightPlacements(char* buf, size_t n) {
    AcquireSRWLockShared(&bosslog::g_lastLock);
    snprintf(buf, n, "%s", bosslog::g_lastPlac);
    ReleaseSRWLockShared(&bosslog::g_lastLock);
}
double Now() {
    static const LARGE_INTEGER f0 = [] {
        LARGE_INTEGER x;
        QueryPerformanceCounter(&x);
        return x;
    }();
    static const double sec = [] {
        LARGE_INTEGER fq;
        QueryPerformanceFrequency(&fq);
        return 1.0 / (double)fq.QuadPart;
    }();
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    return (double)(q.QuadPart - f0.QuadPart) * sec;
}
}  // namespace fight
}  // namespace addon
