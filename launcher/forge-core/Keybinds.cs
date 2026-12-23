using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;

namespace Shrine {
    public enum KeybindFormat {
        KeyName,       // EngineFix / BossRematch: F10, F7, Insert, PageUp, None
        VkDecimal,     // Training / manifest.ini: 120, 49, 0
        VkHexOrAuto,   // OptiScaler: 0x2D, auto, 0
        ReshadeTuple,  // ReShade: 36,0,0,0 (vk,ctrl,shift,alt)
        Gamepad,       // EngineFix HoldButton / BossRematch PadGesture / Training ReturnGate
        SkillModYaml   // Nioh3SkillMod\SkillMod.yaml: general -> menu_key: F5 (F1..F12, ctrl+F5, shift+F9)
    }

    public sealed class KeybindEntry {
        public string Id;
        public string ModKey;            // Library mod key (e.g. "EngineFix", "BossRematch", "Training", "OptiScaler", "ReShade", or 3rd-party filename)
        public string ModDisplayName;
        public bool IsModEnabled;
        public bool IsFeatureEnabled = true;
        public int Priority;             // Lower keeps its binding during Auto-Resolve (1=EngineFix .. 5=Overlays/3rd-party)
        public string Label;
        public string Help;
        public string IniPath;
        public string IniDisplay;
        public string Section;
        public string Key;
        public string RawValue;
        public string DefaultValue;
        public KeybindFormat Format;
        public bool RequiresShift;       // Training BossHotkeysShift=1 adds Shift to BossKey*
        public string MenuGesture;       // the mod menu's controller row: "TripleTap" or "Hold"
        public bool OpensMenu;           // one of the two ways into the mod menu that Mod Forge tells the player about
        public bool IsTripleTap;         // Triple-tap keys (Escape x3) don't collide with single-press keys
        public bool SupportsModifiers;   // ReShade supports Ctrl/Shift/Alt
        public bool Editable = true;
        public int[] Keys;               // the key codes its mod reads. AddEntry fills it in when the row does not say
        public bool NeverOff;            // the mod has no "no key": it takes its default instead
        public bool DigitsAreCodes;      // a number is a key code even when the mod writes names: 5 is mouse button 4 ([Hotkey] in a manifest)
        public bool NeedsEngineSignal;
        public string AutoDefaultName;   // OptiScaler "auto" effective key name (e.g. "Insert", "Home")

        // Parsed normalized state
        public int VkCode;               // 0 = unbound / off (or gamepad)
        public bool Ctrl;
        public bool Shift;
        public bool Alt;
        public string CanonicalKey;      // "" if unbound; e.g. "KB:F10", "KB:SHIFT+1", "KB:TRIPLE:ESCAPE", "PAD:START"
        public string DisplayKey;        // Human badge: "F10", "Shift + 1", "Home (auto)", "Off"
        public int ConflictGroup;        // 0 = no conflict; >=1 = conflict cluster ID
        public List<string> ConflictsWith = new List<string>();

        public bool IsActive {
            get { return IsModEnabled && IsFeatureEnabled && !string.IsNullOrEmpty(CanonicalKey); }
        }

        public bool IsModified {
            get {
                return !string.Equals((RawValue ?? "").Trim(), (DefaultValue ?? "").Trim(), StringComparison.OrdinalIgnoreCase);
            }
        }

        // What the player can press here: "F1–F12, Insert, or Home".
        public string KeysText { get { return KeyMap.Describe(Keys) + (SupportsModifiers ? " (optionally with Ctrl, Shift, or Alt)" : TakesModifier(0xA2) ? ", also Ctrl, Shift or Alt alone" : ""); } }
        // Ctrl, Shift or Alt as a key of its own: only a mod that names them reads that.
        public bool TakesModifier(int vk) { return vk >= 0xA0 && vk <= 0xA5 && Keys != null && !SupportsModifiers && Takes(vk); }
        public bool Takes(int vk) { return vk <= 0 ? !NeverOff : Keys == null || Array.IndexOf(Keys, vk) >= 0; }

        // Names for the page itself: a search for one of these shows every row.
        static readonly HashSet<string> PageWords = new HashSet<string>(StringComparer.OrdinalIgnoreCase) { "hotkey", "hotkeys", "keybind", "keybinds", "shortcut", "shortcuts" };

        public bool Matches(string query) {
            if (string.IsNullOrWhiteSpace(query)) return true;
            string hay = string.Join("|", new[] {
                ModDisplayName ?? "", Label ?? "", DisplayKey ?? "", CanonicalKey ?? "",
                Section ?? "", Key ?? "", IniDisplay ?? "", Help ?? "",
                ConflictGroup > 0 ? "conflict clash duplicate" : ""
            });
            foreach (string word in query.Split(new[] { ' ', '\t' }, StringSplitOptions.RemoveEmptyEntries))
                if (!PageWords.Contains(word) && hay.IndexOf(word, StringComparison.OrdinalIgnoreCase) < 0) return false;
            return true;
        }
    }

    public sealed class KeybindConflict {
        public int GroupId;
        public string CanonicalKey;
        public string DisplayKey;
        public List<KeybindEntry> Entries = new List<KeybindEntry>();
    }

    public sealed class KeybindChange {
        public string EntryId;
        public string ModDisplayName;
        public string Label;
        public string OldDisplay;
        public string NewDisplay;
    }

    public sealed class ResolveOutcome {
        public int ResolvedCount;
        public int RemainingConflicts;
        public List<string> Changes = new List<string>();
        public List<KeybindChange> ChangedEntries = new List<KeybindChange>();
        public string Message;
    }

    public static class KeyMap {
        struct KeyDef {
            public int Vk;
            public string Name;       // INI canonical name (e.g. "PageUp", "F10")
            public string Display;    // Pretty UI badge (e.g. "Page Up", "F10")
            public string[] Aliases;
        }

        static readonly KeyDef[] AllKeys = BuildDefs();
        static readonly Dictionary<int, KeyDef> ByVk = BuildByVk();
        static readonly Dictionary<string, KeyDef> ByName = BuildByName();

        // Curated safe auto-resolve order: uncommon function/navigation/numpad keys that don't clash with Nioh 3 gameplay
        public static readonly int[] SafeAutoResolvePool = new[] {
            0x7A, // F11
            0x7B, // F12
            0x75, // F6
            0x74, // F5
            0x73, // F4
            0x72, // F3
            0x71, // F2
            0x70, // F1
            0x2D, // Insert
            0x23, // End
            0x21, // PageUp
            0x22, // PageDown
            0x24, // Home
            0x13, // Pause
            0x91, // ScrollLock
            0x2E, // Delete
            0x60, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69 // Numpad 0..9
        };

        public static readonly string[] GamepadChoices = new[] {
            "Start", "Back", "L3", "R3", "LB", "RB", "Back+Start", "L3+R3", "LB+RB", "None"
        };

        static KeyDef[] BuildDefs() {
            var list = new List<KeyDef>();
            for (int i = 1; i <= 12; i++) {
                string fn = "F" + i.ToString(CultureInfo.InvariantCulture);
                list.Add(new KeyDef { Vk = 0x6F + i, Name = fn, Display = fn, Aliases = new[] { fn } });
            }
            for (int i = 13; i <= 24; i++) list.Add(new KeyDef { Vk = 0x6F + i, Name = "F" + i, Display = "F" + i });
            for (int d = 0; d <= 9; d++) {
                string ds = d.ToString(CultureInfo.InvariantCulture);
                list.Add(new KeyDef { Vk = 0x30 + d, Name = ds, Display = ds, Aliases = new[] { ds, "D" + ds } });
            }
            for (char c = 'A'; c <= 'Z'; c++) {
                string cs = c.ToString();
                list.Add(new KeyDef { Vk = (int)c, Name = cs, Display = cs, Aliases = new[] { cs } });
            }
            for (int n = 0; n <= 9; n++) {
                string ns = "Numpad" + n.ToString(CultureInfo.InvariantCulture);
                list.Add(new KeyDef { Vk = 0x60 + n, Name = ns, Display = "Num " + n, Aliases = new[] { ns, "NumPad" + n, "Num" + n, "NP" + n } });
            }
            list.Add(new KeyDef { Vk = 0x2D, Name = "Insert", Display = "Insert", Aliases = new[] { "Insert", "Ins" } });
            list.Add(new KeyDef { Vk = 0x2E, Name = "Delete", Display = "Delete", Aliases = new[] { "Delete", "Del" } });
            list.Add(new KeyDef { Vk = 0x24, Name = "Home", Display = "Home", Aliases = new[] { "Home" } });
            list.Add(new KeyDef { Vk = 0x23, Name = "End", Display = "End", Aliases = new[] { "End" } });
            list.Add(new KeyDef { Vk = 0x21, Name = "PageUp", Display = "Page Up", Aliases = new[] { "PageUp", "PgUp", "Prior", "Page Up" } });
            list.Add(new KeyDef { Vk = 0x22, Name = "PageDown", Display = "Page Down", Aliases = new[] { "PageDown", "PgDn", "Next", "Page Down" } });
            list.Add(new KeyDef { Vk = 0x13, Name = "Pause", Display = "Pause", Aliases = new[] { "Pause", "Break" } });
            list.Add(new KeyDef { Vk = 0x91, Name = "ScrollLock", Display = "Scroll Lock", Aliases = new[] { "ScrollLock", "Scroll", "ScrLk" } });
            list.Add(new KeyDef { Vk = 0x1B, Name = "Escape", Display = "Esc", Aliases = new[] { "Escape", "Esc" } });
            list.Add(new KeyDef { Vk = 0x09, Name = "Tab", Display = "Tab", Aliases = new[] { "Tab" } });
            list.Add(new KeyDef { Vk = 0x20, Name = "Space", Display = "Space", Aliases = new[] { "Space", "Spacebar" } });
            list.Add(new KeyDef { Vk = 0x08, Name = "Backspace", Display = "Backspace", Aliases = new[] { "Backspace", "Back" } });
            list.Add(new KeyDef { Vk = 0x0D, Name = "Enter", Display = "Enter", Aliases = new[] { "Enter", "Return" } });
            list.Add(new KeyDef { Vk = 0xC0, Name = "Tilde", Display = "~", Aliases = new[] { "Tilde", "Grave", "Oem3", "OemTilde", "`", "~" } });
            list.Add(new KeyDef { Vk = 0xBD, Name = "Minus", Display = "-", Aliases = new[] { "Minus", "OemMinus", "-" } });
            list.Add(new KeyDef { Vk = 0xBB, Name = "Equals", Display = "=", Aliases = new[] { "Equals", "Plus", "OemPlus", "=" } });
            list.Add(new KeyDef { Vk = 0x6A, Name = "Multiply", Display = "Num *", Aliases = new[] { "Multiply", "Num*" } });
            list.Add(new KeyDef { Vk = 0x6B, Name = "Add", Display = "Num +", Aliases = new[] { "Add", "Num+" } });
            list.Add(new KeyDef { Vk = 0x6D, Name = "Subtract", Display = "Num -", Aliases = new[] { "Subtract", "Num-" } });
            list.Add(new KeyDef { Vk = 0x6F, Name = "Divide", Display = "Num /", Aliases = new[] { "Divide", "Num/" } });
            list.Add(new KeyDef { Vk = 0xA4, Name = "LAlt", Display = "Left Alt", Aliases = new[] { "LAlt", "LeftAlt", "LMENU" } });
            list.Add(new KeyDef { Vk = 0xA5, Name = "RAlt", Display = "Right Alt", Aliases = new[] { "RAlt", "RightAlt", "RMENU" } });
            list.Add(new KeyDef { Vk = 0xA2, Name = "LCtrl", Display = "Left Ctrl", Aliases = new[] { "LCtrl", "LeftCtrl", "LCONTROL" } });
            list.Add(new KeyDef { Vk = 0xA3, Name = "RCtrl", Display = "Right Ctrl", Aliases = new[] { "RCtrl", "RightCtrl", "RCONTROL" } });
            list.Add(new KeyDef { Vk = 0xA0, Name = "LShift", Display = "Left Shift", Aliases = new[] { "LShift", "LeftShift" } });
            list.Add(new KeyDef { Vk = 0xA1, Name = "RShift", Display = "Right Shift", Aliases = new[] { "RShift", "RightShift" } });
            list.Add(new KeyDef { Vk = 0x05, Name = "M4", Display = "Mouse 4", Aliases = new[] { "M4", "Mouse4", "XButton1", "MB4" } });
            list.Add(new KeyDef { Vk = 0x06, Name = "M5", Display = "Mouse 5", Aliases = new[] { "M5", "Mouse5", "XButton2", "MB5" } });
            return list.ToArray();
        }

