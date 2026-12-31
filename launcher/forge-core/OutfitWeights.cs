using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace Shrine {
    // Finds the nearest points of a mesh.
    public sealed class NearPoints {
        const float Cell = 3;
        readonly float[] p;
        readonly Dictionary<long, List<int>> grid = new Dictionary<long, List<int>>();
        readonly int[] lo = { int.MaxValue, int.MaxValue, int.MaxValue }, hi = { int.MinValue, int.MinValue, int.MinValue };
        public readonly int Count;

        public NearPoints(float[] points, IEnumerable<int> use) {
            p = points;
            foreach (int i in use) {
                var c = new int[3];
                for (int k = 0; k < 3; k++) { c[k] = (int)Math.Floor(p[i * 3 + k] / Cell); lo[k] = Math.Min(lo[k], c[k]); hi[k] = Math.Max(hi[k], c[k]); }
                List<int> l;
                long key = Key(c[0], c[1], c[2]);
                if (!grid.TryGetValue(key, out l)) grid[key] = l = new List<int>();
                l.Add(i); Count++;
            }
        }
        static long Key(int x, int y, int z) { return ((long)(x + 100000) * 1000003 + (y + 100000)) * 1000003 + (z + 100000); }

        // The k nearest, nearest first; `far` holds their distances. Fewer when there are not that many within `reach`.
        public int Find(float x, float y, float z, int k, int[] at, float[] far, float reach) {
            int cx = (int)Math.Floor(x / Cell), cy = (int)Math.Floor(y / Cell), cz = (int)Math.Floor(z / Cell), n = 0;
            if (Count == 0) return 0;
            int last = Math.Max(Math.Max(Out(cx, 0), Out(cy, 1)), Out(cz, 2));
            for (int r = 0; r <= last && (r - 1) * Cell <= reach; r++) {
                if (n == k && far[n - 1] <= (r - 1) * Cell) break;
                for (int i = Math.Max(cx - r, lo[0]); i <= Math.Min(cx + r, hi[0]); i++)
                    for (int j = Math.Max(cy - r, lo[1]); j <= Math.Min(cy + r, hi[1]); j++) {
                        bool side = Math.Abs(i - cx) == r || Math.Abs(j - cy) == r;
                        for (int m = cz - r; m <= cz + r; m += side || r == 0 ? 1 : 2 * r) {
                            List<int> l;
                            if (m < lo[2] || m > hi[2] || !grid.TryGetValue(Key(i, j, m), out l)) continue;
                            foreach (int v in l) {
                                float dx = p[v * 3] - x, dy = p[v * 3 + 1] - y, dz = p[v * 3 + 2] - z, d = (float)Math.Sqrt(dx * dx + dy * dy + dz * dz);
                                if (d > reach || n == k && d >= far[n - 1]) continue;
                                int s = n < k ? n++ : n - 1;
                                for (; s > 0 && far[s - 1] > d; s--) { far[s] = far[s - 1]; at[s] = at[s - 1]; }
                                far[s] = d; at[s] = v;
                            }
                        }
                    }
            }
            return n;
        }
        int Out(int c, int k) { return Math.Max(Math.Abs(c - lo[k]), Math.Abs(c - hi[k])); }
    }

    // Gives a mesh from another game the bones of a Nioh 3 armor. Both games model in the same pose around the same body, so near the
    // body a point takes the weights of the skin beneath it, and loose cloth takes those of the armor's own loose cloth at that place:
    // the game moves those bones itself.
    public sealed class OutfitWeights {
        public const int FirstLooseBone = 953;   // bones from here on belong to one outfit: skirts, sleeves, tassels
        public const int Head = 12, Neck = 11, Chest = 10;
        const int Near = 6, SmoothRounds = 12;
        const float LooseFrom = 3, LooseTo = 7, LooseReach = 14, StiffFrom = 6;

        readonly OutfitMesh body;
        readonly NearPoints skin, loose;
        readonly OutfitMesh cloth;
        readonly Func<int, int> known;     // a bone of the body -> that bone, or the nearest one above it, in the armor

        public sealed class Result {
            public OutfitMesh Mesh;
            public double Stiff;           // share of the surface that hangs free but moves with the body only
            public double Loose;           // share that hangs on the armor's moving bones
        }

        public OutfitWeights(OutfitMesh body, OutfitMesh armor, Func<int, int> known) {
            this.body = body; this.known = known; cloth = armor;
            skin = new NearPoints(body.P, Enumerable.Range(0, body.Count));
            loose = new NearPoints(armor == null ? new float[0] : armor.P, armor == null ? new int[0] : Enumerable.Range(0, armor.Count).Where(i => LooseShare(armor, i) > 0.3f));
        }
        static float LooseShare(OutfitMesh m, int v) {
            float s = 0;
            for (int k = 0; k < 8; k++) if (m.Bone[v * 8 + k] >= FirstLooseBone) s += m.Weight[v * 8 + k];
            return s;
        }

        public float ToBody(float x, float y, float z, float most = 500) {
            var at = new int[1]; var d = new float[1];
            return skin.Find(x, y, z, 1, at, d, most) == 0 ? most : d[0];
        }
        // The same, but 0 under the skin.
        public float Outside(float[] p) {
            var at = new int[1]; var d = new float[1];
            if (skin.Find(p[0], p[1], p[2], 1, at, d, 500) == 0) return 500;
            float s = 0;
            for (int k = 0; k < 3; k++) s += (p[k] - body.P[at[0] * 3 + k]) * body.N[at[0] * 3 + k];
            return s < 0 ? 0 : d[0];
        }
        // The bone the skin nearest to a point follows most.
        public int BodyBone(float[] p) {
            var at = new int[1]; var d = new float[1];
            if (skin.Find(p[0], p[1], p[2], 1, at, d, 500) == 0) return Chest;
            int best = at[0] * 8;
            for (int k = at[0] * 8; k < at[0] * 8 + 8; k++) if (body.Weight[k] > body.Weight[best]) best = k;
            return body.Bone[best];
        }
        public float MedianToBody(OutfitMesh m, float size = 1) {
            int step = Math.Max(1, m.Count / 400);
            var l = new List<float>();
            for (int i = 0; i < m.Count; i += step) l.Add(ToBody(m.P[i * 3] * size, m.P[i * 3 + 1] * size, m.P[i * 3 + 2] * size));
            l.Sort();
            return l.Count == 0 ? 0 : l[l.Count / 2];
        }
        // How well the armor's loose cloth lies where this mesh hangs free (cm, smaller is better; 0 = nothing hangs free).
        public float LooseFit(OutfitMesh m) {
            int step = Math.Max(1, m.Count / 600);
            var l = new List<float>();
            var at = new int[1]; var d = new float[1];
            for (int i = 0; i < m.Count; i += step) {
                float x = m.P[i * 3], y = m.P[i * 3 + 1], z = m.P[i * 3 + 2];
                if (ToBody(x, y, z) < LooseTo) continue;
                l.Add(loose.Find(x, y, z, 1, at, d, 40) == 0 ? 40 : d[0]);
            }
            return l.Count == 0 || l.Count * step < m.Count / 50 ? 0 : l.Average();
        }

        static void Add(Dictionary<int, float> w, int bone, float v) { float h; w.TryGetValue(bone, out h); w[bone] = h + v; }

        void Mix(NearPoints from, OutfitMesh src, float x, float y, float z, float share, float reach, Dictionary<int, float> w, int[] at, float[] far) {
            int n = from.Find(x, y, z, Near, at, far, reach);
            float all = 0;
            for (int i = 0; i < n; i++) all += 1 / ((far[i] + 0.05f) * (far[i] + 0.05f));
            for (int i = 0; i < n; i++) {
                float s = share / ((far[i] + 0.05f) * (far[i] + 0.05f)) / all;
                for (int k = 0; k < 8; k++) if (src.Weight[at[i] * 8 + k] > 0) Add(w, src.Bone[at[i] * 8 + k], s * src.Weight[at[i] * 8 + k]);
            }
        }

        internal static float ToHead(float x, float y, float z) { return Math.Max(0, Math.Max(158 - y, (float)Math.Sqrt(x * x + (y - 168) * (y - 168) + z * z) - 14)); }

        // How much of what hangs off the head has moving bones beside it. A strand that swings in its middle only would look broken.
        double LooseCovers(OutfitMesh m, double[] size) {
            var at = new int[1]; var d = new float[1];
            double all = 0, hit = 0;
            for (int i = 0; i < m.Count; i++) {
                float x = m.P[i * 3], y = m.P[i * 3 + 1], z = m.P[i * 3 + 2];
                if (ToHead(x, y, z) < LooseTo) continue;
                all += size[i];
                if (loose.Find(x, y, z, 1, at, d, LooseReach * 0.7f) > 0) hit += size[i];
            }
            return all > 0 ? hit / all : 0;
        }

        // `head`: hair and headwear. They hang on the head, long hair more and more on neck and chest below the chin.
        public Result Apply(OutfitMesh m, bool head) {
            var w = new Dictionary<int, float>[m.Count];
            var free = new float[m.Count];
            var at = new int[Near]; var far = new float[Near];
            double stiff = 0, moving = 0, all = 0;
            var size = m.PointAreas();
            bool swing = !head || LooseCovers(m, size) > 0.85;
            for (int i = 0; i < m.Count; i++) {
                float x = m.P[i * 3], y = m.P[i * 3 + 1], z = m.P[i * 3 + 2];
                float d = head ? ToHead(x, y, z) : ToBody(x, y, z);
                free[i] = Step(d, LooseFrom, LooseTo);
                float cl = 0;
                if (swing && free[i] > 0 && loose.Find(x, y, z, 1, at, far, LooseReach) > 0) cl = free[i] * (1 - Step(far[0], LooseReach * 0.7f, LooseReach));
                w[i] = new Dictionary<int, float>();
                if (cl > 0) Mix(loose, cloth, x, y, z, cl, LooseReach * 1.5f, w[i], at, far);
                if (cl < 1) {
                    if (!head) {
                        var b = new Dictionary<int, float>();
                        Mix(skin, body, x, y, z, 1 - cl, 500, b, at, far);
                        foreach (var e in b) Add(w[i], known(e.Key), e.Value);
                    } else {
                        float up = Step(y, 132, 156), mid = (1 - up) * Step(y, 112, 136);
                        Add(w[i], known(Head), (1 - cl) * up); Add(w[i], known(Neck), (1 - cl) * mid); Add(w[i], known(Chest), (1 - cl) * (1 - up - mid));
                    }
                }
                all += size[i];
                if (cl > 0.5f) moving += size[i]; else if (d > StiffFrom) stiff += size[i];
            }
            Smooth(m, w, free);
            if (!head) Rigid(m, w);
            var r = Finish(m, w);
            return new Result { Mesh = r, Stiff = stiff / Math.Max(1e-6, all), Loose = moving / Math.Max(1e-6, all) };
        }
        static float Step(float v, float from, float to) { float t = Math.Max(0, Math.Min(1, (v - from) / (to - from))); return t * t * (3 - 2 * t); }

        // Neighbours may take the skin of different legs. Averaging over the mesh keeps loose cloth in one piece.
        static void Smooth(OutfitMesh m, Dictionary<int, float>[] w, float[] free) {
            if (free.All(f => f <= 0)) return;
            var same = new Dictionary<Tuple<float, float, float>, int>();
            var id = new int[m.Count];
            for (int i = 0; i < m.Count; i++) {
                var k = Tuple.Create(m.P[i * 3], m.P[i * 3 + 1], m.P[i * 3 + 2]);
                int o;
                if (!same.TryGetValue(k, out o)) same[k] = o = i;
                id[i] = o;
            }
            var near = new Dictionary<int, HashSet<int>>();
            for (int t = 0; t + 2 < m.Tri.Length; t += 3)
                for (int k = 0; k < 3; k++) {
                    int a = id[m.Tri[t + k]], b = id[m.Tri[t + (k + 1) % 3]];
                    if (a == b) continue;
                    HashSet<int> s;
                    if (free[a] > 0) { if (!near.TryGetValue(a, out s)) near[a] = s = new HashSet<int>(); s.Add(b); }
                    if (free[b] > 0) { if (!near.TryGetValue(b, out s)) near[b] = s = new HashSet<int>(); s.Add(a); }
                }
            for (int round = 0; round < SmoothRounds; round++) {
                var next = new Dictionary<int, Dictionary<int, float>>();
                foreach (var e in near) {
                    var n = new Dictionary<int, float>();
                    float mine = 1 - 0.7f * free[e.Key], other = (1 - mine) / e.Value.Count;
                    foreach (var x in w[e.Key]) Add(n, x.Key, x.Value * mine);
                    foreach (int o in e.Value) foreach (var x in w[o]) Add(n, x.Key, x.Value * other);
                    if (n.Count > 16) n = n.OrderByDescending(x => x.Value).Take(16).ToDictionary(x => x.Key, x => x.Value);
                    next[e.Key] = n;
                }
                foreach (var e in next) w[e.Key] = e.Value;
            }
            for (int i = 0; i < m.Count; i++) if (id[i] != i) w[i] = w[id[i]];
        }

        // A buckle or a nail hung on one bone in Nioh 2: it must not bend, so all its points get the same weights.
        static void Rigid(OutfitMesh m, Dictionary<int, float>[] w) {
            int parts;
            int[] part = m.Parts(out parts);
            var bone = Enumerable.Repeat(-2, parts).ToArray();   // -2 = not seen, -1 = bends
            for (int i = 0; i < m.Count; i++) {
                int b = -1;
                if (m.Bone == null) b = 0;
                else for (int k = 0; k < 8; k++) if (m.Weight[i * 8 + k] > 0.98f) b = m.Bone[i * 8 + k];
                bone[part[i]] = bone[part[i]] == -2 ? b : bone[part[i]] == b ? b : -1;
            }
            var sum = new Dictionary<int, float>[parts];
            for (int i = 0; i < m.Count; i++) {
                if (bone[part[i]] < 0) continue;
                if (sum[part[i]] == null) sum[part[i]] = new Dictionary<int, float>();
                foreach (var e in w[i]) Add(sum[part[i]], e.Key, e.Value);
            }
            for (int i = 0; i < m.Count; i++) if (sum[part[i]] != null) w[i] = sum[part[i]];
        }

        static OutfitMesh Finish(OutfitMesh m, Dictionary<int, float>[] w) {
            var r = new OutfitMesh { Name = m.Name, Count = m.Count, P = m.P, N = m.N, T = m.T, UV = m.UV, Tri = m.Tri,
                Bone = Enumerable.Repeat(-1, m.Count * 8).ToArray(), Weight = new float[m.Count * 8] };
            for (int i = 0; i < m.Count; i++) {
                var top = w[i].Where(x => x.Key >= 0).OrderByDescending(x => x.Value).Take(8).ToList();
                float all = top.Sum(x => x.Value);
                top = top.Where(x => x.Value >= 0.01f * all).ToList();
                all = top.Sum(x => x.Value);
                for (int k = 0; k < top.Count; k++) { r.Bone[i * 8 + k] = top[k].Key; r.Weight[i * 8 + k] = top[k].Value / all; }
            }
            r.Measure();
            return r;
        }

        public sealed class Fitted {
            public OutfitMesh[] Meshes;    // one per bone list; null = nothing there
            public double Moved;           // share of the weights that had to go to another bone (one closer than 10 cm counts in part)
        }

        // Shares a mesh out among bone lists that must stay as they are. A bone no list has gives its weight to the next bone above it that
        // is there, else to the nearest one. Points where two pieces meet use only bones both have, so no gap opens between them.
        public static Fitted FitTo(OutfitMesh m, IList<HashSet<int>> lists, Func<int, int> parent, Func<int, float[]> place) {
            const float little = 0.02f;
            int n = m.Tri.Length / 3, L = lists.Count;
            if (L == 0 || L > 64) throw new IOException("This armor has no room for the mesh.");
            var lack = new float[m.Count, L];
            for (int v = 0; v < m.Count; v++) for (int k = v * 8; k < v * 8 + 8; k++) if (m.Weight[k] > 0) for (int l = 0; l < L; l++) if (!lists[l].Contains(m.Bone[k])) lack[v, l] += m.Weight[k];
            Func<int, int, float> tri = (t, l) => lack[m.Tri[t * 3], l] + lack[m.Tri[t * 3 + 1], l] + lack[m.Tri[t * 3 + 2], l];
            var of = Enumerable.Repeat(-1, n).ToArray();
            for (var left = Enumerable.Range(0, L).ToList(); left.Count > 0;) {      // as few pieces as can be: the list that takes most goes first
                var takes = left.Select(l => Enumerable.Range(0, n).Count(t => of[t] < 0 && tri(t, l) <= little)).ToList();
                int most = takes.IndexOf(takes.Max());
                if (takes[most] == 0) break;
                for (int t = 0; t < n; t++) if (of[t] < 0 && tri(t, left[most]) <= little) of[t] = left[most];
                left.RemoveAt(most);
            }
            for (int t = 0; t < n; t++) if (of[t] < 0) of[t] = Enumerable.Range(0, L).OrderBy(l => tri(t, l)).First();

            var use = new Dictionary<Tuple<float, float, float>, ulong>();
            Func<int, Tuple<float, float, float>> key = v => Tuple.Create(m.P[v * 3], m.P[v * 3 + 1], m.P[v * 3 + 2]);
            for (int i = 0; i < n * 3; i++) { ulong u; var k = key(m.Tri[i]); use.TryGetValue(k, out u); use[k] = u | 1ul << of[i / 3]; }
            var bones = new Dictionary<ulong, HashSet<int>>();
            var to = new Dictionary<Tuple<ulong, int>, int>();
            Func<ulong, int, int> move = (u, b) => {
                HashSet<int> have; int r;
                if (!bones.TryGetValue(u, out have)) {
                    foreach (int l in Enumerable.Range(0, L).Where(x => (u >> x & 1) != 0)) if (have == null) have = new HashSet<int>(lists[l]); else have.IntersectWith(lists[l]);
                    if (have.Count == 0) throw new IOException("This armor's meshes have no bones in common.");
                    bones[u] = have;
                }
                if (have.Contains(b)) return b;
                var id = Tuple.Create(u, b);
                if (to.TryGetValue(id, out r)) return r;
                r = parent(b);
                for (int up = 0; r >= 0 && !have.Contains(r) && up < 200; up++) r = parent(r);
                if (r < 0 || !have.Contains(r)) { float[] p = place(b); r = have.OrderBy(x => { float[] q = place(x); return (p[0] - q[0]) * (p[0] - q[0]) + (p[1] - q[1]) * (p[1] - q[1]) + (p[2] - q[2]) * (p[2] - q[2]); }).First(); }
                return to[id] = r;
            };
            Func<int, int, double> far = (a, b) => { float[] p = place(a), q = place(b); return Math.Sqrt((p[0] - q[0]) * (p[0] - q[0]) + (p[1] - q[1]) * (p[1] - q[1]) + (p[2] - q[2]) * (p[2] - q[2])); };
            var w = new Dictionary<int, float>[m.Count];
            double moved = 0;
            for (int v = 0; v < m.Count; v++) {
                w[v] = new Dictionary<int, float>();
                ulong u;
                if (!use.TryGetValue(key(v), out u)) continue;
                for (int k = v * 8; k < v * 8 + 8; k++) if (m.Weight[k] > 0) { int b = move(u, m.Bone[k]); if (b != m.Bone[k]) moved += m.Weight[k] * Math.Min(1, far(m.Bone[k], b) / 10); Add(w[v], b, m.Weight[k]); }
            }
            var all = Finish(m, w);
            var res = new Fitted { Meshes = new OutfitMesh[L], Moved = moved / Math.Max(1, m.Count) };
            foreach (int l in of.Distinct()) res.Meshes[l] = all.Compact(i => of[i / 3] == l);
            return res;
        }

        // Splits a mesh so that each piece stays within the bones and points one Nioh 3 mesh can have.
        public static List<OutfitMesh> Split(OutfitMesh m, int maxBones, int maxPoints) {
            var res = new List<OutfitMesh>();
            var todo = Enumerable.Range(0, m.Tri.Length / 3).ToList();
            while (todo.Count > 0) {
                var bones = new HashSet<int>(); var points = new HashSet<int>(); var take = new HashSet<int>(); var rest = new List<int>();
                foreach (int t in todo) {
                    var nb = new HashSet<int>(); var np = new HashSet<int>();
                    for (int k = 0; k < 3; k++) {
                        int v = m.Tri[t * 3 + k];
                        if (!points.Contains(v)) np.Add(v);
                        for (int j = 0; j < 8; j++) if (m.Weight[v * 8 + j] > 0 && !bones.Contains(m.Bone[v * 8 + j])) nb.Add(m.Bone[v * 8 + j]);
                    }
                    if (bones.Count + nb.Count > maxBones || points.Count + np.Count > maxPoints) { rest.Add(t); continue; }
                    bones.UnionWith(nb); points.UnionWith(np); take.Add(t);
                }
                res.Add(m.Compact(t => take.Contains(t / 3)));
                todo = rest;
            }
            return res;
        }
    }
}
