// practice_rhythm_calc.h - may Boss Practice's "Boss rhythm (Beta)" play now? Pure; tests/practice_rhythm_test.cpp.
// Only for practice bosses that fight back: in a Practice session, or bosses put into the world without one. Every other mode has its own.
#pragma once
enum { PRH_FIGHT = 0, PRH_NO_BOSS, PRH_IDLE, PRH_REPEAT, PRH_OTHER, PRH_ONLINE, PRH_NO_TOOL, PRH_OFF };
typedef struct PrhIn {
    int modOn, tool, online;             // Training on; the Combat tool there; online or co-op (or not known)
    int active, practice, rush, match, run;  // a Training session, it is Practice; Boss Rush fight; boss match; Roguelike run
    int bosses, natives, idle, repeats;  // living boss slots; of these the game's own fights; standing still; repeating a move
} PrhIn;
static inline int PrhState(const PrhIn* i) {
    if (!i->modOn) return PRH_OFF;
    if (!i->tool) return PRH_NO_TOOL;
    if (i->online) return PRH_ONLINE;
    if (i->rush || i->match || i->run || (i->active ? !i->practice : i->natives)) return PRH_OTHER;
    if (!i->bosses) return PRH_NO_BOSS;
    if (i->repeats) return PRH_REPEAT;
    return i->idle ? PRH_IDLE : PRH_FIGHT;
}
