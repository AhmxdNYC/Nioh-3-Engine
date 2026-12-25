using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading.Tasks;
using System.Web.Script.Serialization;

namespace Shrine {
    // Turns a Nioh 1 or Nioh 2 outfit mod into a Nioh 3 one, on the player's PC and out of his own copy of Nioh 3: the mod's meshes get the bones
    // of a Nioh 3 armor and take its place, their pictures are combined into that armor's textures. The result is an ordinary
    // loose-file outfit, imported like any other.
    public sealed class Nioh2Convert {
        const uint BodyF = 0x4BA258DF, BodyM = 0xAB9F87B8;
        const double StiffShare = 0.15, NoLoss = 0.02, SomeLoss = 0.1, NearlyBest = 5;
        public const string Label = "experimental";
        public static string NameOf(OutfitGame g) { return g == OutfitGame.Nioh1 ? "Nioh 1" : "Nioh 2"; }
        static string Warning(OutfitGame g) { return "EXPERIMENTAL: converted from a " + NameOf(g) + " mod. It may look wrong or crash the game; turn it off then."; }
        static string Permission(OutfitGame g) { return "Ask the author of the " + NameOf(g) + " mod before you share the converted outfit."; }

        public sealed class Piece {
            public string Slot, Name;               // "ARM", "gloves"
            public OutfitTarget Target;
            public List<string> Meshes = new List<string>();
            public List<string> Stiff = new List<string>();
            public List<string> Swings = new List<string>();      // hang on chains of the armor that were moved to them
            public uint Hide, Show;
            public int Points, Triangles, Bones, Sets;
            public double Moved;                    // share of the weights that hang on another bone than planned
            public bool NewBones;                   // its meshes list bones the armor's did not
            public bool BothSexes;                  // the same armor of the other sex shows the new pictures too
        }
        public sealed class Report {
            public string Name, Folder, Sex;
            public OutfitGame Game = OutfitGame.Nioh2;
            public float Size = 1;                                 // how much bigger the outfit was made
            public bool Refit;                                     // made for another body and moved to fit Nioh 3's
            public List<string> Faces = new List<string>();        // face, eyes, mouth: they stay the player's
            public List<Piece> Pieces = new List<Piece>();
            public List<string> LeftOut = new List<string>();      // meshes that are not in the result, and why
            public List<string> Missing = new List<string>();      // pictures the download does not have
            public List<string> Plain = new List<string>();        // meshes that got a plain colour

            public string Text() {
                var b = new StringBuilder(Warning(Game) + " Wear: ");
                b.Append(string.Join("; ", Pieces.Select(p => ArmorIndex.Summary(new[] { p.Target.Model }).Replace("Replaces: ", "").Replace("Replaces ", "") + " (" + p.Name + ")").ToArray())).Append(".");
                if (Size != 1) b.Append(" Made " + Math.Round(Math.Abs(Size - 1) * 100).ToString(CultureInfo.InvariantCulture) + " % " + (Size > 1 ? "bigger" : "smaller") + " to fit the body of Nioh 3.");
                if (Faces.Count > 0) b.Append(" The face of the mod is not converted; your character keeps their own.");
                var stiff = Pieces.SelectMany(p => p.Stiff.Select(s => s + " (" + p.Name + ")")).ToList();
                var swings = Pieces.SelectMany(p => p.Swings.Select(s => s + " (" + p.Name + ")")).ToList();
                if (swings.Count > 0) b.Append(" Swings on moved parts of the armor: " + Few(swings) + ".");
                if (stiff.Count > 0) b.Append(" Will not swing by itself: " + Few(stiff) + ".");
                if (Plain.Count > 0) b.Append(" Uses " + NameOf(Game) + "'s own pictures, so it got a plain colour: " + Few(Plain) + ".");
                if (LeftOut.Count > 0) b.Append(" Left out: " + Few(LeftOut) + ".");
                if (Missing.Count > 0) b.Append(" Not in this download (another mod may have it): " + Few(Missing) + ".");
                var both = Pieces.Where(p => p.BothSexes).Select(p => p.Name).ToList();
                if (both.Count > 0) b.Append(" While it is on, the same armor on a " + (Sex == "F" ? "male" : "female") + " character shows wrong pictures (" + string.Join(", ", both.ToArray()) + "): the game uses one set of pictures for both.");
                return b.Append(" " + Permission(Game)).ToString();
            }
            static string Few(List<string> l) { return string.Join(", ", l.Take(6).ToArray()) + (l.Count > 6 ? " (+" + (l.Count - 6) + " more)" : ""); }
        }

