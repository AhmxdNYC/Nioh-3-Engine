// In-game Active Hotkeys tab: lists every enabled hotkey across active mods (built-in and installed community mods)
// grouped by mod name, with formatted key badges and conflict flagging. Scanned on demand when the tab opens
// (zero disk I/O during DrawImpl).
#pragma once
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "../../../shared/n3modules.h"

namespace hotkeys {

struct Entry {
    std::string mod;     // Mod display name (section header)
    std::string action;  // Human-readable action label
    std::string key;     // Formatted key badge ("F10", "Shift+1", "Start x3", "Home")
    std::string canon;   // Normalized key for conflict detection ("KB:F10", "KB:SHIFT+1", "")
    std::string source;  // Config file + [Section] Key for explanation footer
    std::string help;    // Short description
    bool conflict = false;
};

inline std::vector<Entry> g_entries;

inline std::string Trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (unsigned char)s[a] <= ' ') ++a;
    while (b > a && (unsigned char)s[b - 1] <= ' ') --b;
    return s.substr(a, b - a);
}

inline std::string Lower(std::string s) {
    for (char& c : s) c = (char)tolower((unsigned char)c);
    return s;
}

inline bool IsOffWord(const std::string& raw) {
    const std::string l = Lower(Trim(raw));
    return l.empty() || l == "0" || l == "none" || l == "off" || l == "false" || l == "disabled" || l == "unbound" || l == "0,0,0,0";
}

inline std::string VkName(int vk) {
    if (vk <= 0) return "";
    if (vk >= VK_F1 && vk <= VK_F12) return "F" + std::to_string(vk - VK_F1 + 1);
    if (vk >= '0' && vk <= '9') return std::string(1, (char)vk);
    if (vk >= 'A' && vk <= 'Z') return std::string(1, (char)vk);
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return "Num " + std::to_string(vk - VK_NUMPAD0);
    switch (vk) {
        case VK_INSERT: return "Insert";
        case VK_DELETE: return "Delete";
        case VK_HOME: return "Home";
        case VK_END: return "End";
        case VK_PRIOR: return "Page Up";
        case VK_NEXT: return "Page Down";
        case VK_PAUSE: return "Pause";
        case VK_SCROLL: return "Scroll Lock";
        case VK_SNAPSHOT: return "PrintScreen";
        case VK_ESCAPE: return "Esc";
        case VK_TAB: return "Tab";
        case VK_SPACE: return "Space";
        case VK_BACK: return "Backspace";
        case VK_RETURN: return "Enter";
        case VK_OEM_3: return "~";
        case VK_OEM_MINUS: return "-";
        case VK_OEM_PLUS: return "=";
        case VK_OEM_4: return "[";
        case VK_OEM_6: return "]";
        case VK_MULTIPLY: return "Num *";
        case VK_ADD: return "Num +";
        case VK_SUBTRACT: return "Num -";
        case VK_DIVIDE: return "Num /";
        case VK_LMENU: case VK_MENU: return "LAlt";
        case VK_RMENU: return "RAlt";
        case VK_LCONTROL: case VK_CONTROL: return "LCtrl";
        case VK_RCONTROL: return "RCtrl";
        case VK_LSHIFT: case VK_SHIFT: return "LShift";
        case VK_RSHIFT: return "RShift";
        case VK_XBUTTON1: return "Mouse 4";
        case VK_XBUTTON2: return "Mouse 5";
        case VK_MBUTTON: return "Middle Mouse";
        default: {
            char b[16];
            snprintf(b, sizeof b, "VK 0x%02X", vk);
            return b;
        }
    }
}

