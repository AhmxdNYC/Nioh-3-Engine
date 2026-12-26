// Nioh3ComboTrials.dll - Combo Trials: record a combo as a trial, play it back step by step, share it as a small text file.
//  - the current move: the Frames tool's player entry, handed over once per game frame; its row, name and weapon: common/move_names;
//  - the stance and the buttons as the game got them: in the character and its input object, found by byte pattern (ct_sites.h), read only;
//  - which button of the player makes which input: learned from the hand (the Input tool's controllers; keys are asked only while a trial is recorded or played
//    and the game is in front), so the strip shows the player's own buttons;
//  - a trial: ct_trial_calc.h; how a recording becomes one: ct_rec_calc.h; right, early, late or wrong: ct_play_calc.h; the strip: ct_draw.h; the page in the
//    mod menu: ct_pages.h; the files: ct_files.h.
// What it changes in the game: after a mistake the player and the enemies near him are put back to where the try began (ct_back.h, ct_foe.h), full again (ct_back.h),
// and one request is added to the game's own pause counter for a moment (ct_freeze.h). Each can be turned off.
// It writes its own Nioh3ComboTrials.ini and its own "trials" folder, nothing else. Not online and not in co-op.
// Off ([Mods] ComboTrials = 0): no thread, no window, no layer, nobody's service held. On and nothing going on: one thread that watches the key, the ini and the
// page; nothing runs per game frame. Any tool can be missing: the log and the message say what does not work then.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <intrin.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <initializer_list>
#include "../common/gamerva.h"
#include "../shared/hookchain.h"  // mod_base.h's hook helpers and the ghost (ct_ghost.h) need it
#define N3_LOG_NAME "Nioh3ComboTrials"
#include "../common/mod_base.h"
#include "../common/addr_ahead.h"
#include "../common/own_ini.h"
#include "../common/session_hold.h"
#include "../common/frame_probe.h"
#include "../common/game_menu.h"
#include "../common/input_link.h"
#include "../common/overlay_wnd.h"
#include "../common/pad_family.h"
#include "../common/pad_list.h"
#include "../shared/key_names.h"
#include "../shared/livegate.h"
#include "../shared/pattern_skip.h"
#include "../shared/abi/frames_abi.h"
#include "../shared/abi/menustate_abi.h"
#include "../shared/abi/overlay_abi.h"
#include "../shared/abi/trips_abi.h"
#include "../shared/start_line.h"
#include "../shared/n3abort.h"
#include "../common/move_names/an_read.h"
#include "ct_sites.h"
#include "ct_draw.h"
#include "ct_sound_calc.h"
#include "ct_pages.h"
#include "ct_freeze.h"
#include "../common/pic_layer.h"
#include "../common/overlay_place.h"
#include "../shared/abi/hudparts_abi.h"
static const N3HudField k_hud[] = {  // the menu's HUD layout; the same keys and limits as in manifest.ini
    {"Size", "Size", N3HUD_NUMBER, 16, 36, 22, nullptr}, {"Left-right", "X", N3HUD_PLACE, 0, 950, 20, nullptr}, {"Up-down", "Y", N3HUD_PLACE, 0, 950, 330, nullptr}, {"Opacity", "Opacity", N3HUD_PERCENT, 20, 100, 100, nullptr}};
#ifndef CT_TEST_BACK  // in the test the player and his items are its own
#include "../common/player_put.h"
#include "../common/item_counts.h"
#endif
#ifndef CT_TEST_BODY  // in the test the list of characters and what is done with it are its own
#include "../common/game_readers.h"
#include "../common/boss_spawn.h"
#endif
#include "../common/weapon_hand.h"
#ifndef CT_TEST_TONE  // the test takes the sounds itself: nobody hears it run
#include "../common/tone_out.h"
#endif

