using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;

namespace Shrine {
    // One mesh a Nioh 1 or Nioh 2 mod draws: a vertex and an index buffer with the pictures bound to it (ps-t0, ps-t1 ...).
    public sealed class Nioh2Draw {
        public string Name;
        public string Words = "";   // what the mod calls it: section, resource and file
        public string Ini;
        public string Vb, Ib;        // full paths
        public int Stride;
        public bool Index32;
        public int First, Count = -1, Base;   // Count -1: all of it
        public Dictionary<int, string> Textures = new Dictionary<int, string>();
    }

    // A Nioh 1 or Nioh 2 mod as 3DMigoto reads it (both games use the same mod loader and the same buffers): .ini files that swap meshes and pictures. Nothing in it is ever run.
    // A folder or .ini called DISABLED... is switched off, as in 3DMigoto.
    public sealed class Nioh2Mod {
        public const int MaxFiles = 20000, MaxInis = 2000, MaxDraws = 2000;
        const long MaxIniBytes = 1 << 20;
        const int MaxDepth = 8;

        public readonly List<Nioh2Draw> Draws = new List<Nioh2Draw>();
        public readonly List<string> Missing = new List<string>();   // files the .ini wants that are not in the download
        public readonly List<string> Notes = new List<string>();
        public OutfitGame Game;

        sealed class Section { public string Name, Dir; public List<KeyValuePair<string, string>> Lines = new List<KeyValuePair<string, string>>(); }
        sealed class Ini { public string Path; public List<Section> Sections = new List<Section>(); public Dictionary<string, Section> ByName = new Dictionary<string, Section>(StringComparer.OrdinalIgnoreCase); }

        string root;
        Dictionary<string, string> files;   // path below the root, lower case with '/', to the real path
        readonly Dictionary<string, Section> all = new Dictionary<string, Section>(StringComparer.OrdinalIgnoreCase);
        readonly Dictionary<string, double> vars = new Dictionary<string, double>(StringComparer.OrdinalIgnoreCase);

        // Only the names are looked at: a mesh swap .ini comes with .vb and .ib files.
        public static bool LooksLike(IEnumerable<string> names) {
            bool ini = false, vb = false, ib = false;
            foreach (string n in names) {
                if (n.EndsWith(".ini", StringComparison.OrdinalIgnoreCase)) ini = true;
                else if (n.EndsWith(".vb", StringComparison.OrdinalIgnoreCase)) vb = true;
                else if (n.EndsWith(".ib", StringComparison.OrdinalIgnoreCase)) ib = true;
            }
            return ini && vb && ib;
        }

        // 3DMigoto mods exist for many games. Those for Nioh 2 run its command list or belong to one of its player shaders.
        static readonly string[] Marks = { "CommandListN2General", "c88c9263607f8622", "91ea5a0a0fc326fa", "2a34dafe51a2e514", "73278b6e442d3c47" };
        public static bool ForNioh2(string iniText) { return Marks.Any(m => iniText.IndexOf(m, StringComparison.OrdinalIgnoreCase) >= 0); }

        public static bool IsOff(string rel) {
            return rel.Split('/', '\\').Any(p => p.StartsWith("DISABLED", StringComparison.OrdinalIgnoreCase));
        }

