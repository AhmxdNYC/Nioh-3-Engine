using System;
using System.Collections.Generic;
using System.Linq;

namespace Shrine {
    // Clothes made for another body than Nioh 3's, once they have its size: arms, legs and trunk of the two do not stand and curve quite
    // alike. Each is cut into slices, the innermost cloth around a slice is compared with the skin there, and the clothes are moved so
    // that it lies around it again. All of it is measured from the mod's own meshes; what lies further out moves along.
    public sealed class OutfitFit {
        const int Bins = 16;
        const float Slice = 3, Reach = 10, Room = 0.3f, MostShift = 6, MostPush = 2.5f;

        // Meshes of Nioh 3's body models, both sexes alike (see the rows in Nioh2Convert.cs).
        static readonly int[][] LimbMeshes = { new[] { 5, 6, 7, 8, 9, 10, 24, 28 }, new[] { 15, 16, 17, 21, 22, 23 }, new[] { 18, 19, 20, 25, 26, 27 }, new[] { 0, 1, 11, 12 }, new[] { 2, 3, 13, 14 } };
        static readonly int[] Ends = { -1, 15, 18, 0, 2 };      // feet and hands: moved, never widened

        sealed class Limb {
            public OutfitMesh Skin; public NearPoints Near;
            public float[] From = new float[3], Along, A, B;    // a point on its axis, the axis and two directions across
            public float Lo, EndFrom, EndTo;
            public float[] MoveA, MoveB, Push;                  // one per slice
            public float T(float[] p, int o) { return (p[o] - From[0]) * Along[0] + (p[o + 1] - From[1]) * Along[1] + (p[o + 2] - From[2]) * Along[2]; }
            public float Across(float[] p, int o, float[] d) { return (p[o] - From[0]) * d[0] + (p[o + 1] - From[1]) * d[1] + (p[o + 2] - From[2]) * d[2]; }
            public float[] MidA, MidB;                          // middle of the skin, one per slice
        }
        readonly List<Limb> limbs = new List<Limb>();

        public static bool Knows(IList<OutfitMesh> body) { return body.Count >= 29 && LimbMeshes.SelectMany(x => x).All(i => body[i] != null); }

        public OutfitFit(IList<OutfitMesh> body, IList<OutfitMesh> clothes) {
            for (int l = 0; l < LimbMeshes.Length; l++) limbs.Add(Make(body, l));
            var cloth = Dense(clothes);
            var mine = limbs.Select(x => new List<float>()).ToList();
            for (int o = 0; o < cloth.Length; o += 3) {
                int best = -1; float far = Reach;
                for (int l = 0; l < limbs.Count; l++) { float d = Off(limbs[l], cloth, o, far); if (d < far) { far = d; best = l; } }
                if (best >= 0) for (int k = 0; k < 3; k++) mine[best].Add(cloth[o + k]);
            }
            for (int l = 0; l < limbs.Count; l++) Measure(limbs[l], mine[l].ToArray());
        }

        static float Off(Limb l, float[] p, int o, float most) {
            var at = new int[1]; var d = new float[1];
            return l.Near.Find(p[o], p[o + 1], p[o + 2], 1, at, d, most) == 0 ? most : d[0];
        }

        static Limb Make(IList<OutfitMesh> body, int which) {
            var l = new Limb();
            var parts = LimbMeshes[which].Select(i => body[i]).ToList();
            var p = Dense(parts);
            if (which == 0) {      // the trunk ends at the shoulders
                float wide = Math.Max(body[7].Box()[1][0], body[8].Box()[1][0]) + 1;
                p = Enumerable.Range(0, p.Length / 3).Where(i => Math.Abs(p[i * 3]) < wide).SelectMany(i => new[] { p[i * 3], p[i * 3 + 1], p[i * 3 + 2] }).ToArray();
            }
            l.Skin = new OutfitMesh { P = p, Count = p.Length / 3 };
            l.Near = new NearPoints(p, Enumerable.Range(0, l.Skin.Count));
            if (which < 3) { l.Along = new float[] { 0, 1, 0 }; l.A = new float[] { 1, 0, 0 }; l.B = new float[] { 0, 0, 1 }; }
            else {
                float[] a = body[LimbMeshes[which][3]].Center(), b = body[LimbMeshes[which][1]].Center();      // upper arm to elbow
                float x = b[0] - a[0], y = b[1] - a[1], n = (float)Math.Sqrt(x * x + y * y);
                l.From = a; l.Along = new[] { x / n, y / n, 0 }; l.A = new[] { -y / n, x / n, 0 }; l.B = new float[] { 0, 0, 1 };
            }
            var t = Enumerable.Range(0, l.Skin.Count).Select(i => l.T(p, i * 3)).ToList();
            l.Lo = t.Min();
            int count = (int)((t.Max() - l.Lo) / Slice) + 1;
            l.MoveA = new float[count]; l.MoveB = new float[count]; l.Push = new float[count]; l.MidA = new float[count]; l.MidB = new float[count];
            l.EndFrom = float.MaxValue; l.EndTo = float.MinValue;
            if (Ends[which] >= 0) { var e = body[Ends[which]]; for (int i = 0; i < e.Count; i++) { float s = l.T(e.P, i * 3); l.EndFrom = Math.Min(l.EndFrom, s); l.EndTo = Math.Max(l.EndTo, s); } }
            return l;
        }