        static Dictionary<int, KeyDef> BuildByVk() {
            var map = new Dictionary<int, KeyDef>();
            foreach (var k in AllKeys)
                if (!map.ContainsKey(k.Vk)) map[k.Vk] = k;
            return map;
        }

        static Dictionary<string, KeyDef> BuildByName() {
            var map = new Dictionary<string, KeyDef>(StringComparer.OrdinalIgnoreCase);
            foreach (var k in AllKeys) {
                map[k.Name] = k;
                map[k.Display] = k;
                if (k.Aliases != null)
                    foreach (string a in k.Aliases)
                        if (!map.ContainsKey(a)) map[a] = k;
            }
            return map;
        }

        // Which keys a mod reads. A mod that does not know a key takes its default or no key at all, without a word: so a key goes into an
        // ini only when its mod reads it. The arrow keys are in none of them: a controller layout that sends arrows would press them.
        public static int[] FunctionKeys(int last) { return Enumerable.Range(0x70, last).ToArray(); }                      // SkillMod: 12
        static bool IsMouse(int vk) { return vk == 5 || vk == 6; }
        static bool IsModifier(int vk) { return vk >= 0x10 && vk <= 0x12 || vk >= 0xA0 && vk <= 0xA5; }
        public static readonly int[] NamedKeysAndMouse = AllKeys.Select(k => k.Vk).Where(vk => vk < 0x7C || vk > 0x87).ToArray();    // Yokai Morph Revival: names, also LAlt and M4
        public static readonly int[] NamedKeys = NamedKeysAndMouse.Where(vk => !IsMouse(vk) && !IsModifier(vk)).ToArray();           // other mods that write a name
        // Names that mod/shared/key_names.h and the mod menu's Hotkeys page both read, for the shortcuts in a manifest. No 0-9: as a name
        // they would be codes.
        public static readonly int[] ManifestNames = NamedKeys.Where(vk => !(vk >= '0' && vk <= '9') && vk != 0xBD && vk != 0xBB && !(vk >= 0x6A && vk <= 0x6F)).ToArray();
        // Mods that write a key code read every one of them.
        public static readonly int[] CodeKeys = Enumerable.Range(8, 0xFE - 8).Where(vk => !IsModifier(vk) && !(vk >= 0x25 && vk <= 0x28) && vk != 0x5B && vk != 0x5C && vk != 0xE7).ToArray();
        public static readonly int[] CodeKeysAndMouse = new[] { 5, 6 }.Concat(CodeKeys).ToArray();
        // "F1..F12|Insert|Escape" of our catalog
        public static int[] ReadKeys(string text) {
            if (text == "any key or mouse button") return CodeKeysAndMouse;
            var keys = new List<int>();
            foreach (string part in text.Split('|')) {
                string[] ends = part.Split(new[] { ".." }, StringSplitOptions.None);
                KeyDef first, last;
                if (ByName.TryGetValue(ends[0], out first) && ByName.TryGetValue(ends[ends.Length - 1], out last))
                    for (int vk = first.Vk; vk <= last.Vk; vk++) keys.Add(vk);
            }
            return keys.ToArray();
        }

        public static string Describe(int[] keys) {
            if (keys == null || keys.Length > 100) return "any key except the arrow keys";
            var parts = new List<string>();
            int last = 0;
            while (last < 24 && keys.Contains(0x70 + last)) last++;
            if (keys.Contains((int)'A')) parts.Add("letters");
            if (last > 0) parts.Add(last == 1 ? "F1" : "F1–F" + last);
            if (keys.Contains((int)'0')) parts.Add("0–9");
            if (keys.Contains(0x60)) parts.Add("the number pad");
            foreach (int vk in new[] { 0x2D, 0x2E, 0x24, 0x23, 0x21, 0x22, 0x13, 0x91, 0x1B })
                if (keys.Contains(vk) && (vk != 0x1B || keys.Length == 1)) parts.Add(VkToDisplay(vk));
            if (parts.Count < 2) return parts.Count == 0 ? "no key" : parts[0];
            return string.Join(", ", parts.Take(parts.Count - 1).ToArray()) + (parts.Count > 2 ? "," : "") + " or " + parts[parts.Count - 1];
        }

        public static string VkToIniName(int vk) {
            if (vk <= 0) return "None";
            KeyDef d;
            if (ByVk.TryGetValue(vk, out d)) return d.Name;
            return "0x" + vk.ToString("X2", CultureInfo.InvariantCulture);
        }

        // Keys that are only shown. No KeyDef: a name for them would go into the inis of mods that may not know it.
        static readonly Dictionary<int, string> OtherKeys = new Dictionary<int, string> {
            { 0x01, "Left mouse button" }, { 0x02, "Right mouse button" }, { 0x04, "Middle mouse button" }, { 0x10, "Shift" }, { 0x11, "Ctrl" }, { 0x12, "Alt" },
            { 0x14, "Caps Lock" }, { 0x25, "Left arrow" }, { 0x26, "Up arrow" }, { 0x27, "Right arrow" }, { 0x28, "Down arrow" }, { 0x2C, "Print Screen" },
            { 0x5B, "Left Windows" }, { 0x5C, "Right Windows" }, { 0x5D, "Menu key" }, { 0x6E, "Num ." }, { 0x90, "Num Lock" }, { 0xBA, ";" },
            { 0xBC, "," }, { 0xBE, "." }, { 0xBF, "/" }, { 0xDB, "[" }, { 0xDC, "\\" }, { 0xDD, "]" },
            { 0xDE, "'" }, { 0xE2, "< >" }
        };

        public static string VkToDisplay(int vk) {
            if (vk <= 0) return "Off";
            KeyDef d;
            if (ByVk.TryGetValue(vk, out d)) return d.Display;
            string name;
            if (OtherKeys.TryGetValue(vk, out name)) return name;
            return "VK 0x" + vk.ToString("X2", CultureInfo.InvariantCulture);
        }

        public static bool TryParseVkToken(string raw, out int vk) {
            vk = 0;
            if (string.IsNullOrWhiteSpace(raw)) return false;
            string s = raw.Trim();
            if (s.Equals("none", StringComparison.OrdinalIgnoreCase)
                || s.Equals("off", StringComparison.OrdinalIgnoreCase)
                || s.Equals("disabled", StringComparison.OrdinalIgnoreCase)
                || s == "0" || s.Equals("0x0", StringComparison.OrdinalIgnoreCase) || s.Equals("0x00", StringComparison.OrdinalIgnoreCase)) {
                vk = 0;
                return true;
            }
            KeyDef def;
            if (ByName.TryGetValue(s, out def)) {
                vk = def.Vk;
                return true;
            }
            if (s.StartsWith("0x", StringComparison.OrdinalIgnoreCase)) {
                int parsedHex;
                if (int.TryParse(s.Substring(2), NumberStyles.HexNumber, CultureInfo.InvariantCulture, out parsedHex) && parsedHex > 0 && parsedHex <= 254) {
                    vk = parsedHex;
                    return true;
                }
                return false;
            }
            int parsedDec;
            if (int.TryParse(s, NumberStyles.Integer, CultureInfo.InvariantCulture, out parsedDec) && parsedDec > 0 && parsedDec <= 254) {
                vk = parsedDec;
                return true;
            }
            return false;
        }

        public static bool TryParseGenericKeyExpression(string raw, out int vk, out bool ctrl, out bool shift, out bool alt) {
            vk = 0; ctrl = false; shift = false; alt = false;
            if (string.IsNullOrWhiteSpace(raw)) return false;
            string s = raw.Trim();
            if (s.Equals("none", StringComparison.OrdinalIgnoreCase) || s.Equals("off", StringComparison.OrdinalIgnoreCase) || s == "0")
                return true;

            // Check ReShade-like "vk,ctrl,shift,alt"
            string[] comma = s.Split(',');
            if (comma.Length == 4) {
                int v, c, sh, al;
                if (int.TryParse(comma[0].Trim(), out v) && int.TryParse(comma[1].Trim(), out c)
                    && int.TryParse(comma[2].Trim(), out sh) && int.TryParse(comma[3].Trim(), out al)
                    && v >= 0 && v <= 254) {
                    vk = v; ctrl = c != 0; shift = sh != 0; alt = al != 0;
                    return true;
                }
            }

            // Check "Ctrl+Shift+F9" style
            string[] parts = s.Split(new[] { '+' }, StringSplitOptions.RemoveEmptyEntries);
            if (parts.Length > 1) {
                for (int i = 0; i < parts.Length - 1; i++) {
                    string p = parts[i].Trim();
                    if (p.Equals("ctrl", StringComparison.OrdinalIgnoreCase) || p.Equals("control", StringComparison.OrdinalIgnoreCase)) ctrl = true;
                    else if (p.Equals("shift", StringComparison.OrdinalIgnoreCase)) shift = true;
                    else if (p.Equals("alt", StringComparison.OrdinalIgnoreCase)) alt = true;
                    else return false;
                }
                return TryParseVkToken(parts[parts.Length - 1], out vk);
            }
            return TryParseVkToken(s, out vk);
        }

        public static string BuildCanonicalKeyboard(int vk, bool ctrl, bool shift, bool alt, bool tripleTap) {
            if (vk <= 0) return "";
            var parts = new List<string>();
            if (tripleTap) parts.Add("TRIPLE");
            if (ctrl) parts.Add("CTRL");
            if (shift) parts.Add("SHIFT");
            if (alt) parts.Add("ALT");
            parts.Add(VkToIniName(vk).ToUpperInvariant());
            return "KB:" + string.Join("+", parts.ToArray());
        }

