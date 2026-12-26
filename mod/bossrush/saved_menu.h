// saved_menu.h - "Saved runs and codes" of Boss Rush's run page: keep the run that is picked now, copy it as a code, paste one, look at it, then save or cancel; a saved run is
// used, copied, renamed or deleted on its own page. Nothing here changes the picked run but "Use this run", which keeps an own list that is not saved yet first.
// What a run is, its code and the file: common/boss_run/saved_runs_calc.h; what is said of it: common/boss_run/menu/boss_rush_saved_view.h. The codes are the Menu tool's (common/codes_client.h): without them there is no row of all this.
// Included by bossrush.cpp inside namespace bossrush, after menu/boss_rush_menu.h, which asks the Own... functions here first. Worker only.
constexpr int uSaved = 991, uSavedOne = 992, uSavedNew = 993, uSavedName = 994;
constexpr int kItSaved = 0xF5F00, kItSvKeep = 0xF5F01, kItSvCopyNow = 0xF5F02, kItSvPaste = 0xF5F03, kItSvUse = 0xF5F04, kItSvCopy = 0xF5F05, kItSvRename = 0xF5F06,
              kItSvDelete = 0xF5F07, kItSvSave = 0xF5F08, kItSvCancel = 0xF5F09, kItSvLetter = 0xF5F0A, kItSvErase = 0xF5F0B, kItSvNamed = 0xF5F0C, kItSvNone = 0xF5F0D;
