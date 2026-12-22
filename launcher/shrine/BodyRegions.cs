using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;

namespace Shrine {
    public enum BodyMode { Auto, Hide, Show }

    // Per-outfit body part overrides on top of the outfit mod's own BodyPartMask (Outfit card > Body sub-tab).
    //
    // hideMask bit N hides body mesh row N. Names come from the BodyPartMask author's body.png (numbered back view) and
    // from the shipped table itself: arm pieces only ever set bits 0-3, chest pieces 4-13, foot pieces 14-19 and leg
    // pieces 20-27 (left/right pairs always appear together, e.g. 0x00024000 = feet only, 0x0CC00000 = knees + groin).
    // Bits 7-9 (always set with chest pieces, not on the picture) and 28-31 (two rows in the whole table) are not
    // named: they are listed as "Other (bit N)" under Advanced instead of guessing.
    //
    // Pure logic only (no files): RdbSkins stores hide/show bits per outfit, BodyPartMasks.Apply calls Merge.
    public static class BodyRegions {
        public sealed class Region {
            public string Id;
            public string Name;
            public string Group;    // "Arms", "Torso", "Legs", "Advanced"
            public uint Bits;
            public bool Advanced { get { return Group == GroupAdvanced; } }
        }

        public const string GroupAdvanced = "Advanced";

        static Region R(string id, string name, string group, params int[] bits) {
            uint m = 0;
            foreach (int b in bits) m |= 1u << b;
            return new Region { Id = id, Name = name, Group = group, Bits = m };
        }

        // Head to toe. Left + right are one region (both sides always switch together in the game's own data).
        public static readonly Region[] All = BuildAll();

        static Region[] BuildAll() {
            var l = new List<Region> {
                R("neck", "Neck", "Torso", 4),
                R("chest", "Chest & upper back", "Torso", 5),
                R("waist", "Waist & lower back", "Torso", 6),
                R("upperarms", "Upper arms", "Arms", 10, 12),
                R("elbows", "Elbows", "Arms", 11, 13),
                R("wrists", "Wrists", "Arms", 1, 3),
                R("hands", "Hands", "Arms", 0, 2),
                R("hips", "Hips & groin", "Legs", 23, 27),
                R("upperthighs", "Upper thighs", "Legs", 20, 24),
                R("thighs", "Lower thighs", "Legs", 21, 25),
                R("knees", "Knees", "Legs", 22, 26),
                R("calves", "Calves", "Legs", 16, 19),
                R("shins", "Ankles & shins", "Legs", 15, 18),
                R("feet", "Feet", "Legs", 14, 17),
            };
            foreach (int b in new[] { 7, 8, 9, 28, 29, 30, 31 })
                l.Add(R("bit" + b.ToString(CultureInfo.InvariantCulture), "Other (bit " + b.ToString(CultureInfo.InvariantCulture) + ")", GroupAdvanced, b));
            return l.ToArray();
        }

        public static readonly string[] Groups = { "Torso", "Arms", "Legs", GroupAdvanced };

        public static Region Find(string id) {
            return All.FirstOrDefault(r => string.Equals(r.Id, id, StringComparison.OrdinalIgnoreCase));
        }

        // Final mask of one row: the mod's result, then the player's Hide bits on, then the player's Show bits off.
        // Hide and Show never overlap after Normalize, so the order between them does not matter.
        public static uint Merge(uint modMask, uint hide, uint show) {
            Normalize(ref hide, ref show);
            return (modMask | hide) & ~show;
        }

        // A bit can't be both: Show wins only if the caller set both (never happens through SetMode).
        public static void Normalize(ref uint hide, ref uint show) { hide &= ~show; }

        public static BodyMode ModeOf(Region r, uint hide, uint show) {
            Normalize(ref hide, ref show);
            if ((hide & r.Bits) == r.Bits) return BodyMode.Hide;
            if ((show & r.Bits) == r.Bits) return BodyMode.Show;
            return BodyMode.Auto;
        }

        public static void SetMode(Region r, BodyMode mode, ref uint hide, ref uint show) {
            hide &= ~r.Bits;
            show &= ~r.Bits;
            if (mode == BodyMode.Hide) hide |= r.Bits;
            else if (mode == BodyMode.Show) show |= r.Bits;
        }

        // What the outfit mod's own mask does to a region (union of its rules' HideRows / ShowRows).
        public static string ModAction(Region r, uint modHide, uint modShow) {
            uint h = modHide & r.Bits, s = modShow & r.Bits & ~modHide;
            if (h == r.Bits) return "Mod hides";
            if (s == r.Bits) return "Mod shows";
            if ((h | s) == 0) return "Game default";
            if (s == 0) return "Mod hides part";
            if (h == 0) return "Mod shows part";
            return "Mod mixes";
        }

        // "Hide: Hands, Feet; Show: Neck" (activity log / status line); "" when everything is Auto.
        public static string Describe(uint hide, uint show) {
            Normalize(ref hide, ref show);
            var hs = All.Where(r => ModeOf(r, hide, show) == BodyMode.Hide).Select(r => r.Name).ToArray();
            var ss = All.Where(r => ModeOf(r, hide, show) == BodyMode.Show).Select(r => r.Name).ToArray();
            var parts = new List<string>();
            if (hs.Length > 0) parts.Add("Hide: " + string.Join(", ", hs));
            if (ss.Length > 0) parts.Add("Show: " + string.Join(", ", ss));
            return string.Join("; ", parts.ToArray());
        }
    }
}
