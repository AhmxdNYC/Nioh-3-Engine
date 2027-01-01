// cn_calc.h - the rules of Cancel, without the game: which key of a move is let through, when the mod stays out of the way, and what the
// menu says. Test: tests/cn_calc_test.c.
#ifndef CN_CALC_H
#define CN_CALC_H
#include <stdint.h>
#include <string.h>

// What a move can lead to: the first number of a "key" is the action it starts. None of these is a move itself: each has keys of its own
// that pick the move, by stick and stance. What they lead to, for every weapon: tests/cn_moves_test.py.
enum { CN_DODGE, CN_MIST, CN_BLOCK, CN_KINDS };
#define CN_ACT_DODGE 1050  // dodges only
#define CN_ACT_PULSE 1071  // Ninja: Mist. Samurai: the Ki Pulse
#define CN_ACT_GUARD 1698  // guard and deflect, but also whatever else is pressed: attack, item, jump, weapon, style
#define CN_ACT_HOLD 1012   // the guard alone, for as long as the button is held; the only one Ninja has
static inline int CnKind(unsigned action, int ninja) {
    return action == CN_ACT_DODGE ? CN_DODGE : action == CN_ACT_GUARD ? CN_BLOCK : !ninja ? -1 : action == CN_ACT_PULSE ? CN_MIST : action == CN_ACT_HOLD ? CN_BLOCK : -1;
}
static inline int CnWants(unsigned action, int ninja, unsigned mask) { const int k = CnKind(action, ninja); return k >= 0 && (mask >> k & 1); }

// A key, by byte: 10, 12, 14 its up to three inputs, 16 how the first is pressed (0 held, 1 pressed), 20 five conditions, 2A which of them
// are turned round. Conditions that only say "not yet": the Ki Pulse's time, dodge's, attack's and guard's, and "the next move is already
// chosen". Everything else a key asks for (a skill, an effect, not in the air) is the game's rule and stays.
#define CN_KEY_SIZE 0x80
static inline int CnNotYet(unsigned cond) { return cond == 0x43 || cond == 0x47 || cond == 0x48 || cond == 0x7D; }
static inline int CnLiftTime(uint8_t* key) {  // on a copy. How many were taken out
    int n = 0;
    for (int i = 0; i < 5; ++i) {
        uint16_t c;
        memcpy(&c, key + 0x20 + 2 * i, 2);
        if (!CnNotYet(c) || (key[0x2A] >> i & 1)) continue;
        memset(key + 0x20 + 2 * i, 0xFF, 2);
        ++n;
    }
    return n;
}
// Mist's keys ask for one more, the Ki window (2EF): Ki to win back, and its time of half a second runs. The game opens it at a set point near
// the attack's end, so it is a "not yet" as well, but the only thing that keeps Mist out of walking, guarding and of a Mist before. So it is
// given up only in a move that gives Ki back (its row says so: attacks do), with Ki left; and the game's own "on the ground" (0), which its
// jump asks for, is asked instead. How much there is to win back says nothing: the game opens the window with 0 as well (by a flag), and a
// refill takes it away.
#define CN_COND_WINDOW 0x2EF
#define CN_COND_GROUND 0
static inline int CnAttack(unsigned back, float ki) { return back > 0 && ki > 0.f; }
static inline int CnLiftWindow(uint8_t* key) {  // on a copy. How many were swapped
    int n = 0;
    for (int i = 0; i < 5; ++i) {
        uint16_t c;
        memcpy(&c, key + 0x20 + 2 * i, 2);
        if (c != CN_COND_WINDOW || (key[0x2A] >> i & 1)) continue;
        c = CN_COND_GROUND;
        memcpy(key + 0x20 + 2 * i, &c, 2);
        ++n;
    }
    return n;
}
// A Mist or guard this mod let through goes on to the plain Mist, guard or deflect only: keys of the stick, of the guard button alone, or of
// no button, and none that belongs to a skill (Mist skills are attacks, Demon Dance for one).
static inline int CnOwnKey(const uint8_t* key) {
    uint16_t in[2];
    uint32_t skill;
    memcpy(in, key + 0x10, sizeof in);
    memcpy(&skill, key + 0x3C, sizeof skill);
    return skill == ~0u && in[1] == 0xFFFF && (in[0] == 0xFFFF || in[0] == 0x05 || in[0] == 0x10 || (in[0] >= 0x1F && in[0] <= 0x23));
}
static inline unsigned CnMask(int dodge, int mist, int block) { return (dodge ? 1u << CN_DODGE : 0) | (mist ? 1u << CN_MIST : 0) | (block ? 1u << CN_BLOCK : 0); }