        public static string BuildDisplayKeyboard(int vk, bool ctrl, bool shift, bool alt, bool tripleTap, bool isAuto) {
            if (vk <= 0) return "Off";
            var parts = new List<string>();
            if (ctrl) parts.Add("Ctrl");
            if (shift) parts.Add("Shift");
            if (alt) parts.Add("Alt");
            parts.Add(VkToDisplay(vk));
            string joined = string.Join(" + ", parts.ToArray());
            if (tripleTap) joined += " ×3";
            if (isAuto) joined += " (auto)";
            return joined;
        }

        public static string NormalizeGamepad(string raw) {
            if (string.IsNullOrWhiteSpace(raw)) return "";
            string s = raw.Trim();
            if (s.Equals("none", StringComparison.OrdinalIgnoreCase) || s.Equals("off", StringComparison.OrdinalIgnoreCase) || s == "0")
                return "";
            string[] parts = s.Split(new[] { '+' }, StringSplitOptions.RemoveEmptyEntries);
            var norm = new List<string>();
            foreach (string p in parts) {
                string t = p.Trim().ToUpperInvariant();
                if (t == "VIEW" || t == "SELECT") t = "BACK";
                else if (t == "OPTIONS" || t == "MENU") t = "START";
                else if (t == "L1") t = "LB";
                else if (t == "R1") t = "RB";
                norm.Add(t);
            }
            norm.Sort(StringComparer.Ordinal);
            return "PAD:" + string.Join("+", norm.ToArray());
        }

        public static string FormatGamepadXInputMask(string raw) {
            int mask;
            if (!int.TryParse((raw ?? "").Trim(), out mask) || mask <= 0) return "Off";
            var names = new List<string>();
            if ((mask & 0x0001) != 0) names.Add("D-Up");
            if ((mask & 0x0002) != 0) names.Add("D-Down");
            if ((mask & 0x0004) != 0) names.Add("D-Left");
            if ((mask & 0x0008) != 0) names.Add("D-Right");
            if ((mask & 0x0010) != 0) names.Add("Start");
            if ((mask & 0x0020) != 0) names.Add("Back");
            if ((mask & 0x0040) != 0) names.Add("L3");
            if ((mask & 0x0080) != 0) names.Add("R3");
            if ((mask & 0x0100) != 0) names.Add("LB");
            if ((mask & 0x0200) != 0) names.Add("RB");
            if ((mask & 0x1000) != 0) names.Add("A / Cross");
            if ((mask & 0x2000) != 0) names.Add("B / Circle");
            if ((mask & 0x4000) != 0) names.Add("X / Square");
            if ((mask & 0x8000) != 0) names.Add("Y / Triangle");
            return names.Count > 0 ? string.Join(" + ", names.ToArray()) : ("0x" + mask.ToString("X4", CultureInfo.InvariantCulture));
        }

        public static string FormatValueForIni(KeybindEntry entry, int vk, bool ctrl, bool shift, bool alt) {
            if (entry.RequiresShift) shift = false;  // a setting of its own says so
            switch (entry.Format) {
                case KeybindFormat.KeyName:
                case KeybindFormat.SkillModYaml:
                    if (vk <= 0) return "None";
                    if (entry.SupportsModifiers && (ctrl || shift || alt)) {
                        var parts = new List<string>();
                        if (ctrl) parts.Add(entry.Format == KeybindFormat.SkillModYaml ? "ctrl" : "Ctrl");
                        if (shift) parts.Add(entry.Format == KeybindFormat.SkillModYaml ? "shift" : "Shift");
                        if (alt) parts.Add(entry.Format == KeybindFormat.SkillModYaml ? "alt" : "Alt");
                        parts.Add(VkToIniName(vk));
                        return string.Join("+", parts.ToArray());
                    }
                    return VkToIniName(vk);
                case KeybindFormat.VkDecimal:
                    return vk <= 0 ? "0" : vk.ToString(CultureInfo.InvariantCulture);
                case KeybindFormat.VkHexOrAuto:
                    return vk <= 0 ? "0" : ("0x" + vk.ToString("X2", CultureInfo.InvariantCulture));
                case KeybindFormat.ReshadeTuple:
                    if (vk <= 0) return "0,0,0,0";
                    return string.Format(CultureInfo.InvariantCulture, "{0},{1},{2},{3}",
                        vk, ctrl ? 1 : 0, shift ? 1 : 0, alt ? 1 : 0);
                default:
                    return vk <= 0 ? "None" : VkToIniName(vk);
            }
        }
    }

    public sealed class KeybindStore {
        public readonly string Root;
        public readonly List<KeybindEntry> Entries = new List<KeybindEntry>();
        public readonly List<KeybindConflict> Conflicts = new List<KeybindConflict>();

        static readonly HashSet<string> NonKeyGenericNames = new HashSet<string>(StringComparer.OrdinalIgnoreCase) {
            "Hotkeys"
        };

        public KeybindStore(string root) {
            Root = Path.GetFullPath(root);
        }

        string RelPath(string fullPath) {
            string rel = EngineLayout.Rel(Root, fullPath);
            return rel != null ? rel.Replace('\\', '/') : Path.GetFileName(fullPath);
        }

