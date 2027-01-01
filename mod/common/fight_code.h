// fight_code.h - the rows "Copy code" and "Paste code" of the page "Fight options", and what a pasted one shows before it is used. Included in the middle of fight_options.h,
// so every mode has them. The code (N3FO1-..., the Menu tool's service "codes": shared/abi/codes_abi.h) holds every rule of the page, but not "Keep my items and gear" and "Boss infinite health".
// What a pasted code changed is kept as a code too: the Bosses tool holds it (bosses_abi.h v7), so "Undo" is there in every mode.
// CODES ARE OUT THERE: another order or size in Walk, or another usual in kSpec, makes the old ones wrong. New rules go last; an older version skips them.
// Test: common/tests/fight_code_test.cpp.
#pragma once
#include <windows.h>
#include <string.h>
#include "tool_bind.h"
#include "codes_client.h"
#include "../shared/abi/bosses_abi.h"
#ifndef FO_NOW                             // a test's clock
#define FO_NOW() GetTickCount64()
#endif
namespace fightopt { namespace code {
struct Spec { int rule, lo, hi, step, usual; };  // usual: is written shorter; it stays as it is, whatever the default is one day
constexpr Spec kSpec[] = {{N3_BR_FINAL_BLOW, 0, 1, 1, 1}, {N3_BR_NO_GRAPPLE, 0, 1, 1, 0}, {N3_BR_COMBO_MS, 200, 5000, 100, 1000}, {N3_BR_LOOT, 0, 1, 1, 0}, {N3_BR_DEATH_ANIM, 0, 1, 1, 0},
                          {N3_BR_FINAL_BLOW_MS, 500, 30000, 100, 6000}, {N3_BR_INF_HEALTH, 0, 2, 1, 0}, {N3_BR_INF_KI, 0, 1, 1, 0}, {N3_BR_DAMAGE, 10, 1000, 1, 100}, {N3_BR_BOSS_DAMAGE, 0, 1000, 1, 100},
                          {N3_BR_BOSS_SPEED, 10, 300, 1, 100}, {N3_BR_NUMBERS, 0, 1, 1, 0}, {N3_BR_DARK_REALM, 0, 1, 1, 0}, {N3_BR_INSTANT_RESET, 0, 1, 1, 0}, {N3_BR_NORMAL_DEATH, 0, 1, 1, 0}};
constexpr int kN = (int)(sizeof kSpec / sizeof kSpec[0]);
static_assert(kN == kRowN - 1, "every rule of the page is in the code but Boss infinite health: a test switch, not a way to play");
struct Values { int v[kN]; };              // -1 = not in it
constexpr N3CodeKind kKind = {(uint32_t)sizeof(N3CodeKind), 1, "FO", "Fight options", "Fight options in Boss Practice or Boss Rush", nullptr, nullptr};
enum { F_COUNT = 1, F_HOW, F_VALUE = 64 };  // word() uses field and field + 32
inline int32_t Walk(N3Coder* c, void* data) {
    Values& x = *static_cast<Values*>(data);
    if (c->reading) for (int& v : x.v) v = -1;
    const int n = c->num(c, F_COUNT, kN, 5, 0, 0);
    int was = 1;
    for (int i = 0; i < n && !c->bad; ++i) {
        const Spec* const s = i < kN ? &kSpec[i] : nullptr;
        int v = s ? x.v[i] : -1;
        const int other = s && !s->usual;  // the one of 0 and 1 that is not usual
        const int how = c->num(c, F_HOW, v < 0 ? 0 : v == s->usual ? 1 : v == other ? 2 : 3, 2, (uint32_t)was, 0);
        was = how;
        int word = 0;
        if (how == 3) word = (int)c->word(c, F_VALUE * (uint32_t)(i + 1), s && v > 0 ? (uint32_t)(v / s->step) : 0, 0, 0);
        if (!s || !c->reading) continue;
        v = how == 0 ? -1 : how == 1 ? s->usual : how == 2 ? other : word * s->step;
        if (v != -1 && (v < s->lo || v > s->hi)) return 0;
        x.v[i] = v;
    }
    return !c->bad;
}

constexpr int kCopy = kItem + 0x100, kPaste = kCopy + 1, kUndo = kCopy + 2, kUse = kCopy + 3, kCancel = kCopy + 4, kSame = kCopy + 5;
constexpr int kChange = kItem + 0x120, kSkip = kItem + 0x140;  // + a rule's place in kSpec: only to read
struct Page {
    SRWLOCK lock = SRWLOCK_INIT;
    N3Codes codes = {}; bool asked = false;
    bool look = false, before = false;     // a pasted one is shown; there is one to go back to
    Values now;                            // the pasted one
    ULONGLONG drawn = 0, looked = 0;
    int sel = -1;                          // the row the cursor goes to
};
inline Page g;                             // one per mod, for all its pages "Fight options"
struct Locked { Locked() { AcquireSRWLockExclusive(&g.lock); } ~Locked() { ReleaseSRWLockExclusive(&g.lock); } };

inline bool StartNow(const Nioh3CoreApi* core) { if (!g.asked && core) { g.asked = true; N3CodesStart(&g.codes, core, &kKind); } return g.codes.api != nullptr; }
// At a mod's start, so that other pages know this kind of code. Without it the page asks when it opens
inline bool Start(const Nioh3CoreApi* core) { Locked l; return StartNow(core); }
inline const Row& RowOf(int i) { return *Find(kItem + kSpec[i].rule); }
inline Values Now(const Set& s) {
    Values x;
    for (int i = 0; i < kN; ++i) { const int v = Get(s, kSpec[i].rule); x.v[i] = v < 0 ? -1 : v < kSpec[i].lo ? kSpec[i].lo : v > kSpec[i].hi ? kSpec[i].hi : v; }
    return x;
}
// What a rule of the pasted code does: 1 = it changes, 0 = it is like that already or not in the code, -1 = nobody can do it here now
inline int Does(const Set& s, int i) {
    const int v = g.now.v[i], was = Get(s, kSpec[i].rule);
    if (v < 0 || v == (was < 0 ? kSpec[i].usual : was)) return 0;
    return Can(s, kSpec[i].rule) && was >= 0 && (kSpec[i].rule != N3_BR_BOSS_SPEED || s.practice) ? 1 : -1;
}
// ---- the way back: the Bosses tool keeps it, so it is there in every mode
inline bool Keeps(const Set& s) { return N3_SVC_HAS(s.tool, N3BossesApi, rules_before_set); }
inline bool Read(const Set& s, Values* x) {
    char b[N3_BR_BEFORE] = "", why[200]; wchar_t text[N3_BR_BEFORE]; int n = 0;
    if (s.tool->rules_before(b, sizeof b) <= 0) return false;
    for (; b[n]; ++n) text[n] = (wchar_t)(unsigned char)b[n];
    text[n] = 0;
    return g.codes.api->read(g.codes.kind, text, Walk, x, why, sizeof why) != 0;
}
inline bool Write(const Set& s, Values x) {  // nothing in it: none any more
    char b[N3_BR_BEFORE]; bool any = false;
    for (const int v : x.v) any |= v >= 0;
    return any ? g.codes.api->write(g.codes.kind, Walk, &x, b, sizeof b) > 0 && s.tool->rules_before_set(b) : s.tool->rules_before_set("") != 0;
}
inline void LookBefore(const Set& s) { g.before = s.tool->rules_before(nullptr, 0) > 0; g.looked = FO_NOW(); }

// ---- the page
inline bool Is(int item) { return (item >= kCopy && item <= kSame) || (item >= kChange && item < kChange + kN) || (item >= kSkip && item < kSkip + kN); }
template <class Add> bool Look(const Set& s, Add&& add) {  // the pasted one instead of the page's own rows
    Locked l;
    const ULONGLONG t = FO_NOW();
    if (!g.drawn || t - g.drawn > 2000) { g.look = false; g.sel = -1; g.looked = 0; }  // the page was closed: it opens without the last one
    g.drawn = t;
    if (!Keeps(s) || !StartNow(N3ToolCore())) g.look = false;
    if (!g.look) return false;
    add(kUse); add(kCancel);
    int n = 0;
    for (int i = 0; i < kN; ++i) if (Does(s, i) > 0) { add(kChange + i); ++n; }
    if (!n) add(kSame);
    for (int i = 0; i < kN; ++i) if (Does(s, i) < 0) add(kSkip + i);
    return true;
}
template <class Add> void Rows(const Set& s, Add&& add) {  // the last ones of the page
    Locked l;
    if (!Keeps(s) || !g.codes.api) return;
    if (!g.looked || FO_NOW() - g.looked > 1000) LookBefore(s);
    add(kCopy); add(kPaste);
    if (g.before) add(kUndo);
}
inline const char* Group(int item) {
    return !Is(item) ? nullptr : item <= kUndo ? "Share them as a code" : item <= kCancel ? "Pasted Fight options" : item >= kSkip ? "Skipped" : "What changes";
}
inline bool Text(const Set& s, int item, const char* mark, char* out, size_t n, bool* dim) {
    if (!Is(item)) return false;
    Locked l;
    char a[24], b[24];
    *dim = item >= kSkip || item == kSame;
    if (item == kCopy) snprintf(out, n, "%s Copy code   A: copy", mark);
    else if (item == kPaste) snprintf(out, n, "%s Paste code   A: look at it", mark);
    else if (item == kUndo) snprintf(out, n, "%s Undo the pasted Fight options   A: do it", mark);
    else if (item == kUse) snprintf(out, n, "%s Use these Fight options   A: use them", mark);
    else if (item == kCancel) snprintf(out, n, "%s Cancel   A: nothing changes", mark);
    else if (item == kSame) snprintf(out, n, "%s Nothing: yours are like this already", mark);
    else if (item >= kSkip) {
        const int i = item - kSkip;
        snprintf(out, n, "%s %s: %s   (%s)", mark, RowOf(i).label, Value(RowOf(i), g.now.v[i], a, sizeof a), kSpec[i].rule == N3_BR_BOSS_SPEED && !s.practice ? "only in Boss Practice" : "turn on Training");
    } else {
        const int i = item - kChange;
        snprintf(out, n, "%s %s: %s -> %s", mark, RowOf(i).label, Value(RowOf(i), Get(s, kSpec[i].rule), a, sizeof a), Value(RowOf(i), g.now.v[i], b, sizeof b));
    }
    return true;
}
inline const char* Help(int item) {
    if (item == kCopy) return "All Fight options as one short message on the clipboard, to send in a chat. Not in it: Keep my items and gear, Boss infinite health.";
    if (item == kPaste) return "First copy the whole message you got (Ctrl + C). You see what it changes first, then you use it or not.";
    if (item == kUndo) return "What the pasted code changed goes back to how you had it.";
    if (item == kUse) return "Changes what is listed here, for Boss Practice and Boss Rush. You can undo it on this page.";
    if (item == kCancel) return "Your Fight options stay as they are.";
    if (item >= kChange && item < kChange + kN) return RowOf(item - kChange).help;
    if (item >= kSkip && item < kSkip + kN) return "In the code, but it cannot be changed here now. It stays as it is.";
    return item == kSame ? "The code has the same Fight options as you." : nullptr;
}
inline void Say(char* msg, size_t n, const char* text) { snprintf(msg, n, "%s", text); }
inline bool Change(const Set& s, int item, int dir, char* msg, size_t n) {
    if (!Is(item)) return false;
    if (dir || item >= kSame) return true;  // nothing to step
    Locked l;
    if (!Keeps(s) || !StartNow(N3ToolCore())) { Say(msg, n, "Not now: the Menu tool or the Bosses tool is missing."); return true; }
    if (item == kCopy) { Values x = Now(s); g.codes.api->copy(g.codes.kind, Walk, &x, msg, (int32_t)n); }
    else if (item == kPaste) {
        Values x;
        if (g.codes.api->paste(g.codes.kind, Walk, &x, msg, (int32_t)n)) { msg[0] = 0; g.now = x; g.look = true; g.sel = 0; }
    } else if (item == kCancel) { g.look = false; g.sel = 0; }
    else if (item == kUse && g.look) {
        Values was; int change = 0; const char* bad = nullptr;
        for (int i = 0; i < kN; ++i) { const bool on = Does(s, i) > 0; was.v[i] = on ? Now(s).v[i] : -1; change += on; }
        if (change && !Write(s, was)) { Say(msg, n, "Not used: your Fight options of now could not be kept, the file cannot be written."); return true; }
        for (int i = 0; i < kN; ++i) if (was.v[i] >= 0 && s.tool->rule_set(kSpec[i].rule, g.now.v[i], 0) < 0) { bad = RowOf(i).label; was.v[i] = -1; }
        if (bad) { Write(s, was); snprintf(msg, n, "Used, but %s cannot be changed now.", bad); }
        else Say(msg, n, change ? "These Fight options are used now. You can undo it at the end of this page." : "Yours are like this already.");
        g.look = false; g.sel = 0; LookBefore(s);
    } else if (item == kUndo) {
        Values x; const char* bad = nullptr;
        if (!Read(s, &x)) { Say(msg, n, "The Fight options from before could not be read."); return true; }
        for (int i = 0; i < kN; ++i) if (x.v[i] >= 0) { if (Can(s, kSpec[i].rule) && s.tool->rule_set(kSpec[i].rule, x.v[i], 0) >= 0) x.v[i] = -1; else bad = RowOf(i).label; }
        Write(s, x);                       // what could not go back waits for the next time
        if (bad) snprintf(msg, n, "Undone, but %s cannot be changed now. Turn on Training, then undo again.", bad);
        else Say(msg, n, "Your Fight options from before are back.");
        g.sel = 0; LookBefore(s);
    }
    return true;
}
inline void Close() { Locked l; g.look = false; }
}  // namespace code
// After Change: the row the cursor goes to because the page has other rows now, -1 = it stays
inline int CursorWish() { code::Locked l; const int s = code::g.sel; code::g.sel = -1; return s; }
}  // namespace fightopt