// The two places in the game's key scan, as they are when nobody has changed them. b = the first one.
#define CN_GATE2 0x8B       // from the first place to the second
#define CN_GATES 0xAA       // bytes looked at from the first place on
#define CN_BUTTON (-0x17)   // the call that asks for the button, before the first place
#define CN_RET1 0x06        // where the two calls return to
#define CN_RET2 0xA3
static inline int CnStock(const uint8_t* b) {
    static const uint8_t one[] = {0xFF, 0x90, 0x28, 0x01, 0, 0, 0x84, 0xC0, 0x0F, 0x84};  // call [table+128]; test al,al; jz
    static const uint8_t two[] = {0x80, 0x7D, 0x19, 0x02, 0x75, 0x16, 0x48, 0x8B, 0x06, 0x45, 0x8A, 0xC6, 0x48, 0x8B, 0xD5, 0x48, 0x8B, 0xCE,
        0xFF, 0x90, 0xF0, 0, 0, 0, 0x85, 0xC0, 0x74};  // kind of key 2? then call [table+F0]; test eax,eax; jz
    return !memcmp(b, one, sizeof one) && !memcmp(b + CN_GATE2, two, sizeof two);
}

enum { CNS_ON, CNS_NONE, CNS_PAUSED, CNS_WAIT, CNS_NOPLACE, CNS_OTHER, CNS_REFUSED, CNS_NOPLAYER, CNS_N };
// places, hook: 0 = not yet, 1 = there, -1 = no
typedef struct { unsigned mask; int paused, places, other, hook, player; } CnIn;
static inline int CnState(const CnIn* i) {
    if (i->other) return CNS_OTHER;
    if (i->places < 0) return CNS_NOPLACE;
    if (i->hook < 0) return CNS_REFUSED;
    if (!i->mask) return CNS_NONE;
    if (i->paused) return CNS_PAUSED;
    if (!i->places || !i->hook) return CNS_WAIT;
    return i->player ? CNS_ON : CNS_NOPLAYER;
}
// the line on the mod's tab, what its page says about it, and the log's line
static inline const char* CnTitle(int s) {
    static const char* const t[CNS_N] = {"Status: on", "Status: nothing is switched on", "Status: paused with the hotkey", "Status: starting", "Status: not on this game version",
        "Status: off, the other Cancel mod is on", "Status: off, another mod is in the way", "Status: on, waiting for your character"};
    return s >= 0 && s < CNS_N ? t[s] : "Status";
}
static inline const char* CnWhy(int s, int line) {
    static const char* const t[CNS_N][2] = {
        {"Your attacks can be cancelled into what is on above.", "Only you: enemies and helpers cannot."},
        {"Turn on Dodge, Mist or Block.", ""},
        {"Press the hotkey again to go on.", ""},
        {"The game is still loading its code.", ""},
        {"This mod does not know this game version.", "It changes nothing. All other mods still work."},
        {"cancel.asi does the same, so this one does nothing.", "Turn that one off in Mod Forge to use this one."},
        {"Another mod has changed the same place.", "This mod changes nothing."},
        {"It starts once your character is there.", ""}};
    return s >= 0 && s < CNS_N && line >= 0 && line < 2 ? t[s][line] : "";
}
#endif
