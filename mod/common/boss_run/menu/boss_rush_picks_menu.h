// boss_rush_picks_menu.h - the rows of a run with cards (BR_CARDS 1, Roguelike's boss run): "How to play" and "Cards and run code" on its first page, a page of its own (the run
// code, every card), and the three cards themselves while a pick waits. boss_rush_menu.h asks here first for each of its questions; no other menu file knows it.
// Included by the mod's .cpp inside namespace bossrush (before menu/boss_rush_menu.h). Without cards: boss_rush_nopicks_menu.h.
constexpr int uRushPicks = 987;
constexpr int kItPicksOpen = 0xF5F00, kItPlay = 0xF5F01, kItPicksMode = 0xF5F02, kItPicksCode = 0xF5F03, kItPicksLast = 0xF5F04, kItPicksShare = 0xF5F05;
constexpr int kItPicksTake = 0xF5F10;  // + 0..2, a card on offer
constexpr int kItPicksCard = 0xF5F20;  // + card index
constexpr int kItPicksEnd = kItPicksCard + brush::kPickMax;
static_assert(0xF5B00 + brush::kRecMax <= kItPicksOpen && kItPicksEnd <= 0xF6000, "the rows stay between the records and the arenas");
int g_pkDigit = 0;  // which digit of the code Left / Right changes
void RushSetMsgSaved(const char* what);  // boss_rush_menu.h
bool PicksChange(int item, int dir);
void RushPlayFull();  // the mod's .cpp: the player chose the full run: its page comes instead of this one
const char* RushPlayHelp();
bool RushShareHere();  // the mod's .cpp: the page to copy or paste a setup
void RushShareOpen();
void RushSelect(int item);  // boss_rush_menu.h
std::atomic<bool> g_playFlip{false};
void PlayFlip() { g_playFlip.store(true); }  // the page opens because "How to play" was changed: the cursor stays there, else it is on Start
void PlayCursor() { if (!g_playFlip.exchange(false)) RushSelect(0xF5000); }  // kItRushStart

