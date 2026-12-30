// choices.h - the few choices of the Enemy AI page, and when the overhaul keeps out of a fight. Pure: tests/ai/choices_test.c.
#pragma once
#include <string.h>
enum { AI_LIGHT = 0, AI_NORMAL = 1, AI_HARD = 2 };   // [AiMaster] Strength
typedef struct { int cap, bigCap, all; } AiNums;     // [GroupAI] MaxAttackers, MaxAttackersBig, AggressionAll
typedef struct { int strength, extras, ambushes, second; } AiChoice;
static int AiPick(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
// Normal = the numbers of the ini as they are. Light: one attacker less at a time and a quarter fewer attacks. Hard: one more, a quarter more.
static AiNums AiStrength(AiNums n, int s) {
    if (s == AI_LIGHT) { n.cap = AiPick(n.cap - 1, 1, 8); n.bigCap = AiPick(n.bigCap - 1, 1, 8); n.all = AiPick(n.all * 75 / 100, 25, 500); }
    else if (s == AI_HARD) { n.cap = AiPick(n.cap + 1, 1, 8); n.bigCap = AiPick(n.bigCap + 1, 1, 8); n.all = AiPick(n.all * 125 / 100, 25, 500); }
    return n;
}
// A run says itself whether its enemies are smart and how many attack at once (runmind_abi.h). Its rate comes on top of the ini's, the player's Strength does not count there.
static int AiWant(int mine, int asked, int askedOn) { return asked ? askedOn != 0 : mine; }
static AiNums AiRunNums(AiNums n, int cap, int bigCap, int rate) { n.cap = AiPick(cap, 1, 8); n.bigCap = AiPick(bigCap, n.cap, 8); n.all = AiPick(n.all * rate / 100, 25, 500); return n; }
// Boss modifiers are live: keep out? A full run that asks for smarter enemies wants them for its bosses too, as long as they have no rhythm of their own
static int AiTierOf(int mods, int asked, int rhythm) { return mods && (!asked || rhythm); }
// tier: a Boss Rush, One boss or Boss run fight with a difficulty runs. Its boss has a rhythm of its own, and two of them on one boss would fight each other
static int AiMayRun(int want, int modOn, int bossesKnown, int online, int tier) { return want && modOn && bossesKnown && !online && !tier; }
// a boss some mod put there, coming or alive (bosses_abi.h N3_BK_SPAWNED 1 / N3_BK_EXTERNAL 2; N3_BS_LOADING 1 / N3_BS_ALIVE 2)
static int AiOwnTag(const char* o) { return !strncmp(o, "FieldBoss", 9) || !strncmp(o, "EnemyAI", 7) || !strncmp(o, "AiMaster", 8); }   // a boss this mod put there is no mode
static int AiBossCounts(int kind, int state, const char* owner) { return (kind == 1 || kind == 2) && (state == 1 || state == 2) && !AiOwnTag(owner); }
// our own three sliders ([BossAI]) do nothing while the overhaul is chosen, also while it only keeps out of a fight
static int AiOverSliders(int ready, int running, int want, int tier) { return ready && (running || (want && tier)); }
// is the mode somebody speaks of only a boss of the game? said: 1 = "a mode is on" and nothing else; boss: one a mod summoned; active: bit 0 a session runs, bit 1 a boss is in a slot of the Training tool; match: a boss match is held (ai_host.h AiNative)
static int AiNativeSaid(int said, int boss, int fresh, int active, int match) { return said == 1 && !boss && fresh && active == 2 && !match; }