constexpr int kItSvRow = 0xF5F10;   // + number of the saved run
constexpr int kItSvInfo = 0xF5F60;  // + line of what is in a run
static_assert(kItSvRow + saved::kMax <= kItSvInfo && kItRushRecRow + brush::kRecMax <= kItSaved && kItSvInfo + 0xA0 <= kItRushArenaPick, "rows overlap");
static const char k_sv_abc[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -+()";
constexpr int kSvAbc = (int)sizeof k_sv_abc - 1;
N3Codes g_svCodes;                  // Nioh3Mod_Init
saved::Book g_svBook;
bool g_svRead = false;
saved::Run g_svRun;                 // the one that is looked at: a saved one, or a pasted one
int g_svAt = 0, g_svLetter = 0;
std::string g_svName;

std::wstring SvPath() { return DataPath(L"Nioh3BossRush_saved.txt"); }
bool SvDecode(const std::string& code, saved::Run& r) {
    char why[200];
    const std::wstring w(code.begin(), code.end());
    return g_svCodes.api && g_svCodes.api->read(g_svCodes.kind, w.c_str(), saved::Walk, &r, why, sizeof why);
}
std::string SvEncode(saved::Run r) {
    static char out[N3CODE_TEXT];
    return g_svCodes.api && g_svCodes.api->write(g_svCodes.kind, saved::Walk, &r, out, sizeof out) ? out : "";
}
void SvLoad() {
    if (g_svRead || !g_svCodes.api) return;
    g_svRead = true;
    std::string t;
    if (!ReadText(SvPath(), t)) return;
    saved::FileParse(t, g_svBook, [](const std::string& code, saved::Run& r) { return SvDecode(code, r); });
    Log("BossRush: %d saved runs, %d lines cannot be read and stay", saved::Count(g_svBook), (int)g_svBook.l.size() - saved::Count(g_svBook));
}
bool SvStore() {
    if (WriteTextAtomic(SvPath(), saved::FileText(g_svBook))) return true;
    Log("BossRush: saved runs NOT written (%lu)", GetLastError());
    return false;
}
// a new saved run, its name with a number when it is taken. "" = not saved, g_msg says why
std::string SvAdd(saved::Run r) {
    if (saved::Count(g_svBook) >= saved::kMax) { snprintf(g_msg, sizeof g_msg, "%d runs are saved. Delete one first.", saved::kMax); return ""; }
    snprintf(r.name, sizeof r.name, "%s", saved::FreeName(g_svBook, r.name).c_str());
    saved::Line l;
    l.text = SvEncode(r); l.ok = true; l.run = r;
    if (l.text.empty()) { snprintf(g_msg, sizeof g_msg, "This run could not be saved."); return ""; }
    g_svBook.l.push_back(l);
    if (!SvStore()) { g_svBook.l.pop_back(); snprintf(g_msg, sizeof g_msg, "This run could not be saved: the file cannot be written."); return ""; }
    return r.name;
}
const std::vector<SvLine>& SvShown() {  // drawn every frame: worked out twice a second, or at once for another run
    static std::vector<SvLine> l;
    static uint64_t at = 0;
    static saved::Run was;
    const uint64_t t = Ms();
    if (!at || t - at > 500 || !saved::Same(was, g_svRun) || memcmp(was.rule, g_svRun.rule, sizeof was.rule)) { at = t; was = g_svRun; l = SvLines(g_svRun); }
    return l;
}
void SvEnter(int page) { g_uiPages.Enter(page, g_sel); g_sel = 0; g_confirm = -9; g_msg[0] = 0; }
void SvCopy(const saved::Run& run) {
    saved::Run r = run;
    char say[160] = "";
    const int n = g_svCodes.api->copy(g_svCodes.kind, saved::Walk, &r, say, sizeof say);
    snprintf(g_msg, sizeof g_msg, "%s", say);
    Log("BossRush: copy code of \"%s\": %d characters", r.name, n);
}
// The picked run becomes this one. An own list that is saved nowhere is saved first
void SvUse(const saved::Run& r) {
    if (g_rush.Active()) { snprintf(g_msg, sizeof g_msg, "A run is on. End it first."); return; }
    std::string kept;
    if (!g_rushCfg.custom.empty()) {
        const saved::Run own = SvNow(true);
        if (!saved::Same(own, r) && saved::Find(g_svBook, own) < 0) { kept = SvAdd(own); if (kept.empty()) return; }
    }
    const int no = SvTake(r);
    char w[200];
    snprintf(w, sizeof w, "Picked: %s.%s%s%s", r.name, kept.empty() ? "" : (" Your run before is saved as " + kept + ".").c_str(), no ? " Some Fight options need Training on." : "", " Start is above.");
    while (g_uiPages.page != uRush && g_uiPages.Back(g_sel)) {}
    RushSelect(kItRushStart);
    RushSetMsgSaved(w);
    Log("BossRush: saved run \"%s\" picked: %d bosses, %s, %d Fight options could not be set%s%s", r.name, (int)r.ids.size(), brush::DiffName(r.difficulty), no, kept.empty() ? "" : ", kept before it: ", kept.c_str());
}

// ---- what menu/boss_rush_menu.h asks
bool OwnPage(int p) { return p >= uSaved && p <= uSavedName; }
void OwnRootItems(ItemAdd& add) { if (g_svCodes.api) add(kItSaved); }
void OwnItems(ItemAdd& add) {
    SvLoad();
    const int p = g_uiPages.page;
    if (p == uSaved) {
        add(kItSvKeep); add(kItSvCopyNow); add(kItSvPaste);
        const int n = saved::Count(g_svBook);
        if (!n) add(kItSvNone);
        for (int i = 0; i < n; ++i) add(kItSvRow + i);
        return;
    }
    if (p == uSavedName) { add(kItSvLetter); add(kItSvErase); add(kItSvNamed); return; }
    if (p == uSavedOne) { add(kItSvUse); add(kItSvCopy); add(kItSvRename); add(kItSvDelete); }
    else { add(kItSvSave); add(kItSvCancel); }
    for (int i = 0; i < (int)SvShown().size() && i < 0xA0; ++i) add(kItSvInfo + i);
}
const char* OwnTitle(int p) {
    static char t[96];
    if (!OwnPage(p)) return nullptr;
    if (p == uSaved) return "Saved runs and codes";
    if (p == uSavedName) snprintf(t, sizeof t, "New name: %s_", g_svName.c_str());
    else snprintf(t, sizeof t, p == uSavedNew ? "Pasted run: %s" : "Saved run: %s", g_svRun.name);
    return t;
}
const char* OwnGroup(int item) {
    if (item == kItSaved) return "The run";
    if (!OwnPage(g_uiPages.page)) return nullptr;
    if (item >= kItSvInfo && item < kItSvInfo + (int)SvShown().size()) return SvShown()[(size_t)(item - kItSvInfo)].group;
    if (item == kItSvKeep || item == kItSvCopyNow) return "The run you picked";
    if (item == kItSvPaste) return "From somebody else";
    if (item == kItSvNone || (item >= kItSvRow && item < kItSvRow + saved::kMax)) return "Saved runs";
    return g_uiPages.page == uSavedName ? "Name" : g_uiPages.page == uSavedNew ? "Keep it?" : "This run";
}
bool OwnRowText(int item, bool sel, const char* mk, char* out, size_t n, uint32_t* color) {
    if (item < kItSaved || item >= kItSvInfo + 0xA0) return false;
    uint32_t c = sel ? cWhite : cGray;
    if (item >= kItSvInfo) {
        const auto& l = SvShown();
        const size_t i = (size_t)(item - kItSvInfo);
        snprintf(out, n, "%s %s", mk, i < l.size() ? l[i].text.c_str() : "");
        if (!sel && i < l.size()) c = l[i].color;
    } else if (item >= kItSvRow) {
        const saved::Line* l = saved::At(g_svBook, item - kItSvRow);
        if (l) snprintf(out, n, "%s %-26.26s %d boss%s, %s   A: open", mk, l->run.name, (int)l->run.ids.size(), l->run.ids.size() == 1 ? "" : "es", brush::DiffName(l->run.difficulty));
        else snprintf(out, n, "%s ?", mk);
    } else switch (item) {
        case kItSaved: { SvLoad(); const int k = saved::Count(g_svBook); if (k) snprintf(out, n, "%s Saved runs and codes (%d)   A: open", mk, k); else snprintf(out, n, "%s Saved runs and codes   A: open", mk); break; }
        case kItSvKeep: snprintf(out, n, "%s Save it: %s   A: save", mk, brush::PresetName(g_rushCfg.preset)); break;
        case kItSvCopyNow: snprintf(out, n, "%s Copy code   A: copy", mk); break;
        case kItSvPaste: snprintf(out, n, "%s Paste code   A: look at it", mk); break;
        case kItSvNone: snprintf(out, n, "%s none yet", mk); c = sel ? cWhite : cDim; break;
        case kItSvUse: snprintf(out, n, "%s Use this run   A: pick it", mk); c = sel ? cWhite : cGreen; break;
        case kItSvCopy: snprintf(out, n, "%s Copy code   A: copy", mk); break;
        case kItSvRename: snprintf(out, n, "%s Rename   A: open", mk); break;
        case kItSvDelete: snprintf(out, n, "%s Delete   A: delete (asks first)", mk); break;
        case kItSvSave: snprintf(out, n, "%s Save this run%s   A: save", mk, saved::HasName(g_svBook, g_svRun.name) ? " (with a number, you have one of this name)" : ""); c = sel ? cWhite : cGreen; break;
        case kItSvCancel: snprintf(out, n, "%s Cancel   A: nothing is kept", mk); break;
        case kItSvLetter: snprintf(out, n, "%s Letter: < %c >   A: add", mk, k_sv_abc[g_svLetter] == ' ' ? '_' : k_sv_abc[g_svLetter]); break;
        case kItSvErase: snprintf(out, n, "%s Erase the last letter   A: erase", mk); break;
        case kItSvNamed: snprintf(out, n, "%s Save this name   A: save", mk); break;
        default: snprintf(out, n, "%s ?", mk); break;
    }
    if (color) *color = c;
    return true;
}
const char* OwnFooter(int item) {
    switch (item) {
        case kItSaved: return "Keep runs under a name, copy one as a short code for a friend, or paste a code.";
        case kItSvKeep: return "Bosses in order, arena, difficulty, modifiers and the Fight options that change the fight. A random run keeps the bosses it has drawn now.";
        case kItSvCopyNow: case kItSvCopy: return "The run as a short text on the clipboard. Your records, your health and damage help and your favorites are not in it.";
        case kItSvPaste: return "Takes the code you copied. You see the run first, then you save it or not. Your own runs stay.";
        case kItSvUse: return "It becomes your custom run, with its arena, difficulty and Fight options. A custom run you have not saved is saved first.";
        case kItSvRename: return "Another name for it. A code you copy after that has it too.";
        case kItSvDelete: return "Removes it from the saved runs. The run that is picked now stays.";
        case kItSvSave: return "Adds it to your saved runs. Use it from there.";
        case kItSvCancel: return "Back without saving.";
        case kItSvLetter: return "Left / Right picks a letter, A adds it to the name.";
        case kItSvErase: case kItSvNamed: return "At most 24 letters.";
        default: break;
    }
    if (item >= kItSvRow && item < kItSvRow + saved::kMax) return "A: use it, copy its code, rename or delete it.";
    if (item == kItSvNone || (item >= kItSvInfo && item < kItSvInfo + 0xA0)) return "Only to read.";
    return nullptr;
}
bool OwnAct(int item) {
    if (item < kItSaved || item >= kItSvInfo + 0xA0) return false;
    const int was = g_confirm;
    if (item != kItSvDelete) g_confirm = -9;
    if (!g_svCodes.api) return true;
    if (item == kItSaved) { SvEnter(uSaved); return true; }
    if (item == kItSvKeep || item == kItSvCopyNow) {
        const saved::Run r = SvNow(false);
        if (r.ids.empty()) { snprintf(g_msg, sizeof g_msg, "This run has no bosses."); return true; }
        if (item == kItSvCopyNow) { SvCopy(r); return true; }
        const std::string name = SvAdd(r);
        if (!name.empty()) snprintf(g_msg, sizeof g_msg, "Saved as %s.", name.c_str());
        return true;
    }
    if (item == kItSvPaste) {
        char why[200] = "";
        saved::Run r;
        if (!g_svCodes.api->paste(g_svCodes.kind, saved::Walk, &r, why, sizeof why)) { snprintf(g_msg, sizeof g_msg, "%s", why); Log("BossRush: paste code: %s", why); return true; }
        g_svRun = r;
        SvEnter(uSavedNew);
        return true;
    }
    if (item >= kItSvRow && item < kItSvRow + saved::kMax) {
        const saved::Line* l = saved::At(g_svBook, item - kItSvRow);
        if (!l) return true;
        g_svAt = item - kItSvRow; g_svRun = l->run;
        SvEnter(uSavedOne);
        return true;
    }
    if (item == kItSvSave) {
        const std::string name = SvAdd(g_svRun);
        if (name.empty()) return true;
        g_uiPages.Back(g_sel);
        RushSelect(kItSvRow + saved::Count(g_svBook) - 1);
        snprintf(g_msg, sizeof g_msg, "Saved as %s.", name.c_str());
        Log("BossRush: pasted run saved as \"%s\", %d bosses", name.c_str(), (int)g_svRun.ids.size());
        return true;
    }
    if (item == kItSvCancel) { g_msg[0] = 0; g_uiPages.Back(g_sel); return true; }
    saved::Line* const one = saved::At(g_svBook, g_svAt);
    if (item == kItSvUse) { SvUse(g_svRun); return true; }
    if (item == kItSvCopy) { SvCopy(g_svRun); return true; }
    if (item == kItSvRename) { g_svName = g_svRun.name; g_svLetter = 0; SvEnter(uSavedName); return true; }
    if (item == kItSvDelete) {
        if (was != item) { g_confirm = item; snprintf(g_msg, sizeof g_msg, "Delete %s for good? A confirm / B back.", g_svRun.name); return true; }
        g_confirm = -9;
        if (!one) return true;
        const saved::Book old = g_svBook;
        g_svBook.l.erase(g_svBook.l.begin() + (one - g_svBook.l.data()));
        if (!SvStore()) { g_svBook = old; snprintf(g_msg, sizeof g_msg, "Not deleted: the file cannot be written."); return true; }
        g_uiPages.Back(g_sel);
        g_sel = 0;
        snprintf(g_msg, sizeof g_msg, "Deleted: %s.", g_svRun.name);
        return true;
    }
    if (item == kItSvLetter) { if ((int)g_svName.size() < saved::kName - 1) g_svName += k_sv_abc[g_svLetter]; else snprintf(g_msg, sizeof g_msg, "The name is full."); return true; }
    if (item == kItSvErase) { if (!g_svName.empty()) g_svName.pop_back(); return true; }
    if (item == kItSvNamed && one) {
        while (!g_svName.empty() && g_svName.back() == ' ') g_svName.pop_back();
        if (g_svName.empty() || g_svName[0] == ' ') { snprintf(g_msg, sizeof g_msg, "A name starts with a letter."); return true; }
        const saved::Line old = *one;
        if (g_svName != old.run.name) {
            one->ok = false;  // its own name is free
            const std::string name = saved::FreeName(g_svBook, g_svName);
            one->ok = true;
            snprintf(one->run.name, sizeof one->run.name, "%s", name.c_str());
            one->text = SvEncode(one->run);
            if (one->text.empty() || !SvStore()) { *one = old; snprintf(g_msg, sizeof g_msg, "The name could not be saved."); return true; }
            g_svRun = one->run;
        }
        g_uiPages.Back(g_sel);
        snprintf(g_msg, sizeof g_msg, "Its name: %s.", g_svRun.name);
    }
    return true;
}
bool OwnChange(int item, int dir) {
    if (item < kItSaved || item >= kItSvInfo + 0xA0) return false;
    if (item == kItSvLetter && dir) g_svLetter = (g_svLetter + (dir < 0 ? kSvAbc - 1 : 1)) % kSvAbc;
    return true;
}
