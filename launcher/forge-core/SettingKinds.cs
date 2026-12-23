using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace Shrine {
    // A mod may ship its settings file a second time as "<name>.ini.default". Nobody changes that one, an update replaces it, and the game
    // does not read it: it holds the values the mod comes with. A comment line there says what a setting is, when its value does not:
    //   ; Type: number        directly above the key: number, switch or text
    //   [Hits]
    //   ; Type: number        directly below the [section]: every key of it that has no line of its own
    // Without such a line a shipped 0 or 1 is a switch and everything else what it looks like.
    internal sealed class ShippedIni {
        public const string Ending = ".default";
        readonly Dictionary<string, string> values = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase), types = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);

        // Null: the mod does not ship one.
        public static ShippedIni Of(string iniPath) {
            string path = iniPath + Ending;
            try {
                var file = new FileInfo(path);
                if (!file.Exists || AtomicIo.IsLink(path) || file.Length > 262144) return null;
                Encoding enc;
                return new ShippedIni(IniFile.DecodeBytes(File.ReadAllBytes(path), out enc));
            } catch (IOException) { return null; }
            catch (UnauthorizedAccessException) { return null; }
        }

        ShippedIni(string text) {
            foreach (var sec in IniFile.Parse(text)) foreach (var kv in sec.Value) values[sec.Key + "\n" + kv.Key] = kv.Value;
            string section = "", said = null;
            bool atHead = false;
            foreach (string raw in text.Split(new[] { "\r\n", "\n", "\r" }, StringSplitOptions.None)) {
                string line = raw.Trim(), type = TypeOf(line);
                int eq = line.IndexOf('=');
                if (type != null && atHead) types[section] = type;
                else if (line.StartsWith("[", StringComparison.Ordinal) && line.IndexOf(']') > 0) section = line.Substring(1, line.IndexOf(']') - 1).Trim();
                else if (said != null && eq > 0 && line[0] != ';' && line[0] != '#') types[section + "\n" + line.Substring(0, eq).Trim()] = said;
                said = atHead ? null : type;
                atHead = line.StartsWith("[", StringComparison.Ordinal);
            }
        }

        // "number", "switch" or "text" of a "; Type: ..." line, null for any other line.
        public static string TypeOf(string line) {
            if (line.Length == 0 || line[0] != ';' && line[0] != '#') return null;
            string note = line.Substring(1).Trim().ToLowerInvariant();
            if (!note.StartsWith("type:", StringComparison.Ordinal)) return null;
            note = note.Substring(5).Trim();
            return note == "number" || note == "switch" || note == "text" ? note : null;
        }

        public string Value(string section, string key) { string v; return values.TryGetValue(section + "\n" + key, out v) ? v : null; }
        public string Type(string section, string key) { string t; return types.TryGetValue(section + "\n" + key, out t) || types.TryGetValue(section, out t) ? t : null; }
    }

    // On/off or a number? The settings of an ini or yaml that nobody describes. "0" and "1" can be both, so the answer comes from the file the
    // mod ships beside its own, then from another value the setting is known to have had, and from the value it has now only when there is no other.
    internal static class SettingKinds {
        internal static bool IsSwitchWord(string value) {
            string v = (value ?? "").Trim().ToLowerInvariant();
            return v == "0" || v == "1" || v == "true" || v == "false" || v == "on" || v == "off" || v == "yes" || v == "no";
        }

        // A name like "MenuKey" means a hotkey, unless the mod says that the setting is a switch or a number.
        internal static bool IsHotkey(SettingItem item) { return SettingsStore.LooksLikeKeybindName(item.Key) && !SaysNoHotkey(item.ShippedType); }
        internal static bool SaysNoHotkey(string shippedType) { return shippedType == "switch" || shippedType == "number"; }

        // A value that shows what the setting is when the one it has now is 0, 1 or another word for on and off. Null: then it is on/off.
        // `inComment`: the value of the same key in a line that is commented out.
        internal static string Model(SettingItem item, string inComment, Dictionary<string, string> known) {
            double unused;
            if (!IsSwitchWord(item.Value) || item.ShippedType == "switch") return null;
            if (item.ShippedType == "text") return "";
            bool plain = IsSwitchWord(item.ShippedValue);
            if (item.ShippedType == "number") return !plain && SettingsStore.IsNumber(item.ShippedValue, out unused) ? item.ShippedValue : "2";  // any number that is no 0 or 1
            if (item.ShippedValue != null) return plain ? null : item.ShippedValue;
            if (!IsSwitchWord(item.DefaultValue)) return item.DefaultValue;
            if (SettingsStore.IsNumber(inComment, out unused) && !IsSwitchWord(inComment)) return inComment;
            return IniDefaultsCache.LookupOther(known, item.IniDisplay, SectionIn(item), KeyIn(item));
        }

        // Before a save: a setting whose remembered first value is 0 or 1 had, or gets, another one. Without this the next reading could not know.
        internal static void Remember(string root, SettingItem item, string newValue) {
            if (item.Kind != SettingKind.Number && item.Kind != SettingKind.Text && item.Kind != SettingKind.Toggle) return;
            if (item.ShippedValue != null || IsHotkey(item) || !IsSwitchWord(item.DefaultValue)) return;
            string other = new[] { item.Value, newValue }.FirstOrDefault(v => !IsSwitchWord(v));
            if (other != null) IniDefaultsCache.RecordOther(root, item.IniDisplay, SectionIn(item), KeyIn(item), other.Trim());
        }

        static string SectionIn(SettingItem item) { return string.IsNullOrEmpty(item.YamlPathKey) ? item.Section : ""; }
        static string KeyIn(SettingItem item) { return string.IsNullOrEmpty(item.YamlPathKey) ? item.Key : item.YamlPathKey; }
    }
}