inline int ParseVkString(const std::string& raw) {
    const std::string t = Trim(raw);
    if (IsOffWord(t)) return 0;
    const std::string l = Lower(t);
    if (l.size() > 2 && l[0] == '0' && l[1] == 'x') {
        char* end = nullptr;
        long v = strtol(l.c_str() + 2, &end, 16);
        return (end && end != l.c_str() + 2 && v > 0 && v < 256) ? (int)v : 0;
    }
    bool allDigits = !l.empty();
    for (char c : l) if (!isdigit((unsigned char)c)) { allDigits = false; break; }
    if (allDigits) {
        int v = atoi(l.c_str());
        return (v > 0 && v < 256) ? v : 0;
    }
    if (l.size() >= 2 && l[0] == 'f' && isdigit((unsigned char)l[1])) {
        int n = atoi(l.c_str() + 1);
        if (n >= 1 && n <= 12) return VK_F1 + n - 1;
    }
    if (l.size() == 1 && l[0] >= 'a' && l[0] <= 'z') return toupper((unsigned char)l[0]);
    if (l.size() == 1 && l[0] >= '0' && l[0] <= '9') return l[0];
    if (l == "insert" || l == "ins") return VK_INSERT;
    if (l == "delete" || l == "del") return VK_DELETE;
    if (l == "home") return VK_HOME;
    if (l == "end") return VK_END;
    if (l == "pageup" || l == "pgup" || l == "prior" || l == "page up") return VK_PRIOR;
    if (l == "pagedown" || l == "pgdn" || l == "next" || l == "page down") return VK_NEXT;
    if (l == "pause" || l == "break") return VK_PAUSE;
    if (l == "scrolllock" || l == "scroll" || l == "scrlk" || l == "scroll lock") return VK_SCROLL;
    if (l == "printscreen" || l == "prtsc" || l == "snapshot") return VK_SNAPSHOT;
    if (l == "escape" || l == "esc") return VK_ESCAPE;
    if (l == "tab") return VK_TAB;
    if (l == "space" || l == "spacebar") return VK_SPACE;
    if (l == "backspace" || l == "back") return VK_BACK;
    if (l == "enter" || l == "return") return VK_RETURN;
    if (l == "tilde" || l == "grave" || l == "`" || l == "~") return VK_OEM_3;
    if (l == "lalt" || l == "leftalt" || l == "lmenu") return VK_LMENU;
    if (l == "ralt" || l == "rightalt" || l == "rmenu") return VK_RMENU;
    if (l == "lctrl" || l == "leftctrl" || l == "lcontrol") return VK_LCONTROL;
    if (l == "rctrl" || l == "rightctrl" || l == "rcontrol") return VK_RCONTROL;
    if (l == "lshift" || l == "leftshift") return VK_LSHIFT;
    if (l == "rshift" || l == "rightshift") return VK_RSHIFT;
    if (l == "m4" || l == "mouse4" || l == "xbutton1" || l == "mb4") return VK_XBUTTON1;
    if (l == "m5" || l == "mouse5" || l == "xbutton2" || l == "mb5") return VK_XBUTTON2;
    if (l.rfind("numpad", 0) == 0 && l.size() == 7 && isdigit((unsigned char)l[6])) return VK_NUMPAD0 + (l[6] - '0');
    if (l.rfind("num", 0) == 0 && l.size() == 4 && isdigit((unsigned char)l[3])) return VK_NUMPAD0 + (l[3] - '0');
    return 0;
}

inline std::string FormatCombo(bool ctrl, bool shift, bool alt, const std::string& base, std::string& canonOut) {
    if (base.empty()) { canonOut.clear(); return ""; }
    std::string disp, can = "KB:";
    if (ctrl) { disp += "Ctrl+"; can += "CTRL+"; }
    if (shift) { disp += "Shift+"; can += "SHIFT+"; }
    if (alt) { disp += "Alt+"; can += "ALT+"; }
    disp += base;
    std::string b = base;
    for (char& c : b) c = (char)toupper((unsigned char)c);
    can += b;
    canonOut = can;
    return disp;
}

inline std::string ParseKeyCombo(const std::string& raw, bool forceShift, std::string& canonOut) {
    const std::string t = Trim(raw);
    if (IsOffWord(t)) { canonOut.clear(); return ""; }
    bool ctrl = false, shift = forceShift, alt = false;
    std::string base;
    size_t pos = 0;
    while (pos < t.size()) {
        size_t plus = t.find('+', pos);
        const std::string tok = Trim(plus == std::string::npos ? t.substr(pos) : t.substr(pos, plus - pos));
        const std::string lt = Lower(tok);
        if (lt == "ctrl" || lt == "control") ctrl = true;
        else if (lt == "shift") shift = true;
        else if (lt == "alt") alt = true;
        else base = tok;
        if (plus == std::string::npos) break;
        pos = plus + 1;
    }
    if (base.empty()) { canonOut.clear(); return ""; }
    const int vk = ParseVkString(base);
    const std::string nice = vk ? VkName(vk) : base;
    return FormatCombo(ctrl, shift, alt, nice, canonOut);
}

