// modkeys.h - switching a mod with a key, with the mod menu closed. Two kinds:
//  - the mod's own on / off key ([ModKeys] <Name> in Nioh3Engine.ini, set on the Hotkeys page; none at first): only for LiveToggle=1;
//  - any shortcut of a mod ([Hotkey] in its manifest) while that mod is off: it turns the mod on, and WhenOff= says what else the press
//    does. A mod that cannot start during the game only gets a note. A mod that is on reads its shortcuts itself; nothing happens here.
// Both go through the switch of the Mods page (ModsRowToggle): the same file, the same mods that have to follow, the same rules. No mod is
// named here. The Input tool reads the keys (watch / give, only while the game is in front) on a thread of this file, because the first look
// reads files; the switching itself is done between two pictures, like a press on the Mods page. Included by menu.cpp after present.h.
#pragma once

namespace modkeys {
struct Ask { std::string mod, section, key; int32_t id = 0; };  // a press; section "" = the on / off key
inline SRWLOCK g_lock = SRWLOCK_INIT;
inline std::vector<Ask> g_asks;  // g_lock
inline Ask g_give;               // WhenOff=act: waits for its mod; the present thread's
inline ULONGLONG g_giveUntil;
constexpr ULONGLONG kGiveWaitMs = 5000, kSayAgainMs = 30000;

inline void Push(const Ask& a) {
    AcquireSRWLockExclusive(&g_lock);
    if (g_asks.size() < 16) g_asks.push_back(a);
    ReleaseSRWLockExclusive(&g_lock);
}

// ---- the keys (a thread of its own) ----
struct Watched { Ask ask; bool modKey = false, asked = false, have = false; uint32_t n = 0; };
struct Mod { std::string name; bool live = false, defaultOn = true; std::vector<Watched> keys; };

inline const N3InputApi* (*Tool)() = []() -> const N3InputApi* {  // a variable: the test has its own
    const Nioh3CoreApi* c = CoreApi();
    const auto* p = NIOH3_CORE_HAS_V4(c) ? static_cast<const N3InputApi*>(N3SvcGet(c, N3_INPUT_SVC, 4)) : nullptr;
    return N3_SVC_HAS(p, N3InputApi, give) ? p : nullptr;
};
inline const N3ModulesApi* Modules() {
    const Nioh3CoreApi* c = CoreApi();
    return NIOH3_CORE_HAS_V4(c) ? static_cast<const N3ModulesApi*>(N3SvcGet(c, N3_MODULES_SVC, N3_MODULES_VERSION)) : nullptr;
}
inline std::vector<Mod> ReadMods(const N3ModulesApi* t) {
    std::vector<Mod> v;
    for (int32_t i = 0; i < t->count(); ++i) {
        const N3ModuleInfo* m = t->get(i, offsetof(N3ModuleInfo, log));
        if (!m || (m->kind != N3MOD_KIND_MOD && m->kind != N3MOD_KIND_PERFORMANCE) || m->state == N3MOD_MISSING || m->state == N3MOD_SKIPPED) continue;
        std::string text, err;
        n3m::Manifest mf;
        if (!modtabs::ReadAll(std::wstring(m->folder) + L"manifest.ini", text) || !n3m::Parse(text, mf, err) || mf.internal || mf.tool || mf.name != m->name) continue;
        Mod o;
        o.name = mf.name; o.live = mf.liveToggle; o.defaultOn = mf.defaultOn;
        if (mf.liveToggle) { Watched w; w.ask.mod = mf.name; w.modKey = true; o.keys.push_back(w); }
        for (const auto& h : mf.hotkeys) if (h.kind == n3m::kHkKey && h.whenOff != "self") { Watched w; w.ask = {mf.name, h.section, h.key, 0}; o.keys.push_back(w); }
        v.push_back(o);
    }
    return v;
}
// Is this key to be looked at? on: the mod's switch; modKey: what [ModKeys] says
inline bool Wanted(const Watched& w, bool on, const std::string& modKey) { return w.modKey ? !hotkeys::IsOffWord(modKey) : !on; }

// One look at all of them. looks: [Mods] and [ModKeys] are read again
inline void Look(const N3InputApi* in, std::vector<Mod>& mods, std::vector<std::pair<bool, std::string>>& says, bool read, bool busy) {
    if (read || says.size() != mods.size()) {
        const std::wstring ini = modtabs::EngineIni();
        says.clear();
        for (const Mod& m : mods)
            says.push_back({GetPrivateProfileIntW(L"Mods", modtabs::W(m.name).c_str(), m.defaultOn, ini.c_str()) != 0,
                            m.live ? hotkeys::ReadIniStr(ini, hotkeys::kModKeys, modtabs::W(m.name).c_str(), "") : std::string()});
    }
    for (size_t i = 0; i < mods.size(); ++i)
        for (Watched& w : mods[i].keys) {
            if (!Wanted(w, says[i].first, says[i].second)) { w.have = false; continue; }
            if (!w.asked) { w.asked = true; w.ask.id = in->watch(w.ask.mod.c_str(), w.modKey ? nullptr : w.ask.section.c_str(), w.modKey ? nullptr : w.ask.key.c_str()); }
            if (w.ask.id <= 0) continue;
            const uint32_t n = in->pressed(w.ask.id);
            const bool hit = w.have && n != w.n;
            w.have = true;
            w.n = n;
            if (hit && !busy) Push(w.ask);  // pressed in the open menu: gone
        }
}
inline DWORD WINAPI Thread(LPVOID) {
    std::vector<Mod> mods;
    std::vector<std::pair<bool, std::string>> says;
    int32_t count = -1;
    ULONGLONG at = 0;
    FILETIME seen{};
    for (;; Sleep(30)) {
        const ULONGLONG now = GetTickCount64();
        const bool look = !at || now - at >= 500;
        static const N3InputApi* in;
        bool read = false;
        if (look) {
            at = now;
            in = Tool();
            const N3ModulesApi* t = Modules();
            if (t && t->count() != count) { count = t->count(); mods = ReadMods(t); read = true; }
            WIN32_FILE_ATTRIBUTE_DATA f{};
            if (GetFileAttributesExW(modtabs::EngineIni().c_str(), GetFileExInfoStandard, &f) && CompareFileTime(&f.ftLastWriteTime, &seen)) { seen = f.ftLastWriteTime; read = true; }
        }
        if (in) Look(in, mods, says, read, g_open != 0);
    }
}

// ---- the switching (present thread) ----
inline int RowOf(const std::string& name) {
    for (int i = 0; i < (int)modtabs::g_names.size(); ++i) if (!_stricmp(modtabs::g_names[i].c_str(), name.c_str())) return i;
    return -1;
}
inline void Say(const char* name, bool on, const std::string& second) {
    char m[160];
    N3SwitchText(m, sizeof m, name, on, second.c_str());
    SetCoverNoticeEx(m, on ? N3SW_ON_COLOR : N3SW_OFF_COLOR, second.empty() ? N3SW_MS : N3SW_MS + 700);
    MLOG("mod keys: %s: %s%s%s", name, on ? "on" : "off", second.empty() ? "" : "; ", second.c_str());
}
// The switch of the Mods page, and what the screen says about it. false = it did not work
inline bool Switch(int i, int dir, const std::string& more) {
    const std::string name = modtabs::g_names[i];
    const modtabs::Toggled t = ModsRowToggle(i, dir);
    modtabs::g_note[0] = 0;  // the line under the Mods page is for a press there
    modtabs::ReadOn();       // what the file says now
    const bool on = modtabs::g_on[i] != 0, ok = !t.names.empty() && on == (t.on != 0);
    bool now = true;
    for (const auto& n : t.names) now = now && modstate::Applies(modtabs::FactsOf(n), t.on != 0);
    std::string second = !ok ? "Nioh3Engine.ini could not be written." : !now ? "Restart the game to apply it." : t.extra;
    if (ok && now && !more.empty()) second = more;
    Say(modtabs::Disp(i), on, second);
    return ok && now;
}
inline const modtabs::HotkeyMod* KeysOf(const std::string& mod) {
    for (const auto& hm : modtabs::g_hotkeyMods) if (!_stricmp(hm.name.c_str(), mod.c_str())) return &hm;
    return nullptr;
}
inline bool CanWake(int i) { return modstate::Applies(modtabs::FactsOf(i), true); }
// Somebody else has this key: the menu, the on / off key of a mod, a mod that is on, or another mod that is off and comes first (one press
// never turns on two)
inline bool OthersKey(int me, const std::string& canon) {
    std::string can;
    for (const char* own : {g_cfg.vk ? g_cfg.keyName : "", g_cfg.ovVk ? g_cfg.ovKeyName : ""}) { hotkeys::ParseKeyCombo(own, false, can); if (can == canon) return true; }
    for (int i = 0; i < (int)modtabs::g_names.size(); ++i)
        if (modtabs::LiveToggle(i)) { hotkeys::ParseKeyCombo(hotkeys::ModKeyRaw(i), false, can); if (can == canon) return true; }
    for (const auto& hm : modtabs::g_hotkeyMods) {
        const int i = RowOf(hm.name);
        if (i < 0 || i == me || !modtabs::InstalledHere(hm.name.c_str())) continue;
        const bool wakes = CanWake(i), first = modtabs::g_on[i] || (wakes != CanWake(me) ? wakes : i < me);
        for (const auto& k : hm.keys)
            if ((first || (wakes && k.whenOff == "self")) && k.kind == n3m::kHkKey && (hotkeys::KeyOf(hm, k, can), can == canon)) return true;
    }
    return false;
}
inline void Do(const Ask& a, ULONGLONG t) {
    modtabs::ReadOn();
    const int i = RowOf(a.mod);
    if (i < 0) return;
    const modtabs::HotkeyMod* hm = KeysOf(a.mod);
    if (a.section.empty()) {
        std::string mine, its;
        hotkeys::ParseKeyCombo(hotkeys::ModKeyRaw(i), false, mine);
        if (hm) for (const auto& h : hm->keys) if (h.whenOff == "self" && (hotkeys::KeyOf(*hm, h, its), its == mine)) return;  // the same key twice: the mod has done it
        if (modtabs::LiveToggle(i)) Switch(i, 0, "");
        return;
    }
    const modstate::Facts f = modtabs::FactsOf(i);
    if (!hm || modtabs::g_on[i] || modstate::Of(f) == modstate::kRunning) return;  // on, or off only from the next start: it reads the key itself
    const n3m::Hotkey* k = nullptr;
    for (const auto& h : hm->keys) if (h.kind == n3m::kHkKey && !_stricmp(h.section.c_str(), a.section.c_str()) && !_stricmp(h.key.c_str(), a.key.c_str())) k = &h;
    std::string canon;
    const std::string key = k ? hotkeys::KeyOf(*hm, *k, canon) : "";
    if (key.empty() || k->whenOff == "self" || OthersKey(i, canon)) return;
    if (!CanWake(i)) {  // not again with every press: the same key may be one of the game's
        static std::vector<std::pair<std::string, ULONGLONG>> said;
        for (auto& s : said) if (s.first == a.mod) { if (t - s.second < kSayAgainMs) return; s.second = t; Say(modtabs::Disp(i), false, "Turn it on on the Mods page and restart the game."); return; }
        said.push_back({a.mod, t});
        Say(modtabs::Disp(i), false, "Turn it on on the Mods page and restart the game.");
        return;
    }
    const size_t dot = k->whenOff.find('.');
    if (dot != std::string::npos)  // before the mod starts and reads its settings
        WritePrivateProfileStringW(modtabs::W(k->whenOff.substr(0, dot)).c_str(), modtabs::W(k->whenOff.substr(dot + 1)).c_str(), L"1", hm->ini.c_str());
    if (Switch(i, 1, k->whenOff.empty() ? "Press " + key + " again to use it." : "") && k->whenOff == "act") { g_give = a; g_giveUntil = t + kGiveWaitMs; }
}
void Tick(ULONGLONG t) {
    static bool started;
    if (!started) {
        started = true;
        if (HANDLE h = CreateThread(nullptr, 0, Thread, nullptr, 0, nullptr)) CloseHandle(h);
        else MLOG("mod keys: CreateThread failed (%lu), no mod is switched by a key", GetLastError());
    }
    std::vector<Ask> asks;
    AcquireSRWLockExclusive(&g_lock);
    asks.swap(g_asks);
    ReleaseSRWLockExclusive(&g_lock);
    for (const Ask& a : asks) if (!g_open) Do(a, t);
    if (g_give.mod.empty()) return;
    if (t >= g_giveUntil) g_give = Ask{};
    else if (CoreFlag(g_give.mod.c_str()) == 1) {  // it runs: now its own code does what the key is for
        if (const N3InputApi* in = Tool()) in->give(g_give.id);
        g_give = Ask{};
    }
}
}  // namespace modkeys
