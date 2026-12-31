using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;

namespace Shrine {
    // The colours every colour row offers: Type=color of a mod's manifest.ini, and the controller display's pressed colour. What is between
    // the marks is written by tools/gen_colors.py from mod/common/color_calc.h. How to add a colour: mod/common/COLORS.md.
    public static class ForgeColors {
        public const string Own = "My own colour";
        public const int None = -1;  // Swatch: no colour of its own to show; else 0xRRGGBB
        static readonly string[] Parts = { "Hue", "Saturation", "Brightness" };

        // <colors>
        static readonly string[] Names = { "Red", "Orange", "Gold", "Green", "Cyan", "Blue", "Purple", "Pink", "White", "My own colour", "RGB" };
        static readonly int[] Shown = { 0xFF0000, 0xFF6A00, 0xFFC619, 0x26FF26, 0x19ECFF, 0x1966FF, 0xA526FF, 0xFF4CB4, 0xFFFFFF, None, None };
        static readonly Dictionary<string, int> Press = new Dictionary<string, int> {  // the controller display's own shades
            { "White", 0xFFFFFF }, { "Red", 0xFF3B3B }, { "Orange", 0xFF9A2E }, { "Yellow", 0xFFE74A }, { "Green", 0x4CE86A }, { "Cyan", 0x3FE0F0 }, { "Blue", 0x4C8CFF }, { "Purple", 0xA960FF }, { "Pink", 0xFF6EC7 }
        };
        static readonly string[,] Sliders = {  // help, at first, up to, step
            { "0 red, 60 yellow, 120 green, 180 cyan, 240 blue, 300 pink.", "200", "355", "5" },
            { "0 white, 100 the full colour.", "80", "100", "5" },
            { "100 = as bright as usual, 0 = black.", "100", "100", "5" },
        };
        // </colors>

        // The sliders of a colour are saved as <this>Hue, <this>Saturation, <this>Brightness (ColorKeyStem in color_calc.h).
        static string Stem(string key) { return key == "Preset" || key == "Color" ? "" : key; }

        // ColorPack and ColorRgb of color_calc.h.
        public static int Rgb(int hue, int saturation, int brightness) {
            int h = (hue % 360 + 360) % 360, s = Math.Max(0, Math.Min(100, saturation)), v = Math.Max(0, Math.Min(100, brightness));
            int lo = 255 - (255 * s + 50) / 100, f = h % 60, up = lo + ((255 - lo) * f + 30) / 60, down = lo + ((255 - lo) * (60 - f) + 30) / 60;
            int[] c = h < 60 ? new[] { 255, up, lo } : h < 120 ? new[] { down, 255, lo } : h < 180 ? new[] { lo, 255, up } : h < 240 ? new[] { lo, down, 255 } : h < 300 ? new[] { up, lo, 255 } : new[] { 255, lo, down };
            return (c[0] * v + 50) / 100 << 16 | (c[1] * v + 50) / 100 << 8 | (c[2] * v + 50) / 100;
        }

        // A [Row] of a manifest: a colour becomes its list and the three sliders under it.
        internal static IEnumerable<Dictionary<string, string>> Rows(Dictionary<string, string> row) {
            string type, key, front, hue;
            if (!row.TryGetValue("Type", out type) || !type.Equals("color", StringComparison.OrdinalIgnoreCase)) { yield return row; yield break; }
            var pick = new Dictionary<string, string>(row, StringComparer.OrdinalIgnoreCase);
            pick["Type"] = "list";
            pick["Items"] = (row.TryGetValue("Items", out front) && front != "" ? front : "The mod's own") + "," + string.Join(",", Names);
            yield return pick;
            if (!row.TryGetValue("Key", out key)) yield break;
            for (int i = 0; i < 3; i++) {
                var part = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
                part["Type"] = "slider"; part["Label"] = Parts[i]; part["Key"] = Stem(key) + Parts[i]; part["Help"] = Sliders[i, 0];
                part["Default"] = i == 0 && row.TryGetValue("Hue", out hue) && hue != "" ? hue : Sliders[i, 1];
                part["Min"] = "0"; part["Max"] = Sliders[i, 2]; part["Step"] = Sliders[i, 3];
                if (row.ContainsKey("Section")) part["Section"] = row["Section"];
                yield return part;
            }
        }