        static readonly Dictionary<string, string> Names = new Dictionary<string, string> { { "ARM", "gloves" }, { "FOOT", "boots" }, { "CHEST", "top" }, { "LEG", "legs" }, { "CAP", "head" } };

        sealed class Part { public Nioh2Draw Draw; public OutfitMesh Mesh; public string Slot; public bool Hair; public double Alpha = 1; public bool Holes, Face; }

        readonly GamePackage game;
        readonly List<OutfitTarget> targets;
        readonly Dictionary<string, Picture> pictures = new Dictionary<string, Picture>(StringComparer.OrdinalIgnoreCase);
        OutfitMesh body;
        List<OutfitMesh> bodyMeshes;
        G1mFile bodyFile;
        Report report;
        bool ownBones;
        internal static bool Swinging = true;     // off: the same armor, but no chain is moved (to compare the two in the game)

        Nioh2Convert(GamePackage game, List<OutfitTarget> targets) { this.game = game; this.targets = targets; }

        // `ownBones`: never adds bones to the lists of a Nioh 3 armor's meshes, even where the outfit then moves less exactly.
        // `taken`: armor other outfits already use; another one is chosen when there is any.
        public static Report Run(string root, string modDir, string name, string outDir, Func<uint, bool> taken, bool ownBones = false) {
            var mod = Nioh2Mod.Read(modDir);
            if (mod.Draws.Count == 0)
                throw new IOException(mod.Missing.Count > 0 ? "This " + NameOf(mod.Game) + " mod is not complete. Not in the download: " + string.Join(", ", mod.Missing.Take(6).ToArray()) + "."
                                                            : "This " + NameOf(mod.Game) + " mod has no meshes to convert (it only changes pictures or hides parts).");
            var all = OutfitTarget.All;
            var game = new GamePackage(root, all.SelectMany(t => t.Textures.Concat(new[] { t.Model })).Concat(new[] { BodyF, BodyM }));
            return new Nioh2Convert(game, all) { ownBones = ownBones }.Go(mod, name, outDir, taken ?? (x => false));
        }

        Report Go(Nioh2Mod mod, string name, string outDir, Func<uint, bool> taken) {
            var rep = report = new Report { Name = name, Folder = outDir, Game = mod.Game };
            rep.Missing.AddRange(mod.Missing.Select(f => Path.GetFileName(f.Replace('\\', '/'))));
            var parts = new List<Part>();
            foreach (var d in mod.Draws) {
                try { parts.Add(new Part { Draw = d, Mesh = Nioh2Mesh.Read(d) }); }
                catch (IOException e) { rep.LeftOut.Add(d.Name + " (" + e.Message.TrimEnd('.') + ")"); }
            }
            FindFaces(parts);
            rep.Faces.AddRange(parts.Where(p => p.Face).Select(p => p.Draw.Name));
            PickBody(parts, rep);
            parts.RemoveAll(p => p.Face);
            if (rep.Size != 1) foreach (var p in parts) p.Mesh.Scale(rep.Size);
            var near = new OutfitWeights(body, null, b => b);
            foreach (var p in parts) {
                p.Hair = p.Draw.Textures.ContainsKey(3) && !p.Draw.Textures.ContainsKey(1) && !p.Draw.Textures.ContainsKey(4);
                p.Slot = SlotOf(p.Mesh, p.Hair, near.MedianToBody(p.Mesh));
                if (p.Slot == null) rep.LeftOut.Add(p.Draw.Name + " (a weapon)");
                else if (!p.Draw.Textures.ContainsKey(0)) {
                    if (p.Slot == "CAP") { p.Hair = true; rep.Plain.Add(p.Draw.Name); }
                    else { rep.LeftOut.Add(p.Draw.Name + " (without its pictures)"); p.Slot = null; }
                } else if (!CheckPictures(p, rep)) p.Slot = null;
            }
            parts.RemoveAll(p => p.Slot == null);
            if ((rep.Size != 1 || rep.Game == OutfitGame.Nioh1) && OutfitFit.Knows(bodyMeshes)) {      // Nioh 2's body is Nioh 3's
                var clothes = parts.Where(p => p.Slot != "CAP").ToList();
                var fit = new OutfitFit(bodyMeshes, clothes.Select(p => p.Mesh).ToList());
                foreach (var p in clothes) fit.Apply(p.Mesh);
                rep.Refit = true;
            }
            OneCopy(parts);
            string files = Path.Combine(outDir, "common");
            Directory.CreateDirectory(files);
            foreach (string slot in new[] { "CAP", "CHEST", "ARM", "LEG", "FOOT" }) {
                var mine = parts.Where(p => p.Slot == slot).ToList();
                if (mine.Count > 0) Build(slot, mine, rep, files, taken);
            }
            if (rep.Pieces.Count == 0) throw new IOException("Nothing in this " + NameOf(rep.Game) + " mod could be converted. Left out: " + string.Join(", ", rep.LeftOut.Take(6).ToArray())
                + (rep.Missing.Count > 0 ? ". Not in the download: " + string.Join(", ", rep.Missing.Take(6).ToArray()) : "") + ".");
            WriteMasks(rep, files);
            var man = new Dictionary<string, object> { { "mod_name", name + " (from " + NameOf(rep.Game) + ", " + Label + ")" }, { "description", Warning(rep.Game) + " " + Permission(rep.Game) }, { "common_files_dir", "common" } };
            File.WriteAllText(Path.Combine(outDir, "nioh3modmanifest.json"), new JavaScriptSerializer().Serialize(man), new UTF8Encoding(false));
            return rep;
        }

