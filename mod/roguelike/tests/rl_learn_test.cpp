// rl_learn_test.cpp - Roguelike: the moves of a run: the three a weapon starts with, the pace at which the others come over whole runs, a second and a new weapon, what stands
// at the doors, a new run on the same code, and the move that is shown big until he can do it.
#include "../rl_driver_calc.h"
#include "../rl_learn_show_calc.h"
#include "rl_art_rows.h"
#include <cstdio>
#include <set>
#include <string>
#include <vector>
using namespace rl;
static int bad = 0, checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { if (++bad < 40) std::printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

static int CountMoves(const Run& r) { int n = 0; for (int i = 0; i < kFullArts; ++i) n += MoveBit(r.moves, i); return n; }
static int Pool(int weapon) { int n = 0; for (int i = kFullAt[weapon]; i < kFullAt[weapon + 1]; ++i) n += kFull[i].command && !kFull[i].root; return n; }

static void Start() {  // every weapon: three, one for each stance, easy to press; every class with every pair of weapons gets just those
    for (int w = 0; w < kWeapons; ++w) {
        int pages = 0; std::printf("  %-18s", WeaponName(w));
        for (int i = 0; i < kArtsEach; ++i) {
            const FullArt* const a = FullArtOf(ArtAt(w, i).skill); const ArtRowReal& q = kArtRows[w * kArtsEach + i];
            CHECK(a && !a->root && a->command && !(a->dlc & ~kFull[kFullAt[w]].dlc) && MoveEase(a->command) < 2 && !std::strcmp(MoveName(a->id), ArtAt(w, i).name)); if (!a) continue;
            CHECK(a->command == q.button); for (int p = 0; p < 4; ++p) CHECK((a->pages >> p & 1) == (q.page[p] != 0));
            pages |= a->pages; std::printf("%s%s", i ? ", " : " ", ArtAt(w, i).name);
            for (int k = 0; k < i; ++k) { const FullArt* const b = FullArtOf(ArtAt(w, k).skill); CHECK(b->command != a->command || !(b->pages & a->pages)); }
        }
        std::printf("\n"); CHECK(pages == (w < kNinjaSword ? 7 : 8)); CHECK(Pool(w) > 2 * kArtsEach);
    }
    static Run r; static Orders o;
    for (int c = 0; c < kClasses; ++c) for (int a = 0; a < kStartPicks; ++a) for (int b = 0; b < kStartPicks; ++b) {
        CHECK(RunStart(r, 1 + c * 100 + a * 10 + b, c, a, b, o)); int arts = 0; for (int i = 0; i < o.n; ++i) arts += o.o[i].item.kind == kItArt;
        CHECK(arts == 2 * kArtsEach && !CountMoves(r)); for (int s = 0; s < 2; ++s) { const int w = StartWeapon(c, s, s ? b : a); CHECK(MovesOf(r, w) == kArtsEach && MovesOf(r, w) < Pool(w)); }
        for (const Door& d : r.door) CHECK(d.move < 0);  // the first room is there to try the six
    }
}

struct Told { int rooms = 0, moves = 0, longest = 0, dry = 0; };
static Told Play(int code, int cls, int rooms, bool swaps, int choose, std::vector<int>* got = nullptr) {  // a whole run. swaps: he takes every find
    static Run r; static Orders o; Told t; int wait = 0;
    CHECK(RunStart(r, code, cls, code % 8, code / 8 % 8, o)); r.can.own = code & 3; RunDoors(r);
    const Combos keys = TestCombos(1 + code % 3);
    for (int k = 0; k < rooms; ++k) {
        const int door = choose < 0 ? (code + k) % kDoors : choose; const bool due = MoveRoom(r.room); std::set<int> differ;
        for (int i = 0; i < kDoors; ++i) {
            const Door& d = r.door[i]; CHECK(due || d.move < 0); if (d.move < 0) continue;
            CHECK(MayLearn(r, d.move)); differ.insert(d.move);
            const n3run::PickFace f = DoorFace(r, i, keys); const char* const name = MoveName(kFull[d.move].id); CHECK(f.name[0]);  // its reward is still there
            for (int cap : {384, 1200}) { static char line[1200]; DoorLine(r, i, keys, line, cap); CHECK(std::strstr(line, name) && std::strstr(line, "New move: ")); if (PagesFree(r, d.move)) { char how[96]; MoveKeys(keys, kFull[d.move], how, sizeof how); CHECK(how[0] && std::strstr(line, how)); } }
            if (d.nRewards < 2 && d.reward[0].makes < 0) CHECK(std::strstr(f.foot, "New move: ") && std::strstr(f.foot, name));
        }
        if (due) { const bool all = r.door[0].move >= 0 && r.door[1].move >= 0 && r.door[2].move >= 0; if (!all) ++t.dry; else if (k < 12) CHECK(differ.size() == kDoors); }
        const int before = CountMoves(r), want = r.door[door].move; CHECK(RunEnter(r, door)); CHECK(RunClear(r, o)); int learned = 0;
        for (int i = 0; i < o.n; ++i) if (o.o[i].item.kind == kItArt && o.o[i].item.def < 0) { ++learned; CHECK(o.o[i].op == kOpGive && want >= 0 && o.o[i].item.skillId == kFull[want].id && o.o[i].item.name[0] && o.o[i].item.weapon >= 0); }
        CHECK(learned == (want >= 0) && CountMoves(r) == before + learned);  // never two at once
        if (learned) { ++t.moves; if (wait > t.longest) t.longest = wait; wait = 0; if (got) got->push_back(want); } else ++wait;
        uint8_t was[kMoveBytes]; std::memcpy(was, r.moves, sizeof was); int new3 = 0;
        const bool take = swaps && r.drop.kind == kItWeapon; const int kind = take ? r.drop.weapon : -1; const bool had = take && Carries(r, kind); const int knew = take ? MovesOf(r, kind) : 0;
        CHECK(RunGear(r, take, o, (code + k) & 1)); for (int i = 0; i < o.n; ++i) new3 += o.o[i].item.kind == kItArt && o.o[i].op == kOpGive;
        CHECK(!std::memcmp(was, r.moves, sizeof was)); if (take) CHECK(had ? !new3 : new3 + knew >= kArtsEach && new3 <= kArtsEach && MovesOf(r, kind) == new3 + knew);  // another weapon brings its three, or what he learned for it before
        ++t.rooms;
    }
    return t;
}
static void Pace() {
    static_assert(kMoveEvery == 2 && kMoveSlowFrom == 12 && kMoveEverySlow == 3, "the pace that is checked here");
    for (int rooms : {8, 14, 20, 30, 50}) for (bool swaps : {false, true}) {
        int sum = 0, least = 999, most = 0, longest = 0, dry = 0, n = 0;
        for (int code = 1; code <= 400; ++code) { const Told t = Play(code * 37, code % kClasses, rooms, swaps, -1); sum += t.moves; if (t.moves < least) least = t.moves; if (t.moves > most) most = t.moves; if (t.longest > longest) longest = t.longest; dry += t.dry != 0; ++n; }
        std::printf("  %2d rooms, %s: %d to %d new moves (middle %.1f), at most %d rooms without one, %d of %d runs had learned all\n", rooms, swaps ? "every find taken" : "the same two weapons", least, most, sum / (double)n, longest, dry, n);
        CHECK(longest <= 2); CHECK(!dry); CHECK(least >= rooms / 3); CHECK(most <= rooms / 2);
    }
    // the same code and the same choices: the same moves; a new run after it begins with the three again. Another door, another move
    std::vector<int> a, b, c; Play(4711, 1, 20, true, 0, &a); Play(4711, 1, 20, true, 0, &b); Play(4711, 1, 20, true, 1, &c); CHECK(a == b && a.size() == 8 && a != c);
    // easy ones first: the first ones of a run can all be pressed on the ground, and they lie on an empty button
    int hard = 0, hidden = 0; for (int code = 1; code < 300; ++code) { static Run r; static Orders o; RunStart(r, code, code % 3, code % 8, code / 8 % 8, o); for (int k = 0; k < 12; ++k) { for (const Door& d : r.door) if (d.move >= 0) { hard += MoveEase(kFull[d.move].command) > 1; hidden += !PagesFree(r, d.move); } RunEnter(r, 0); RunClear(r, o); RunGear(r, false, o); } } CHECK(!hard && !hidden);
    // his own build learns nothing
    { static Run r; static Orders o; int stat[kStats]; for (int& s : stat) s = 20; n3run::PickOwn own; own.known = 1; own.arts = 9; CHECK(RunStartOwn(r, 7, own, 30, stat)); for (int k = 0; k < 20; ++k) { for (const Door& d : r.door) CHECK(d.move < 0); RunEnter(r, 1); RunClear(r, o); for (int i = 0; i < o.n; ++i) CHECK(o.o[i].item.kind != kItArt); RunGear(r, false, o); } CHECK(!CountMoves(r) && !LearnMove(r, 5)); }
    // the first weapon is given away and found again: what he learned for it is still there. A move the game refuses is not offered again and something else comes instead
    { static Run r, was; static Orders o, more; RunStart(r, 99, 0, 0, 0, o); int m = -1; for (int i = kFullAt[kAxe]; m < 0; ++i) if (MayLearn(r, i)) m = i; CHECK(LearnMove(r, m) && !LearnMove(r, m) && MovesOf(r, kAxe) == 4);
      WearWeapon(r, MakeWeapon(kSpear, 0, 9), o); CHECK(!MayLearn(r, kFullAt[kAxe] + 5) && MovesOf(r, kSpear) == kArtsEach); o.n = 0; WearWeapon(r, MakeWeapon(kAxe, 0, 12), o); CHECK(MovesOf(r, kAxe) == 4 && Learned(r, m));
      was = r; o.n = 0; o.Add(kOpGive, MoveItem(r, m)); const bool done[1] = {false}; bool redraw = false; CHECK(AfterKit(r, was, o, done, false, true, &redraw, more) && !Learned(r, m) && !MayLearn(r, m) && more.n == 1 && more.o[0].item.kind == kItStat); }
}

static MvNow Hand(std::initializer_list<int> lines, int stance, int weapon) {
    static MvNow w; std::memset(&w, 0, sizeof w); w.weapon = weapon; w.style = weapon >= kNinjaSword; w.stance = w.style ? 8 : stance; for (MvBind& b : w.keys.of) { b.have = 1; b.key.code = CTB_X; }
    for (int i : lines) { MvArt& a = w.art[w.arts++]; snprintf(a.name, sizeof a.name, "%s", MoveName(kFull[i].id)); a.command = kFull[i].command; a.id = kFull[i].id; a.page = kFull[i].pages; }
    return w;
}
static void Shown() {  // what is big on the screen, and when it goes away
    const int low = [] { for (int i = 0;; ++i) if (kFull[i].id == 0xE125) return i; }(), high = [] { for (int i = 0;; ++i) if (kFull[i].id == 0x042B) return i; }(), mid = [] { for (int i = 0;; ++i) if (kFull[i].id == 0x3C27) return i; }();
    LearnQ l; static MvPic p; for (int i : {low, high, mid}) LearnAdd(l, kFull[i].id, false); LearnAdd(l, kFull[low].id, true); CHECK(l.n == 3);
    MvNow w = Hand({low, high, mid}, 0, kSwitchglaive);  // High Stance: the one that works here comes first, one at a time
    int up = LearnStep(l, w, 0); CHECK(up == 1); std::memset(&p, 0, sizeof p); LearnLine(l, w, up, &p); CHECK(p.big.n && !std::strcmp(p.big.name, "Infinite Retribution") && !std::strcmp(p.bigNote, "New: hit with it twice") && !p.bigWait);
    w.stance = 2; CHECK(LearnStep(l, w, 50) == 1); LearnLine(l, w, 1, &p); CHECK(!std::strcmp(p.bigNote, "In High Stance.  New: hit with it twice") && p.bigWait);  // he changed the stance: it stays and says so
    LearnUsed(l, kFull[high].id, false); CHECK(l.n == 3); LearnUsed(l, kFull[high].id, true); CHECK(l.n == 3); LearnLine(l, w, 1, &p); CHECK(std::strstr(p.bigNote, "Once more")); LearnUsed(l, kFull[high].id, true); CHECK(l.n == 2);  // two hits: gone
    CHECK(LearnStep(l, w, 50) == 0);  // the next by itself: Low Stance now
    const MvNow other = Hand({kFullAt[kAxe]}, 0, kAxe); CHECK(LearnStep(l, other, 50) == -1); std::memset(&p, 1, sizeof p); LearnLine(l, other, -1, &p); CHECK(!p.big.n && l.n == 2);  // another weapon in hand: nothing, they wait
    LearnAdd(l, kFull[kFullAt[kAxe]].id, true); CHECK(LearnStep(l, other, 50) == 0 && LearnStep(l, w, 50) == 0);
    { LearnQ q; LearnAdd(q, kFull[low].id, false); LearnAdd(q, kFull[mid].id, false); w.stance = 2; CHECK(LearnStep(q, w, 0) == 0); LearnAdd(q, kFull[high].id, true); CHECK(LearnStep(q, w, 30) == 0);  // the one that is up stays up
      LearnUsed(q, kFull[low].id, true); LearnUsed(q, kFull[low].id, true); CHECK(LearnStep(q, w, 30) == 1);  // then the one he has just got, although its stance is another one
      CHECK(LearnStep(q, w, kLearnTurnMs) == 2 && q.n == 2); CHECK(LearnStep(q, w, kLearnTurnMs) == 1 && q.n == 2); }  // not used for long: the next has its turn, it comes again
    { LearnQ q; LearnAdd(q, kFull[low].id, true); for (int i = 0; i < kLearnTries; ++i) { CHECK(q.n == 1); LearnUsed(q, kFull[low].id, false); } CHECK(!q.n && LearnStep(q, w, 30) == -1); LearnUsed(q, 0, true); LearnUsed(q, 1, true); }  // a move that has no hit
    { LearnQ q; LearnAdd(q, kFull[mid].id, true); LearnUsed(q, kFull[mid].id, true); for (int i = 0; i < 20; ++i) LearnUsed(q, kFull[mid].id, false); CHECK(q.n == 1); }  // one hit and many misses: still once more
    { LearnQ q; for (int i = 0; i < 60; ++i) LearnAdd(q, kFull[i].id, i & 1); CHECK(q.n == kLearnMost); LearnAdd(q, kFull[61].id, true); CHECK(q.n == kLearnMost && LearnAt(q, kFull[61].id) >= 0); }
    // one use is one use: the several moves of an art, many hits of it, a wave that lands later; the same art again counts again
    LearnUse u; CHECK(!LearnSee(u, 0, 1, 0, 1000) && !LearnHit(u, 0, 1000)); CHECK(LearnSee(u, 7, 10, 1.0, 1016) && !LearnSee(u, 7, 10, 1.0, 1033) && !LearnSee(u, 7, 11, 2.0, 1050)); CHECK(LearnHit(u, 7, 1060) == 7 && !LearnHit(u, 7, 1070) && !LearnHit(u, 0, 1080));
    CHECK(LearnSee(u, 7, 10, 3.0, 1100) && LearnHit(u, 0, 1300) == 7); CHECK(LearnSee(u, 7, 10, 3.0, 1900) && !LearnHit(u, 0, 3000) && !LearnHit(u, 8, 1901) && LearnHit(u, 7, 1901) == 7); CHECK(LearnSee(u, 8, 20, 4.0, 1916) && !LearnHit(u, 7, 1920));
}
static void Words() {  // every art of every weapon says how it is done, on every kind of controls, in one line
    size_t most = 0;
    for (int show = 1; show <= 3; ++show) { const Combos c = TestCombos(show); for (const FullArt& a : kFull) { if (!a.command) continue; char t[96]; MoveKeys(c, a, t, sizeof t); CHECK(t[0] && !std::strstr(t, "%")); if (std::strlen(t) > most) most = std::strlen(t); CHECK(MvCommandKnown(a.command)); } }
    const Combos c = TestCombos(2); char t[96]; MoveKeys(c, *FullArtOf(0xB953), t, sizeof t); CHECK(!std::strcmp(t, "X, then Y (Mid or Low Stance)")); MoveKeys(Combos{}, *FullArtOf(0xB953), t, sizeof t); CHECK(!t[0]);
    std::printf("  the longest way to do a move: %d letters\n", (int)most); CHECK(most < 90);
}
int main() { Start(); Pace(); Shown(); Words(); std::printf("rl_learn: %d checks, %d failed\n", checks, bad); return bad != 0; }
