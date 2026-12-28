// rl_page.h - the Roguelike tab as a Page Provider ("page.Roguelike", shared/page_kit.h). Its title is the tab's own name, so the menu shows it as the tab itself.
// The boss run has its own page in the same tab (rl_play.h).
// Order: what you need first stands first. No run: How to play, Who you play, Start, Class (only for a new character), Difficulty, Boss rhythm, Run code, Records, HUD. A run: the choice that waits, Your build, End the run, then the rest.
// It reads plain copies (RlPageData) and leaves wishes; it knows neither the game nor the run loop. tests/rl_page_test.cpp drives it, tests/rl_page_look.cpp shows it in
// the real menu. Included inside the mod's namespace, after rl_view.h, rl_records_calc.h, rl_config.h and shared/page_kit.h (that one outside of it).
#pragma once

struct RlPageData {
    RlView (*look)();
    void (*build)(rl::Run* out);
    void (*records)(rl::Records* out);
    RlCfg (*cfg)();
    void (*set)(const RlCfg& c);
    void (*start)(const RlCfg& c);
    void (*again)(bool on, const RlCfg& c);  // while the last run still leaves
    void (*take)(int place);
    void (*leave)();
    int (*code)();                           // a new run code
    void (*share)(int ask);                  // RlAskCode, done by the worker (rl_share.h). nullptr = no codes: the Menu tool is missing or older
    void (*shared)(struct RlShareView* out);
    void (*meta)(rl::Meta* out) = nullptr;   // Embers and upgrades (rl_meta.h)
    bool (*metaBuy)(int id) = nullptr;
    int64_t (*metaRefund)() = nullptr;
};
// The page of the codes, for both ways to play: copy the setup, paste one, look at it, use it or not, and the way back
enum RlAskCode : int { kCaOpen = 1, kCaCopy, kCaLast, kCaPaste, kCaUse, kCaDrop, kCaBefore };
struct RlShareLine { char group[48], text[112]; uint32_t color; };
struct RlShareView {
    bool look = false, before = false, good = true;  // look: a pasted one waits; before: there is a way back; good: what say is about
    char last[96] = "";                              // how the last run went, "" = none to copy
    char say[200] = "";
    int n = 0; RlShareLine line[160];
};
RlPageData g_rlp;
int g_rlpDigit = 0;                          // which digit of the code Left / Right changes

constexpr uint32_t kPgWhite = 0x00DEE9EF, kPgDim = 0x007A848A, kPgGreen = 0x006CFF6C, kPgYellow = 0x0040E6FF, kPgOrange = 0x003C8CFF;
enum RlPage : int { kPgRoot = 0, kPgClass, kPgBuild, kPgRecords, kPgHud, kPgEnd, kPgShare, kPgMeta };
enum RlRow : int { kRwStart = 1, kRwClass, kRwSpirit, kRwTier, kRwCode, kRwDigits, kRwLast, kRwRecords, kRwHud, kRwBuild, kRwEnd, kRwStay, kRwReally, kRwHudOn, kRwHudX, kRwHudY, kRwHudSize, kRwPlay, kRwWho, kRwEarly, kRwRhythm, kRwShare, kRwArms, kRwMeta, kRwMetaOn, kRwKeepsake, kRwMetaRefund,
    kRwCopy = 60, kRwCopyLast, kRwPaste, kRwUse, kRwDrop, kRwBefore,
    kRwMvOn = 70, kRwMvX, kRwMvY, kRwMvSize, kRwMvLook, kRwMetaBuy = 80, kRwTake = 30, kRwPick = 40, kRwRecord = 100, kRwThing = 200, kRwGear = 5000, kRwSecond = 5008 };