        // Hats, hair and hairpins sit on the head; the rest is told apart by where its middle is. Weapons lie at the origin.
        internal static string SlotOf(OutfitMesh m, bool hair, float toBody) {
            float[] c = m.Center();
            if (hair || c[1] >= 157 || m.MaxY >= 172) return "CAP";
            if (m.MaxY < 12 && toBody > 3) return null;
            if (c[1] < 45) return "FOOT";
            if (Math.Abs(c[0]) > 33 || Enumerable.Range(0, m.Count).Count(i => Math.Abs(m.P[i * 3]) > 33) > 0.8 * m.Count) return "ARM";   // one hand, or both in one mesh
            return c[1] < 108 ? "LEG" : "CHEST";
        }

        // A face is a small mesh with a great many bones; eyes and teeth lie within it, in front. A choker goes round the back.
        const float FaceSize = 32;
        const int FaceBones = 40;      // locks of hair and caps have up to 24
        static void FindFaces(List<Part> parts) { foreach (var p in FacesOf(parts.Select(x => x.Mesh).ToList())) parts[p].Face = true; }
        internal static List<int> FacesOf(IList<OutfitMesh> l) {
            var box = l.Select(m => m.Box()).ToList();
            var face = Enumerable.Range(0, l.Count).Where(i => l[i].BonesUsed() >= FaceBones && l[i].Center()[1] > 120 && Math.Abs(l[i].Center()[0]) < 3
                && Enumerable.Range(0, 3).All(k => box[i][1][k] - box[i][0][k] < FaceSize)).ToList();
            return Enumerable.Range(0, l.Count).Where(i => face.Contains(i) || face.Any(f => Enumerable.Range(0, 3).All(k => box[i][0][k] > box[f][0][k] - 1 && box[i][1][k] < box[f][1][k] + 1)
                && box[i][0][2] > (box[f][0][2] + box[f][1][2]) / 2)).ToList();
        }

        // Characters of other games are not all as tall as Nioh 3's. The size at which the clothes lie closest to the body is taken, but only
        // when it is clearly better than the mod's own and enough of the body is there to tell.
        const float SizeFrom = 0.8f, SizeTo = 1.25f, SizeStep = 0.01f, SizeLeast = 0.03f, SizeSpan = 60;
        const float FarMost = 12;
        const double SizeGain = 0.75;
        internal static float SizeOf(IList<OutfitMesh> meshes, OutfitWeights near, float headFrom) {
            var l = meshes.Where(m => m.Skinned && m.MaxY < headFrom).ToList();     // Nioh 3's body model has no head to compare with
            if (l.Count == 0 || l.Max(m => m.MaxY) - l.Min(m => m.MinY) < SizeSpan) return 1;
            Func<float, double> off = s => {
                double sum = 0;
                foreach (var m in l) {
                    int step = Math.Max(1, m.Count / 300);
                    var d = new List<float>();
                    for (int i = 0; i < m.Count; i += step) d.Add(near.ToBody(m.P[i * 3] * s, m.P[i * 3 + 1] * s, m.P[i * 3 + 2] * s, FarMost));
                    d.Sort();
                    sum += d[d.Count / 2];
                }
                return sum / l.Count;
            };
            double own = off(1), best = own; float size = 1;
            for (int k = 0; k <= (int)Math.Round((SizeTo - SizeFrom) / SizeStep); k++) {
                float s = SizeFrom + k * SizeStep;
                double x = off(s);
                if (x < best) { best = x; size = s; }
            }
            return best < SizeGain * own && Math.Abs(size - 1) >= SizeLeast ? size : 1;
        }