        public static Nioh2Mod Read(string dir) {
            var m = new Nioh2Mod { root = Path.GetFullPath(dir).TrimEnd(Path.DirectorySeparatorChar) };
            m.files = new Dictionary<string, string>(StringComparer.Ordinal);
            foreach (string f in Directory.EnumerateFiles(m.root, "*", SearchOption.AllDirectories)) {
                if (AtomicIo.IsLink(f)) continue;
                if (m.files.Count >= MaxFiles) throw new IOException("Too many files in this mod.");
                m.files[m.Rel(f)] = f;
            }
            var inis = new List<Ini>();
            var texts = new List<string>();
            foreach (var f in m.files.Where(x => x.Key.EndsWith(".ini", StringComparison.Ordinal)).OrderBy(x => x.Key, StringComparer.Ordinal)) {
                if (IsOff(f.Key) || new FileInfo(f.Value).Length > MaxIniBytes) continue;
                if (inis.Count >= MaxInis) throw new IOException("Too many .ini files in this mod.");
                string text = File.ReadAllText(f.Value);
                texts.Add(text);
                inis.Add(Parse(f.Value, text, f.Key.Contains("/") ? f.Key.Substring(0, f.Key.LastIndexOf('/')) : ""));
            }
            m.Game = OutfitOrigin.OfIni(string.Join("\n", texts.ToArray()));
            if (m.Game != OutfitGame.Nioh1 && m.Game != OutfitGame.Nioh2) throw new NotNioh2Exception();
            foreach (var i in inis)
                foreach (var s in i.Sections) if (!m.all.ContainsKey(s.Name)) m.all[s.Name] = s;
            foreach (var i in inis)
                foreach (var s in i.Sections.Where(x => x.Name.Equals("Constants", StringComparison.OrdinalIgnoreCase))) m.ReadConstants(s);
            foreach (var i in inis)
                foreach (var g in i.Sections.Where(x => x.Name.StartsWith("TextureOverride", StringComparison.OrdinalIgnoreCase))
                                            .GroupBy(x => Get(x, "hash") == null ? x.Name : Get(x, "hash") + "|" + Get(x, "match_first_index"), StringComparer.OrdinalIgnoreCase)) m.RunAll(i, g.ToList());
            m.DropRepeats();
            m.BindSwapped(inis);
            return m;
        }

        string Rel(string full) { return full.Substring(root.Length + 1).Replace('\\', '/').ToLowerInvariant(); }

        static Ini Parse(string path, string text, string dir) {
            var ini = new Ini { Path = path };
            Section cur = null;
            foreach (string raw in text.Replace("\r", "").Split('\n')) {
                string line = raw.Trim().TrimStart('\uFEFF');
                if (line.Length == 0 || line[0] == ';') continue;
                if (line[0] == '[') {
                    int end = line.IndexOf(']');
                    if (end < 2) { cur = null; continue; }
                    cur = new Section { Name = line.Substring(1, end - 1).Trim(), Dir = dir };
                    ini.Sections.Add(cur);
                    if (!ini.ByName.ContainsKey(cur.Name)) ini.ByName[cur.Name] = cur;
                    continue;
                }
                if (cur == null) continue;
                string low = line.ToLowerInvariant();
                if (low.StartsWith("if ") || low.StartsWith("if(") || low.StartsWith("elif ") || low.StartsWith("else if ")) {
                    bool first = low.StartsWith("if");
                    int cut = first ? 2 : low.StartsWith("elif") ? 4 : 7;
                    cur.Lines.Add(new KeyValuePair<string, string>(first ? "if" : "elif", line.Substring(cut).Trim()));
                    continue;
                }
                if (low == "else" || low == "endif") { cur.Lines.Add(new KeyValuePair<string, string>(low, "")); continue; }
                int eq = line.IndexOf('=');
                if (eq > 0) cur.Lines.Add(new KeyValuePair<string, string>(line.Substring(0, eq).Trim().ToLowerInvariant(), line.Substring(eq + 1).Trim()));
            }
            return ini;
        }

        void ReadConstants(Section s) {
            foreach (var l in s.Lines) {
                int d = l.Key.LastIndexOf('$');
                double v;
                if (d >= 0 && double.TryParse(l.Value, NumberStyles.Float, CultureInfo.InvariantCulture, out v)) vars[l.Key.Substring(d)] = v;
            }
        }

        // ---- running a section ----
        sealed class State {
            public string Vb, Ib, Section = "";
            public Dictionary<int, string> Tex = new Dictionary<int, string>();
            public bool Skip, Drew, Late;      // Late: pictures were named after the last draw line
        }