        static List<int>[] Cut(Limb l, float[] p, int count) {
            var r = Enumerable.Range(0, count).Select(i => new List<int>()).ToArray();
            for (int o = 0; o < p.Length; o += 3) { int s = (int)Math.Floor((l.T(p, o) - l.Lo) / Slice); if (s >= 0 && s < count) r[s].Add(o); }
            return r;
        }
        // The distance from the middle in every direction; below 0: nothing there. `share`: which of the sorted distances counts.
        static float[] Ring(Limb l, float[] p, List<int> use, float a, float b, float share) {
            var bins = Enumerable.Range(0, Bins).Select(i => new List<float>()).ToArray();
            foreach (int o in use) {
                double x = l.Across(p, o, l.A) - a, y = l.Across(p, o, l.B) - b;
                bins[(int)((Math.Atan2(y, x) / (2 * Math.PI) + 1) * Bins) % Bins].Add((float)Math.Sqrt(x * x + y * y));
            }
            return bins.Select(x => { if (x.Count == 0) return -1; x.Sort(); return x[(int)(share * (x.Count - 1))]; }).ToArray();
        }

        static void Measure(Limb l, float[] cloth) {
            int n = l.MoveA.Length;
            var skin = Cut(l, l.Skin.P, n); var over = Cut(l, cloth, n);
            var a = new double[n]; var b = new double[n]; var m = new double[n]; var sure = new double[n];
            for (int s = 0; s < n; s++) {
                if (skin[s].Count < Bins) { if (s > 0) { l.MidA[s] = l.MidA[s - 1]; l.MidB[s] = l.MidB[s - 1]; } continue; }
                var xs = skin[s].Select(o => l.Across(l.Skin.P, o, l.A)).ToList(); var ys = skin[s].Select(o => l.Across(l.Skin.P, o, l.B)).ToList();
                l.MidA[s] = (xs.Min() + xs.Max()) / 2; l.MidB[s] = (ys.Min() + ys.Max()) / 2;
                float[] rs = Ring(l, l.Skin.P, skin[s], l.MidA[s], l.MidB[s], 0.5f), rc = Ring(l, cloth, over[s], l.MidA[s], l.MidB[s], 0.1f);
                var use = Enumerable.Range(0, Bins).Where(i => rs[i] > 0 && rc[i] > 0).ToList();
                // half a ring says nothing about where the middle of the other half is
                if (use.Count < Bins * 0.6 || Enumerable.Range(0, Bins).Any(i => Enumerable.Range(i, Bins / 4 + 1).All(j => !use.Contains(j % Bins)))) continue;
                double[] f = Solve(use.Select(i => Tuple.Create(Math.Cos((i + 0.5) * 2 * Math.PI / Bins), Math.Sin((i + 0.5) * 2 * Math.PI / Bins), (double)(rc[i] - rs[i]))).ToList());
                a[s] = Cap(f[0], MostShift); b[s] = Cap(f[1], MostShift); m[s] = f[2]; sure[s] = use.Count;
            }
            if (sure.All(x => x == 0)) return;
            for (int s = 0; s < n; s++) {      // neighbours together, so that nothing gets a step; a slice without cloth takes what lies next to it
                double wa = 0, wb = 0, wm = 0, all = 0;
                for (double wide = 4 / Slice; all < 1e-6; wide *= 2)
                    for (int q = 0; q < n; q++) { double w = sure[q] * Math.Exp(-(q - s) * (q - s) / (2 * wide * wide)); if (w < 1e-6) continue; wa += w * a[q]; wb += w * b[q]; wm += w * m[q]; all += w; }
                l.MoveA[s] = (float)(-wa / all); l.MoveB[s] = (float)(-wb / all);
                float t = l.Lo + (s + 0.5f) * Slice;
                l.Push[s] = t >= l.EndFrom && t <= l.EndTo ? 0 : (float)Math.Max(0, Math.Min(MostPush, Room - wm / all));
            }
        }
        static double Cap(double v, double most) { return Math.Max(-most, Math.Min(most, v)); }