        void PickBody(List<Part> parts, Report rep) {
            double best = double.MaxValue;
            foreach (uint h in new[] { BodyF, BodyM }) {
                if (!game.Has(h)) continue;
                var g = G1mFile.Read(game.Read(h));
                var ms = Enumerable.Range(0, g.MeshCount).Select(g.Mesh).ToList();
                var all = Merge(ms.Where(x => x != null));
                var near = new OutfitWeights(all, null, b => b);
                // how well what lies on the skin fits this body; women's outfits are the rule, so men need a clear lead
                var body3 = parts.Where(p => !p.Face).Select(p => p.Mesh).ToList();
                float size = SizeOf(body3, near, Math.Min(all.MaxY + 2, parts.Where(p => p.Face).Select(p => (p.Mesh.MinY + p.Mesh.MaxY) / 2).DefaultIfEmpty(float.MaxValue).Min()));
                var d = body3.Where(m => m.Skinned).Select(m => near.MedianToBody(m, size)).Where(x => x < 6).ToList();
                double fit = (d.Count == 0 ? 1 : d.Average()) * (h == BodyF ? 0.85 : 1);
                if (body != null && fit >= best) continue;
                best = fit; body = all; bodyMeshes = ms; bodyFile = g; rep.Size = size; rep.Sex = h == BodyF ? "F" : "M";
            }
            if (body == null) throw new IOException("Nioh 3's body model was not found in this game version.");
        }

        static OutfitMesh Merge(IEnumerable<OutfitMesh> list) {
            var l = list.ToList();
            var m = new OutfitMesh { Count = l.Sum(x => x.Count) };
            m.P = l.SelectMany(x => x.P).ToArray(); m.N = l.SelectMany(x => x.N).ToArray(); m.T = l.SelectMany(x => x.T).ToArray(); m.UV = l.SelectMany(x => x.UV).ToArray();
            m.Bone = l.SelectMany(x => x.Bone).ToArray(); m.Weight = l.SelectMany(x => x.Weight).ToArray();
            var tri = new List<int>(); int at = 0;
            foreach (var x in l) { foreach (int t in x.Tri) tri.Add(t + at); at += x.Count; }
            m.Tri = tri.ToArray(); m.Measure();
            return m;
        }

        // ---- pictures ----
        Picture Pic(string file) {
            Picture p;
            if (pictures.TryGetValue(file, out p)) return p;
            if (pictures.Count >= 6) pictures.Clear();     // up to 64 MB each
            return pictures[file] = DdsFile.Read(file, 2048);
        }

        // A mesh without its colour is left out; another picture that cannot be read is told by name (Of). The colour's alpha means holes only when most of the mesh is not transparent.
        bool CheckPictures(Part p, Report rep) {
            foreach (int k in p.Draw.Textures.Keys.Where(k => k > 5).ToList()) p.Draw.Textures.Remove(k);
            try { Pic(p.Draw.Textures[0]); }
            catch (IOException e) { rep.LeftOut.Add(p.Draw.Name + " (" + e.Message + ")"); return false; }
            var c = Pic(p.Draw.Textures[0]);
            long sum = 0; int open = 0, step = Math.Max(3, p.Mesh.Tri.Length / 9000 * 3), n = 0;
            for (int t = 0; t + 2 < p.Mesh.Tri.Length; t += step, n++) {
                float u = 0, v = 0;
                for (int k = 0; k < 3; k++) { u += p.Mesh.UV[p.Mesh.Tri[t + k] * 2] / 3; v += p.Mesh.UV[p.Mesh.Tri[t + k] * 2 + 1] / 3; }
                int x = (int)((u - Math.Floor(u)) * c.W) % c.W, y = (int)((v - Math.Floor(v)) * c.H) % c.H, a = c.Px[(y * c.W + x) * 4 + 3];
                sum += a; if (a < 128) open++;
            }
            p.Alpha = sum / 255.0 / Math.Max(1, n);
            p.Holes = p.Hair || p.Alpha >= 0.3 && open > 0.01 * n;
            return true;
        }

        // Mods carry the same picture under several names; one place in the atlas is enough for it.
        static void OneCopy(List<Part> parts) {
            var first = new Dictionary<string, string>();
            var same = new Dictionary<string, string>();
            foreach (string f in parts.SelectMany(p => p.Draw.Textures.Values).Distinct()) {
                string key = RdbSkins.Sha256File(f), o;
                if (!first.TryGetValue(key, out o)) first[key] = o = f;
                same[f] = o;
            }
            foreach (var p in parts) foreach (int k in p.Draw.Textures.Keys.ToList()) p.Draw.Textures[k] = same[p.Draw.Textures[k]];
        }

        // ---- one piece ----
        sealed class Choice { public OutfitTarget Target; public G1mFile File; public OutfitMesh Armor; public double Cost; }