constexpr const char* kRlPlayHelp = "Full run: rooms of enemies and doors until you die, with a new character or your own build; afterwards your own character is as it was. Boss run: your own character and gear against bosses only, with a card after each boss.";
constexpr const char* kRlRhythmHelp = N3_RHYTHM_BETA "Bosses fight in Boss Rush's rhythm: faster and slower stretches with openings to use. Not on Default. For the full run and the boss run, from the next run on, with records of its own.";
constexpr const char* kRlWhoHelp = "New character: you pick a class and get everything in the run. My build: you keep your weapons, armour, stats, skills and soul cores, and rewards only add to them. The first enemies have your level. Each has its own records.";
constexpr const char* kRlMetaCode = "Your upgrades are on: the rooms of a code stay the same, its rewards and gear can differ.";
uint32_t RlpKind(int k) { return k == n3run::kPkBuff ? kPgGreen : k == n3run::kPkDeal ? kPgYellow : kPgOrange; }
void RlpCap(char* s) { if (*s >= 'a' && *s <= 'z') *s = (char)(*s - 32); }
void RlpEndText(const RlEndInfo& e, char* out, int cap) {
    char t[32];
    snprintf(out, (size_t)cap, "%d room%s, %d boss%s, %s", e.rooms, e.rooms == 1 ? "" : "s", e.bosses, e.bosses == 1 ? "" : "es", n3run::TimeText(e.ms, t, sizeof t));
}
void RlpNote(N3PkSink* s, const char* at, int len) {  // a long line in two or three
    while (len > 0) { int n = len; if (n > 92) { n = 92; while (n > 40 && at[n] != ' ') --n; } n3pk_note(s, kPgDim, "%.*s", n, at); at += n; len -= n; while (len > 0 && *at == ' ') { ++at; --len; } }
}
void RlpFinals(N3PkSink* s) {  // the rare ones
    n3pk_row(s, kRwRecords, kPgWhite, "Records", "A: open");
    n3pk_row(s, kRwHud, kPgWhite, "HUD", "A: open");
    n3pk_row(s, kRwEarly, kPgWhite, "Load the next room early", g_rlp.cfg().early ? "[ON]" : "[OFF]");
}
void RlpRoot(const N3Pk* k, N3PkSink* s) {
    const RlView v = g_rlp.look(); const RlCfg c = g_rlp.cfg(); char t[160];
    n3pk_title(s, "Roguelike");
    if (RlBusy(v.state)) {
        if (v.choice) {
            n3pk_section(s, v.state == kRlPick ? v.kit[0] ? "What you start with" : v.choice == rl::kPowerPicks ? "Choose a starting power" : "Choose a weapon" : v.state == kRlGear ? v.choice == 3 ? "You already carry two" : "Take or keep" : v.state == kRlShop ? "Spend Amrita" : "Choose a door");
            for (int i = 0; i < v.choice && i < 8; ++i) {
                const n3run::PickFace& f = v.face[i];
                if (v.state == kRlGear && f.icon != n3run::kIcLeave && v.choice == 2) snprintf(t, sizeof t, "%s: %s", f.tag, f.name); else n3run::PickBoth(f.name, f.say, t, sizeof t);
                n3pk_row(s, kRwTake + i, v.state == kRlDoors ? RlpKind(f.kind) : kPgWhite, t, v.state == kRlGear || v.state == kRlShop || (v.state == kRlDoors && i >= rl::kDoors) ? f.right : f.tag);
            }
            for (const char* at = v.state == kRlPick ? v.kit : ""; *at;) { const int n = (int)strcspn(at, "\n"); RlpNote(s, at, n); at += n + (at[n] != 0); }
        }
        n3pk_section(s, "Your run");
        if (v.state < kRlPick || v.state == kRlKit) n3pk_note(s, kPgYellow, "%s", v.state == kRlKit ? v.cls == rl::kMine ? "Your build is looked at." : "You get your start gear." : "The game saves, then the arena loads.");
        else {
            n3pk_row(s, kRwBuild, kPgWhite, "Your build", "A: open");
        }
        n3pk_row(s, kRwEnd, kPgWhite, "End the run", "A: open");
        if (v.state >= kRlDoors) {
            char u[32]; n3run::TimeText(v.ms, u, sizeof u); if (char* dot = strchr(u, '.')) *dot = 0;
            if (v.state == kRlFight) n3pk_note(s, kPgDim, "Room %d: %s, %d left", v.room + 1, v.title, v.left); else n3pk_note(s, kPgDim, "%s", v.line);
            char ct[8]; n3pk_note(s, kPgDim, "%d boss%s down, %s, code %s", v.bosses, v.bosses == 1 ? "" : "es", u, rl::CodeText(v.cls, v.code, ct));
        }
        n3pk_section(s, "More");
        RlpFinals(s);
        return;
    }
    if (v.state == kRlOff) {
        n3pk_row(s, kRwPlay, kPgWhite, "How to play", c.play == kPlayBoss ? "< Boss run >" : "< Full run >");
        if (c.play == kPlayBoss) { n3pk_note(s, kPgYellow, "The boss list is being loaded."); return; }  // the boss run's own page comes as soon as it can (rl_play.h)
        n3pk_row(s, kRwWho, kPgWhite, "Who you play", c.who ? "< My build >" : "< New character >");
    }
    if (v.state == kRlRest) {
        n3pk_row(s, kRwStart, kPgWhite, "Start a new run", "A: start");
        n3pk_row(s, kRwReally, kPgWhite, "Back to my character", "A: leave");
        n3pk_note(s, kPgYellow, v.here && !c.who ? "A new character starts right here." : "This run starts when your own character is loaded again.");
        n3pk_row(s, kRwWho, kPgWhite, "Who you play", c.who ? "< My build >" : "< New character >");
    } else if (v.state == kRlLeaving) {
        n3pk_row(s, kRwStart, v.again ? kPgGreen : kPgWhite, v.again ? "The next run is coming" : "Start a new run", v.again ? "A: do not start" : "A: start");
        n3pk_note(s, kPgYellow, v.again ? "It starts as soon as your own character is back." : "Your own character is coming back.");
    } else {
        n3pk_row(s, kRwStart, v.no[0] ? kPgDim : v.again ? kPgGreen : kPgWhite, "Start a run", v.no[0] ? "not now" : "A: start");
        if (v.no[0]) { snprintf(t, sizeof t, "%s.", v.no); RlpCap(t); n3pk_note(s, kPgYellow, "%s", t); }
        else if (v.msg[0]) n3pk_note(s, kPgYellow, "%s", v.msg);
    }
    if (!c.who) { snprintf(t, sizeof t, "< %s >", rl::ClassAt(c.cls).name); n3pk_row(s, kRwClass, kPgWhite, "Class", t); }
    if (!c.who && (c.sam || c.nin)) {
        snprintf(t, sizeof t, "%s, %s", c.sam ? rl::WeaponName(rl::StartWeapon(c.cls, 0, c.sam - 1)) : "your choice", c.nin ? rl::WeaponName(rl::StartWeapon(c.cls, 1, c.nin - 1)) : "your choice");
        n3pk_row(s, kRwArms, kPgWhite, "Start weapons", t);
    }
    if (!c.who) { snprintf(t, sizeof t, "< %s >", rl::SpiritAt(c.spirit).name); n3pk_row(s, kRwSpirit, kPgWhite, "Guardian Spirit", t); }
    snprintf(t, sizeof t, "< %s >", brush::DiffName(c.tier)); n3pk_row(s, kRwTier, kPgWhite, "Difficulty", t);
    n3pk_row(s, kRwRhythm, kPgWhite, rhythm::kName, c.rhythm ? "[ON]" : "[OFF]");
    rl::Meta meta; if (g_rlp.meta) g_rlp.meta(&meta);
    if (g_rlp.meta) { snprintf(t, sizeof t, "%s, %lld upgrade points", c.metaOn ? "on" : "off", (long long)meta.embers); n3pk_row(s, kRwMeta, kPgWhite, "Upgrades", t); }
    n3pk_row(s, kRwCode, kPgWhite, "Run code", c.code ? "< My own >" : "< New for every run >");
    if (c.code) {
        char d[8], u[32]; int at = 0; snprintf(d, sizeof d, "%05d", c.code);
        for (int i = 0; i < 5; ++i) at += snprintf(u + at, sizeof u - (size_t)at, i == g_rlpDigit ? "[%c]" : " %c ", d[i]);
        snprintf(t, sizeof t, "< %s >", u); n3pk_row(s, kRwDigits, kPgWhite, c.who ? "Code M" : "Code", t);
        if (!c.who && rl::MetaBonusOf(meta, c.metaOn != 0).Any()) n3pk_note(s, kPgYellow, "%s", kRlMetaCode);
    }
    if (v.end.have && (v.end.code != c.code || (v.end.cls == rl::kMine) != (c.who != 0))) { char ct[8]; snprintf(t, sizeof t, "Play the last run's code again: %s", rl::CodeText(v.end.cls, v.end.code, ct)); n3pk_row(s, kRwLast, kPgWhite, t, "A: use it"); }
    n3pk_section(s, "More");
    if (g_rlp.share) n3pk_row(s, kRwShare, kPgWhite, "Copy or paste a setup", "A: open");
    RlpFinals(s);
    n3pk_reset_row(s, k, 0);
    if (v.end.have) { RlpEndText(v.end, t, sizeof t); n3pk_note(s, kPgDim, "Last run: %s", t); }
}
void RlpClass(const N3Pk* k, N3PkSink* s) {
    const RlCfg c = g_rlp.cfg(); char t[64];
    n3pk_title(s, "Class");
    for (int i = 0; i < rl::kClasses; ++i) n3pk_row(s, kRwPick + i, i == c.cls ? kPgGreen : kPgWhite, rl::ClassAt(i).name, i == c.cls ? "chosen" : "A: choose");
    const int on = k->sel[k->depth - 1] - kRwPick, cls = on >= 0 && on < rl::kClasses ? on : c.cls;  // all of what the marked one starts with
    rl::Meta meta; if (g_rlp.meta) g_rlp.meta(&meta);
    static rl::StartText kit; static rl::Run room; static rl::Orders o; rl::StartOf(cls, -1, -1, c.spirit, c.code, rl::MetaBonusOf(meta, c.metaOn != 0, c.keepsake), kit, room, o);
    snprintf(t, sizeof t, "%s starts with", rl::ClassAt(cls).name); n3pk_section(s, t);
    for (int i = 0; i < kit.n; ++i) RlpNote(s, kit.line[i], (int)strlen(kit.line[i]));
}
// what the player has, one row each: gear, skills, cards. Rows that rest (another weapon is worn) are dim.
void RlpBuild(N3PkSink* s) {
    static rl::Run r; char t[96], v[48];  // under the kit's lock
    g_rlp.build(&r);
    static rl::Combos combos; combos = g_rlp.look().combos;
    const rl::ClassRow& c = rl::ClassAt(r.cls);
    const bool mine = r.Mine();
    n3pk_title(s, "Your build");
    if (r.phase == rl::kPhNone) { n3pk_note(s, kPgDim, "It is filled when the run begins."); return; }
    if (mine) n3pk_note(s, kPgDim, "Your own gear, skills and soul cores, and what this run added:");
    else n3pk_section(s, "Weapons");
    for (int i = 0; i < 4 && !mine; ++i) {  // the two of a style one after the other
        const int k = i >> 1 | (i & 1) << 1; const rl::Item& w = rl::Arm(r, k); if (!w.kind) continue;
        snprintf(v, sizeof v, "%sevel %d", k & 2 ? "Second weapon, l" : "L", (int)rl::Within(w.level, 1, rl::kGearTop)); n3pk_row(s, k & 2 ? kRwSecond + (k & 1) : kRwGear + k, kPgWhite, w.name, v);
    }
    for (int pass = 0; pass < 6; ++pass) {
        bool head = false;
        for (int d = 0; d < rl::kDefs; ++d) {
            const rl::Def k = rl::DefAt(d); const int is = k.kind == rl::kItArt || k.kind == rl::kItSkill ? 0 : k.kind == rl::kItCore ? 2 : k.kind == rl::kItRanged || k.kind == rl::kItAccessory ? 3 : k.kind == rl::kItTrait ? 4 : k.kind == rl::kItCard ? 5 : 1;
            if (!r.rank[d] || is != pass) continue;
            if (!head) { head = true; n3pk_section(s, pass == 0 ? "Martial Arts and skills" : pass == 1 ? "Ninjutsu and talismans" : pass == 2 ? "Soul Cores" : pass == 3 ? "Ranged and accessories" : pass == 4 ? "Training" : "Cards"); }
            if (pass == 5) { v[0] = 0; if (r.rank[d] > 1) snprintf(v, sizeof v, "x%d", r.rank[d]); }
            else if (k.kind == rl::kItSkill) snprintf(v, sizeof v, k.amount ? "Equipped" : "Learned");
            else if (pass == 1) snprintf(v, sizeof v, "Rank %d, %d uses", r.rank[d], rl::UsesOf(k, r.rank[d]));
            else snprintf(v, sizeof v, "Rank %d", r.rank[d]);
            char both[80]; n3run::PickBoth(k.name, pass == 5 ? n3run::PickPlain(k.key) : "", both, sizeof both); n3pk_row(s, kRwThing + d, rl::Active(r, d) ? kPgWhite : kPgDim, both, v);
            if (pass == 5) { const char* const say = n3run::PickRoomText(n3run::PickIndex(k.key), r.rank[d] - 1); RlpNote(s, say, (int)strlen(say)); continue; }
            if (pass || k.kind == rl::kItSkill) continue;
            const char* const over = rl::OverOf(combos, k.skillId);
            if (over[0]) n3pk_note(s, kPgDim, "Its button is on %s now", over);
            else if (rl::ComboOf(combos, k.skillId)[0]) n3pk_note(s, kPgDim, "%s", rl::ComboOf(combos, k.skillId));
        }
    }
    for (int i = 0, head = 0; i < rl::kFullArts && !mine; ++i) {
        if (!rl::MoveBit(r.moves, i)) continue;
        if (!head++) n3pk_section(s, "Moves learned in this run");
        const int g = rl::MoveGroup(i); char how[96]; rl::MoveKeys(combos, rl::kFull[i], how, sizeof how);
        n3pk_note(s, rl::HoldsFor(r, g) ? kPgWhite : kPgDim, "%s (%s)%s%s", rl::MoveName(rl::kFull[i].id), g < rl::kWeapons ? rl::WeaponName(g) : "all Samurai weapons", how[0] ? ": " : "", how);
    }
    if (!mine) n3pk_section(s, "Armour");
    for (int i = 0; i < rl::kSlots && !mine; ++i) { snprintf(v, sizeof v, "Level %d", (int)rl::Within(r.armour[i].level, 1, rl::kGearTop)); n3pk_row(s, kRwGear + 2 + i, kPgWhite, r.armour[i].name, v); }
    n3pk_section(s, mine ? "Stats" : "Class and stats");
    if (r.power >= 0) { char both[80], say[96]; n3run::PickBoth(rl::PowerAt(r.power).name, rl::PowerAt(r.power).say, both, sizeof both); n3pk_row(s, kRwGear + 11, kPgWhite, both, r.powerRank > 1 ? "Starting power, stronger" : "Starting power"); rl::PowerText(r.power, r.powerRank, r.kiPct, say, sizeof say); RlpNote(s, say, (int)strlen(say)); }
    if (!mine) n3pk_row(s, kRwGear + 7, kPgWhite, "Class bonus", c.name);
    if (!mine && r.spirit >= 0) n3pk_row(s, kRwGear + 10, kPgWhite, rl::SpiritAt(r.spirit).name, "Guardian Spirit");
    for (int i = 0; i < rl::kStats; i += 2) {
        const int k = snprintf(t, sizeof t, "%s %d", rl::StatName(i), r.stat[i]);
        if (i + 1 < rl::kStats) snprintf(t + k, sizeof t - (size_t)k, "      %s %d", rl::StatName(i + 1), r.stat[i + 1]);
        n3pk_note(s, kPgDim, "%s", t);
    }
}
void RlpRecords(N3PkSink* s) {
    static rl::Records t; char a[64], b[64], u[32];
    g_rlp.records(&t);
    n3pk_title(s, "Records");
    if (!t.Count()) { n3pk_note(s, kPgDim, "No run yet."); return; }
    for (int help = 0; help < 2; ++help) {
        bool head = false;
        for (int i = help; i < rl::kRecords; i += 2) {
            const rl::Record& r = t.r[i];
            if (!r.runs) continue;
            if (!head) { head = true; n3pk_section(s, help ? "With help from Training" : "Best runs"); }
            snprintf(a, sizeof a, "%s, %s%s%s", rl::ClassAt(r.cls).name, brush::DiffName(r.tier), rhythm::Has(r.rhythm != 0, r.tier) ? ", " : "", rhythm::Has(r.rhythm != 0, r.tier) ? rhythm::kShort : "");
            snprintf(b, sizeof b, "%d room%s in %s", r.rooms, r.rooms == 1 ? "" : "s", n3run::TimeText((uint64_t)r.ms, u, sizeof u));
            n3pk_row(s, kRwRecord + i, kPgWhite, a, b);
        }
    }
}
const char* const kRlMvLook[] = {"Text only", "Dark box", "One line"};
void RlpMoves(const RlCfg& c, N3PkSink* s) {
    char a[16], t[32];
    n3pk_row(s, kRwMvOn, kPgWhite, "Moves in a fight", c.moves ? "[ON]" : "[OFF]");
    if (!c.moves) return;
    snprintf(t, sizeof t, "< %s >", kRlMvLook[c.movesLook]); n3pk_row(s, kRwMvLook, kPgWhite, "Moves: look", t);
    N3PlaceText(c.movesX, a, sizeof a); snprintf(t, sizeof t, "< %s >", a); n3pk_row(s, kRwMvX, kPgWhite, "Moves: left / right", t);
    N3PlaceText(c.movesY, a, sizeof a); snprintf(t, sizeof t, "< %s >", a); n3pk_row(s, kRwMvY, kPgWhite, "Moves: up / down", t);
    snprintf(t, sizeof t, "< %d %% >", c.movesScale); n3pk_row(s, kRwMvSize, kPgWhite, "Moves: size", t);
}
void RlpHud(const N3Pk* k, N3PkSink* s) {
    const RlCfg c = g_rlp.cfg(); char a[24], t[48];
    n3pk_title(s, "HUD");
    n3pk_row(s, kRwHudOn, kPgWhite, "HUD in a fight", c.hud ? "[ON]" : "[OFF]");
    N3PlaceText(c.x, a, sizeof a); snprintf(t, sizeof t, "< %s >", a); n3pk_row(s, kRwHudX, kPgWhite, "Left / right", t);
    N3PlaceText(c.y, a, sizeof a); snprintf(t, sizeof t, "< %s >", a); n3pk_row(s, kRwHudY, kPgWhite, "Up / down", t);
    snprintf(t, sizeof t, "< %d %% >", c.scale); n3pk_row(s, kRwHudSize, kPgWhite, "Size", t);
    RlpMoves(c, s);
    n3pk_reset_row(s, k, kPgHud);
}
void RlpEnd(N3PkSink* s) {
    n3pk_title(s, "End the run?");
    n3pk_row(s, kRwStay, kPgWhite, "Keep playing", "A: back");
    n3pk_row(s, kRwReally, kPgOrange, "End the run", "A: end it");
}
void RlpShare(N3PkSink* s) {
    static RlShareView v; char t[112];  // under the kit's lock
    g_rlp.shared(&v);
    n3pk_title(s, v.look ? "Pasted setup" : "Copy or paste a setup");
    if (v.look) {
        n3pk_row(s, kRwUse, kPgGreen, "Use this setup", "A: use it");
        n3pk_row(s, kRwDrop, kPgWhite, "Cancel", "A: nothing changes");
    } else {
        n3pk_row(s, kRwCopy, kPgWhite, "Copy code", "A: copy");
        if (v.last[0]) { n3pk_row(s, kRwCopyLast, kPgWhite, "Copy the last run's code", "A: copy"); n3pk_note(s, kPgDim, "It went to: %s", v.last); }
        n3pk_row(s, kRwPaste, kPgWhite, "Paste code", "A: look at it");
        if (v.before) n3pk_row(s, kRwBefore, kPgWhite, "Back to your setup before the code", "A: do it");
    }
    if (v.say[0]) for (const char* at = v.say; *at;) {  // a long one in two or three lines
        int n = (int)strlen(at); if (n > 92) { n = 92; while (n > 40 && at[n] != ' ') --n; }
        n3pk_note(s, v.good ? kPgGreen : kPgOrange, "%.*s", n, at); at += n; while (*at == ' ') ++at;
    }
    const char* group = "";
    for (int i = 0; i < v.n; ++i) {
        if (strcmp(group, v.line[i].group)) n3pk_section(s, group = v.line[i].group);
        snprintf(t, sizeof t, "%s", v.line[i].text); n3pk_note(s, v.line[i].color, "%s", t);
    }
}
void RlpMeta(N3PkSink* s) {
    rl::Meta m; if (g_rlp.meta) g_rlp.meta(&m);
    const RlCfg c = g_rlp.cfg(); char a[64], b[64];
    n3pk_title(s, "Upgrades");
    n3pk_row(s, kRwMetaOn, kPgWhite, "Use my upgrades", c.metaOn ? "[ON]" : "[OFF]");
    if (rl::RankOf(m, rl::kMetaPouch)) { static const char* const kind[] = {"Second accessory", "Soul core"}; snprintf(a, sizeof a, "< %s >", kind[rl::MetaBonusOf(m, true, c.keepsake).pouch - 1]); n3pk_row(s, kRwKeepsake, c.metaOn ? kPgWhite : kPgDim, "The extra item", a); }
    n3pk_note(s, kPgYellow, "You have %lld upgrade points.", (long long)m.embers);
    n3pk_note(s, kPgDim, "You earn them in runs without help from Training.");
    n3pk_section(s, "Buy");
    for (int i = 0; i < rl::kMetaCount; ++i) {
        const int rk = rl::RankOf(m, i), cost = rl::MetaCost(i, rk);
        snprintf(a, sizeof a, "%s, %d of %d", rl::MetaAt(i).name, rk, rl::MetaAt(i).steps);
        if (cost) snprintf(b, sizeof b, "A: %d upgrade points", cost); else snprintf(b, sizeof b, "complete");
        n3pk_row(s, kRwMetaBuy + i, !cost ? kPgGreen : m.embers >= cost ? kPgWhite : kPgDim, a, b);
    }
    const int64_t spent = rl::MetaSpent(m);
    if (spent > 0) { snprintf(b, sizeof b, "A: +%lld upgrade points", (long long)spent); n3pk_row(s, kRwMetaRefund, kPgWhite, "Give all upgrades back", b); }
    n3pk_section(s, "Milestones, each paid once");
    for (int i = 0; i < rl::kMileCount; ++i) { const rl::MileDef& d = rl::MileAt(i); n3pk_note(s, m.miles & 1u << i ? kPgGreen : kPgDim, "%s: %s", d.text, m.miles & 1u << i ? "done" : (snprintf(b, sizeof b, "%d upgrade points", d.bonus), b)); }
}
void RlpRows(N3Pk* k, int page, N3PkSink* s) {
    switch (page) {
        case kPgClass: RlpClass(k, s); break;
        case kPgBuild: RlpBuild(s); break;
        case kPgRecords: RlpRecords(s); break;
        case kPgHud: RlpHud(k, s); break;
        case kPgEnd: RlpEnd(s); break;
        case kPgShare: if (g_rlp.shared) RlpShare(s); break;
        case kPgMeta: RlpMeta(s); break;
        default: RlpRoot(k, s); break;
    }
}
void RlpAct(N3Pk* k, int, int id, uint32_t action) {
    const RlView v = g_rlp.look(); RlCfg c = g_rlp.cfg();
    const int dir = action == N3PG_LEFT ? -1 : action == N3PG_RIGHT ? 1 : 0;
    const auto round = [dir](int at, int n) { return (at + (dir ? dir : 1) + n) % n; };
    switch (id) {
        case kRwStart:
            if (dir) return;
            if (v.state == kRlLeaving) { g_rlp.again(!v.again, c); return; }
            if (v.state == kRlRest) { g_rlp.again(true, c); n3pk_close_menu(k); return; }
            if (v.no[0]) { char t[128]; snprintf(t, sizeof t, "%s.", v.no); RlpCap(t); n3pk_toast(k, kPgOrange, "%s", t); return; }
            g_rlp.start(c); n3pk_close_menu(k); return;
        case kRwPlay: c.play = c.play == kPlayBoss ? kPlayFull : kPlayBoss; break;
        case kRwWho: c.who = !c.who; break;
        case kRwClass: if (!dir) { n3pk_push(k, kPgClass); k->sel[k->depth - 1] = kRwPick + c.cls; return; } c.cls = round(c.cls, rl::kClasses); c.sam = c.nin = 0; break;
        case kRwSpirit: c.spirit = round(c.spirit, rl::kSpirits); break;
        case kRwTier: c.tier = round(c.tier, 4); break;
        case kRwRhythm: c.rhythm = dir ? dir > 0 : !c.rhythm; break;
        case kRwCode: c.code = c.code ? 0 : g_rlp.code(); g_rlpDigit = 0; break;
        case kRwDigits: if (!dir) { g_rlpDigit = (g_rlpDigit + 1) % 5; return; } c.code = n3run::PickCodeDigit(c.code, g_rlpDigit, dir); break;
        case kRwLast: if (dir) return; { char ct[8]; c.code = v.end.code; c.who = v.end.cls == rl::kMine; n3pk_toast(k, kPgGreen, "Run code: %s.", rl::CodeText(v.end.cls, c.code, ct)); break; }
        case kRwArms: if (dir) return; c.sam = c.nin = 0; break;
        case kRwShare: if (!dir && g_rlp.share) { g_rlp.share(kCaOpen); n3pk_push(k, kPgShare); } return;
        case kRwCopy: case kRwCopyLast: case kRwPaste: case kRwUse: case kRwDrop: case kRwBefore:
            if (dir || !g_rlp.share) return;
            g_rlp.share(id == kRwCopy ? kCaCopy : id == kRwCopyLast ? kCaLast : id == kRwPaste ? kCaPaste : id == kRwUse ? kCaUse : id == kRwDrop ? kCaDrop : kCaBefore);
            return;
        case kRwRecords: if (!dir) n3pk_push(k, kPgRecords); return;
        case kRwHud: if (!dir) n3pk_push(k, kPgHud); return;
        case kRwMeta: if (!dir) n3pk_push(k, kPgMeta); return;
        case kRwKeepsake: if (g_rlp.meta) { rl::Meta m; g_rlp.meta(&m); const int n = rl::RankOf(m, rl::kMetaPouch); if (n) c.keepsake = round(c.keepsake < n ? c.keepsake : n - 1, n); } break;
        case kRwMetaOn: c.metaOn = dir ? dir > 0 : !c.metaOn; break;
        case kRwMetaRefund: if (!dir && g_rlp.metaRefund) { const int64_t back = g_rlp.metaRefund(); if (back > 0) n3pk_toast(k, kPgGreen, "You have %lld upgrade points more.", (long long)back); } return;
        case kRwBuild: if (!dir) n3pk_push(k, kPgBuild); return;
        case kRwEnd: if (!dir) n3pk_push(k, kPgEnd); return;
        case kRwStay: if (!dir) n3pk_pop(k); return;
        case kRwReally: if (!dir) { g_rlp.leave(); n3pk_close_menu(k); } return;
        case kRwEarly: c.early = dir ? dir > 0 : !c.early; break;
        case kRwHudOn: c.hud = dir ? dir > 0 : !c.hud; break;
        case kRwMvOn: c.moves = dir ? dir > 0 : !c.moves; break;
        case kRwMvX: c.movesX = dir ? N3PlaceStep(c.movesX, dir) : RlCfg{}.movesX; break;
        case kRwMvY: c.movesY = dir ? N3PlaceStep(c.movesY, dir) : RlCfg{}.movesY; break;
        case kRwMvSize: { static const int st[] = N3_SIZE_STEPS; c.movesScale = dir ? N3StepList(st, c.movesScale, dir) : RlCfg{}.movesScale; break; }
        case kRwMvLook: c.movesLook = dir ? (c.movesLook + dir + 3) % 3 : RlCfg{}.movesLook; break;
        case kRwHudX: c.x = dir ? N3PlaceStep(c.x, dir) : RlCfg{}.x; break;
        case kRwHudY: c.y = dir ? N3PlaceStep(c.y, dir) : RlCfg{}.y; break;
        case kRwHudSize: { static const int st[] = N3_SIZE_STEPS; c.scale = dir ? N3StepList(st, c.scale, dir) : RlCfg{}.scale; break; }
        default:
            if (dir) return;
            if (id >= kRwTake && id < kRwTake + 8) {
                if (id - kRwTake >= v.choice) return;
                g_rlp.take(id - kRwTake);
                if (v.state == kRlDoors && id < kRwTake + rl::kDoors) n3pk_close_menu(k);  // the fight begins; after take or keep the doors come up here
            } else if (id >= kRwPick && id < kRwPick + rl::kClasses) { if (c.cls != id - kRwPick) c.sam = c.nin = 0; c.cls = id - kRwPick; g_rlp.set(c); n3pk_pop(k); }
            else if (id >= kRwMetaBuy && id < kRwMetaBuy + rl::kMetaCount && !dir && g_rlp.metaBuy) {
                const int m = id - kRwMetaBuy; rl::Meta now; g_rlp.meta(&now);
                if (g_rlp.metaBuy(m)) n3pk_toast(k, kPgGreen, "%s: bought. For the next new character.", rl::MetaAt(m).name);
                else n3pk_toast(k, kPgOrange, rl::RankOf(now, m) >= rl::MetaAt(m).steps ? "You have all steps of it." : "You have too few upgrade points for that.");
            }
            return;
    }
    g_rlp.set(c);
}
const char* RlpHelp(N3Pk*, int page, int id) {  // under the kit's lock
    static char t[400]; static rl::Run r;
    const RlView v = g_rlp.look(); const RlCfg c = g_rlp.cfg();
    switch (id) {
        case kRwStart:
            if (v.state == kRlRest) return "Starts the next run with the class, difficulty and code below. Your saves stay locked until your own character is back.";
            if (v.state == kRlLeaving) return "Your own character is loaded first. The new run starts by itself right after that. Your saves are untouched.";
            if (c.who) return "Your saves are copied and locked, then you play as you are. Everything you gain, use up or change in the run is gone afterwards. When you leave, your character is loaded as it was, where you started.";
            return "Your saves are copied and locked, your own gear and skills are put away. You start with what your class has and play until you die. "
                   "When you leave, your own character is loaded as it was, where you started.";
        case kRwPlay: return kRlPlayHelp;
        case kRwWho: return kRlWhoHelp;
        case kRwClass: { const rl::ClassRow& k = rl::ClassAt(c.cls); snprintf(t, sizeof t, "%s Class bonus: %s A: all classes and what they start with.", k.what, k.text); return t; }
        case kRwSpirit: { const rl::SpiritRow& sp = rl::SpiritAt(c.spirit); snprintf(t, sizeof t, "The run starts with %s", sp.text); return t; }
        case kRwTier: return "How hard and fast the enemies and bosses hit. Each difficulty has its own record.";
        case kRwRhythm: return kRlRhythmHelp;
        case kRwCode: return "The same code gives the same rooms, bosses and doors for the same choices. A code of My build starts with M: there the doors also depend on what you wear. Without a code of your own, every run draws a new one.";
        case kRwDigits: return "Left / Right changes the marked digit, A goes to the next one.";
        case kRwLast: return "Sets the code of your last run for the next ones.";
        case kRwArms: return "They came with a pasted setup. A: choose them in the run instead, as usual.";
        case kRwShare: return "The whole setup as a short code for a friend: how to play, class, start weapons, difficulty and run code, for a Boss run its bosses, arena and rules. Or look at a code you got, and use it.";
        case kRwCopy: return "What is set now, as a short text on the clipboard. Your records and your HUD are not in it.";
        case kRwCopyLast: return "The setup of your last run with its run code, and in words how far you came, so that a friend can try the same run.";
        case kRwPaste: return "Takes the code you copied. You see what is in it first, then you use it or not.";
        case kRwUse: return "Your setup becomes this one. You can go back to yours on this page.";
        case kRwDrop: return "Your setup stays as it is.";
        case kRwBefore: return "Everything the pasted setup changed is as it was.";
        case kRwRecords: return "The best run of each class, of My build and of each difficulty: the most rooms, then the shorter time.";
        case kRwHud: return "What you see during a fight: the room, who is left, your time and your cards.";
        case kRwBuild: return v.cls == rl::kMine ? "What this run gave you: training, cards and stats." : "Your weapons, Martial Arts, ninjutsu, talismans, cards, armour and stats.";
        case kRwEnd: return "Ends the run. What you reached counts for the record. Your own character is loaded, where you started.";
        case kRwStay: return "Back to the run.";
        case kRwReally: return "Your own character is loaded as it was before the run, where you started. What you reached in this run counts for the record.";
        case kRwEarly: return "The next arena begins to load while you fight the last wave, so the way there is dark for a shorter time. Turn it off if fights stutter then.";
        case kRwHudOn: return "Shows the room, the enemies left, your time and your cards during a fight.";
        case kRwMvOn: return "Shows what works in this stance and on your d-pad, with its buttons. What follows right now lights up. A new move is shown big until you have hit with it twice.";
        case kRwMvLook: return "Left / Right changes how your moves are shown: only text, on a dark box, or all in one line.";
        case kRwMvX: case kRwMvY: return "Left / Right moves it, A puts it back to its usual place.";
        case kRwMvSize: return "Left / Right changes the size, A sets it back to 100 %.";
        case kRwHudX: case kRwHudY: return "Left / Right moves it, A puts it back to its usual place.";
        case kRwMeta: return "Runs without help earn upgrade points, more for bosses and higher difficulties. They buy upgrades for your next new characters. My build earns upgrade points too, but plays without upgrades.";
        case kRwMetaOn: return "Off: a new character starts without your upgrades. You keep them, and you earn upgrade points either way.";
        case kRwKeepsake: return "What your next new character starts with on top of its class. The run code decides which one it is.";
        case kRwMetaRefund: return "Takes back every upgrade. You get all the upgrade points you paid for them.";
        case kRwHudSize: return "Left / Right changes the size, A sets it back to 100 %.";
        default: break;
    }
    if (page == kPgMeta && id >= kRwMetaBuy && id < kRwMetaBuy + rl::kMetaCount) return rl::MetaAt(id - kRwMetaBuy).text;
    if (id >= kRwTake && id < kRwTake + 8) {
        const n3run::PickFace& f = v.face[id - kRwTake];
        if (v.state == kRlShop || (v.state == kRlDoors && id >= kRwTake + rl::kDoors)) snprintf(t, sizeof t, "%s%s%s%s", f.text[0] ? f.text : "The three doors wait.", f.foot[0] ? " " : "", f.foot, f.foot[0] ? "." : "");
        else if (v.state == kRlDoors) { const char* also = strstr(f.foot, "You also get"); int n = also ? (int)(also - f.foot) : (int)strlen(f.foot);  // the second reward is in the door's own line
            const size_t fl = strlen(f.text), ml = strlen(v.more[id - kRwTake]);
            if (fl + (size_t)n + ml > 232) n = 0;  // the help line holds no more
            const int mcap = fl + (size_t)n < 234 ? (int)(234 - fl - (size_t)n) : 0;
            snprintf(t, sizeof t, "%s %.*s%s%.*s", f.text, n, f.foot, n && !also ? ". " : "", mcap, v.more[id - kRwTake]); }
        else snprintf(t, sizeof t, "%s %s%s A: %s.", f.text, f.foot, f.foot[0] ? "." : "", v.kit[0] ? id == kRwTake ? "the run begins" : "back to the Samurai weapon" : v.state == kRlPick ? v.choice == rl::kPowerPicks ? "take this power" : "take this weapon" : id == kRwTake + v.choice - 1 ? "keep yours" : v.choice == 3 ? "it goes, the new weapon takes its place" : !strcmp(f.right, "Second weapon") ? "take it, you lose nothing" : "take it, the old one is gone");
        return t;
    }
    if (id >= kRwPick && id < kRwPick + rl::kClasses) { const rl::ClassRow& k = rl::ClassAt(id - kRwPick); snprintf(t, sizeof t, "%s Class bonus: %s", k.what, k.text); return t; }
    if (page == kPgRecords && id >= kRwRecord && id < kRwRecord + rl::kRecords) {
        static rl::Records all; g_rlp.records(&all); const rl::Record& q = all.r[id - kRwRecord]; char ct[8];
        snprintf(t, sizeof t, "%d boss%s, on %s, run code %s. %d run%s so far.%s", q.bosses, q.bosses == 1 ? "" : "es", q.date, rl::CodeText(q.cls, q.code, ct), q.runs, q.runs == 1 ? "" : "s", q.assisted ? " Infinite health or another help was on, so it stands apart." : "");
        return t;
    }
    if (page != kPgBuild) return "";
    g_rlp.build(&r);
    if (id == kRwGear + 7) { snprintf(t, sizeof t, "%s", rl::ClassAt(r.cls).text); return t; }
    if (id == kRwGear + 10) { const rl::SpiritRow& sp = rl::SpiritAt(r.spirit); snprintf(t, sizeof t, "%s", sp.text); return t; }
    const bool second = id >= kRwSecond && id < kRwSecond + 2, arm = second || (id >= kRwGear && id < kRwGear + 2);
    if (arm || (id >= kRwGear && id < kRwGear + 7)) {
        const rl::Item& it = second ? r.second[id - kRwSecond] : arm ? r.weapon[id - kRwGear] : r.armour[id - kRwGear - 2]; const int tr = arm ? rl::TraitOf(it) : rl::ArmourTraitOf(it);
        snprintf(t, sizeof t, "%s%s%s", arm ? rl::WeaponName(it.weapon) : it.text, arm ? ". " : tr >= 0 ? " " : "", tr >= 0 ? (arm ? rl::TraitAt(tr).text : rl::ArmourTraitAt(tr).text) : arm ? "No special trait." : "");
        return t;
    }
    if (id >= kRwThing && id < kRwThing + rl::kDefs) {
        const rl::Def d = rl::DefAt(id - kRwThing); char up[100]; int k = 0;
        if (d.kind == rl::kItCard) { snprintf(t, sizeof t, "%s", n3run::PickRoomText(n3run::PickIndex(d.key), r.rank[id - kRwThing] - 1)); return t; }
        if (d.kind == rl::kItTrait) { for (int n = d.amount && r.rank[id - kRwThing] > 1 ? r.rank[id - kRwThing] : 1; n <= r.rank[id - kRwThing] && (d.amount || n < 4); ++n) { rl::TrainText(d, n, up, sizeof up); k += snprintf(t + k, sizeof t - (size_t)k, "%s%s", k ? " " : "", up); } return t; }
        k = snprintf(t, sizeof t, "%s%s", d.kind == rl::kItArt ? "Martial Art: " : d.text, d.kind == rl::kItArt ? rl::WeaponName(d.weapon) : "");
        if (!rl::Active(r, id - kRwThing)) k += snprintf(t + k, sizeof t - (size_t)k, ". It rests until you wear that weapon");
        for (int n = 2; n <= r.rank[id - kRwThing] && n < 5; ++n) { rl::RankText(d.kind, n, up, sizeof up); k += snprintf(t + k, sizeof t - (size_t)k, " %s", up); }
        return t;
    }
    return "";
}
const N3PkDef kRlPageDef = {RlpRows, RlpAct, RlpHelp, kPgRoot};
N3Pk g_rlPageKit;
N3PK_PROVIDER(RlPages, g_rlPageKit, "Roguelike", "Roguelike")
