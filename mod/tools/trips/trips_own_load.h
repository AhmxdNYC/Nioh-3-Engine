// trips_own_load.h - the way out of a run without the title screen (trips_run_game.h; what it needs of the game: trips_own_load_calc.h). Part of the run hold.
//   1  the game's own "go to the title" is asked for as ever: it fades to black, stops the fight and closes its windows.
//   2  its last step would put the title there. Ours stands before it: the save on the disk is proven to be the one from before the run, then a mode of our
//      own takes the title's place. It drops the world like the title does, shows a loading screen and asks for the title's own load of a character.
//   3  loaded: "in the game" follows, as after Continue. From here on the hold's compare decides, exactly as after the title.
//      He is compared before that already, OlProve below: the world changes things as soon as it starts.
//   4  he is back and saved: he is put where the run was started if the game put him somewhere else, then the loading screen goes.
// The hold does not know this file: nothing here lifts it. If the load does not work, the title screen comes; if it does and he is not himself, the same load runs
// once more (RnAgain), and after that he stays where he is and is told to start the game again. Never title after title.
#pragma once
#include "trips_own_load_calc.h"
enum { OL_OFF = 0, OL_ASKED, OL_LOADING, OL_USED };
enum { OL_BEGIN_MS = 10000, OL_LOAD_MS = 60000, OL_WORLD_MS = 180000, OL_COVER_MS = 240000, OL_HOME_MS = 30000, OL_NEAR = 500 };
static volatile LONG g_ol_way;     // OL_*: this way out is not taken / the title was asked for / our mode is there / the world starts from the loaded save
static volatile LONG g_ol_ready, g_ol_failed, g_ol_home;  // the calls are known and ours stands before the title / it was tried and failed / 1 he is looked for, 2 he is on his way to his place
static OlCalls g_ol; static void *o_ol_title, *o_ol_ingame;
static volatile LONG g_ol_proof, g_ol_cmp;  // OlProve is possible on both ways back / what the last compare said: 1 the same and saved, 2 not, 3 no file
static const char* (*g_ol_find)(OlCalls*);  // tests: the made-up game's calls; 0 = the real search
static struct { int step, out; uint32_t t; } g_olm;            // our mode, the game's thread
static struct { int on; uint32_t t0; } g_olc;                   // the loading screen
static struct { float at[4]; int world; uint32_t t0, mission; } g_olh;   // where the run was started
static void RnTitleAsk(void); static const char* RnBroken(void); static void RnStuck(const char* why); static int RnAgain(const char* why);