        void Build(string slot, List<Part> parts, Report rep, string files, Func<uint, bool> taken) {
            bool holes = parts.Any(p => p.Holes);
            // long hair looks for a hat with chains long enough for it; what a skirt or a sleeve needs is told by LooseFit
            var locks = slot != "CAP" ? new List<OutfitSwing.Strand>() : OutfitSwing.Find(parts.Select(p => p.Mesh), p => OutfitWeights.ToHead(p[0], p[1], p[2]), 1.5f, 2);
            var fit = new List<Choice>();
            int at = 0, sets = parts.Select(p => string.Join("|", p.Draw.Textures.OrderBy(x => x.Key).Select(x => x.Value).ToArray())).Distinct().Count();
            foreach (var t in targets.Where(x => x.Slot == slot && x.Sex == rep.Sex)) {
                at++;
                if (!game.Has(t.Model)) continue;
                G1mFile g;
                try { g = G1mFile.Read(game.Read(t.Model)); } catch (IOException) { continue; }
                if (Like(g, t) < 0) continue;
                var armor = Merge(Enumerable.Range(0, g.MeshCount).Select(g.Mesh).Where(x => x != null));
                var w = new OutfitWeights(body, armor, b => b);
                double loose = parts.Sum(p => (double)w.LooseFit(p.Mesh) * p.Mesh.Count) / parts.Sum(p => p.Mesh.Count);
                if (locks.Count > 0) loose = Math.Min(loose, 40.0 * Lacks(g, locks) / locks.Count);
                double cost = loose + 0.1 * at + (t.Size < 2048 ? Math.Min(6, sets) : 0) + (holes && !t.Holes ? 12 : 0) + (taken(t.Model) ? 1000 : 0) + (Used(g, t).Any(x => t.BothSexes[x.Index]) ? 3 : 0);
                fit.Add(new Choice { Target = t, File = g, Armor = armor, Cost = cost });
            }
            string why = "no Nioh 3 armor fits";
            // an armor whose own bone lists do comes first; bones are added to one where none does (hair may then only follow the head)
            fit = fit.OrderBy(x => x.Cost).ToList();
            var tries = fit.Take(ownBones ? 10 : 4).Where(c => ownBones || c.Cost < fit[0].Cost + NearlyBest).Select(c => Tuple.Create(c, ownBones ? slot == "CAP" ? 1 : SomeLoss : NoLoss)).ToList();
            if (!ownBones) tries.AddRange(fit.Take(4).Select(c => Tuple.Create(c, -1.0)));
            foreach (var t in tries) {
                try { rep.Pieces.Add(Fill(slot, parts, t.Item1, files, t.Item2)); return; }
                catch (IOException e) { why = e.Message.TrimEnd('.'); }
            }
            rep.LeftOut.Add(Names[slot] + " (" + why + ")");
        }

        // The mesh whose material is used: the biggest with all the pictures needed. -1: none.
        static int Like(G1mFile g, OutfitTarget t) {
            int best = -1;
            foreach (int i in g.Places()) {
                var m = g.Materials[g.MaterialOf(i)];
                if (!new[] { 1, 2, 3 }.All(k => m.Any(x => x.Type == k && x.Index < t.Textures.Length && !t.Shared[x.Index] && t.Textures[x.Index] != 0))) continue;
                if (m.First(x => x.Type == 2).Sub != 59) continue;
                if (best < 0 || g.Points(i) > g.Points(best)) best = i;
            }
            return best;
        }

        static int Links(OutfitSwing.Strand s) { return Math.Max(4, (int)(s.Length / 14)); }
        // How many strands would find no chain of the armor's own bone lists that is long enough.
        static int Lacks(G1mFile g, List<OutfitSwing.Strand> strands) {
            var lists = g.Places().Select(g.BonesOf).ToList();
            var have = g.Chains.Where(c => lists.Any(l => c.Bones.All(l.Contains))).Select(c => c.Bones.Length).OrderByDescending(n => n).ToList();
            return strands.OrderByDescending(Links).Where((s, i) => i >= have.Count || have[i] < Links(s)).Count();
        }

        sealed class Hanging { public Part Part; public OutfitMesh To; public double Stiff; }

