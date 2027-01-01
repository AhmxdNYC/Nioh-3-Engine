// advanced_page.h - "Advanced" at the end of the Enemy AI tab: the rarely changed settings as a page of this mod ("page.EnemyAI", shared/page_kit.h). The main rows are in
// manifest.ini. Values are this mod's own ini; the page reads and writes through AdvIo, so the test runs the real page. The menu calls it from its render thread.
#pragma once
#include "../shared/page_kit.h"
#include "advanced_page_calc.h"
#include "../shared/abi/codes_abi.h"
typedef struct {
    int (*get)(const char* sec, const char* key, int def);
    void (*text)(const char* sec, const char* key, char* out, int cap);
    void (*put)(const char* sec, const char* key, const char* val);
    const N3CodesApi* codes; int32_t kind;       // the Menu tool's clipboard and its answers; NULL = no code rows
    int (*run)(void);                            // a Roguelike run is on and decides about the overhaul: 1 = on, 0 = off, -1 = no such run
    int (*travel)(void);                         // 1 = [Spawns] BossTravel is on (ai/map_travel.h); NULL = no such page
    void (*bosses)(N3PkSink* o); const char* (*go)(int boss);   // its rows; A on one: NULL = you go, else why not
} AdvIo;
#define ADV_WHITE 0x00DEE9EFu
#define ADV_DIM 0x007A848Au
#define ADV_YELLOW 0x0067B5E5u
#define ADV_CYAN 0x00B8C4CEu
#define ADV_GREEN 0x0078D58Cu
static AdvIo g_adv; static N3Pk g_advKit;
static void AdvSwitch(N3PkSink* o, int id, const char* label, int on, int used) { n3pk_row_vc(o, id, used ? ADV_WHITE : ADV_DIM, label, used ? on ? "[ON]" : "[OFF]" : "(not used)", used && on ? ADV_GREEN : ADV_DIM); }
static void AdvPctRow(N3PkSink* o, int id, const char* label, const char* key, int used) {
    char v[24]; snprintf(v, sizeof v, "< %d %% >", AdvPct(g_adv.get("BossAI", key, 100) - 10, 1)); n3pk_row_vc(o, id, used ? ADV_WHITE : ADV_DIM, label, used ? v : "(not used)", used ? ADV_CYAN : ADV_DIM); }
static int AdvSmart(void) { return g_adv.get("AiMaster", "Enable", 1) != 0; }
// do the three [BossAI] settings count now? Not while the overhaul plays the enemies: by the switch, or by a run that asks for it (enemyai.c g_ea_over follows the same)
static int AdvOver(int smart) { const int r = g_adv.run ? g_adv.run() : -1; return r >= 0 ? r : smart; }
static void AdvRows(N3Pk* k, int page, N3PkSink* o) {
    char c[64]; const int smart = AdvSmart(), over = AdvOver(smart); (void)k;
    if (page == ADV_PAGE_TRAVEL) { n3pk_title(o, "Travel to a boss"); if (g_adv.bosses) g_adv.bosses(o); return; }
    n3pk_title(o, "Advanced");
    n3pk_section(o, "Extra enemies");
    // the world: the master world everybody starts with, a world of its own code, or random (user 2026-12-28)
    const int rnd = g_adv.get("Spawns", "RandomSpawns", 0) != 0; g_adv.text("Spawns", "WorldCode", c, sizeof c); const char* w = rnd ? "random" : c[0] ? "your own" : "the master world";
    n3pk_note(o, ADV_CYAN, "Now: %s", w);
    AdvSwitch(o, ADV_RANDOM, "Random spawns", rnd, smart);
    AdvSwitch(o, ADV_KEEP, "Keep scrolls, crucibles, bases", g_adv.get("Spawns", "KeepFixed", 1) != 0, smart);
    AdvSwitch(o, ADV_SAME, "Same random spawns all session", g_adv.get("Spawns", "PersistSpawns", 0) != 0, smart && rnd);
    n3pk_row_vc(o, ADV_NEW, smart ? ADV_WHITE : ADV_DIM, "Make a new world", smart ? "A: new" : "(not used)", smart ? ADV_CYAN : ADV_DIM);
    n3pk_row_vc(o, ADV_MASTER, smart ? ADV_WHITE : ADV_DIM, "Back to the master world", smart ? rnd || c[0] ? "A: back" : "in use" : "(not used)", smart && (rnd || c[0]) ? ADV_CYAN : ADV_DIM);
    if (g_adv.codes) n3pk_row_vc(o, ADV_PASTE, smart ? ADV_WHITE : ADV_DIM, "Enter a code", smart ? "A: paste" : "(not used)", smart ? ADV_CYAN : ADV_DIM);
    g_adv.text("Spawns", "WorldCode", c, sizeof c); if (g_adv.codes) n3pk_row_vc(o, ADV_COPY, smart ? ADV_WHITE : ADV_DIM, "This world's code (A copies)", c[0] ? c : "master world", c[0] && smart ? ADV_CYAN : ADV_DIM);
    g_adv.text("Spawns", "CodeResult", c, sizeof c); if (smart && c[0]) n3pk_note(o, ADV_DIM, "Last code: %s", c);
    n3pk_section(o, "Attack timing, while Smarter enemies is off");
    AdvPctRow(o, ADV_COOL, "Attack cooldown", "AttackCooldownPct", !over);
    AdvPctRow(o, ADV_FOLLOW, "Follow-up timing", "AttackRecoveryPct", !over);
    AdvSwitch(o, ADV_GROUP, "Groups attack together", g_adv.get("BossAI", "GroupTurnsTogether", 0) != 0, !over);
    if (g_adv.travel && g_adv.travel()) { n3pk_section(o, "For testing"); n3pk_row_vc(o, ADV_TRAVEL, ADV_WHITE, "Travel to a boss", "A: open", ADV_CYAN); }
    n3pk_reset_row(o, k, 1);
}
// "Reset this page" (1) and this page's part of "Reset this mod" (0): shared/abi/reset_abi.h
static const struct { const char *sec, *key; int def; } kAdvReset[] = {
    {"Spawns", "PersistSpawns", 0}, {"Spawns", "RandomSpawns", 0}, {"Spawns", "KeepFixed", 1}, {"BossAI", "AttackCooldownPct", 100}, {"BossAI", "AttackRecoveryPct", 100}, {"BossAI", "GroupTurnsTogether", 0}};