        // Ties the three sliders of every colour on a page to it.
        internal static void Link(IList<SettingItem> items) {
            foreach (var pick in items) {
                if (pick.Kind != SettingKind.Choice || !pick.Choices.Any(c => c.Label == Own || c.Raw == Own)) continue;
                var parts = Parts.Select(p => items.FirstOrDefault(i => i.IniPath == pick.IniPath && string.Equals(i.Section, pick.Section, StringComparison.OrdinalIgnoreCase)
                    && string.Equals(i.Key, Stem(pick.Key) + p, StringComparison.OrdinalIgnoreCase))).ToArray();
                if (parts.Contains(null)) continue;
                pick.ColorParts = parts;
                foreach (var part in parts) part.ColorOf = pick;
            }
            foreach (var all in items.Where(i => i.SetsAll && i.ColorParts != null)) {
                all.ColorSets = items.Where(i => i != all && i.ColorParts != null && i.IniPath == all.IniPath).ToArray();
                foreach (var one in all.ColorSets) one.ColorAll = all;
            }
        }

        // What else changes with a setting (Together in n3manifest.h): the row for all colours of a mod goes into each of them, and one of them
        // that is changed puts that row back to its first choice.
        internal static List<KeyValuePair<SettingItem, string>> With(SettingItem item, string value) {
            var more = new List<KeyValuePair<SettingItem, string>>();
            var pick = item.ColorOf ?? item;
            if (pick.ColorAll != null && pick.ColorAll.IsModified) more.Add(new KeyValuePair<SettingItem, string>(pick.ColorAll, pick.ColorAll.DefaultValue));
            int now;
            if (pick.ColorSets == null || !int.TryParse(item == pick ? value : pick.Value, NumberStyles.None, CultureInfo.InvariantCulture, out now) || now == 0) return more;
            foreach (var one in pick.ColorSets) {
                more.Add(new KeyValuePair<SettingItem, string>(one, (now < Front(pick) ? 0 : Front(one) + now - Front(pick)).ToString(CultureInfo.InvariantCulture)));
                if (now == Front(pick) + Array.IndexOf(Names, Own))
                    for (int i = 0; i < 3; i++) more.Add(new KeyValuePair<SettingItem, string>(one.ColorParts[i], pick.ColorParts[i] == item ? value : pick.ColorParts[i].Value));
            }
            return more;
        }

        static int Front(SettingItem pick) { return pick.Choices.FindIndex(c => c.Label == Own) - Array.IndexOf(Names, Own); }  // how many choices of its own a mod has

        static int Number(SettingItem item) {
            double n;
            if (!double.TryParse(item.Value, NumberStyles.Float, CultureInfo.InvariantCulture, out n)) double.TryParse(item.DefaultValue, NumberStyles.Float, CultureInfo.InvariantCulture, out n);
            return (int)Math.Max(-1000, Math.Min(1000, n));
        }

        internal static bool IsOwn(SettingItem pick) {
            var now = pick.Choices.FirstOrDefault(c => string.Equals(c.Raw, (pick.Value ?? "").Trim(), StringComparison.OrdinalIgnoreCase));
            return now != null && (now.Label == Own || now.Raw == Own);
        }

        internal static int Swatch(SettingItem pick) {
            if (pick.ColorParts == null) return None;
            string value = (pick.Value ?? "").Trim();
            int own = pick.Choices.FindIndex(c => c.Label == Own || c.Raw == Own), at = pick.Choices.FindIndex(c => string.Equals(c.Raw, value, StringComparison.OrdinalIgnoreCase)), found;
            bool named = pick.Choices[own].Raw == Own;  // saved by name, not by number (the controller display)
            if (at < 0) {
                string hex = value.TrimStart('#');
                return named && hex.Length == 6 && int.TryParse(hex, NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture, out found) ? found : None;
            }
            if (at == own) return Rgb(Number(pick.ColorParts[0]), Number(pick.ColorParts[1]), Number(pick.ColorParts[2]));
            string name = named ? pick.Choices[at].Raw : pick.Choices[at].Label;
            if (named && Press.TryGetValue(name, out found)) return found;
            int i = Array.IndexOf(Names, name);
            return i >= 0 && (named || at >= own - Array.IndexOf(Names, Own)) ? Shown[i] : None;
        }
    }
}
