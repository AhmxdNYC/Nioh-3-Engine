using System;
using System.Collections.Generic;
using System.Linq;

namespace Shrine {
    // Hair, ribbons and sleeves that hang free. In Nioh 2 they hang on rows of small bones; which vertex follows which one is in the mesh.
    // Each row is found again here, and rows that lie side by side are taken together until there are as many as the Nioh 3 armor has
    // moving chains to spare (G1mFile.MoveChain puts such a chain where the row lies).
    public static class OutfitSwing {
        const float NextTo = 32;          // rows further apart than this never share a chain (cm)
        const double LeastWeight = 0.004; // a bone with less of the mesh than this says nothing about its shape

        // One row of source bones: bone -> how far along it lies (0 = where it is attached, 1 = the tip).
        public sealed class Row { public OutfitMesh Mesh; public Dictionary<int, float> Along = new Dictionary<int, float>(); }
        public sealed class Strand {
            public List<Row> Rows = new List<Row>();
            public float[][] Line;        // from where it is attached to the tip, evenly spaced
            public double Size;           // surface
            public float Length { get { float s = 0; for (int i = 1; i < Line.Length; i++) s += Far(Line[i - 1], Line[i]); return s; } }
        }

        const int Steps = 24;
        internal static float Far(float[] a, float[] b) { return (float)Math.Sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2])); }

        // `off`: how far a point is from the body (or the head); a bone further than `free` hangs. At most `most` strands, biggest first.
        public static List<Strand> Find(IEnumerable<OutfitMesh> meshes, Func<float[], float> off, float free, int most) {
            var all = new List<Strand>();
            var single = new List<Tuple<OutfitMesh, int, float[]>>();
            foreach (var m in meshes) if (m.Skinned) all.AddRange(Rows(m, off, free, single));
            while (all.Count > 1) {
                int a = -1, b = -1; double best = double.MaxValue;
                for (int i = 0; i < all.Count; i++) for (int j = i + 1; j < all.Count; j++) { double d = Apart(all[i].Line, all[j].Line); if (d < best) { best = d; a = i; b = j; } }
                // rows of one lock lie within a hand's width; wider cloth shares a chain only when there are not enough
                if (best > (all.Count > most ? NextTo : 10)) break;
                all[a] = Join(all[a], all[b]); all.RemoveAt(b);
            }
            var res = all.OrderByDescending(s => s.Size * s.Length).Take(most).ToList();
            // the lining of a sleeve can be a mesh of its own with too few bones to tell a row: it goes with the strand it lies on
            foreach (var x in single) {
                var s = res.OrderBy(y => y.Line.Min(p => Far(p, x.Item3))).FirstOrDefault();
                if (s == null) break;
                int near = Enumerable.Range(0, Steps).OrderBy(i => Far(s.Line[i], x.Item3)).First();
                if (Far(s.Line[near], x.Item3) > NextTo / 2) continue;
                var row = s.Rows.FirstOrDefault(r => r.Mesh == x.Item1);
                if (row == null) s.Rows.Add(row = new Row { Mesh = x.Item1 });
                row.Along[x.Item2] = near / (float)(Steps - 1);
            }
            return res;
        }

        static double Apart(float[][] a, float[][] b) {
            double s = 0;
            for (int i = 0; i < a.Length; i++) s += Math.Min(b.Min(p => Far(a[i], p)), 1e6);
            for (int i = 0; i < b.Length; i++) s += Math.Min(a.Min(p => Far(b[i], p)), 1e6);
            return s / (a.Length + b.Length);
        }
        static Strand Join(Strand a, Strand b) {
            var r = new Strand { Size = a.Size + b.Size, Rows = a.Rows.Concat(b.Rows).ToList() };
            float t = (float)(b.Size / Math.Max(1e-9, r.Size));
            r.Line = Even(a.Line.Select((p, i) => new[] { p[0] + (b.Line[i][0] - p[0]) * t, p[1] + (b.Line[i][1] - p[1]) * t, p[2] + (b.Line[i][2] - p[2]) * t }).ToList());
            return r;
        }

        static IEnumerable<Strand> Rows(OutfitMesh m, Func<float[], float> off, float free, List<Tuple<OutfitMesh, int, float[]>> single) {
            var sum = new Dictionary<int, double[]>();
            var size = m.PointAreas();
            for (int v = 0; v < m.Count; v++)
                for (int k = v * 8; k < v * 8 + 8; k++) {
                    if (m.Weight[k] <= 0) continue;
                    double[] s; double w = m.Weight[k] * size[v];
                    if (!sum.TryGetValue(m.Bone[k], out s)) sum[m.Bone[k]] = s = new double[5];
                    for (int c = 0; c < 3; c++) s[c] += w * m.P[v * 3 + c];
                    s[3] += w;
                }
            double all = sum.Values.Sum(s => s[3]);
            var at = sum.Where(x => x.Value[3] > 0).ToDictionary(x => x.Key, x => new[] { (float)(x.Value[0] / x.Value[3]), (float)(x.Value[1] / x.Value[3]), (float)(x.Value[2] / x.Value[3]) });
            var hangs = new HashSet<int>(at.Where(x => off(x.Value) > free).Select(x => x.Key));
            // two bones are neighbours when vertices follow both
            var link = new Dictionary<Tuple<int, int>, double>();
            var fixedTo = new Dictionary<int, double>();
            for (int v = 0; v < m.Count; v++)
                for (int k = v * 8; k < v * 8 + 8; k++) {
                    if (m.Weight[k] <= 0 || !hangs.Contains(m.Bone[k])) continue;
                    for (int l = v * 8; l < v * 8 + 8; l++) {
                        if (m.Weight[l] <= 0 || m.Bone[l] == m.Bone[k] || !at.ContainsKey(m.Bone[l])) continue;
                        double w = Math.Min(m.Weight[k], m.Weight[l]) * size[v], o;
                        if (!hangs.Contains(m.Bone[l])) { fixedTo.TryGetValue(m.Bone[k], out o); fixedTo[m.Bone[k]] = o + w; }
                        else if (m.Bone[k] < m.Bone[l]) { var id = Tuple.Create(m.Bone[k], m.Bone[l]); link.TryGetValue(id, out o); link[id] = o + w; }
                    }
                }
            // The strongest links first, and never more than two for a bone: what is left are rows, not nets. Bones of one row nearly always
            // have numbers in a row too, and a row does not turn back into its neighbour.
            var numbers = at.Keys.OrderBy(b => b).ToList();
            int step = numbers.Count < 2 ? 1 : Enumerable.Range(1, numbers.Count - 1).Min(i => numbers[i] - numbers[i - 1]);
            var next = hangs.ToDictionary(b => b, b => new List<int>());
            var part = hangs.ToDictionary(b => b, b => b);
            Func<int, int> top = b => { while (part[b] != b) b = part[b]; return b; };
            Func<int, bool> heavy = b => sum[b][3] >= LeastWeight * all;
            foreach (var e in link.Where(x => heavy(x.Key.Item1) && heavy(x.Key.Item2)).OrderByDescending(x => x.Value / Math.Max(1, Far(at[x.Key.Item1], at[x.Key.Item2])) * (x.Key.Item2 - x.Key.Item1 == step ? 5 : 1)).ThenBy(x => x.Key.Item1).ThenBy(x => x.Key.Item2)) {
                int a = e.Key.Item1, b = e.Key.Item2;
                if (next[a].Count > 1 || next[b].Count > 1 || top(a) == top(b) || next[a].Any(c => Back(at[c], at[a], at[b])) || next[b].Any(c => Back(at[a], at[b], at[c]))) continue;
                next[a].Add(b); next[b].Add(a); part[top(a)] = top(b);
            }
            var made = new List<Strand>();
            foreach (var g in hangs.GroupBy(top).ToList()) {
                var ends = g.Where(b => next[b].Count < 2).ToList();
                if (g.Count() < 3 || ends.Count < 2) continue;
                // it is attached at the end nearer to the body
                int from = off(at[ends[0]]) <= off(at[ends[1]]) ? ends[0] : ends[1], before = -1;
                var row = new List<int>();
                for (int b = from; b >= 0;) { row.Add(b); int n = next[b].Where(x => x != before).DefaultIfEmpty(-1).First(); before = b; b = n; }
                var p = row.Select(b => at[b]).ToList();
                // a bone moves what lies beyond it: its middle is half a step in, so both ends reach half a step further
                p.Insert(0, Beyond(p[1], p[0])); p.Add(Beyond(p[p.Count - 2], p[p.Count - 1]));
                var way = new float[p.Count];
                for (int i = 1; i < p.Count; i++) way[i] = way[i - 1] + Far(p[i - 1], p[i]);
                if (way[way.Length - 1] < 12) continue;       // too short to be seen swinging
                var r = new Row { Mesh = m };
                for (int i = 0; i < row.Count; i++) r.Along[row[i]] = way[i + 1] / way[way.Length - 1];
                made.Add(new Strand { Rows = { r }, Line = Even(p), Size = row.Sum(b => sum[b][3]) });
            }
            // a bone that hangs beside a row, a tassel or the hem of a sleeve, goes with the row it shares most vertices with
            var left = new HashSet<int>(hangs.Where(b => !made.Any(s => s.Rows[0].Along.ContainsKey(b))));
            while (left.Count > 0) {
                var e = link.Where(x => left.Contains(x.Key.Item1) != left.Contains(x.Key.Item2)).OrderByDescending(x => x.Value).ThenBy(x => x.Key.Item1).ThenBy(x => x.Key.Item2).FirstOrDefault();
                if (e.Key == null) break;
                int b = left.Contains(e.Key.Item1) ? e.Key.Item1 : e.Key.Item2, to = b == e.Key.Item1 ? e.Key.Item2 : e.Key.Item1;
                var s = made.First(x => x.Rows[0].Along.ContainsKey(to));
                int near = Enumerable.Range(0, Steps).OrderBy(i => Far(s.Line[i], at[b])).First();
                s.Rows[0].Along[b] = near / (float)(Steps - 1); s.Size += sum[b][3];
                left.Remove(b);
            }
            single.AddRange(left.Select(b => Tuple.Create(m, b, at[b])));
            return made;
        }
        static bool Back(float[] a, float[] b, float[] c) {
            float s = 0;
            for (int k = 0; k < 3; k++) s += (b[k] - a[k]) * (c[k] - b[k]);
            return s < 0.1f * Far(a, b) * Far(b, c);
        }
        static float[] Beyond(float[] a, float[] b) { return new[] { b[0] + (b[0] - a[0]) / 2, b[1] + (b[1] - a[1]) / 2, b[2] + (b[2] - a[2]) / 2 }; }

        static float[][] Even(List<float[]> p) { return Points(p, Steps); }
        // `n` points at the same distance from each other along the line.
        public static float[][] Points(IList<float[]> p, int n) {
            var way = new float[p.Count];
            for (int i = 1; i < p.Count; i++) way[i] = way[i - 1] + Far(p[i - 1], p[i]);
            var r = new float[n][];
            for (int i = 0, at = 1; i < n; i++) {
                float s = way[p.Count - 1] * i / (n - 1);
                while (at < p.Count - 1 && way[at] < s) at++;
                float t = way[at] > way[at - 1] ? Math.Min(1, (s - way[at - 1]) / (way[at] - way[at - 1])) : 0;
                r[i] = new[] { p[at - 1][0] + (p[at][0] - p[at - 1][0]) * t, p[at - 1][1] + (p[at][1] - p[at - 1][1]) * t, p[at - 1][2] + (p[at][2] - p[at - 1][2]) * t };
            }
            return r;
        }

        // Gives what followed the row in Nioh 2 to the chain. `to`: the same mesh with its Nioh 3 weights, which stay for the rest.
        // Returns the share of the surface that follows the chain now.
        public static double Hang(Row row, OutfitMesh to, IList<int> chain, int root) {
            var m = row.Mesh;
            var size = m.PointAreas();
            double moved = 0, all = 0;
            for (int v = 0; v < m.Count; v++) {
                float share = 0, along = 0, whole = 0;
                for (int k = v * 8; k < v * 8 + 8; k++) {
                    float a;
                    if (m.Weight[k] <= 0) continue;
                    whole += m.Weight[k];
                    if (row.Along.TryGetValue(m.Bone[k], out a)) { share += m.Weight[k]; along += m.Weight[k] * a; }
                }
                all += size[v];
                if (share <= 0) continue;
                along /= share; share /= whole; moved += size[v] * share;
                // what does not swing goes with the bone the chain hangs on: the skin nearest to a sleeve can be that of a leg
                float hung = Math.Min(1, share * 2);
                var w = new Dictionary<int, float>();
                for (int k = v * 8; k < v * 8 + 8; k++) if (to.Weight[k] > 0) Put(w, to.Bone[k], to.Weight[k] * (1 - share) * (1 - hung));
                Put(w, root, (1 - share) * hung);
                // between the middles of two links both have a part
                float t = Math.Max(0, Math.Min(chain.Count - 2, along * (chain.Count - 1) - 0.5f));
                int i = (int)t;
                Put(w, chain[i], share * (1 - (t - i))); Put(w, chain[i + 1], share * (t - i));
                var best = w.Where(x => x.Value > 0.005f).OrderByDescending(x => x.Value).Take(8).ToList();
                float sum = best.Sum(x => x.Value);
                for (int k = 0; k < 8; k++) { to.Bone[v * 8 + k] = k < best.Count ? best[k].Key : -1; to.Weight[v * 8 + k] = k < best.Count ? best[k].Value / sum : 0; }
            }
            return all > 0 ? moved / all : 0;
        }
        static void Put(Dictionary<int, float> w, int bone, float v) { float h; w.TryGetValue(bone, out h); w[bone] = h + v; }
    }
}
