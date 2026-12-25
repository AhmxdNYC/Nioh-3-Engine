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
};
RlPageData g_rlp;
int g_rlpDigit = 0;                          // which digit of the code Left / Right changes

constexpr uint32_t kPgWhite = 0x00DEE9EF, kPgDim = 0x007A848A, kPgGreen = 0x006CFF6C, kPgYellow = 0x0040E6FF, kPgOrange = 0x003C8CFF;
enum RlPage : int { kPgRoot = 0, kPgClass, kPgBuild, kPgRecords, kPgHud, kPgEnd };
enum RlRow : int { kRwStart = 1, kRwClass, kRwTier, kRwCode, kRwDigits, kRwLast, kRwRecords, kRwHud, kRwBuild, kRwEnd, kRwStay, kRwReally, kRwHudOn, kRwHudX, kRwHudY, kRwHudSize, kRwHudBack, kRwPlay, kRwWho, kRwEarly, kRwRhythm,
    kRwTake = 30, kRwPick = 40, kRwRecord = 100, kRwThing = 200, kRwGear = 5000, kRwSecond = 5008 };

constexpr const char* kRlPlayHelp = "Full run: rooms of enemies and doors until you die, with a new character or your own build; afterwards your own character is as it was. Boss run: your own character and gear against bosses only, with a card after each boss.";
constexpr const char* kRlRhythmHelp = N3_RHYTHM_BETA "Bosses fight in Boss Rush's rhythm: faster and slower stretches with openings to use. Not on Default. For the full run and the boss run, from the next run on, with records of its own.";
constexpr const char* kRlWhoHelp = "New character: you pick a class and find everything in the run. My build: you keep your weapons, armour, stats, skills and soul cores, and rewards only add to them. The first enemies have your level. Each has its own records.";
uint32_t RlpKind(int k) { return k == n3run::kPkBuff ? kPgGreen : k == n3run::kPkDeal ? kPgYellow : kPgOrange; }
void RlpCap(char* s) { if (*s >= 'a' && *s <= 'z') *s = (char)(*s - 32); }
void RlpEndText(const RlEndInfo& e, char* out, int cap) {
    char t[32];
    snprintf(out, (size_t)cap, "%d room%s, %d boss%s, %s", e.rooms, e.rooms == 1 ? "" : "s", e.bosses, e.bosses == 1 ? "" : "es", n3run::TimeText(e.ms, t, sizeof t));
}
void RlpFinals(N3PkSink* s) {  // the rare ones
    n3pk_row(s, kRwRecords, kPgWhite, "Records", "A: open");
    n3pk_row(s, kRwHud, kPgWhite, "HUD", "A: open");
    n3pk_row(s, kRwEarly, kPgWhite, "Load the next room early", g_rlp.cfg().early ? "[ON]" : "[OFF]");
}
void RlpRoot(N3PkSink* s) {
    const RlView v = g_rlp.look(); const RlCfg c = g_rlp.cfg(); char t[160];
    n3pk_title(s, "Roguelike");
    if (RlBusy(v.state)) {
        if (v.choice) {
            n3pk_section(s, v.state == kRlPick ? "Choose a weapon" : v.state == kRlGear ? v.choice == 3 ? "You already carry two" : "Take or keep" : "Choose a door");
            for (int i = 0; i < v.choice && i < 8; ++i) {
                const n3run::PickFace& f = v.face[i];
                if (v.state == kRlGear && f.icon != n3run::kIcLeave && v.choice == 2) snprintf(t, sizeof t, "%s: %s", f.tag, f.name); else snprintf(t, sizeof t, "%s", f.name);
                n3pk_row(s, kRwTake + i, v.state == kRlDoors ? RlpKind(f.kind) : kPgWhite, t, v.state == kRlGear ? f.right : f.tag);
            }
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
    if (v.state == kRlLeaving) {
        n3pk_row(s, kRwStart, v.again ? kPgGreen : kPgWhite, v.again ? "The next run is coming" : "Start a new run", v.again ? "A: do not start" : "A: start");
        n3pk_note(s, kPgYellow, v.again ? "It starts when you have loaded your character." : "The last run ends at the title screen.");
    } else {
        n3pk_row(s, kRwStart, v.no[0] ? kPgDim : v.again ? kPgGreen : kPgWhite, "Start a run", v.no[0] ? "not now" : "A: start");
        if (v.no[0]) { snprintf(t, sizeof t, "%s.", v.no); RlpCap(t); n3pk_note(s, kPgYellow, "%s", t); }
        else if (v.msg[0]) n3pk_note(s, kPgYellow, "%s", v.msg);
    }
    if (!c.who) { snprintf(t, sizeof t, "< %s >", rl::ClassAt(c.cls).name); n3pk_row(s, kRwClass, kPgWhite, "Class", t); }
    snprintf(t, sizeof t, "< %s >", brush::DiffName(c.tier)); n3pk_row(s, kRwTier, kPgWhite, "Difficulty", t);
    n3pk_row(s, kRwRhythm, kPgWhite, rhythm::kName, c.rhythm ? "[ON]" : "[OFF]");
    n3pk_row(s, kRwCode, kPgWhite, "Run code", c.code ? "< My own >" : "< New for every run >");
    if (c.code) {
        char d[8], u[32]; int k = 0; snprintf(d, sizeof d, "%05d", c.code);
        for (int i = 0; i < 5; ++i) k += snprintf(u + k, sizeof u - (size_t)k, i == g_rlpDigit ? "[%c]" : " %c ", d[i]);
        snprintf(t, sizeof t, "< %s >", u); n3pk_row(s, kRwDigits, kPgWhite, c.who ? "Code M" : "Code", t);
    }
    if (v.end.have && (v.end.code != c.code || (v.end.cls == rl::kMine) != (c.who != 0))) { char ct[8]; snprintf(t, sizeof t, "Play the last run's code again: %s", rl::CodeText(v.end.cls, v.end.code, ct)); n3pk_row(s, kRwLast, kPgWhite, t, "A: use it"); }
    n3pk_section(s, "More");
    RlpFinals(s);
    if (v.end.have) { RlpEndText(v.end, t, sizeof t); n3pk_note(s, kPgDim, "Last run: %s", t); }
}
void RlpClass(N3PkSink* s) {
    const RlCfg c = g_rlp.cfg();
    n3pk_title(s, "Class");
    for (int i = 0; i < rl::kClasses; ++i) n3pk_row(s, kRwPick + i, i == c.cls ? kPgGreen : kPgWhite, rl::ClassAt(i).name, i == c.cls ? "chosen" : "A: choose");
    for (int i = 0; i < rl::kClasses; ++i) {
        const rl::ClassRow& k = rl::ClassAt(i);
        n3pk_section(s, k.name);
        n3pk_note(s, kPgDim, "%s", k.how);
        for (int w = 0; w < 2; ++w) n3pk_note(s, kPgDim, "%s: any weapon. Best: %s, %s, %s", w ? "Ninja" : "Samurai", rl::WeaponName(k.pick[w][0]), rl::WeaponName(k.pick[w][1]), rl::WeaponName(k.pick[w][2]));
    }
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
    for (int pass = 0; pass < 4; ++pass) {
        bool head = false;
        for (int d = 0; d < rl::kDefs; ++d) {
            const rl::Def k = rl::DefAt(d); const int is = k.kind == rl::kItArt ? 0 : k.kind == rl::kItCard ? 3 : k.kind == rl::kItTrait ? 2 : 1;
            if (!r.rank[d] || is != pass) continue;
            if (!head) { head = true; n3pk_section(s, pass == 0 ? "Martial Arts" : pass == 1 ? "Ninjutsu and talismans" : pass == 2 ? "Training" : "Cards"); }
            if (pass == 3) { v[0] = 0; if (r.rank[d] > 1) snprintf(v, sizeof v, "x%d", r.rank[d]); }
            else if (pass == 1) snprintf(v, sizeof v, "Rank %d, %d uses", r.rank[d], rl::UsesOf(k, r.rank[d]));
            else snprintf(v, sizeof v, "Rank %d", r.rank[d]);
            n3pk_row(s, kRwThing + d, rl::Active(r, d) ? kPgWhite : kPgDim, k.name, v);
            if (pass) continue;
            const char* const over = rl::OverOf(combos, k.skillId);
            if (over[0]) n3pk_note(s, kPgDim, "Its button is on %s now", over);
            else if (rl::ComboOf(combos, k.skillId)[0]) n3pk_note(s, kPgDim, "%s", rl::ComboOf(combos, k.skillId));
        }
    }
    if (!mine) n3pk_section(s, "Armour");
    for (int i = 0; i < rl::kSlots && !mine; ++i) { snprintf(v, sizeof v, "Level %d", (int)rl::Within(r.armour[i].level, 1, rl::kGearTop)); n3pk_row(s, kRwGear + 2 + i, kPgWhite, r.armour[i].name, v); }
    n3pk_section(s, mine ? "Stats" : "Class and stats");
    if (!mine) n3pk_row(s, kRwGear + 7, kPgWhite, c.passive, c.name);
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
void RlpHud(N3PkSink* s) {
    const RlCfg c = g_rlp.cfg(); char a[24], t[48];
    n3pk_title(s, "HUD");
    n3pk_row(s, kRwHudOn, kPgWhite, "HUD in a fight", c.hud ? "[ON]" : "[OFF]");
    N3PlaceText(c.x, a, sizeof a); snprintf(t, sizeof t, "< %s >", a); n3pk_row(s, kRwHudX, kPgWhite, "Left / right", t);
    N3PlaceText(c.y, a, sizeof a); snprintf(t, sizeof t, "< %s >", a); n3pk_row(s, kRwHudY, kPgWhite, "Up / down", t);
    snprintf(t, sizeof t, "< %d %% >", c.scale); n3pk_row(s, kRwHudSize, kPgWhite, "Size", t);
    n3pk_row(s, kRwHudBack, kPgWhite, "Back to the usual place and size", "A: do it");
}
void RlpEnd(N3PkSink* s) {
    n3pk_title(s, "End the run?");
    n3pk_row(s, kRwStay, kPgWhite, "Keep playing", "A: back");
    n3pk_row(s, kRwReally, kPgOrange, "End the run", "A: end it");
}
void RlpRows(N3Pk*, int page, N3PkSink* s) {
    switch (page) {
        case kPgClass: RlpClass(s); break;
        case kPgBuild: RlpBuild(s); break;
        case kPgRecords: RlpRecords(s); break;
        case kPgHud: RlpHud(s); break;
        case kPgEnd: RlpEnd(s); break;
        default: RlpRoot(s); break;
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
            if (v.no[0]) { char t[128]; snprintf(t, sizeof t, "%s.", v.no); RlpCap(t); n3pk_toast(k, kPgOrange, "%s", t); return; }
            g_rlp.start(c); n3pk_close_menu(k); return;
        case kRwPlay: c.play = c.play == kPlayBoss ? kPlayFull : kPlayBoss; break;
        case kRwWho: c.who = !c.who; break;
        case kRwClass: if (!dir) { n3pk_push(k, kPgClass); k->sel[k->depth - 1] = kRwPick + c.cls; return; } c.cls = round(c.cls, rl::kClasses); break;
        case kRwTier: c.tier = round(c.tier, 4); break;
        case kRwRhythm: c.rhythm = dir ? dir > 0 : !c.rhythm; break;
        case kRwCode: c.code = c.code ? 0 : g_rlp.code(); g_rlpDigit = 0; break;
        case kRwDigits: if (!dir) { g_rlpDigit = (g_rlpDigit + 1) % 5; return; } c.code = n3run::PickCodeDigit(c.code, g_rlpDigit, dir); break;
        case kRwLast: if (dir) return; { char ct[8]; c.code = v.end.code; c.who = v.end.cls == rl::kMine; n3pk_toast(k, kPgGreen, "Run code: %s.", rl::CodeText(v.end.cls, c.code, ct)); break; }
        case kRwRecords: if (!dir) n3pk_push(k, kPgRecords); return;
        case kRwHud: if (!dir) n3pk_push(k, kPgHud); return;
        case kRwBuild: if (!dir) n3pk_push(k, kPgBuild); return;
        case kRwEnd: if (!dir) n3pk_push(k, kPgEnd); return;
        case kRwStay: if (!dir) n3pk_pop(k); return;
        case kRwReally: if (!dir) { g_rlp.leave(); n3pk_close_menu(k); } return;
        case kRwEarly: c.early = dir ? dir > 0 : !c.early; break;
        case kRwHudOn: c.hud = dir ? dir > 0 : !c.hud; break;
        case kRwHudX: c.x = dir ? N3PlaceStep(c.x, dir) : RlCfg{}.x; break;
        case kRwHudY: c.y = dir ? N3PlaceStep(c.y, dir) : RlCfg{}.y; break;
        case kRwHudSize: { static const int st[] = N3_SIZE_STEPS; c.scale = dir ? N3StepList(st, c.scale, dir) : RlCfg{}.scale; break; }
        case kRwHudBack: if (dir) return; c.x = RlCfg{}.x; c.y = RlCfg{}.y; c.scale = RlCfg{}.scale; break;
        default:
            if (dir) return;
            if (id >= kRwTake && id < kRwTake + 8) {
                if (id - kRwTake >= v.choice) return;
                g_rlp.take(id - kRwTake);
                if (v.state == kRlDoors) n3pk_close_menu(k);  // the fight begins; after take or keep the doors come up here
            } else if (id >= kRwPick && id < kRwPick + rl::kClasses) { c.cls = id - kRwPick; g_rlp.set(c); n3pk_pop(k); }
            return;
    }
    g_rlp.set(c);
}
const char* RlpHelp(N3Pk*, int page, int id) {  // under the kit's lock
    static char t[400]; static rl::Run r;
    const RlView v = g_rlp.look(); const RlCfg c = g_rlp.cfg();
    switch (id) {
        case kRwStart:
            if (v.state == kRlLeaving) return "Load your character at the title screen as always. The new run starts by itself right after that. Your saves are untouched.";
            if (c.who) return "Your saves are copied and locked, then you play as you are. Everything you gain, use up or change in the run is gone afterwards. When you die the title screen comes, and your character is as it was.";
            return "Your saves are copied and locked, your own gear and skills are put away. You start with only what your class has and play until you die. "
                   "Then comes the title screen, and your character is as it was.";
        case kRwPlay: return kRlPlayHelp;
        case kRwWho: return kRlWhoHelp;
        case kRwClass: { const rl::ClassRow& k = rl::ClassAt(c.cls); snprintf(t, sizeof t, "%s %s: %s A: all classes.", k.how, k.passive, k.text); return t; }
        case kRwTier: return "How hard and fast the enemies and bosses hit. Each difficulty has its own record.";
        case kRwRhythm: return kRlRhythmHelp;
        case kRwCode: return "The same code gives the same rooms, bosses and doors for the same choices. A code of My build starts with M: there the doors also depend on what you wear. Without a code of your own, every run draws a new one.";
        case kRwDigits: return "Left / Right changes the marked digit, A goes to the next one.";
        case kRwLast: return "Sets the code of your last run for the next ones.";
        case kRwRecords: return "The best run of each class, of My build and of each difficulty: the most rooms, then the shorter time.";
        case kRwHud: return "What you see during a fight: the room, who is left, your time and your cards.";
        case kRwBuild: return v.cls == rl::kMine ? "What this run gave you: training, cards and stats." : "Your weapons, Martial Arts, ninjutsu, talismans, cards, armour and stats.";
        case kRwEnd: return "Ends the run. What you reached counts for the record. The game goes to the title screen.";
        case kRwStay: return "Back to the run.";
        case kRwReally: return "The game goes to the title screen. Load your own character there, it is as it was. What you reached in this run counts for the record.";
        case kRwEarly: return "The next arena begins to load while you fight the last wave, so the way there is dark for a shorter time. Turn it off if fights stutter then.";
        case kRwHudOn: return "Shows the room, the enemies left, your time and your cards during a fight.";
        case kRwHudX: case kRwHudY: return "Left / Right moves it, A puts it back to its usual place.";
        case kRwHudSize: return "Left / Right changes the size, A sets it back to 100 %.";
        case kRwHudBack: return "Top right, 100 %.";
        default: break;
    }
    if (id >= kRwTake && id < kRwTake + 8) {
        const n3run::PickFace& f = v.face[id - kRwTake];
        if (v.state == kRlDoors) { const char* also = strstr(f.foot, "Also"); int n = also ? (int)(also - f.foot) : (int)strlen(f.foot);  // the second reward is in the door's own line
            if (strlen(f.text) + (size_t)n + strlen(v.more[id - kRwTake]) > 234) n = 0;  // the help line holds no more
            snprintf(t, sizeof t, "%s %.*s%s%s", f.text, n, f.foot, n && !also ? ". " : "", v.more[id - kRwTake]); }
        else snprintf(t, sizeof t, "%s %s%s A: %s.", f.text, f.foot, f.foot[0] ? "." : "", v.state == kRlPick ? "take this weapon" : id == kRwTake + v.choice - 1 ? "keep yours" : v.choice == 3 ? "it goes, the find takes its place" : !strcmp(f.right, "Second weapon") ? "take it, you lose nothing" : "take it, the old one is gone");
        return t;
    }
    if (id >= kRwPick && id < kRwPick + rl::kClasses) { const rl::ClassRow& k = rl::ClassAt(id - kRwPick); snprintf(t, sizeof t, "%s: %s Starts with 15 %s and 15 %s.", k.passive, k.text, rl::StatName(k.stat[0]), rl::StatName(k.stat[1])); return t; }
    if (page == kPgRecords && id >= kRwRecord && id < kRwRecord + rl::kRecords) {
        static rl::Records all; g_rlp.records(&all); const rl::Record& q = all.r[id - kRwRecord]; char ct[8];
        snprintf(t, sizeof t, "%d boss%s, on %s, run code %s. %d run%s so far.%s", q.bosses, q.bosses == 1 ? "" : "es", q.date, rl::CodeText(q.cls, q.code, ct), q.runs, q.runs == 1 ? "" : "s", q.assisted ? " Infinite health or another help was on, so it stands apart." : "");
        return t;
    }
    if (page != kPgBuild) return "";
    g_rlp.build(&r);
    if (id == kRwGear + 7) { snprintf(t, sizeof t, "%s", rl::ClassAt(r.cls).text); return t; }
    const bool second = id >= kRwSecond && id < kRwSecond + 2, arm = second || (id >= kRwGear && id < kRwGear + 2);
    if (arm || (id >= kRwGear && id < kRwGear + 7)) {
        const rl::Item& it = second ? r.second[id - kRwSecond] : arm ? r.weapon[id - kRwGear] : r.armour[id - kRwGear - 2]; const int tr = arm ? rl::TraitOf(it) : -1;
        snprintf(t, sizeof t, "%s%s%s", arm ? rl::WeaponName(it.weapon) : it.text, arm ? ". " : "", tr >= 0 ? rl::TraitAt(tr).text : arm ? "No special trait." : "");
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