static int32_t AdvDiffer(int32_t page) { int k = 0; (void)page; for (int i = 0; i < 6; ++i) k += g_adv.get(kAdvReset[i].sec, kAdvReset[i].key, kAdvReset[i].def) != kAdvReset[i].def; return k; }
static int32_t AdvReset(int32_t page) {
    (void)page;
    for (int i = 0; i < 6; ++i) if (g_adv.get(kAdvReset[i].sec, kAdvReset[i].key, kAdvReset[i].def) != kAdvReset[i].def) g_adv.put(kAdvReset[i].sec, kAdvReset[i].key, kAdvReset[i].def == 1 ? "1" : kAdvReset[i].def ? "100" : "0");
    return 0; }
static const N3ResetOwner kAdvOwner = {sizeof kAdvOwner, 0, "EnemyAI", "Enemy Encounters", "Your world code stays.", AdvDiffer, AdvReset, NULL};
static void AdvFlipOf(const char* sec, const char* key, int def, uint32_t a) { const int v = g_adv.get(sec, key, def) != 0; g_adv.put(sec, key, (a == N3PG_LEFT ? 0 : a == N3PG_RIGHT ? 1 : !v) ? "1" : "0"); }
static void AdvFlip(const char* sec, const char* key, uint32_t a) { AdvFlipOf(sec, key, 0, a); }
static void AdvAct(N3Pk* k, int page, int id, uint32_t a) {
    const int smart = AdvSmart();
    if (id == ADV_TRAVEL) { if (a == N3PG_ACCEPT) n3pk_push(k, ADV_PAGE_TRAVEL); return; }
    if (page == ADV_PAGE_TRAVEL) { if (a == N3PG_ACCEPT && id >= ADV_BOSS && g_adv.go) { const char* why = g_adv.go(id - ADV_BOSS); if (why) n3pk_toast(k, ADV_YELLOW, "%s", why); else n3pk_close_menu(k); } return; }
    const int run = g_adv.run ? g_adv.run() : -1;
    if (id >= ADV_COOL ? AdvOver(smart) : !smart) { n3pk_toast(k, ADV_YELLOW, id >= ADV_COOL && run == 1 ? "Not used in this run: its enemies are the smarter ones. Your values are back after it." : smart ? "Not used while Smarter enemies is on." : "Not used while Smarter enemies is off."); return; }
    if (id == ADV_SAME) { if (!g_adv.get("Spawns", "RandomSpawns", 0)) { n3pk_toast(k, ADV_YELLOW, "Only for random spawns: a world is the same all the time."); return; } AdvFlip("Spawns", "PersistSpawns", a); }
    else if (id == ADV_RANDOM) AdvFlip("Spawns", "RandomSpawns", a);
    else if (id == ADV_KEEP) AdvFlipOf("Spawns", "KeepFixed", 1, a);
    else if (id == ADV_GROUP) AdvFlip("BossAI", "GroupTurnsTogether", a);
    else if (id == ADV_COOL || id == ADV_FOLLOW) {
        const char* key = id == ADV_COOL ? "AttackCooldownPct" : "AttackRecoveryPct"; char v[12];
        snprintf(v, sizeof v, "%d", AdvPct(g_adv.get("BossAI", key, 100), a == N3PG_LEFT ? -1 : a == N3PG_RIGHT ? 1 : 0)); g_adv.put("BossAI", key, v);
    } else if (a != N3PG_ACCEPT) return;
    else if (id == ADV_NEW) { g_adv.put("Spawns", "NewWorldCode", "1"); n3pk_toast(k, ADV_CYAN, "A new world, from the next rest, death or warp on."); }
    else if (id == ADV_MASTER) { g_adv.put("Spawns", "MasterWorld", "1"); n3pk_toast(k, ADV_CYAN, "The master world, from the next rest, death or warp on."); }
    else if (id == ADV_PASTE) {
        static wchar_t w[1024]; char c[ADV_CODES], why[200];
        if (!g_adv.codes) return;
        if (!g_adv.codes->clip_get(w, 1024)) w[0] = 0;
        if (g_adv.codes->explain(g_adv.kind, w, why, sizeof why) || !AdvCodes(w, c, sizeof c)) { n3pk_toast(k, ADV_YELLOW, "%s", why); return; }
        g_adv.put("Spawns", "EnterCode", c); n3pk_toast(k, ADV_CYAN, "%.60s: the answer comes in a second, below.", c);
    } else if (id == ADV_COPY) {
        char c[64]; g_adv.text("Spawns", "WorldCode", c, sizeof c); char* gap = strchr(c, ' '); if (gap) *gap = 0;
        if (c[0] && g_adv.codes && g_adv.codes->clip_put(c)) n3pk_toast(k, ADV_CYAN, "%s copied.", c); else n3pk_toast(k, ADV_YELLOW, c[0] ? "The clipboard is busy, try again." : "You are in the master world: everybody has it.");
    }
}
static const char* AdvHelp(N3Pk* k, int page, int id) {
    (void)k; if (page == ADV_PAGE_TRAVEL) return "A: you go there with the game's own fast travel, about 15 m from him. For a boss of a mission be in that mission. The game saves after it, as after every journey.";
    switch (id) {
    case ADV_TRAVEL: return "A list of the new and the swapped bosses. Or open the game's map, put the cursor on a mark or any place and press Insert.";
    case ADV_RANDOM: return "OFF: every extra enemy and ambush has its fixed place, the same for everybody. ON: rolled again after every rest, death or warp.";
    case ADV_KEEP: return "ON: battle scrolls, missions, all crucibles and enemy bases stay as in the master world, whatever you choose above. OFF: they change too.";
    case ADV_SAME: return "ON: random groups and crucibles keep their extra enemies until you close the game. OFF: they are rolled again after a rest, death or warp.";
    case ADV_NEW: return "Another world: new extra enemies and ambushes everywhere, then the same after every rest. It has a code you can share.";
    case ADV_MASTER: return "The world the mod comes with: random spawns off, scrolls, crucibles and bases fixed, no code.";
    case ADV_PASTE: return "Takes the code you copied (Ctrl + C). A world code (W...) is that player's world, an encounter code (E...) fixes that one group.";
    case ADV_COPY: return "The code of the world you play now. Share it, and others meet the same extra enemies.";
    case ADV_COOL: return "100 = normal. 50 = attacks come back twice as soon, 200 = calmer. Bosses only. A sets 100. From the next game start.";
    case ADV_FOLLOW: return "100 = normal. 50 = a boss picks its next attack during the recovery of the last one. A sets 100. From the next game start.";
    case ADV_GROUP: return "ON: every enemy in a group attacks at the nearest enemy's speed and none waits its turn. From the next game start.";
    }
    return "";
}
static const N3PkDef kAdvDef = {AdvRows, AdvAct, AdvHelp, 1};
N3PK_PROVIDER(AdvPage, g_advKit, "EnemyAI", "Advanced")