        // What hangs free and has no moving bones beside it gets chains the armor has to spare: they are moved to where the hair or cloth is.
        void Swing(string slot, G1mFile g, List<Hanging> stiff, List<OutfitMesh> done, OutfitWeights w, Func<int, int> known, bool keepLists) {
            if (!Swinging || stiff.Count == 0) return;
            var busy = new HashSet<int>(done.SelectMany(m => m.Bone.Where((b, i) => m.Weight[i] > 0)));
            var lists = g.Places().Select(g.BonesOf).ToList();
            var free = g.Chains.Where(c => c.Bones.Length >= 4 && !c.Bones.Any(busy.Contains) && (!keepLists || lists.Any(l => c.Bones.All(l.Contains)))).OrderByDescending(c => c.Bones.Length).ToList();
            if (free.Count == 0) return;
            bool head = slot == "CAP";
            Func<float[], float> off = p => head ? OutfitWeights.ToHead(p[0], p[1], p[2]) : w.Outside(p);
            foreach (var s in OutfitSwing.Find(stiff.Select(x => x.Part.Mesh), off, head ? 1.5f : 5, free.Count)) {
                var from = s.Line[0];
                // of chains with enough links the one that hangs nearest already: the armor's makers meant it for such a place
                int links = Math.Min(free[0].Bones.Length, Links(s));
                var c = free.Where(x => x.Bones.Length >= links).OrderBy(x => OutfitSwing.Far(g.BonePos(x.Bones[0]), from)).First();
                g.MoveChain(c, OutfitSwing.Points(s.Line, c.Bones.Length), head ? known(OutfitWeights.Head) : known(w.BodyBone(from)));
                free.Remove(c);
                foreach (var row in s.Rows) { var x = stiff.First(y => y.Part.Mesh == row.Mesh); x.Stiff = Math.Max(0, x.Stiff - OutfitSwing.Hang(row, x.To, c.Bones, c.Root)); }
                if (free.Count == 0) break;
            }
        }

        // The pictures of the armor that are replaced.
        static IEnumerable<G1mFile.TexUse> Used(G1mFile g, OutfitTarget t) {
            return g.Materials[g.MaterialOf(Like(g, t))].Where(x => x.Type != 24 && x.Index < t.Textures.Length && !t.Shared[x.Index] && t.Textures[x.Index] != 0);
        }

        // `loss`: how much of the weights may move to other bones to keep the armor's bone lists; below 0 = the lists are made new.
        Piece Fill(string slot, List<Part> parts, Choice c, string files, double loss) {
            var piece = new Piece { Slot = slot, Name = Names[slot], Target = c.Target };
            var g = G1mFile.Read(game.Read(c.Target.Model));      // fresh for every try: chains are moved in it
            Func<int, int> known = b => { while (b >= 0 && !g.HasBone(b)) b = bodyFile.ParentBone(b); return b >= 0 ? b : 2; };
            var w = new OutfitWeights(body, c.Armor, known);
            var atlas = new OutfitAtlas();
            var done = new List<OutfitMesh>();
            var stiff = new List<Hanging>();
            foreach (var p in parts) {
                var r = w.Apply(p.Mesh, slot == "CAP");
                r.Mesh.UV = (float[])r.Mesh.UV.Clone();      // another try must start from the mod's own
                atlas.Add(r.Mesh, p.Draw.Textures, p.Hair);
                done.Add(r.Mesh);
                piece.Meshes.Add(p.Draw.Name);
                if (r.Stiff > StiffShare && (p.Hair || p.Mesh.Skinned)) stiff.Add(new Hanging { Part = p, To = r.Mesh, Stiff = r.Stiff });
            }
            Swing(slot, g, stiff, done, w, known, loss >= 0);
            piece.Swings = stiff.Where(x => x.Stiff <= StiffShare).Select(x => x.Part.Draw.Name).ToList();
            piece.Stiff = stiff.Where(x => x.Stiff > StiffShare).Select(x => x.Part.Draw.Name).ToList();
            Cover(piece, done);
            Lift(piece, done);
            atlas.Lay();
            int like = Like(g, c.Target);
            piece.BothSexes = Used(g, c.Target).Any(x => c.Target.BothSexes[x.Index]);
            IList<OutfitMesh> split;
            byte[] model;
            if (loss >= 0) {
                var places = g.Places();
                var fit = OutfitWeights.FitTo(Merge(done), places.Select(g.BonesOf).ToList(), g.ParentBone, g.BonePos);
                if (fit.Moved > loss) throw new IOException("no Nioh 3 armor has the bones for it");      // a right boot must not hang on the left foot
                model = g.Replace(places, fit.Meshes, like, true);
                split = fit.Meshes.Where(x => x != null).ToList(); piece.Moved = fit.Moved;
            } else {
                piece.NewBones = true;
                split = OutfitWeights.Split(Merge(done), G1mFile.MaxBonesPerMesh, G1mFile.MaxPoints);
                model = g.Replace(split, like);
            }
            var tex = Textures(atlas, parts, g.Materials[g.MaterialOf(like)], c.Target);
            tex[Name(c.Target.Model, "g1m")] = model;
            foreach (var f in tex) File.WriteAllBytes(Path.Combine(files, f.Key), f.Value);
            piece.Points = split.Sum(x => x.Count); piece.Triangles = split.Sum(x => x.Tri.Length / 3); piece.Sets = atlas.Items.Count;
            piece.Bones = split.Max(x => x.Bone.Where((b, i) => x.Weight[i] > 0).Distinct().Count());
            return piece;
        }
        static string Name(uint h, string ext) { return "0x" + h.ToString("X8", CultureInfo.InvariantCulture) + "." + ext; }