        public void Reload(Library library, SettingsStore settingsStore) {
            Entries.Clear();
            Conflicts.Clear();
            told.Clear();
            if (library == null || settingsStore == null) return;

            var mods = library.Read();
            var enabledMods = new Dictionary<string, bool>(StringComparer.OrdinalIgnoreCase);
            bool anyLayout2 = File.Exists(EngineLayout.At(Root, Library.EngineAsi))
                || File.Exists(EngineLayout.At(Root, Library.EngineAsi + Library.Parked));
            bool engineAsiOn = File.Exists(EngineLayout.At(Root, Library.EngineAsi));

            foreach (var m in mods) {
                if (!string.IsNullOrEmpty(m.ModuleKey)) {
                    enabledMods[m.ModuleKey] = m.Enabled && engineAsiOn;
                } else {
                    string stem = Path.GetFileNameWithoutExtension(m.Name);
                    enabledMods[m.Name] = m.Enabled;
                    if (!enabledMods.ContainsKey(stem)) enabledMods[stem] = m.Enabled;
                }
            }

            Func<string, string, bool> isModOn = (moduleKey, legacyAsi) => {
                bool on;
                if (anyLayout2 && enabledMods.TryGetValue(moduleKey, out on)) return on;
                if (enabledMods.TryGetValue(legacyAsi, out on)) return on;
                return false;
            };

            var iniCache = new Dictionary<string, Dictionary<string, Dictionary<string, string>>>(StringComparer.OrdinalIgnoreCase);
            Func<string, string, string, string, string> readIni = (iniPath, sec, key, defVal) => {
                Dictionary<string, Dictionary<string, string>> parsed;
                if (!iniCache.TryGetValue(iniPath, out parsed)) {
                    parsed = IniFile.Read(iniPath);
                    iniCache[iniPath] = parsed;
                }
                Dictionary<string, string> secMap;
                string found;
                if (parsed.TryGetValue(sec, out secMap) && secMap.TryGetValue(key, out found))
                    return found;
                return defVal;
            };

            var coveredInis = new HashSet<string>(StringComparer.OrdinalIgnoreCase);

            // What the installed mods declare in their manifests comes first; catalog.json has our own mods of before that.
            var declared = Library.Shortcuts(Root);
            var done = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            Action<ModShortcuts, bool, SettingsCatalog.Block> addDeclared = (mod, on, more) => {
                AddDeclared(mod, on, more, (sec, key, def) => readIni(mod.IniPath, sec, key, def));
                done.Add("Manifest:" + mod.Name);
                foreach (var cat in settingsStore.Categories.Where(c => c.Id.Equals("Manifest:" + mod.Name, StringComparison.OrdinalIgnoreCase))) AddKeyRows(cat, mod.Name, mod.Title, on, coveredInis);
            };

            // 1. Our own mods, by priority
            string efIni = settingsStore.ResolveModuleIni("Nioh3EngineFix");
            if (File.Exists(efIni)) coveredInis.Add(Path.GetFullPath(efIni));  // it has no key
            foreach (var mod in SettingsCatalog.Mods.Where(m => m.Has("hotkeys")).OrderBy(m => m.Part("hotkeys").Number("priority"))) {
                string ini = settingsStore.ResolveModuleIni(mod.Stem);
                var known = ModCatalog.ShippedByStem(mod.Stem);
                string modKey = known != null ? known.Name : mod.Stem;
                bool there, on;
                if (known != null && known.Hidden) {  // a tool has no switch
                    var tool = Library.ShownTools(Root).FirstOrDefault(t => ForgePath.Same(EngineLayout.At(Root, t.Dir), Path.GetDirectoryName(ini)));
                    if (tool != null) modKey = tool.Name;
                    there = tool != null || File.Exists(Path.ChangeExtension(ini, ".dll"));
                    on = there && engineAsiOn;
                } else there = on = isModOn(modKey, mod.Stem + ".asi");
                var says = known == null ? null : declared.FirstOrDefault(d => d.Name.Equals(known.Name, StringComparison.OrdinalIgnoreCase));
                if (says == null && !there && !File.Exists(ini)) continue;
                coveredInis.Add(Path.GetFullPath(ini));
                if (says != null) {
                    declared.Remove(says);
                    addDeclared(says, on, mod.Part("hotkeys"));
                }
                AddOwn(mod.Part("hotkeys"), modKey, says == null ? null : says.Title, on, ini, (sec, key, def) => readIni(ini, sec, key, def));
            }
            foreach (var mod in declared) addDeclared(mod, mod.AlwaysOn ? engineAsiOn : isModOn(mod.Name, mod.Name + ".asi"), null);

            // 2. Manifest-defined key rows (Type=key in Mods/<Folder>/manifest.ini)
            foreach (var cat in settingsStore.Categories) {
                if (!cat.Id.StartsWith("Manifest:", StringComparison.OrdinalIgnoreCase) || done.Contains(cat.Id)) continue;
                string modName = cat.Id.Substring("Manifest:".Length);
                AddKeyRows(cat, modName, cat.Name, isModOn(modName, modName + ".asi"), coveredInis);
            }

            // 3. OptiScaler (when OptiScaler.ini is present in game root)
            string optiIni = EngineLayout.At(Root, "OptiScaler.ini");
            if (File.Exists(optiIni)) {
                coveredInis.Add(Path.GetFullPath(optiIni));
                bool optiMenuOn = !string.Equals(readIni(optiIni, "Menu", "OverlayMenu", "auto"), "false", StringComparison.OrdinalIgnoreCase);
                bool optiProxyPresent = File.Exists(EngineLayout.At(Root, "dxgi.dll"))
                    || File.Exists(EngineLayout.At(Root, "OptiScaler.dll"))
                    || File.Exists(EngineLayout.At(Root, "winmm.dll"))
                    || File.Exists(EngineLayout.At(Root, "version.dll"))
                    || File.Exists(EngineLayout.At(Root, "OptiScaler.asi"));
                bool optiOn = optiProxyPresent;
                var optiKeys = new[] {
                    new[] { "ShortcutKey", "Insert", "OptiScaler overlay menu" },
                    new[] { "FpsShortcutKey", "PageUp", "OptiScaler FPS overlay" },
                    new[] { "FpsCycleShortcutKey", "PageDown", "OptiScaler FPS cycle" },
                    new[] { "FGShortcutKey", "Home", "OptiScaler Frame Gen toggle" }
                };
                foreach (var ok in optiKeys) {
                    AddEntry(new KeybindEntry {
                        Id = "OptiScaler:Menu." + ok[0], ModKey = "OptiScaler", ModDisplayName = "OptiScaler",
                        IsModEnabled = optiOn, IsFeatureEnabled = optiMenuOn, Priority = 5,
                        Label = ok[2], Help = "OptiScaler shortcut key (auto = " + ok[1] + ").",
                        IniPath = optiIni, IniDisplay = "OptiScaler.ini", Section = "Menu", Key = ok[0],
                        DefaultValue = "auto", RawValue = readIni(optiIni, "Menu", ok[0], "auto"),
                        Format = KeybindFormat.VkHexOrAuto, AutoDefaultName = ok[1]
                    });
                }
            }

            // 4. ReShade (when ReShade.ini is present in game root)
            string reshadeIni = EngineLayout.At(Root, "ReShade.ini");
            if (File.Exists(reshadeIni)) {
                coveredInis.Add(Path.GetFullPath(reshadeIni));
                bool reshadeOn = File.Exists(EngineLayout.At(Root, "dxgi.dll"))
                    || File.Exists(EngineLayout.At(Root, "d3d12.dll"))
                    || File.Exists(EngineLayout.At(Root, "ReShade64.dll"))
                    || File.Exists(EngineLayout.At(Root, "ReShade.asi"));
                AddEntry(new KeybindEntry {
                    Id = "ReShade:INPUT.KeyOverlay", ModKey = "ReShade", ModDisplayName = "ReShade",
                    IsModEnabled = reshadeOn, IsFeatureEnabled = true, Priority = 5,
                    Label = "ReShade overlay menu", Help = "Opens the ReShade shader overlay (default Home = 36,0,0,0).",
                    IniPath = reshadeIni, IniDisplay = "ReShade.ini", Section = "INPUT", Key = "KeyOverlay",
                    DefaultValue = "36,0,0,0", RawValue = readIni(reshadeIni, "INPUT", "KeyOverlay", "36,0,0,0"),
                    Format = KeybindFormat.ReshadeTuple, SupportsModifiers = true
                });
                string effRaw = readIni(reshadeIni, "INPUT", "KeyEffects", "0,0,0,0");
                AddEntry(new KeybindEntry {
                    Id = "ReShade:INPUT.KeyEffects", ModKey = "ReShade", ModDisplayName = "ReShade",
                    IsModEnabled = reshadeOn, IsFeatureEnabled = true, Priority = 5,
                    Label = "ReShade toggle effects", Help = "Toggles all active ReShade effects on/off.",
                    IniPath = reshadeIni, IniDisplay = "ReShade.ini", Section = "INPUT", Key = "KeyEffects",
                    DefaultValue = "0,0,0,0", RawValue = effRaw,
                    Format = KeybindFormat.ReshadeTuple, SupportsModifiers = true
                });
                string shotRaw = readIni(reshadeIni, "INPUT", "KeyScreenshot", "44,0,0,0");
                AddEntry(new KeybindEntry {
                    Id = "ReShade:INPUT.KeyScreenshot", ModKey = "ReShade", ModDisplayName = "ReShade",
                    IsModEnabled = reshadeOn, IsFeatureEnabled = true, Priority = 5,
                    Label = "ReShade screenshot", Help = "Captures a ReShade screenshot (default PrintScreen = 44,0,0,0).",
                    IniPath = reshadeIni, IniDisplay = "ReShade.ini", Section = "INPUT", Key = "KeyScreenshot",
                    DefaultValue = "44,0,0,0", RawValue = shotRaw,
                    Format = KeybindFormat.ReshadeTuple, SupportsModifiers = true
                });
            }

            // 5. Known third-party mods tested with Shrine (Nioh3SkillMod, YokaiMorphRevival, Nioh3fps)
            bool skillModInstalled = mods.Any(m => m.Name.Equals("Nioh3SkillMod.asi", StringComparison.OrdinalIgnoreCase));
            string skillDir = EngineLayout.At(Root, "Nioh3SkillMod");
            string skillYaml = SkillModFiles.ActiveSettingsYaml(skillDir);
            string skillYamlDisplay = "Nioh3SkillMod/" + Path.GetFileName(skillYaml);
            string skillDefaultYaml = Path.Combine(skillDir, "SkillMod.default.yaml");
            if (skillModInstalled || File.Exists(skillYaml) || File.Exists(skillDefaultYaml)) {
                bool skillOn = isModOn("Nioh3SkillMod", "Nioh3SkillMod.asi");
                string readYamlPath = File.Exists(skillYaml) ? skillYaml : skillDefaultYaml;
                string rawMenuKey = ReadSkillModYamlMenuKey(readYamlPath) ?? "F5";
                AddEntry(new KeybindEntry {
                    Id = "Nioh3SkillMod:general.menu_key", ModKey = "Nioh3SkillMod.asi", ModDisplayName = "Nioh 3 Skill Mod",
                    IsModEnabled = skillOn, IsFeatureEnabled = true, Priority = 4,
                    Label = "Open Skill Mod options window",
                    Help = "Configured in " + skillYamlDisplay + " under general.menu_key (F1..F12, ctrl+F5, shift+F9).",
                    IniPath = skillYaml, IniDisplay = skillYamlDisplay,
                    Section = "general", Key = "menu_key",
                    DefaultValue = "F5", RawValue = rawMenuKey,
                    Format = KeybindFormat.SkillModYaml, Keys = KeyMap.FunctionKeys(12), SupportsModifiers = true, Editable = true
                });
            }

            string yokaiIni = EngineLayout.At(Root, "plugins", "YokaiMorphRevival.ini");
            bool yokaiInstalled = File.Exists(yokaiIni) || mods.Any(m => m.Name.Equals("plugins/YokaiMorphRevival.dll", StringComparison.OrdinalIgnoreCase));
            if (yokaiInstalled && File.Exists(yokaiIni)) {
                coveredInis.Add(Path.GetFullPath(yokaiIni));
                bool yokaiOn = isModOn("YokaiMorphRevival", "plugins/YokaiMorphRevival.dll");
                const string yokaiSection = "General";
                Func<string, string, string> yokai = (key, def) => readIni(yokaiIni, yokaiSection, key, def);
                bool yokaiFeatOn = yokai("Enabled", "1") != "0";
                string modKeyRaw = yokai("KbmYokaiModKey", "LAlt");
                var yokaiKeys = new[] {
                    new[] { "KbmYokaiModKey", "LAlt", "Yokai Ability modifier key", "Held with Slot 1/2/3, Burst, and Ult GS keys on KB/M." },
                    new[] { "KbmSlot1Key", "Q", "Yokai Ability Slot 1 (with modifier)", "Used as " + modKeyRaw + " + key on keyboard/mouse." },
                    new[] { "KbmSlot2Key", "E", "Yokai Ability Slot 2 (with modifier)", "Used as " + modKeyRaw + " + key on keyboard/mouse." },
                    new[] { "KbmSlot3Key", "M4", "Yokai Ability Slot 3 (with modifier)", "Used as " + modKeyRaw + " + key on keyboard/mouse." },
                    new[] { "KbmBurstKey", "F", "Yokai Burst Counter (with modifier)", "Used as " + modKeyRaw + " + key on keyboard/mouse." },
                    new[] { "KbmUltGsKey", "M5", "Ame-no-Mitori Ultimate GS (with modifier)", "Used as " + modKeyRaw + " + key on keyboard/mouse." },
                    new[] { "KbmShrineMenuKey", "L", "Yokai Shrine Attunement menu", "Standalone KB/M hotkey to open the Yokai Morph attunement menu." }
                };
                foreach (var yk in yokaiKeys) {
                    AddEntry(new KeybindEntry {
                        Id = "YokaiMorphRevival:" + yokaiSection + "." + yk[0], ModKey = "plugins/YokaiMorphRevival.dll",
                        ModDisplayName = "Yokai Morph Revival",
                        IsModEnabled = yokaiOn, IsFeatureEnabled = yokaiFeatOn, Priority = 4,
                        Label = yk[2], Help = yk[3],
                        IniPath = yokaiIni, IniDisplay = "plugins/YokaiMorphRevival.ini",
                        Section = yokaiSection, Key = yk[0],
                        DefaultValue = yk[1], RawValue = yokai(yk[0], yk[1]),
                        Format = KeybindFormat.KeyName, Keys = KeyMap.NamedKeysAndMouse
                    });
                }
            }

            string niohFpsIni = EngineLayout.At(Root, "nioh3fps.ini");
            if (File.Exists(niohFpsIni)) {
                coveredInis.Add(Path.GetFullPath(niohFpsIni));
                bool fpsOn = File.Exists(EngineLayout.At(Root, "dinput8.dll")) || File.Exists(EngineLayout.At(Root, "nioh3fps.asi"));
                bool fpsFeatOn = readIni(niohFpsIni, "nioh3fps", "Enabled", "1") != "0";
                var fpsKeys = new[] {
                    new[] { "ToggleKey", "F10", "Nioh3fps toggle smoothing" },
                    new[] { "DumpKey", "Ctrl+F10", "Nioh3fps log dump" },
                    new[] { "MarkerKey", "F9", "Nioh3fps log marker" }
                };
                foreach (var fk in fpsKeys) {
                    AddEntry(new KeybindEntry {
                        Id = "Nioh3fps:nioh3fps." + fk[0], ModKey = "nioh3fps.ini", ModDisplayName = "Nioh3fps",
                        IsModEnabled = fpsOn, IsFeatureEnabled = fpsFeatOn, Priority = 5,
                        Label = fk[2], Help = "Shortcut from nioh3fps.ini (supports Ctrl+/Shift+/Alt+ combinations).",
                        IniPath = niohFpsIni, IniDisplay = "nioh3fps.ini",
                        Section = "nioh3fps", Key = fk[0],
                        DefaultValue = fk[1], RawValue = readIni(niohFpsIni, "nioh3fps", fk[0], fk[1]),
                        Format = KeybindFormat.KeyName, SupportsModifiers = true
                    });
                }
            }

            // 6. Auto-discovered third-party .asi / plugins/*.dll companion INIs + standalone root mod INIs (e.g. cancel.ini)
            ScanThirdPartyModInis(mods, coveredInis);
            ScanRootModInis(mods, coveredInis);

            RecomputeConflicts();
        }