inline std::string ParseReshadeTuple(const std::string& raw, std::string& canonOut) {
    int vk = 0, ctrl = 0, shift = 0, alt = 0;
    if (sscanf(raw.c_str(), "%d,%d,%d,%d", &vk, &ctrl, &shift, &alt) < 1 || vk <= 0) {
        canonOut.clear();
        return "";
    }
    return FormatCombo(ctrl != 0, shift != 0, alt != 0, VkName(vk), canonOut);
}

inline std::string FormatGamepadMask(int mask) {
    if (mask <= 0) return "";
    static const struct { int bit; const char* name; } kBits[] = {
        {0x1000, "A"}, {0x2000, "B"}, {0x4000, "X"}, {0x8000, "Y"},
        {0x0100, "LB"}, {0x0200, "RB"}, {0x0010, "Start"}, {0x0020, "Back"},
        {0x0040, "L3"}, {0x0080, "R3"}, {0x0001, "D-Up"}, {0x0002, "D-Down"},
        {0x0004, "D-Left"}, {0x0008, "D-Right"}};
    std::string out;
    for (const auto& b : kBits) {
        if (mask & b.bit) {
            if (!out.empty()) out += "+";
            out += b.name;
        }
    }
    return out;
}

inline bool FileExistsW(const std::wstring& p) {
    const DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

inline std::string ReadIniStr(const std::wstring& path, const wchar_t* sec, const wchar_t* key, const char* defVal) {
    wchar_t buf[128] = {};
    const std::wstring wdef = modtabs::W(defVal ? defVal : "");
    GetPrivateProfileStringW(sec, key, wdef.c_str(), buf, 128, path.c_str());
    return Trim(modtabs::N(buf));
}

inline bool ModEnabled(const char* modKey, const wchar_t* dllStem) {
    if (dllStem && N3ModW(dllStem) != nullptr) return true;
    if (modKey && modKey[0]) {
        const int v = (int)GetPrivateProfileIntW(L"Mods", modtabs::W(modKey).c_str(), -1, modtabs::EngineIni().c_str());
        if (v == 0) return false;
        if (v > 0) return true;
    }
    return false;
}

inline std::wstring ResolveIni(const wchar_t* stem, const wchar_t* subDir) {
    wchar_t p[MAX_PATH] = {};
    const std::wstring dir = modtabs::Dir();
    if (N3ModIniW(stem, dir.c_str(), p, MAX_PATH) && FileExistsW(p)) return p;
    if (subDir && subDir[0]) {
        const std::wstring sub = dir + subDir + L"\\" + stem + L".ini";
        if (FileExistsW(sub)) return sub;
    }
    const std::wstring root = dir + stem + L".ini";
    if (FileExistsW(root)) return root;
    return L"";
}

inline bool LooksLikeHotkeyName(const std::string& keyName) {
    const std::string l = Lower(keyName);
    static const char* const kDeny[] = {
        "padlistguard", "padmaplock", "holdkeygap", "buttonstyle", "paddebug", "padlatency",
        "padlatencyreportsec", "virtualpad", "virtualpadidlereleasesec", "steamkeyboard",
        "bindflushprobe", "mergeacrossbinds", "ik_padwaitcapms", "padpollfast", "keyscanfast",
        "overlaymenu", "formkey", "hotkeys", "bosshotkeys", "bosshotkeysshift", "padgesture",
        "returngateopenbuttons", "keytripletap", "key", "enabled", "auto"
    };
    for (const char* d : kDeny) if (l == d) return false;
    return l.find("key") != std::string::npos || l.find("hotkey") != std::string::npos ||
           l.find("bind") != std::string::npos || l.find("shortcut") != std::string::npos ||
           l.find("toggle") != std::string::npos;
}

inline void Add(const std::string& mod, const std::string& action, const std::string& key, const std::string& canon,
                const std::string& source, const std::string& help) {
    if (key.empty() || (int)g_entries.size() >= kHotkeyRowMax) return;
    g_entries.push_back({mod, action, key, canon, source, help, false});
}

inline void Refresh() {
    g_entries.clear();
    modtabs::Ensure();
    const std::wstring dir = modtabs::Dir();

    // 1. Nioh 3 Engine Fix (always active while this menu is open)
    {
        if (g_cfg.vk && g_cfg.keyName[0]) {
            std::string can;
            const std::string disp = ParseKeyCombo(g_cfg.keyName, false, can);
            Add("Nioh 3 Engine Fix", "Open in-game Mod Menu", disp.empty() ? g_cfg.keyName : disp, can,
                "Nioh3EngineFix.ini  [Menu] Key", "Opens and closes the in-game mod menu.");
        }
        if (g_cfg.ovVk && g_cfg.ovKeyName[0]) {
            std::string can;
            const std::string disp = ParseKeyCombo(g_cfg.ovKeyName, false, can);
            Add("Nioh 3 Engine Fix", "Show / hide top-right shortcuts", disp.empty() ? g_cfg.ovKeyName : disp, can,
                "Nioh3EngineFix.ini  [Menu] OverlayKey", "Shows or hides the top-right 'Mod menu: ...' reminder and saves it (Menu tab row 'Mod menu reminder (top-right)').");
        }
        if (g_cfg.ovPad)
            Add("Nioh 3 Engine Fix", "Show / hide top-right shortcuts (controller)", "Back + D-Down", "",
                "Nioh3EngineFix.ini  [Menu] OverlayPad", "Hold View/Back and press D-pad Down: shows or hides the top-right reminder and saves it (like the key).");
        if (g_cfg.escDik) {
            Add("Nioh 3 Engine Fix", "Triple-tap Mod Menu", "Esc x3", "",
                "Nioh3EngineFix.ini  [Menu] KeyTripleTap", "Press Escape 3 times quickly to open or close the mod menu.");
        }
        if (g_cfg.holdMask && g_cfg.holdName[0]) {
            char gb[64];
            if (g_cfg.gesture == 1) snprintf(gb, sizeof gb, "%s x3", g_cfg.holdName);
            else if (g_cfg.holdMs > 0) snprintf(gb, sizeof gb, "Hold %s %gs", g_cfg.holdName, g_cfg.holdMs / 1000.0);
            else snprintf(gb, sizeof gb, "%s", g_cfg.holdName);
            Add("Nioh 3 Engine Fix", "Controller Mod Menu", gb, "",
                "Nioh3EngineFix.ini  [Menu] HoldButton", "Controller gesture to open the in-game mod menu.");
        }
        const std::wstring efIni = g_ini.empty() ? ResolveIni(L"Nioh3EngineFix", L"Performance\\EngineFix") : g_ini;
        if (!efIni.empty()) {
            const std::string fgRaw = ReadIniStr(efIni, L"Menu", L"FrameGenToggle", "0");
            std::string can;
            const std::string disp = ParseKeyCombo(fgRaw, false, can);
            if (!disp.empty())
                Add("Nioh 3 Engine Fix", "Toggle Frame Generation", disp, can,
                    "Nioh3EngineFix.ini  [Menu] FrameGenToggle", "Switches Frame Generation on/off live.");
        }
    }

    // 2. Boss Rematch
    if (ModEnabled("BossRematch", L"Nioh3BossRematch")) {
        const std::wstring ini = ResolveIni(L"Nioh3BossRematch", L"Mods\\BossRematch");
        if (!ini.empty() && ReadIniStr(ini, L"Menu", L"Overlay", "1") != "0") {
            std::string can;
            const std::string hk = ParseKeyCombo(ReadIniStr(ini, L"Menu", L"Hotkey", "F7"), false, can);
            if (!hk.empty())
                Add("Boss Rematch", "Boss Rematch overlay", hk, can,
                    "Nioh3BossRematch.ini  [Menu] Hotkey", "Opens the Boss Rematch overlay.");
            if (ReadIniStr(ini, L"Menu", L"PadGesture", "1") != "0")
                Add("Boss Rematch", "Boss Rematch pad gesture", "Back + D-Up", "",
                    "Nioh3BossRematch.ini  [Menu] PadGesture", "Hold Back/View + D-pad Up for 1 s to open Boss Rematch.");
        }
    }

    // 3. Training & Practice
    if (ModEnabled("Training", L"Nioh3Training")) {
        const std::wstring ini = ResolveIni(L"Nioh3Training", L"Mods\\Training");
        if (!ini.empty()) {
            if (ReadIniStr(ini, L"Debug", L"Hotkeys", "1") != "0") {
                std::string can;
                const std::string fk = ParseKeyCombo(ReadIniStr(ini, L"Debug", L"FreezeKey", "120"), false, can);
                if (!fk.empty())
                    Add("Training & Practice", "Practice Freeze toggle", fk, can,
                        "Nioh3Training.ini  [Debug] FreezeKey", "Freezes the fight and logs boss action state.");
                const std::string bk = ParseKeyCombo(ReadIniStr(ini, L"Debug", L"BugKey", "119"), false, can);
                if (!bk.empty())
                    Add("Training & Practice", "Diagnostic bug mark", bk, can,
                        "Nioh3Training.ini  [Debug] BugKey", "Writes a BUG HERE marker for diagnostics.");
            }
            if (ReadIniStr(ini, L"Practice", L"BossHotkeys", "1") != "0") {
                const bool needShift = ReadIniStr(ini, L"Practice", L"BossHotkeysShift", "1") != "0";
                static const struct { const wchar_t* key; const char* defVal; const char* label; } kP[] = {
                    {L"BossKeyStill", "49", "Boss stand still"},
                    {L"BossKeyRepeat", "50", "Boss repeat move"},
                    {L"BossKeyThirdHp", "51", "Boss 1/3 HP"},
                    {L"BossKeyKiBreak", "52", "Break boss Ki"},
                    {L"BossKeyInfHp", "53", "Boss infinite HP"},
                    {L"BossKeyInfKi", "54", "Boss infinite Ki"},
                    {L"BossKeyDarkNow", "55", "Trigger Dark Realm"},
                    {L"BossKeyDarkKeep", "56", "Keep Dark Realm"},
                    {L"PlayerKeyCantDie", "57", "Player cannot die"},
                    {L"BossKeyKill", "48", "Kill active boss"},
                };
                for (const auto& pk : kP) {
                    std::string can;
                    const std::string disp = ParseKeyCombo(ReadIniStr(ini, L"Practice", pk.key, pk.defVal), needShift, can);
                    if (!disp.empty())
                        Add("Training & Practice", pk.label, disp, can,
                            "Nioh3Training.ini  [Practice] " + modtabs::N(pk.key),
                            needShift ? "Practice hotkey (requires Shift)." : "Practice hotkey.");
                }
            }
            const int gateMask = atoi(ReadIniStr(ini, L"Return", L"ReturnGateOpenButtons", "4096").c_str());
            const std::string gate = FormatGamepadMask(gateMask);
            if (!gate.empty())
                Add("Training & Practice", "Return Gate button", gate, "",
                    "Nioh3Training.ini  [Return] ReturnGateOpenButtons", "Controller button used at the arena Return Gate.");
        }
    }

    // 4. OptiScaler (when present and active)
    {
        const std::wstring ini = dir + L"OptiScaler.ini";
        const bool active = FileExistsW(ini) &&
            (FileExistsW(dir + L"dxgi.dll") || FileExistsW(dir + L"OptiScaler.dll") ||
             FileExistsW(dir + L"winmm.dll") || FileExistsW(dir + L"version.dll") || FileExistsW(dir + L"OptiScaler.asi"));
        if (active && Lower(ReadIniStr(ini, L"Menu", L"OverlayMenu", "auto")) != "false") {
            static const struct { const wchar_t* key; const char* autoName; const char* label; } kO[] = {
                {L"ShortcutKey", "Insert", "OptiScaler overlay menu"},
                {L"FpsShortcutKey", "Page Up", "OptiScaler FPS overlay"},
                {L"FpsCycleShortcutKey", "Page Down", "OptiScaler FPS cycle"},
                {L"FGShortcutKey", "Home", "OptiScaler Frame Gen toggle"},
            };
            for (const auto& ok : kO) {
                const std::string raw = ReadIniStr(ini, L"Menu", ok.key, "auto");
                std::string can, disp;
                if (Lower(raw) == "auto") {
                    disp = FormatCombo(false, false, false, ok.autoName, can);
                    disp += " (auto)";
                } else {
                    disp = ParseKeyCombo(raw, false, can);
                }
                if (!disp.empty())
                    Add("OptiScaler", ok.label, disp, can,
                        "OptiScaler.ini  [Menu] " + modtabs::N(ok.key), "OptiScaler shortcut key.");
            }
        }
    }

    // 5. ReShade (when present and active)
    {
        const std::wstring ini = dir + L"ReShade.ini";
        const bool active = FileExistsW(ini) &&
            (FileExistsW(dir + L"dxgi.dll") || FileExistsW(dir + L"d3d12.dll") ||
             FileExistsW(dir + L"ReShade64.dll") || FileExistsW(dir + L"ReShade.asi"));
        if (active) {
            static const struct { const wchar_t* key; const char* defVal; const char* label; } kR[] = {
                {L"KeyOverlay", "36,0,0,0", "ReShade overlay menu"},
                {L"KeyEffects", "0,0,0,0", "ReShade toggle effects"},
                {L"KeyScreenshot", "44,0,0,0", "ReShade screenshot"},
            };
            for (const auto& rk : kR) {
                std::string can;
                const std::string disp = ParseReshadeTuple(ReadIniStr(ini, L"INPUT", rk.key, rk.defVal), can);
                if (!disp.empty())
                    Add("ReShade", rk.label, disp, can,
                        "ReShade.ini  [INPUT] " + modtabs::N(rk.key), "ReShade input shortcut.");
            }
        }
    }

    // 6. Nioh 3 Skill Mod (when active)
    // GH #324: the ASI loader also loads it from update\, scripts\ and plugins\ (its settings stay in <game>\Nioh3SkillMod\)
    if (FileExistsW(dir + L"Nioh3SkillMod.asi") || FileExistsW(dir + L"update\\Nioh3SkillMod.asi") ||
        FileExistsW(dir + L"scripts\\Nioh3SkillMod.asi") || FileExistsW(dir + L"plugins\\Nioh3SkillMod.asi")) {
        std::wstring yp = dir + L"Nioh3SkillMod\\SkillMod.yaml";
        if (!FileExistsW(yp)) yp = dir + L"Nioh3SkillMod\\SkillMod.default.yaml";
        std::string txt;
        std::string raw = "F5";
        if (modtabs::ReadAll(yp, txt)) {
            size_t pos = txt.find("menu_key:");
            if (pos != std::string::npos) {
                pos += 9;
                size_t eol = txt.find_first_of("\r\n#", pos);
                raw = Trim(eol == std::string::npos ? txt.substr(pos) : txt.substr(pos, eol - pos));
            }
        }
        std::string can;
        const std::string disp = ParseKeyCombo(raw, false, can);
        if (!disp.empty())
            Add("Nioh 3 Skill Mod", "Open Skill Mod menu", disp, can,
                "Nioh3SkillMod/SkillMod.yaml  general.menu_key", "Opens the Skill Mod options window.");
    }

    // 7. Yokai Morph Revival (when active)
    {
        const std::wstring ini = dir + L"plugins\\YokaiMorphRevival.ini";
        if (FileExistsW(dir + L"plugins\\YokaiMorphRevival.dll") && FileExistsW(ini) &&
            ReadIniStr(ini, L"General", L"Enabled", "1") != "0") {
            const std::string modKey = ReadIniStr(ini, L"General", L"KbmYokaiModKey", "LAlt");
            static const struct { const wchar_t* key; const char* defVal; const char* label; bool withMod; } kY[] = {
                {L"KbmYokaiModKey", "LAlt", "Yokai Ability modifier", false},
                {L"KbmSlot1Key", "Q", "Yokai Ability Slot 1", true},
                {L"KbmSlot2Key", "E", "Yokai Ability Slot 2", true},
                {L"KbmSlot3Key", "M4", "Yokai Ability Slot 3", true},
                {L"KbmBurstKey", "F", "Yokai Burst Counter", true},
                {L"KbmUltGsKey", "M5", "Ultimate Guardian Spirit", true},
                {L"KbmShrineMenuKey", "L", "Yokai Shrine Attunement", false},
            };
            for (const auto& yk : kY) {
                const std::string raw = ReadIniStr(ini, L"General", yk.key, yk.defVal);
                if (IsOffWord(raw)) continue;
                std::string can;
                std::string disp = ParseKeyCombo(raw, false, can);
                if (disp.empty()) continue;
                if (yk.withMod && !IsOffWord(modKey)) {
                    disp = modKey + "+" + disp;
                    can.clear();  // modified by KbmYokaiModKey, does not clash with bare keys
                }
                Add("Yokai Morph Revival", yk.label, disp, can,
                    "plugins/YokaiMorphRevival.ini  [General] " + modtabs::N(yk.key), "Yokai Morph Revival KB/M binding.");
            }
        }
    }

    // 8. Nioh3fps (when active)
    {
        const std::wstring ini = dir + L"nioh3fps.ini";
        if (FileExistsW(ini) && (FileExistsW(dir + L"nioh3fps.asi") || FileExistsW(dir + L"nioh3fps.dll")) &&
            ReadIniStr(ini, L"nioh3fps", L"Enabled", "1") != "0") {
            static const struct { const wchar_t* key; const char* defVal; const char* label; } kF[] = {
                {L"ToggleKey", "F10", "Toggle FPS smoothing"},
                {L"DumpKey", "Ctrl+F10", "Dump FPS log"},
                {L"MarkerKey", "F9", "Add FPS log marker"},
            };
            for (const auto& fk : kF) {
                std::string can;
                const std::string disp = ParseKeyCombo(ReadIniStr(ini, L"nioh3fps", fk.key, fk.defVal), false, can);
                if (!disp.empty())
                    Add("Nioh3fps", fk.label, disp, can,
                        "nioh3fps.ini  [nioh3fps] " + modtabs::N(fk.key), "Nioh3fps shortcut key.");
            }
        }
    }

    // 9. Manifest key rows & auto-discovered active community mod hotkeys (from modtabs::g_tabs)
    for (int ti = 0; ti < modtabs::TabCount(); ++ti) {
        const auto& tab = modtabs::g_tabs[ti];
        const std::string ml = Lower(tab.m.name);
        if (ml == "nioh3skillmod" || ml == "yokaimorphrevival" || ml == "nioh3fps") continue;
        if (!tab.autoTab) {
            if (!ModEnabled(tab.m.name.c_str(), nullptr)) continue;
            for (const auto& r : tab.m.rows) {
                if (r.type != n3m::kKey) continue;
                const std::string raw = ReadIniStr(tab.ini, modtabs::W(r.section).c_str(), modtabs::W(r.key).c_str(),
                                                   std::to_string(r.def).c_str());
                std::string can;
                const std::string disp = ParseKeyCombo(raw, false, can);
                if (!disp.empty())
                    Add(tab.title, r.label, disp, can,
                        tab.m.ini + "  [" + r.section + "] " + r.key,
                        r.help.empty() ? "Mod hotkey from manifest.ini." : r.help);
            }
        } else {
            // Re-read current values from this active community mod's settings file
            std::string txt;
            if (!modtabs::ReadAll(tab.ini, txt)) continue;
            const std::vector<n3ac::Item> items = n3ac::Parse(txt, tab.file);
            for (const auto& it : items) {
                if (it.kind == n3ac::kHeader || !LooksLikeHotkeyName(it.key)) continue;
                if (IsOffWord(it.value)) continue;
                std::string can;
                const std::string disp = ParseKeyCombo(it.value, false, can);
                if (!disp.empty())
                    Add(tab.title, modtabs::Ascii(it.label), disp, can,
                        tab.file + "  [" + it.group + "] " + it.key,
                        it.help.empty() ? "Installed mod hotkey." : modtabs::Ascii(it.help));
            }
        }
    }

    // 10. Mark duplicate active keyboard hotkeys so players spot conflicts right away
    for (size_t i = 0; i < g_entries.size(); ++i) {
        if (g_entries[i].canon.empty()) continue;
        for (size_t j = i + 1; j < g_entries.size(); ++j) {
            if (g_entries[i].canon == g_entries[j].canon) {
                g_entries[i].conflict = true;
                g_entries[j].conflict = true;
            }
        }
    }
}

inline int Count() { return (int)g_entries.size(); }

}  // namespace hotkeys