        // Sections with one hash all run for the same draw call of the game. The lines work one after the other, so a picture named after
        // a draw line is for the next mesh, and the last one's is there when the game draws again and the first section runs.
        void RunAll(Ini ini, List<Section> sections) {
            var st = new State();
            for (int round = 0; round < 2; round++) {
                int before = Draws.Count;
                foreach (var s in sections) { st.Vb = st.Ib = null; st.Section = s.Name; st.Skip = st.Drew = false; Run(ini, s, st, 0); }
                if (round > 0 || !st.Late) return;
                Draws.RemoveRange(before, Draws.Count - before);
            }
        }

        void Run(Ini ini, Section s, State st, int depth) {
            var ifs = new Stack<int>();   // 0 = looking for the true branch, 1 = in it, 2 = it is behind us
            foreach (var l in s.Lines) {
                if (l.Key == "if") { ifs.Push(ifs.Any(x => x != 1) ? 2 : True(l.Value) ? 1 : 0); continue; }
                if (l.Key == "elif" || l.Key == "else") {
                    if (ifs.Count == 0) continue;
                    int was = ifs.Pop();
                    ifs.Push(was != 0 ? 2 : l.Key == "else" || True(l.Value) ? 1 : 0);
                    continue;
                }
                if (l.Key == "endif") { if (ifs.Count > 0) ifs.Pop(); continue; }
                if (ifs.Any(x => x != 1)) continue;
                switch (l.Key) {
                    case "handling": st.Skip = l.Value.Equals("skip", StringComparison.OrdinalIgnoreCase); break;
                    case "vb0": st.Vb = Ref(l.Value); break;
                    case "ib": st.Ib = Ref(l.Value); break;
                    case "drawindexed": Draw(ini, st, l.Value); break;
                    case "run":
                        Section sub;
                        if (depth < MaxDepth && l.Value.StartsWith("CommandList", StringComparison.OrdinalIgnoreCase) && Find(ini, l.Value, out sub)) Run(ini, sub, st, depth + 1);
                        break;
                    default:
                        int slot;
                        if (l.Key.StartsWith("ps-t") && int.TryParse(l.Key.Substring(4), out slot)) {
                            st.Tex[slot] = Ref(l.Value);
                            st.Late = true;
                        }
                        break;
                }
            }
            // no draw line at all: the game's own draw call with the mod's buffers
            if (depth == 0 && !st.Drew && !st.Skip && st.Vb != null && st.Ib != null) Draw(ini, st, "auto");
        }

        static string Ref(string v) {
            string[] w = v.Split(new[] { ' ', '\t' }, StringSplitOptions.RemoveEmptyEntries);
            string r = w.Length == 0 ? "" : w[w.Length - 1];
            return r.Equals("null", StringComparison.OrdinalIgnoreCase) ? null : r;
        }

        // Resource names are the .ini's own first; other files of the mod may share theirs.
        bool Find(Ini ini, string name, out Section s) { return ini.ByName.TryGetValue(name, out s) || all.TryGetValue(name, out s); }

        void Draw(Ini ini, State st, string how) {
            st.Drew = true; st.Late = false;
            if (st.Vb == null || st.Ib == null) return;
            if (Draws.Count >= MaxDraws) throw new IOException("Too many meshes in this mod.");
            Section vb, ib;
            if (!Find(ini, st.Vb, out vb) || !Find(ini, st.Ib, out ib)) { Add(Missing, st.Vb + " (named in " + Path.GetFileName(ini.Path) + ")"); return; }
            var d = new Nioh2Draw { Ini = Path.GetFileName(ini.Path), Vb = FileOf(vb), Ib = FileOf(ib) };
            string f = Get(ib, "format") ?? "";
            d.Index32 = f.IndexOf("R32", StringComparison.OrdinalIgnoreCase) >= 0;
            int stride;
            if (!int.TryParse(Get(vb, "stride") ?? "", out stride) || stride < 12 || stride > 256) return;
            d.Stride = stride;
            var n = how.Split(',').Select(x => { int v; return int.TryParse(x.Trim(), out v) ? v : int.MinValue; }).ToArray();
            if (n.Length == 3 && n.All(x => x != int.MinValue)) { d.Count = Math.Max(0, n[0]); d.First = Math.Max(0, n[1]); d.Base = n[2]; }
            foreach (var t in st.Tex.ToList()) Bind(ini, d, t.Key, t.Value);
            if (d.Vb == null || d.Ib == null) return;
            d.Name = Path.GetFileNameWithoutExtension(d.Vb);
            d.Words = d.Name + " " + vb.Name + " " + st.Section;
            Draws.Add(d);
        }

