using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;

namespace Shrine {
    public sealed class SharedOutfit {
        public string Name = "";                      // as the mod calls itself, never what the player calls it
        public uint Print;                            // RdbSkins.Fingerprint: the same files, whatever the folder is called
        public int Slots;                             // OutfitCode.Slots, a bit each
        public int Sex;                               // 1 = male, 2 = female armor, 3 = both, 0 = not known
        public List<uint> Choices = new List<uint>(); // OutfitCode.ChoiceMark of every chosen option
        public uint Hide, Show;                       // the player's body parts (BodyRegions)
    }

    // The outfits that are on, as a code to share: which ones, what they show on, their options and body parts, and "show on any armor". No file, no folder, no path and no
    // name the player gave. CODES ARE OUT THERE: another order or size in Walk, or another Prime, makes old ones unreadable. Then Version goes up and Walk still reads the old.
    public sealed class OutfitCode {
        public const int Most = 60, NameMax = 40, ChoicesMax = 31;
        static readonly string[] Prime = { "Outfit", "Armor", "Kimono", "Female Outfit", "Male Armor", "Hair", "Dress", "Costume", "Bikini", "Robe", "Set", "Black", "White", "Red" };
        public static ShareKind Kind { get { return ShareCode.Kind("OU", 1, Prime); } }
        public static readonly string[] Slots = { "head", "chest", "arms", "legs", "feet" };
        static readonly string[] SlotEnds = { "_CAP", "_CHEST", "_ARM", "_LEG", "_FOOT" };

        public int AnyArmor;                          // "Show outfits on any armor": 0 = not known, 1 = off, 2 = on
        public List<SharedOutfit> Outfits = new List<SharedOutfit>();  // the one turned on last is last: it wins on the same armor

        internal bool Walk(ShareCoder c) {
            AnyArmor = c.Num(1, AnyArmor, 2, 0, 0);
            int n = c.Num(2, Outfits.Count, 6, 0, 0);
            if (c.Bad || AnyArmor > 2 || n < 1 || n > Most) return false;
            if (c.Reading) Outfits = Enumerable.Range(0, n).Select(i => new SharedOutfit()).ToList();
            foreach (var o in Outfits) {
                c.Text(ref o.Name, NameMax + 1);
                if (c.Bad || o.Name != CleanName(o.Name)) return false;
                o.Print = c.Word(64, o.Print >> 16, 0, 0) << 16 | c.Word(65, o.Print & 0xFFFF, 0, 1);
                o.Slots = c.Num(3, o.Slots, 5, 0, 0);
                o.Sex = c.Num(4, o.Sex, 2, 0, 0);
                int choices = c.Num(5, o.Choices.Count, 5, 0, 0);
                if (c.Bad) return false;
                for (int i = 0; i < choices; i++) {
                    uint mark = c.Word(66, c.Reading ? 0 : o.Choices[i], 0, 2);
                    if (c.Reading) o.Choices.Add(mark);
                }
                if (c.Num(6, (o.Hide | o.Show) != 0 ? 1 : 0, 1, 0, 0) != 0) {
                    o.Hide = c.Word(67, o.Hide >> 16, 0, 3) << 16 | c.Word(68, o.Hide & 0xFFFF, 0, 3);
                    o.Show = c.Word(69, o.Show >> 16, 0, 4) << 16 | c.Word(70, o.Show & 0xFFFF, 0, 4);
                    if ((o.Hide & o.Show) != 0 || ((o.Hide | o.Show) & ~BodyBits) != 0 || (o.Hide | o.Show) == 0) return false;
                }
                if (c.Bad) return false;
            }
            return Outfits.Select(o => o.Print).Distinct().Count() == n;
        }
        static uint BodyBits { get { return BodyRegions.All.Aggregate(0u, (all, r) => all | r.Bits); } }

        // Plain signs only, without what a path is made of.
        public static string CleanName(string name) {
            var made = new StringBuilder();
            foreach (char c in name ?? "") {
                char d = c <= ' ' || c > '~' || c == '\\' || c == '/' || c == ':' ? ' ' : c;
                if (d == ' ' && (made.Length == 0 || made[made.Length - 1] == ' ')) continue;
                made.Append(d);
            }
            string s = made.ToString().Trim();
            return s.Length == 0 ? "Outfit" : s.Length > NameMax ? s.Substring(0, NameMax).Trim() : s;
        }

        // 16 bits for "this option of this feature"; an empty option: none of them.
        public static uint ChoiceMark(string directory, string option) {
            byte[] b = Encoding.UTF8.GetBytes((directory ?? "").ToLowerInvariant() + "\n" + (option ?? "").ToLowerInvariant());
            uint c = ShareCode.Crc(b, 0, b.Length);
            return (c ^ c >> 16) & 0xFFFF;
        }

        // Which slots of the armor it replaces, and whose.
        static void WhereShown(SkinRecord rec, SharedOutfit o) {
            foreach (var hit in ArmorIndex.Replaced(rec.AssetHashes)) {
                if (hit.Row == null || hit.Row.Name == null) continue;
                for (int i = 0; i < SlotEnds.Length; i++) if (hit.Row.Name.EndsWith(SlotEnds[i], StringComparison.Ordinal)) o.Slots |= 1 << i;
                if (hit.Row.Sex == "M") o.Sex |= 1; else if (hit.Row.Sex == "F") o.Sex |= 2;
            }
        }
        public static string SlotText(SharedOutfit o) {
            string slots = string.Join(", ", Slots.Where((s, i) => (o.Slots >> i & 1) != 0).ToArray());
            string sex = o.Sex == 1 ? "male" : o.Sex == 2 ? "female" : "";
            return slots.Length == 0 ? "" : " (" + slots + (sex.Length > 0 ? "; " + sex : "") + ")";
        }