        // The Type=key rows of a manifest, less what is listed already.
        void AddKeyRows(SettingCategory cat, string modName, string title, bool modOn, HashSet<string> coveredInis) {
            foreach (var it in cat.Items) {
                if (it.Kind != SettingKind.Choice || it.Choices == null || it.Choices.Count < 15) continue;
                // Manifest key rows expose VK 112 (F1) and 121 (F10)
                bool looksLikeKeyRow = it.Choices.Any(c => c.Raw == "112" && c.Label == "F1")
                    && it.Choices.Any(c => c.Raw == "121" && c.Label == "F10");
                if (!looksLikeKeyRow) continue;
                coveredInis.Add(Path.GetFullPath(it.IniPath));
                if (told.Contains(PlaceOf(it.IniPath, it.Section, it.Key))) continue;
                AddEntry(new KeybindEntry {
                    Id = "ManifestKey:" + modName + ":" + it.Section + "." + it.Key,
                    ModKey = modName, ModDisplayName = title,
                    IsModEnabled = modOn, IsFeatureEnabled = true, Priority = 4,
                    Label = it.Label, Help = it.Help,
                    IniPath = it.IniPath, IniDisplay = it.IniDisplay,
                    Section = it.Section, Key = it.Key,
                    DefaultValue = it.DefaultValue, RawValue = it.Value,
                    Format = KeybindFormat.VkDecimal, Keys = it.Choices.Select(c => int.Parse(c.Raw, CultureInfo.InvariantCulture)).Where(vk => vk > 0).ToArray()  // n3manifest.h Keys()
                });
            }
        }

        static readonly HashSet<string> IgnoredRootInis = new HashSet<string>(StringComparer.OrdinalIgnoreCase) {
            "dinput8.ini", "winmm.ini", "version.ini", "dxgi.ini", "Nioh3Engine.ini",
            "desktop.ini", "steam_emu.ini", "steam_appid.ini", "ReShadePreset.ini", "DefaultPreset.ini"
        };

        void ScanRootModInis(List<Mod> mods, HashSet<string> coveredInis) {
            try {
                foreach (string iniPath in EngineLayout.TopFiles(Root, "*.ini").OrderBy(f => f, StringComparer.OrdinalIgnoreCase)) {
                    try {
                        string fileName = Path.GetFileName(iniPath);
                        if (IgnoredRootInis.Contains(fileName)) continue;
                        if (AtomicIo.IsLink(iniPath) || new FileInfo(iniPath).Length > 262144) continue;
                        string fullIni = Path.GetFullPath(iniPath);
                        if (coveredInis.Contains(fullIni)) continue;
                        coveredInis.Add(fullIni);

                        string stem = Path.GetFileNameWithoutExtension(fileName);
                        var matchingMod = mods.FirstOrDefault(m =>
                            !m.IsModule && (
                                m.Name.Equals(stem + ".asi", StringComparison.OrdinalIgnoreCase)
                                || m.Name.IndexOf(stem, StringComparison.OrdinalIgnoreCase) >= 0));
                        bool modEnabled = matchingMod != null ? matchingMod.Enabled : true;
                        string modKey = matchingMod != null ? matchingMod.Name : fileName;
                        string modTitle = matchingMod != null ? Path.GetFileNameWithoutExtension(matchingMod.Name) : stem;

                        var parsed = IniFile.Read(fullIni);
                        var baseDefs = IniDefaultsCache.Load(Root);
                        ShippedIni shipped = ShippedIni.Of(fullIni);
                        bool addedAny = false;
                        foreach (var secKv in parsed) {
                            foreach (var kv in secKv.Value) {
                                if (!LooksLikeKeybindName(kv.Key) || shipped != null && SettingKinds.SaysNoHotkey(shipped.Type(secKv.Key, kv.Key))) continue;
                                int vk; bool ctrl, shift, alt;
                                if (!KeyMap.TryParseGenericKeyExpression(kv.Value, out vk, out ctrl, out shift, out alt)) continue;
                                KeybindFormat fmt = GuessFormat(kv.Value);
                                string defVal = IniDefaultsCache.Lookup(baseDefs, fileName, secKv.Key, kv.Key, kv.Value);
                                AddFound(new KeybindEntry {
                                    Id = "RootIni:" + fileName + ":" + secKv.Key + "." + kv.Key,
                                    ModKey = modKey, ModDisplayName = modTitle,
                                    IsModEnabled = modEnabled, IsFeatureEnabled = true, Priority = 5,
                                    Label = kv.Key + (string.IsNullOrEmpty(secKv.Key) ? "" : " [" + secKv.Key + "]"),
                                    Help = "Auto-detected shortcut from " + fileName + ".",
                                    IniPath = fullIni, IniDisplay = fileName,
                                    Section = secKv.Key, Key = kv.Key,
                                    DefaultValue = defVal, RawValue = kv.Value,
                                    Format = fmt, SupportsModifiers = (fmt == KeybindFormat.ReshadeTuple)
                                });
                                addedAny = true;
                            }
                        }

                        // Also detect commented-out default keybinds like "; hotkey_vk=118" (e.g. ren-/nioh3-cancel-mod cancel.ini)
                        if (!addedAny) {
                            ScanCommentedDefaults(fullIni, fileName, modKey, modTitle, modEnabled);
                        }
                    } catch { }
                }
            } catch { }
        }

        void ScanCommentedDefaults(string fullIni, string fileName, string modKey, string modTitle, bool modEnabled) {
            Encoding enc;
            string text = AtomicIo.DecodeBytes(File.ReadAllBytes(fullIni), out enc);
            string curSec = "";
            foreach (string rawLine in text.Split(new[] { "\r\n", "\n", "\r" }, StringSplitOptions.None)) {
                string trimmed = rawLine.Trim();
                if (trimmed.Length == 0) continue;
                if (trimmed[0] == '[' && trimmed.IndexOf(']') > 0) {
                    curSec = trimmed.Substring(1, trimmed.IndexOf(']') - 1).Trim();
                    continue;
                }
                if (trimmed[0] != ';' && trimmed[0] != '#') continue;
                string uncommented = trimmed.TrimStart(';', '#', ' ', '\t');
                int eq = uncommented.IndexOf('=');
                if (eq <= 0) continue;
                string k = uncommented.Substring(0, eq).Trim();
                if (!LooksLikeKeybindName(k) || k.IndexOf(' ') >= 0) continue;
                string v = uncommented.Substring(eq + 1);
                int semi = v.IndexOf(';');
                if (semi >= 0) v = v.Substring(0, semi);
                int hash = v.IndexOf('#');
                if (hash >= 0) v = v.Substring(0, hash);
                v = v.Trim();
                int vk; bool ctrl, shift, alt;
                if (!KeyMap.TryParseGenericKeyExpression(v, out vk, out ctrl, out shift, out alt) || vk <= 0) continue;
                KeybindFormat fmt = GuessFormat(v);
                AddFound(new KeybindEntry {
                    Id = "RootIni:" + fileName + ":" + curSec + "." + k,
                    ModKey = modKey, ModDisplayName = modTitle,
                    IsModEnabled = modEnabled, IsFeatureEnabled = true, Priority = 5,
                    Label = k + (string.IsNullOrEmpty(curSec) ? "" : " [" + curSec + "]"),
                    Help = "Auto-detected default shortcut from " + fileName + " (rebind writes an active key).",
                    IniPath = fullIni, IniDisplay = fileName,
                    Section = curSec, Key = k,
                    DefaultValue = v, RawValue = v,
                    Format = fmt, SupportsModifiers = (fmt == KeybindFormat.ReshadeTuple)
                });
            }
        }

        void ScanThirdPartyModInis(List<Mod> mods, HashSet<string> coveredInis) {
            foreach (var m in mods) {
                if (m.IsModule) continue;
                if (m.Name.Equals(Library.EngineAsi, StringComparison.OrdinalIgnoreCase)) continue;
                try {
                    string fullModPath;
                    if (m.Name.StartsWith(Library.PluginPrefix, StringComparison.OrdinalIgnoreCase)) {
                        string rel = m.Name.Substring(Library.PluginPrefix.Length);
                        fullModPath = EngineLayout.At(Root, "plugins", rel);
                    } else {
                        fullModPath = EngineLayout.At(Root, m.Name);
                    }
                    string iniPath = Path.ChangeExtension(fullModPath, ".ini");
                    if (string.IsNullOrEmpty(iniPath) || !File.Exists(iniPath)) continue;
                    if ((File.GetAttributes(iniPath) & FileAttributes.ReparsePoint) != 0) continue;
                    if (new FileInfo(iniPath).Length > 262144) continue;
                    string fullIni = Path.GetFullPath(iniPath);
                    if (coveredInis.Contains(fullIni)) continue;
                    coveredInis.Add(fullIni);

                    var baseDefs = IniDefaultsCache.Load(Root);
                    var parsed = IniFile.Read(fullIni);
                    string modTitle = Path.GetFileNameWithoutExtension(m.Name);
                    string relIni = RelPath(fullIni);
                    ShippedIni shipped = ShippedIni.Of(fullIni);
                    bool addedAny = false;
                    foreach (var secKv in parsed) {
                        foreach (var kv in secKv.Value) {
                            if (!LooksLikeKeybindName(kv.Key) || shipped != null && SettingKinds.SaysNoHotkey(shipped.Type(secKv.Key, kv.Key))) continue;
                            int vk; bool ctrl, shift, alt;
                            if (!KeyMap.TryParseGenericKeyExpression(kv.Value, out vk, out ctrl, out shift, out alt)) continue;
                            KeybindFormat fmt = GuessFormat(kv.Value);
                            string defVal = IniDefaultsCache.Lookup(baseDefs, relIni, secKv.Key, kv.Key, kv.Value);
                            AddFound(new KeybindEntry {
                                Id = "ThirdParty:" + m.Name + ":" + secKv.Key + "." + kv.Key,
                                ModKey = m.Name, ModDisplayName = modTitle,
                                IsModEnabled = m.Enabled, IsFeatureEnabled = true, Priority = 5,
                                Label = kv.Key + (string.IsNullOrEmpty(secKv.Key) ? "" : " [" + secKv.Key + "]"),
                                Help = "Auto-detected shortcut from " + relIni + ".",
                                IniPath = fullIni, IniDisplay = relIni,
                                Section = secKv.Key, Key = kv.Key,
                                DefaultValue = defVal, RawValue = kv.Value,
                                Format = fmt, SupportsModifiers = (fmt == KeybindFormat.ReshadeTuple)
                            });
                            addedAny = true;
                        }
                    }
                    if (!addedAny) {
                        ScanCommentedDefaults(fullIni, RelPath(fullIni), m.Name, modTitle, m.Enabled);
                    }
                } catch {
                    // Fail-soft: an unreadable or unusual 3rd-party INI never blocks mod management or other keybinds.
                }
            }
        }