        // off = x * cos + y * sin + even; pockets and scabbards that stand off count little
        static double[] Solve(List<Tuple<double, double, double>> l) {
            var r = new double[3];
            var w = l.Select(x => 1.0).ToArray();
            for (int round = 0; round < 8; round++) {
                var g = new double[3, 4];
                for (int i = 0; i < l.Count; i++) {
                    double[] v = { l[i].Item1, l[i].Item2, 1 };
                    for (int j = 0; j < 3; j++) { for (int k = 0; k < 3; k++) g[j, k] += w[i] * v[j] * v[k]; g[j, 3] += w[i] * v[j] * l[i].Item3; }
                }
                for (int j = 0; j < 3; j++) g[j, j] += 0.05;
                for (int j = 0; j < 3; j++) for (int k = 0; k < 3; k++) { if (j == k) continue; double f = g[k, j] / g[j, j]; for (int c = 0; c < 4; c++) g[k, c] -= f * g[j, c]; }
                for (int j = 0; j < 3; j++) r[j] = g[j, 3] / g[j, j];
                for (int i = 0; i < l.Count; i++) w[i] = 1 / Math.Max(1, Math.Abs(l[i].Item3 - r[0] * l[i].Item1 - r[1] * l[i].Item2 - r[2]));
            }
            return r;
        }

        static float At(float[] v, float s) { s = Math.Max(0, Math.Min(v.Length - 1, s)); int i = Math.Min(v.Length - 2, (int)s); return v.Length < 2 ? v[0] : v[i] + (v[i + 1] - v[i]) * (s - i); }

        // Between two limbs a point follows both, the nearer one more. Only the place counts, so meshes that meet stay together.
        public void Apply(OutfitMesh m) {
            var p = (float[])m.P.Clone();
            for (int o = 0; o < p.Length; o += 3) {
                double all = 0; var sum = new double[3];
                var off = limbs.Select(l => Off(l, m.P, o, 60)).ToArray();
                for (int i = 0; i < limbs.Count; i++) {
                    var l = limbs[i];
                    if (off[i] > off.Min() + 15) continue;
                    double w = Math.Pow(off[i] + 1, -4);
                    float s = (l.T(m.P, o) - l.Lo) / Slice - 0.5f, push = At(l.Push, s), da = At(l.MoveA, s), db = At(l.MoveB, s);
                    double x = l.Across(m.P, o, l.A) + da - At(l.MidA, s), y = l.Across(m.P, o, l.B) + db - At(l.MidB, s), far = Math.Sqrt(x * x + y * y);
                    double outward = push * Math.Min(1, far / 3);      // not at the very middle, where outward has no direction
                    if (far > 1e-4) { da += (float)(x / far * outward); db += (float)(y / far * outward); }
                    for (int k = 0; k < 3; k++) sum[k] += w * (da * l.A[k] + db * l.B[k]);
                    all += w;
                }
                for (int k = 0; k < 3; k++) p[o + k] += (float)(sum[k] / all);
            }
            m.P = p; m.Measure();
        }

        // ---- the seam to the skin that stays visible ----
        const float SeamReach = 5, SeamWide = 3, SeamFine = 1, Gap = 0.25f;
        const int SeamRounds = 6;