        // Which Nioh 2 picture (ps-t) goes into which texture type of a Nioh 3 material. Both games pack colour, reflectance with
        // roughness in alpha, and normals alike; Nioh 3 keeps occlusion alone.
        Dictionary<string, byte[]> Textures(OutfitAtlas atlas, List<Part> parts, List<G1mFile.TexUse> material, OutfitTarget t) {
            var solid = new HashSet<Dictionary<int, string>>(parts.Where(p => !p.Holes).Select(p => p.Draw.Textures));
            var r = new Dictionary<string, byte[]>();
            foreach (var use in material) {
                if (use.Index >= t.Textures.Length || t.Shared[use.Index] || t.Textures[use.Index] == 0) continue;
                uint h = t.Textures[use.Index];
                string file = Name(h, "g1t");
                if (r.ContainsKey(file)) continue;
                byte[] own = game.Read(h);
                G1tFile g;
                try { g = new G1tFile(own); }
                catch (IOException) { if (use.Type <= 3) throw; continue; }   // a single-colour stand-in: nothing to replace
                switch (use.Type) {
                    case 1: r[file] = g.WithPicture(atlas.Paint(g.W, g.H, i => Of(i, 0), i => new byte[] { 62, 46, 38, 255 }, Nothing, i => !solid.Contains(i.Files) || i.Hair)); break;
                    case 2: r[file] = g.WithPicture(atlas.Paint(g.W, g.H, i => i.Hair ? null : Of(i, 1), i => new byte[] { 12, 12, 12, 140 }, Reflect, null)); break;
                    case 3: r[file] = g.WithPicture(atlas.Paint(g.W, g.H, i => Of(i, i.Hair ? 5 : 4), i => new byte[] { 128, 128, 255, 255 }, Normal, null)); break;
                    case 5: r[file] = g.WithPicture(atlas.Paint(g.W, g.H, i => Of(i, 2), i => new byte[] { 255, 255, 255, 255 }, Nothing, null)); break;
                    case 19: r[file] = g.WithColour(0, 0, 0, 255); break;          // glow: none
                    case 47: r[file] = g.WithColour(255, 0, 255, 255); break;      // dirt and wear: none
                    case 49: r[file] = g.WithColour(0, 0, 0, 0); break;            // fabric detail: none, it belongs to the old armor's cloth
                }
            }
            return r;
        }
        Picture Of(OutfitAtlas.Item i, int slot) {
            string f;
            if (!i.Files.TryGetValue(slot, out f)) return null;
            try { return Pic(f); }
            catch (IOException e) { if (!report.Missing.Contains(e.Message)) report.Missing.Add(e.Message); return null; }
        }
        static void Nothing(byte[] p, int o) { }
        static void Reflect(byte[] p, int o) { for (int k = 0; k < 3; k++) if (p[o + k] < 8) p[o + k] = 8; }
        static void Normal(byte[] p, int o) {
            if (p[o + 2] == 0) {      // two-channel normal maps leave the third to be worked out
                double x = p[o] / 127.5 - 1, y = p[o + 1] / 127.5 - 1;
                p[o + 2] = (byte)(127.5 + 127.5 * Math.Sqrt(Math.Max(0, 1 - x * x - y * y)));
            }
            p[o + 3] = 255;
        }

        // ---- the body under the outfit ----
        // Rows of the game's body mask (BodyRegions.cs) and the meshes of the body model that show the same place.
        static readonly KeyValuePair<int, int[]>[] ArmRows = { Row(0, 0), Row(1, 1), Row(2, 2), Row(3, 3) };
        static readonly KeyValuePair<int, int[]>[] ChestRows = { Row(4, 4), Row(5, 5, 6, 7, 9, 10), Row(6, 5, 6, 7, 9, 10), Row(7, 5, 6, 7, 9, 10), Row(8, 5, 6, 7, 9, 10), Row(9, 5, 6, 7, 9, 10), Row(10, 11), Row(11, 12), Row(12, 13), Row(13, 14) };
        static readonly KeyValuePair<int, int[]>[] FootRows = Enumerable.Range(14, 6).Select(b => Row(b, b + 1)).ToArray();
        static readonly KeyValuePair<int, int[]>[] LegRows = Enumerable.Range(20, 8).Select(b => b == 23 || b == 27 ? Row(b, b + 1, 8) : Row(b, b + 1)).ToArray();   // 8: the hips once more, both sides in one
        static KeyValuePair<int, int[]> Row(int bit, params int[] meshes) { return new KeyValuePair<int, int[]>(bit, meshes); }

