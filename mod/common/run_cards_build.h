// run_cards_build.h - the run's cards (Boss Rush "Run picks", Roguelike), game side of the cards that look at how the player fights: which weapon is in hand, the style and stance
// (common/weapon_hand.h, common/player_style.h), the move that is on (the Frames tool and common/move_names). Reads, and three things that are written, all to
// the character that is there now and never to the save: the style change is asked for as the game's own script does, the game's "no style change" switch is
// held and put back, the ninjutsu uses are filled. The rules: run_cards_build_calc.h.
// Included inside the mod's namespace, before run_cards_game.h (which says what the mod brings).
AoOffs g_pkAo;                         // where the current move is; written once, before g_pkFacts
std::atomic<uint32_t> g_pkFacts{0};    // n3run::PickNeed bits of what was found
uint32_t g_pkStanceOff = 0;
std::atomic<int> g_pkArm{-1};          // the worker: weapon in hand, as key << 8 | weapon; -1 = not known
struct PkHandNow { int style = -1, place = 0, stance = -1; };
__attribute__((noinline)) PkHandNow PkHand(uint64_t me) {  // any thread
    PkHandNow h;
    uint64_t st = 0, comp = 0, ctrl = 0;
    const CtHandOffs& o = g_ctHand;
    if (!(g_pkFacts.load() & n3run::kPnHand) || !me || !Rd64(me + o.status, &st) || !st) return h;
    __try {
        const uint32_t set = *(const volatile uint32_t*)(st + o.style);
        if (set > 1) return h;
        h.place = *(const volatile uint8_t*)(st + (uint64_t)set * o.stride + o.second) ? 0 : 1;
        h.style = *(const volatile uint32_t*)(st + o.now) != 0;
        if (g_pkStanceOff && Rd64(me + 0x3B0, &comp) && comp && Rd64(comp + 8, &ctrl) && ctrl) h.stance = *(const volatile int32_t*)(ctrl + g_pkStanceOff);
    } __except (EXCEPTION_EXECUTE_HANDLER) { h.style = -1; }
    return h;
}
void PkFactsFind() {  // the worker, once, when the first run with picks begins: a few searches of the game's code
    static bool done;
    if (done) return;
    done = true;
    int n[ANS_N];
    uint32_t got = 0;
    if (AoFindOffsets(&g_pkAo, n)) got |= n3run::kPnAct;
    CtHandFind();
    if (g_ctHandOk > 0) got |= n3run::kPnHand;
    GrPat p;
    const uint8_t* at = nullptr;
    if (GrParse(kCtStancePat, &p) && GrScan(&p, &at) == 1) g_pkStanceOff = CtStanceOff(at);
    if (g_pkStanceOff && g_ctHandOk > 0) got |= n3run::kPnStance;
    const int can = N3PsFind();
    if ((can & 1) && g_ctHandOk > 0 && N3EventSceneCheck() == 1) got |= n3run::kPnStyle;
    if (can & 2) got |= n3run::kPnPouch;
    g_pkFacts.store(got);
    Log(RUN_CARDS_OWNER ": run picks, the player's build: move %d, weapon in hand %d, stance %d, style %d, ninjutsu uses %d (1 = found)", !!(got & n3run::kPnAct), !!(got & n3run::kPnHand), !!(got & n3run::kPnStance), !!(got & n3run::kPnStyle), !!(got & n3run::kPnPouch));
}
void PkArmTick(uint64_t now) {  // the worker: which weapon that is; again when it changes, and every 2 s
    static AoTables tabs;
    static int key = -1;
    static uint64_t next = 0;
    const PkHandNow h = PkHand(PlayerChar());
    if (h.style < 0) return;
    const int k = h.style * 2 + h.place;
    if (k == key && now < next) return;
    if (k != key) AoTablesReset(&tabs);
    const int w = CtHandWeapon(&g_pkAo, &tabs);
    next = now + (w < 0 ? 300 : 2000);
    if (k != key && w >= 0) Log(RUN_CARDS_OWNER ": weapon in hand: %s", AoWeaponName(w));
    key = w >= 0 ? k : -1;
    g_pkArm.store(w >= 0 ? k << 8 | w : -1);
}
uint32_t PkWeapons() {  // the worker: every weapon he carries (four at most), a bit for each type; 0 = not known
    static AoTables tabs;
    uint32_t all = 0;
    PkFactsFind();
    const uint32_t need = n3run::kPnAct | n3run::kPnHand;
    if ((g_pkFacts.load() & need) != need) return 0;
    AoTablesReset(&tabs);
    for (int i = 0; i < 4; ++i) { const int w = CtSetWeapon(&g_pkAo, &tabs, i); if (w >= 0 && w < 16) all |= 1u << w; }
    return all;
}
int PkArmOf(int key) { const int v = g_pkArm.load(); return v >= 0 && v >> 8 == key ? v & 255 : -1; }