        // The clothes' triangles, found by points on them.
        sealed class Cloth {
            readonly List<float> pts = new List<float>(); readonly List<OutfitMesh> of = new List<OutfitMesh>(); readonly List<int> tri = new List<int>();
            readonly NearPoints near;
            readonly int[] at = new int[8]; readonly float[] far = new float[8];
            public Cloth(IEnumerable<OutfitMesh> meshes) {
                foreach (var m in meshes)
                    for (int t = 0; t + 2 < m.Tri.Length; t += 3)
                        foreach (var p in DenseOf(m, t)) { for (int k = 0; k < 3; k++) pts.Add(p[k]); of.Add(m); tri.Add(t); }
                near = new NearPoints(pts.ToArray(), Enumerable.Range(0, tri.Count));
            }
            // Another layer lies over the skin here, so nobody sees it.
            public bool Over(float[] p, float[] n) {
                for (float h = 0.5f; h < SeamReach; h += 0.75f) if (Nearest(new[] { p[0] + n[0] * h, p[1] + n[1] * h, p[2] + n[2] * h }, 0.4f) != null) return true;
                return false;
            }
            public float[] Nearest(float[] p, float least = SeamReach) {
                int n = near.Find(p[0], p[1], p[2], at.Length, at, far, least + 1);
                float[] best = null;
                for (int i = 0; i < n; i++) {
                    var c = OnTriangle(p, of[at[i]], tri[at[i]]);
                    float d = OutfitSwing.Far(p, c);
                    if (d < least) { least = d; best = c; }
                }
                return best;
            }
        }

        static float Dot(float[] a, float[] b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
        static float[] Less(float[] a, float[] b) { return new[] { a[0] - b[0], a[1] - b[1], a[2] - b[2] }; }
        static float[] Mix3(float[] a, float[] b, float[] c, float v, float w) { return Enumerable.Range(0, 3).Select(k => a[k] + (b[k] - a[k]) * v + (c[k] - a[k]) * w).ToArray(); }
        static float[] Corner(OutfitMesh m, float[] from, int t, int k) { int o = m.Tri[t + k] * 3; return new[] { from[o], from[o + 1], from[o + 2] }; }

        // The point of a triangle nearest to p.
        static float[] OnTriangle(float[] p, OutfitMesh m, int t) {
            float[] a = Corner(m, m.P, t, 0), b = Corner(m, m.P, t, 1), c = Corner(m, m.P, t, 2), ab = Less(b, a), ac = Less(c, a), ap = Less(p, a), bp = Less(p, b), cp = Less(p, c);
            float d1 = Dot(ab, ap), d2 = Dot(ac, ap), d3 = Dot(ab, bp), d4 = Dot(ac, bp), d5 = Dot(ab, cp), d6 = Dot(ac, cp);
            if (d1 <= 0 && d2 <= 0) return a;
            if (d3 >= 0 && d4 <= d3) return b;
            if (d6 >= 0 && d5 <= d6) return c;
            float vc = d1 * d4 - d3 * d2, vb = d5 * d2 - d1 * d6, va = d3 * d6 - d5 * d4;
            if (vc <= 0 && d1 >= 0 && d3 <= 0) return Mix3(a, b, c, d1 / Math.Max(1e-9f, d1 - d3), 0);
            if (vb <= 0 && d2 >= 0 && d6 <= 0) return Mix3(a, b, c, 0, d2 / Math.Max(1e-9f, d2 - d6));
            if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) { float w = (d4 - d3) / Math.Max(1e-9f, d4 - d3 + d5 - d6); return Mix3(a, b, c, 1 - w, w); }
            float all = va + vb + vc;
            return all <= 1e-12f ? a : Mix3(a, b, c, vb / all, vc / all);
        }

        // Points on one triangle, about a centimetre and a half apart.
        static IEnumerable<float[]> DenseOf(OutfitMesh m, int t) { return Spread(m, t).Select(x => Mix3(Corner(m, m.P, t, 0), Corner(m, m.P, t, 1), Corner(m, m.P, t, 2), x[0], x[1])); }
        static IEnumerable<float[]> Spread(OutfitMesh m, int t) {
            float[] a = Corner(m, m.P, t, 0), b = Corner(m, m.P, t, 1), c = Corner(m, m.P, t, 2);
            int n = Math.Min(12, 1 + (int)(Math.Max(OutfitSwing.Far(a, b), Math.Max(OutfitSwing.Far(a, c), OutfitSwing.Far(b, c))) / 1.5f));
            for (int i = 0; i <= n; i++) for (int j = 0; i + j <= n; j++) yield return new[] { i / (float)n, j / (float)n };
        }

