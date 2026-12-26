using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;

namespace Shrine {
    // Nioh 3 armor whose place a converted outfit can take (tools/armor/gen_outfit_targets.py). Best first within a sex and slot.
    public sealed class OutfitTarget {
        public uint Model;
        public string Sex, Slot;
        public bool Holes;              // its colour texture has alpha, so cloth can have holes
        public int Size;                // of its colour texture
        public uint[] Textures;         // in the order the model's materials count them; 0 = unknown
        public bool[] Shared;           // other armor uses the texture too: never replaced
        public bool[] BothSexes;        // the same armor of the other sex uses it too

        static List<OutfitTarget> all;
        public static List<OutfitTarget> All {
            get {
                if (all != null) return all;
                using (var s = typeof(OutfitTarget).Assembly.GetManifestResourceStream("Shrine.outfit_targets.tsv"))
                    return all = s == null ? new List<OutfitTarget>() : Parse(new StreamReader(s).ReadToEnd());
            }
        }

        public static List<OutfitTarget> Parse(string text) {
            var r = new List<OutfitTarget>();
            foreach (string line in text.Replace("\r", "").Split('\n')) {
                string[] q = line.Split('\t');
                if (line.StartsWith("#") || q.Length < 6) continue;
                string[] t = q[5].Split(',');
                r.Add(new OutfitTarget { Model = Hex(q[0]), Sex = q[1], Slot = q[2], Holes = q[3] == "1", Size = int.Parse(q[4], CultureInfo.InvariantCulture), Textures = t.Select(x => Hex(x.TrimEnd('*', '+'))).ToArray(), Shared = t.Select(x => x.EndsWith("*")).ToArray(), BothSexes = t.Select(x => x.EndsWith("+")).ToArray() });
            }
            return r;
        }
        static uint Hex(string s) { return uint.Parse(s, NumberStyles.HexNumber, CultureInfo.InvariantCulture); }
    }
}
