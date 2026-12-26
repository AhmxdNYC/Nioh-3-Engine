using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace Shrine {
    // A Nioh 3 model (.g1m): read its skeleton and meshes, and put other meshes in place of its own. The skeleton, the cloth physics
    // and everything not understood here stay as they are.
    public sealed class G1mFile {
        public const int MaxBonesPerMesh = 80;    // a vertex names a bone as slot * 3 in one byte
        public const int MaxPoints = 65535;       // 16-bit triangle lists
        const int Stride = 56, SubInts = 14;
        const uint SecMaterials = 0x10002, SecVertices = 0x10004, SecLayouts = 0x10005, SecPalettes = 0x10006, SecIndices = 0x10007, SecMeshes = 0x10008, SecGroups = 0x10009;

        sealed class Chunk { public string Tag; public byte[] Raw; }
        sealed class Joint { public int Parent; public double[] Q, P; }                       // in the world
        sealed class Buf { public uint Head, Tail; public int Stride, Count; public byte[] Data; }
        sealed class Attr { public int Buffer, Offset; public byte Type, Pad, Sem, Layer; }
        sealed class Lay { public int[] Buffers; public List<Attr> Attrs = new List<Attr>(); }
        public sealed class TexUse { public int Index, Type, Sub; }

        byte[] head;                        // the file header
        List<Chunk> chunks = new List<Chunk>();
        List<Joint> joints = new List<Joint>();
        Dictionary<int, int> byBone = new Dictionary<int, int>();     // bone number (the same in every outfit) -> joint
        Dictionary<int, int> boneOf = new Dictionary<int, int>();
        byte[] geoHead;
        List<KeyValuePair<uint, byte[]>> sections = new List<KeyValuePair<uint, byte[]>>();   // body without its 12-byte header
        Dictionary<uint, int> counts = new Dictionary<uint, int>();
        List<Buf> vbs = new List<Buf>();
        List<Lay> lays = new List<Lay>();
        List<List<uint[]>> pals = new List<List<uint[]>>();           // {matrix, physics, joint}
        List<Buf> ibs = new List<Buf>();
        List<uint[]> subs = new List<uint[]>();
        List<float[]> matrices = new List<float[]>();
        public List<List<TexUse>> Materials = new List<List<TexUse>>();
        HashSet<int> clothDraws = new HashSet<int>();                 // meshes the game drives as cloth

        public int MeshCount { get { return subs.Count; } }
        public bool HasBone(int bone) { return byBone.ContainsKey(bone); }
        public int ParentBone(int bone) {
            int j, b;
            if (!byBone.TryGetValue(bone, out j)) return -1;
            for (j = joints[j].Parent; j >= 0; j = joints[j].Parent) if (boneOf.TryGetValue(j, out b)) return b;
            return -1;
        }
        public float[] BonePos(int bone) { return joints[byBone[bone]].P.Select(x => (float)x).ToArray(); }
        public IEnumerable<int> Bones { get { return byBone.Keys; } }

        // ---- reading ----
        public static G1mFile Read(byte[] d) {
            try { return new G1mFile(d); }
            catch (IndexOutOfRangeException) { throw new IOException("A Nioh 3 model could not be read."); }
            catch (ArgumentException) { throw new IOException("A Nioh 3 model could not be read."); }
            catch (KeyNotFoundException) { throw new IOException("A Nioh 3 model could not be read."); }
        }

        static uint U(byte[] d, int o) { return BitConverter.ToUInt32(d, o); }
        static float F(byte[] d, int o) { return BitConverter.ToSingle(d, o); }
        static byte[] Cut(byte[] d, int o, int n) { var r = new byte[n]; Buffer.BlockCopy(d, o, r, 0, n); return r; }

        G1mFile(byte[] d) {
            if (d.Length < 24 || U(d, 0) != 0x47314D5F) throw new IOException("Not a Nioh 3 model.");
            int first = (int)U(d, 12), n = (int)U(d, 20), o = first;
            if (n > 64) throw new IOException("Not a Nioh 3 model.");
            head = Cut(d, 0, first);
            for (int i = 0; i < n; i++) {
                int size = (int)U(d, o + 8);
                if (size < 12) throw new IOException("A Nioh 3 model could not be read.");
                chunks.Add(new Chunk { Tag = new string(new[] { (char)d[o + 3], (char)d[o + 2], (char)d[o + 1], (char)d[o] }), Raw = Cut(d, o, size) });
                o += size;
            }
            ReadSkeleton(One("G1MS").Raw);
            byte[] m = One("G1MM").Raw;
            for (int i = 0, c = (int)U(m, 12); i < c; i++) matrices.Add(Enumerable.Range(0, 16).Select(k => F(m, 16 + 64 * i + 4 * k)).ToArray());
            ReadGeometry(One("G1MG").Raw);
            ReadChains();
        }

        Chunk One(string tag) {
            var c = chunks.FirstOrDefault(x => x.Tag == tag);
            if (c == null) throw new IOException("This Nioh 3 model has no " + tag + " part.");
            return c;
        }

        void ReadSkeleton(byte[] d) {
            int at = (int)U(d, 12), nj = BitConverter.ToUInt16(d, 20), ni = BitConverter.ToUInt16(d, 22);
            for (int i = 0; i < nj; i++) {
                int q = at + 48 * i;
                int parent = BitConverter.ToInt32(d, q + 12);
                var r = Enumerable.Range(0, 4).Select(k => (double)F(d, q + 16 + 4 * k)).ToArray();
                var p = Enumerable.Range(0, 3).Select(k => (double)F(d, q + 32 + 4 * k)).ToArray();
                if (parent < 0 || parent >= i) joints.Add(new Joint { Parent = -1, Q = r, P = p });
                else {
                    var up = joints[parent];
                    var t = Turn(up.Q, p);
                    joints.Add(new Joint { Parent = parent, Q = Mul(up.Q, r), P = new[] { up.P[0] + t[0], up.P[1] + t[1], up.P[2] + t[2] } });
                }
            }
            for (int i = 0; i < ni; i++) {
                int j = BitConverter.ToUInt16(d, 28 + 2 * i);
                if (j == 0xFFFF || j >= nj) continue;
                byBone[i] = j;
                if (!boneOf.ContainsKey(j)) boneOf[j] = i;
            }
        }
        static double[] Turn(double[] q, double[] v) {
            double x = q[0], y = q[1], z = q[2], w = q[3];
            double tx = y * v[2] - z * v[1] + w * v[0], ty = z * v[0] - x * v[2] + w * v[1], tz = x * v[1] - y * v[0] + w * v[2];
            return new[] { v[0] + 2 * (y * tz - z * ty), v[1] + 2 * (z * tx - x * tz), v[2] + 2 * (x * ty - y * tx) };
        }
        static double[] Mul(double[] a, double[] b) {
            return new[] { a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1], a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
                           a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3], a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2] };
        }

        // From the model's space into the bone's, for row vectors.
        internal float[] InverseBind(int bone) {
            var j = joints[byBone[bone]];
            var m = new float[16];
            for (int c = 0; c < 3; c++) {
                var axis = Turn(j.Q, new[] { c == 0 ? 1.0 : 0, c == 1 ? 1.0 : 0, c == 2 ? 1.0 : 0 });
                for (int r = 0; r < 3; r++) m[r * 4 + c] = (float)axis[r];
                m[12 + c] = (float)-(axis[0] * j.P[0] + axis[1] * j.P[1] + axis[2] * j.P[2]);
            }
            m[15] = 1;
            return m;
        }

        // ---- moving chains ----
        // A row of bones the game lets swing (part 0x30006 of the NUNO chunk). Its places are written there once more, in the model's space.
        public sealed class Chain {
            public int[] Bones;                 // from where it is attached to the tip
            public int Root;                    // the bone it is attached to
            internal int Points;                // of the first point in the chunk: place, turn, the point before, how far along, kind
        }
        public readonly List<Chain> Chains = new List<Chain>();

        void ReadChains() {
            var c = chunks.FirstOrDefault(x => x.Tag == "NUNO");
            if (c == null || c.Raw.Length < 16) return;
            byte[] d = c.Raw;
            int o = 16;
            for (int i = 0, n = (int)U(d, 12); i < n && i < 64 && o + 12 <= d.Length; i++) {
                int size = (int)U(d, o + 4);
                if (size < 12 || size > d.Length - o) return;
                if (U(d, o) == 0x30006) {
                    var l = ChainsIn(d, o + 12, o + size, (int)U(d, o + 8));
                    if (l != null) Chains.AddRange(l);
                }
                o += size;
            }
        }
        // Null when a byte is left over or missing: then the layout is not the known one and nothing of it is touched.
        List<Chain> ChainsIn(byte[] d, int o, int end, int count) {
            var r = new List<Chain>();
            for (int i = 0; i < count; i++) {
                if (o + 40 > end) return null;
                int points = (int)U(d, o), bones = (int)U(d, o + 8), more = (int)U(d, o + 20), at = o + 32;
                if (points < 1 || points > 256 || bones < 0 || bones > 256 || more < 0 || more > 256) return null;
                for (int k = 0; k < 2; k++) { if (at + 4 > end) return null; int len = (int)U(d, at); if (len < 4 || (len & 3) != 0 || len > end - at) return null; at += len; }
                var c = new Chain { Points = at };
                at += 40 * points;
                if (at + 8 * bones > end) return null;
                c.Root = (int)U(d, c.Points + 28);
                c.Bones = Enumerable.Range(0, bones).Select(k => (int)U(d, at + 8 * k + 4)).ToArray();
                bool row = bones == points && points > 1 && Enumerable.Range(0, bones).All(k => U(d, at + 8 * k) == k && byBone.ContainsKey(c.Bones[k]) && (k == 0 || U(d, c.Points + 40 * k + 28) == k - 1 && joints[byBone[c.Bones[k]]].Parent == byBone[c.Bones[k - 1]]));
                at += 8 * bones;
                for (int k = 0; k < more; k++) { if (at + 8 > end) return null; int len = (int)(U(d, at + 4) >> 16); if (len < 8 || (len & 3) != 0 || len > end - at) return null; at += len; }
                if (row && byBone.ContainsKey(c.Root)) r.Add(c);
                o = at;
            }
            return o == end ? r : null;
        }

        // Puts a chain somewhere else: its bones lie on `at`, one each, and it hangs on the bone `root`. How it swings stays the armor's.
        public void MoveChain(Chain c, float[][] at, int root) {
            int[] js = c.Bones.Select(b => byBone[b]).ToArray();
            int up = byBone[root];
            if (at.Length != js.Length || up >= js[0]) throw new IOException("This chain cannot hang there.");
            byte[] s = One("G1MS").Raw, n = One("NUNO").Raw;
            int table = (int)U(s, 12);
            float whole = 0, way = 0;
            for (int i = 1; i < at.Length; i++) whole += OutfitSwing.Far(at[i - 1], at[i]);
            var old = js.Select(j => joints[j]).ToArray();
            for (int i = 0; i < js.Length; i++) {
                // the turn keeps its twist: only the direction to the next bone changes
                int a = Math.Min(i, js.Length - 2);
                double[] was = { old[a + 1].P[0] - old[a].P[0], old[a + 1].P[1] - old[a].P[1], old[a + 1].P[2] - old[a].P[2] }, now = { at[a + 1][0] - at[a][0], at[a + 1][1] - at[a][1], at[a + 1][2] - at[a][2] };
                var q = Mul(Between(was, now), old[i].Q);
                var j = new Joint { Parent = i == 0 ? up : js[i - 1], Q = q, P = at[i].Select(x => (double)x).ToArray() };
                var p = joints[j.Parent];
                double[] back = { -p.Q[0], -p.Q[1], -p.Q[2], p.Q[3] }, lq = Mul(back, q), lp = Turn(back, new[] { j.P[0] - p.P[0], j.P[1] - p.P[1], j.P[2] - p.P[2] });
                joints[js[i]] = j;
                int o = table + 48 * js[i];
                Put(s, o + 12, i == 0 ? up : js[i - 1]);
                for (int k = 0; k < 4; k++) PutF(s, o + 16 + 4 * k, lq[k]);
                for (int k = 0; k < 3; k++) PutF(s, o + 32 + 4 * k, lp[k]);
                if (i > 0) way += OutfitSwing.Far(at[i - 1], at[i]);
                o = c.Points + 40 * i;
                for (int k = 0; k < 3; k++) PutF(n, o + 4 * k, at[i][k]);
                for (int k = 0; k < 4; k++) PutF(n, o + 12 + 4 * k, q[k]);
                if (i == 0) Put(n, o + 28, root);
                PutF(n, o + 32, way / Math.Max(1e-6f, whole));
            }
            c.Root = root;
            // the matrices the bone lists name for these bones; one that another bone uses too is left to that one
            var mine = new HashSet<int>(js);
            var skinned = Enumerable.Range(0, subs.Count).Where(i => !IsCloth(i)).Select(i => (int)subs[i][2]).Distinct();   // those of simulated cloth count something else
            foreach (var p in skinned.SelectMany(i => pals[i]).Where(e => mine.Contains((int)(e[2] & 0xFFFF)))) {
                float[] want = InverseBind(boneOf[(int)(p[2] & 0xFFFF)]);
                if (pals.SelectMany(x => x).Any(e => e[0] == p[0] && e[2] != p[2])) { matrices.Add(want); p[0] = (uint)(matrices.Count - 1); }
                else matrices[(int)p[0]] = want;
            }
        }
        // The shortest turn from one direction to another.
        static double[] Between(double[] a, double[] b) {
            double la = Math.Sqrt(a.Sum(x => x * x)), lb = Math.Sqrt(b.Sum(x => x * x));
            if (la < 1e-6 || lb < 1e-6) return new double[] { 0, 0, 0, 1 };
            a = a.Select(x => x / la).ToArray(); b = b.Select(x => x / lb).ToArray();
            double d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
            if (d < -0.9999) { var side = Math.Abs(a[0]) < 0.9 ? new double[] { 0, a[2], -a[1] } : new double[] { a[2], 0, -a[0] }; double l = Math.Sqrt(side.Sum(x => x * x)); return new[] { side[0] / l, side[1] / l, side[2] / l, 0 }; }
            double[] q = { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0], 1 + d };
            double n = Math.Sqrt(q.Sum(x => x * x));
            return q.Select(x => x / n).ToArray();
        }
        static void PutF(byte[] b, int o, double v) { Buffer.BlockCopy(BitConverter.GetBytes((float)v), 0, b, o, 4); }

        void ReadGeometry(byte[] d) {
            geoHead = Cut(d, 0, 48);
            int n = (int)U(d, 44), o = 48;
            for (int i = 0; i < n; i++) {
                uint tag = U(d, o); int size = (int)U(d, o + 4);
                if (size < 12) throw new IOException("A Nioh 3 model could not be read.");
                counts[tag] = (int)U(d, o + 8);
                sections.Add(new KeyValuePair<uint, byte[]>(tag, Cut(d, o + 12, size - 12)));
                o += size;
            }
            byte[] s = Sec(SecVertices); o = 0;
            for (int i = 0; i < counts[SecVertices]; i++) {
                var b = new Buf { Head = U(s, o), Stride = (int)U(s, o + 4), Count = (int)U(s, o + 8), Tail = U(s, o + 12) };
                b.Data = Cut(s, o + 16, checked(b.Stride * b.Count)); vbs.Add(b); o += 16 + b.Data.Length;
            }
            s = Sec(SecIndices); o = 0;
            for (int i = 0; i < counts[SecIndices]; i++) {
                var b = new Buf { Count = (int)U(s, o), Stride = (int)U(s, o + 4), Tail = U(s, o + 8) };
                int len = b.Count * (b.Stride / 8);
                b.Data = Cut(s, o + 12, len); ibs.Add(b); o += 12 + ((len + 3) & ~3);
            }
            s = Sec(SecLayouts); o = 0;
            for (int i = 0; i < counts[SecLayouts]; i++) {
                var l = new Lay { Buffers = new int[U(s, o)] }; o += 4;
                for (int k = 0; k < l.Buffers.Length; k++, o += 4) l.Buffers[k] = (int)U(s, o);
                int na = (int)U(s, o); o += 4;
                for (int k = 0; k < na; k++, o += 8)
                    l.Attrs.Add(new Attr { Buffer = BitConverter.ToUInt16(s, o), Offset = BitConverter.ToUInt16(s, o + 2), Type = s[o + 4], Pad = s[o + 5], Sem = s[o + 6], Layer = s[o + 7] });
                lays.Add(l);
            }
            s = Sec(SecPalettes); o = 0;
            for (int i = 0; i < counts[SecPalettes]; i++) {
                int k = (int)U(s, o); o += 4;
                var p = new List<uint[]>();
                for (int e = 0; e < k; e++, o += 12) p.Add(new[] { U(s, o), U(s, o + 4), U(s, o + 8) });
                pals.Add(p);
            }
            s = Sec(SecMeshes);
            for (int i = 0; i < counts[SecMeshes]; i++) subs.Add(Enumerable.Range(0, SubInts).Select(k => U(s, (i * SubInts + k) * 4)).ToArray());
            s = Sec(SecMaterials); o = 0;
            for (int i = 0; i < counts[SecMaterials]; i++) {
                int k = (int)U(s, o + 4); o += 16;
                var m = new List<TexUse>();
                for (int e = 0; e < k; e++, o += 12) m.Add(new TexUse { Index = BitConverter.ToUInt16(s, o), Type = BitConverter.ToUInt16(s, o + 4), Sub = BitConverter.ToUInt16(s, o + 6) });
                Materials.Add(m);
            }
            ReadGroups(Sec(SecGroups));
        }
        byte[] Sec(uint tag) { return sections.First(x => x.Key == tag).Value; }

        // Which meshes the cloth physics draws: they need the simulation's own points and are only emptied, never refilled.
        void ReadGroups(byte[] s) {
            int o = 0;
            for (int g = 0; g < counts[SecGroups] && o + 36 <= s.Length; g++) {
                int n = (int)(U(s, o + 12) + U(s, o + 16));
                o += 36;
                for (int i = 0; i < n; i++) {
                    int type = BitConverter.ToUInt16(s, o + 16), k = (int)U(s, o + 24);
                    for (int e = 0; e < k; e++) if (type != 0) clothDraws.Add((int)U(s, o + 28 + 4 * e));
                    o += 28 + 4 * Math.Max(1, k);
                }
            }
        }

        Attr Find(int mesh, int sem, int layer) { return lays[(int)subs[mesh][1]].Attrs.FirstOrDefault(a => a.Sem == sem && a.Layer == layer); }

        // Ordinary skinned meshes in the layout this file writes.
        public bool IsPlain(int mesh) {
            if (clothDraws.Contains(mesh) || Find(mesh, 7, 0) != null) return false;
            var l = lays[(int)subs[mesh][1]];
            Attr p = Find(mesh, 0, 0), w = Find(mesh, 1, 0), w2 = Find(mesh, 1, 1), b = Find(mesh, 2, 0), b2 = Find(mesh, 2, 1), n = Find(mesh, 3, 0), uv = Find(mesh, 5, 0), t = Find(mesh, 6, 0);
            return l.Buffers.Length == 1 && vbs[l.Buffers[0]].Stride == Stride && l.Attrs.Count == 8 && p != null && w != null && w2 != null && b != null && b2 != null && n != null && uv != null && t != null
                && p.Type == 2 && p.Offset == 0 && w.Type == 11 && w.Offset == 12 && w2.Type == 11 && w2.Offset == 20 && b.Type == 5 && b.Offset == 28 && b2.Type == 5 && b2.Offset == 32
                && n.Type == 11 && n.Offset == 36 && uv.Type == 10 && uv.Offset == 44 && t.Type == 11 && t.Offset == 48 && ibs[(int)subs[mesh][7]].Stride == 16;
        }
        public bool IsCloth(int mesh) { return clothDraws.Contains(mesh) || Find(mesh, 7, 0) != null; }
        public int Points(int mesh) { return (int)subs[mesh][11]; }
        public int MaterialOf(int mesh) { return (int)subs[mesh][6]; }

        // The mesh with its bones as bone numbers. Null for cloth and for layouts without weights.
        public OutfitMesh Mesh(int mesh) {
            if (IsCloth(mesh)) return null;
            uint[] s = subs[mesh];
            Attr p = Find(mesh, 0, 0), b = Find(mesh, 2, 0), w = Find(mesh, 1, 0);
            if (p == null || b == null || p.Type != 2 || (b.Type != 5 && b.Type != 7)) return null;
            int first = (int)s[10], n = (int)s[11];
            var m = new OutfitMesh { Name = mesh.ToString(), Count = n, P = new float[n * 3], N = new float[n * 3], T = new float[n * 4], UV = new float[n * 2],
                Bone = Enumerable.Repeat(-1, n * 8).ToArray(), Weight = new float[n * 8] };
            var pal = pals[(int)s[2]];
            for (int i = 0; i < n; i++) {
                Floats(mesh, 0, 0, first + i, m.P, i * 3, 3); Floats(mesh, 3, 0, first + i, m.N, i * 3, 3);
                Floats(mesh, 6, 0, first + i, m.T, i * 4, 4); Floats(mesh, 5, 0, first + i, m.UV, i * 2, 2);
                if (w == null) m.Weight[i * 8] = 1;
                else { Floats(mesh, 1, 0, first + i, m.Weight, i * 8, 4); Floats(mesh, 1, 1, first + i, m.Weight, i * 8 + 4, 4); }
                for (int k = 0; k < 8; k++) {
                    if (m.Weight[i * 8 + k] <= 0) continue;
                    Attr a = Find(mesh, 2, k / 4);
                    if (a == null) { m.Weight[i * 8 + k] = 0; continue; }
                    var buf = vbs[lays[(int)s[1]].Buffers[a.Buffer]];
                    int at = (first + i) * buf.Stride + a.Offset, raw = a.Type == 7 ? BitConverter.ToUInt16(buf.Data, at + 2 * (k & 3)) : buf.Data[at + (k & 3)], slot = raw / 3, bone;
                    if (slot < pal.Count && boneOf.TryGetValue((int)(pal[slot][2] & 0xFFFF), out bone)) m.Bone[i * 8 + k] = bone; else m.Weight[i * 8 + k] = 0;
                }
            }
            var ib = ibs[(int)s[7]];
            m.Tri = new int[s[13]];
            for (int i = 0; i < m.Tri.Length; i++) {
                int at = (int)s[12] + i;
                m.Tri[i] = (ib.Stride == 32 ? (int)U(ib.Data, at * 4) : BitConverter.ToUInt16(ib.Data, at * 2)) - first;
                if (m.Tri[i] < 0 || m.Tri[i] >= n) m.Tri[i] = 0;
            }
            m.Measure();
            return m;
        }
        void Floats(int mesh, int sem, int layer, int v, float[] to, int at, int n) {
            Attr a = Find(mesh, sem, layer);
            if (a == null) return;
            var b = vbs[lays[(int)subs[mesh][1]].Buffers[a.Buffer]];
            int have = a.Type == 10 ? 2 : a.Type <= 3 ? a.Type + 1 : a.Type == 11 || a.Type == 13 ? 4 : 0, o = v * b.Stride + a.Offset;
            for (int k = 0; k < Math.Min(n, have); k++)
                to[at + k] = a.Type <= 3 ? F(b.Data, o + 4 * k) : a.Type == 13 ? b.Data[o + k] / 255f : Half16.Read(b.Data, o + 2 * k);
        }

        // ---- writing ----
        // Meshes that can be refilled: plain, and with buffers no other mesh uses.
        public List<int> Places() {
            var r = new List<int>();
            for (int i = 0; i < subs.Count; i++) {
                if (!IsPlain(i)) continue;
                int vb = lays[(int)subs[i][1]].Buffers[0];
                bool alone = true;
                for (int k = 0; k < subs.Count && alone; k++)
                    if (k != i && (subs[k][1] == subs[i][1] || subs[k][2] == subs[i][2] || subs[k][7] == subs[i][7] || lays[(int)subs[k][1]].Buffers.Contains(vb))) alone = false;
                if (alone) r.Add(i);
            }
            return r;
        }

        // The bones a mesh of this armor has already.
        public HashSet<int> BonesOf(int mesh) { return new HashSet<int>(Slots(pals[(int)subs[mesh][2]]).Keys); }
        Dictionary<int, int> Slots(List<uint[]> pal) {
            var r = new Dictionary<int, int>();
            int bone;
            for (int i = 0; i < pal.Count && i < 85; i++) if (boneOf.TryGetValue((int)(pal[i][2] & 0xFFFF), out bone) && !r.ContainsKey(bone)) r[bone] = i;
            return r;
        }

        // Puts `parts` (at most Places().Count, each within MaxBonesPerMesh and MaxPoints) in with the material of the mesh `like`; every
        // other mesh of the outfit becomes empty.
        public byte[] Replace(IList<OutfitMesh> parts, int like) {
            var places = Places();
            if (parts.Count == 0 || parts.Count > places.Count) throw new IOException("This armor has no room for " + parts.Count + " meshes.");
            places.Remove(like); places.Insert(0, like);
            return Replace(places, parts, like, false);
        }

        // The same with a place given for each part (null: stays empty). `ownBones`: the bone lists of the armor stay as they are, a part
        // may only use the bones of its place.
        public byte[] Replace(List<int> places, IList<OutfitMesh> parts, int like, bool ownBones) {
            uint[] pattern = (uint[])subs[like].Clone();
            for (int i = 0; i < places.Count; i++) {
                uint[] s = subs[places[i]];
                if (i >= parts.Count || parts[i] == null) { Empty(places[i], true); continue; }
                for (int k = 3; k <= 6; k++) s[k] = pattern[k];
                s[0] = pattern[0]; s[8] = pattern[8]; s[9] = pattern[9];
                Fill(s, parts[i], ownBones);
            }
            for (int i = 0; i < subs.Count; i++) if (!places.Contains(i)) Empty(i, false);
            Bounds(parts.Where(m => m != null).ToList());
            return Write();
        }

        void Fill(uint[] s, OutfitMesh m, bool ownBones) {
            if (m.Count > MaxPoints) throw new IOException("A mesh is too big.");
            var pal = ownBones ? pals[(int)s[2]] : new List<uint[]>();
            var slot = ownBones ? Slots(pal) : new Dictionary<int, int>();
            for (int i = 0; i < m.Bone.Length; i++) {
                if (m.Weight[i] <= 0 || slot.ContainsKey(m.Bone[i])) continue;
                if (ownBones) throw new IOException("A mesh hangs on a bone this armor's mesh does not have.");
                slot[m.Bone[i]] = pal.Count;
                pal.Add(new uint[] { (uint)MatrixFor(m.Bone[i]), 0, (uint)byBone[m.Bone[i]] });
            }
            if (!ownBones && pal.Count > MaxBonesPerMesh) throw new IOException("A mesh hangs on too many bones.");
            pals[(int)s[2]] = pal;
            var vb = vbs[lays[(int)s[1]].Buffers[0]];
            vb.Count = m.Count;
            vb.Data = new byte[m.Count * Stride];
            var w = new BinaryWriter(new MemoryStream(vb.Data));
            for (int i = 0; i < m.Count; i++) {
                for (int k = 0; k < 3; k++) w.Write(m.P[i * 3 + k]);
                for (int k = 0; k < 8; k++) w.Write(Half16.FromFloat(m.Weight[i * 8 + k]));
                for (int k = 0; k < 8; k++) w.Write((byte)(m.Weight[i * 8 + k] > 0 ? slot[m.Bone[i * 8 + k]] * 3 : 0));
                for (int k = 0; k < 3; k++) w.Write(Half16.FromFloat(m.N[i * 3 + k]));
                w.Write((ushort)0);
                for (int k = 0; k < 2; k++) w.Write(Half16.FromFloat(m.UV[i * 2 + k]));
                for (int k = 0; k < 4; k++) w.Write(Half16.FromFloat(m.T[i * 4 + k]));
            }
            var ib = ibs[(int)s[7]];
            ib.Count = m.Tri.Length;
            ib.Data = new byte[m.Tri.Length * 2];
            for (int i = 0; i < m.Tri.Length; i++) { ib.Data[i * 2] = (byte)m.Tri[i]; ib.Data[i * 2 + 1] = (byte)(m.Tri[i] >> 8); }
            s[10] = 0; s[11] = (uint)m.Count; s[12] = 0; s[13] = (uint)m.Tri.Length;
        }

        // One triangle without area. Cloth keeps its points: the simulation writes to them.
        void Empty(int mesh, bool dropPoints) {
            uint[] s = subs[mesh];
            var ib = ibs[(int)s[7]];
            if (dropPoints) {
                var vb = vbs[lays[(int)s[1]].Buffers[0]];
                if (vb.Count > 3) { vb.Count = 3; vb.Data = Cut(vb.Data, 0, 3 * vb.Stride); }
                ib.Count = 3; ib.Data = new byte[3 * ib.Stride / 8];
                s[10] = 0; s[11] = (uint)vb.Count; s[12] = 0; s[13] = 3;
                return;
            }
            int size = ib.Stride / 8, from = (int)s[12] * size, len = (int)s[13] * size;
            for (int i = 0; i + size <= len; i += size) Buffer.BlockCopy(ib.Data, from, ib.Data, from + i, size);
        }

        int MatrixFor(int bone) {
            float[] want = InverseBind(bone);
            for (int i = 0; i < matrices.Count; i++) if (Enumerable.Range(0, 16).All(k => Math.Abs(matrices[i][k] - want[k]) < (k < 12 ? 0.002 : 0.01))) return i;
            matrices.Add(want);
            return matrices.Count - 1;
        }

        void Bounds(IList<OutfitMesh> parts) {
            for (int k = 0; k < 3; k++) {
                float lo = F(geoHead, 20 + 4 * k), hi = F(geoHead, 32 + 4 * k);
                foreach (var m in parts) for (int i = 0; i < m.Count; i++) { lo = Math.Min(lo, m.P[i * 3 + k]); hi = Math.Max(hi, m.P[i * 3 + k]); }
                Buffer.BlockCopy(BitConverter.GetBytes(lo), 0, geoHead, 20 + 4 * k, 4);
                Buffer.BlockCopy(BitConverter.GetBytes(hi), 0, geoHead, 32 + 4 * k, 4);
            }
        }

        static byte[] Make(Action<BinaryWriter> f) { var ms = new MemoryStream(); var w = new BinaryWriter(ms); f(w); w.Flush(); return ms.ToArray(); }

        byte[] Write() {
            var body = new Dictionary<uint, byte[]>();
            body[SecVertices] = Make(w => { foreach (var b in vbs) { w.Write(b.Head); w.Write(b.Stride); w.Write(b.Count); w.Write(b.Tail); w.Write(b.Data); } });
            body[SecIndices] = Make(w => { foreach (var b in ibs) { w.Write(b.Count); w.Write(b.Stride); w.Write(b.Tail); w.Write(b.Data); for (int i = b.Data.Length; (i & 3) != 0; i++) w.Write((byte)0); } });
            body[SecPalettes] = Make(w => { foreach (var p in pals) { w.Write(p.Count); foreach (var e in p) foreach (uint x in e) w.Write(x); } });
            body[SecMeshes] = Make(w => { foreach (var s in subs) foreach (uint x in s) w.Write(x); });
            byte[] geo = Make(w => {
                w.Write(geoHead);
                foreach (var s in sections) {
                    byte[] b = body.ContainsKey(s.Key) ? body[s.Key] : s.Value;
                    w.Write(s.Key); w.Write(b.Length + 12); w.Write(counts[s.Key]); w.Write(b);
                }
            });
            One("G1MG").Raw = geo;
            byte[] mh = Cut(One("G1MM").Raw, 0, 12);
            One("G1MM").Raw = Make(w => { w.Write(mh); w.Write(matrices.Count); foreach (var m in matrices) foreach (float x in m) w.Write(x); });
            // the info part counts matrices and bone list entries
            var info = chunks.FirstOrDefault(x => x.Tag == "G1MF");
            if (info != null && info.Raw.Length >= 12 + 15 * 4) {
                Put(info.Raw, 12 + 3 * 4, matrices.Count);
                Put(info.Raw, 12 + 14 * 4, pals.Sum(p => p.Count));
            }
            foreach (var c in chunks) Put(c.Raw, 8, c.Raw.Length);
            byte[] all = Make(w => { w.Write(head); foreach (var c in chunks) w.Write(c.Raw); });
            Put(all, 8, all.Length);
            return all;
        }
        static void Put(byte[] b, int o, int v) { Buffer.BlockCopy(BitConverter.GetBytes(v), 0, b, o, 4); }
    }
}