        // Places of visible skin that lie outside the clothes right beneath them: where the clothes are, and how they must move.
        // Bare skin beside a hem or above a collar is not one: the nearest cloth lies to its side there, not beneath it.
        static List<float[][]> Pokes(List<float[][]> skin, IEnumerable<OutfitMesh> clothes) {
            var cloth = new Cloth(clothes);
            var r = new List<float[][]>();
            foreach (var s in skin) {
                var c = cloth.Nearest(s[0]);
                if (c == null) continue;
                var up = Less(s[0], c);
                float high = Dot(up, s[1]), far = (float)Math.Sqrt(Dot(up, up));
                if (high <= -Gap || far > 0.3f && high < 0.7f * far || cloth.Over(s[0], s[1])) continue;
                r.Add(new[] { c, s[1].Select(x => x * (high + Gap)).ToArray() });
            }
            return r;
        }
        static List<float[][]> SkinPoints(OutfitMesh skin) {
            var r = new List<float[][]>();
            for (int t = 0; t + 2 < skin.Tri.Length; t += 3)
                foreach (var x in Spread(skin, t)) {
                    var n = Mix3(Corner(skin, skin.N, t, 0), Corner(skin, skin.N, t, 1), Corner(skin, skin.N, t, 2), x[0], x[1]);
                    float len = (float)Math.Sqrt(Dot(n, n));
                    if (len > 1e-3f) r.Add(new[] { Mix3(Corner(skin, skin.P, t, 0), Corner(skin, skin.P, t, 1), Corner(skin, skin.P, t, 2), x[0], x[1]), n.Select(k => k / len).ToArray() });
                }
            return r;
        }
        // How far visible skin still stands out of the clothes (cm).
        internal static float Standing(OutfitMesh skin, IList<OutfitMesh> clothes) { return Pokes(SkinPoints(skin), clothes).Select(x => (float)Math.Sqrt(Dot(x[1], x[1])) - Gap).DefaultIfEmpty(0).Max(); }

        // The game hides skin by whole parts only. Where a part has to stay visible, the clothes are drawn out to it: over skin that pokes
        // through between their points, and up to the edge of a part whose neighbour is hidden. Wide and soft first, then the rest closely.
        public static void CloseSeam(OutfitMesh skin, IList<OutfitMesh> clothes) {
            var points = SkinPoints(skin);
            foreach (var m in clothes) m.P = (float[])m.P.Clone();
            for (int round = 0; round < SeamRounds; round++) {
                var pokes = Pokes(points, clothes);
                if (pokes.Count == 0) break;
                float wide = round < SeamRounds / 2 ? SeamWide : SeamFine;
                var near = new NearPoints(pokes.SelectMany(x => x[0]).ToArray(), Enumerable.Range(0, pokes.Count));
                var at = new int[24]; var far = new float[24];
                foreach (var m in clothes)
                    for (int o = 0; o < m.P.Length; o += 3) {
                        int n = near.Find(m.P[o], m.P[o + 1], m.P[o + 2], at.Length, at, far, 3 * wide);
                        if (n == 0) continue;
                        double all = 0, most = 0; var sum = new double[3];
                        for (int i = 0; i < n; i++) {
                            double w = Math.Exp(-far[i] * far[i] / (2 * wide * wide));
                            all += w; most = Math.Max(most, w);
                            for (int k = 0; k < 3; k++) sum[k] += w * pokes[at[i]][1][k];
                        }
                        // fades out to nothing at the edge of the reach, so that no step is left
                        double fade = Math.Max(0, (most - Math.Exp(-4.5)) / (1 - Math.Exp(-4.5)));
                        if (all > 0) for (int k = 0; k < 3; k++) m.P[o + k] += (float)(fade * sum[k] / all);
                    }
            }
            foreach (var m in clothes) m.Measure();
        }

        // Points all over the surface, close enough to leave no holes in big triangles.
        internal static float[] Dense(IEnumerable<OutfitMesh> meshes) {
            var pts = new List<float>();
            foreach (var m in meshes)
                for (int t = 0; t + 2 < m.Tri.Length; t += 3) {
                    int a = m.Tri[t] * 3, b = m.Tri[t + 1] * 3, c = m.Tri[t + 2] * 3;
                    double len = 0;
                    for (int k = 0; k < 3; k++) len = Math.Max(len, Math.Max(Math.Abs(m.P[a + k] - m.P[b + k]), Math.Max(Math.Abs(m.P[a + k] - m.P[c + k]), Math.Abs(m.P[b + k] - m.P[c + k]))));
                    int n = Math.Min(8, 1 + (int)(len / 1.5));
                    for (int i = 0; i <= n; i++) for (int j = 0; i + j <= n; j++) for (int k = 0; k < 3; k++)
                        pts.Add((m.P[a + k] * i + m.P[b + k] * j + m.P[c + k] * (n - i - j)) / n);
                }
            return pts.ToArray();
        }
    }
}