        static bool LooksLikeKeybindName(string key) {
            if (string.IsNullOrWhiteSpace(key) || NonKeyGenericNames.Contains(key)) return false;
            string low = key.ToLowerInvariant();
            if (low.Contains("delay") || low.Contains("ms") || low.Contains("sec") || low.Contains("count")
                || low.Contains("scale") || low.Contains("opacity") || low.Contains("color") || low.Contains("size")
                || low.Contains("enable") || low.Contains("show") || low.Contains("log") || low.Contains("probe"))
                return false;
            return low.EndsWith("key", StringComparison.Ordinal)
                || low.EndsWith("_vk", StringComparison.Ordinal)
                || low.StartsWith("vk_", StringComparison.Ordinal)
                || low.EndsWith("hotkey", StringComparison.Ordinal)
                || low.EndsWith("shortcut", StringComparison.Ordinal)
                || low.EndsWith("bind", StringComparison.Ordinal)
                || low.Contains("hotkey") || low.Contains("shortcut") || low.Contains("keybind")
                || low.Equals("key", StringComparison.Ordinal);
        }

        static KeybindFormat GuessFormat(string raw) {
            string s = (raw ?? "").Trim();
            if (s.Split(',').Length == 4) return KeybindFormat.ReshadeTuple;
            if (s.StartsWith("0x", StringComparison.OrdinalIgnoreCase)) return KeybindFormat.VkHexOrAuto;
            int n;
            if (int.TryParse(s, NumberStyles.Integer, CultureInfo.InvariantCulture, out n)) return n >= 1 && n <= 9 ? KeybindFormat.KeyName : KeybindFormat.VkDecimal;  // 1-9: the number keys; as codes they are the mouse
            return KeybindFormat.KeyName;
        }

        // The settings that manifests speak of as a shortcut, or as the switch or the Shift of one: no scan takes them for one more.
        readonly HashSet<string> told = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        static string PlaceOf(string ini, string section, string key) { return Path.GetFullPath(ini) + "\n" + section + "\n" + key; }

        // The shortcuts of an installed mod, as its manifest declares them ([Hotkey]). They mean the same as on the Hotkeys page in the game
        // (mod/tools/menu/menu/hotkeys.h). more: what catalog.json has about the same mod, for what a manifest cannot say, or null.
        void AddDeclared(ModShortcuts mod, bool on, SettingsCatalog.Block more, Func<string, string, string, string> read) {
            Func<string[], bool> notZero = at => { told.Add(PlaceOf(mod.IniPath, at[0], at[1])); return read(at[0], at[1], "1").Trim() != "0"; };
            var here = new List<KeybindEntry>();
            foreach (var h in mod.Keys) {
                bool pad = h.Kind == ManifestHotkey.Kinds.Pad, works = h.When.Count(w => !notZero(w)) == 0, shift = h.Kind == ManifestHotkey.Kinds.Key && h.Shift != null && notZero(h.Shift);
                string[] at = !pad ? new[] { h.Section, h.Key } : h.When.Count > 0 ? h.When[h.When.Count - 1] : new[] { "", "" };
                if (!pad) {  // one setting is one shortcut, also when two mods speak of it
                    string place = PlaceOf(mod.IniPath, at[0], at[1]);
                    told.Add(place);
                    var twin = Entries.FirstOrDefault(e => e.Editable && string.Equals(PlaceOf(e.IniPath, e.Section, e.Key), place, StringComparison.OrdinalIgnoreCase));
                    if (twin != null && (twin.IsModEnabled || !on)) continue;
                    Entries.Remove(twin);
                }
                string id = mod.Name + ":" + at[0] + "." + at[1];
                while (here.Any(e => e.Id.Equals(id, StringComparison.OrdinalIgnoreCase))) id += "+";  // two gestures with one switch
                string raw = pad ? (works ? h.Pad : "None") : read(at[0], at[1], h.Default);
                var entry = new KeybindEntry {
                    Id = id, ModKey = mod.Name, ModDisplayName = mod.Title, IsModEnabled = on, IsFeatureEnabled = works, Priority = more != null ? more.Number("priority") : 4,
                    Label = h.Label, Help = shift ? (h.Help.EndsWith(".", StringComparison.Ordinal) ? h.Help.Substring(0, h.Help.Length - 1) : h.Help) + " (requires Shift while " + h.Shift[1] + "=1)." : h.Help,
                    IniPath = mod.IniPath, IniDisplay = RelPath(mod.IniPath), Section = at[0], Key = at[1],
                    DefaultValue = pad ? h.Pad : h.Default, RawValue = raw, RequiresShift = shift, Editable = h.Kind == ManifestHotkey.Kinds.Key,
                    Format = h.Kind == ManifestHotkey.Kinds.Key ? FormatOf(h.Default, raw) : KeybindFormat.Gamepad, DigitsAreCodes = true
                };
                if (entry.Editable) {
                    entry.SupportsModifiers = entry.Format == KeybindFormat.KeyName && h.Default.IndexOf('+') > 0;
                    entry.Keys = entry.Format == KeybindFormat.KeyName ? KeyMap.ManifestNames : KeyMap.CodeKeys;
                    var standard = new KeybindEntry { RawValue = h.Default, Format = entry.Format, DigitsAreCodes = true };
                    ParseEntry(standard);
                    if (standard.VkCode > 0 && !entry.Keys.Contains(standard.VkCode)) entry.Keys = entry.Keys.Concat(new[] { standard.VkCode }).ToArray();  // it reads its own default
                    var row = more == null ? null : more.Rows("rows").FirstOrDefault(r => r.Text("section").Equals(at[0], StringComparison.OrdinalIgnoreCase) && r.Text("key").Equals(at[1], StringComparison.OrdinalIgnoreCase));
                    if (row != null) {
                        if (row.Has("keys")) entry.Keys = KeyMap.ReadKeys(row.Text("keys"));
                        entry.NeverOff = row.Flag("neverOff");
                        entry.IsTripleTap = row.Flag("tripleTap");
                        entry.OpensMenu = row.Flag("opensMenu");
                    }
                }
                here.Add(entry);
                AddEntry(entry);
            }
        }

        // A key code or a name: the mod's default shows which it writes, and what is set now when there is no default.
        static KeybindFormat FormatOf(string standard, string now) {
            string s = standard.Length > 0 ? standard : now.Trim();
            int n;
            return s.StartsWith("0x", StringComparison.OrdinalIgnoreCase) ? KeybindFormat.VkHexOrAuto : int.TryParse(s, NumberStyles.None, CultureInfo.InvariantCulture, out n) ? KeybindFormat.VkDecimal : KeybindFormat.KeyName;
        }

        // What a scan found by the look of a setting's name.
        bool AddFound(KeybindEntry entry) {
            if (told.Contains(PlaceOf(entry.IniPath, entry.Section, entry.Key))) return false;
            AddEntry(entry);
            return true;
        }

        // The shortcuts of one of our mods whose manifest declares none (before 2.0.28), as catalog.json lists them. A row: "section", "key", "label", "help", "default" (else the one of
        // its settings row) and
        //   "format"   how the ini has it: "name" (F10), "code" (121), "button" (Start), "mask" (an XInput number, only shown),
        //              "gesture" (a fixed one, only shown: "pad" says which)
        //   "keys"     what the mod reads: "F1..F12|Insert", or "any key or mouse button"
        //   "when"     "Section.Key": the shortcut works only while that is not 0
        //   "shift"    "Section.Key": it needs Shift while that is not 0; "helpWithShift" is the help for then
        //   "gesture"  "Section.Key": how often or how long the button is pressed (ShowGesture)
        //   "tripleTap", "neverOff", "opensMenu"  true or left out (KeybindEntry)
        // title: its manifest declares the others, under this name; what stays is the controller buttons, for which a manifest has no kind.
        void AddOwn(SettingsCatalog.Block keys, string modKey, string title, bool on, string ini, Func<string, string, string, string> read) {
            Func<string, bool> notZero = full => { var p = SettingsCatalog.Split(full); return read(p[0], p[1], "1") != "0"; };
            Func<string, string, string> shipped = (sec, key) => { var row = SettingsCatalog.Row(keys.Stem, sec, key); return row != null ? row.Text("default") : ""; };
            string idOf = ModCatalog.ShippedByStem(keys.Stem) != null ? ModCatalog.ShippedByStem(keys.Stem).Name : keys.Stem;
            foreach (var row in keys.Rows("rows")) {
                string section = row.Text("section"), key = row.Text("key"), format = row.Text("format");
                if (title != null && format != "button") continue;
                string def = row.Has("default") ? row.Text("default") : shipped(section, key);
                bool works = !row.Has("when") || notZero(row.Text("when")), shift = row.Has("shift") && notZero(row.Text("shift"));
                var entry = new KeybindEntry {
                    Id = idOf + ":" + section + "." + key, ModKey = modKey, ModDisplayName = title ?? keys.Text("name"),
                    IsModEnabled = on, IsFeatureEnabled = works, Priority = keys.Number("priority"),
                    Label = row.Text("label"), Help = row.Text(shift && row.Has("helpWithShift") ? "helpWithShift" : "help"),
                    IniPath = ini, IniDisplay = RelPath(ini), Section = section, Key = key,
                    DefaultValue = def, RawValue = format == "gesture" ? (works ? row.Text("pad") : "None") : read(section, key, def),
                    Format = format == "name" ? KeybindFormat.KeyName : format == "code" ? KeybindFormat.VkDecimal : KeybindFormat.Gamepad,
                    Editable = format != "gesture" && format != "mask",
                    RequiresShift = shift, IsTripleTap = row.Flag("tripleTap"), NeverOff = row.Flag("neverOff"),
                    OpensMenu = row.Flag("opensMenu")
                };
                if (row.Has("keys")) entry.Keys = KeyMap.ReadKeys(row.Text("keys"));
                if (row.Has("gesture")) {  // ParseEntry writes the help
                    var p = SettingsCatalog.Split(row.Text("gesture"));
                    entry.MenuGesture = read(p[0], p[1], shipped(p[0], p[1]));
                }
                AddEntry(entry);
            }
        }

        void AddEntry(KeybindEntry entry) {
            if (entry.Keys == null && entry.Format != KeybindFormat.Gamepad) entry.Keys = entry.Format == KeybindFormat.KeyName ? KeyMap.NamedKeys : KeyMap.CodeKeys;
            ParseEntry(entry);
            Entries.Add(entry);
        }

        static readonly HashSet<string> PrintScreen = new HashSet<string>(StringComparer.OrdinalIgnoreCase) { "PrintScreen", "PrtSc", "Snapshot" };  // key_names.h
        static readonly HashSet<string> NoKey = new HashSet<string>(StringComparer.OrdinalIgnoreCase) { "", "0", "None", "Off", "False", "Disabled", "Unbound", "0,0,0,0" };  // the mod menu's list

