#include "../shared/n3modules.h"  // N3ModA/W: module .dll first, then the layout-1 root .asi (TASK #197037)
// #106631 (pc/1 #101326, R3513: pause > Return from Mission in the Training FALLBACK fight opened the stock 'abandon the mission' box, not our
// Return / Fight again page): EnterTick's 'one in-mission arena fallback' runs FightNowImpl with g_native_fallback, which clears g_np, so
// NativePhaseMatches() was 0 and every Proceed hook let the end-mission action through. The fallback is still the same Boss Match mission trip
// (entry confirmed, warped, fellBack, same mission and world as the row), so it owns Proceed exactly like the native boss. No per-boss data.
static int NativeFallbackOwns(void) {
    uint32_t mission = 0, mode = 0; uint8_t journey = 0;
    return g_en.confirmed && g_en.fellBack && g_en.row && MsRead(&mission, &journey, &mode) &&
        mission == g_en.row->mission && CurWorld() == g_en.row->world;
}
// Native Proceed is owned without a dynamic actor or synthetic Return gadget.
// #107683: a 'Train in this arena' trip (route 6) has no native phase and no fallback, but is the same Boss Match trip: pause >
// Return from Mission opens our Return page, not the stock abandon box. Only in that row's mission and world.
static int NativeArenaOnlyOwns(void) {
    uint32_t mission = 0, mode = 0; uint8_t journey = 0;
    return g_en.confirmed && g_en.arenaOnly && g_en.route == 6 && g_en.row && MsRead(&mission, &journey, &mode) &&
        mission == g_en.row->mission && CurWorld() == g_en.row->world;
}
N3T_API uint32_t Nioh3Training_NativeGateMission(void) {
    const uint8_t* st = GameState();
    if (!st || st[2] || g_rh.active || g_rh.want || !g_en.warped || !(NativePhaseMatches() || NativeFallbackOwns() || NativeArenaOnlyOwns())) return 0;
    return g_en.row->mission;
}
// user #6789/#6798: 'Return to where I was' as a PHYSICAL object in the arena = the game's own mission clear gadget (the one the mission script spawns at the boss
// after the kill: Function::CreateClearGadgetBossPosition(10|11|13, x, y, z) -> Gadget::CreatePlacementGadgetPosition -> 1C1F07C -> GadgetCreateFromRecord 7D39E8;
// clear gadget = placement record of type 0x353 (851), record 0x6C B: +8 type). Record lookup 7D4480(id) (set, default set for unknown ids) + 7D41E0(set, id).
// Spawned (once per arena session, gadgets have no delete native) when a session is running, a spot is stored and no boss is alive and no respawn is pending (#7138: not right after the arena load or a retry any more).
// Interacting: the native clear gadget ends the mission through MissionRequestReturn 22396D8; while our gate is up that call is diverted into ReturnHome.
// Fallback 'touch': standing ReturnGateTouchMs on the gate (after having left it once) also returns (ReturnGateTouchMs 0 = off).
static int g_cfg_gate = 1, g_cfg_gate_fake = 1, g_cfg_gate_dist = 220, g_cfg_gate_touch = 1500, g_cfg_gate_radius = 110; static char g_gate_ids[64] = "10,11,13,12";
// user #13255 [Return] ReturnGateAlways (default 1): the gate is spawned at session start (round-1 pose stored, the round-1 boss alive for 3 s, so the
// gadget is never created before the boss exists: #7138) instead of only once the session goes idle; same spot/ground logic. While a boss is alive the
// native interact (gadget prompt / end-mission box, both already swallowed) opens OUR gate page instead of nothing. The idle-only parts stay idle-only:
// no face-button mask, no raw pad A and no stand-on open during a fight, so fight inputs are untouched. 0 = old (spawn when idle, inactive in a fight).
static int g_cfg_gate_always = 1;
static struct { int up, tried, left; uint32_t id, mission; float pos[4]; DWORD tTry, tIn; int session; } g_gate;
static uint8_t g_gate_fakerec[0x100];
typedef void (*ReqRetFn)(const uint32_t*, uint8_t);
static ReqRetFn o_reqret;
static __attribute__((noinline)) int GateRecType(uint64_t rec) { __try { return rec ? *(int32_t*)(rec + 8) : -1; } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; } }
static uint64_t GateRecord(uint32_t id) {
    uint64_t set = ((uint64_t (*)(uint32_t))GrFn(0x7D4480))(id); if (!set) return 0;
    return ((uint64_t (*)(uint64_t, uint32_t))GrFn(0x7D41E0))(set, id);
}
// scan the default gadget placement set for any 0x353 record: set G: [[G]+0x488]+0x418 = header (count +4, records +8, 0x6C B each), id map G[3] {+4 empty key, +8..+10 (id, idx) pairs}
static __attribute__((noinline)) uint64_t GateScan(uint32_t* outId) {
    __try {
        uint64_t g = ((uint64_t (*)(uint32_t))GrFn(0x7D4480))(0x7FFFFFF1u); if (!g) return 0;
        uint64_t d0 = *(uint64_t*)g; if (!d0) return 0; uint64_t res = *(uint64_t*)(d0 + 0x488); if (!res || !*(uint32_t*)(res + 0x460)) return 0;
        uint64_t hdr = *(uint64_t*)(res + 0x418); if (!hdr) return 0; uint32_t cnt = *(uint32_t*)(hdr + 4); if (cnt > 100000) return 0;
        uint64_t map = *(uint64_t*)(g + 0x18); if (!map) return 0; uint64_t mb = *(uint64_t*)(map + 8), me = *(uint64_t*)(map + 0x10); int32_t empty = *(int32_t*)(map + 4);
        for (uint32_t i = 0; i < cnt; ++i) {
            uint64_t rec = hdr + 8 + (uint64_t)i * 0x6C; if (*(int32_t*)(rec + 8) != 0x353) continue;
            for (uint64_t e = mb; e < me; e += 8) if (*(int32_t*)e != empty && *(uint32_t*)(e + 4) == i) { *outId = *(uint32_t*)e; Log("GATE: default gadget set has clear gadget record #%u id %u", i, *outId); return rec; }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log("GATE: scan faulted"); }
    return 0;
}
// user #9330/#9543: the gate floated in the air. Its y was the stored round-1 player pose (g_tr.pp, log 00:28:59: 15111), taken right after the arena
// teleport while the player still drops ~1 m to the floor (standing y 15000-15016 in BOSSMON/SPAWNPOS of the same session). No native raycast is known
// (TECH_DEBT), so the floor height comes from where the player actually stood: the trail (0.5 s feet samples, last 20 s). Samples within 500 u of the
// gate x/z (|dy| < 300 from the old y): lowest of the 3 nearest (a jump/dodge sample is higher, never lower). Else the median of all recent samples
// within |dy| < 300 (flat arena floor around the fight). Else the player's current y if within 300. Else the old y.
// #13529 (user log 11:48:10, Yoritomo cross-world Fight now, ReturnGateAlways): the gate floated ~95 u again ('y 15111 -> 15111, trail near the gate',
// player standing at 15016). The cross-world arena hold kept the player frozen at the warp pose (y 15111) for ~9 s before control, and those trail
// samples have the SAME x/z as the later standing ones (the player had not moved yet), so the 'nearest 3' pick tied and kept the oldest (frozen) ones.
// Now: the LOWEST sample within 500 u of the gate x/z, and the player's current feet when near (a held warp pose, a jump or a dodge is higher, never
// lower). Else the median of the recent samples, else the player's y, else the old y. All within |dy| < 300 of the old y.
static float GateGroundY(float x, float z, float y0, const char** src) {
    DWORD now = GetTickCount(); float low = 1e9f, all[TRAILN]; int na = 0, nn = 0;
    for (int i = 0; i < g_trN; ++i) {
        if (now - g_trail[i].t > 30000 || fabsf(g_trail[i].p[1] - y0) > 300.0f) continue;
        all[na++] = g_trail[i].p[1];
        float ddx = g_trail[i].p[0] - x, ddz = g_trail[i].p[2] - z; if (ddx * ddx + ddz * ddz > 500.0f * 500.0f) continue;
        ++nn; if (g_trail[i].p[1] < low) low = g_trail[i].p[1];
    }
    float pp[4]; if (PlayerPos(pp) && fabsf(pp[1] - y0) < 300.0f) { float ddx = pp[0] - x, ddz = pp[2] - z; if (ddx * ddx + ddz * ddz <= 500.0f * 500.0f && pp[1] < low) { low = pp[1]; ++nn; } }
    if (nn) { *src = "lowest trail sample near the gate"; return low; }
    if (na > 0) { for (int i = 1; i < na; ++i) { float v = all[i]; int j = i - 1; while (j >= 0 && all[j] > v) { all[j + 1] = all[j]; --j; } all[j + 1] = v; } *src = "trail median"; return all[na / 2]; }
    if (PlayerPos(pp) && fabsf(pp[1] - y0) < 300.0f) { *src = "player now"; return pp[1]; }
    *src = "round-1 pose (no floor sample)"; return y0;
}
static int g_cfg_gate_ground = 1;  // [Return] ReturnGateGround (default 1): gate y = floor from the player trail (0 = old: round-1 pose y)
static __attribute__((noinline)) int GateSpawn(const char* why) {
    float pp[4] = {0}; if (!PlayerPos(pp)) return 0;
    float base[3] = {pp[0], pp[1], pp[2]}, dx = 1.0f, dz = 0.0f;
    if (g_tr.hasStart) { base[0] = g_tr.pp[0]; base[1] = g_tr.pp[1]; base[2] = g_tr.pp[2]; float vx = g_tr.pp[0] - g_tr.bp[0], vz = g_tr.pp[2] - g_tr.bp[2], l = sqrtf(vx * vx + vz * vz); if (l > 1.0f) { dx = vx / l; dz = vz / l; } }
    __attribute__((aligned(16))) float pos[4] = {base[0] + dx * g_cfg_gate_dist, base[1], base[2] + dz * g_cfg_gate_dist, 1.0f};
    if (g_cfg_gate_ground) { const char* src = "?"; float gy = GateGroundY(pos[0], pos[2], base[1], &src);
        Log("GATE ground (#9543): y %.0f -> %.0f (%s; %d trail samples, player now y %.0f)", base[1], gy, src, g_trN, pp[1]); pos[1] = gy; }
    __attribute__((aligned(16))) float mat[16]; memcpy(mat, ((const float* (*)(void))GrFn(0x20F030))(), sizeof mat);
    uint32_t mis = 0, mode = 0; uint8_t jr = 0; MsRead(&mis, &jr, &mode);
    uint64_t rec = 0; uint32_t id = 0; char ids[64]; snprintf(ids, sizeof ids, "%s", g_gate_ids);
    for (char* s = strtok(ids, ", "); s && !rec; s = strtok(0, ", ")) { uint32_t c = (uint32_t)strtoul(s, 0, 0); uint64_t r = 0; __try { r = GateRecord(c); } __except (EXCEPTION_EXECUTE_HANDLER) { r = 0; } int t = GateRecType(r); Log("GATE: candidate id %u -> record %p type 0x%X", c, (void*)r, t); if (t == 0x353) { rec = r; id = c; } }
    if (!rec) rec = GateScan(&id);
    if (!rec && g_cfg_gate_fake) {  // no clear gadget record loaded here: synthesize one (type 0x353, all else zero; risky, ReturnGateFakeRecord = 0 turns it off)
        memset(g_gate_fakerec, 0, sizeof g_gate_fakerec); *(int32_t*)(g_gate_fakerec + 8) = 0x353; id = 0x7FFF0353u; rec = (uint64_t)g_gate_fakerec;
        Log("GATE: no clear gadget record in the loaded placement sets, using a synthesized 0x353 record (id 0x%X)", id);
    }
    if (!rec) { Log("GATE (%s): no clear gadget record, nothing spawned", why); return 0; }
    __try { ((void (*)(uint64_t, uint32_t, uint32_t, float*, float*, uint8_t))GrFn(0x7D39E8))(rec, id, mis, pos, mat, 1); }
    __except (EXCEPTION_EXECUTE_HANDLER) { Log("GATE (%s): GadgetCreateFromRecord 7D39E8 faulted %08lX", why, GetExceptionCode()); return 0; }
    g_gate.up = 1; g_gate.id = id; g_gate.mission = mis; memcpy(g_gate.pos, pos, sizeof g_gate.pos); g_gate.left = 0; g_gate.tIn = 0;
    Log("GATE (%s): clear gadget id %u spawned at %.0f %.0f %.0f (mission 0x%X, record %p): interact (or stand on it %d ms) = Return to where I was", why, id, pos[0], pos[1], pos[2], mis, (void*)rec, g_cfg_gate_touch);
    return 1;
}
// 2.0.16-test10: a cleared Boss Rush (training_rush_flow.h RushClearTick) gets this session's Return object, the same GateSpawn a Boss
// Match / Training session uses (GateTick below); GateTick then runs its zone / page / diversion as after a Boss Match win. 1 = placed.
static int GateRushCleared(DWORD now) {
    g_gate.session = 1; g_gate.up = 0; g_gate.tried = 3; g_gate.tTry = now;  // this session's gate: no extra spawn tries
    const int ok = GateSpawn("Boss Rush cleared");
    if (ok) { g_rf.gateWorld = CurWorld(); memcpy(g_rf.gatePos, g_gate.pos, sizeof g_rf.gatePos); }
    return ok;
}
static int GateBossAlive(void) { int f = Nioh3Training_ReturnInfo(); return !(f & 2) && !(f & 4); }
N3T_API int Nioh3Training_GetIdleHold(void);  // idle_hold.h (included further down)
// gate used: Boss Rematch opens its 2-option page (Return to where I was / Fight again); without it (old Rematch, no menu) return directly. 2 = choice shown.
static volatile LONG g_gate_again; static volatile DWORD g_gate_tUse;  // #10022: last time our gate page was requested (dialog hook window)
static int GateUse(void) {
    g_gate_tUse = GetTickCount();
    HMODULE rm = N3ModA("Nioh3BossRematch");
    int (*choice)(void) = rm ? (int (*)(void))GetProcAddress(rm, "Nioh3BossRematch_GateChoice") : 0;
    if (choice && choice()) return 2;
    Log("GATE: Boss Rematch gate choice not available, returning directly"); return Nioh3Training_ReturnHome();
}
// #9664/#9670 [Return] ReturnGateOpenOnA (default 1): raw pad A (XInputGetState read directly from xinput1_4, not through the game's hooked IAT
// slot, so the EngineFix mask does not hide it from us) near the gate opens our page. GateMenuOpen: EngineFix_MenuOpen (0 when the export is missing).
static int g_cfg_gate_opena = 1;
// #170153 with [StyleMeter] PadPollFast = 1 the gate's pad reads share one snapshot per pump tick (style_padpoll.h): connected slots
// read once per tick, empty slots re-asked every 2 s. Old reads: 4 XInputGetState per call, each empty slot a device re-enumeration
// (DeviceIoControl) on KIDSTaskScheduler0 every tick while the Return gate is up. 0 (default) = the old reads.
#include "../shared/sm_abi.h"  // pad snapshot (style_padpoll.h). Training does not include the meter (TASK #196044).
static int g_cfg_sm_padfast;     // #169692 [StyleMeter] PadPollFast (read in style_meter_game.h)
static volatile LONG g_ticks;    // ++ per pump tick (h_pump)
static int GatePadSnapButtons(SmXgsFn xgs) {  // every answering pad's buttons OR'd, from this tick's snapshot
    static SmPadPoll p; static int init; if (!init) { init = 1; SmPadPollInit(&p); }
    SmPadPollTick(&p, (uint32_t)g_ticks, GetTickCount(), xgs);
    uint16_t b; uint8_t lt, rt; SmPadOr(&p, &b, &lt, &rt); return b;
}
static int GatePadA(void) {
    typedef DWORD (WINAPI *XgsFn)(DWORD, void*); static XgsFn xgs; static int tried;
    if (!xgs && !tried) { tried = 1; HMODULE x = LoadLibraryA("xinput1_4.dll"); if (!x) x = LoadLibraryA("xinput1_3.dll"); xgs = x ? (XgsFn)(ControllerFeaturesOn() ? (void*)GetProcAddress(x, "XInputGetState") : 0) : 0; }
    if (!xgs) return 0;
    if (g_cfg_sm_padfast) return (GatePadSnapButtons((SmXgsFn)xgs) & 0x1000) != 0;
    for (DWORD i = 0; i < 4; ++i) { uint8_t st[16] = {0}; if (xgs(i, st) == 0 && (*(uint16_t*)(st + 4) & 0x1000)) return 1; }  // XINPUT_STATE: dwPacketNumber, Gamepad.wButtons; A = 0x1000
    return 0;
}
static int GateMenuOpen(void) {
    static int (*mo)(void); static int tried; if (!mo && !tried) { tried = 1; HMODULE ef = N3ModA("Nioh3EngineFix"); mo = ef ? (int (*)(void))GetProcAddress(ef, "Nioh3EngineFix_MenuOpen") : 0; }
    return mo ? mo() : 0;
}
// human #156704: 1 while a game menu is open and EngineFix's [Menu] HideOverlaysInGameMenus is on (Nioh3EngineFix_OverlayHide: the
// game menu gate, mod menu closed). The frame meter, style meter and negative Ki meter hide then. 0 without that export (older EngineFix).
static int OvGameMenuHide(void) {
    static int (*oh)(void); static int tried; if (!oh && !tried) { tried = 1; HMODULE ef = N3ModA("Nioh3EngineFix"); oh = ef ? (int (*)(void))GetProcAddress(ef, "Nioh3EngineFix_OverlayHide") : 0; }
    return oh ? oh() : 0;
}
#include "gate_zone.h"
// user #13796 [Return] ReturnGateZone (1), ReturnGateOpenButtons (0x1000 = A), ReturnGateTapMs (350): see gate_zone.h
static int g_cfg_gate_zone = 1, g_cfg_gate_open_btn = 0x1000, g_cfg_gate_tap_ms = 350;
static int GatePadButtons(void) {  // raw XInput (xinput1_4 directly, not the game's IAT slot: the EngineFix mask does not hide it from us)
    typedef DWORD (WINAPI *XgsFn)(DWORD, void*); static XgsFn xgs; static int tried;
    if (!xgs && !tried) { tried = 1; HMODULE x = LoadLibraryA("xinput1_4.dll"); if (!x) x = LoadLibraryA("xinput1_3.dll"); xgs = x ? (XgsFn)(ControllerFeaturesOn() ? (void*)GetProcAddress(x, "XInputGetState") : 0) : 0; }
    if (!xgs) return 0;
    if (g_cfg_sm_padfast) return GatePadSnapButtons((SmXgsFn)xgs);
    int b = 0; for (DWORD i = 0; i < 4; ++i) { uint8_t st[16] = {0}; if (xgs(i, st) == 0) b |= *(uint16_t*)(st + 4); }
    return b;
}
static void* GateEf(const char* name) { HMODULE ef = N3ModA("Nioh3EngineFix"); return ef ? (void*)GetProcAddress(ef, name) : 0; }
static void GateMenuClose(void) { static int (*mc)(const char*); static int tried; if (!mc && !tried) { tried = 1; mc = (int (*)(const char*))GateEf("Nioh3EngineFix_MenuClose"); } if (mc) mc("native box at the Return object"); }
// safety net: a native modal (the game's own Yes/No box) is open. EngineFix answers from the game's own UI state (Nioh3EngineFix_NativeModal);
// our dialog hooks below also stamp g_gate_nat_t when they see a box they let through.
static volatile DWORD g_gate_nat_t; static const char* g_gate_nat_why = "?";
static int GateNativeModal(void) {
    static int (*nm)(void); static DWORD tTry; DWORD now = GetTickCount();
    if (!nm && (!tTry || now - tTry > 5000)) { tTry = now; nm = (int (*)(void))GateEf("Nioh3EngineFix_NativeModal"); }
    if (nm && nm()) { g_gate_nat_why = "game UI modal flag"; return 1; }
    if (g_gate_nat_t && now - g_gate_nat_t < 500) { g_gate_nat_why = "native dialog hook"; return 1; }
    return 0;
}
static const char* GateNativeWhy(void) { return g_gate_nat_why; }
// 'Fight again' from the gate page: queued, the pump runs TrainRetry (same boss, round reset, player back to the round-1 spot). 1 = queued, 0 = no session.
// bridge 12666: Training menu (Boss Rematch UI) -> game thread. op 1 summon into slot A/B (replaces that slot's boss), 2 despawn all, 3 despawn one slot.
static volatile LONG g_rq_op, g_rq_slot; static volatile uint32_t g_rq_mission, g_rq_chr;
#define N3_SLOT_ALIVE_HERE
#include "../common/slot_read.h"
#undef N3_SLOT_ALIVE_HERE
// user #14309: slot 0..N3T_SLOTS-1 (Boss A, B, C ...); -1 = the first free letter ('Summon another boss'). A taken slot is replaced.
N3T_API int Nioh3Training_SummonSlot(int slot, uint32_t mission) {
    if (TrDlcBlockMission(mission)) { Log("MENU summon slot mission 0x%X refused (Buy DLC support Team Ninja!)", mission); return 0; }
    if (slot == -1) slot = SlotFree();
    if (slot < 0 || slot >= N3T_SLOTS || !mission || g_rq_op || g_sp.active) return 0;
    if (g_slot_native[slot] && SlotAlive(slot)) return 0;
    if (g_nsp >= MAXSP) SpCompact();  // boss-spawn fix: free the entries of bosses already gone
    if (!SlotAlive(slot) && g_nsp >= MAXSP) { Log("MENU summon slot %c refused: %d spawned actors tracked (remove all summoned bosses first)", 'A' + slot, g_nsp); return 0; }
    g_rq_slot = slot; g_rq_mission = mission; g_rq_chr = 0; InterlockedExchange(&g_rq_op, 1); return 1;
}
// user #22984: summon a roster boss (character id from Nioh3Training_RosterEntry) as the given letter, -1 = the first free one
N3T_API int Nioh3Training_SummonSlotChr(int slot, uint32_t chr) {
    if (TrDlcBlockChr(chr)) { Log("MENU summon slot chr %u refused (Buy DLC support Team Ninja!)", chr); return 0; }
    if (slot == -1) slot = SlotFree();
    if (slot < 0 || slot >= N3T_SLOTS || !chr || g_rq_op || g_sp.active) return 0;
    if (g_slot_native[slot] && SlotAlive(slot)) return 0;
    if (g_nsp >= MAXSP) SpCompact();  // boss-spawn fix: free the entries of bosses already gone
    if (!SlotAlive(slot) && g_nsp >= MAXSP) { Log("MENU summon slot %c refused: %d spawned actors tracked (remove all summoned bosses first)", 'A' + slot, g_nsp); return 0; }
    g_rq_slot = slot; g_rq_mission = 0; g_rq_chr = chr; InterlockedExchange(&g_rq_op, 1); return 1;
}
N3T_API int Nioh3Training_TrainHere(uint32_t mission) {
    if (!mission) return 0;
    if (TrDlcBlockMission(mission)) { Log("TRAINHERE mission 0x%X: refused (Buy DLC support Team Ninja!)", mission); return 0; }
    if (g_rq_op || g_sp.active) return 0;
    g_rq_mission = mission; InterlockedExchange(&g_rq_op, 4); return 1;
}  // user #13223
N3T_API void Nioh3Training_SetPracticeNext(int on) { g_practice_next = on != 0; }  // user #13223: 1 = the next session (arena Fight now) is a Practice session
N3T_API int Nioh3Training_DespawnAll(void) { if (g_rq_op) return 0; InterlockedExchange(&g_rq_op, 2); return 1; }
N3T_API int Nioh3Training_SlotCount(void) { return N3T_SLOTS; }  // user #14309: how many boss letters the menu may offer
N3T_API int Nioh3Training_DespawnSlot(int slot) { if (slot < 0 || slot >= N3T_SLOTS || g_slot_native[slot] || g_rq_op) return 0; g_rq_slot = slot; InterlockedExchange(&g_rq_op, 3); return 1; }
N3T_API uint32_t Nioh3Training_SlotChr(int slot) { return SlotAlive(slot) ? g_slot_chr[slot] : 0; }  // 0 = empty
static uint32_t ActIdOf(uint64_t ctrl);  // training_nofinisher.h
// human 2026-12-21 (BossRematch 'Depths soak test'): one boss slot's character, position (actor +0x110) and current
// action id. Read only. 1 = slot alive (outputs filled), 0 = empty / unreadable.
N3T_API int Nioh3Training_SlotProbe(int slot, uint32_t* chr, float* pos4, uint32_t* act) {
    if (slot < 0 || slot >= N3T_SLOTS || !SlotAlive(slot) || !g_slot_act[slot]) return 0;
    const uint64_t a = g_slot_act[slot];
    if (chr) *chr = g_slot_chr[slot];
    if (pos4) { __try { memcpy(pos4, (const void*)(a + 0x110), 16); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
    if (act) *act = ActIdOf(ActorCtrl(a));
    return 1;
}
// Same, by character over every live actor (no HUD slot needed): the actor's own id is [actor+0] >> 4 (NativeSlotActorChr's rule).
// 1 = found (first match; *count = how many actors of that character), 0 = none. hp = current HP (0 = unreadable / dead).
N3T_API int Nioh3Training_ChrActorProbe(uint32_t chr, float* pos4, uint32_t* act, uint64_t* hp, int* count) {
    uint64_t cur[1024]; const int n = Actors(cur, 1024); const uint64_t me = PlayerChar(); uint64_t hit = 0; int k = 0;
    if (count) *count = 0;
    if (!chr) return 0;
    for (int i = 0; i < n; ++i) {
        uint32_t v = 0; if (!cur[i] || cur[i] == me) continue;
        __try { v = *(volatile uint32_t*)cur[i]; } __except (EXCEPTION_EXECUTE_HANDLER) { continue; }
        if ((v >> 4) != chr) continue;
        if (!hit) hit = cur[i];
        ++k;
    }
    if (count) *count = k;
    if (!hit) return 0;
    if (pos4) { __try { memcpy(pos4, (const void*)(hit + 0x110), 16); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
    if (act) *act = ActIdOf(ActorCtrl(hit));
    if (hp) { int dead = 0; uint64_t c = 0, mx = 0; ActorDeadNow(hit, &dead, &c, &mx); *hp = dead ? 0 : c; }
    return 1;
}
static void SlotDespawn(int s, int deferDead) { if (s < 0 || s >= N3T_SLOTS || g_slot_native[s]) return; for (int i = 0; i < g_nsp; ++i) if (g_sp_actor[i] && g_sp_actor[i] == g_slot_act[s]) { Despawn2(i, deferDead); break; } g_slot_act[s] = 0; g_slot_chr[s] = 0; g_slot_ih[s] = 0; g_sph[s].phase = 0; }
// human #121923 (live 23:03: 'Despawn all' removed the Practice boss, the menu kept reopening on the Practice page): removing the session's
// last boss by the user (Despawn all / the last slot's Remove) ends the Training session. g_tr.active stayed 1, so SessionMode kept
// reporting Practice / Boss Match to EngineFix's #13529 current-mode page and the Return gate. Any boss (no row ids); a pending summon or a
// native boss still alive keeps the session.
static int AnySlotAlive(void);
// regression #122030: the session boss gets a slot only when one is free at spawn (WatchTick). With all 4 slots taken by earlier summons
// it has none, so Remove on the last slot boss must not end a session whose own boss (last spawn, body not gone) is still in the world.
static int SessionBossAlive(void) {
    if (!g_tr.active || g_tr.bodyGone || g_nsp <= 0 || !g_sp_actor[g_nsp - 1]) return 0;
    uint64_t cur[1024]; const int n = Actors(cur, 1024);
    for (int i = 0; i < n; ++i) if (cur[i] == g_sp_actor[g_nsp - 1]) return 1;
    return 0;
}
// boss-spawn fix: every summon starts the game's boss mode (SummonFinish -> BossModeBegin: fog, no map travel), but Despawn all /
// Remove only ended it inside a Training session (TrainStop). A summoned boss removed in an empty arena ('Train in this arena') or in the
// open left boss mode on with no boss = stuck in the arena. End our boss mode once no summoned boss is left. Never during a native Boss
// Match attempt (g_np.armed): its boss mode belongs to the game's fight.
static void SumBossModeEndIfEmpty(const char* why) {
    if (!g_bm.active || g_sp.active || g_np.armed || AnySlotAlive() || SessionBossAlive()) return;
    BgmStop(why); BossModeEnd(why); g_bm.active = 0; FakeGaugeHide(why);
    Log("BBM ended (%s): no summoned boss left, boss mode would otherwise stay on with no boss", why);
}
static void TrainStopIfNoBoss(const char* why) {
    if (g_tr.active && !g_sp.active && !AnySlotAlive() && !SessionBossAlive()) TrainStop(why);
}
static void RqTick(void) {
    LONG op = InterlockedExchange(&g_rq_op, 0); if (!op) return;
    int s = (int)g_rq_slot;
    if (op == 1) {
        if (s < 0 || s >= N3T_SLOTS || (g_slot_native[s] && SlotAlive(s))) return;
        if (GameState() && GameState()[2]) { Log("MENU summon slot %c: a load is running, refused", 'A' + s); return; }
        SlotDespawn(s, 0);  // replaced at once: the new summon may need the old actor gone
        char tok[32]; const char* t = SummonTok(g_rq_mission);  // user #22984: the row's own id (R04DF, D084F ...) / a roster character
        if (g_rq_chr) snprintf(tok, sizeof tok, "%u", g_rq_chr); else if (t) snprintf(tok, sizeof tok, "%s", t); else snprintf(tok, sizeof tok, "R%04X", g_rq_mission);
        g_sp_slot_next = s; int ok = SummonStart(tok, 400.0f + 150.0f * (float)(s % 5));  // #14309: letters spread 4 / 5.5 / 7 / 8.5 / 10 m if (!ok) g_sp_slot_next = -1;
        Log("MENU summon slot %c %s -> %d", 'A' + s, tok, ok);
    } else if (op == 2) { DespawnAll("menu"); for (int k = 0; k < N3T_SLOTS; ++k) { if (g_slot_native[k]) continue; g_slot_native[k] = 0; g_slot_act[k] = 0; g_slot_chr[k] = 0; g_slot_ih[k] = 0; g_sph[k].phase = 0; } SumNoDeathRelease("despawn all"); TrainStopIfNoBoss("despawn all"); SumBossModeEndIfEmpty("despawn all"); }
    else if (op == 3) { const int had = SlotAlive(s); SlotDespawn(s, 1); Log("MENU despawn slot %c", 'A' + s); if (had) { TrainStopIfNoBoss("last boss removed"); SumBossModeEndIfEmpty("last boss removed"); } }
    else if (op == 4) {  // user #13223: Practice > Training here (no load, no teleport: boss summoned where the player stands, Idle stance, retry in place)
        if (GameState() && GameState()[2]) { Log("MENU training here: a load is running, refused"); return; }
        g_practice_next = 1; int ok = Nioh3Training_Summon(g_rq_mission); if (!ok) g_practice_next = 0;
        Log("MENU training here mission 0x%X -> %d", g_rq_mission, ok);
    }
}
// user #13197: player NoDeath switched on by a summon (SummonNoDeath 1) must not outlive the summoned bosses: off on despawn-all, when the last
// summoned boss is dead or gone, and on session stop (TrainStop). Kept while a Training session runs with PlayerNoDeath 1 (that session owns it).
// crash 2026-10-18 (notes/crash-20261018.md): a killed summon was never despawned; the shrine rest reload freed it and MvBossChr walked the stale
// g_sp_actor entry (AV at +E15E). Game thread (pump): on every load start and every ~500 ms drop each tracked actor that is no longer in the actor
// table, exactly as Despawn's 'already gone' branch does (SlotForget + null), so no hook ever dereferences a freed actor.
static void SpPruneTick(void) {
    static int wasLoad; static DWORD tLast;
    const int load = GameState() && GameState()[2];
    const DWORD now = GetTickCount();
    const int edge = load && !wasLoad; wasLoad = load;
    if (!edge && now - tLast < 500) return;
    tLast = now;
    if (g_nsp <= 0) return;
    int any = 0; for (int i = 0; i < g_nsp; ++i) if (g_sp_actor[i]) { any = 1; break; }
    if (!any) return;
    static uint64_t cur[1024]; const int n = Actors(cur, 1024);
    if (n <= 0 && !load) return;  // table unreadable outside a load: keep tracking (Despawn re-checks anyway)
    for (int i = 0; i < g_nsp; ++i) {
        const uint64_t a = g_sp_actor[i]; if (!a) continue;
        int found = 0; for (int k = 0; k < n; ++k) if (cur[k] == a) { found = 1; break; }
        if (found) continue;
        // GitHub #94: Nuribotoke's dark-realm form is a new actor on the same owner
        // handle (actor+4). A load still forgets the pointer. Outside a load, keep
        // the slot on that handle instead of dropping the summon.
        if (!edge && !load && g_sp_handle[i]) {
            uint64_t neu = 0; uint32_t nchr = 0;
            for (int k = 0; k < n && !neu; ++k) {
                uint64_t c = cur[k]; uint32_t nh = 0; int tracked = 0;
                if (!c || c == PlayerChar()) continue;
                for (int j = 0; j < g_nsp; ++j) if (g_sp_actor[j] == c) tracked = 1;
                if (tracked) continue;
                __try { nh = *(uint32_t*)(c + 4); } __except (EXCEPTION_EXECUTE_HANDLER) { nh = 0; }
                if (nh != g_sp_handle[i]) continue;
                neu = c;
                uint64_t w = FindWrapper(nh), rec = 0;
                __try {
                    if (w && Rd64(w + 0x18, &rec) && rec && *(uint32_t*)rec == nh) nchr = *(uint32_t*)(rec + 4);
                } __except (EXCEPTION_EXECUTE_HANDLER) { nchr = 0; }
            }
            if (neu) {
                Log("PRUNE #%d %p: handle %08X is now actor %p chr %u -> %u (form kept)", i, (void*)a, g_sp_handle[i], (void*)neu, g_sp_chr[i], nchr ? nchr : g_sp_chr[i]);
                g_sp_actor[i] = neu;
                if (nchr && nchr != g_sp_chr[i]) g_sp_chr[i] = nchr;
                for (int s = 0; s < N3T_SLOTS; ++s) if (g_slot_act[s] == a) {
                    g_slot_act[s] = neu; if (nchr) g_slot_chr[s] = g_sp_chr[i];
                    if (g_sph[s].a == a) g_sph[s].a = neu;
                }
                if (g_mon.a == a) g_mon.a = neu;
                if (g_aw.a == a) g_aw.a = neu;
                if (g_newActor == a) g_newActor = neu;
                if (g_bm.actor == a) g_bm.actor = neu;
                if (g_gg.actor == a) g_gg.actor = neu;
                if (g_fwbuf[0] == a) { uint64_t comp = 0; g_fwbuf[0] = neu; if (Rd64(neu + 0x3B0, &comp) && comp) g_fw_comp = comp; }
                if (g_b2.buf[0] == a) { uint64_t comp = 0; g_b2.buf[0] = neu; if (Rd64(neu + 0x3B0, &comp) && comp) g_b2.comp = comp; }  // #154174
                continue;
            }
        }
        Log("PRUNE #%d %p: not in actor table any more (%s), forgotten", i, (void*)a, edge ? "load started" : load ? "loading" : "periodic");
        SlotForget(a); g_sp_actor[i] = 0; g_sp_handle[i] = 0;
        if (g_mon.a == a) g_mon.a = 0;
        if (g_aw.a == a) g_aw.a = 0;
        if (g_newActor == a) g_newActor = 0;
    }
}
static void SumNoDeathRelease(const char* why) {
    if (!g_sum_nodeath) return;
    g_sum_nodeath = 0;
    if (g_tr.active && TrNoDeath()) { Log("SUMNODEATH (%s): Training session keeps player NoDeath (PlayerNoDeath / SessionNoDeath 1)", why); return; }
    if (g_tr_nodeath_now) PlayerSetNoDeath(0);
    Log("SUMNODEATH (%s): player NoDeath off", why);
}
static void SumNoDeathTick(void) {  // game thread (pump)
    if (!g_sum_nodeath || g_sp.active || g_watch) return;
    if (GameState() && GameState()[2]) return;  // never call SetNoDeath during a load
    if (!PlayerChar()) return;
    for (int i = 0; i < g_nsp; ++i) {
        uint64_t a = g_sp_actor[i]; if (!a) continue;
        int dead = 0; uint64_t c = 1, m = 0;
        if (!ActorDeadNow(a, &dead, &c, &m) && !dead) return;  // a summoned boss is still alive
    }
    SumNoDeathRelease(g_nsp ? "every summoned boss is dead" : "no summoned boss left");
}
static int AnySlotAlive(void) { for (int s = 0; s < N3T_SLOTS; ++s) if (SlotAlive(s)) return 1; return 0; }
N3T_API int Nioh3Training_SessionActive(void) { return (g_tr.active ? 1 : 0) | (AnySlotAlive() ? 2 : 0); }  // user #13197: menu 'Practice tools' root row
// user #13262: mode of the running session for the Return gate page. 0 = no session, 1 = Boss Rematch Fight now, 2 = Training (Practice: Training here / arena)
N3T_API int Nioh3Training_SessionMode(void) { return g_tr.active ? (g_tr.practice ? 2 : 1) : NativeSlotsActive() ? 1 : 0; }
// user #13164: game thread (pump). Holds a freshly summoned slot boss passive for g_sph[s].ms, then gives its AI back (only if we switched it off).
static __attribute__((noinline)) void SphTick(void) {
    DWORD now = GetTickCount();
    for (int s = 0; s < N3T_SLOTS; ++s) {
        // user #14309: 'Boss X: Stand still' on a boss that was fighting (or whose repeat stopped): hold its AI again (not the session boss
        // still owned by the Idle hold, which SetSlotStance routes to Nioh3Training_SetIdleHold)
        if (InterlockedExchange(&g_slot_rehold[s], 0) && !g_sph[s].phase && !g_slot_ih[s] && SlotAlive(s) && !g_slot_fight[s]) {
            int dead = 0; uint64_t hc = 0, hm = 0;
            if (!(ActorDeadNow(g_slot_act[s], &dead, &hc, &hm) && dead)) {
                memset(&g_sph[s], 0, sizeof g_sph[0]); g_sph[s].a = g_slot_act[s]; g_sph[s].t0 = now; g_sph[s].ms = SPH_TRAINING; g_sph[s].phase = 1; g_sph[s].sess = g_tr.active;
                Log("SUMPASSIVE slot %c actor %p: Stand still again (menu / timer), AI held", 'A' + s, (void*)g_slot_act[s]);
            }
        }
        if (!g_sph[s].phase) continue;
        uint64_t a = g_sph[s].a;
        if (!a || g_slot_act[s] != a || !SlotAlive(s)) { Log("SUMPASSIVE slot %c: boss gone / replaced, hold ends", 'A' + s); g_sph[s].phase = 0; continue; }
        { int dead = 0; uint64_t hc = 0, hm = 0; if (ActorDeadNow(a, &dead, &hc, &hm) && dead) { g_sph[s].phase = 0; continue; } }
        // #14304 / #14309 per boss; #14462: a repeat no longer releases the hold (slot_hold.h), the repeat plays with the AI held
        const char* rel = SphReleaseWhy(g_sph[s].ms, now - g_sph[s].t0, g_sph[s].sess, g_tr.active, g_slot_fight[s] != 0);
        if (rel) {
            g_sph[s].chase = 0;
            if (g_sph[s].nOff && BhAiOn(a) == 0) { __try { ((void (*)(uint64_t))GrFn(0x66982C))(a); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("SUMPASSIVE: 66982C faulted"); } }
            Log("SUMPASSIVE slot %c actor %p: AI on +%lu ms (%s, passive %d ms, held %d times)", 'A' + s, (void*)a, now - g_sph[s].t0, rel, g_sph[s].ms, g_sph[s].nOff);
            g_sph[s].phase = 0; continue;
        }
        if (now - g_sph[s].tRe < 100) continue;
        const int act = SphAiAction(g_sph[s].ms == SPH_TRAINING && g_sph[s].chase, BhAiOn(a));  // #14462: AI on only for the aggro walk-up
        if (act == 1) {
            g_sph[s].tRe = now;
            __try { ((void (*)(uint64_t))GrFn(0x66982C))(a); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("SUMPASSIVE: 66982C faulted, hold ends"); g_sph[s].phase = 0; continue; }
            Log("SUMPASSIVE slot %c actor %p: AI on for the aggro walk-up (locomotion only, held again in range)", 'A' + s, (void*)a);
        } else if (act == 0) {
            g_sph[s].tRe = now;
            __try { ((void (*)(uint64_t))GrFn(0x668D74))(a); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("SUMPASSIVE: 668D74 faulted, hold ends"); g_sph[s].phase = 0; continue; }
            if (++g_sph[s].nOff <= 10) Log("SUMPASSIVE slot %c actor %p: AI off (#%d, +%lu ms)", 'A' + s, (void*)a, g_sph[s].nOff, now - g_sph[s].t0);
        }
    }
}
// user 2026-12-25: 1 = a slot hold keeps this boss's AI off (Stand still on a summoned / Boss Match slot boss, training_gate.h SphTick)
static inline int MvCmbAiHeld(uint32_t chr) {
    if (!chr) return 0;
    for (int s = 0; s < N3T_SLOTS; ++s)
        if (g_slot_chr[s] == chr && g_sph[s].phase && g_sph[s].ms == SPH_TRAINING && !g_sph[s].chase && !InterlockedCompareExchange(&g_slot_fight[s], 0, 0)) return 1;
    return 0;
}
// user 2026-12-25 16:0x (move_combo.h): a combo under Stand still lifts that slot's hold (Fight normally, his own AI) and gives it back after
static inline int MvCmbLiftHold(uint32_t chr) {
    if (!chr) return 0;
    for (int s = 0; s < N3T_SLOTS; ++s)
        if (g_slot_chr[s] == chr && g_sph[s].phase && g_sph[s].ms == SPH_TRAINING && !g_sph[s].chase && !InterlockedCompareExchange(&g_slot_fight[s], 0, 0)) {
            InterlockedExchange(&g_slot_fight[s], 1);
            return s + 1;
        }
    return 0;
}
static inline void MvCmbRestoreHold(int s1) {
    const int s = s1 - 1;
    if (s < 0 || s >= N3T_SLOTS) return;
    InterlockedExchange(&g_slot_fight[s], 0); InterlockedExchange(&g_slot_rehold[s], 1);
    Log("COMBO slot %c: Stand still again (the combo repeat stopped)", 'A' + s);
}
// user #13164: Summon Boss menu slider. Clamped 0..60000 ms, applies to the next summon, persist 1 = saved as [Summon] SummonPassiveMs.
N3T_API int Nioh3Training_GetSummonPassive(void) { return g_cfg_sum_passive; }
N3T_API int Nioh3Training_SetSummonPassive(int ms, int persist) {
    if (ms < 0) ms = 0; if (ms > SUM_PASSIVE_MAX) ms = SUM_PASSIVE_MAX;
    g_cfg_sum_passive = ms;
    Log("API summon passive %d ms%s", ms, persist ? " (saved to ini)" : "");
    if (persist) SUMMON_SAVE1("SummonPassiveMs", g_cfg_sum_passive);
    return ms;
}
N3T_API int Nioh3Training_GateFightAgain(void) { if (!g_tr.active || g_rh.active) return 0; InterlockedExchange(&g_gate_again, 1); return 1; }
static void GateTick(void) {
    if (g_en.confirmed) return; // native mission trips use the real exit, including fallback fights
    if (InterlockedExchange(&g_gate_again, 0) && g_tr.active && !g_rh.active) { Log("GATE: Fight again (Boss Rematch gate page)"); TrainRetry("gate: fight again"); }
    if (!g_cfg_gate) return;
    static DWORD tBossSeen;  // #13255: when the boss was first seen alive this session (0 = not alive)
    if (g_tr.active && g_rf.session) return;  // Boss Rush fights have no Return gate (the run moves on or ends)
    if (!g_tr.active) { if (g_gate.session) { g_gate.session = 0; g_gate.up = 0; g_gate.tried = 0; } tBossSeen = 0; return; }
    if (!g_gate.session) { g_gate.session = 1; g_gate.up = 0; g_gate.tried = 0; g_gate.tTry = 0; tBossSeen = 0; }
    if (g_rh.active || g_xw.active || g_fd.pend) return;
    const uint8_t* st = GameState(); if (!st || st[2] || !PlayerChar() || StageState() != 5) return;
    DWORD now = GetTickCount();
    // #7118/#7138: only while the session is idle (no boss, no respawn pending). The removed 'or now - tCmd < 1500' clause also matched the 2 s window after every
    // TrainRetry (tCmd reset): the clear gadget was created 2 s before the retry boss (log 22:34:19.5 gadget, 22:34:21.5 boss) and that boss stayed passive
    // (ai+1AA8 = -1, walks up and hops back to its spawn = the 'jumping' boss; the confirmed-good 20:39 retry without a gadget went 0 at once).
    // Also never before the round-1 arena boss exists (Fight now arena swap still loading its resources: no boss yet, but one is about to spawn).
    int idle = !GateBossAlive() && !g_tr.tRespawn && !g_sp.active && !g_vf.respawnAt && !g_tr.beaten && !(g_tr.tWin && g_cfg_tr_win > 0) && !(g_ar.active && !g_ar.spawned);
    // #13255 ReturnGateAlways: also spawn at session start, 3 s after the round-1 boss is alive (pose stored, nothing pending), trail has floor samples
    const int alive = GateBossAlive(); if (!alive) tBossSeen = 0; else if (!tBossSeen) { tBossSeen = now; if (!tBossSeen) tBossSeen = 1; }
    int early = g_cfg_gate_always && g_tr.hasStart && alive && tBossSeen && now - tBossSeen >= 3000 && !g_tr.tRespawn && !g_sp.active && !g_vf.respawnAt && !g_tr.beaten && !(g_ar.active && !g_ar.spawned);
    if (!g_gate.up && g_home.valid && g_gate.tried < 3 && (!g_gate.tTry || now - g_gate.tTry > 3000) && (idle || early)) {
        g_gate.tTry = now; g_gate.tried++; GateSpawn(g_gate.tried == 1 ? (early && !idle ? "session start (ReturnGateAlways)" : "arena session") : "retry");
    }
    // #9324 (user screen 22:4x): the gate is the game's own mission clear gadget; its interact (A near it) opens the native 'This will end the mission.
    // Proceed?' prompt on top of our gate page, and its Yes ended the game process (22:14: no MissionRequestReturn, the game just closed). While the player
    // is within ReturnGateMaskRadius of the gate and no boss is alive, the face buttons are hidden from the GAME (EngineFix lease, renewed every tick;
    // our menus still read them), so the native prompt never opens; our gate page opens by standing on it (ReturnGateTouchMs).
    // #9664/#9670 (user log 01:23: 'EngineFix export MISSING'): the installed EngineFix had no MaskGameButtons, so A near the gate opened the native
    // 'end the mission' prompt (alone, or under our page after standing 1500 ms = both). Now: (1) the export is re-resolved here if it was missing at
    // start; (2) a pad A press within ReturnGateMaskRadius opens OUR gate page at once (ReturnGateOpenOnA, raw XInput read, not the game's), unless the
    // mod menu is already open (EngineFix_MenuOpen) or a page was opened < 1.5 s ago; (3) the mask lease covers the whole radius as before.
    if (g_gate.up && !p_osdMask) { static DWORD tRes; if (!tRes || now - tRes > 5000) { tRes = now; HMODULE ef = N3ModA("Nioh3EngineFix");
        p_osdMask = ef ? (int (*)(int, int))GetProcAddress(ef, "Nioh3EngineFix_MaskGameButtons") : 0; static int nl; if (!p_osdMask && nl++ < 2) Log("GATE: EngineFix MaskGameButtons export MISSING: install the matching Nioh3EngineFix.asi or A near the gate can still open the native end-mission prompt"); } }
    // #9909 (user log 02:58:12-02:58:16, mark_025821_305_freeze.jpg: our gate page AND the native 'This will end the mission. Proceed?' box): right after the
    // lost-round teleport onto the round-1 spot (220 u from the gate) the mask flickered off for 1.3 s (02:58:13.318 'away' -> 02:58:14.593 'near') while
    // the player stood in the gadget's interact range; an A in that gap (or an A held through it: unmasking a held A is a fresh press for the game) opened
    // the native prompt, and standing on the gate 1.5 s later opened ours on top. Now the mask (a) stays on ReturnGateMaskHoldMs (2000) after the last
    // 'near' sample, (b) stays on while our gate page is open or the player position is unreadable, (c) is forced on for 2.5 s after a lost round put the
    // player back next to the gate (g_gate_maskUntil), and (d) EngineFix keeps a masked button hidden until it is released, so a held A never re-presses.
    // The 'away' line logs why (distance, height, boss, page).
    // user #13796: ONE gate zone for every mode (gate_zone.h; replaces the idle-only 400 u block and the boss-alive 110 u block below, which
    // left the native interact reachable between 110 u and its real reach and re-opened our page over the native box). [Return]
    // ReturnGateZone 1 (default); 0 = the old two blocks.
    if (g_gate.up && g_cfg_gate_zone) {
        static GzState gz; static int masked, nativeLogged;
        float q[4]; const int posOk = PlayerPos(q); float d = -1.0f, dy = 0.0f;
        if (posOk) { float mx = q[0] - g_gate.pos[0], mz = q[2] - g_gate.pos[2]; d = sqrtf(mx * mx + mz * mz); dy = fabsf(q[1] - g_gate.pos[1]); }
        const int boss = GateBossAlive(), page = GateMenuOpen(), nat = GateNativeModal();
        const int inZ = posOk ? (d < (float)g_cfg_gate_mask_r && dy < 400.0f) : masked;  // position unreadable: keep the last state
        const int hold = boss ? 300 : g_cfg_gate_mask_hold;  // in a fight the face buttons come back fast after leaving the zone
        const int force = g_gate_maskUntil && (LONG)(g_gate_maskUntil - now) > 0;
        const int r = GzStep(&gz, now, inZ || (force && !nat), page, nat, g_cfg_gate_opena ? (GatePadButtons() & g_cfg_gate_open_btn) != 0 : 0, g_cfg_gate_tap_ms, hold);
        const int m = (r & GZ_MASK) != 0;
        if (m && p_osdMask) p_osdMask(g_cfg_gate_mask_btn, 300);
        if (m != masked) { masked = m; if (!m && p_osdMask) p_osdMask(0, 0);
            Log(m ? "GATE zone: player at the Return object (%.0f u, dy %.0f, boss %d, page %d): face buttons hidden from the game, tap A opens our page"
                  : "GATE zone: player left the Return object (%.0f u, dy %.0f, boss %d, page %d): game buttons back", d, dy, boss, page); }
        if (r & GZ_NATIVE) { if (p_osdMask) p_osdMask(0, 0); masked = 0;
            if (nativeLogged++ < 50) Log("GATE zone: a native modal is open (%s): mask off, our page %s - the player answers the game's box", GateNativeWhy(), page ? "closed" : "not opened");
            if (page) GateMenuClose(); }
        if (r & GZ_HOLD_CANCEL) Log("GATE zone: button held > %d ms at the Return object: cancelled (nothing opens, the game never saw it)", g_cfg_gate_tap_ms);
        if (r & GZ_OPEN) { g_gate.tIn = 0; g_gate.left = 0; int u = GateUse(); Log("GATE zone: tap at the Return object (%.0f u, boss %d) -> our gate page (%d)", d, boss, u); }
    }
    if (g_gate.up && g_cfg_gate_mask_r > 0 && !g_cfg_gate_zone) {
        float q[4]; static int masked; static DWORD tNear;
        int boss = GateBossAlive(), posOk = PlayerPos(q), page = GateMenuOpen(); float d = -1.0f, dy = 0.0f;
        if (posOk) { float mx = q[0] - g_gate.pos[0], mz = q[2] - g_gate.pos[2]; d = sqrtf(mx * mx + mz * mz); dy = fabsf(q[1] - g_gate.pos[1]); }
        int inR = posOk && d < (float)g_cfg_gate_mask_r && dy < 400.0f;
        if (!boss && (inR || page || (!posOk && masked))) tNear = now;
        int nearG = !boss && (inR || page || (!posOk && masked) || (tNear && now - tNear < (DWORD)g_cfg_gate_mask_hold) || (g_gate_maskUntil && (LONG)(g_gate_maskUntil - now) > 0));
        if (nearG && p_osdMask) p_osdMask(g_cfg_gate_mask_btn, 300);
        if (nearG != masked) { masked = nearG;
            if (nearG) Log("GATE: player near the gate (%.0f u, dy %.0f%s%s): native interact %s", d, dy, page ? ", gate page open" : "", posOk ? "" : ", position unreadable", p_osdMask ? "hidden (no end-mission prompt), A opens the gate page" : "NOT hidden (EngineFix export missing), A opens the gate page");
            else Log("GATE: player away from the gate (%.0f u of %d, dy %.0f, boss alive %d, page %d, pos %d, %lu ms since near): native interact back", d, g_cfg_gate_mask_r, dy, boss, page, posOk, tNear ? now - tNear : 0);
            if (!nearG && p_osdMask) p_osdMask(0, 0); }
        static int aWas; static DWORD tOpen; int aNow = GatePadA();
        if (nearG && g_cfg_gate_opena && aNow && !aWas && (!tOpen || now - tOpen > 1500) && !GateMenuOpen()) { tOpen = now; g_gate.tIn = 0; g_gate.left = 0; int r = GateUse(); Log("GATE: pad A near the return gate -> our gate page (%d)", r); }
        aWas = aNow;
    }
    // #13529 (user log 11:48, Training arena: the gate opened no menu): with ReturnGateAlways the Practice boss is alive (Idle stance) for the whole
    // session, and every one of OUR open paths (raw pad A, stand-on, face-button mask) was idle-only (!boss), so only the native gadget interact was
    // left - and that gadget floated ~95 u above the floor (GateGroundY fix above), out of its interact reach. Now in a Practice session, or while
    // Stand still (Idle hold) holds the boss, a pad A press while standing at the gate (ReturnGateRadius, |dy| < 250) opens our gate page with the
    // boss alive. A Boss Match fight with a fighting boss keeps the native interact only (fight inputs untouched). One log line per approach.
    if (g_gate.up && g_cfg_gate_opena && GateBossAlive() && !g_cfg_gate_zone) {
        static int aWas2, inWas; static DWORD tOpen2;
        const int calm = g_tr.practice || Nioh3Training_GetIdleHold() == 2;
        float q[4]; int in = 0;
        if (calm && PlayerPos(q)) { float mx = q[0] - g_gate.pos[0], mz = q[2] - g_gate.pos[2]; in = mx * mx + mz * mz < (float)g_cfg_gate_radius * g_cfg_gate_radius && fabsf(q[1] - g_gate.pos[1]) < 250.0f; }
        // #13548: one tap of A opens our page; the face buttons are hidden from the GAME while standing at the gate (EngineFix lease, a button held
        // when it ends stays hidden until released = hold-cancel), so the native hold-to-interact never completes and no in-game mission menu opens.
        if (in && p_osdMask) p_osdMask(g_cfg_gate_mask_btn, 300);
        if (in != inWas) { inWas = in; if (!in && p_osdMask) p_osdMask(0, 0);
            if (in) Log("GATE: player at the gate with the boss alive (%s): tap A opens the gate page, native interact %s", g_tr.practice ? "Practice session" : "Stand still stance", p_osdMask ? "hidden (hold cancelled)" : "NOT hidden (EngineFix export missing)"); }
        const int aNow = GatePadA();
        if (in && aNow && !aWas2 && (!tOpen2 || now - tOpen2 > 1500) && !GateMenuOpen()) { tOpen2 = now; int r = GateUse(); Log("GATE: pad A at the gate (boss alive, %s) -> our gate page (%d)", g_tr.practice ? "Practice" : "Stand still", r); }
        aWas2 = aNow;
    }
    if (g_gate.up && g_cfg_gate_touch > 0) {
        float p[4]; if (!PlayerPos(p)) return;
        float dx = p[0] - g_gate.pos[0], dz = p[2] - g_gate.pos[2], dy = p[1] - g_gate.pos[1]; int in = dx * dx + dz * dz < (float)g_cfg_gate_radius * g_cfg_gate_radius && fabsf(dy) < 250.0f;
        if (!in) { g_gate.left = 1; g_gate.tIn = 0; return; }
        if (GateMenuOpen()) { g_gate.tIn = 0; return; }  // our menu already up: no second open; the stand timer restarts after it closes
        if (!g_gate.left || GateBossAlive() || GateNativeModal()) return;
        if (!g_gate.tIn) g_gate.tIn = now;
        if (now - g_gate.tIn >= (DWORD)g_cfg_gate_touch) { g_gate.tIn = 0; g_gate.left = 0; int r = GateUse(); Log("GATE: player stood on the return gate %d ms -> %d", g_cfg_gate_touch, r); }
    }
}