static void OlText(void) { snprintf(g_el.title, sizeof g_el.title, "Back to your character"); snprintf(g_el.stage, sizeof g_el.stage, g_rn.again ? "Loading your save once more" : "Everything is as before the run"); }
static void OlCover(int on, const char* why) {
    if (on == g_olc.on) { if (on) { g_olc.t0 = GetTickCount(); OlText(); } return; }
    if (on) TpScrollCover(0, 0);  // the arena's own loading screen may still be up
    g_olc.on = on; g_olc.t0 = GetTickCount();
    if (on) { OlText(); g_el.t0 = g_olc.t0; g_el.tSwap = g_el.tStable = 0; g_el.left = 0; g_el.on = 0; }
    FadeWant(on, why); EntryLs(on, why);
}
static void OlBack(const char* why) {  // not this way: the title is the way out. The hold stays as it is
    Log("RUN: the way back without the title screen: NOT possible: %s. The title screen comes instead", why);
    InterlockedExchange(&g_ol_failed, 1); InterlockedExchange(&g_ol_way, OL_OFF);
    memset(&g_rn.title, 0, sizeof g_rn.title); g_rn.titles = 0; g_rn.tOut = GetTickCount() | 1u; RnSet(RN_TITLE);
    OlCover(0, "the title screen comes");
}
static void OlTitle(void) { __try { ((void (*)(void))o_ol_title)(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("RUN: the title's own step raised an exception"); } }  // the game's, or who was there before us

// ---- is it him, asked before the world starts. It fills up his elixirs and soul core uses, moves him and counts what he does; "in the game" even starts the
// mission of a save made inside one anew from its checkpoint (2.02: 2237244). None of that is part of the question whether he is himself. But the load unpacks
// the whole save into memory and only then says that it is done (1B2B5C -> 297D708 -> 134CC20), and nothing of the
// world runs before "in the game". So he is compared in between: the game's own save is asked for there, it reads the memory at once (5B76DC) and hands the
// hold the very same blocks the load just filled. Nothing is excused for it. Equal = saved, the hold is over, and the game goes on as after any Continue.
// No answer, or not equal in the open field: the compare in the world decides. In a mission it cannot, so there not equal is the answer
static int OlInMission(uint32_t* mission) { uint32_t mis = 0, mode = 0; uint8_t jr = 0; const int in = MsRead(&mis, &jr, &mode) && mode == 2; if (mission) *mission = in ? mis : 0; return in; }  // the game's own mark for one
enum { OL_PROVE_MS = 8000 };
static __attribute__((noinline)) int OlProve(void) {  // the game's thread, loaded, no world yet. 1 = he is himself and saved, 2 = he is not, 0 = no answer: compared later, in the world
    uint64_t m = 0; const uint32_t t = GetTickCount();
    if (!g_rn_hold.on || g_rn_st != RN_LOAD) return 0;
    const int in = OlInMission(0);
    InterlockedExchange(&g_ol_cmp, 0);
    __try {
        if (!Rd64((uint64_t)(uintptr_t)g_ol.mgr, &m) || !m) return 0;
        ((void (*)(uint64_t, uint32_t, uint32_t, uint8_t))g_ol.save)(m, g_ol.autosave, OL_REASON, 1);
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log("RUN: the save before the world raised an exception"); return 0; }
    while (!g_ol_cmp && GetTickCount() - t < OL_PROVE_MS) Sleep(2);  // the game's save thread compares and writes
    const LONG r = g_ol_cmp; const int same = r == 1 && !g_rn_hold.on;
    if (same) RnMarkGone();  // his save is his again: the mission may save anew before he stands
    Log("RUN: compared before the world starts (%s): %s (%lu ms)", in ? "a save from inside a mission" : "the open field", same ? "he is himself, his saves are free" : r ? in ? "he is not the one in the save" : "not the same, compared again in the world" : "no answer, compared again in the world", (unsigned long)(GetTickCount() - t));
    return same ? 1 : r && in ? 2 : 0;
}
static void OlIngame(void) { ((void (*)(void))(o_ol_ingame ? o_ol_ingame : (const void*)g_ol.ingame))(); }
static void h_ol_ingame(void) { __try { OlProve(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("RUN: the compare before the world raised an exception"); } OlIngame(); }  // the title's Continue comes by here
// ---- our mode: the game makes room for it, calls it every frame and frees it
static uint64_t OlNone(void) { return 0; }
static uint64_t OlGone(uint64_t* m, uint32_t f) { (void)f; return (uint64_t)(uintptr_t)m; }  // the game frees the memory itself
static __attribute__((noinline)) const char* OlStep(int* done) {  // 0 = go on. else why it does not work
    const uint32_t now = GetTickCount(); uint64_t m = 0, user = 0; uint32_t res = 0; uint8_t other = 0; *done = 0;
    __try {
        if (!Rd64((uint64_t)(uintptr_t)g_ol.mgr, &m) || !m || !SgCopy(&res, (const void*)(uintptr_t)(m + 0x10), 4)) return "the game's save manager is not there";
        if (g_olm.step == 0) {
            if (!res) return now - g_olm.t > OL_BEGIN_MS ? "the game is still busy with a save" : 0;
            ((void (*)(uint64_t, uint32_t, uint32_t, uint8_t))g_ol.save)(m, g_ol.load, OL_REASON, 1);
            if (!SgCopy(&res, (const void*)(uintptr_t)(m + 0x10), 4) || res) return "the game did not take the request for the load";
            g_olm.step = 1; g_olm.t = now; return 0;
        }
        if (!res) return now - g_olm.t > OL_LOAD_MS ? "the save was not loaded in time" : 0;
        if (res != 1) { Log("RUN: the load ended with %u", res); return "the game could not load the save"; }
        if (!Rd64(m, &user) || !user || !SgCopy(&other, (const void*)(uintptr_t)(user + 0x41), 1) || other) return "the game says the save is not this player's";
        Log("RUN: the save from before the run is loaded (%lu ms); the world starts", (unsigned long)(now - g_olm.t));
        SgTitleIs("the player's own character is loaded again");
        g_rn.tSeen = 0; g_rn.tries = g_rn.asks = 0; g_rn.tOut = now | 1u; InterlockedExchange(&g_rn_res, 0); InterlockedExchange(&g_rn_over, 0);
        InterlockedExchange(&g_ol_way, OL_USED); RnSet(RN_LOAD);  // before the world: its first save is compared already
        if (OlProve() == 2) {
            const char* const why = "the character that was loaded is not the one in the save";
            if (RnAgain(why)) { InterlockedExchange(&g_ol_way, OL_LOADING); RnSet(RN_TITLE); OlCover(1, "once more"); g_olm.step = 0; g_olm.t = GetTickCount(); return 0; }
            RnStuck(why);  // twice: into the world with the hold on
        }
        *done = 1; OlIngame();
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return "the game's own load raised an exception"; }
}
static uint64_t OlUpdate(uint64_t* m, uint64_t frame) {
    (void)m; (void)frame; int done = 0;
    if (g_olm.out) return 0;  // the next mode is asked for: this one goes in a moment
    const char* const no = g_ol_way == OL_LOADING && g_rn_hold.on ? OlStep(&done) : "it was given up";
    if (no) { g_olm.out = 1; OlBack(no); OlTitle(); } else if (done) g_olm.out = 1;
    return 0;
}
static void* g_ol_vt[12]; static const void* g_ol_type[2] = {"N3 own load", (const void*)OlNone};
static __attribute__((noinline)) int OlPush(void) {
    __try {
        uint64_t* const a = ((uint64_t* (*)(void))g_ol.alloc)();
        struct { uint32_t tag, pad; uint64_t zero; } tag = {0x35, 0, 0};  // the title's own
        uint64_t* const m = a ? ((uint64_t* (*)(void*, uint64_t, void*))(uintptr_t)(*(uint64_t**)a)[5])(a, 0x20, &tag) : 0;
        if (!m) return 0;
        for (int i = 0; i < 12; ++i) g_ol_vt[i] = (void*)OlNone;
        g_ol_vt[0] = (void*)OlGone; g_ol_vt[4] = (void*)OlUpdate;
        m[0] = (uint64_t)(uintptr_t)g_ol_vt; m[1] = (uint64_t)(uintptr_t)g_ol_type; m[2] = m[3] = 0;
        __attribute__((aligned(16))) uint64_t e[8] = {4, (uint64_t)(uintptr_t)m, 0, 0, 0, 0, 0, 0};  // drop every mode, then this one: as the title asks for itself
        g_olm.step = g_olm.out = 0; g_olm.t = GetTickCount();
        ((void (*)(uint64_t*))g_ol.request)(e);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static const char* OlFile(void) {  // the save that would be loaded is the one from before the run, whole
    wchar_t file[360]; uint32_t n = 0;
    uint8_t* const d = RnJoin(file, 360, g_rn.path.slot, g_rn.name) ? RnReadFile(file, &n) : 0;
    if (!d) return "the save on the disk cannot be read";
    const char* const no = n != g_rn.size || RnHash(d, n) != g_rn.hash ? "the save on the disk is not the one from before the run" : N3SvOpen(d, n) != N3SV_USER || !N3SvWhole(d, n) ? "the save on the disk is damaged" : 0;
    free(d); return no;
}
static void h_ol_title(void) {  // in the place of the title's own first step
    if (g_ol_way != OL_OFF) {
        const char* no = g_ol_way != OL_ASKED ? "the title was asked for again" : g_rn_st != RN_TITLE || !g_rn_hold.on || !g_rn_files.on ? "the saves are not held" : SgOnlineNow() ? "you are online now" : RnBroken();
        if (!no) no = OlFile();
        if (!no && !OlPush()) no = "the game did not take it";
        if (!no) { InterlockedExchange(&g_ol_way, OL_LOADING); OlCover(1, "back to the player's own character"); Log("RUN: no title screen: the save from before the run is proven, the game loads it"); return; }
        OlBack(no);
    }
    OlTitle();
}

// ---- once, off the game's thread. Nothing found = the title is the way out, and the run may be played all the same
static __attribute__((noinline)) const char* OlSearch(OlCalls* c) {
    const uint8_t* const save = (const uint8_t*)GrFn(0x5B635C);
    for (int i = 0; i < g_gr_nexec; ++i) if (save >= g_gr_exec[i].p && save < g_gr_exec[i].p + g_gr_exec[i].n) {
        __try { return OlFind((const uint8_t*)B, (const uint8_t*)GdImageEnd(), g_gr_exec[i].p, g_gr_exec[i].p + g_gr_exec[i].n, B, save, c); } __except (EXCEPTION_EXECUTE_HANDLER) { return "the game's code cannot be read"; }
    }
    return "the autosave";
}
static void OlPrepare(void) {
    if (g_ol_ready) return;
    const uint32_t t = GetTickCount(); static const uint8_t head[OL_HEAD] = {0x48, 0x83, 0xEC, 0x78, 0xC7, 0x44, 0x24, 0x30, 4, 0, 0, 0}; int chained = 0;  // its first two instructions, as kOlTitle has them
     OlCalls c; memset(&c, 0, sizeof c);
    const char* no = g_ol_find ? g_ol_find(&c) : OlSearch(&c);
    if (!no && !g_rn_page) no = "no memory near the game code";
    if (!no) { g_ol = c; if (!GdPut((uint8_t*)c.title, head, OL_HEAD, g_rn_page + 1024, g_rn_page + 1056, (void*)h_ol_title, &o_ol_title, &chained)) no = "the way to the title cannot be hooked"; }
    if (!no) {
        static const uint8_t in[11] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x55, 0x48, 0x8D, 0x6C, 0x24, 0xA9}; int ch = 0;  // kOlIngameHead's first three
        if (g_ol_proof) {} else if (GdPut((uint8_t*)c.ingame, in, sizeof in, g_rn_page + 1088, g_rn_page + 1120, (void*)h_ol_ingame, &o_ol_ingame, &ch)) InterlockedExchange(&g_ol_proof, 1); else { o_ol_ingame = 0; Log("RUN: the way into the game cannot be hooked: no run from inside a mission"); }
    }
    if (no) { Log("RUN: this run ends over the title screen: not found on this game version: %s", no); return; }
    InterlockedExchange(&g_ol_ready, 1);
    Log("RUN: the way back without the title screen is there (title +%llX, load type %u, %lu ms%s)", (unsigned long long)((uintptr_t)c.title - B), c.load, (unsigned long)(GetTickCount() - t), chained ? ", chained" : "");
}

// ---- his place
static __attribute__((noinline)) void OlPlace(void) {  // the run begins: the save is just written
    g_olh.world = -1; OlInMission(&g_olh.mission);
    __try { if (!PlayerPos(g_olh.at)) return; g_olh.at[3] = N3PlayerYaw(N3PlayerNow()); g_olh.world = CurWorld(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("RUN: where the run was started cannot be read"); }
}
static float OlAway(void) { float p[4]; if (!PlayerPos(p)) return -1.0f; const float x = p[0] - g_olh.at[0], y = p[1] - g_olh.at[1], z = p[2] - g_olh.at[2]; return sqrtf(x * x + y * y + z * z); }
static void OlHomeEnd(const char* what) { Log("RUN: his place: %s, %.1f m from where the run was started", what, OlAway() / 100.0f); InterlockedExchange(&g_ol_home, 0); OlCover(0, "he is back"); }
static void OlHomeTick(uint32_t now) {
    const uint8_t* const gs = GameState(); const char* why = 0;
    if (g_ol_home == 2) { if (!g_pw.st) OlHomeEnd(g_pw_res == PW_THERE ? "put back there" : "could not be put back there"); return; }
    if (now - g_olh.t0 > OL_HOME_MS) { OlHomeEnd("no moment to put him there"); return; }
    if (!PlayerChar() || !gs || gs[2]) return;
    uint32_t mis = 0; OlInMission(&mis);
    if (g_olh.mission && mis != g_olh.mission) { OlHomeEnd("another mission than where the run was started"); return; }
    if (g_olh.world != CurWorld() || SgInScroll(0) == 1) { OlHomeEnd("another map than where the run was started"); return; }
    const float d = OlAway();
    if (d < 0) return;
    if (d <= (float)OL_NEAR) { OlHomeEnd("he stands there"); return; }
    if (PwStart("HOME", g_olh.at, AH_NOLOAD, &why)) { Log("RUN: his place: the game put him %.1f m away, he is brought back", d / 100.0f); InterlockedExchange(&g_ol_home, 2); }
}
static int OlHoming(void) { return g_ol_home != 0; }
static void OlTick(void) {  // the game's tick, after the hold's
    if (!g_olc.on && !g_ol_home) return;
    const uint32_t now = GetTickCount();
    __try {
        if (g_ol_home) OlHomeTick(now);
        if (g_olc.on && g_rn_st == RN_STUCK) OlCover(0, "stuck");
        if (g_olc.on && now - g_olc.t0 > OL_COVER_MS) OlCover(0, "max hold");
        if (g_olc.on) {  // it ends with us, not as soon as he could move, and nobody else ends it
            if (g_ol_home != 2) FadeWant(1, "he is not back yet");
            EntryLs(1, "he is not back yet"); g_el.t0 = now; g_el.tStable = 0;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log("RUN: his place: exception %08lX", GetExceptionCode()); InterlockedExchange(&g_ol_home, 0); OlCover(0, "exception"); }
}