// ---- the move that is on (game thread) ----
struct PkAct { uint32_t act = AO_ACT_NONE, word = 0, id = 0; double t0 = -2.0; int tries = 0; bool read = false; int hits = 0; };
PkAct g_pkAct;
const PkAct* PkActNow(const N3FramesApi* f) {  // nullptr = not known (yet)
    if (!f || !(g_pkFacts.load() & n3run::kPnAct)) return nullptr;
    const FmSlot& p = static_cast<const FmSlot*>(f->fp)[N3FR_PLAYER];
    if (!p.valid || p.run.act == AO_ACT_NONE) return nullptr;
    PkAct& a = g_pkAct;
    if (p.run.act != a.act || p.run.t0 != a.t0) { a = PkAct(); a.act = p.run.act; a.t0 = p.run.t0; }
    a.hits = p.run.hits;
    if (!a.read && a.tries < 3) {
        uint32_t id = 0; uintptr_t row = 0;
        ++a.tries;
        a.read = AoReadRow(&g_pkAo, p.ctrl, a.act, &a.word, &id, &row) != 0;
        a.id = a.read ? id : a.act;
        if (!a.read) a.word = 0x80000000u;  // no skill
    }
    return a.read || a.tries >= 3 ? &a : nullptr;
}
#include "seal_acts.h"
bool PkThrows(uint32_t act) { return N3SealThrow(act) || N3SealGoesOn(act); }  // a soul core is thrown

// ---- the style (game thread) ----
n3run::PickStyle g_pkStyle;
volatile LONG g_pkStyleHeld = 0;   // something is still to be given back
volatile LONG g_pkCalm = 0;        // the worker: no trip, menu, pause or load
volatile LONG g_pkRunOn = 0;       // the worker: a run with picks is on, offline
void PkStyleTick(uint64_t me, const n3run::PickBuildFx& b, bool fight, uint64_t ms, int dt) {
    const int want = !fight ? -1 : b.ronin || b.last ? 0 : b.shadow ? 1 : -1;
    const int64_t part = fight && b.restless ? (int64_t)(ms / n3run::kFlipMs) : -1;
    if (want < 0 && part < 0 && !n3run::PickStyleBusy(g_pkStyle)) return;
    const int was = g_pkStyle.start;
    const n3run::PickStyleDo d = n3run::PickStyleStep(g_pkStyle, me, N3PsStyle(me), N3PsSeal(me, -1), want, part, g_pkCalm && !N3EventScene(), dt);
    if (d.lock >= 0) { N3PsSeal(me, d.lock); Log(RUN_CARDS_OWNER ": style change %s", d.lock ? "locked for this fight" : "is the player's again"); }
    if (d.ask) {
        const int ok = N3PsAsk(me);
        static int lines;
        if (lines++ < 200) Log(RUN_CARDS_OWNER ": asked for the other style (now %d, wanted %d, part %d): %d", N3PsStyle(me), want, (int)part, ok);
    }
    if (was >= 0 && g_pkStyle.start < 0) Log(RUN_CARDS_OWNER ": the player's own style is back (%d)", N3PsStyle(me));
    InterlockedExchange(&g_pkStyleHeld, n3run::PickStyleBusy(g_pkStyle));
}