void PicksOpenItems(ItemAdd& add) { if (g_rush.Active() && brush::PickOpen(g_pk)) for (int i = 0; i < brush::kPickOffer; ++i) add(kItPicksTake + i); }
void PlayRootItems(ItemAdd& add) { add(kItPlay); }
void ShareRootItems(ItemAdd& add) { if (RushShareHere()) add(kItPicksShare); }
void PicksRootItems(ItemAdd& add) { add(kItPicksOpen); }
void PicksItems(ItemAdd& add) {
    add(kItPicksMode);
    if (g_rushCfg.pickCode) add(kItPicksCode);
    if (g_pk.code && g_pk.code != g_rushCfg.pickCode) add(kItPicksLast);
    for (int k : {brush::kPkBuff, brush::kPkDeal, brush::kPkCurse})
        for (int i = 0; i < brush::PickCount(); ++i) if (brush::PickAt(i).kind == k) add(kItPicksCard + i);
}
const char* PicksGroup(int item) {
    if (item == kItPicksOpen) return "Rush modifiers";
    if (item == kItPlay || item == kItPicksShare) return "The run";
    if (item >= kItPicksTake && item < kItPicksTake + brush::kPickOffer) return g_pk.stage == brush::kStWay ? "Choose your way to the next boss" : g_pk.stage == brush::kStTrade ? "The trader" : "Take one card, then the next boss comes";
    if (item >= kItPicksMode && item <= kItPicksLast) return "Settings (for the next run)";
    if (item >= kItPicksCard && item < kItPicksEnd) {
        const int k = brush::PickAt(item - kItPicksCard).kind;
        return k == brush::kPkBuff ? "Buffs (help you, a little less score)" : k == brush::kPkDeal ? "Deals (give and take)" : "Curses (harder, more score)";
    }
    return nullptr;
}
bool PicksRowText(int item, bool sel, const char* mk, char* out, size_t n, uint32_t* color) {
    if (item < kItPicksOpen || item >= kItPicksEnd) return false;
    uint32_t c = sel ? cWhite : cGray;
    if (item == kItPlay) snprintf(out, n, "%s How to play: < Boss run >", mk);
    else if (item == kItPicksShare) snprintf(out, n, "%s Copy or paste a setup   A: open", mk);
    else if (item == kItPicksOpen) {
        char code[32] = "a new code for every run";
        if (g_rushCfg.pickCode) snprintf(code, sizeof code, "code %05d", g_rushCfg.pickCode);
        snprintf(out, n, "%s Cards and run code: %s   A: open", mk, code);
    } else if (item == kItPicksMode) snprintf(out, n, "%s Run code: < %s >", mk, g_rushCfg.pickCode ? "My own" : "New for every run");
    else if (item == kItPicksCode) {
        char d[24]; int k = 0;
        snprintf(d, sizeof d, "%05d", g_rushCfg.pickCode);
        char t[40];
        for (int i = 0; i < 5; ++i) k += snprintf(t + k, sizeof t - (size_t)k, i == g_pkDigit ? "[%c]" : " %c ", d[i]);
        snprintf(out, n, "%s Code: %s   Left / Right: change   A: next digit", mk, t);
    } else if (item == kItPicksLast) snprintf(out, n, "%s Code of the %s run: %05d   A: use it", mk, g_rush.Active() ? "running" : "last", g_pk.code);
    else {
        const bool offer = item < kItPicksCard;
        const int i = offer ? g_pk.offer[item - kItPicksTake] : item - kItPicksCard;
        if (offer) {
            const brush::PickFace f = brush::PickFaceOf(g_pk, item - kItPicksTake);
            char both[96]; brush::PickBoth(f.name, f.say, both, sizeof both);
            snprintf(out, n, "%s %s%s%s %s  %s%s%s", mk, g_pk.stage == brush::kStCards ? "Take " : "", both, f.say[0] ? "." : ":", f.text, f.foot, f.right[0] ? "  " : "", f.right);
            if (color) *color = sel ? cWhite : f.kind == brush::kPkBuff ? cGreen : f.kind == brush::kPkDeal ? cYellow : cOrange;
            return true;
        }
        if (i < 0 || i >= brush::PickCount()) { snprintf(out, n, "%s -", mk); if (color) *color = cDim; return true; }
        const brush::PickCard& p = brush::PickAt(i);
        char have[24] = "", score[24];
        if (g_rush.Active() && g_pk.taken[i]) snprintf(have, sizeof have, "  (you have %d)", g_pk.taken[i]);
        if (p.score) snprintf(score, sizeof score, "score %+d%%", p.score); else snprintf(score, sizeof score, "%s", p.once ? "score x2" : "score +0%");
        const char* const say = brush::PickPlain(p.key); char both[96]; brush::PickBoth(p.name, say, both, sizeof both);
        snprintf(out, n, "%s %s%s%s %s  %s%s", mk, p.flags & brush::kPfRare ? "Rare: " : p.flags & brush::kPfMerged ? "Merged: " : "", both, say[0] ? "." : ":", p.text, score, have);
        if (!sel) c = p.kind == brush::kPkBuff ? cGreen : p.kind == brush::kPkDeal ? cYellow : cOrange;
    }
    if (color) *color = c;
    return true;
}
const char* PicksFooter(int item) {
    if (item < kItPicksOpen || item >= kItPicksEnd) return nullptr;
    if (item == kItPlay) return RushPlayHelp();
    if (item == kItPicksShare) return "The bosses, arena, difficulty, modifiers, rules and run code as a short code for a friend. Or look at a code you got, and use it.";
    if (item == kItPicksOpen)
        return "After each boss you first choose the way: a normal fight and one of three cards, an elite fight and a rare card, or the trader, who takes score. Cards count until the run ends, or for the next fight only. Which ones come up follows how you play. The time for it does not count. Harder cards raise the score. A: the run code, and every card.";
    if (item == kItPicksMode) return "The same code gives the same random bosses and the same speed changes. Give it to a friend: with the same run and difficulty, both of you play the same run. The cards come in the same order too, but which of them you are offered depends on your weapons and your style. Someone with fewer DLCs can get other random bosses. Saved.";
    if (item == kItPicksCode) return "Left / Right changes the marked digit, A goes to the next one. Saved.";
    if (item == kItPicksLast) return "Sets this code for your next runs.";
    if (item < kItPicksCard) {  // the whole card: the row cuts a long one
        static char w[260];
        const brush::PickFace f = brush::PickFaceOf(g_pk, item - kItPicksTake);
        if (!f.name[0]) return "No card here.";
        snprintf(w, sizeof w, "%s %s. %s%s%s. A: %s.", f.text, f.tag, f.right, f.right[0] ? ". " : "", f.foot, g_pk.stage == brush::kStCards ? "take this card" : "choose this");
        return w;
    }
    if (const brush::PickCard& p = brush::PickAt(item - kItPicksCard); p.two) {
        static char w[320];
        snprintf(w, sizeof w, "Counts until the run ends. With two: %s%s%s%s", p.two, p.three ? " With three: " : "", p.three ? p.three : "", p.max < 2 ? " (Only a Hungry Ghost makes two.)" : "");
        return w;
    }
    if (const int fl = brush::PickAt(item - kItPicksCard).flags; fl & brush::kPfRare) return "Counts until the run ends. Rare: only for an elite fight, or from the trader. A weapon's card comes up only if you used that weapon in the run.";
    else if (fl & brush::kPfMerged) {
        static char w[160];
        for (int k = 0; k < brush::kPairs; ++k) {
            const brush::PickPair& q = brush::PickPairAt(k);
            if (!std::strcmp(q.to, brush::PickAt(item - kItPicksCard).key)) snprintf(w, sizeof w, "Two cards become this one: %s and %s. Counts until the run ends.", brush::PickAt(brush::PickIndex(q.a)).name, brush::PickAt(brush::PickIndex(q.b)).name);
        }
        return w;
    }
    return brush::PickAt(item - kItPicksCard).once ? "Counts for the next fight only." : "Counts until the run ends. Can come up again until you have all of it.";
}
int PicksAct(int item) {  // as RushAct: 0 = not ours, 1 = done, 2 = done, close the menu
    if (item < kItPicksOpen || item >= kItPicksEnd) return 0;
    g_confirm = -9;
    if (item == kItPicksOpen) { g_uiPages.Enter(uRushPicks, g_sel); g_sel = 0; g_msg[0] = 0; }
    else if (item == kItPicksShare) { g_msg[0] = 0; RushShareOpen(); }
    else if (item == kItPlay || item == kItPicksMode) PicksChange(item, 0);
    else if (item == kItPicksCode) { g_pkDigit = (g_pkDigit + 1) % 5; g_msg[0] = 0; }
    else if (item == kItPicksLast) {
        g_rushCfg.pickCode = g_pk.code;
        char w[48]; snprintf(w, sizeof w, "Run code: %05d.", g_pk.code);
        RushSetMsgSaved(w);
    } else if (item >= kItPicksTake && item < kItPicksTake + brush::kPickOffer) return RushPickTake(item - kItPicksTake) ? 2 : 1;
    return 1;
}
bool PicksChange(int item, int dir) {
    if (item < kItPicksOpen || item >= kItPicksEnd) return false;
    if (item == kItPlay) {
        g_confirm = -9; g_msg[0] = 0;
        RushPlayFull();
    } else if (item == kItPicksMode) {
        g_rushCfg.pickCode = g_rushCfg.pickCode ? 0 : RushPickCode();
        RushSetMsgSaved(g_rushCfg.pickCode ? "Run code: my own." : "Run code: new for every run.");
    } else if (item == kItPicksCode && dir) {
        g_rushCfg.pickCode = brush::PickCodeDigit(g_rushCfg.pickCode, g_pkDigit, dir);
        char w[48]; snprintf(w, sizeof w, "Run code: %05d.", g_rushCfg.pickCode);
        RushSetMsgSaved(w);
    }
    return true;
}
