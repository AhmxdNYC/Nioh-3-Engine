// rl_moves_calc.h - Roguelike: the moves on the screen in a fight ("Moves"): what the player has on now and the button for it. What stands in it, in which order, and
// what is left out when there is more than fits. The buttons are the player's own (rl_moves_game.h reads them); a command nobody has proven has no line at all, never
// a guessed button. Pure; drawn by rl_moves_draw.h; tests: tests/rl_moves_test.cpp.
#pragma once
#include <cstdio>
#include <cstring>
#include "../common/button_shapes/button_codes.h"
#include "rl_combo_calc.h"

namespace rl {

// ---- the actions whose buttons are shown, by the game's own numbers for them (its action table, as kKeyId in rl_kit_keys.h; the names are the game's) ----
enum MvAct : int { kMvStrong = 0, kMvQuick, kMvDodge, kMvGuard, kMvArt1, kMvArt2, kMvStance, kMvItem, kMvSpirit1 = kMvItem + 4, kMvSpirit2, kMvBurst, kMvNin, kMvSheathe = kMvNin + 6, kMvHigh, kMvMid, kMvLow, kMvActs };
static const uint32_t kMvKeyId[kMvActs] = {0x0F, 0x5B, 0x3B, 0x4E, 0x5E, 0x73, 0x72,  // as KeyAct
                                           0x38, 0x15, 0x03, 0x0E,                    // Item Shortcut 1..4 = quick slot 0..3 of the set that is on: Up, Left, Right, Down
                                           0x6E, 0x07, 0x37,                          // Guardian Spirit Skill 1, 2, Burst Break
                                           0x66, 0x4B, 0x18, 0x4F, 0x57, 0x3A,        // Ninjutsu 1..6. A controller has no buttons of its own for 4..6: then they have no line
                                           0x7C, 0x39, 0x68, 0x01};                   // Sheathe / Draw Your Sword, High, Mid, Low Stance
//     // Ninjutsu 1..6. A controller has no buttons of its own for 4..6: then they have no line
struct MvKey { uint16_t code; char word[14]; };       // code CT_NONE: a key cap with this word on it
struct MvBind { uint8_t have, two; MvKey shift, key; };  // two: shift is held with it
struct MvKeys { MvBind of[kMvActs]; int style; };     // style: 0 Xbox, 1 PlayStation, 2 Nintendo

inline uint16_t MvPadCode(uint32_t code) {  // the game's number of a controller's button -> ours
    static const struct { uint16_t game, ours; } k[] = {{0x7A, CTB_X}, {0x30, CTB_Y}, {0x32, CTB_A}, {0x21, CTB_B}, {0x58, CTB_LB}, {0x02, CTB_RB}, {0x1A, CTB_LT}, {0x64, CTB_RT}, {0x71, CTB_L3},
                                                        {0x22, CTB_R3}, {0x2F, CTB_UP}, {0x3A, CTB_DOWN}, {0x54, CTB_LEFT}, {0x1D, CTB_RIGHT}};
    for (const auto& i : k) if (i.game == code) return i.ours;
    return CT_NONE;
}
inline uint16_t MvMouseCode(uint32_t code) {
    static const struct { uint16_t game, vk; } k[] = {{0xB5, 1}, {0x0B, 2}, {0x12B, 4}, {0x1AB, 5}, {0x44, 6}};
    for (const auto& i : k) if (i.game == code) return (uint16_t)(CT_KEY | i.vk);
    return CT_NONE;
}
inline uint16_t MvVkCode(int vk) {  // a key our button pictures know; the arrow keys look like the d-pad
    char t[24];
    if (vk >= 0x25 && vk <= 0x28) { static const uint16_t k[4] = {CTB_LEFT, CTB_UP, CTB_RIGHT, CTB_DOWN}; return k[vk - 0x25]; }
    if (vk == 0x10) vk = 0xA0; else if (vk == 0x11) vk = 0xA2; else if (vk == 0x12) vk = 0xA4;
    return vk > 0 && vk < 256 && CtButtonName((uint16_t)(CT_KEY | vk), t, sizeof t) ? (uint16_t)(CT_KEY | vk) : (uint16_t)CT_NONE;
}
inline bool MvKeyOf(MvKey* k, uint16_t code, const char* word) {  // word: for a key without a picture of its own; none either = not known
    std::memset(k, 0, sizeof *k);
    k->code = code;
    if (code == CT_NONE) { if (!word[0] || std::strlen(word) >= sizeof k->word) return false; std::memcpy(k->word, word, std::strlen(word)); }
    return true;
}

// ---- what the game says now ----
constexpr int kMvArts = 48, kMvItems = 4, kMvNins = 6, kMvLines = 8, kMvToks = 8;
struct MvArt { char name[40]; uint16_t command, id; uint8_t page, next; };  // id: the art itself, also for a level or another form of it; next: the button of its follow-up (KeyAct + 1), 0 = none; page: bits High 1, Mid 2, Low 4, Ninja 8: where it lies on its button now
struct MvUse { char name[40]; int uses; };                                // name "" = none there, or one we have no name for; uses below 0 = not known
struct MvNow { int style, weapon, stance; int arts; MvArt art[kMvArts]; MvUse item[kMvItems], nin[kMvNins]; uint8_t spirit, burst, flow; uint16_t doing; MvKeys keys; };  // flow: MvFlow, what he is in the middle of; doing: the art that is on, 0 = none; compared byte by byte: memset first. weapon, stance -1 = not known
enum MvFlow : int { kMvfQuick = 1, kMvfStrong = 2, kMvfDodge = 4, kMvfAttack = 8 };  // the move that is on; Attack: any of them that strikes
// does this command follow right now on what he is doing
inline bool MvFollows(int command, int flow) {
    switch (command) {
        case 5: case 35: case 36: return (flow & kMvfQuick) != 0;
        case 6: return (flow & kMvfStrong) != 0;
        case 24: return (flow & kMvfDodge) != 0;
        case 1: case 2: case 23: case 7: case 60: case 61: return (flow & kMvfAttack) != 0;
        default: return false;
    }
}
// The game's stance number -> the page of its skill table, as the game itself turns one into the other: 0 High, 1 Mid, 2 Low, 8 = the Ninja style
inline int MvPage(int stance) { return stance >= 0 && stance <= 2 ? stance : stance == 8 ? 3 : -1; }
inline const char* MvPageName(int page) { static const char* const k[3] = {"High", "Mid", "Low"}; return page >= 0 && page < 3 ? k[page] : ""; }

// ---- the picture ----
enum MvTokKind : uint8_t { kMvtNone = 0, kMvtKey, kMvtWith, kMvtThen, kMvtWord };  // With: the next key is pressed while the last one is held (no gap); Then: one after the other
struct MvTok { uint8_t kind; MvKey key; };                                 // kMvtWord: key.word
struct MvLine { MvTok tok[kMvToks]; int n; char name[40], note[32]; uint8_t dim, rule, lit; };  // rule: a thin line above it; lit: it works right now, on top of what he is doing
struct MvPic { char weapon[32], stance[16]; MvLine line[kMvLines]; int n, style; MvLine big; char bigNote[64]; uint8_t bigWait; };  // big: the move he is learning (rl_learn_show_calc.h), n 0 = none; bigWait: it needs another stance first; compared byte by byte: memset first

inline void MvPut(MvLine* l, int kind, const MvKey* k, const char* word) {
    if (l->n >= kMvToks) return;
    MvTok& t = l->tok[l->n++];
    t.kind = (uint8_t)kind;
    if (k) t.key = *k;
    if (word) { t.key.code = CT_NONE; snprintf(t.key.word, sizeof t.key.word, "%s", word); }
}
inline bool MvPress(MvLine* l, const MvBind& b) {
    if (!b.have) return false;
    if (b.two) { MvPut(l, kMvtKey, &b.shift, nullptr); MvPut(l, kMvtWith, nullptr, nullptr); }
    MvPut(l, kMvtKey, &b.key, nullptr);
    return true;
}
// The buttons of a Martial Art, by the command the game has for it: its number in the game's command table, whose own text for it says the same as the row here. false =
// not proven, or a button of it is not known
inline bool MvCommand(MvLine* l, int command, const MvKeys& k) {
    struct Row { uint8_t command; int8_t one, two; const char *before, *between, *after; bool then; };  // between: a word instead of "then"; then: the word before is an attack of its own
    static const Row rows[] = {
        {1, kMvHigh, -1, "attack", nullptr, nullptr, true}, {2, kMvMid, -1, "attack", nullptr, nullptr, true}, {23, kMvLow, -1, "attack", nullptr, nullptr, true},
        {3, kMvStrong, -1, "hold", nullptr, nullptr, false}, {5, kMvQuick, kMvStrong, nullptr, nullptr, nullptr, false}, {6, kMvStrong, kMvQuick, nullptr, nullptr, nullptr, false},
        {7, kMvDodge, -1, "attack, fwd +", nullptr, nullptr, false}, {9, kMvGuard, -1, "on stagger", nullptr, nullptr, false}, {14, kMvGuard, kMvDodge, nullptr, "+ hold", nullptr, false},
        {15, kMvStrong, -1, "enemy no Ki", nullptr, nullptr, false}, {16, kMvQuick, -1, "enemy no Ki", nullptr, nullptr, false}, {17, kMvSheathe, -1, "hold", nullptr, nullptr, false},
        {18, -1, -1, "with Ki Pulse", nullptr, nullptr, false}, {21, kMvStrong, -1, "if guarded", nullptr, nullptr, false}, {22, kMvGuard, -1, "before a hit", nullptr, nullptr, false},
        {24, kMvDodge, kMvStrong, nullptr, nullptr, nullptr, false}, {26, kMvStrong, -1, "when down", nullptr, nullptr, false}, {27, kMvQuick, -1, "running, hold", nullptr, nullptr, false},
        {29, kMvStrong, -1, "in air, hold", nullptr, nullptr, false}, {35, kMvQuick, kMvArt1, nullptr, nullptr, nullptr, false}, {36, kMvQuick, kMvArt2, nullptr, nullptr, nullptr, false},
        {40, kMvArt1, -1, nullptr, nullptr, nullptr, false}, {44, kMvStrong, -1, "side +", nullptr, nullptr, false}, {45, kMvGuard, -1, "before a hit", nullptr, "+ forward", false},
        {46, kMvHigh, -1, "Ki Pulse", nullptr, nullptr, true}, {47, kMvMid, -1, "Ki Pulse", nullptr, nullptr, true}, {48, kMvLow, -1, "Ki Pulse", nullptr, nullptr, true},
        {49, kMvArt2, -1, nullptr, nullptr, nullptr, false}, {50, kMvQuick, -1, "Deflect", nullptr, nullptr, true}, {52, kMvStrong, -1, "in air, side+", nullptr, nullptr, false},
        {53, kMvArt1, -1, "in air", nullptr, nullptr, false}, {54, kMvArt2, -1, "in air", nullptr, nullptr, false}, {60, kMvStance, -1, "attack", nullptr, nullptr, true},
        {61, kMvStance, -1, "attack", nullptr, "+ forward", true}};
    for (const Row& r : rows) {
        if (r.command != command) continue;
        if ((r.one >= 0 && !k.of[r.one].have) || (r.two >= 0 && !k.of[r.two].have)) return false;
        if (r.before) MvPut(l, kMvtWord, nullptr, r.before);
        if (r.then) MvPut(l, kMvtThen, nullptr, nullptr);
        if (r.one >= 0) MvPress(l, k.of[r.one]);
        if (r.two >= 0) { if (r.between) MvPut(l, kMvtWord, nullptr, r.between); else MvPut(l, kMvtThen, nullptr, nullptr); MvPress(l, k.of[r.two]); }
        if (r.after) MvPut(l, kMvtWord, nullptr, r.after);
        return true;
    }
    return false;
}
// "then X" for an art with a follow-up: only when it fits whole, else the art stands there without it
inline void MvFollow(MvLine* l, int next, const MvKeys& k) {
    if (next < 1 || next > kKeyActs || !k.of[next - 1].have || l->n + 2 + (k.of[next - 1].two ? 2 : 0) > kMvToks) return;
    MvPut(l, kMvtThen, nullptr, nullptr); MvPress(l, k.of[next - 1]);
}
inline bool MvCommandKnown(int command) {
    MvLine l; std::memset(&l, 0, sizeof l); MvKeys k; std::memset(&k, 0, sizeof k);
    for (MvBind& b : k.of) b.have = 1;
    return MvCommand(&l, command, k);
}

struct MvList { MvLine l[kMvArts + kMvItems + kMvNins + 2]; uint8_t group[kMvArts + kMvItems + kMvNins + 2], rank[kMvArts + kMvItems + kMvNins + 2]; int n; };
inline MvLine* MvNew(MvList* q, int group, int rank) { MvLine* l = &q->l[q->n]; std::memset(l, 0, sizeof *l); q->group[q->n] = (uint8_t)group; q->rank[q->n] = (uint8_t)rank; ++q->n; return l; }
// Top to bottom: the arts that work in this stance (all of them, with their stances, only while the stance is not known), what lies on the d-pad, ninjutsu, Guardian Spirit. More than fits: three arts stay in any
// case, then the things he uses up, then the Guardian Spirit, then the other arts.
inline void MvCompose(const MvNow& w, MvPic* p) {
    static MvList q;  // one thread draws
    std::memset(p, 0, sizeof *p); q.n = 0;
    p->style = w.keys.style;
    const int page = MvPage(w.stance); const bool ninja = w.style == 1;
    if (w.weapon >= 0) snprintf(p->weapon, sizeof p->weapon, "%s", WeaponName(w.weapon));
    if (!ninja && page >= 0 && page < 3) snprintf(p->stance, sizeof p->stance, "%s Stance", MvPageName(page));
    int arts = 0;
    for (int i = 0; i < w.arts && i < kMvArts; ++i) {
        const MvArt& a = w.art[i]; const int in = a.page & (ninja ? 8 : 7);
        if (!in || !(ninja || page < 0 || (in >> page & 1))) continue;
        MvLine* l = MvNew(&q, 0, arts < 3 ? 0 : 3);
        if (!MvCommand(l, a.command, w.keys)) { --q.n; continue; }
        MvFollow(l, a.next, w.keys);
        ++arts;
        snprintf(l->name, sizeof l->name, "%s", a.name);
        l->lit = MvFollows(a.command, w.flow) || (a.next && a.id && a.id == w.doing);
        if (ninja || in == 7 || page >= 0) continue;
        int n = 0; for (int s = 0; s < 3; ++s) if (in >> s & 1) n += snprintf(l->note + n, sizeof l->note - (size_t)n, "%s%s", n ? " or " : "", MvPageName(s));
        snprintf(l->note + n, sizeof l->note - (size_t)n, " Stance");
    }
    const auto use = [&](const MvUse& u, int act) {
        if (!u.name[0] || !w.keys.of[act].have) return;
        MvLine* l = MvNew(&q, 1, 1);
        MvPress(l, w.keys.of[act]);
        snprintf(l->name, sizeof l->name, "%s", u.name);
        if (u.uses >= 0) snprintf(l->note, sizeof l->note, "%d", u.uses > 999 ? 999 : u.uses);
        l->dim = u.uses == 0;
    };
    for (int i = 0; ninja && i < kMvNins; ++i) use(w.nin[i], kMvNin + i);
    for (int i = 0; i < kMvItems; ++i) use(w.item[i], kMvItem + i);
    const MvBind &s1 = w.keys.of[kMvSpirit1], &s2 = w.keys.of[kMvSpirit2];
    if (w.spirit && s1.have && s2.have) {
        MvLine* l = MvNew(&q, 1, 2);
        MvPress(l, s1); MvPut(l, kMvtWord, nullptr, "or");
        if (s2.two && s1.two && s1.shift.code == s2.shift.code && !std::strcmp(s1.shift.word, s2.shift.word)) MvPut(l, kMvtKey, &s2.key, nullptr); else MvPress(l, s2);
        snprintf(l->name, sizeof l->name, "Guardian Spirit");
    }
    if (w.burst && w.keys.of[kMvBurst].have) { MvLine* l = MvNew(&q, 1, 2); MvPress(l, w.keys.of[kMvBurst]); snprintf(l->name, sizeof l->name, "Burst Break"); }
    for (int left = q.n; left > kMvLines; --left) {  // the least needed goes, the last of its kind first
        int out = -1; for (int i = 0; i < q.n; ++i) if (q.rank[i] != 255 && (out < 0 || q.rank[i] >= q.rank[out])) out = i;
        q.rank[out] = 255;
    }
    int was = -1;
    for (int i = 0; i < q.n; ++i) {
        if (q.rank[i] == 255) continue;
        p->line[p->n] = q.l[i];
        p->line[p->n].rule = p->n && was != q.group[i];
        was = q.group[i]; ++p->n;
    }
}

}  // namespace rl
