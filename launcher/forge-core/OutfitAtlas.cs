using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Threading.Tasks;

namespace Shrine {
    // Several sets of pictures in one: a Nioh 3 armor mesh has room for one set, a Nioh 2 mod often brings one per piece. Every set gets
    // a rectangle that holds just the part of its pictures that is used, repeated where the mesh repeats it.
    public sealed class OutfitAtlas {
        const float Gap = 3f / 1024;       // room at each side so that neighbours do not bleed in
        const float MaxSpan = 8;

        public sealed class Item {
            public Dictionary<int, string> Files;     // ps-t number -> file
            public bool Hair;
            public List<OutfitMesh> Meshes = new List<OutfitMesh>();
            public double Area;
            internal float U0, V0, U1, V1;            // the part of the picture that is used
            internal float X, Y, W, H;                // where it goes, 0 to 1
        }
        public readonly List<Item> Items = new List<Item>();

        public void Add(OutfitMesh m, Dictionary<int, string> files, bool hair) {
            var it = Items.FirstOrDefault(x => x.Hair == hair && x.Files.Count == files.Count && files.All(f => x.Files.ContainsKey(f.Key) && x.Files[f.Key] == f.Value));
            if (it == null) Items.Add(it = new Item { Files = files, Hair = hair });
            it.Meshes.Add(m);
            for (int t = 0; t + 2 < m.Tri.Length; t += 3) it.Area += m.Area(t);
        }

        // Places the sets and moves the meshes' picture coordinates there.
        public void Lay() {
            foreach (var it in Items) {
                foreach (var m in it.Meshes) Shift(m);
                it.U0 = it.V0 = float.MaxValue; it.U1 = it.V1 = float.MinValue;
                foreach (var m in it.Meshes)
                    for (int i = 0; i < m.Count; i++) {
                        it.U0 = Math.Min(it.U0, m.UV[i * 2]); it.U1 = Math.Max(it.U1, m.UV[i * 2]);
                        it.V0 = Math.Min(it.V0, m.UV[i * 2 + 1]); it.V1 = Math.Max(it.V1, m.UV[i * 2 + 1]);
                    }
                it.U1 = Math.Min(it.U0 + MaxSpan, Math.Max(it.U1, it.U0 + 0.01f)); it.V1 = Math.Min(it.V0 + MaxSpan, Math.Max(it.V1, it.V0 + 0.01f));
            }
            Divide(Items.OrderByDescending(x => x.Area).ToList(), 0, 0, 1, 1);
            foreach (var it in Items)
                foreach (var m in it.Meshes)
                    for (int i = 0; i < m.Count; i++) {
                        float u = (Math.Min(m.UV[i * 2], it.U1) - it.U0) / (it.U1 - it.U0), v = (Math.Min(m.UV[i * 2 + 1], it.V1) - it.V0) / (it.V1 - it.V0);
                        m.UV[i * 2] = it.X + Gap + u * (it.W - 2 * Gap); m.UV[i * 2 + 1] = it.Y + Gap + v * (it.H - 2 * Gap);
                    }
        }

        // Parts of a mesh may lie whole pictures apart; without moving them together they would only waste room.
        static void Shift(OutfitMesh m) {
            int n;
            int[] part = m.Parts(out n);
            var lo = Enumerable.Repeat(float.MaxValue, n * 2).ToArray();
            for (int i = 0; i < m.Count * 2; i++) { int p = part[i / 2] * 2 + (i & 1); lo[p] = Math.Min(lo[p], m.UV[i]); }
            for (int i = 0; i < m.Count * 2; i++) m.UV[i] -= (float)Math.Floor(lo[part[i / 2] * 2 + (i & 1)] + 0.001f);
        }

