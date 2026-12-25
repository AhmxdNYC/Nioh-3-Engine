// combotable_calc.h - Core's list of mod combos and their switches (service "combos", shared/abi/combos_abi.h). No Windows calls, no lock
// (core.cpp has one around it). Test: tests/combos_test.cpp.
// A pair of mods has one switch, whichever of the two declares the combo and whichever asks. A switch exists as soon as somebody asks for
// it, so nothing depends on who comes first. Rows and switches never move or go away.
#pragma once
#include <deque>
#include <string>
#include <vector>
#include "../../shared/abi/combos_abi.h"
#include "../../shared/abi/modules_abi.h"

namespace n3combotab {

struct Row {
    std::string mod, partner, modShown, partnerShown, text;
    volatile long on = 1;
};

struct SettingRow {
    int kind, def, lo, hi, step;
    const Row* of;
    std::string label, help, section, key, items;
    std::wstring ini;
};

class Table {
public:
    const volatile long* flag(const char* a, const char* b) { Row* const r = pair(a, b); return r ? &r->on : nullptr; }
    bool set(const char* a, const char* b, bool on) {
        Row* const r = pair(a, b);
        if (r) r->on = on ? 1 : 0;
        return r != nullptr;
    }
    // one row per pair (n3combo::Pairs); a second one of the same pair is refused
    bool add(const char* mod, const char* partner, const char* modShown, const char* partnerShown, const char* text) {
        Row* const r = pair(mod, partner);
        if (!r || !text || !*text || !r->text.empty()) return false;
        r->mod = mod; r->partner = partner;
        r->modShown = modShown && *modShown ? modShown : mod;
        r->partnerShown = partnerShown && *partnerShown ? partnerShown : partner;
        r->text = text;
        shown_.push_back(r);
        return true;
    }
    int count() const { return (int)shown_.size(); }
    const Row* row(int i) const { return i >= 0 && i < count() ? shown_[(size_t)i] : nullptr; }

    // a setting of a listed pair; its first switch is the only one
    bool addSetting(const N3ComboSetting& s) {
        Row* const r = pair(s.mod, s.partner);
        if (!r || r->text.empty() || !s.label || !*s.label || !s.section || !s.key || !s.ini || !*s.ini) return false;
        if (s.kind == N3COMBO_SET_SWITCH) for (const SettingRow& o : settings_) if (o.of == r && o.kind == N3COMBO_SET_SWITCH) return false;
        settings_.push_back({s.kind, s.def, s.lo, s.hi, s.step, r, s.label, s.help ? s.help : "", s.section, s.key, s.items ? s.items : "", s.ini});
        return true;
    }
    int settingCount() const { return (int)settings_.size(); }
    const SettingRow* setting(int i) const { return i >= 0 && i < settingCount() ? &settings_[(size_t)i] : nullptr; }

private:
    static constexpr size_t kMax = 512;  // pairs; a name is at most 32 letters (n3manifest.h)
    static char low(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }
    static bool same(const std::string& a, const char* b) {
        size_t i = 0;
        for (; i < a.size() && b[i]; ++i) if (low(a[i]) != low(b[i])) return false;
        return i == a.size() && !b[i];
    }
    static bool good(const char* s) {
        size_t n = 0;
        while (s && n < 33 && s[n]) ++n;
        return n > 0 && n < 33;
    }
    Row* pair(const char* a, const char* b) {
        if (!good(a) || !good(b) || same(a, b)) return nullptr;
        for (Row& r : rows_) if ((same(r.mod, a) && same(r.partner, b)) || (same(r.mod, b) && same(r.partner, a))) return &r;
        if (rows_.size() >= kMax) return nullptr;
        rows_.emplace_back();
        rows_.back().mod = a;
        rows_.back().partner = b;
        return &rows_.back();
    }
    std::deque<Row> rows_;     // a deque never moves its rows
    std::vector<Row*> shown_;  // the declared ones, in the manifests' order
    std::deque<SettingRow> settings_;
};

// N3COMBO_* of one mod: moduleState = its N3MOD_* in Core's module table, -1 = not in it
inline int StateOf(int moduleState, bool switchOn) {
    if (moduleState < 0 || moduleState == N3MOD_MISSING) return N3COMBO_MISSING;
    if (!switchOn) return N3COMBO_OFF;
    if (moduleState == N3MOD_OFF) return N3COMBO_RESTART;
    if (moduleState == N3MOD_FAILED || moduleState == N3MOD_FAULTED || moduleState == N3MOD_SKIPPED) return N3COMBO_BROKEN;
    return N3COMBO_ON;
}

}  // namespace n3combotab
