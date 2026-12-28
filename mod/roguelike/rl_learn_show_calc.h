// rl_learn_show_calc.h - Roguelike: a move he has just got, shown big until he can do it: which one of the queue is up, when it counts as done, when the next one has its
// turn. It never holds the fight up and shows one at a time. Pure; drawn as a part of the moves (rl_moves_draw.h). Tests: tests/rl_learn_test.cpp.
#pragma once
#include "rl_moves_calc.h"

namespace rl {

constexpr int kLearnHits = 2;             // so often used with a hit, and he knows it
constexpr int kLearnTries = 6;            // some moves have no hit of their own (a stance, a parry): used so often is enough too
constexpr int kLearnTurnMs = 30000;       // so long on the screen without a hit: then the next one has its turn, and this one comes again after it
constexpr int kLearnMost = 24;            // as many wait at most; one more pushes the oldest out
constexpr int kLearnLateMs = 800;         // a hit that comes so long after the move still belongs to it (a wave that flies, the last blow of a throw)

struct LearnOne { uint16_t id = 0; uint8_t hits = 0, tries = 0, fresh = 0; };  // fresh: got during the run, comes before the ones of the start
struct LearnQ { LearnOne q[kLearnMost]; int n = 0; uint16_t up = 0; int upMs = 0; };  // up: the art that is on the screen, 0 = none
inline int LearnAt(const LearnQ& l, uint16_t id) { for (int i = 0; id && i < l.n; ++i) if (l.q[i].id == id) return i; return -1; }
inline void LearnOut(LearnQ& l, int i) { if (l.q[i].id == l.up) { l.up = 0; l.upMs = 0; } for (; i + 1 < l.n; ++i) l.q[i] = l.q[i + 1]; l.q[--l.n] = LearnOne{}; }
inline void LearnAdd(LearnQ& l, uint16_t id, bool fresh) {  // fresh ones in the order he got them, before the others
    if (!id || LearnAt(l, id) >= 0) return;
    if (l.n == kLearnMost) LearnOut(l, l.n - 1);
    int at = l.n; if (fresh) for (at = 0; at < l.n && l.q[at].fresh; ++at) {}
    for (int i = l.n; i > at; --i) l.q[i] = l.q[i - 1];
    l.q[at] = LearnOne{}; l.q[at].id = id; l.q[at].fresh = fresh; ++l.n;
}
inline void LearnUsed(LearnQ& l, uint16_t id, bool hit) {  // he did it (once for each time), or it hit (once for each time too)
    const int i = LearnAt(l, id); if (i < 0) return;
    LearnOne& o = l.q[i]; if (hit) ++o.hits; else ++o.tries;
    if (o.hits >= kLearnHits || (o.tries >= kLearnTries && !o.hits)) { LearnOut(l, i); return; }
    if (hit && l.up == id) l.upMs = 0;  // he is at it
}
inline int LearnOnBox(const MvNow& w, uint16_t id) { for (int i = 0; i < w.arts && i < kMvArts; ++i) if (w.art[i].id == id && w.art[i].page) return i; return -1; }
// What is up now, as an index into w.art, -1 = nothing. Only what the weapon in hand has on a button: the others wait for their weapon. ms: since the last call, on screen
inline int LearnStep(LearnQ& l, const MvNow& w, int ms) {
    const int page = MvPage(w.stance);
    int now = LearnAt(l, l.up);
    if (now >= 0 && LearnOnBox(w, l.up) < 0) { l.up = 0; l.upMs = 0; now = -1; }
    if (now >= 0 && (l.upMs += ms) >= kLearnTurnMs) {  // to the end of the line
        LearnOne o = l.q[now]; o.fresh = 0; LearnOut(l, now); l.q[l.n++] = o; now = -1;
    }
    for (int pass = 0; pass < 3 && now < 0; ++pass)  // one he has just got; one that works in this stance; any
        for (int i = 0; i < l.n && now < 0; ++i) {
            const int a = LearnOnBox(w, l.q[i].id);
            if (a >= 0 && (pass == 2 || (pass ? w.style == 1 || page < 0 || (w.art[a].page >> page & 1) : l.q[i].fresh))) { now = i; l.up = l.q[i].id; l.upMs = 0; }
        }
    return now < 0 ? -1 : LearnOnBox(w, l.up);
}
// the big line of the picture: how it is done, its name, and below it the stance it needs and how often he still has to hit with it
inline void LearnLine(const LearnQ& l, const MvNow& w, int art, MvPic* p) {
    std::memset(&p->big, 0, sizeof p->big);
    const int i = LearnAt(l, l.up); if (art < 0 || i < 0) return;
    const MvArt& a = w.art[art]; const int in = a.page & 7, page = MvPage(w.stance);
    if (!MvCommand(&p->big, a.command, w.keys)) { std::memset(&p->big, 0, sizeof p->big); return; }
    snprintf(p->big.name, sizeof p->big.name, "%s", a.name);
    char* const t = p->bigNote; const size_t cap = sizeof p->bigNote; int n = 0; p->bigWait = 0; t[0] = 0;
    if (w.style != 1 && page >= 0 && in && !(in >> page & 1)) {
        n = snprintf(t, cap, "In "); for (int s = 0, k = 0; s < 3; ++s) if (in >> s & 1) n += snprintf(t + n, cap - (size_t)n, "%s%s", k++ ? " or " : "", MvPageName(s));
        n += snprintf(t + n, cap - (size_t)n, " Stance.  "); p->bigWait = 1;
    }
    snprintf(t + n, cap - (size_t)n, "%s", kLearnHits - l.q[i].hits > 1 ? "New: hit with it twice" : "Once more");
}

// ---- from the fight: one use of an art and its hits, told apart from the frames ----
struct LearnUse { uint16_t art = 0; uint32_t act = 0; double t0 = 0; bool hit = false; uint64_t last = 0; };  // last: when it was seen last, ms
// every frame. art: the art (its root) that is on now, 0 = none. true = a new use of it began
inline bool LearnSee(LearnUse& u, uint16_t art, uint32_t act, double t0, uint64_t now) {
    if (!art) return false;
    const bool same = art == u.art && now - u.last < 200 && !(act == u.act && t0 != u.t0);  // an art is often several moves in a row; its first one again = he did it again
    u.last = now;
    if (same) return false;
    u.art = art; u.act = act; u.t0 = t0; u.hit = false;
    return true;
}
// a hit of the player. art: of the move that is on, 0 = none has a hit of its own just now. The art that landed for the first time in this use, else 0
inline uint16_t LearnHit(LearnUse& u, uint16_t art, uint64_t now) {
    if (!u.art || u.hit || (art && art != u.art) || (!art && now - u.last > (uint64_t)kLearnLateMs)) return 0;
    u.hit = true; return u.art;
}

}  // namespace rl