        static KeyValuePair<int, int[]>[] RowsOf(string slot) { return slot == "ARM" ? ArmRows : slot == "CHEST" ? ChestRows : slot == "FOOT" ? FootRows : slot == "LEG" ? LegRows : null; }

        const float Close = 2.5f;
        // The cloth point lies straight out from the skin, not beside it.
        static bool Over(OutfitMesh skin, int v, float[] cloth, int c, float far) {
            float s = 0;
            for (int k = 0; k < 3; k++) s += (cloth[c * 3 + k] - skin.P[v * 3 + k]) * skin.N[v * 3 + k];
            return s > 0.7f * far;
        }

        // Skin the outfit covers closely is hidden (it would poke through), the rest shown: the Nioh 3 armor may have hidden more or less.
        void Cover(Piece piece, List<OutfitMesh> meshes) {
            var rows = RowsOf(piece.Slot);
            if (rows == null || bodyMeshes.Count < 29) return;
            var p = OutfitFit.Dense(meshes);
            var near = new NearPoints(p, Enumerable.Range(0, p.Length / 3));
            var at = new int[1]; var d = new float[1];
            float reach = report.Refit ? 2 * Close : Close;      // another build: the same clothes lie further off
            foreach (var r in rows) {
                int all = 0, hit = 0;
                foreach (int i in r.Value) {
                    var m = bodyMeshes[i];
                    if (m == null) continue;
                    for (int v = 0; v < m.Count; v++, all++) if (near.Find(m.P[v * 3], m.P[v * 3 + 1], m.P[v * 3 + 2], 1, at, d, reach) > 0 && (d[0] <= Close || Over(m, v, p, at[0], d[0]))) hit++;
                }
                if (hit >= 0.9 * all) piece.Hide |= 1u << r.Key; else piece.Show |= 1u << r.Key;
            }
        }

        // Where skin stays visible under the outfit, cloth that lies in it or right on it moves out a little: the two games' bodies are not
        // the same to the millimetre.
        void Lift(Piece piece, List<OutfitMesh> meshes) {
            const float room = 0.25f, most = 1.5f;
            var rows = RowsOf(piece.Slot);
            if (rows == null || bodyMeshes.Count < 29) return;
            var shown = rows.Where(r => (piece.Show >> r.Key & 1) != 0).SelectMany(r => r.Value).Distinct().Select(i => bodyMeshes[i]).Where(m => m != null).ToList();
            if (shown.Count == 0) return;
            var skin = Merge(shown);
            if (report.Refit) { OutfitFit.CloseSeam(skin, meshes); return; }
            var near = new NearPoints(skin.P, Enumerable.Range(0, skin.Count));
            var at = new int[1]; var d = new float[1];
            foreach (var m in meshes) {
                m.P = (float[])m.P.Clone();
                for (int v = 0; v < m.Count; v++) {
                    if (near.Find(m.P[v * 3], m.P[v * 3 + 1], m.P[v * 3 + 2], 1, at, d, 2.5f) == 0) continue;
                    float s = 0;
                    for (int k = 0; k < 3; k++) s += (m.P[v * 3 + k] - skin.P[at[0] * 3 + k]) * skin.N[at[0] * 3 + k];
                    if (s >= room) continue;
                    for (int k = 0; k < 3; k++) m.P[v * 3 + k] += skin.N[at[0] * 3 + k] * Math.Min(most, room - s);
                }
            }
        }

        static void WriteMasks(Report rep, string files) {
            var b = new StringBuilder();
            foreach (var p in rep.Pieces.Where(x => (x.Hide | x.Show) != 0)) {
                var keys = ArmorIndex.ModelLooks(p.Target.Model).Select(k => k.ToString("X8", CultureInfo.InvariantCulture)).ToArray();
                if (keys.Length == 0) continue;
                b.AppendLine("[" + p.Name + "]").AppendLine("Keys = " + string.Join(",", keys));
                if (p.Hide != 0) b.AppendLine("HideRows = " + Bits(p.Hide));
                if (p.Show != 0) b.AppendLine("ShowRows = " + Bits(p.Show));
            }
            if (b.Length > 0) File.WriteAllText(Path.Combine(files, "Nioh2-BodyPartMask.ini"), b.ToString());
        }
        static string Bits(uint m) { return string.Join(",", Enumerable.Range(0, 32).Where(i => (m >> i & 1) != 0).Select(i => i.ToString(CultureInfo.InvariantCulture)).ToArray()); }
    }
}
