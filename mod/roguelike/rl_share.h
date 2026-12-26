// rl_share.h - Roguelike: copy the setup as a code, paste one, look at it, use it or not, and go back (rl_page.h shows it: kPgShare). What is in a code: rl_share_calc.h; the
// codes themselves are the Menu tool's (common/codes_client.h). The page and the end card only leave a wish: the worker does it, because the boss run's lists and rules are its.
// A pasted code changes nothing before "Use this setup". What was set before that is kept in Nioh3Roguelike_before.txt until the player goes back or uses another one.
// At file scope, after rl_boss.h and rl_share_calc.h. Worker only, but the wishes and the view.
#pragma once
namespace roguelike {
N3Codes g_rlCodes;
std::atomic<int> g_rlsAsk{0};            // RlAskCode
SRWLOCK g_rlsLock = SRWLOCK_INIT;
RlShareView g_rlsView;                   // g_rlsLock
rlshare::Setup g_rlsNew;                 // the pasted one
std::wstring RlsPath() { return bossrush::DataPath(L"Nioh3Roguelike_before.txt"); }

rlshare::Setup RlsNow(int play) {
    rlshare::Setup s; const RlCfg c = RlCfgGet();
    s.play = play; s.own = (int)RlOwns(); s.rhythm = c.rhythm;
    if (play == kPlayBoss) { bossrush::RushLoad(); s.boss = bossrush::SvNow(false); s.code = bossrush::g_rushCfg.pickCode; return s; }
    s.who = c.who; s.cls = c.cls; s.tier = c.tier; s.code = c.code; s.sam = c.sam; s.nin = c.nin; s.spirit = c.spirit;
    return s;
}
// the last run that was played this way. how: how far, in words; "" = none, then s is not filled
bool RlsLast(int play, rlshare::Setup* s, char* how, int cap) {
    how[0] = 0;
    if (play == kPlayBoss) {
        const brush::Run& r = bossrush::g_rush;
        if (r.phase != brush::kDone || r.e.empty() || !bossrush::g_pk.code || r.diff != brush::DiffName(bossrush::g_rushCfg.difficulty)) return false;  // set to another difficulty since: not the same run
        if (s) { *s = RlsNow(play); s->code = bossrush::g_pk.code; s->boss.ids.clear(); for (const brush::Entry& e : r.e) s->boss.ids.push_back(e.id); }
        char t[32]; snprintf(how, (size_t)cap, "%d of %d boss%s, %s", r.Cleared(), r.Total(), r.Total() == 1 ? "" : "es", n3run::TimeText(r.Elapsed(0), t, sizeof t));
        return true;
    }
    const RlEndInfo& e = g_rl.end;
    if (!e.have) return false;
    if (s) {
        *s = RlsNow(play); s->who = e.cls == rl::kMine; s->cls = s->who ? 0 : e.cls; s->tier = e.tier; s->rhythm = e.rhythm; s->code = e.code;
        s->sam = s->who ? 0 : e.pick[0] + 1; s->nin = s->who ? 0 : e.pick[1] + 1; s->spirit = s->who ? 0 : e.spirit;
    }
    RlpEndText(e, how, cap);
    return true;
}
bool RlsCopy(rlshare::Setup s, const char* how, char* say, int cap) {  // how: the words before the code, nullptr = only the code
    static char code[N3CODE_TEXT], all[N3CODE_TEXT + 256];
    if (!how) { const int n = g_rlCodes.api->copy(g_rlCodes.kind, rlshare::SetupWalk, &s, say, cap); Log("Roguelike: copy code: %d characters", n); return n > 0; }
    const int n = g_rlCodes.api->write(g_rlCodes.kind, rlshare::SetupWalk, &s, code, sizeof code);
    if (n > 0) snprintf(all, sizeof all, "Roguelike, %s, %s: %s. Try the same run:\r\n%s", s.play == kPlayBoss ? "Boss run" : s.who ? "My build" : rl::ClassAt(s.cls).name, brush::DiffName(s.play == kPlayBoss ? s.boss.difficulty : s.tier), how, code);
    const bool ok = n > 0 && g_rlCodes.api->clip_put(all);
    snprintf(say, (size_t)cap, "%s", ok ? "Copied, with how far you came. Paste it into a chat." : n > 0 ? "The clipboard is in use. Try again." : "This run could not be made into a code.");
    Log("Roguelike: copy the last run's code: %d characters%s", n, ok ? "" : ", not copied");
    return ok;
}
bool RlsEndCopy(char* say, int cap) {
    rlshare::Setup s; char how[96];
    return RlsLast(kPlayFull, &s, how, sizeof how) && RlsCopy(s, how, say, cap);
}

void RlsPut(RlShareView& v, const char* group, uint32_t color, const char* fmt, ...) {
    if (v.n >= (int)(sizeof v.line / sizeof *v.line)) return;
    RlShareLine& l = v.line[v.n++]; l.color = color; snprintf(l.group, sizeof l.group, "%s", group);
    va_list a; va_start(a, fmt); vsnprintf(l.text, sizeof l.text, fmt, a); va_end(a);
}
void RlsLines(const rlshare::Setup& s, RlShareView& v) {
    const char* const g = "In this setup"; char ct[8];
    RlsPut(v, g, kPgWhite, "How to play: %s", s.play == kPlayBoss ? "Boss run" : "Full run");
    if (s.play == kPlayBoss) {
        if (s.code) RlsPut(v, g, kPgWhite, "Run code: %05d", s.code); else RlsPut(v, g, kPgWhite, "Run code: a new one for every run");
        RlsPut(v, g, kPgWhite, "%s: %s", rhythm::kName, s.rhythm ? "on" : "off");
        for (const bossrush::SvLine& l : bossrush::SvLines(s.boss)) RlsPut(v, l.group, l.color, "%s", l.text.c_str());
        return;
    }
    RlsPut(v, g, kPgWhite, "Who you play: %s", s.who ? "My build, your own character" : rl::ClassAt(s.cls).name);
    if (!s.who) {
        const auto arm = [&](int style, int pick) { return pick ? rl::WeaponName(rl::StartWeapon(s.cls, style, pick - 1)) : "you choose it"; };
        if (s.sam || s.nin) RlsPut(v, g, kPgWhite, "Start weapons: %s, %s", arm(0, s.sam), arm(1, s.nin)); else RlsPut(v, g, kPgWhite, "Start weapons: you choose them in the run");
        RlsPut(v, g, kPgWhite, "Guardian Spirit: %s", rl::SpiritAt(s.spirit).name);
    }
    RlsPut(v, g, kPgWhite, "Difficulty: %s", brush::DiffName(s.tier));
    RlsPut(v, g, kPgWhite, "%s: %s", rhythm::kName, s.rhythm ? "on" : "off");
    if (!s.code) { RlsPut(v, g, kPgWhite, "Run code: a new one for every run"); return; }
    RlsPut(v, g, kPgWhite, "Run code: %s", rl::CodeText(s.who ? rl::kMine : s.cls, s.code, ct));
    if (s.old) RlsPut(v, g, kPgOrange, "Made with an older version: this code gives other rooms and rewards now.");
    if (s.own != (int)RlOwns()) RlsPut(v, g, kPgOrange, s.own & ~(int)RlOwns() ? "Made with a DLC you do not have: some of your rooms and bosses differ." : "Made without one of your DLCs: some of your rooms and bosses differ.");
    if (!s.who && RlMetaBonusNow().Any()) RlsPut(v, g, kPgOrange, "%s", kRlMetaCode);
    if (s.who) RlsPut(v, g, kPgOrange, "The doors depend on what you wear, so yours may differ.");
}

// ---- the way back ----
std::string RlsKeep() {  // both ways to play, as they are set
    const RlCfg c = RlCfgGet(); bossrush::RushLoad(); const saved::Run r = bossrush::SvNow(false);
    char b[160]; int k = snprintf(b, sizeof b, "rl %d %d %d %d %d %d %d %d", c.play, c.who, c.cls, c.tier, c.code, c.sam, c.nin, c.rhythm);
    for (int v : r.rule) k += snprintf(b + k, sizeof b - (size_t)k, " %d", v);
    snprintf(b + k, sizeof b - (size_t)k, " %d", c.spirit);  // last: a file from before has none
    return std::string(b) + "\n" + brush::SaveText(bossrush::g_rushCfg);
}
bool RlsBack() {
    std::string t; if (!bossrush::ReadText(RlsPath(), t)) return false;
    RlCfg c = RlCfgGet(); saved::Run r; int at = 0;
    int* const cfg[] = {&c.play, &c.who, &c.cls, &c.tier, &c.code, &c.sam, &c.nin, &c.rhythm}; const int cn = (int)(sizeof cfg / sizeof *cfg);
    if (strncmp(t.c_str(), "rl", 2)) return false;
    at = 2;
    for (int i = 0; i < cn + saved::kRuleN; ++i) { int v = 0, used = 0; if (sscanf(t.c_str() + at, "%d%n", &v, &used) != 1) return false; at += used; if (i < cn) *cfg[i] = v; else r.rule[i - cn] = v; }
    { int v = 0; const size_t end = t.find('\n'); if (sscanf(t.substr(0, end).c_str() + (at < (int)end ? at : (int)end), "%d", &v) == 1) c.spirit = v; }
    brush::Settings s; if (!brush::LoadText(t.substr(t.find('\n') + 1), s)) return false;
    for (int i = 0; i < saved::kRuleN; ++i) if (r.rule[i] < saved::kRules[i].lo || r.rule[i] > saved::kRules[i].hi) r.rule[i] = -1;
    brush::Settings& now = bossrush::g_rushCfg;
    s.hud = now.hud; s.hudPos = now.hudPos; s.kiColors = now.kiColors; s.picks = now.picks; s.oldWeather = now.oldWeather;  // not the setup's
    bossrush::SvTake(r);  // the rules; the rest is put back whole
    now = s; bossrush::RushSave(); RlCfgSet(c);
    DeleteFileW(RlsPath().c_str());
    return true;
}
bool RlsUse(const rlshare::Setup& s, char* say, int cap) {
    if (g_rl.state != kRlOff || bossrush::g_rush.Active()) { snprintf(say, (size_t)cap, "A run is on. End it first."); return false; }
    if (!bossrush::WriteTextAtomic(RlsPath(), RlsKeep())) { snprintf(say, (size_t)cap, "Not used: your setup could not be kept, the file cannot be written."); return false; }
    RlCfg c = RlCfgGet(); c.play = s.play; c.rhythm = s.rhythm; int no = 0;
    if (s.play == kPlayBoss) { no = bossrush::SvTake(s.boss); bossrush::g_rushCfg.pickCode = s.code; bossrush::RushSave(); }
    else { c.who = s.who; if (!s.who) { c.cls = s.cls; c.spirit = s.spirit; } c.sam = s.sam; c.nin = s.nin; c.tier = s.tier; c.code = s.code; }
    RlCfgSet(c);
    snprintf(say, (size_t)cap, "This setup is yours now.%s B: back, then Start.", no ? " Some Fight options need Training on." : "");
    return true;
}

void RlShareTick() {  // the worker, every pass
    static uint64_t next = 0; static RlShareView v; static bool look = false;  // v: what the page gets
    if (!g_rlCodes.api) return;
    const int ask = g_rlsAsk.exchange(0);
    const uint64_t now = Ms();
    if (!ask && (now < next && next - now < 2000)) return;
    next = now + 500;
    if (ask) {
        v.say[0] = 0; v.good = true;
        if (ask == kCaOpen || ask == kCaDrop) look = false;
        if (ask == kCaCopy) v.good = RlsCopy(RlsNow(RlCfgGet().play), nullptr, v.say, sizeof v.say);
        if (ask == kCaLast) { rlshare::Setup s; char how[96]; if (RlsLast(RlCfgGet().play, &s, how, sizeof how)) v.good = RlsCopy(s, how, v.say, sizeof v.say); }
        if (ask == kCaPaste) {
            rlshare::Setup s; look = v.good = g_rlCodes.api->paste(g_rlCodes.kind, rlshare::SetupWalk, &s, v.say, sizeof v.say) != 0;
            if (look) { g_rlsNew = s; v.say[0] = 0; }
            Log("Roguelike: paste code: %s", look ? "shown" : v.say);
        }
        if (ask == kCaUse && look) { v.good = RlsUse(g_rlsNew, v.say, sizeof v.say); if (v.good) look = false; Log("Roguelike: use the pasted setup: %s", v.say); }
        if (ask == kCaBefore) { v.good = !bossrush::g_rush.Active() && g_rl.state == kRlOff && RlsBack(); snprintf(v.say, sizeof v.say, "%s", v.good ? "Your setup from before is back." : "It could not be put back."); Log("Roguelike: %s", v.say); }
    }
    v.look = look; v.n = 0;
    if (look) RlsLines(g_rlsNew, v);
    v.before = GetFileAttributesW(RlsPath().c_str()) != INVALID_FILE_ATTRIBUTES;
    RlsLast(RlCfgGet().play, nullptr, v.last, sizeof v.last);
    AcquireSRWLockExclusive(&g_rlsLock); g_rlsView = v; ReleaseSRWLockExclusive(&g_rlsLock);
}
void RlShareStart() {  // once, before the page is published
    if (!N3CodesStart(&g_rlCodes, g_core, &rlshare::kKind)) { Log("Roguelike: " N3_CODES_NONE); return; }
    g_rlp.share = [](int ask) { g_rlsAsk.store(ask); };
    g_rlp.shared = [](RlShareView* out) { AcquireSRWLockShared(&g_rlsLock); *out = g_rlsView; ReleaseSRWLockShared(&g_rlsLock); };
    g_rlEndCopy = RlsEndCopy;
}
}  // namespace roguelike
