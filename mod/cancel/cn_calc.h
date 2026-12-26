// cn_calc.h - the rules of Cancel, without the game: which key of a move is let through, when the mod stays out of the way, and what the
// menu says. Test: tests/cn_calc_test.c.
#ifndef CN_CALC_H
#define CN_CALC_H
#include <stdint.h>
#include <string.h>

// What a move can lead to: the first number of a "key" is the action it starts. These are the player's three.
enum { CN_DODGE, CN_MIST, CN_BLOCK, CN_KINDS };
#define CN_ACT_DODGE 1050
#define CN_ACT_BLOCK 1071
#define CN_ACT_MIST 1698
static inline int CnKind(unsigned action) { return action == CN_ACT_DODGE ? CN_DODGE : action == CN_ACT_MIST ? CN_MIST : action == CN_ACT_BLOCK ? CN_BLOCK : -1; }
static inline int CnWants(unsigned action, unsigned mask) { const int k = CnKind(action); return k >= 0 && (mask >> k & 1); }
static inline unsigned CnMask(int dodge, int mist, int block) { return (dodge ? 1u << CN_DODGE : 0) | (mist ? 1u << CN_MIST : 0) | (block ? 1u << CN_BLOCK : 0); }

// The two places in the game's key scan, as they are when nobody has changed them. b = the first one.
#define CN_GATE2 0x8B       // from the first place to the second
#define CN_GATES 0xAA       // bytes looked at from the first place on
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