        // Halves the room along its longer side, so that both halves carry about the same surface.
        static void Divide(List<Item> l, float x, float y, float w, float h) {
            if (l.Count == 0) return;
            if (l.Count == 1) { l[0].X = x; l[0].Y = y; l[0].W = w; l[0].H = h; return; }
            var a = new List<Item>(); var b = new List<Item>(); double sa = 0, sb = 0;
            foreach (var it in l) if (sa <= sb) { a.Add(it); sa += it.Area; } else { b.Add(it); sb += it.Area; }
            if (w >= h) { Divide(a, x, y, w / 2, h); Divide(b, x + w / 2, y, w / 2, h); }
            else { Divide(a, x, y, w, h / 2); Divide(b, x, y + h / 2, w, h / 2); }
        }

        // One combined picture. `source` gives the picture of a set (null: `plain` of that set), `change` turns its pixels into Nioh 3's;
        // where `holes` says no, alpha is not kept.
        public Picture Paint(int w, int h, Func<Item, Picture> source, Func<Item, byte[]> plain, Action<byte[], int> change, Func<Item, bool> holes) {
            var r = new Picture(w, h);
            foreach (var it in Items) {
                int x0 = (int)Math.Round(it.X * w), x1 = (int)Math.Round((it.X + it.W) * w), y0 = (int)Math.Round(it.Y * h), y1 = (int)Math.Round((it.Y + it.H) * h);
                Picture s = source(it);
                bool solid = holes != null && !holes(it);
                byte[] flat = s == null ? plain(it) : null;
                float du = s == null ? 0 : (it.U1 - it.U0) / ((it.W - 2 * Gap) * w) * s.W, dv = s == null ? 0 : (it.V1 - it.V0) / ((it.H - 2 * Gap) * h) * s.H;   // source pixels a step
                while (s != null && Math.Min(du, dv) > 2 && s.W > 4 && s.H > 4) { s = s.Half(); du /= 2; dv /= 2; }
                int nx = Math.Max(1, Math.Min(8, (int)Math.Ceiling(du))), ny = Math.Max(1, Math.Min(8, (int)Math.Ceiling(dv)));
                Picture src = s;
                Parallel.For(y0, y1, y => {
                    var sum = new float[4];
                    for (int x = x0; x < x1; x++) {
                        int o = (y * w + x) * 4;
                        if (src == null) Buffer.BlockCopy(flat, 0, r.Px, o, 4);
                        else {
                            Array.Clear(sum, 0, 4);
                            for (int j = 0; j < ny; j++)
                                for (int i = 0; i < nx; i++) {
                                    float u = it.U0 + ((x + (i + 0.5f) / nx) / w - it.X - Gap) / (it.W - 2 * Gap) * (it.U1 - it.U0);
                                    float v = it.V0 + ((y + (j + 0.5f) / ny) / h - it.Y - Gap) / (it.H - 2 * Gap) * (it.V1 - it.V0);
                                    Sample(src, u * src.W - 0.5f, v * src.H - 0.5f, sum);
                                }
                            for (int k = 0; k < 4; k++) r.Px[o + k] = (byte)Math.Max(0, Math.Min(255, sum[k] / (nx * ny) + 0.5f));
                        }
                        if (solid) r.Px[o + 3] = 255;
                        change(r.Px, o);
                    }
                });
            }
            return r;
        }
        static void Sample(Picture p, float x, float y, float[] sum) {
            int ix = (int)Math.Floor(x), iy = (int)Math.Floor(y);
            float fx = x - ix, fy = y - iy;
            int x0 = Wrap(ix, p.W), x1 = Wrap(ix + 1, p.W), y0 = Wrap(iy, p.H), y1 = Wrap(iy + 1, p.H);
            for (int k = 0; k < 4; k++)
                sum[k] += (p.Px[(y0 * p.W + x0) * 4 + k] * (1 - fx) + p.Px[(y0 * p.W + x1) * 4 + k] * fx) * (1 - fy) + (p.Px[(y1 * p.W + x0) * 4 + k] * (1 - fx) + p.Px[(y1 * p.W + x1) * 4 + k] * fx) * fy;
        }
        static int Wrap(int v, int n) { v %= n; return v < 0 ? v + n : v; }
    }
}
