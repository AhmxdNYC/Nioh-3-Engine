using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace Shrine {
    // 16-bit floats, which the old Windows build has no type for.
    public static class Half16 {
        public static float Read(byte[] b, int o) { return ToFloat(BitConverter.ToUInt16(b, o)); }
        public static float ToFloat(ushort h) {
            int e = (h >> 10) & 31, m = h & 1023;
            double v = e == 0 ? m * Math.Pow(2, -24) : e == 31 ? (m == 0 ? double.PositiveInfinity : double.NaN) : (1 + m / 1024.0) * Math.Pow(2, e - 15);
            return (float)((h & 0x8000) != 0 ? -v : v);
        }
        public static ushort FromFloat(float f) {
            int sign = f < 0 ? 0x8000 : 0;
            double a = Math.Abs((double)f);
            if (double.IsNaN(a)) return 0;
            if (a >= 65504) return (ushort)(sign | 0x7BFF);
            if (a < Math.Pow(2, -14)) return (ushort)(sign | (int)Math.Round(a * Math.Pow(2, 24)));
            int e = (int)Math.Floor(Math.Log(a, 2));
            if (Math.Pow(2, e) > a) e--;
            int m = (int)Math.Round((a / Math.Pow(2, e) - 1) * 1024);
            if (m == 1024) { m = 0; e++; }
            return (ushort)(sign | ((e + 15) << 10) | m);
        }
    }

    // A triangle mesh with bone weights, in the pose both games model in (cm, y up, +x is the left hand).
    public sealed class OutfitMesh {
        public const int MaxInfluences = 8;
        public string Name = "";
        public int Count;                 // vertices
        public float[] P, N, T, UV;       // 3, 3, 4, 2 per vertex
        public int[] Tri;
        public int[] Bone;                // MaxInfluences per vertex; -1 = unused. In a Nioh 2 mesh: the slot in its own bone list
        public float[] Weight;
        public bool Skinned { get { return Bone != null; } }

        public float MinY = float.MaxValue, MaxY = float.MinValue;
        public float[] Center() {
            var c = new double[3];
            for (int i = 0; i < Count; i++) for (int k = 0; k < 3; k++) c[k] += P[i * 3 + k];
            return c.Select(x => (float)(x / Math.Max(1, Count))).ToArray();
        }
        public int BonesUsed() { return Bone == null ? 0 : new HashSet<int>(Bone.Where((b, i) => Weight[i] > 0)).Count; }
        // The two corners of the box around it.
        public float[][] Box() {
            var r = new[] { new[] { float.MaxValue, float.MaxValue, float.MaxValue }, new[] { float.MinValue, float.MinValue, float.MinValue } };
            for (int i = 0; i < Count * 3; i++) { r[0][i % 3] = Math.Min(r[0][i % 3], P[i]); r[1][i % 3] = Math.Max(r[1][i % 3], P[i]); }
            return r;
        }
        public void Scale(float s) { for (int i = 0; i < P.Length; i++) P[i] *= s; Measure(); }
        public void Measure() {
            MinY = float.MaxValue; MaxY = float.MinValue;
            for (int i = 0; i < Count; i++) { MinY = Math.Min(MinY, P[i * 3 + 1]); MaxY = Math.Max(MaxY, P[i * 3 + 1]); }
        }

        // The surface around each point (a third of each triangle at it).
        public double[] PointAreas() {
            var r = new double[Count];
            for (int t = 0; t + 2 < Tri.Length; t += 3) {
                double a = Area(t) / 3;
                for (int k = 0; k < 3; k++) r[Tri[t + k]] += a;
            }
            return r;
        }
        public double Area(int t) {
            int a = Tri[t] * 3, b = Tri[t + 1] * 3, c = Tri[t + 2] * 3;
            double ux = P[b] - P[a], uy = P[b + 1] - P[a + 1], uz = P[b + 2] - P[a + 2], vx = P[c] - P[a], vy = P[c + 1] - P[a + 1], vz = P[c + 2] - P[a + 2];
            double x = uy * vz - uz * vy, y = uz * vx - ux * vz, z = ux * vy - uy * vx;
            return Math.Sqrt(x * x + y * y + z * z) / 2;
        }

        // Connected parts (shared vertices; vertices at the same place count as one). Returns the part of each vertex.
        public int[] Parts(out int parts) {
            var up = Enumerable.Range(0, Count).ToArray();
            Func<int, int> find = i => { while (up[i] != i) { up[i] = up[up[i]]; i = up[i]; } return i; };
            var at = new Dictionary<Tuple<float, float, float>, int>();
            for (int i = 0; i < Count; i++) {
                var k = Tuple.Create(P[i * 3], P[i * 3 + 1], P[i * 3 + 2]);
                int o;
                if (at.TryGetValue(k, out o)) up[find(i)] = find(o); else at[k] = i;
            }
            for (int t = 0; t + 2 < Tri.Length; t += 3) { up[find(Tri[t])] = find(Tri[t + 1]); up[find(Tri[t + 1])] = find(Tri[t + 2]); }
            var ids = new Dictionary<int, int>();
            var r = new int[Count];
            for (int i = 0; i < Count; i++) {
                int f = find(i), id;
                if (!ids.TryGetValue(f, out id)) ids[f] = id = ids.Count;
                r[i] = id;
            }
            parts = ids.Count;
            return r;
        }

        // Keeps only the used vertices, and only triangles for which `keep` says yes (null: all).
        public OutfitMesh Compact(Func<int, bool> keep) {
            var map = new Dictionary<int, int>();
            var order = new List<int>();
            var tri = new List<int>();
            for (int t = 0; t + 2 < Tri.Length; t += 3) {
                if (keep != null && !keep(t)) continue;
                for (int k = 0; k < 3; k++) {
                    int id;
                    if (!map.TryGetValue(Tri[t + k], out id)) { map[Tri[t + k]] = id = order.Count; order.Add(Tri[t + k]); }
                    tri.Add(id);
                }
            }
            var m = new OutfitMesh { Name = Name, Count = order.Count, Tri = tri.ToArray() };
            m.P = Pick(P, 3, order); m.N = Pick(N, 3, order); m.T = Pick(T, 4, order); m.UV = Pick(UV, 2, order);
            if (Bone != null) { m.Bone = Pick(Bone, MaxInfluences, order); m.Weight = Pick(Weight, MaxInfluences, order); }
            m.Measure();
            return m;
        }
        static T1[] Pick<T1>(T1[] a, int n, List<int> order) {
            var r = new T1[order.Count * n];
            for (int i = 0; i < order.Count; i++) Array.Copy(a, order[i] * n, r, i * n, n);
            return r;
        }
    }

    // Reads the buffers of a Nioh 1 or Nioh 2 mod. The layouts are those its mods come in; one that is not known is refused, never guessed.
    public static class Nioh2Mesh {
        const long MaxBufferBytes = 64L << 20;
        const int MaxTriangles = 2000000;

        internal sealed class Layout { public int W0 = -1, W1 = -1, WN = 4, B0 = -1, B1 = -1, N, UV, T; public bool Wide; }

        internal static Layout For(int stride, bool twoWeights) {
            switch (stride) {
                case 36: return new Layout { N = 12, UV = 24, T = 28 };
                case 44: return new Layout { W0 = 12, WN = 2, B0 = 16, N = 20, UV = 32, T = 36 };
                case 48: return twoWeights ? new Layout { W0 = 12, WN = 2, B0 = 16, N = 20, UV = 36, T = 40 }
                                           : new Layout { W0 = 12, B0 = 20, N = 24, UV = 36, T = 40 };
                case 52: return new Layout { W0 = 12, B0 = 20, N = 28, UV = 40, T = 44 };
                case 60: return new Layout { W0 = 12, W1 = 20, B0 = 28, B1 = 32, N = 36, UV = 48, T = 52 };
                case 68: return new Layout { W0 = 12, W1 = 20, B0 = 28, B1 = 36, Wide = true, N = 44, UV = 56, T = 60 };
                case 72: return new Layout { W0 = 12, W1 = 20, B0 = 28, B1 = 32, N = 36, UV = 60, T = 64 };
                default: return null;
            }
        }

        public static OutfitMesh Read(Nioh2Draw d) {
            byte[] v = Bytes(d.Vb), ib = Bytes(d.Ib);
            int n = v.Length / d.Stride;
            if (n < 3) throw new IOException("The mesh " + d.Name + " is empty.");
            Layout l = For(d.Stride, false);
            // two mods share stride 48; the right reading has normals of length one
            if (d.Stride == 48 && UnitNormals(v, d.Stride, n, 24) < 0.9 && UnitNormals(v, d.Stride, n, 20) > 0.9) l = For(48, true);
            if (l == null || UnitNormals(v, d.Stride, n, l.N) < 0.9) throw new IOException("The mesh " + d.Name + " has a layout Mod Forge does not know (" + d.Stride + " bytes per point).");

            if (d.Stride == 52) l.Wide = WideSlots(v, d.Stride, n, l);

            int size = d.Index32 ? 4 : 2, have = ib.Length / size, first = Math.Min(d.First, have);
            int count = d.Count < 0 ? have - first : Math.Min(d.Count, have - first);
            count -= count % 3;
            if (count == 0) throw new IOException("The mesh " + d.Name + " has no triangles.");
            if (count / 3 > MaxTriangles) throw new IOException("The mesh " + d.Name + " is too big.");
            var m = new OutfitMesh { Name = d.Name, Count = n, P = new float[n * 3], N = new float[n * 3], T = new float[n * 4], UV = new float[n * 2] };
            if (l.W0 >= 0) {
                m.Bone = Enumerable.Repeat(-1, n * OutfitMesh.MaxInfluences).ToArray();
                m.Weight = new float[n * OutfitMesh.MaxInfluences];
            }
            for (int i = 0; i < n; i++) {
                int o = i * d.Stride;
                for (int k = 0; k < 3; k++) m.P[i * 3 + k] = Clean(BitConverter.ToSingle(v, o + 4 * k), 1000);
                for (int k = 0; k < 3; k++) m.N[i * 3 + k] = Clean(Half16.Read(v, o + l.N + 2 * k), 1);
                for (int k = 0; k < 2; k++) m.UV[i * 2 + k] = Clean(Half16.Read(v, o + l.UV + 2 * k), 1000);
                for (int k = 0; k < 4; k++) m.T[i * 4 + k] = Clean(Half16.Read(v, o + l.T + 2 * k), 1);
                if (l.W0 < 0) continue;
                for (int k = 0; k < (l.W1 >= 0 ? 8 : l.WN); k++) {
                    float w = Clean(Half16.Read(v, o + (k < 4 ? l.W0 + 2 * k : l.W1 + 2 * (k - 4))), 1);
                    if (w <= 0) continue;
                    int at = o + (k < 4 ? l.B0 : l.B1), kk = k & 3;
                    m.Bone[i * 8 + k] = l.Wide ? BitConverter.ToUInt16(v, at + 2 * kk) : v[at + kk];
                    m.Weight[i * 8 + k] = w;
                }
            }
            var tri = new List<int>(count);
            for (int t = 0; t < count; t += 3) {
                var c = new int[3];
                bool ok = true;
                for (int k = 0; k < 3; k++) {
                    int at = (first + t + k) * size;
                    long idx = (d.Index32 ? BitConverter.ToUInt32(ib, at) : BitConverter.ToUInt16(ib, at)) + (long)d.Base;
                    if (idx < 0 || idx >= n) { ok = false; break; }
                    c[k] = (int)idx;
                }
                if (ok && c[0] != c[1] && c[1] != c[2] && c[0] != c[2]) tri.AddRange(c);
            }
            if (tri.Count * 2 < count) throw new IOException("The mesh " + d.Name + " does not fit its triangle list.");
            m.Tri = tri.ToArray();
            return m.Compact(null);
        }

        static byte[] Bytes(string f) {
            if (new FileInfo(f).Length > MaxBufferBytes) throw new IOException(Path.GetFileName(f) + " is too big.");
            return File.ReadAllBytes(f);
        }
        static float Clean(float f, float max) { return float.IsNaN(f) ? 0 : Math.Max(-max, Math.Min(max, f)); }

        // Bone slots of two bytes or of one, with the same room for both. Slots are three apart: a second one-byte slot read as the upper half
        // of a two-byte one makes a number no bone list reaches.
        static bool WideSlots(byte[] v, int stride, int n, Layout l) {
            for (int i = 0; i < n; i++)
                for (int k = 0; k < 4; k++)
                    if (Half16.Read(v, i * stride + l.W0 + 2 * k) > 0 && v[i * stride + l.B0 + 2 * k + 1] > 2) return false;
            return true;
        }

        static double UnitNormals(byte[] v, int stride, int n, int at) {
            int step = Math.Max(1, n / 500), seen = 0, good = 0;
            for (int i = 0; i < n; i += step, seen++) {
                double s = 0;
                for (int k = 0; k < 3; k++) { double x = Half16.Read(v, i * stride + at + 2 * k); s += x * x; }
                if (s > 0.8 && s < 1.2) good++;
            }
            return (double)good / Math.Max(1, seen);
        }
    }
}
