using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;

namespace Shrine {
    // One [Hotkey] block of a mod's manifest.ini: a shortcut the mod reads from its own ini. What it may say, and when it counts, is as in
    // mod/shared/n3manifest.h, which the mod menu's Hotkeys page reads it with: a block the game leaves out is left out here too.
    public sealed class ManifestHotkey {
        public enum Kinds { Key, Pad, PadMask }
        public Kinds Kind;
        public string Label, Section, Key, Default, Pad, Help;
        public string[] Shift;         // Section, Key; null = never with Shift
        public readonly List<string[]> When = new List<string[]>();

        public const int Most = 32;    // in one manifest
        const int MaxLabel = 48, MaxName = 64, MaxDefault = 32, MaxHelp = 200, MaxPlace = 96, MaxWhen = 4;

        // null: the block has a mistake.
        internal static ManifestHotkey Of(Dictionary<string, string> said) {
            Func<string, string> of = name => { string v; return said.TryGetValue(name, out v) ? v : ""; };
            Func<string, int, bool> fits = (v, most) => v.Length > 0 && Encoding.UTF8.GetByteCount(v) <= most;
            var h = new ManifestHotkey { Label = of("Label"), Section = of("Section"), Key = of("Key"), Default = of("Default"), Pad = of("Pad"), Help = of("Help") };
            switch (of("Kind").ToLowerInvariant()) {
                case "": case "key": h.Kind = Kinds.Key; break;
                case "pad": h.Kind = Kinds.Pad; break;
                case "padmask": h.Kind = Kinds.PadMask; break;
                default: return null;
            }
            if (!fits(h.Label, MaxLabel) || h.Default.Length > MaxDefault || Encoding.UTF8.GetByteCount(h.Help) > MaxHelp) return null;
            if (h.Kind == Kinds.Pad ? !fits(h.Pad, MaxLabel) : !fits(h.Section, MaxName) || !fits(h.Key, MaxName)) return null;
            if (of("Shift").Length > 0 && (h.Shift = Place(of("Shift"))) == null) return null;
            if (of("When").Length > 0) h.When.AddRange(of("When").Split(',').Select(w => Place(w.Trim())));
            return h.When.Count > MaxWhen || h.When.Contains(null) ? null : h;
        }

        // "Section.Key"
        static string[] Place(string text) {
            int dot = text.IndexOf('.');
            return dot <= 0 || dot + 1 == text.Length || Encoding.UTF8.GetByteCount(text) > MaxPlace ? null : new[] { text.Substring(0, dot), text.Substring(dot + 1) };
        }
    }

    // The shortcuts an installed mod declares.
    public sealed class ModShortcuts {
        public string Name;        // Name= in its manifest
        public string Title;       // what the Hotkeys page in the game calls it: Tab=, or its name
        public string IniPath;     // where it reads its settings; the file may not be there yet
        public bool AlwaysOn;      // a tool or a helper: no switch in Mod Forge
        public List<ManifestHotkey> Keys;
    }
}