namespace {

constexpr char kMod[] = "ComboTrials", kSec[] = "ComboTrials";
constexpr wchar_t kWndClass[] = L"Nioh3ComboTrials";
constexpr ULONGLONG kSavedMs = 5000;  // how long the saved trial stays on screen
const Nioh3CoreApi* g_core;

enum { kIdle, kRec, kPlay, kLook };   // kLook = the page is open: only which weapon is in hand
// ---- shared by the game thread (the feed) and the mod's own thread ----
SRWLOCK g_lock = SRWLOCK_INIT;      // g_rec, g_play, g_trial, g_cheer, g_map
CtRec g_rec;
CtPlay g_play; CtTrial g_trial; CtCheer g_cheer;
CtMap g_map[2];                     // which button makes which input: [0] controller, [1] keys and mouse
volatile LONG g_dev, g_mapNew;      // the one the player uses / something was learned
volatile LONG g_praise;             // the setting "Cheer me on"
volatile LONG g_mode;               // changes only while the feed is off
volatile long g_run;                // the feed's gate
HANDLE g_wake;                      // a mistake or a sound: the mod's thread acts at once
volatile LONG g_sound;              // CTT_* | the step << 8: the newest sound to play
volatile LONGLONG g_failQpc;        // when
volatile LONG g_ver;                // the strip has something new to show
volatile LONG g_menu;               // the mod menu is open: buttons are for the menu
volatile LONG g_over;               // CTE_* or CTR_FULL's 9: the feed says the recording is over
volatile LONG g_missed;             // the combo's first press was not seen: said once
volatile LONG g_player;             // volatile, as g_fedAt: their order counts (Feed)
volatile LONG g_weapon = -1;
volatile LONG g_hand = -1;          // the weapon in hand, also before the first attack (common/weapon_hand.h); -1 = not known
double g_shiftT;                    // when Shift went down last (it is part of the key that ends a recording); under g_lock
volatile ULONGLONG g_fedAt;         // the last feed
AoOffs g_offs; CtInputOffs g_io; CtCauseOffs g_co; uint32_t g_stanceOff; volatile LONG g_offsOk;  // written once, before g_offsOk
constexpr LONG kFull = 9;

// ---- the game thread's own ----
struct Move { uint32_t act = AO_ACT_NONE, word = AO_ACT_NONE, row = AO_ACT_NONE; double t0 = -2.0; int read = 0, tries = 0, w = -1, own = 0, rowStance = -1; bool told = false; };
Move g_mv;
AoCtx g_ctx;
AoTables g_tabs;
CtIn g_in; CtAct g_act; CtTurn g_turn; bool g_inFresh;
bool g_keptFrom; double g_handT; uint16_t g_handCode; int g_handN;   // the last button that went down, and how many did within CT_LEARN_MS
CtVotes g_votes; int g_stMap[3]; bool g_stOk;

__attribute__((noinline)) int ReadStance(uint64_t ctrl) {
    __try { return *(const volatile int32_t*)(ctrl + g_stanceOff); } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
#include "ct_back.h"
__attribute__((noinline)) int ReadCause(uint64_t ctrl, uint8_t v[3]) {  // the inputs the game took for the current move, 0 = none or not known
    int n = 0;
    if (!g_co.row) return 0;
    __try {
        const uint64_t row = *(const volatile uint64_t*)(ctrl + g_co.row);
        if (!row) return 0;
        for (uint32_t at : g_co.in) { const uint16_t id = *(const volatile uint16_t*)(row + at); if (id < 0xFF) v[n++] = (uint8_t)id; }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return n;
}
__attribute__((noinline)) int RowStance(uintptr_t row) {
    __try { return *(const volatile uint8_t*)(row + CT_ROW_STANCE); } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
__attribute__((noinline)) void CountStances(const AoTable* t) {
    __try {
        for (uintptr_t r = t->s; r <= t->e; r += AO_ROW)
            CtVote(&g_votes, *(const volatile uint8_t*)(r + CT_ROW_STANCE), CtLabelStance(AoLabelIn(k_ao_weapons[t->w].lab, k_ao_weapons[t->w].n, *(const volatile uint16_t*)(r + g_offs.id))));
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
void FindWeapon(uintptr_t row) {
    const AoTable* fresh;
    g_mv.w = AoWeaponOfRow(&g_tabs, row, &g_mv.own, &fresh);
    if (!g_mv.own && g_hand >= 0) g_mv.w = g_hand;  // a move all weapons share
    if (g_mv.w != g_weapon) { g_weapon = g_mv.w; g_ctp.weapon = g_mv.w; InterlockedIncrement(&g_ver); Log("weapon in hand: %s", g_mv.w >= 0 ? AoWeaponName(g_mv.w) : "not known"); }
    if (!fresh || fresh->w < 0) return;
    CountStances(fresh);
    g_stOk = CtVoted(&g_votes, g_stMap) != 0;
    static int lines;
    if (lines++ < 60)
        Log("%s: %llu moves. Stance numbers against the names of the moves (low / mid / high): 0 = %d / %d / %d, 1 = %d / %d / %d, 2 = %d / %d / %d: %s", AoWeaponName(fresh->w),
            (unsigned long long)((fresh->e - fresh->s) / AO_ROW + 1), g_votes.n[0][0], g_votes.n[0][1], g_votes.n[0][2], g_votes.n[1][0], g_votes.n[1][1], g_votes.n[1][2], g_votes.n[2][0], g_votes.n[2][1],
            g_votes.n[2][2], g_stOk ? "clear" : "not clear, the stance stays out of the trial");
}
int StanceOf(int live) { return live == CT_STANCE_NINJA ? CT_ST_NINJA : g_stOk && live >= 0 && live < 3 ? g_stMap[live] : CT_ST_NONE; }

struct Input { uint64_t held[4], pressed[4]; float stick, front; bool ok, dir; };
__attribute__((noinline)) void ReadInput(uint64_t ctrl, Input* o) {
    memset(o, 0, sizeof *o);
    __try {
        uint64_t in = *(const volatile uint64_t*)(ctrl + g_io.in1);
        if (!in) in = *(const volatile uint64_t*)(ctrl + g_io.in2);
        if (!in) return;
        for (int i = 0; i < 4; ++i) { o->held[i] = ((const volatile uint64_t*)(in + g_io.held))[i]; o->pressed[i] = ((const volatile uint64_t*)(in + g_io.pressed))[i]; }
        o->ok = true;
        if (!g_io.yaw) return;
        uint64_t to = *(const volatile uint64_t*)(ctrl + g_io.to1);
        if (!to) to = *(const volatile uint64_t*)(ctrl + g_io.to2);
        if (!to) return;
        o->stick = *(const volatile float*)(in + g_io.stick);
        o->front = *(const volatile float*)(to + g_io.yaw) + *(const volatile float*)(ctrl + g_io.more);
        o->dir = true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { o->ok = o->dir = false; }
}
void Learn(double now) {  // one button went down just now, and these inputs did: they belong together
    if (g_handN != 1 || now - g_handT > CT_LEARN_MS) return;
    const int dev = g_handCode & CT_KEY ? 1 : 0;
    for (int id = 0; id < 256; ++id) {
        if (!CtBit(g_act.cur, id) || g_act.t[id] != now || CtWalks(id)) continue;
        InterlockedExchange(&g_mapNew, 1);  // SaveMap writes only what has changed
        if (!CtLearn(&g_map[dev], id, g_handCode)) continue;
        static int lines;
        char t[24]; CtButtonName(g_handCode, t, sizeof t);
        if (lines++ < 400) Log("input %d of the game is %s%s", id, t, CtActs(id) ? "" : " (not one of those that make moves)");
    }
}
volatile LONG g_handMenu;            // a button that opens a menu is down
bool Hand(uint16_t* pad, uint32_t key[8], int* lx, int* ly) {  // any thread. true = the game is in front (keys count)
    static thread_local SmPadPoll pads;
    uint16_t b; uint8_t lt, rt;
    N3PadRead(&pads, N3IN_PAD_SHARED);
    SmPadOr(&pads, &b, &lt, &rt);
    *pad = CtPadMask(b, lt, rt);
    bool menu = (b & 0x30) != 0;  // Start, Back
    *lx = *ly = 0;
    for (int i = 0; i < 4; ++i) if (pads.ok[i]) {
        int16_t x, y;
        memcpy(&x, pads.st[i] + 8, 2); memcpy(&y, pads.st[i] + 10, 2);  // XINPUT_STATE: the left stick
        if (abs(x) + abs(y) > abs(*lx) + abs(*ly)) { *lx = x; *ly = y; }
    }
    memset(key, 0, 32);
    DWORD pid = 0;
    const HWND front = GetForegroundWindow();
    const bool ours = front && GetWindowThreadProcessId(front, &pid) && pid == GetCurrentProcessId();
    menu |= ours && GetAsyncKeyState(VK_ESCAPE) < 0;
    g_handMenu = menu;
    if (!ours) return false;
    for (int vk = 1; vk < 0xFF; ++vk) if (CtKeyUsed(vk) && GetAsyncKeyState(vk) < 0) key[vk >> 5] |= 1u << (vk & 31);
    return true;
}
int g_ctTurn;                        // CtTurnStep's answer
#include "ct_show.h"
#include "ct_ghost.h"
#include "ct_double.h"
void Failed(const char* what, double now);
void Say(const char* text);
#include "ct_one.h"
bool Buttons(uint64_t ctrl, double now) {
    uint32_t key[8];
    uint16_t pad, code = CT_NONE;
    int lx, ly;
    CtPress p;
    Input in;
    const bool front = Hand(&pad, key, &lx, &ly);
    bool hand = pad != 0;  // the player touches something
    for (int i = 0; i < 8; ++i) hand |= key[i] != 0;
    if (const int n = CtInStep(&g_in, pad, key, now, &code)) {
        g_handN = now - g_handT <= CT_LEARN_MS ? g_handN + n : n;
        g_handT = now; g_handCode = code;
        const LONG dev = code & CT_KEY ? 1 : 0;
        if (!g_inFresh && !g_menu && g_dev != dev) { g_dev = dev; InterlockedIncrement(&g_ver); }
    }
    ReadInput(ctrl, &in);
    if (!in.ok) return hand;
    if (abs(lx) + abs(ly) < 14000) {
        lx = ly = 0;
        if (front) { lx = (GetAsyncKeyState('D') < 0) - (GetAsyncKeyState('A') < 0); ly = (GetAsyncKeyState('W') < 0) - (GetAsyncKeyState('S') < 0); }
    }
    hand |= lx || ly;
    const int turn = g_ctTurn = CtTurnStep(&g_turn, lx || ly, atan2((double)lx, (double)ly), in.dir ? in.stick : 9);
    AcquireSRWLockExclusive(&g_lock);
    const double used = g_mode == kRec ? g_rec.lastPress : g_play.last;
    const int down = CtActStep(&g_act, in.held, in.pressed, now, used, CtShowRuns() || now - g_handT <= CT_LEARN_MS, &g_map[g_dev ? 1 : 0], &p);
    if (!g_inFresh && !g_menu) {
        Learn(now);
        if (in.dir) p.dir = CtDirOf(in.stick, in.front, turn);
        if (g_mode == kRec) CtRecHeld(&g_rec, &g_act, now);
        if (down && (g_handCode == (CT_KEY | 0xA0) || g_handCode == (CT_KEY | 0xA1)) && now - g_handT <= CT_LEARN_MS) g_shiftT = now;
        if (down) { if (g_mode == kRec) CtRecPress(&g_rec, &p); else if (!CtBkMuted()) { if (!CtShowOn() && (g_play.phase == CTP_READY || g_play.phase == CTP_DONE)) CtBkPress(now); if (CtPlayPress(&g_play, &p)) { InterlockedIncrement(&g_ver); if (g_play.phase == CTP_FAIL) Failed("the press", now); } } }
    }
    ReleaseSRWLockExclusive(&g_lock);
    static int lines, turnWas;
    if (turn != turnWas) { turnWas = turn; Log("the game's angles grow %s (hand against game: %d with, %d against)", turn > 0 ? "clockwise" : turn < 0 ? "the other way round" : "?", g_turn.votes[0], g_turn.votes[1]); }
    if (down && !g_inFresh && !g_menu && lines++ < 4000) {
        char t[120]; int k = 0;
        for (int i = 0; i < p.nin; ++i) k += snprintf(t + k, sizeof t - k, " %d", p.in[i]);
        for (int i = 0; i < p.nheld; ++i) k += snprintf(t + k, sizeof t - k, "%s%d", i ? " " : " with ", p.held[i]);
        Log("%.0f press%s, stick %s", now, t, k_ct_dir[p.dir]);
    }
    g_inFresh = false;  // held since before it began: no press
    return hand;
}
void Name(const FmSlot& p, Move& m, char name[AO_NAME], CtMove* c, int* live) {
    memset(c, 0, sizeof *c);
    const int kind = AoNameMoveCtx(&g_ctx, m.act, m.word, m.row, m.w, m.own, m.t0, name, AO_NAME);
    *live = ReadStance(p.ctrl);
    c->act = m.act; c->skill = AoSkill(m.word) ? m.word & 0xFFFF : 0; c->row = AoIdOf(m.act, m.row); c->weapon = m.w; c->kind = kind; c->name = name; c->t0 = m.t0;
    c->stance = StanceOf(*live);
    if (CtRank(c) >= CT_RANK_BASIC) AoNoteListed(&g_ctx, kind, m.act, m.row != AO_ACT_NONE ? m.row : m.act, m.w, m.t0, name);
}
double g_qpcMs;
double QpcMs() { LARGE_INTEGER q; QueryPerformanceCounter(&q); return (double)q.QuadPart * g_qpcMs; }
void PlayLog(const char* what, double now) {  // g_play as it is; g_lock held
    static int lines;
    if (lines++ > 4000) return;
    const CtPlay& y = g_play;
    if (y.phase == CTP_FAIL) Log("%.0f %s -> step %d of %d: %s, %d ms; the trial wants %d ms after the step before", now, what, y.step + 1, y.t->n, k_ct_verdict[y.verdict], y.ms, y.t->s[y.step].wait);
    else Log("%.0f %s -> %s, next is step %d of %d", now, what, y.phase == CTP_DONE ? "the whole trial is done" : "right", y.step + 1, y.t->n);
}
void Failed(const char* what, double now) {  // g_lock held. The game's thread: from here to the standstill it is one wake-up of the mod's thread
    if (CtShowOn()) { PlayLog(what, now); return; }  // nobody's mistake
    LARGE_INTEGER q; QueryPerformanceCounter(&q); g_failQpc = q.QuadPart;
    g_sound = CTT_FAIL;
    if (!g_one.want || g_one.odd) {  // "Full": back at once
        g_bk.seen = false; g_bk.waitT = -1; g_bk.beat = 0; InterlockedExchange(&g_bk.full, 1);
        if (g_bk.gate && !g_menu) InterlockedOr(&g_bk.want, g_bk.on);
    }
    if (g_wake) SetEvent(g_wake);
    PlayLog(what, now);
}
void Finished(double now) {  // g_lock held. The last step makes itself and did not come this time: the trial is done all the same
    PlayLog("the last step, which needs no button, did not come", now);
    if (CtShowOn()) return;
    g_sound = CTT_CLEAR;
    if (g_wake) SetEvent(g_wake);
    if (g_praise) CtCheerStep(&g_cheer, &g_play, now);
}
void Judge(const FmSlot& p, Move& m) {
    char name[AO_NAME], what[AO_NAME + 60];
    CtMove c; int live;
    Name(p, m, name, &c, &live);
    AcquireSRWLockExclusive(&g_lock);
    const double wait = g_play.hasP ? c.t0 - g_play.p.t : -1;
    const int phase = g_play.phase;
    if (CtPlayMove(&g_play, &c) && g_play.phase != CTP_READY) {
        const bool shown = CtShowOn();
        if (!shown && (phase == CTP_READY || phase == CTP_DONE)) CtBkBegin(c.t0);
        if (!shown && g_play.phase == CTP_DONE) CtBkDone();
        snprintf(what, sizeof what, "0x%X '%s', %.0f ms after the press", c.act, name, wait);
        if (g_play.phase == CTP_FAIL) Failed(what, c.t0); else PlayLog(what, c.t0);
        if (g_play.phase != CTP_FAIL) { g_sound = g_play.phase == CTP_DONE && !shown ? CTT_CLEAR : CTT_STEP | g_play.step << 8; if (g_wake) SetEvent(g_wake); }
        if (g_play.phase != CTP_FAIL && g_praise && !shown) CtCheerStep(&g_cheer, &g_play, c.t0);
        InterlockedIncrement(&g_ver);
    } else {
        static int lines;
        if (g_play.phase == CTP_READY) InterlockedIncrement(&g_ver);  // the hint under the list
        if (!CtShowOn() && g_play.phase == CTP_READY && CtRank(&c) >= CT_RANK_BASIC && CtBkLate(c.t0, g_play.p.t)) { ++g_bk.again; InterlockedOr(&g_bk.want, g_bk.on & CTBK_MOVE); Log("%.0f 0x%X '%s' is still the button of the mistake: back once more", c.t0, c.act, name); }
        if (lines++ < 4000) Log("%.0f 0x%X '%s' stance %d, %.0f ms after the press -> not counted (%s, step %d)", c.t0, c.act, name, live, wait, phase == CTP_READY ? "waits for the first move" : phase == CTP_RUN ? "in the trial" : phase == CTP_DONE ? "done" : "after a mistake", g_play.step + 1);
    }
    ReleaseSRWLockExclusive(&g_lock);
}
void Record(const FmSlot& p, Move& m) {
    char name[AO_NAME];
    CtMove c; int live;
    Name(p, m, name, &c, &live);
    c.ncmd = ReadCause(p.ctrl, c.cmd);
    AcquireSRWLockExclusive(&g_lock);
    const int waiting = g_rec.nq, r = CtRecMove(&g_rec, &c);
    const int n = g_rec.t.n;
    CtStep s = {};
    if (n) s = g_rec.t.s[n - 1];
    ReleaseSRWLockExclusive(&g_lock);
    static int lines;
    char what[160];
    if (r == CTR_STEP) snprintf(what, sizeof what, s.press.nin ? "step %d, %d ms after the press (%s)" : "step %d, no press", n, s.delay, s.press.word ? k_ct_word[s.press.word] : "no word for the button");
    else snprintf(what, sizeof what, r == CTR_MORE ? "step %d goes on" : r == CTR_FULL ? "no room, %d steps" : r == CTR_MISSED ? "the start was missed: its press was not seen" : "no step", n);
    if (lines++ < 4000) Log("%.0f move 0x%X skill 0x%X %s '%s' stance %d row %d -> %s", m.t0, m.act, m.word, AoWeaponName(m.w), name, live, m.rowStance, what);
    if (r == CTR_STEP) {  // is what the game says it took the button of the step? Not looked at in the real game yet
        static int more; int same = 0;
        for (int i = 0; i < c.ncmd; ++i) same |= CtHasId(s.press.in, s.press.nin, c.cmd[i]);
        if (more++ < 1000) Log("  the game took input %d %d %d for it (-1 = none), the step has %d: %s; %d presses waited", c.ncmd > 0 ? c.cmd[0] : -1, c.ncmd > 1 ? c.cmd[1] : -1, c.ncmd > 2 ? c.cmd[2] : -1, s.press.nin ? s.press.in[0] : -1, !c.ncmd ? "not known" : same ? "the same" : "ANOTHER", waiting);
    }
    if (r == CTR_MISSED) InterlockedExchange(&g_missed, 1);
    if (r == CTR_FULL) g_over = kFull;
    if (r != CTR_IGNORED) InterlockedIncrement(&g_ver);
}
void Feed(void* ctx, double) {  // Frames tool: game thread, once per game frame, its lock held
    const auto* fr = static_cast<const N3FramesApi*>(ctx);
    const FmSlot& p = static_cast<const FmSlot*>(fr->fp)[N3FR_PLAYER];
    const double now = *fr->gms;
    g_player = p.valid != 0;  // before g_fedAt: Watch takes "fed, and no player" for "the player is gone"
    g_fedAt = GetTickCount64();
    if (!g_offsOk || g_over) return;
    const LONG mode = g_mode;
    if (g_menu && mode != kLook) {  // the time in the mod menu does not count, and a trial starts over
        AcquireSRWLockExclusive(&g_lock);
        if (mode == kRec) g_rec.began = g_rec.lastT = now;
        else if (g_play.phase == CTP_RUN) { g_cheer.now = nullptr; CtPlayAgain(&g_play, now, 1); InterlockedIncrement(&g_ver); }
        ReleaseSRWLockExclusive(&g_lock);
    }
    const bool hand = p.valid && mode != kLook && Buttons(p.ctrl, now);
    if (p.valid && p.run.act != AO_ACT_NONE) {
        Move& m = g_mv;
        if (p.run.act != m.act || p.run.t0 != m.t0) { const int w = m.w; m = Move(); m.act = p.run.act; m.t0 = p.run.t0; m.w = w; }
        if (!m.read && m.tries < 3) {
            uintptr_t row = 0;
            ++m.tries;
            if ((m.read = AoReadRow(&g_offs, p.ctrl, m.act, &m.word, &m.row, &row)) != 0) { FindWeapon(row); m.rowStance = RowStance(row); }
        }
        AoRunNote(&g_ctx, m.act, m.t0, m.row, m.w, m.own, p.run.hits);
        if (!m.told && (m.read || m.tries >= 3)) { m.told = true; if (mode == kPlay) { if (g_csh.stage != CSH_GHOST) Judge(p, m); } else if (mode == kRec && m.t0 >= g_rec.began) Record(p, m); }  // what began before the recording only tells the weapon
    }
    if (mode == kLook) return;
    if (mode == kPlay && p.valid) OneFeed(p.ctrl, now);
    AcquireSRWLockExclusive(&g_lock);
    if (mode == kPlay && g_csh.stage != CSH_GHOST && g_one.o.state != CTO1_HELD && CtPlayTime(&g_play, now)) { if (g_play.phase == CTP_FAIL) Failed("nothing came", now); else if (g_play.phase == CTP_DONE) Finished(now); InterlockedIncrement(&g_ver); }
    if (mode == kPlay && CtCheerTime(&g_cheer, &g_play, now)) InterlockedIncrement(&g_ver);
    const int over = mode == kRec ? CtRecOver(&g_rec, now) : CTE_NO;
    ReleaseSRWLockExclusive(&g_lock);
    if (over) g_over = over;
    if (mode == kRec) { if (!g_keptFrom || (!g_rec.t.n && !g_rec.hasP && CgKept() > 8000)) g_keptFrom = CgKeepFrom(now); }  // again until it has begun: right after a game start its places are still being looked for. His poses, for the ghost; not the time before the combo
    if (p.valid && p.run.act != AO_ACT_NONE) CgActNow(p.run.act, p.run.t0);
    CgStep();
    if (mode == kPlay && CtShowOn()) { if (p.valid) CtShowStep(p.ctrl, hand, now); else CtShowStop(CSE_OTHER); }
}

bool CtBkFailed() { return g_play.phase == CTP_FAIL; }
void CtBkAgain() {  // the game's thread, no lock held: he is back, or cannot be; step 1 may be done now
    AcquireSRWLockExclusive(&g_lock);
    if (g_play.phase == CTP_FAIL) {
        CtPlayAgain(&g_play, g_ctGms ? *g_ctGms : 0, g_bk.seen);
        const int is = StanceOf(CtBkStance(g_bk.pl)), want = g_play.t->s[0].stance;
        if (is != want && is != CT_ST_NONE && want != CT_ST_NONE && (is == CT_ST_NINJA || want == CT_ST_NINJA)) g_play.other = is + 2;  // the styles are his to change: the line under the list says it
    }
    ReleaseSRWLockExclusive(&g_lock);
    InterlockedIncrement(&g_ver);
}

// ---- everything below: the mod's own thread only ----
struct {
    char ini[MAX_PATH], dir[MAX_PATH];
    ULONGLONG stamp;
    int v[CTS_N];
} g_set;
N3Ovp g_place = {&k_ct_place};
constexpr const char* kLearned[2] = {"Pad", "Keys"};

ULONGLONG IniStamp() {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExA(g_set.ini, GetFileExInfoStandard, &d)) return 0;
    return ((ULONGLONG)d.ftLastWriteTime.dwHighDateTime << 32) | d.ftLastWriteTime.dwLowDateTime;
}
void LoadIni() {
    g_set.stamp = IniStamp();
    for (int i = 0; i < CTS_N; ++i) g_set.v[i] = CtSetting(i, (int)GetPrivateProfileIntA(kSec, k_ct_spec[i].key, k_ct_spec[i].def, g_set.ini));
    N3OvpLoad(&g_place, g_set.ini);
    g_praise = g_set.v[CTS_CHEER];
    InterlockedIncrement(&g_ver);
}
void LoadMap() {  // [Learned]: which button makes which input, from earlier sessions
    static char t[4096];
    AcquireSRWLockExclusive(&g_lock);
    for (int d = 0; d < 2; ++d) { GetPrivateProfileStringA("Learned", kLearned[d], "", t, sizeof t, g_set.ini); CtMapRead(&g_map[d], t); }
    ReleaseSRWLockExclusive(&g_lock);
}
void SaveMap() {
    static char t[4096], was[4096];
    if (!InterlockedExchange(&g_mapNew, 0)) return;
    for (int d = 0; d < 2; ++d) {
        AcquireSRWLockShared(&g_lock); CtMapWrite(&g_map[d], t, sizeof t); ReleaseSRWLockShared(&g_lock);
        GetPrivateProfileStringA("Learned", kLearned[d], "", was, sizeof was, g_set.ini);
        if (*t && strcmp(t, was)) WritePrivateProfileStringA("Learned", kLearned[d], t, g_set.ini);
    }
    g_set.stamp = IniStamp();
}
void RecordRow(int on) {  // [ComboTrials] Record in the ini shows what really happens; setting it to 1 there starts a recording
    if (g_set.v[CTS_RECORD] == on) return;
    g_set.v[CTS_RECORD] = on;
    if (!WritePrivateProfileStringA(kSec, k_ct_spec[CTS_RECORD].key, on ? "1" : "0", g_set.ini)) Log("could not save it in %s (error %lu)", g_set.ini, GetLastError());
    g_set.stamp = IniStamp();
}

struct {
    int mode;                  // kIdle, kRec, kPlay, kLook
    bool saved;                // the trial just recorded is still on screen
    int tries;                 // mistakes dealt with
    ULONGLONG failAt, listAt, usedAt, backAt, handAt, savesAt;
    CtIn hand; bool handFresh;
    const N3FramesApi* fr;
    int feed, style;
    ULONGLONG onAt, boundAt, siteAt, siteFirst, savedAt;
    bool siteOff, noFrames;
    N3PicLayer pic;
    CtView view;
    CtScroll scroll; CtTrial shown; CtMap map;  // the list's place; what the strip was measured for
    CtLook look;
    N3Tone tone; bool toneNo;
    LONG ver;
    int freeX, freeW, freeH, freeS; ULONGLONG freeAt;  // the free place, and for which picture it was looked for
} g;
N3Key g_hotkey;  // Shift + K ([Hotkey] in manifest.ini); the Input tool reads it

// The tools this mod asks for, besides Input (input_link.h says that one). Said once each, and once more should it come later.
struct { const char *svc, *tool, *without; bool said; } g_tools[] = {
    {N3_FRAMES_SVC, "Frames", "no trial can be recorded or played", false},
    {N3_OVERLAY_SVC, "Menu", "the strip is shown in a window of its own and there are no short messages", false},
    {N3_MENUSTATE_SVC, "Menu", "the strip does not hide while a menu is open", false},
    {N3_GAMESTATE_SVC, "GameState", "a load does not end a recording or a trial by itself", false},
    {N3_TRIPS_SVC, "Trips", "a new try gives back only Ki, health, ninjutsu and soul cores", false}};
template <class T> const T* Get(const char* name) {
    const auto* t = static_cast<const T*>(N3SvcGet(g_core, name, 1));
    for (auto& n : g_tools) {
        if (strcmp(n.svc, name) || n.said == !t) continue;
        n.said = !t;
        if (t) Log("the '%s' service of the %s tool is there now", name, n.tool);
        else Log("the %s tool is missing or off (Mods\\Tools\\%s, service '%s'): %s", n.tool, n.tool, name, n.without);
    }
    return t;
}
const N3TripsApi* CtTrips() { const auto* t = Get<N3TripsApi>(N3_TRIPS_SVC); return t && N3_SVC_HAS(t, N3TripsApi, try_end) && t->try_begin && t->try_again && t->try_end ? t : nullptr; }
void Hold(const char* svc, bool on) { if (on) g_core->svc_acquire(svc, kMod); else g_core->svc_release(svc, kMod); }
void Say(const char* text) {  // a short line on the game picture
    const N3OverlayApi* ov = NIOH3_CORE_HAS_V4(g_core) ? Get<N3OverlayApi>(N3_OVERLAY_SVC) : nullptr;
    if (ov && ov->toast) ov->toast(text, RGB(0xFF, 0xD2, 0x7A), 4000);
    Log("%s", text);
}
void Bind() {  // tools load before the mods, so this is one round; a late one is found within a second
    const ULONGLONG now = GetTickCount64();
    if (g.boundAt && now - g.boundAt < 1000) return;
    g.boundAt = now;
    if (!NIOH3_CORE_HAS_V4(g_core)) { g.noFrames = true; return; }
    if (!g.pic.ov) g.pic.ov = Get<N3OverlayApi>(N3_OVERLAY_SVC);
    if (!g.pic.ms) g.pic.ms = Get<N3MenuStateApi>(N3_MENUSTATE_SVC);
    if (!g.pic.gs && (g.pic.gs = Get<N3GameStateApi>(N3_GAMESTATE_SVC)) != nullptr) Hold(N3_GAMESTATE_SVC, true);
    if (g.fr) return;
    const auto* f = Get<N3FramesApi>(N3_FRAMES_SVC);
    if (f && f->fp_stride == sizeof(FmSlot) && (g.feed = f->feed_add(61, Feed, (void*)f, &g_run, kMod)) != 0) {
        g.fr = f; g.noFrames = false; g_ctGms = f->gms;
        Hold(N3_FRAMES_SVC, true);
        f->need(kMod, N3FR_NEED_PLAYER);
    } else {
        if (f && !g.noFrames) Log("the Frames tool is of another version (or full): no trial can be recorded or played");
        g.noFrames = true;
    }
}
void TellPage() {  // the page says why nothing can be recorded or played
    if (g.siteOff) g_ctp.no = "Not possible on this game version";
    else if (g.noFrames && !g.fr) g_ctp.no = "Not possible: the Frames tool is missing";
    else if (g.fr && g_offsOk) g_ctp.no = nullptr;
}
void FindSites() {
    const ULONGLONG now = GetTickCount64();
    if (g_offsOk || g.siteOff || (g.siteAt && now - g.siteAt < 500)) return;
    g.siteAt = now;
    if (!g.siteFirst) g.siteFirst = now;
    int n[ANS_N];
    AoOffs o;
    if (AoFindOffsets(&o, n)) {
        GrPat p;
        const uint8_t* at = nullptr;
        const int k = GrParse(kCtStancePat, &p) ? GrScan(&p, &at) : -1;
        g_stanceOff = k == 1 ? CtStanceOff(at) : 0;
        g_ctStanceFn = g_stanceOff ? (uintptr_t)at : 0;  // the match is that whole function
        g_offs = o;
        const uint8_t* m[5]; int c[5];
        static const char* const pat[5] = {kCtInputPat, kCtPressPat, kCtHeldPat, kCtFrontPat, kCtStickPat};
        for (int i = 0; i < 5; ++i) { m[i] = nullptr; c[i] = GrParse(pat[i], &p) ? GrScan(&p, &m[i]) : -1; if (c[i] != 1) m[i] = nullptr; }
        if (!CtInputOffsOf(m[0], m[1], m[2], m[3], m[4], &g_io)) {
            g.siteOff = true;
            Log("the code that asks for the player's buttons was not found (%d / %d / %d matches): no trials on this game version", c[0], c[1], c[2]);
            PSkip_Off(kMod, "buttons", nullptr);
            return;
        }
        const uint8_t* a[2]; int d[2];
        for (int i = 0; i < 2; ++i) { a[i] = nullptr; d[i] = GrParse(i ? kCtAsksPat : kCtCausePat, &p) ? GrScan(&p, &a[i]) : -1; if (d[i] != 1) a[i] = nullptr; }
        if (CtCauseOffsOf(a[0], a[1], &g_co)) Log("which input made a move is at +0x%X, its inputs +0x%X, +0x%X, +0x%X (read out of the game's code)", g_co.row, g_co.in[0], g_co.in[1], g_co.in[2]);
        else Log("the code that keeps which input made a move was not found (%d / %d matches): the move's name and the time tell it", d[0], d[1]);
        InterlockedExchange(&g_offsOk, 1);
        Log("found after %llu ms", (unsigned long long)(GetTickCount64() - now));
        Log("the game's inputs are at +0x%X (down) and +0x%X (went down) of the character's +0x%X, else +0x%X%s", g_io.held, g_io.pressed, g_io.in1, g_io.in2, g_io.yaw ? "" : "; the stick's direction was not found, trials go without it");
        Log("the current move is at +0x%X, its row +0x%X, skill +0x%X, id +0x%X; the stance is at +0x%X (read out of the game's code)", o.act, o.row, o.skill, o.id, g_stanceOff);
        if (!g_stanceOff) { Log("the code that sets the stance was not found (%d matches): trials are recorded without it", k); PSkip_Off(kMod, "stance", nullptr); }
    } else if (now - g.siteFirst > 20000) {  // a recording is started in the game, long after its code is unpacked
        g.siteOff = true;
        Log("the code that names the current move was not found (%d / %d matches): no trials on this game version", n[ANS_SKILL], n[ANS_ROWID]);
        PSkip_Off(kMod, "current move", nullptr);
    }
}
void HandWeapon() {  // the weapon in hand, without waiting for an attack: the mod menu may even stop the game
    static AoTables tabs;
    const ULONGLONG now = GetTickCount64();
    if (!g_offsOk || (g.handAt && now - g.handAt < 200)) return;
    if (!g.handAt) AoTablesReset(&tabs);
    g.handAt = now;
    const int w = CtHandWeapon(&g_offs, &tabs);
    if (w < 0) return;
    g_ctp.weapon = w;  // the page forgets it whenever it is opened
    if (w == g_hand) return;
    g_hand = w;
    if (w != g_weapon) { g_weapon = w; g_ctp.weapon = w; InterlockedIncrement(&g_ver); Log("weapon in hand: %s", AoWeaponName(w)); }
}
int PadStyle() {  // the icons the mod menu shows; without it, those of the connected controller
    if (g.pic.ms && N3_SVC_HAS(g.pic.ms, N3MenuStateApi, button_style) && g.pic.ms->button_style) return g.pic.ms->button_style();
    struct Id { uint16_t vid, pid; } id[8];
    uint16_t vids[8];
    const int n = padlist::Connected(id, 8);
    for (int i = 0; i < n; ++i) vids[i] = id[i].vid;
    return pad_family::Effective(pad_family::kAuto, vids, n);
}

void KeyLabel(char* out, size_t n) {  // "Shift + K", "" = the key is off
    const int vk = N3KeyState(&g_hotkey) >> 8 & 0xFF;
    char k[24];
    *out = 0;
    if (vk) snprintf(out, n, "%s%s", g_set.v[CTS_SHIFT] ? "Shift + " : "", n3key::Label(vk, k, sizeof k));
}
void GameMenu() {  // while a menu of the game is open, or it is not known, nothing counts as used up
    N3GameState s = {};
    s.size = sizeof s;
    const uint32_t sure = N3GS_MENU | N3GS_CONTROL_OFF, busy = sure | N3GS_MENU_NOW | N3GS_CONTROL_NOW | N3GS_LOADING;
    const bool ok = g.pic.gs && g.pic.gs->get(&s) == 1 && (s.known & sure) == sure;
    g_bk.menuUp = !ok || s.on & busy;
    g_one.menu = ok && s.on & s.known & (N3GS_MENU | N3GS_MENU_NOW);
}
int BackSetting() { return (g_set.v[CTS_BACK] ? CTBK_MOVE : 0) | (g_set.v[CTS_FILL] ? CTBK_FILL : 0); }
// The player's save (trips_abi.h saves_hold): he is moved and filled up again in a trial, so the game saves before it, not while it is on, and once more after it.
// false = it cannot be protected, and why was told. No Trips tool, or one without this: as before.
bool Saves(bool on) {
    static bool had;
    const N3TripsApi* t = Get<N3TripsApi>(N3_TRIPS_SVC);
    if (!t || !N3_SVC_HAS(t, N3TripsApi, saves_hold) || !t->saves_hold) return true;
    if (!on) { if (had) t->saves_hold(CT_OWNER, 0); had = false; return true; }
    had = true;
    if (t->saves_hold(CT_OWNER, 1) != N3SAVES_NO) return true;
    char why[120] = "", m[200];
    if (t->last_refusal) t->last_refusal(why, sizeof why);
    snprintf(m, sizeof m, "Combo Trials: the trial does not start: %s", why[0] ? why : "your save cannot be protected");
    Say(m);
    t->saves_hold(CT_OWNER, 0); had = false;
    return false;
}
bool Start(int mode) {
    if (mode != kLook && N3OnlineRead() == 1) { Say("Combo Trials: not online and not in co-op"); if (g_set.v[CTS_RECORD]) RecordRow(0); return false; }
    if (mode == kPlay && BackSetting() && !Saves(true)) return false;
    if (g.saved) { N3PicHide(&g.pic); g.saved = false; }
    AcquireSRWLockExclusive(&g_lock);
    CtRecStart(&g_rec, 0); g_play.last = 0; g_cheer.now = nullptr; g_shiftT = -1e9;
    ReleaseSRWLockExclusive(&g_lock);
    g.scroll.have = 0; g.freeAt = 0;
    g_mv = Move(); AoCtxReset(&g_ctx); AoTablesReset(&g_tabs); memset(&g_in, 0, sizeof g_in); memset(&g_act, 0, sizeof g_act); g_turn.have = 0; g_handT = -1e9; g_inFresh = true;  // the feed is not running: g_run is 0
    memset(&g_votes, 0, sizeof g_votes); g_stOk = false;
    g.mode = mode; g_mode = mode; g.onAt = g.usedAt = GetTickCount64(); g.boundAt = 0; g.siteAt = g.siteFirst = 0; g.siteOff = false; g.noFrames = false; g.tries = 0;
    g.pic.layNo = false; g.pic.id = N3OV_LAYER_TRIALS; g.pic.cls = kWndClass; g.pic.log = Log;
    g_keptFrom = false; g_over = 0; g_missed = 0; g_fedAt = 0; g_player = 0; g_weapon = g_hand = -1; g.handAt = 0;
    if (mode == kRec) RecordRow(1);
    g_ctp.busy = mode == kRec ? 1 : mode == kPlay ? 2 : 0;
    Bind();
    if (mode != kLook) FindSites();  // before the first press: once a game this takes a moment, and what is pressed meanwhile would be missing
    if (mode != kLook) g.style = PadStyle();
    g_menu = g.pic.ms && g.pic.ms->menu_open && g.pic.ms->menu_open();
    if (g.fr) {
        AcquireSRWLockExclusive(&g_lock);
        CtRecStart(&g_rec, *g.fr->gms);
        if (mode == kPlay) CtPlayStart(&g_play, &g_trial, g_set.v[CTS_STRICT], *g.fr->gms);
        ReleaseSRWLockExclusive(&g_lock);
    } else if (mode == kPlay) { AcquireSRWLockExclusive(&g_lock); CtPlayStart(&g_play, &g_trial, g_set.v[CTS_STRICT], 0); ReleaseSRWLockExclusive(&g_lock); }
    g.backAt = 0; GameMenu();
    if (mode == kPlay) { CtBkOpen(g_core, BackSetting()); OneSet(g_set.v[CTS_MODE] != 0); }
    InterlockedExchange(&g_run, 1);
    InterlockedIncrement(&g_ver);
    if (mode == kRec) { CgFind(); Log("recording: started"); }
    g_sound = 0;
    if (mode == kPlay && g_set.v[CTS_SOUND]) N3ToneOpen(&g.tone);  // now, so that the first tick is on time
    if (mode == kPlay) Log("playing: %s (%s, %d steps), %s, %s, freeze %s", g_trial.title, AoWeaponName(g_trial.weapon), g_trial.n, g_one.want ? "one by one" : "full", g_set.v[CTS_STRICT] == CT_EASY ? "easy" : g_set.v[CTS_STRICT] == CT_STRICT ? "strict" : "normal", g_set.v[CTS_FREEZE] ? "on" : "off");
    return true;
}
void LetGo() {  // everything of the game and the other tools
    CtThawNow("over");
    CtShowOff();
    CgOff();
    CtBkClose();
    Saves(false);
    InterlockedExchange(&g_run, 0);
    if (g.fr) { g.fr->feed_remove(g.feed); g.fr->need(kMod, 0); Hold(N3_FRAMES_SVC, false); g.fr = nullptr; }
    OneOff();
    CtThawNow("over");  // the feed may have begun one meanwhile
}
void AllAway() {
    LetGo();
    N3ToneClose(&g.tone); g.toneNo = false;
    if (g.pic.gs) { Hold(N3_GAMESTATE_SVC, false); g.pic.gs = nullptr; }
    N3PicDrop(&g.pic);
    if (g.mode == kRec || g.mode == kPlay) SaveMap();
    g.mode = kIdle; g.saved = false; g_ctp.busy = 0;
}
// The recording is over: save what there is. why = for the log; says = a message instead of a trial (nothing is saved then).
void Finish(const char* why, const char* says) {
    static CtTrial t;
    int unused;
    if (g.mode != kRec) return;
    LetGo();
    SaveMap();
    AcquireSRWLockExclusive(&g_lock);
    const bool key = !strcmp(why, "the key") && g_set.v[CTS_SHIFT] && CtRecDropKey(&g_rec, g_shiftT);
    CtRecEnd(&g_rec, "");
    t = g_rec.t; unused = g_rec.unused + g_rec.nq;
    ReleaseSRWLockExclusive(&g_lock);
    if (key) Log("the last step was the Shift of the key that ends the recording: left out");
    g.mode = kIdle; g_ctp.busy = 0; g.listAt = 0;
    RecordRow(0);
    Log("recording: over (%s), %d steps, %d presses without a move of their own", why, t.n, unused);
    if (says || !t.n || t.weapon < 0) {
        Say(says ? says : !t.n ? "Combo Trials: nothing recorded" : "Combo Trials: the weapon is not known, nothing saved");
        AllAway();
        return;
    }
    char file[CT_FILE_NAME], bad[200], m[160];
    CtErr e = {};
    if (!CtStepsOk(&t, &e)) { snprintf(m, sizeof m, "Combo Trials: not saved, %s", e.why); Say(m); AllAway(); return; }
    if (!CtSave(g_set.dir, &t, file, bad, sizeof bad)) {
        Log("not saved: %s", bad);
        Say("Combo Trials: the trial could not be saved, the log says why");
        AllAway();
        return;
    }
    snprintf(m, sizeof m, "Saved: %s, %d step%s", t.title, t.n, t.n == 1 ? "" : "s");
    Log("%s (trials\\%s)", m, file);
    CgSave(g_set.dir, file, &t, t.s[0].press.t, t.s[t.n - 1].press.t + t.s[t.n - 1].delay + t.s[t.n - 1].hold + CT_SHOW_TAIL);
    memset(&g.view, 0, sizeof g.view);
    AcquireSRWLockShared(&g_lock); g.map = g_map[g_dev ? 1 : 0]; ReleaseSRWLockShared(&g_lock);
    g.shown = t;
    CtViewFrom(&g.view, &t, &g.map, t.n);
    snprintf(g.view.head, sizeof g.view.head, "%s", m);
    snprintf(g.view.sub, sizeof g.view.sub, "trials\\%s", file);
    g.scroll.have = 0;
    g.saved = true; g.savedAt = GetTickCount64();
    InterlockedIncrement(&g_ver);
}

void EndPlay(const char* why, const char* says) {
    if (g.mode != kPlay) return;
    LetGo();
    Log("playing: over (%s), %d times right, %d mistakes", why, g_play.done, g_play.tries);
    if (says) Say(says);
    AllAway();
}
void Play(const char* file) {
    static CtTrial t;
    CtErr e = {};
    char m[200];
    if (!CtLoad(g_set.dir, file, &t, &e)) {
        snprintf(m, sizeof m, "Combo Trials: %s does not work: %s", file, e.why);
        Say(m);
        return;
    }
    if (g.mode == kRec) Finish("a trial is played", nullptr);
    AllAway();
    AcquireSRWLockExclusive(&g_lock); g_trial = t; ReleaseSRWLockExclusive(&g_lock);
    Start(kPlay);
}
char g_shown[CT_FILE_NAME];
void Show(const char* file, bool self) {  // "Show me": the trial is played, and first the ghost does it, or (self, or there is no ghost yet) his own character
    Play(file);
    if (g.mode != kPlay) return;
    snprintf(g_shown, sizeof g_shown, "%s", file);
    CgFind();
    InterlockedExchange(&g_cd.no, 0); g_cd.enemyAt = 0; InterlockedExchange(&g_cd.sw, GetPrivateProfileIntA("Test", "SummonedGhost", 0, g_set.ini) == 1 && CdFind());  // not in the menu: only for our tests
    if (const char* no = CtShowBegin(g_core, g_set.v[CTS_STRICT], BackSetting(), !self && g_cg.found > 0 && CgLoad(g_set.dir, file, &g_trial))) Say(no);
    else if (g_cd.sw && g_csh.ghost && !g_cg.play.acts) Log("double: not used, this trial was recorded without its actions: the drawn ghost shows it");
}
void Shown() {  // what ends it from here; the buttons, a hit and the rest are seen by the game's thread
    char m[120];
    if (CtShowOn()) {
        const bool began = g_csh.stage != CSH_WAIT;
        if (began && (g_menu || g_bk.menuUp)) CtShowStop(CSE_MENU);
        else if (!N3PicGameWindow()) CtShowStop(CSE_FOCUS);
        else if (began && g_fedAt && GetTickCount64() - g_fedAt > CSH_FEED_MS) CtShowStop(CSE_STUCK);
        if (g_csh.stop && g_fedAt && GetTickCount64() - g_fedAt > 2000) { CtShowOff(); CshOver(CSE_STUCK); }
    }
    if (InterlockedExchange(&g_csh.made, 0) && g_cg.found > 0 && g_cg.rec.frames && !CgLoad(g_set.dir, g_shown, &g_trial)) CgSave(g_set.dir, g_shown, &g_trial, g_csh.t0, g_csh.t0 + g_csh.plan.end);  // from now on there is a ghost
    if (CtShowSay(m, sizeof m)) Say(m);
}
// After a mistake: stand still, show it, go on ("Full": only the way back). Whatever else happens also ends the standstill (Watch, LetGo, the guard in ct_freeze.h).
void Mistake() {
    AcquireSRWLockShared(&g_lock); const int phase = g_play.phase, tries = g_play.tries; const bool full = g_bk.full != 0; ReleaseSRWLockShared(&g_lock);
    const ULONGLONG now = GetTickCount64();
    if (phase != CTP_FAIL) { CtThawNow("nothing to show", false); g.backAt = 0; return; }
    if (tries != g.tries) g.backAt = 0;  // a new mistake already
    if (g.backAt) {  // the game's thread puts him back and starts the trial over; should it not come to that, the trial starts over all the same
        const ULONGLONG beat = (ULONGLONG)g_bk.beat;  // "Full" may wait for a safe moment
        if (!(full && g_menu) && now - (beat > g.backAt ? beat : g.backAt) < 500) return;
        InterlockedExchange(&g_bk.want, 0); g.backAt = 0;
        Log("not put back to the start: %s", full && g_menu ? "the menu is open" : "the game's frames do not come");
        CtBkAgain();
        InterlockedExchange(&g_bk.full, 0);
        return;
    }
    if (full) {  // the feed has asked for the way back already
        g.tries = tries;
        if (g_bk.on && !g_menu) g.backAt = now; else { InterlockedExchange(&g_bk.want, 0); CtBkAgain(); InterlockedExchange(&g_bk.full, 0); }
        return;
    }
    if (tries != g.tries) {
        g.tries = tries; g.failAt = now; g.handFresh = true;
        if (InterlockedExchange(&g_one.quick, 0) || !g_set.v[CTS_FREEZE]) g.failAt = 0;
        else if (const char* why = CtFreeze()) { Log("no freeze: %s", why); g.failAt = 0; }
        else Log("the game stands still, %.1f ms after the mistake was seen", QpcMs() - (double)g_failQpc * g_qpcMs);
    }
    uint32_t key[8]; uint16_t pad, code; int lx, ly;
    Hand(&pad, key, &lx, &ly);
    if (g.handFresh) { memset(&g.hand, 0, sizeof g.hand); CtInStep(&g.hand, pad, key, 0, &code); g.handFresh = false; pad = g.hand.pad; }
    const bool pressed = CtInStep(&g.hand, pad, key, 0, &code) != 0;
    if (g.failAt && !g_menu && now - g.failAt < CT_FREEZE_MS && !(pressed && now - g.failAt > CT_LOOK_MS)) return;
    CtThawNow(g_menu ? "the menu is open" : pressed ? "a button" : "seen");
    g_bk.seen = g.failAt != 0;
    if (g_bk.on && !g_menu) { g.backAt = now; InterlockedOr(&g_bk.want, g_bk.on); } else CtBkAgain();
}

void Sound() {
    const LONG s = InterlockedExchange(&g_sound, 0);
    static int16_t px[CT_SND_MAX];
    if (!s || g.mode != kPlay || !g_set.v[CTS_SOUND] || !N3PicGameWindow()) return;  // silent while another window is in front
    if (N3TonePlay(&g.tone, px, CtSound(s & 0xFF, s >> 8, g_trial.n, g_set.v[CTS_VOLUME], px))) return;
    if (!g.toneNo) Log("no sound: Windows has no device for it");
    g.toneNo = true;
}
int FreeX(const CtLook& k, int x, int y, int W, int H) {  // at its usual place: beside the Input Display and the other panels. It moves only when something covers it
    const N3OverlayApi* ov = g.pic.ov;
    const bool usual = N3OvpGet(&g_place, N3OVP_X) == k_ct_place.v[N3OVP_X].def && N3OvpGet(&g_place, N3OVP_Y) == k_ct_place.v[N3OVP_Y].def;
    if (!usual || !N3_SVC_HAS(ov, N3OverlayApi, panel_at) || !ov->panel_at || !ov->layer_live()) { g.freeAt = 0; return x; }
    const ULONGLONG now = GetTickCount64();
    if (g.freeAt && now - g.freeAt < 250 && g.freeW == W && g.freeH == H && g.freeS == k.w) return g.freeX;
    CtRect r[16]; int n = 0, q[6];
    for (int i = 0, is; n < 16 && (is = ov->panel_at(i, q)) >= 0; ++i)
        if (is && i != N3OV_LAYER_TRIALS && q[4] > 0 && q[5] > 0) r[n++] = CtRect{q[0] * W / q[4], q[1] * H / q[5], q[2] * W / q[4], q[3] * H / q[5]};
    const int gap = k.text;
    CtRect at = {g.freeX, y, k.w, k.h};
    if (!g.freeAt || g.freeW != W || g.freeH != H || g.freeX + k.w > W || CtHit(&at, r, n) >= 0) { at.x = x; g.freeX = CtFreeX(at, r, n, W, gap); }
    g.freeAt = now; g.freeW = W; g.freeH = H; g.freeS = k.w;
    return g.freeX;
}
void Paint(uint32_t* px, int, int, void* ctx) { CtRender(px, static_cast<const CtLook*>(ctx), &g.view, g.style); }
void Draw() {
    const HWND game = N3PicGameWindow();
    if (!game) { N3PicHide(&g.pic); return; }
    const LONG ver = g_ver;
    const double now = QpcMs();
    bool paint = ver != g.ver || !N3PicUp(&g.pic);
    if (g.mode == kPlay || g.mode == kRec) {
        AcquireSRWLockShared(&g_lock); const int n = g.mode == kPlay ? g_trial.n : g_rec.t.n, at = g.mode == kPlay ? CtPlayRow(&g_play) : n; ReleaseSRWLockShared(&g_lock);
        paint |= CtScrollStep(&g.scroll, CtScrollTo(at, n, CT_ROWS), now) != 0;
    }
    if (paint && (g.mode == kPlay || g.mode == kRec)) {
        AcquireSRWLockShared(&g_lock);
        g.map = g_map[g_dev ? 1 : 0];
        if (g.mode == kPlay) { g.shown = g_trial; CtViewPlay(&g.view, &g_play, &g.map, g_weapon, g_play.phase == CTP_FAIL ? nullptr : g_cheer.now, g.scroll.pos); snprintf(g.view.mode, sizeof g.view.mode, "%s", g_one.want ? "One by one" : "Full"); if (CtShowOn()) CtShowView(&g.view); else CtOneView(&g.view, &g_one.o, &g_play, &g.map, GetTickCount64()); }
        else { g.shown = g_rec.t; memset(&g.view, 0, sizeof g.view); CtViewFrom(&g.view, &g.shown, &g.map, g.scroll.pos); }
        ReleaseSRWLockShared(&g_lock);
    }
    if (paint && g.mode == kRec) {
        char k[48];
        KeyLabel(k, sizeof k);
        g.view.rec = 1;
        snprintf(g.view.head, sizeof g.view.head, "Recording%s%s", g_weapon >= 0 ? " - " : "", AoWeaponName(g_weapon));
        snprintf(g.view.sub, sizeof g.view.sub, !g.view.n ? "Do your combo now" : *k ? "%s, or 4 seconds of rest, saves it" : "%s4 seconds of rest saves it", k);
    }
    g.ver = ver;
    RECT c;
    GetClientRect(game, &c);
    CtLook k = CtLookFor(BnGeom(c.right, c.bottom, 0, 0).fontPx, N3OvpGet(&g_place, N3OVP_SIZE), g.view.n);
    if (paint || k.text != g.look.text || k.h != g.look.h) { paint = true; CtMeasure(&k, &g.shown, &g.map, &g.view); g.look = k; } else k = g.look;
    int x, y;
    CtPlace(c.right, c.bottom, N3OvpGet(&g_place, N3OVP_X), N3OvpGet(&g_place, N3OVP_Y), &k, &x, &y);
    x = FreeX(k, x, y, c.right, c.bottom);
    g.pic.see = N3OvpGet(&g_place, N3OVP_OPACITY);
    N3PicShow(&g.pic, game, x, y, k.w, k.h, paint, Paint, &k);
}
void Stop(const char* why, const char* says) { if (g.mode == kRec) Finish(why, says); else if (g.mode == kPlay) EndPlay(why, says); else AllAway(); }
void Watch() {  // what ends a recording or a trial besides the key
    const ULONGLONG now = GetTickCount64();
    const LONG over = g_over;
    const bool look = g.mode == kLook;
    if (g.siteOff) { if (!look) Stop("game version", "Combo Trials: this does not work on this game version"); }
    else if (g.noFrames && !g.fr && now - g.onAt > 3000) { if (!look) Stop("no Frames tool", "Combo Trials: the Frames tool (Mods\\Tools\\Frames) is missing"); }
    else if (look) return;
    else if (N3OnlineRead() == 1) Stop("online or co-op", "Combo Trials: not online and not in co-op");
    else if (N3PicLoading(&g.pic)) Stop("a load", nullptr);
    else if (g_fedAt && !g_player) Stop("the player is gone", nullptr);
    else if (g.mode == kPlay) {
        static LONG ver;
        if (ver != g_ver) { ver = g_ver; g.usedAt = now; }
        if (now - g.usedAt > 600000) EndPlay("10 minutes without a move", nullptr); else { Shown(); if (!CtShowOn() && !OneHolds()) Mistake(); }
    }
    else if (InterlockedCompareExchange(&g_missed, 2, 1) == 1) Say("Combo Trials: the start was missed. Stand still, then begin again");
    else if (over == CTE_DONE) Finish("no new move", nullptr);
    else if (over == CTE_EMPTY) Finish("nothing done", nullptr);
    else if (over == kFull) Finish("full", nullptr);
    else if (now - g.onAt > 600000) Finish("10 minutes", nullptr);
}
void CopyCode(const char* file) {
    static CtCode w;
    CtTrial& t = w.t;
    char m[240], name[64], say[160];
    if (!g_ctpCodes.api) return;
    CtErr e = {};
    if (!CtLoad(g_set.dir, file, &t, &e)) { snprintf(m, sizeof m, "Not copied: %s", e.why); CtPagesSay(CTPG_YELLOW, m, -1); return; }
    if (!t.got && !t.by[0]) { GetPrivateProfileStringA(kSec, "Author", "", name, sizeof name, g_set.ini); CtAuthor(name, t.by); }
    const int n = g_ctpCodes.api->copy(g_ctpCodes.kind, CtCodeWalk, &w, say, sizeof say);
    char ghost[MAX_PATH + 110]; CgPath(ghost, g_set.dir, file);
    const bool had = GetFileAttributesA(ghost) != INVALID_FILE_ATTRIBUTES;
    snprintf(m, sizeof m, "%s%s", say, n && had ? " The ghost is not in it." : "");
    CtPagesSay(n ? CTPG_WHITE : CTPG_YELLOW, m, -1);
    Log("copy code of %s: %s", file, say);
}
void SaveCode(const CtList* list) {
    static CtTrial t;
    char file[CT_FILE_NAME], bad[200], m[160];
    AcquireSRWLockShared(&g_ctp.lock); t = g_ctp.give; ReleaseSRWLockShared(&g_ctp.lock);
    if (!CtSaveNew(g_set.dir, list, &t, file, bad, sizeof bad)) { Log("pasted code not saved: %s", bad); CtPagesSay(CTPG_YELLOW, "The trial could not be saved, the log says why.", -1); return; }
    snprintf(m, sizeof m, "Saved: %s", t.title);
    Log("pasted code saved: trials\\%s, %d steps", file, t.n);
    CtPagesSay(CTPG_WHITE, m, t.weapon);
}
void Orders() {  // from the page, and the page's list
    static CtList list;
    CtOrder o;
    char bad[200];
    if (CtPagesOrder(&o)) {
        if (o.what == CTO_RECORD) { if (g.mode == kPlay) EndPlay("a recording", nullptr); if (g.mode != kRec) { AllAway(); Start(kRec); } }
        if (o.what == CTO_PLAY) Play(o.file);
        if (o.what == CTO_SHOW || o.what == CTO_SHOWME) Show(o.file, o.what == CTO_SHOWME);
        if (o.what == CTO_STOP) Stop("the menu", nullptr);
        if (o.what == CTO_RENAME) { char was[CT_FILE_NAME]; snprintf(was, sizeof was, "%s", o.file); if (CtRename(g_set.dir, o.file, o.title, bad, sizeof bad)) { CgFile(g_set.dir, was, o.file); Log("renamed to %s", o.file); } else { Log("not renamed: %s", bad); Say("Combo Trials: the trial could not be renamed, the log says why"); } }
        if (o.what == CTO_DELETE) { if (CtDelete(g_set.dir, o.file)) { CgFile(g_set.dir, o.file, nullptr); Log("deleted: %s", o.file); } else Say("Combo Trials: the trial could not be deleted"); }
        if (o.what == CTO_COPY) CopyCode(o.file);
        if (o.what == CTO_PASTE) SaveCode(&list);
        g.listAt = 0;
    }
    const ULONGLONG now = GetTickCount64();
    const bool seen = CtPagesSeen();
    if (seen && g.mode == kIdle && !g.saved) Start(kLook);
    if (!seen && g.mode == kLook) AllAway();
    if (!seen || (g.listAt && now - g.listAt < 1000)) return;
    g.listAt = now;
    if (CtStamp(g_set.dir) == list.stamp && list.stamp) return;
    CtReadList(g_set.dir, &list);
    CtPagesList(&list);
    for (int i = 0, lines = 0; i < list.n && lines < 20; ++i) if (list.it[i].weapon < 0) { ++lines; Log("not used: trials\\%s: line %d: %s", list.it[i].file, list.it[i].bad.line, list.it[i].bad.why); }
}

void KeyPoll() {
    const bool pressed = N3KeyPressed(&g_hotkey, kMod, kSec, "HotKey") != 0;
    if (const char* why = N3InputWhy()) Log("%s", why);
    if (!pressed || !N3PicGameWindow()) return;
    const N3MenuStateApi* ms = NIOH3_CORE_HAS_V4(g_core) ? Get<N3MenuStateApi>(N3_MENUSTATE_SVC) : nullptr;
    if (ms && ms->menu_open && ms->menu_open()) return;  // typed in the mod menu
    if (g.mode == kPlay && CtShowJust()) { CtShowStop(CSE_KEY); return; }
    if (g.mode == kRec || g.mode == kPlay) Stop("the key", nullptr); else { AllAway(); Start(kRec); }
}

SRWLOCK g_runLock = SRWLOCK_INIT;
bool g_running;  // the thread is there
bool LeaveIfOff() {
    if (lg_on()) return false;
    if (g.mode == kRec) { Log("recording: dropped, the mod is turned off"); RecordRow(0); }
    AllAway();
    AcquireSRWLockExclusive(&g_runLock);
    const bool off = !lg_on();  // turned on again meanwhile: stay
    if (off) g_running = false;
    ReleaseSRWLockExclusive(&g_runLock);
    return off;
}
DWORD WINAPI Worker(void*) {
    LoadIni();
    LARGE_INTEGER q; QueryPerformanceFrequency(&q); g_qpcMs = 1000.0 / (double)q.QuadPart; QueryPerformanceCounter(&q); CtCheerInit(&g_cheer, (uint32_t)q.QuadPart);
    LoadMap();
    CtOrder old; CtPagesOrder(&old);  // from while the mod was off
    RecordRow(0);  // left over from a game that ended while it recorded
    ULONGLONG iniAt = GetTickCount64();
    while (!LeaveIfOff()) {
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
        const ULONGLONG now = GetTickCount64();
        if (now - iniAt >= 500) {
            iniAt = now;
            const ULONGLONG s = IniStamp();
            if (s && s != g_set.stamp) {
                LoadIni();
                AcquireSRWLockExclusive(&g_lock); g_play.tol = CtTolFor(g_set.v[CTS_STRICT]); ReleaseSRWLockExclusive(&g_lock);
                if (g.mode == kPlay && (g_set.v[CTS_MODE] != 0) != (g_one.want != 0)) OneSet(g_set.v[CTS_MODE] != 0);
                const int on = BackSetting();
                if (CtShowOn()) { g_csh.on = on; g_csh.strict = g_set.v[CTS_STRICT]; }
                else if (g.mode == kPlay && on != g_bk.on) { if (!on) CtBkClose(); else if (g_bk.on) InterlockedExchange(&g_bk.on, on); else CtBkOpen(g_core, on); }
                if (g_set.v[CTS_RECORD] && g.mode != kRec) { AllAway(); Start(kRec); }
                else if (!g_set.v[CTS_RECORD] && g.mode == kRec) Finish("the menu", nullptr);
            }
        }
        KeyPoll();
        Orders();
        N3SessionHold(g_core, kMod, g.mode == kPlay || g.mode == kRec);  // the Trips tool's "session": nobody adds enemies to a trial
        if (const ULONGLONG t = GetTickCount64(); g.mode == kPlay && t - g.savesAt >= 1000) {  // also when "Show me" moves him, or the settings changed meanwhile
            g.savesAt = t;
            if (!g_bk.on) Saves(false); else if (!Saves(true)) AllAway();
        }
        if (g.mode != kIdle) {
            g_menu = g.pic.ms && g.pic.ms->menu_open && g.pic.ms->menu_open();
            Bind();
            FindSites();
            HandWeapon();
            TellPage();
            GameMenu();
            Watch();
        }
        if (g.saved && (GetTickCount64() - g.savedAt > kSavedMs || N3PicLoading(&g.pic))) AllAway();
        Sound();
        const bool busy = g.mode == kRec || g.mode == kPlay || g.saved;
        if (busy) Draw();
        const DWORD rest = g_ctFz.hold ? 4 : busy ? 15 : N3KeyState(&g_hotkey) >> 8 || g.mode == kLook ? 30 : 250;  // no key set: only the ini is watched
        if (g_wake) WaitForSingleObject(g_wake, rest); else Sleep(rest);
    }
    return 0;
}
void Run() {  // the thread, while the mod is on
    AcquireSRWLockExclusive(&g_runLock);
    if (!g_running && lg_on()) {
        HANDLE t = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr);
        g_running = t != nullptr;
        if (t) CloseHandle(t); else Log("could not start (thread, error %lu)", GetLastError());
    }
    ReleaseSRWLockExclusive(&g_runLock);
}

}  // namespace

extern "C" __declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    N3_START_LOG(Log, api);
    N3Abort_Install(api, kMod, Log);
    GrAheadStart("ComboTrials");  // no game code search on a game thread later
    g_core = api;
    lg_bind(api, "ComboTrials");
    OwnIniPath((const void*)&Run, "Nioh3ComboTrials.ini", g_set.ini);
    OwnIniPath((const void*)&Run, "trials", g_set.dir);
    if (!N3CodesStart(&g_ctpCodes, api, &kCtCode)) Log(N3_CODES_NONE);
    if (NIOH3_CORE_HAS_V4(api) && !CtPagesPublish(api)) Log("the Trials page could not be offered to the mod menu");
    N3HudPartAdd((const N3HudPartsApi*)N3SvcGet(api, N3_HUDPARTS_SVC, 1), N3HUD_P_TRIALS, "Combo Trials", g_set.ini, "ComboTrials", k_hud, (int)(sizeof k_hud / sizeof *k_hud));
    g_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    Run();
    return 7;
}
// The Mods page's switch, live. Core has set the flag before this call; turned off, the thread puts everything away and ends.
extern "C" __declspec(dllexport) void Nioh3Mod_SetEnabled(int on) {
    Log("turned %s", on ? "on" : "off");
    Run();
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        InitializeCriticalSection(&g_logcs);
        B = (uintptr_t)GetModuleHandleA(nullptr);
        N3P_EngineExeA(g_dir, sizeof g_dir);
        if (char* s = strrchr(g_dir, '\\')) *s = 0;
        LogStart();
        GrInit(B, Log);
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}