        public static void ParseEntry(KeybindEntry entry) {
            entry.VkCode = 0;
            entry.Ctrl = false;
            entry.Shift = entry.RequiresShift;
            entry.Alt = false;
            entry.CanonicalKey = "";
            entry.DisplayKey = "Off";

            string raw = (entry.RawValue ?? "").Trim();
            if (entry.Format == KeybindFormat.Gamepad) {
                int mask;
                if (int.TryParse(raw, NumberStyles.Integer, CultureInfo.InvariantCulture, out mask)) {
                    entry.DisplayKey = KeyMap.FormatGamepadXInputMask(raw);
                    entry.CanonicalKey = mask > 0 ? ("PADMASK:" + mask.ToString("X4", CultureInfo.InvariantCulture)) : "";
                } else {
                    entry.CanonicalKey = KeyMap.NormalizeGamepad(raw);
                    entry.DisplayKey = string.IsNullOrEmpty(entry.CanonicalKey) ? "Off" : raw;
                    if (entry.MenuGesture != null) ShowGesture(entry, raw);
                }
                return;
            }

            bool isAuto = false;
            int vk = 0;
            bool ctrl = false, shift = false, alt = false;

            if (entry.Format == KeybindFormat.VkHexOrAuto && raw.Equals("auto", StringComparison.OrdinalIgnoreCase)) {
                isAuto = true;
                KeyMap.TryParseVkToken(entry.AutoDefaultName, out vk);
            } else if (entry.Format == KeybindFormat.ReshadeTuple) {
                KeyMap.TryParseGenericKeyExpression(raw, out vk, out ctrl, out shift, out alt);
            } else if ((entry.Format == KeybindFormat.VkDecimal || entry.DigitsAreCodes) && int.TryParse(raw, NumberStyles.None, CultureInfo.InvariantCulture, out vk)) {
                if (vk > 254) vk = 0;  // a code: 5 is mouse button 4, not the key "5"
            } else {
                KeyMap.TryParseGenericKeyExpression(raw, out vk, out ctrl, out shift, out alt);
            }

            string unknown = null;
            if (entry.DigitsAreCodes) {
                string last = raw.Substring(raw.LastIndexOf('+') + 1).Trim();
                int code;
                if (int.TryParse(last, NumberStyles.None, CultureInfo.InvariantCulture, out code) && code < 255) vk = code;  // also in Ctrl+5
                else if (PrintScreen.Contains(last)) vk = 0x2C;
                else if (vk == 0 && !NoKey.Contains(raw)) unknown = last;
            }
            if (entry.RequiresShift && (vk > 0 || unknown != null)) shift = true;
            entry.VkCode = vk;
            entry.Ctrl = ctrl;
            entry.Shift = shift;
            entry.Alt = alt;
            entry.CanonicalKey = KeyMap.BuildCanonicalKeyboard(vk, ctrl, shift, alt, entry.IsTripleTap);
            entry.DisplayKey = KeyMap.BuildDisplayKeyboard(vk, ctrl, shift, alt, entry.IsTripleTap, isAuto);
            if (unknown != null) {  // it is no key this program knows: shown as it is in the file, as the mod menu does
                entry.CanonicalKey = "KB:" + (ctrl ? "CTRL+" : "") + (shift ? "SHIFT+" : "") + (alt ? "ALT+" : "") + unknown.ToUpperInvariant();
                entry.DisplayKey = (ctrl ? "Ctrl + " : "") + (shift ? "Shift + " : "") + (alt ? "Alt + " : "") + unknown;
            }
        }

        // A controller button as KeyText shows it.
        public static string PadText(KeybindEntry entry, string button) {
            if (KeyMap.NormalizeGamepad(button).Length == 0) return "Off";
            if (entry.MenuGesture == null) return button;
            return entry.MenuGesture.Trim().Equals("Hold", StringComparison.OrdinalIgnoreCase) ? "Hold " + button : button + " \u00d73";
        }

        // "Start \u00d73" or "Hold Start": the button and what to do with it. Only shown; the ini keeps the button alone.
        static void ShowGesture(KeybindEntry entry, string button) {
            const string does = " on the controller to open or close the mod menu.";
            bool hold = entry.MenuGesture.Trim().Equals("Hold", StringComparison.OrdinalIgnoreCase);
            if (entry.CanonicalKey.Length == 0) { entry.Help = "No controller button opens the mod menu. Pick one here, for example Start."; return; }
            entry.DisplayKey = PadText(entry, button);
            entry.Help = hold ? "Hold " + button + does : "Press " + button + " 3 times quickly" + does;
        }

        public KeybindEntry MenuKey { get { return Entries.FirstOrDefault(e => e.OpensMenu && e.Format != KeybindFormat.Gamepad); } }

        // How the mod menu opens in the game: "F10 or Start \u00d73". null when the menu is not installed. The Escape key is never named here.
        public string MenuKeys(out string keyboard, out string pad) {
            var kb = MenuKey;
            var c = Entries.FirstOrDefault(e => e.OpensMenu && e.Format == KeybindFormat.Gamepad);
            keyboard = kb != null && kb.CanonicalKey.Length > 0 ? kb.DisplayKey : null;
            pad = c != null && c.CanonicalKey.Length > 0 ? c.DisplayKey : null;
            if (kb == null) return null;
            return keyboard != null && pad != null ? keyboard + " or " + pad : keyboard ?? pad ?? "Off";
        }

        public void RecomputeConflicts() {
            Conflicts.Clear();
            foreach (var e in Entries) {
                e.ConflictGroup = 0;
                e.ConflictsWith.Clear();
            }

            var buckets = new Dictionary<string, List<KeybindEntry>>(StringComparer.OrdinalIgnoreCase);
            foreach (var e in Entries) {
                if (!e.IsActive) continue;
                List<KeybindEntry> list;
                if (!buckets.TryGetValue(e.CanonicalKey, out list)) {
                    list = new List<KeybindEntry>();
                    buckets[e.CanonicalKey] = list;
                }
                list.Add(e);
            }

            int groupId = 1;
            foreach (var kv in buckets.OrderBy(p => p.Key, StringComparer.OrdinalIgnoreCase)) {
                if (kv.Value.Count < 2) continue;
                var conflict = new KeybindConflict {
                    GroupId = groupId,
                    CanonicalKey = kv.Key,
                    DisplayKey = kv.Value[0].DisplayKey
                };
                foreach (var entry in kv.Value) {
                    entry.ConflictGroup = groupId;
                    conflict.Entries.Add(entry);
                    foreach (var other in kv.Value) {
                        if (ReferenceEquals(other, entry)) continue;
                        entry.ConflictsWith.Add(other.ModDisplayName + " (" + other.Label + ")");
                    }
                }
                Conflicts.Add(conflict);
                groupId++;
            }
        }

        public SaveOutcome RebindKeyboard(KeybindEntry entry, int vk, bool ctrl, bool shift, bool alt) {
            if (entry == null) throw new IOException("No hotkey selected.");
            if (!entry.Editable) throw new IOException(entry.Label + " is read-only.");
            if (entry.Format == KeybindFormat.Gamepad) throw new IOException("Use the gamepad selector for " + entry.Label + ".");
            if (!entry.SupportsModifiers) {
                ctrl = false;
                alt = false;
                shift = entry.RequiresShift && vk > 0;
            }
            if (!entry.Takes(vk))
                throw new IOException(vk <= 0 ? entry.Label + " cannot be turned off here: its mod uses " + entry.DefaultValue + " when no key is set." : entry.Label + " supports " + entry.KeysText + ".");
            string formatted = KeyMap.FormatValueForIni(entry, vk, ctrl, shift, alt);
            if (entry.Id != null && (entry.Id.StartsWith("ThirdParty:", StringComparison.OrdinalIgnoreCase)
                || entry.Id.StartsWith("RootIni:", StringComparison.OrdinalIgnoreCase))) {
                IniDefaultsCache.RecordIfMissing(Root, entry.IniDisplay, entry.Section, entry.Key, entry.DefaultValue);
            }
            WriteKeybindValue(entry, formatted);
            entry.RawValue = formatted;
            ParseEntry(entry);
            RecomputeConflicts();

            bool running = LiveBridge.IsGameRunning();
            bool signaled = false, trig = false;
            if (running && entry.NeedsEngineSignal) {
                signaled = LiveBridge.TrySignalEvent();
                trig = LiveBridge.WriteTriggerFile(Root, entry.IniPath, entry.Section, entry.Key);
            }
            return new SaveOutcome {
                GameRunning = running,
                AppliedLive = running && entry.NeedsEngineSignal,
                SignaledEvent = signaled,
                WroteTrigger = trig,
                Message = entry.ModDisplayName + " · " + entry.Label + " → " + entry.DisplayKey
                    + (entry.ConflictGroup > 0 ? " (conflicts with " + string.Join(", ", entry.ConflictsWith.ToArray()) + ")" : " — saved to " + entry.IniDisplay + ".")
            };
        }

        public SaveOutcome RebindGamepad(KeybindEntry entry, string rawValue) {
            if (entry == null) throw new IOException("No hotkey selected.");
            if (!entry.Editable || entry.Format != KeybindFormat.Gamepad)
                throw new IOException(entry.Label + " is not an editable gamepad binding.");
            string clean = string.IsNullOrWhiteSpace(rawValue) ? "None" : rawValue.Trim();
            IniFile.WriteAtomic(Root, entry.IniPath, new[] {
                new IniEdit { Section = entry.Section, Key = entry.Key, Value = clean }
            });
            entry.RawValue = clean;
            ParseEntry(entry);
            RecomputeConflicts();
            return new SaveOutcome {
                GameRunning = LiveBridge.IsGameRunning(),
                Message = entry.ModDisplayName + " · " + entry.Label + " → " + entry.DisplayKey + " — saved to " + entry.IniDisplay + "."
            };
        }

        public SaveOutcome DisableEntry(KeybindEntry entry) {
            if (entry == null) throw new IOException("No hotkey selected.");
            if (!entry.Editable) throw new IOException(entry.Label + " is read-only.");
            if (entry.Format == KeybindFormat.Gamepad)
                return RebindGamepad(entry, "None");
            return RebindKeyboard(entry, 0, false, false, false);
        }

        public SaveOutcome ResetEntry(KeybindEntry entry) {
            if (entry == null || !entry.Editable) throw new IOException("Cannot reset this hotkey.");
            WriteKeybindValue(entry, entry.DefaultValue);
            entry.RawValue = entry.DefaultValue;
            ParseEntry(entry);
            RecomputeConflicts();
            bool running = LiveBridge.IsGameRunning();
            if (running && entry.NeedsEngineSignal) {
                LiveBridge.TrySignalEvent();
                LiveBridge.WriteTriggerFile(Root, entry.IniPath, entry.Section, entry.Key);
            }
            return new SaveOutcome {
                GameRunning = running,
                Message = entry.ModDisplayName + " · " + entry.Label + " reset to " + entry.DisplayKey + "."
            };
        }

        public SaveOutcome ResetMod(string modDisplayName) {
            var targets = Entries.Where(e => e.Editable && e.IsModified
                && string.Equals(e.ModDisplayName, modDisplayName, StringComparison.OrdinalIgnoreCase)).ToList();
            return ResetEntriesBatch(targets, modDisplayName + " hotkeys");
        }

        public SaveOutcome ResetAll() {
            var targets = Entries.Where(e => e.Editable && e.IsModified).ToList();
            return ResetEntriesBatch(targets, "All mod hotkeys");
        }