        void Bind(Ini ini, Nioh2Draw d, int slot, string res) {
            Section s;
            if (res == null || !Find(ini, res, out s)) { d.Textures.Remove(slot); return; }
            string p = FileOf(s);
            if (p == null) d.Textures.Remove(slot); else d.Textures[slot] = p;
        }

        string FileOf(Section s) {
            string f = Get(s, "filename");
            if (f == null) return null;
            string rel = Join(s.Dir, f), full;
            if (rel != null && files.TryGetValue(rel, out full)) return full;
            Add(Missing, f.Replace('/', '\\'));
            return null;
        }

        static string Get(Section s, string key) { foreach (var l in s.Lines) if (l.Key == key) return l.Value; return null; }
        static void Add(List<string> l, string s) { if (l.Count < 200 && !l.Contains(s, StringComparer.OrdinalIgnoreCase)) l.Add(s); }

        // "..\x" inside the mod is fine; what leaves it is part of another mod.
        internal static string Join(string dir, string file) {
            var parts = new List<string>(dir.Split(new[] { '/' }, StringSplitOptions.RemoveEmptyEntries));
            foreach (string p in file.Trim().Trim('"').Replace('\\', '/').Split('/')) {
                if (p.Length == 0 || p == ".") continue;
                if (p == "..") { if (parts.Count == 0) return null; parts.RemoveAt(parts.Count - 1); continue; }
                parts.Add(p);
            }
            return string.Join("/", parts.ToArray()).ToLowerInvariant();
        }

        // The same mesh is often drawn for several shaders or armors.
        void DropRepeats() {
            var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            Draws.RemoveAll(d => !seen.Add(d.Vb + "|" + d.Ib + "|" + d.First + "|" + d.Count + "|" + d.Base));
        }

        // ---- pictures swapped by themselves ----
        // Some mods name no pictures for a mesh. They swap pictures of the game ("this = ..."), and only the game knows which mesh shows
        // them. What the pictures are and whose they are is then told by their names.
        sealed class Swapped { public string File; public int Slot; public HashSet<string> Place; }

        static readonly KeyValuePair<int, string[]>[] Kinds = {      // ps-t number of the same picture in the mods that do name it
            Kind(4, "normal", "nrm", "bump"), Kind(2, "occlusion", "occ", "ambient"), Kind(1, "shine", "specular", "spec", "reflect", "metal", "rough", "gloss"),
            Kind(0, "diffuse", "diff", "albedo", "colour", "color", "basecolor") };
        static readonly KeyValuePair<string, string[]>[] Places = {
            Place("face", "face", "head"), Place("eyes", "eye", "lash", "brow"), Place("mouth", "mouth", "teeth", "tongue"), Place("hair", "hair", "ponytail", "tails"),
            Place("hands", "hand", "glove", "arm", "gauntlet"), Place("feet", "boot", "foot", "feet", "shoe", "heel", "greave"), Place("legs", "leg", "pant", "skirt", "trouser", "waist"),
            Place("body", "body", "torso", "chest", "cuirass", "shirt", "jacket", "dress") };
        static KeyValuePair<int, string[]> Kind(int slot, params string[] words) { return new KeyValuePair<int, string[]>(slot, words); }
        static KeyValuePair<string, string[]> Place(string name, params string[] words) { return new KeyValuePair<string, string[]>(name, words); }