        internal static SharedOutfit Of(string root, SkinRecord rec) {
            var o = new SharedOutfit { Name = CleanName(rec.DisplayName), Print = RdbSkins.Fingerprint(root, rec), Hide = rec.BodyHide & BodyBits, Show = rec.BodyShow & BodyBits };
            WhereShown(rec, o);
            o.Choices = rec.Features.Where(f => f.Options.Count > 0).Select(f => ChoiceMark(f.Directory, f.Choice)).ToList();
            return o;
        }

        public static OutfitCode Now(string root, int anyArmor) {
            var code = new OutfitCode { AnyArmor = anyArmor };
            foreach (var rec in RdbSkins.BakeOrder(RdbSkins.ReadAll(root).Where(s => s.Enabled))) {
                var o = Of(root, rec);
                code.Outfits.RemoveAll(x => x.Print == o.Print);  // two copies of one mod: the later one is what the game shows
                code.Outfits.Add(o);
            }
            return code;
        }

        // The code; null: too long, and `why` says so in one line. Nothing is ever left out of a code without a word.
        public string Write(out string why) {
            why = null;
            if (Outfits.Count == 0) { why = "No outfit is on. Turn on what you want to share."; return null; }
            if (Outfits.Count > Most) { why = "Too many outfits for a code: " + Outfits.Count + " are on, " + Most + " fit."; return null; }
            var many = Outfits.FirstOrDefault(o => o.Choices.Count > ChoicesMax);
            if (many != null) { why = many.Name + " has too many options for a code."; return null; }
            string code = ShareCode.Write(Kind, Walk);
            if (code == null) why = "These outfits are too long for a code. Turn some off and copy again.";
            return code;
        }

        public const string NoFiles = "no outfit files";
        // The code with words around it for a chat. Names only, and plainly: we do not hand out outfits. A name made from a file's loses what kind of file it was.
        public string Message(string code) {
            bool one = Outfits.Count == 1;
            return ShareCode.Message(Kind, code, Outfits.Select(o => System.Text.RegularExpressions.Regex.Replace(o.Name, @"\.(zip|rar|7z|tar|gz|g1m|g1t|ktid|rdb|rdx|dll|asi|exe|json|ini)\b", "", System.Text.RegularExpressions.RegexOptions.IgnoreCase)), "outfit setup",
                "This only says which outfit" + (one ? "" : "s") + " and which settings. There are " + NoFiles + " in it: you need the outfit" + (one ? "" : "s") + " installed already.");
        }

        public static OutfitCode Read(string text, out string why) {
            var code = new OutfitCode();
            var r = ShareCode.Parse(Kind, text, code.Walk);
            why = r == ShareCode.Read.Ok ? null : ShareCode.Say(Kind, r, text);
            return why == null ? code : null;
        }
    }

    // A pasted code beside the outfits of this PC.
    public sealed class OutfitMatch {
        public sealed class Line {
            public SharedOutfit Shared;
            public SkinRecord Mine;       // null: not installed
            public bool Other;            // same name, other files: another version of the mod
            public List<string> Choices;  // for each feature of mine; null: as it is
            public int Unknown;           // options of the code this version does not have
        }
        public List<Line> Lines = new List<Line>();
        public IEnumerable<Line> Here { get { return Lines.Where(l => l.Mine != null); } }
        public IEnumerable<Line> Missing { get { return Lines.Where(l => l.Mine == null); } }

        public OutfitMatch(string root, OutfitCode code) {
            var mine = RdbSkins.ReadAll(root).Where(s => s.Kind != OutfitOrigin.KeptKind).OrderByDescending(s => s.Enabled).Select(s => new { Rec = s, Print = RdbSkins.Fingerprint(root, s) }).ToList();
            var prints = new HashSet<uint>(code.Outfits.Select(o => o.Print));
            var taken = new HashSet<string>();
            foreach (var o in code.Outfits) {
                var line = new Line { Shared = o };
                var hit = mine.FirstOrDefault(m => m.Print == o.Print && !taken.Contains(m.Rec.Slug));
                if (hit == null) {
                    hit = mine.FirstOrDefault(m => !prints.Contains(m.Print) && !taken.Contains(m.Rec.Slug) && OutfitCode.CleanName(m.Rec.DisplayName).Equals(o.Name, StringComparison.OrdinalIgnoreCase));
                    line.Other = hit != null;
                }
                if (hit != null) {
                    taken.Add(hit.Rec.Slug);
                    line.Mine = hit.Rec;
                    Choose(line);
                }
                Lines.Add(line);
            }
        }

        static void Choose(Line line) {
            var left = line.Shared.Choices.ToList();
            line.Choices = new List<string>();
            foreach (var f in line.Mine.Features) {
                var options = f.Options.Concat(f.Optional ? new[] { "" } : new string[0]);
                string found = options.FirstOrDefault(o => left.Contains(OutfitCode.ChoiceMark(f.Directory, o)));
                if (found != null) left.Remove(OutfitCode.ChoiceMark(f.Directory, found));
                line.Choices.Add(found);
            }
            line.Unknown = left.Count;
        }

        // What each outfit becomes. `others`: turn off what is not in the code.
        public List<OutfitState> Wanted(string root, bool others) {
            var want = new List<OutfitState>();
            foreach (var l in Here) want.Add(new OutfitState { Slug = l.Mine.Slug, Enabled = true, EnabledAt = -1, Hide = l.Shared.Hide, Show = l.Shared.Show, Choices = l.Choices });
            if (others)
                foreach (var s in RdbSkins.ReadAll(root).Where(s => s.Enabled && want.All(w => w.Slug != s.Slug))) { var off = OutfitState.Of(s); off.Enabled = false; want.Add(off); }
            return want;
        }
    }
}