        SaveOutcome ResetEntriesBatch(List<KeybindEntry> targets, string label) {
            if (targets == null || targets.Count == 0) {
                return new SaveOutcome {
                    GameRunning = LiveBridge.IsGameRunning(),
                    Message = label + " are already at defaults."
                };
            }
            bool needsSignal = false;
            string signalIni = null;
            foreach (var e in targets) {
                WriteKeybindValue(e, e.DefaultValue);
                e.RawValue = e.DefaultValue;
                ParseEntry(e);
                if (e.NeedsEngineSignal) { needsSignal = true; signalIni = e.IniPath; }
            }
            RecomputeConflicts();
            bool running = LiveBridge.IsGameRunning();
            if (running && needsSignal && !string.IsNullOrEmpty(signalIni)) {
                LiveBridge.TrySignalEvent();
                LiveBridge.WriteTriggerFile(Root, signalIni, "Keybinds", "*");
            }
            return new SaveOutcome {
                GameRunning = running,
                AppliedLive = running && needsSignal,
                Message = label + " reset to defaults (" + targets.Count + (targets.Count == 1 ? " shortcut" : " shortcuts") + ")."
            };
        }

        public ResolveOutcome AutoResolveConflicts() {
            var outcome = new ResolveOutcome();
            RecomputeConflicts();
            if (Conflicts.Count == 0) {
                outcome.Message = "No active shortcut conflicts to resolve.";
                return outcome;
            }

            var used = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach (var e in Entries)
                if (e.IsActive) used.Add(e.CanonicalKey);

            var pendingByIni = new Dictionary<string, List<IniEdit>>(StringComparer.OrdinalIgnoreCase);
            var touchedSignal = new List<KeybindEntry>();

            foreach (var conflict in Conflicts) {
                // Keep highest-priority (lowest Priority number; non-editable wins first)
                var ordered = conflict.Entries
                    .OrderBy(e => e.Editable ? 1 : 0)
                    .ThenBy(e => e.Priority)
                    .ThenBy(e => e.Id, StringComparer.OrdinalIgnoreCase)
                    .ToList();

                for (int i = 1; i < ordered.Count; i++) {
                    var victim = ordered[i];
                    if (!victim.Editable) continue;
                    if (victim.Format == KeybindFormat.Gamepad) {
                        string freePad = KeyMap.GamepadChoices.FirstOrDefault(g =>
                            !g.Equals("None", StringComparison.OrdinalIgnoreCase) && !used.Contains(KeyMap.NormalizeGamepad(g)));
                        if (freePad == null) continue;
                        string oldPad = victim.DisplayKey;
                        AddPending(pendingByIni, victim, freePad);
                        victim.RawValue = freePad;
                        ParseEntry(victim);
                        used.Add(victim.CanonicalKey);
                        outcome.ResolvedCount++;
                        outcome.Changes.Add(victim.ModDisplayName + " (" + victim.Label + ") " + oldPad + " → " + victim.DisplayKey);
                        outcome.ChangedEntries.Add(new KeybindChange {
                            EntryId = victim.Id, ModDisplayName = victim.ModDisplayName, Label = victim.Label,
                            OldDisplay = oldPad, NewDisplay = victim.DisplayKey
                        });
                        continue;
                    }

                    int chosenVk = 0;
                    bool shift = victim.RequiresShift;
                    foreach (int candVk in KeyMap.SafeAutoResolvePool) {
                        if (!victim.Takes(candVk)) continue;
                        string candCanon = KeyMap.BuildCanonicalKeyboard(candVk, false, shift, false, victim.IsTripleTap);
                        if (!used.Contains(candCanon)) {
                            chosenVk = candVk;
                            used.Add(candCanon);
                            break;
                        }
                    }
                    if (chosenVk == 0) continue;

                    string oldDisplay = victim.DisplayKey;
                    string formatted = KeyMap.FormatValueForIni(victim, chosenVk, false, shift, false);
                    if (victim.Format == KeybindFormat.SkillModYaml) {
                        WriteKeybindValue(victim, formatted);
                    } else {
                        AddPending(pendingByIni, victim, formatted);
                    }
                    victim.RawValue = formatted;
                    ParseEntry(victim);
                    if (victim.NeedsEngineSignal) touchedSignal.Add(victim);
                    outcome.ResolvedCount++;
                    outcome.Changes.Add(victim.ModDisplayName + " (" + victim.Label + ") " + oldDisplay + " → " + victim.DisplayKey);
                    outcome.ChangedEntries.Add(new KeybindChange {
                        EntryId = victim.Id, ModDisplayName = victim.ModDisplayName, Label = victim.Label,
                        OldDisplay = oldDisplay, NewDisplay = victim.DisplayKey
                    });
                }
            }

            foreach (var kv in pendingByIni)
                IniFile.WriteAtomic(Root, kv.Key, kv.Value);

            if (LiveBridge.IsGameRunning() && touchedSignal.Count > 0) {
                LiveBridge.TrySignalEvent();
                foreach (var e in touchedSignal)
                    LiveBridge.WriteTriggerFile(Root, e.IniPath, e.Section, e.Key);
            }

            RecomputeConflicts();
            outcome.RemainingConflicts = Conflicts.Count;
            if (outcome.ResolvedCount == 0) {
                outcome.Message = "Could not automatically resolve remaining conflicts (read-only bindings).";
            } else {
                outcome.Message = "Resolved " + outcome.ResolvedCount + " conflict" + (outcome.ResolvedCount == 1 ? "" : "s")
                    + ": " + string.Join("; ", outcome.Changes.ToArray()) + ".";
            }
            return outcome;
        }

        void WriteKeybindValue(KeybindEntry entry, string formatted) {
            if (entry.Format == KeybindFormat.SkillModYaml) {
                WriteSkillModYamlMenuKey(entry.IniPath, formatted);
            } else {
                IniFile.WriteAtomic(Root, entry.IniPath, new[] {
                    new IniEdit { Section = entry.Section, Key = entry.Key, Value = formatted }
                });
            }
        }

        static string ReadSkillModYamlMenuKey(string yamlPath) {
            if (string.IsNullOrEmpty(yamlPath) || !File.Exists(yamlPath)) return null;
            if ((File.GetAttributes(yamlPath) & FileAttributes.ReparsePoint) != 0) return null;
            try {
                System.Text.Encoding enc;
                string text = IniFile.DecodeBytes(File.ReadAllBytes(yamlPath), out enc);
                bool inGeneral = false;
                foreach (string rawLine in text.Split(new[] { "\r\n", "\n", "\r" }, StringSplitOptions.None)) {
                    if (rawLine.Length == 0) continue;
                    string trimmed = rawLine.Trim();
                    if (trimmed.Length == 0 || trimmed[0] == '#') continue;
                    if (!char.IsWhiteSpace(rawLine[0])) {
                        inGeneral = trimmed.StartsWith("general:", StringComparison.OrdinalIgnoreCase);
                        continue;
                    }
                    if (!inGeneral) continue;
                    if (trimmed.StartsWith("menu_key:", StringComparison.OrdinalIgnoreCase)) {
                        string rest = trimmed.Substring("menu_key:".Length).Trim();
                        int hash = rest.IndexOf('#');
                        if (hash >= 0) rest = rest.Substring(0, hash).Trim();
                        return rest.Trim('"', '\'');
                    }
                }
            } catch (IOException) { }
            catch (UnauthorizedAccessException) { }
            return null;
        }

        void WriteSkillModYamlMenuKey(string yamlPath, string newValue) {
            AtomicIo.EnsureInsideRoot(Root, yamlPath, "The SkillMod.yaml path leaves the game folder.");
            string fullTarget = Path.GetFullPath(yamlPath);
            string dir = Path.GetDirectoryName(fullTarget);
            if (File.Exists(fullTarget) && AtomicIo.IsLink(fullTarget))
                throw new IOException("SkillMod.yaml is a link. It was left alone.");

            string defaultYaml = Path.Combine(dir, "SkillMod.default.yaml");
            System.Text.Encoding enc = new System.Text.UTF8Encoding(false);
            string nl = "\r\n";
            string text;
            if (File.Exists(fullTarget)) {
                text = AtomicIo.DecodeBytes(File.ReadAllBytes(fullTarget), out enc);
                nl = text.IndexOf("\r\n", StringComparison.Ordinal) >= 0 ? "\r\n" : "\n";
            } else if (File.Exists(defaultYaml) && !AtomicIo.IsLink(defaultYaml)) {
                text = AtomicIo.DecodeBytes(File.ReadAllBytes(defaultYaml), out enc);
                nl = text.IndexOf("\r\n", StringComparison.Ordinal) >= 0 ? "\r\n" : "\n";
            } else {
                text = "general:" + nl + "  menu_key: " + newValue + nl;
            }

            List<string> ends;
            var lines = IniFile.SplitLines(text, out ends);

            bool inGeneral = false;
            int generalLine = -1;
            bool replaced = false;
            for (int i = 0; i < lines.Count; i++) {
                string raw = lines[i];
                string trimmed = raw.Trim();
                if (trimmed.Length == 0 || trimmed[0] == '#') continue;
                if (!char.IsWhiteSpace(raw[0])) {
                    inGeneral = trimmed.StartsWith("general:", StringComparison.OrdinalIgnoreCase);
                    if (inGeneral && generalLine < 0) generalLine = i;
                    continue;
                }
                if (inGeneral && trimmed.StartsWith("menu_key:", StringComparison.OrdinalIgnoreCase)) {
                    int colon = raw.IndexOf(':');
                    string prefix = raw.Substring(0, colon + 1);
                    string rest = raw.Substring(colon + 1);
                    int hash = rest.IndexOf('#');
                    string old = hash >= 0 ? rest.Substring(0, hash) : rest;
                    string lead = old.Substring(0, old.Length - old.TrimStart().Length), gap = old.Substring(old.TrimEnd().Length);
                    string tail = hash >= 0 ? ((gap.IndexOf('\t') >= 0 ? gap : "  ") + rest.Substring(hash)) : "";
                    lines[i] = prefix + (lead.IndexOf('\t') >= 0 ? lead : " ") + newValue + tail;  // tabs stay tabs
                    replaced = true;
                    break;
                }
            }
            if (!replaced) {
                if (generalLine >= 0) { lines.Insert(generalLine + 1, "  menu_key: " + newValue); ends.Insert(generalLine + 1, nl); }
                else { lines.Add("general:"); lines.Add("  menu_key: " + newValue); }
            }

            byte[] payload = AtomicIo.EncodeText(IniFile.JoinLines(lines, ends, nl), enc);
            AtomicIo.WriteBytesAtomic(Root, fullTarget, payload, "SkillMod.yaml is a link. It was left alone.");
        }

        static void AddPending(Dictionary<string, List<IniEdit>> map, KeybindEntry entry, string value) {
            List<IniEdit> list;
            if (!map.TryGetValue(entry.IniPath, out list)) {
                list = new List<IniEdit>();
                map[entry.IniPath] = list;
            }
            list.Add(new IniEdit { Section = entry.Section, Key = entry.Key, Value = value });
        }
    }
}