        // -1: the name does not say what the picture is.
        internal static int KindOf(string name) {
            string n = name.ToLowerInvariant();
            foreach (var k in Kinds) if (k.Value.Any(n.Contains)) return k.Key;
            return -1;
        }
        internal static HashSet<string> PlaceOf(string words) {
            string n = System.Text.RegularExpressions.Regex.Replace(words.ToLowerInvariant(), "textureoverride|resource|headgear|headband|handling", " ").Replace("armor", " ").Replace("armour", " ");
            return new HashSet<string>(Places.Where(p => p.Value.Any(n.Contains)).Select(p => p.Key));
        }

        void BindSwapped(List<Ini> inis) {
            var bare = Draws.Where(d => d.Textures.Count == 0).ToList();
            if (bare.Count == 0) return;
            var l = new List<Swapped>();
            foreach (var i in inis)
                foreach (var s in i.Sections.Where(x => x.Name.StartsWith("TextureOverride", StringComparison.OrdinalIgnoreCase))) {
                    string v = Get(s, "this"), f;
                    Section r;
                    if (v == null || !Find(i, Ref(v) ?? "", out r) || (f = FileOf(r)) == null) continue;
                    string file = Path.GetFileNameWithoutExtension(f);
                    int slot = new[] { file, r.Name, s.Name }.Select(KindOf).FirstOrDefault(k => k >= 0);
                    if (new[] { file, r.Name, s.Name }.All(n => KindOf(n) < 0)) { Add(Notes, Path.GetFileName(f) + " (its name does not say what it is)"); continue; }
                    l.Add(new Swapped { File = f, Slot = slot, Place = PlaceOf(file + " " + r.Name + " " + s.Name) });
                }
            foreach (var d in bare) {
                var at = PlaceOf(d.Name);
                if (at.Count == 0) at = PlaceOf(d.Words);
                foreach (var kind in l.GroupBy(x => x.Slot)) {
                    // the one of this place, else the one that names no place, else the only one there is; between several nothing is guessed
                    foreach (var some in new[] { kind.Where(x => x.Place.Overlaps(at)), kind.Where(x => x.Place.Count == 0), kind }) {
                        var files1 = some.Select(x => x.File).Distinct(StringComparer.OrdinalIgnoreCase).ToList();
                        if (files1.Count == 1) d.Textures[kind.Key] = files1[0];
                        if (files1.Count > 0) break;
                    }
                }
            }
        }

        // ---- conditions: "$a == 1 && $b != 2". What it cannot read counts as true. ----
        bool True(string e) {
            foreach (string or in e.Trim().Split(new[] { "||" }, StringSplitOptions.None)) {
                if (or.Split(new[] { "&&" }, StringSplitOptions.None).All(One)) return true;
            }
            return false;
        }
        bool One(string t) {
            t = t.Trim(' ', '\t', '(', ')');
            foreach (string op in new[] { "==", "!=", ">=", "<=", ">", "<" }) {
                int i = t.IndexOf(op, StringComparison.Ordinal);
                if (i < 0) continue;
                double a, b;
                if (!Value(t.Substring(0, i), out a) || !Value(t.Substring(i + op.Length), out b)) return true;
                return op == "==" ? a == b : op == "!=" ? a != b : op == ">=" ? a >= b : op == "<=" ? a <= b : op == ">" ? a > b : a < b;
            }
            bool not = t.StartsWith("!");
            double v;
            return !Value(not ? t.Substring(1) : t, out v) || (v != 0) != not;
        }
        bool Value(string s, out double v) {
            s = s.Trim(' ', '\t', '(', ')');
            if (s.StartsWith("$")) { if (!vars.TryGetValue(s, out v)) v = 0; return true; }
            return double.TryParse(s, NumberStyles.Float, CultureInfo.InvariantCulture, out v);
        }
    }

    public sealed class NotNioh2Exception : IOException {
        public NotNioh2Exception() : base("This mesh mod is not for Nioh 1 or Nioh 2.") { }
    }
}
