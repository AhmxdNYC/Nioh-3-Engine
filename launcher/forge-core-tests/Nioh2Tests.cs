using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace Shrine {
    // Nioh 2 outfits: reading the mod, the picture formats, the Nioh 3 model, the bones, and one conversion from the zip to the outfit in
    // the list. All files are made up here.
    static partial class Verify {
        static void Nioh2Tests(string temp) { Parts(temp, Nioh2ReadChecks, Nioh1Checks, PictureChecks, ModelChecks, WeightChecks, SwingChecks, Nioh2ImportChecks); }

        static byte[] Bin(Action<BinaryWriter> f) { var ms = new MemoryStream(); var w = new BinaryWriter(ms); f(w); w.Flush(); return ms.ToArray(); }
        static void Halves(BinaryWriter w, params float[] v) { foreach (float x in v) w.Write(Half16.FromFloat(x)); }

        // A square sheet of n x n points around (x, y, z), in the layout most Nioh 2 mods have (48 bytes a point).
        static byte[] SheetVb(int n, float x, float y, float z, float step) {
            return Bin(w => {
                for (int i = 0; i < n * n; i++) {
                    w.Write(x + (i % n - n / 2) * step); w.Write(y + (i / n - n / 2) * step); w.Write(z);
                    Halves(w, 1, 0, 0, 0); w.Write(0x06030300u);
                    Halves(w, 0, 0, 1, 0, 0, 0, (float)(i % n) / (n - 1), (float)(i / n) / (n - 1), 0, -1, 0, 1);
                }
            });
        }
        static byte[] SheetIb(int n) {
            return Bin(w => {
                for (int j = 0; j < n - 1; j++) for (int i = 0; i < n - 1; i++) { int a = j * n + i; foreach (int k in new[] { a, a + 1, a + n, a + 1, a + n + 1, a + n }) w.Write((ushort)k); }
            });
        }
        static byte[] PlainDds(int side, byte r, byte g, byte b, byte a) {
            return Bin(w => {
                w.Write(0x20534444u); w.Write(124); w.Write(0x100F); w.Write(side); w.Write(side); w.Write(side * 4); w.Write(0); w.Write(1);
                for (int i = 0; i < 11; i++) w.Write(0);
                w.Write(32); w.Write(0x41); w.Write(0); w.Write(32); w.Write(0xFFu); w.Write(0xFF00u); w.Write(0xFF0000u); w.Write(0xFF000000u);
                for (int i = 0; i < 5; i++) w.Write(0);
                for (int i = 0; i < side * side; i++) { w.Write(r); w.Write(g); w.Write(b); w.Write(a); }
            });
        }
        const string N2Shader = "[ShaderOverrideA]\r\nhash = 91ea5a0a0fc326fa\r\nrun = CommandListN2General\r\n";
        static string N2Resource(string name, string file) { return "[Resource" + name + "]\r\ntype = Buffer\r\nstride = 48\r\nformat = DXGI_FORMAT_R16_UINT\r\nfilename = " + file + "\r\n"; }

        static void Nioh2ReadChecks(string temp) {
            string dir = Path.Combine(temp, "n2read");
            Directory.CreateDirectory(Path.Combine(dir, "sub")); Directory.CreateDirectory(Path.Combine(dir, "DISABLED old"));
            File.WriteAllBytes(Path.Combine(dir, "Glove.vb"), SheetVb(4, 50, 110, 0, 1)); File.WriteAllBytes(Path.Combine(dir, "glove.ib"), SheetIb(4));
            File.WriteAllBytes(Path.Combine(dir, "c.dds"), PlainDds(4, 1, 2, 3, 255));
            File.WriteAllText(Path.Combine(dir, "a.ini"), N2Shader + "[Constants]\r\nglobal $look = 1\r\n"
                + "[TextureOverrideHide]\r\nhash = 1\r\nhandling = skip\r\n"
                + "[TextureOverrideGlove]\r\nhash = 2\r\nhandling = skip\r\nvb0 = ResourceV\r\nib = ResourceI\r\nif $look == 1\r\nps-t0 = ResourceC\r\nelse\r\nps-t0 = ResourceNone\r\nendif\r\ndrawindexed = auto\r\n"
                + "vb0 = ResourceGone\r\ndrawindexed = auto\r\nps-t1 = ref ResourceC\r\n"
                + "[TextureOverrideAgain]\r\nhash = 3\r\nhandling = skip\r\nvb0 = ResourceV\r\nib = ResourceI\r\ndrawindexed = auto\r\n"
                + N2Resource("V", "GLOVE.vb") + N2Resource("I", ".\\glove.ib") + "[ResourceC]\r\nfilename = sub\\..\\c.dds\r\n[ResourceGone]\r\nstride = 48\r\nfilename = ..\\Other Mod\\body.vb\r\n");
            File.WriteAllText(Path.Combine(dir, "DISABLED old", "b.ini"), "[TextureOverrideX]\r\nvb0 = ResourceGone2\r\nib = ResourceGone2\r\ndrawindexed = auto\r\n");
            var m = Nioh2Mod.Read(dir);
            Check(() => m.Draws.Count == 1 && m.Draws[0].Name == "Glove" && m.Draws[0].Stride == 48, "Nioh 2 mod: one mesh; hidden parts, repeats and DISABLED folders do not count");
            Check(() => m.Draws[0].Textures.Count == 2 && m.Draws[0].Textures[0].EndsWith("c.dds") && m.Draws[0].Textures[1].EndsWith("c.dds"),
                "Nioh 2 mod: pictures by the true branch, and one named after the draw line is there the next time round");
            string turn = Path.Combine(temp, "n2turn");
            Directory.CreateDirectory(turn);
            foreach (string n in new[] { "one", "two", "three" }) { File.WriteAllBytes(Path.Combine(turn, n + ".vb"), SheetVb(4, 50, 110, 0, 1)); File.WriteAllBytes(Path.Combine(turn, n + ".ib"), SheetIb(4)); File.WriteAllBytes(Path.Combine(turn, n + ".dds"), PlainDds(4, 1, 2, 3, 255)); }
            File.WriteAllText(Path.Combine(turn, "a.ini"), N2Shader + string.Join("", new[] { "one", "two", "three" }.Select(n => "[TextureOverride" + n + "]\r\nhash = 7\r\nvb0 = Resource" + n + "V\r\nib = Resource" + n + "I\r\nhandling = skip\r\ndrawindexed = auto\r\nps-t0 = Resource" + n + "C\r\n"
                + N2Resource(n + "V", n + ".vb") + N2Resource(n + "I", n + ".ib") + "[Resource" + n + "C]\r\nfilename = " + n + ".dds\r\n").ToArray()));
            var late = Nioh2Mod.Read(turn);
            Check(() => string.Join(" ", late.Draws.Select(d => d.Name + "=" + Path.GetFileNameWithoutExtension(d.Textures[0])).ToArray()) == "one=three two=one three=two", "Nioh 2 mod: pictures named after the draw line are for the next mesh of the same draw call");
            Check(() => m.Missing.Count == 1 && m.Missing[0] == "..\\Other Mod\\body.vb", "Nioh 2 mod: a file of another mod is named as missing");
            Check(() => Nioh2Mod.Join("a/b", "..\\..\\..\\x") == null && Nioh2Mod.Join("a", "../../Windows/x.dll") == null && Nioh2Mod.Join("A/b", "..\\C.dds") == "a/c.dds", "Nioh 2 mod: no path leaves the folder");

            var mesh = Nioh2Mesh.Read(m.Draws[0]);
            Check(() => mesh.Count == 16 && mesh.Tri.Length == 54 && Math.Abs(mesh.P[0] - 48) < 0.001 && mesh.N[2] == 1 && mesh.Weight[0] == 1 && Math.Abs(mesh.UV[31] - 1) < 0.001, "Nioh 2 mesh: points, weights and triangles");
            File.WriteAllBytes(Path.Combine(dir, "glove.ib"), Bin(w => { for (int i = 0; i < 30; i++) w.Write((ushort)60000); }));
            Check(() => Throws(() => Nioh2Mesh.Read(m.Draws[0])), "Nioh 2 mesh: triangles outside the points are refused");
            m.Draws[0].Stride = 40;
            Check(() => Throws(() => Nioh2Mesh.Read(m.Draws[0])), "Nioh 2 mesh: an unknown layout is refused, not guessed");
            File.WriteAllText(Path.Combine(dir, "a.ini"), "[TextureOverrideA]\r\nhash = 1\r\n");
            Check(() => { try { Nioh2Mod.Read(dir); return false; } catch (NotNioh2Exception) { return true; } }, "a mesh mod for another game is not taken for one of Nioh 2");
            var box = new OutfitMesh { Count = 1, P = new float[] { 60, 110, 0 } }; box.Measure();
            var hair = new OutfitMesh { Count = 2, P = new float[] { 0, 90, 0, 0, 180, 0 } }; hair.Measure();
            var sword = new OutfitMesh { Count = 1, P = new float[] { 0, 1, 0 } }; sword.Measure();
            var shoe = new OutfitMesh { Count = 1, P = new float[] { 9, 1, 0 } }; shoe.Measure();
            Check(() => Nioh2Convert.SlotOf(box, false, 1) == "ARM" && Nioh2Convert.SlotOf(hair, false, 9) == "CAP" && Nioh2Convert.SlotOf(sword, false, 9) == null && Nioh2Convert.SlotOf(shoe, false, 1) == "FOOT",
                "Nioh 2 parts: gloves, long hair, weapons and shoes are told apart");
        }
        const string N1Shader = "[ShaderOverrideA]\r\nhash = 0b22ed4328eb2475\r\nrun = CommandListN2General\r\n";
        static string N1Mesh(string name) { return "[TextureOverride" + name + "]\r\nhash = " + name + "\r\nhandling = skip\r\nvb0 = Resource" + name + "VB\r\nib = ResourceI\r\ndrawindexed = auto\r\n" + N2Resource(name + "VB", name + ".vb"); }
        static string N1Picture(string name, string file) { return "[TextureOverride" + name + "]\r\nhash = 1" + name + "\r\nthis = Resource" + name + "\r\n[Resource" + name + "]\r\nfilename = " + file + "\r\n"; }
        // A box of points, `n` a side, that follows `bones` bones.
        static OutfitMesh Block(int n, float x, float y, float z, float w, float h, float d, int bones) {
            var m = new OutfitMesh { Count = n * n * n, Tri = new[] { 0, 1, 2 } };
            m.P = Enumerable.Range(0, m.Count).SelectMany(i => new[] { x + w * ((i % n) / (n - 1f) - 0.5f), y + h * ((i / n % n) / (n - 1f) - 0.5f), z + d * ((i / n / n) / (n - 1f) - 0.5f) }).ToArray();
            m.Bone = Enumerable.Repeat(-1, m.Count * 8).ToArray(); m.Weight = new float[m.Count * 8];
            for (int i = 0; i < m.Count; i++) { m.Bone[i * 8] = 3 * (i % bones); m.Weight[i * 8] = 1; }
            m.Measure();
            return m;
        }

        // Nioh 1 mods swap pictures by themselves, bring whole characters and are not as tall as Nioh 3's.
        static void Nioh1Checks(string temp) {
            string dir = Path.Combine(temp, "n1read");
            Directory.CreateDirectory(dir);
            foreach (string n in new[] { "torso", "gloves", "face" }) File.WriteAllBytes(Path.Combine(dir, n + ".vb"), SheetVb(4, 0, 110, 0, 1));
            File.WriteAllBytes(Path.Combine(dir, "i.ib"), SheetIb(4));
            foreach (string n in new[] { "Diffuse", "Normal", "FaceDiffuse", "x12" }) File.WriteAllBytes(Path.Combine(dir, n + ".dds"), PlainDds(4, 1, 2, 3, 255));
            string meshes = N1Shader + N2Resource("I", "i.ib") + N1Mesh("torso") + N1Mesh("gloves") + N1Mesh("face");
            File.WriteAllText(Path.Combine(dir, "a.ini"), meshes + N1Picture("Diffuse", "Diffuse.dds") + N1Picture("Diffuse2", "Diffuse.dds") + N1Picture("Bumps", "Normal.dds") + N1Picture("FaceDiffuse", "FaceDiffuse.dds") + N1Picture("Q", "x12.dds"));
            var m = Nioh2Mod.Read(dir);
            Func<string, int, string> pic = (mesh, slot) => { string f; return m.Draws.First(d => d.Name == mesh).Textures.TryGetValue(slot, out f) ? Path.GetFileNameWithoutExtension(f) : ""; };
            Check(() => m.Game == OutfitGame.Nioh1 && m.Draws.Count == 3, "Nioh 1 mod: told from one for Nioh 2 by its shaders");
            Check(() => pic("torso", 0) == "Diffuse" && pic("gloves", 0) == "Diffuse" && pic("face", 0) == "FaceDiffuse" && pic("torso", 4) == "Normal" && pic("face", 4) == "Normal", "Nioh 1 mod: pictures swapped by themselves go to the mesh their name tells");
            Check(() => pic("torso", 1) == "" && m.Notes.Count == 1 && m.Notes[0].StartsWith("x12"), "Nioh 1 mod: a picture whose name says nothing is not guessed");
            File.WriteAllText(Path.Combine(dir, "a.ini"), meshes + N1Picture("ColourA", "Diffuse.dds") + N1Picture("ColourB", "FaceDiffuse.dds"));
            m = Nioh2Mod.Read(dir);
            Check(() => pic("face", 0) == "FaceDiffuse" && pic("torso", 0) == "Diffuse", "Nioh 1 mod: the picture without a place is for the meshes that have none of their own");
            Check(() => Nioh2Mod.KindOf("Body_Normal") == 4 && Nioh2Mod.KindOf("AmbientOcclusion") == 2 && Nioh2Mod.KindOf("BaseColor") == 0 && Nioh2Mod.KindOf("363593c4") == -1 && Nioh2Mod.PlaceOf("TextureOverrideArmor").Count == 0, "Nioh 1 mod: what a picture's name says");

            // 60 bytes a point: two sets of weights, one-byte bones; 52 bytes: bones of one byte or of two
            string f60 = Path.Combine(dir, "m60.vb"), f52 = Path.Combine(dir, "m52.vb"), fw = Path.Combine(dir, "m52w.vb");
            File.WriteAllBytes(f60, Bin(w => { for (int i = 0; i < 16; i++) { w.Write((float)(i % 4)); w.Write((float)(i / 4)); w.Write(0f); Halves(w, 0.5f, 0, 0, 0, 0.5f, 0, 0, 0); w.Write(0x0Cu); w.Write(0x0Fu); Halves(w, 0, 0, 1, 0, 0, 0, 0.5f, 0.25f, 1, 0, 0, 1); } }));
            File.WriteAllBytes(f52, Bin(w => { for (int i = 0; i < 16; i++) { w.Write((float)(i % 4)); w.Write((float)(i / 4)); w.Write(0f); Halves(w, 0.5f, 0.5f, 0, 0); w.Write(0x0F0Cu); w.Write(0); Halves(w, 0, 0, 1, 0, 0, 0, 0.5f, 0.25f, 1, 0, 0, 1); } }));
            File.WriteAllBytes(fw, Bin(w => { for (int i = 0; i < 16; i++) { w.Write((float)(i % 4)); w.Write((float)(i / 4)); w.Write(0f); Halves(w, 0.5f, 0.5f, 0, 0); w.Write((ushort)300); w.Write((ushort)15); w.Write(0); Halves(w, 0, 0, 1, 0, 0, 0, 0.5f, 0.25f, 1, 0, 0, 1); } }));
            Func<string, int, string> bones = (f, stride) => { var x = Nioh2Mesh.Read(new Nioh2Draw { Name = "m", Vb = f, Ib = Path.Combine(dir, "i.ib"), Stride = stride }); return x.UV[0] + " " + string.Join(",", Enumerable.Range(0, 8).Where(k => x.Weight[k] > 0).Select(k => x.Bone[k] + "@" + k).ToArray()); };
            Check(() => bones(f60, 60) == (0.5f) + " 12@0,15@4", "mesh of 60 bytes a point: both sets of weights");
            Check(() => bones(f52, 52) == (0.5f) + " 12@0,15@1" && bones(fw, 52) == (0.5f) + " 300@0,15@1", "mesh of 52 bytes a point: bones of one byte and of two are told apart");

            var face = Block(6, 0, 148, 4, 15, 20, 18, 40); var eyes = Block(3, 0, 150, 9, 8, 3, 2, 2); var choker = Block(4, 0, 142, 3, 10, 2, 10, 2); var hand = Block(6, 55, 105, 0, 14, 20, 14, 25);
            Check(() => Nioh2Convert.FacesOf(new[] { choker, eyes, hand, face }).SequenceEqual(new[] { 1, 3 }) && Nioh2Convert.FacesOf(new[] { choker, eyes, hand }).Count == 0, "a face and its eyes are told from a choker and a hand");
            var both = new OutfitMesh { Count = 2, P = new float[] { 60, 100, 0, -60, 100, 0 } }; both.Measure();
            Check(() => Nioh2Convert.SlotOf(both, false, 1) == "ARM", "two gloves in one mesh are gloves");

            // a made-up body: legs, chest and arms; the outfit is the same body in another size
            Func<float, OutfitMesh[]> man = k => new[] { Block(9, 0, 60 * k, 0, 30 * k, 100 * k, 16 * k, 5), Block(9, 0, 125 * k, 0, 34 * k, 40 * k, 20 * k, 5), Block(9, 0, 105 * k, 0, 130 * k, 12 * k, 8 * k, 5) };
            var body = new OutfitMesh { P = man(1).SelectMany(x => x.P).ToArray() }; body.Count = body.P.Length / 3; body.Measure();
            var near = new OutfitWeights(body, null, b => b);
            Check(() => Math.Abs(Nioh2Convert.SizeOf(man(0.9f), near, 157) * 0.9 - 1) < 0.02 && Math.Abs(Nioh2Convert.SizeOf(man(1.12f), near, 170) * 1.12 - 1) < 0.02, "an outfit for a smaller or bigger body is measured against Nioh 3's");
            Check(() => Nioh2Convert.SizeOf(man(1), near, 157) == 1 && Nioh2Convert.SizeOf(man(1.02f), near, 157) == 1, "an outfit that fits keeps its size");
            Check(() => Nioh2Convert.SizeOf(man(0.9f).Skip(1).Take(1).ToArray(), near, 157) == 1, "one piece alone does not tell the size");
            // a body of tubes; the clothes are the same tubes, one leg 3 cm further out and the trunk 2 cm too thin
            Func<float, float, float, float, OutfitMesh> tube = (x, from, to, r) => {
                var t = new OutfitMesh { Count = 24 * 12 }; var pts = new List<float>(); var nor = new List<float>(); var tri = new List<int>();
                for (int j = 0; j < 12; j++) for (int i = 0; i < 24; i++) { double a = i * Math.PI / 12; pts.AddRange(new[] { x + r * (float)Math.Cos(a), from + (to - from) * j / 11, r * (float)Math.Sin(a) }); nor.AddRange(new[] { (float)Math.Cos(a), 0f, (float)Math.Sin(a) }); }
                for (int j = 0; j < 11; j++) for (int i = 0; i < 24; i++) { int a = j * 24 + i, b = j * 24 + (i + 1) % 24; tri.AddRange(new[] { a, b, a + 24, b, b + 24, a + 24 }); }
                t.P = pts.ToArray(); t.N = nor.ToArray(); t.Tri = tri.ToArray(); t.Measure();
                return t;
            };
            var whole = Enumerable.Range(0, 29).Select(i => i >= 15 && i <= 17 || i >= 21 && i <= 23 ? tube(10, 0, 95, 6) : i >= 18 && i <= 20 || i >= 25 && i <= 27 ? tube(-10, 0, 95, 6)
                : i == 0 || i == 1 || i == 11 || i == 12 ? tube(50, i == 1 ? 100 : 110, i == 1 ? 115 : 140, 4) : i <= 3 || i == 13 || i == 14 ? tube(-50, i == 3 ? 100 : 110, i == 3 ? 115 : 140, 4) : tube(0, 100, 150, 15)).ToList();
            var leg = tube(13, 5, 90, 7); var shirt = tube(0, 105, 145, 13);
            var fitted = new OutfitFit(whole, new[] { leg, shirt }); fitted.Apply(leg); fitted.Apply(shirt);
            Check(() => OutfitFit.Knows(whole) && Math.Abs(leg.Center()[0] - 10) < 0.6 && shirt.Box()[1][0] > 14.8 && shirt.Box()[1][0] < 16.5, "clothes for a body that stands and curves differently are moved around Nioh 3's: leg at " + leg.Center()[0] + ", trunk to " + shirt.Box()[1][0]);
            // cloth with few corners: the skin comes through between them
            Func<int, float, OutfitMesh> hose = (corners, r) => {
                var t = new OutfitMesh { Count = corners * 4 }; var tri = new List<int>();
                t.P = Enumerable.Range(0, t.Count).SelectMany(i => new[] { r * (float)Math.Cos(i % corners * 2 * Math.PI / corners), i / corners * 5f, r * (float)Math.Sin(i % corners * 2 * Math.PI / corners) }).ToArray();
                for (int j = 0; j < 3; j++) for (int i = 0; i < corners; i++) { int a = j * corners + i, b = j * corners + (i + 1) % corners; tri.AddRange(new[] { a, b, a + corners, b, b + corners, a + corners }); }
                t.Tri = tri.ToArray(); t.Measure();
                return t;
            };
            var calf = tube(0, 3, 12, 6); var sock = hose(8, 6.2f);
            float poked = OutfitFit.Standing(calf, new[] { sock });
            OutfitFit.CloseSeam(calf, new[] { sock });
            Check(() => poked > 0.15f && OutfitFit.Standing(calf, new[] { sock }) < 0.05f && sock.Box()[1][0] < 7.5f, "skin that pokes through between the points of the cloth is covered: " + poked + " to " + OutfitFit.Standing(calf, new[] { sock }));
            // a patch of visible skin stands 3 cm above the clothes, its neighbours are hidden
            Func<float, float, int, OutfitMesh> sheet = (size, high, n) => {
                var t = new OutfitMesh { Count = n * n }; var tri = new List<int>();
                t.P = Enumerable.Range(0, n * n).SelectMany(i => new[] { size * ((i % n) / (n - 1f) - 0.5f), high, size * ((i / n) / (n - 1f) - 0.5f) }).ToArray();
                t.N = Enumerable.Range(0, n * n).SelectMany(i => new[] { 0f, 1f, 0f }).ToArray();
                for (int j = 0; j < n - 1; j++) for (int i = 0; i < n - 1; i++) { int a = j * n + i; tri.AddRange(new[] { a, a + 1, a + n, a + 1, a + n + 1, a + n }); }
                t.Tri = tri.ToArray(); t.Measure();
                return t;
            };
            var patch = sheet(6, 143, 5); var shoulder = sheet(40, 140, 41);
            OutfitFit.CloseSeam(patch, new[] { shoulder });
            Func<int, int, float> level = (i, j) => shoulder.P[(j * 41 + i) * 3 + 1];
            Check(() => OutfitFit.Standing(patch, new[] { shoulder }) < 0.05f && Math.Abs(level(0, 0) - 140) < 0.001 && Math.Abs(level(20, 38) - 140) < 0.001 && Enumerable.Range(0, 40).All(i => Math.Abs(level(i + 1, 20) - level(i, 20)) < 1.2f),
                "skin that stands free above the clothes: they are drawn up to it softly, and nothing moves further away");
            var inner = sheet(40, 140, 41); var outer = sheet(40, 144, 41); var before = inner.P.Concat(outer.P).ToArray();
            OutfitFit.CloseSeam(patch, new[] { inner, outer });
            Check(() => inner.P.Concat(outer.P).SequenceEqual(before), "skin between two layers is not seen and pulls at neither");
            // bare skin beside a hem, and skin the cloth already covers
            var bare = sheet(6, 140, 5); for (int i = 0; i < bare.Count; i++) bare.P[i * 3] += 24;
            var under = sheet(6, 139, 5); var hem = sheet(40, 140, 41); var was = (float[])hem.P.Clone();
            OutfitFit.CloseSeam(bare, new[] { hem }); OutfitFit.CloseSeam(under, new[] { hem });
            Check(() => hem.P.SequenceEqual(was), "bare skin beside a hem and covered skin leave the cloth as it is");
            var note = new Nioh2Convert.Report { Sex = "F", Game = OutfitGame.Nioh1, Size = 1.1f, Faces = { "head" } }.Text();
            Check(() => note.Contains("from a Nioh 1 mod") && note.Contains("Made 10 % bigger") && note.Contains("The face of the mod is not converted; your character keeps their own.") && !note.Contains("Nioh 2"), "the note tells the game, the new size and that the face stays");
        }
        static bool Throws(Action a) { try { a(); return false; } catch (IOException) { return true; } }

        static double Off(Picture a, Picture b, int channels) {
            double s = 0;
            for (int i = 0; i < a.Px.Length; i++) if ((i & 3) < channels) s += (a.Px[i] - b.Px[i]) * (double)(a.Px[i] - b.Px[i]);
            return Math.Sqrt(s / (a.Px.Length / 4.0 * channels));
        }
        static Picture Ramp(int side) {
            var p = new Picture(side, side);
            for (int i = 0; i < side * side; i++) { int x = i % side, y = i / side; p.Px[i * 4] = (byte)(x * 255 / side); p.Px[i * 4 + 1] = (byte)(y * 255 / side); p.Px[i * 4 + 2] = (byte)((x + y) * 127 / side); p.Px[i * 4 + 3] = (byte)(255 - x * 200 / side); }
            return p;
        }

        static void PictureChecks(string temp) {
            var p = Ramp(64);
            foreach (var k in new[] { Tuple.Create(PixelKind.Bc1, 3, 6.0), Tuple.Create(PixelKind.Bc3, 4, 6.0), Tuple.Create(PixelKind.Bc4, 1, 2.0), Tuple.Create(PixelKind.Bc5, 2, 2.0), Tuple.Create(PixelKind.Bc7, 4, 5.0) }) {
                var back = BlockCodec.Decode(k.Item1, BlockCodec.Encode(k.Item1, p), 0, 64, 64);
                Check(() => Off(p, back, k.Item2) < k.Item3, "picture " + k.Item1 + " survives writing and reading");
            }
            // worked out by hand: BC1 red and black with a hole, BC7 mode 6 with both ends 255/0
            var t = new byte[64];
            BlockCodec.DecodeBlock(PixelKind.Bc1, new byte[] { 0, 0, 0, 0xF8, 0xE4, 0, 0, 0 }, 0, t);
            Check(() => t[0] == 0 && t[4] == 255 && t[8] == 127 && t[15] == 0 && t[3] == 255, "BC1: ends, middle and hole");
            Check(() => { var b = new byte[16]; for (int i = 0; i < 64; i++) t[i] = 255; BlockCodec.EncodeBlock(PixelKind.Bc7, t, b, 0); var u = new byte[64]; BlockCodec.DecodeBlock(PixelKind.Bc7, b, 0, u); return u.All(x => x == 255); }, "BC7: white stays white without holes");
            var dds = DdsFile.Read(PlainDds(8, 10, 20, 30, 40), 2048);
            Check(() => dds.W == 8 && dds.Px[0] == 10 && dds.Px[2] == 30 && dds.Px[3] == 40, ".dds: plain pixels");
            Check(() => Throws(() => DdsFile.Read(PlainDds(8, 1, 2, 3, 4).Take(200).ToArray(), 2048)) && Throws(() => DdsFile.Read(new byte[200], 2048)), ".dds: cut short or no picture is refused");

            foreach (bool packed in new[] { false, true }) {
                byte[] file = MadeUpG1t(512, 0x5F, packed);
                var g = new G1tFile(file);
                var big = Ramp(512);
                byte[] put = g.WithPicture(big);
                Check(() => g.W == 512 && g.Known && put.Length == BitConverter.ToInt32(put, 8) && Off(big, new G1tFile(put).Decode(), 4) < 3, ".g1t " + (packed ? "packed" : "plain") + ": a new picture is read back, tiles and levels in place");
                Check(() => new G1tFile(g.WithColour(9, 99, 199, 255)).Decode().Px.Take(3).Zip(new[] { 9, 99, 199 }, (a, b) => Math.Abs(a - b)).Max() <= 1, ".g1t " + (packed ? "packed" : "plain") + ": one colour");
            }
        }

        // One texture as the game keeps it: mip levels, large ones in tiles; plain or as a stream of zlib chunks.
        static byte[] MadeUpG1t(int side, byte format, bool packed) {
            int mips = 1; while (side >> mips >= 4) mips++;
            int size = 0;
            for (int m = 0; m < mips; m++) size += Math.Max(1, (side >> m) / 4) * Math.Max(1, (side >> m) / 4) * (format == 0x59 || format == 0x5C ? 8 : 16);
            int lg = (int)Math.Round(Math.Log(side, 2));
            byte[] head = Bin(w => {
                w.Write(Encoding.ASCII.GetBytes("GT1G0600")); w.Write(0); w.Write(32); w.Write(1); w.Write(10); w.Write(0); w.Write(0);
                w.Write(4); w.Write((byte)(mips << 4)); w.Write(format); w.Write((byte)(lg << 4 | lg)); w.Write((byte)0); w.Write(0);
                w.Write(12); w.Write(-1f); w.Write((ushort)0); w.Write((ushort)3);
            });
            byte[] all = !packed ? head.Concat(new byte[size]).ToArray() : Bin(w => {
                const int window = 65536;
                int chunks = (size - 16) / window + 1, tail = 16, table = 36, body = table + 8 * (chunks + 1);
                w.Write(head);
                foreach (int v in new[] { 0x30303030, body, 128, window, 0, chunks, 0, 1, tail }) w.Write(v);
                int at = head.Length + body;
                for (int i = 0; i <= chunks; i++) { int n = i == chunks ? tail : window; w.Write(at); w.Write(n); at += n; }
                w.Write(new byte[chunks * window + tail]);
            });
            // the made-up stream keeps whole windows; its true length is that of the levels
            if (packed) return new[] { all }.Select(b => Trim(b, size, head.Length)).First();
            BitConverter.GetBytes(all.Length).CopyTo(all, 8);
            return all;
        }
        static byte[] Trim(byte[] b, int size, int head) {
            int chunks = BitConverter.ToInt32(b, head + 20), body = BitConverter.ToInt32(b, head + 4), last = size - 16 - (chunks - 1) * 65536;
            byte[] z = Bin(w => { var ms = new MemoryStream(); ms.WriteByte(0x78); ms.WriteByte(0x9C); using (var d = new System.IO.Compression.DeflateStream(ms, System.IO.Compression.CompressionMode.Compress, true)) d.Write(new byte[last], 0, last); w.Write((int)ms.Length + 4); w.Write(ms.ToArray()); w.Write(0); });
            int start = head + body + (chunks - 1) * 65536;
            byte[] r = b.Take(start).Concat(z).Concat(new byte[16]).ToArray();
            BitConverter.GetBytes(z.Length).CopyTo(r, head + 36 + 8 * (chunks - 1) + 4);
            BitConverter.GetBytes(start + z.Length).CopyTo(r, head + 36 + 8 * chunks);
            BitConverter.GetBytes(r.Length).CopyTo(r, 8);
            return r;
        }

        // A model with a hip, two arm bones and one loose bone; every mesh is a sheet {bone, x, y, z}. The last one is cloth.
        static byte[] MadeUpG1m(int side, bool cloth, params float[][] sheets) { return MadeUpG1m(side, cloth, 1, null, sheets); }
        // `links`: so many loose bones hang below each other, from 960 on; `nuno`: what tells the game that they swing.
        static byte[] MadeUpG1m(int side, bool cloth, int links, byte[] nuno, float[][] sheets) {
            int n = sheets.Length, all = 3 + links;
            int[] bones = new[] { 2, 19, 20 }.Concat(Enumerable.Range(960, links)).ToArray();
            float[][] at = new[] { new float[] { 0, 100, 0 }, new float[] { 50, 10, 0 }, new float[] { -50, 10, 0 }, new float[] { 0, -30, 0 } }.Concat(Enumerable.Range(1, links - 1).Select(i => new float[] { 0, -10, 0 })).ToArray();
            Func<int, int> over = j => j == 0 ? -1 : j < 4 ? 0 : j - 1;
            Func<int, int, float> world = (j, k) => { float v = 0; for (; j >= 0; j = over(j)) v += at[j][k]; return v; };
            Func<string, string, byte[], byte[]> chunk = (tag, ver, b) => Bin(w => { w.Write(tag.Reverse().Select(c => (byte)c).ToArray()); w.Write(ver.Reverse().Select(c => (byte)c).ToArray()); w.Write(b.Length + 12); w.Write(b); });
            byte[] skel = Bin(w => {
                int ids = 960 + links, off = 28 + (ids + ids % 2) * 2;
                w.Write(off); w.Write(0); w.Write((ushort)all); w.Write((ushort)ids); w.Write(0);
                for (int i = 0; i < ids; i++) { int j = Array.IndexOf(bones, i); w.Write((ushort)(j < 0 ? 0xFFFF : j)); }
                if (ids % 2 == 1) w.Write((ushort)0);
                for (int j = 0; j < all; j++) { w.Write(1f); w.Write(1f); w.Write(1f); w.Write(over(j)); w.Write(0f); w.Write(0f); w.Write(0f); w.Write(1f); foreach (float f in at[j]) w.Write(f); w.Write(0f); }
            });
            byte[] info = new byte[80];
            byte[] mats = Bin(w => {
                w.Write(all);
                for (int j = 0; j < all; j++) { for (int r = 0; r < 3; r++) for (int c = 0; c < 4; c++) w.Write(r == c ? 1f : 0f); for (int k = 0; k < 3; k++) w.Write(-world(j, k)); w.Write(1f); }
            });
            Func<uint, int, byte[], byte[]> sec = (tag, count, b) => Bin(w => { w.Write(tag); w.Write(b.Length + 12); w.Write(count); w.Write(b); });
            byte[] geo = Bin(w => {
                w.Write(0x30315844); w.Write(0); foreach (float f in new float[] { -60, 0, -10, 60, 180, 10 }) w.Write(f); w.Write(9);
                w.Write(sec(0x10001, 0, new byte[0]));
                w.Write(sec(0x10002, 1, Bin(x => { x.Write(0); x.Write(7); x.Write(1); x.Write(1); int i = 0; foreach (int[] t in new[] { new[] { 1, 1 }, new[] { 2, 59 }, new[] { 3, 8 }, new[] { 5, 5 }, new[] { 24, 24 }, new[] { 49, 0 }, new[] { 47, 47 } }) { x.Write((ushort)i++); x.Write((ushort)0); x.Write((ushort)t[0]); x.Write((ushort)t[1]); x.Write((ushort)4); x.Write((ushort)4); } })));
                w.Write(sec(0x10003, 0, new byte[0]));
                w.Write(sec(0x10004, n, Bin(x => {
                    foreach (var s in sheets) {
                        x.Write(0); x.Write(56); x.Write(side * side); x.Write(0);
                        for (int i = 0; i < side * side; i++) {
                            x.Write(s[1] + (i % side - side / 2)); x.Write(s[2] + (i / side - side / 2)); x.Write(s[3]);
                            Halves(x, 1, 0, 0, 0, 0, 0, 0, 0); x.Write(0u); x.Write(0u); Halves(x, 0, 0, 1, 0, 0, 0, 0, -1, 0, 1);
                        }
                    }
                })));
                w.Write(sec(0x10005, n, Bin(x => {
                    for (int i = 0; i < n; i++) { x.Write(1); x.Write(i); x.Write(8); foreach (int[] a in new[] { new[] { 0, 2, 0, 0 }, new[] { 12, 11, 1, 0 }, new[] { 20, 11, 1, 1 }, new[] { 28, 5, 2, 0 }, new[] { 32, 5, 2, 1 }, new[] { 36, 11, 3, 0 }, new[] { 44, 10, 5, 0 }, new[] { 48, 11, 6, 0 } }) { x.Write((ushort)0); x.Write((ushort)a[0]); x.Write((byte)a[1]); x.Write((byte)0); x.Write((byte)a[2]); x.Write((byte)a[3]); } }
                })));
                w.Write(sec(0x10006, n, Bin(x => { foreach (var s in sheets) { x.Write(1); int j = Array.IndexOf(bones, (int)s[0]); x.Write(j); x.Write(0); x.Write(j); } })));
                w.Write(sec(0x10007, n, Bin(x => { byte[] ib = SheetIb(side); for (int i = 0; i < n; i++) { x.Write(ib.Length / 2); x.Write(16); x.Write(0); x.Write(ib); if (ib.Length % 4 != 0) x.Write((ushort)0); } })));
                w.Write(sec(0x10008, n, Bin(x => { for (int i = 0; i < n; i++) foreach (int v in new[] { 1, i, i, 0, 7, 0, 0, i, 1, 3, 0, side * side, 0, SheetIb(side).Length / 2 }) x.Write(v); })));
                w.Write(sec(0x10009, 1, Bin(x => {
                    foreach (int v in new[] { 0, 0, 0, n, 0, 0, 4, -1, 0 }) x.Write(v);
                    for (int i = 0; i < n; i++) { x.Write(new byte[16]); x.Write((ushort)(cloth && i == n - 1 ? 1 : 0)); x.Write((ushort)2); x.Write(-1); x.Write(1); x.Write(i); }
                })));
            });
            byte[] body = new[] { chunk("G1MF", "0042", info), chunk("G1MS", "0032", skel), chunk("G1MM", "0020", mats), chunk("G1MG", "0045", geo), nuno == null ? new byte[0] : chunk("NUNO", "0035", nuno) }.SelectMany(x => x).ToArray();
            return Bin(w => { w.Write(Encoding.ASCII.GetBytes("_M1G9300")); w.Write(24 + body.Length); w.Write(24); w.Write(0); w.Write(nuno == null ? 4 : 5); w.Write(body); });
        }
        // One chain of the bones 960 and on, hanging on the hip.
        static byte[] MadeUpNuno(int links) {
            byte[] part = Bin(w => {
                foreach (int v in new[] { links, 0, links, 1, 7, 0, 0, 0 }) w.Write(v);
                w.Write(32); w.Write(new byte[28]); w.Write(16); w.Write(new byte[12]);
                for (int i = 0; i < links; i++) { w.Write(0f); w.Write(70f - 10 * i); w.Write(0f); w.Write(0f); w.Write(0f); w.Write(0f); w.Write(1f); w.Write(i == 0 ? 2 : i - 1); w.Write(i / (links - 1f)); w.Write(i == 0 ? 1 : i == links - 1 ? 2 : 0); }
                for (int i = 0; i < links; i++) { w.Write(i); w.Write(960 + i); }
            });
            return Bin(w => { w.Write(1); w.Write(0x30006); w.Write(part.Length + 12); w.Write(1); w.Write(part); });
        }

        static OutfitMesh Sheet(int n, float x, float y, float z, int bone) {
            string f = Path.GetTempFileName(), g = Path.GetTempFileName();
            try {
                File.WriteAllBytes(f, SheetVb(n, x, y, z, 1)); File.WriteAllBytes(g, SheetIb(n));
                var m = Nioh2Mesh.Read(new Nioh2Draw { Name = "sheet", Vb = f, Ib = g, Stride = 48 });
                for (int i = 0; i < m.Bone.Length; i++) m.Bone[i] = m.Weight[i] > 0 ? bone : -1;
                return m;
            } finally { File.Delete(f); File.Delete(g); }
        }

        static void ModelChecks(string temp) {
            byte[] file = MadeUpG1m(6, true, new float[] { 19, 50, 110, 0 }, new float[] { 20, -50, 110, 0 }, new float[] { 2, 0, 100, 0 });
            var g = G1mFile.Read(file);
            var own = g.Mesh(0);
            Check(() => g.MeshCount == 3 && g.Places().SequenceEqual(new[] { 0, 1 }) && g.Mesh(2) == null, "model: plain meshes can be refilled, cloth cannot");
            Check(() => own.Count == 36 && own.Bone[0] == 19 && own.Weight[0] == 1 && own.Tri.Length == 150 && g.ParentBone(19) == 2 && Math.Abs(g.BonePos(19)[0] - 50) < 0.001, "model: meshes and bones are read");
            byte[] made = g.Replace(new List<OutfitMesh> { Sheet(5, 0, 80, 3, 960) }, 0);
            var h = G1mFile.Read(made);
            var m = h.Mesh(0);
            Check(() => m.Count == 25 && m.Bone[0] == 960 && Math.Abs(m.P[1] - 78) < 0.001 && m.Tri.Length == 96 && m.N[2] == 1, "model: the new mesh stands in the old one's place, on a bone that one did not use");
            Check(() => h.Mesh(1).Tri.All(t => t == 0) && h.Points(1) == 3 && h.Points(2) == 36, "model: other meshes are empty, cloth keeps its points");
            Check(() => BitConverter.ToInt32(made, 24 + 12 + 12) == 4 && BitConverter.ToInt32(made, 24 + 12 + 56) == 3 && BitConverter.ToInt32(made, 8) == made.Length, "model: the counts in its head are right");
            var keep = G1mFile.Read(file);
            byte[] kept = keep.Replace(new List<int> { 0, 1 }, new[] { null, Sheet(5, 0, 80, 3, 20) }, 0, true);
            var k2 = G1mFile.Read(kept);
            Check(() => k2.BonesOf(0).SetEquals(new[] { 19 }) && k2.BonesOf(1).SetEquals(new[] { 20 }) && k2.Mesh(1).Count == 25 && k2.Mesh(1).Bone[0] == 20 && k2.Mesh(0).Tri.All(t => t == 0)
                && BitConverter.ToInt32(kept, 24 + 12 + 12) == 4, "model: with the armor's own bone lists nothing is added to them");
            Check(() => Throws(() => G1mFile.Read(file).Replace(new List<int> { 0, 1 }, new[] { Sheet(5, 0, 80, 3, 20) }, 0, true)), "model: a bone its list lacks is refused then");
            Check(() => { var i = G1mFile.Read(file).InverseBind(19); return Math.Abs(i[12] + 50) < 0.001 && Math.Abs(i[13] + 110) < 0.001 && i[0] == 1; }, "model: a bone's own space");
            Check(() => Throws(() => G1mFile.Read(new byte[100])) && Throws(() => G1mFile.Read(file.Take(3000).ToArray())), "model: a broken one is refused");
        }

        static void WeightChecks(string temp) {
            var body = Sheet(9, 0, 100, 0, 2);
            for (int i = 0; i < body.Count; i++) if (body.P[i * 3] > 0) body.Bone[i * 8] = 19;
            var skirt = Sheet(9, 0, 100, 10, 960);
            var w = new OutfitWeights(body, skirt, b => b == 19 ? 2 : b);
            var on = w.Apply(Sheet(5, -2, 100, 0.2f, 1), false);
            Check(() => on.Mesh.Bone[0] == 2 && on.Mesh.Weight[0] == 1 && on.Stiff == 0, "bones: on the skin a point takes the skin's; one the armor lacks becomes its parent");
            var off = w.Apply(Sheet(5, 0, 100, 11, 1), false);
            Check(() => off.Loose == 1 && off.Mesh.Bone[0] == 960, "bones: loose cloth takes the armor's moving bones");
            var stiff = new OutfitWeights(body, null, b => b).Apply(Sheet(5, 0, 100, 11, 1), false);
            Check(() => stiff.Stiff == 1 && stiff.Loose == 0, "bones: loose cloth without any is counted as stiff");
            Check(() => Enumerable.Range(0, stiff.Mesh.Count).All(i => Math.Abs(Enumerable.Range(0, 8).Sum(k => stiff.Mesh.Weight[i * 8 + k]) - 1) < 0.001), "bones: weights add up to one");
            Check(() => { var a = stiff.Mesh; return Enumerable.Range(1, a.Count - 1).All(i => Math.Abs(a.Weight[i * 8] - a.Weight[0]) < 0.001); }, "bones: a part on one bone does not bend");
            var many = Sheet(12, 0, 100, 0, 0);
            for (int i = 0; i < many.Count; i++) many.Bone[i * 8] = i;
            var parts = OutfitWeights.Split(many, 40, 1000);
            Check(() => parts.Count > 1 && parts.Sum(p => p.Tri.Length) == many.Tri.Length && parts.All(p => p.Bone.Where((b, i) => p.Weight[i] > 0).Distinct().Count() <= 40), "bones: a mesh on too many is split, no triangle lost");
            // two meshes side by side in one: bone 5 is in no list and hangs on 1; 1 and 2 are both in one list only, 0 in both
            var strip = Sheet(9, 0, 100, 0, 1);
            for (int v = 0; v < strip.Count; v++) strip.Bone[v * 8] = strip.P[v * 3] < -1 ? 5 : strip.P[v * 3] > 1 ? 2 : 0;
            var lists = new[] { new HashSet<int> { 0, 1 }, new HashSet<int> { 0, 2 } };
            var fit = OutfitWeights.FitTo(strip, lists, b => b == 5 ? 1 : b == 0 ? -1 : 0, b => new float[] { b, 0, 0 });
            Check(() => fit.Meshes.Sum(p => p.Tri.Length) == strip.Tri.Length && Enumerable.Range(0, 2).All(l => fit.Meshes[l].Bone.Where((b, i) => fit.Meshes[l].Weight[i] > 0).All(lists[l].Contains)), "bones: shared out among lists that stay as they are, no triangle lost");
            Check(() => fit.Moved > 0 && fit.Meshes[0].Bone.Contains(1), "bones: one that no list has gives its weight to the one above it, and that is counted");
            Check(() => {
                var seen = new Dictionary<string, int>();
                foreach (var p in fit.Meshes) for (int v = 0; v < p.Count; v++) { string at = p.P[v * 3] + "/" + p.P[v * 3 + 1] + "/" + p.P[v * 3 + 2]; int b; if (seen.TryGetValue(at, out b) && b != p.Bone[v * 8]) return false; seen[at] = p.Bone[v * 8]; }
                return true;
            }, "bones: no gap where two pieces meet");

            var atlas = new OutfitAtlas();
            var one = Sheet(5, 0, 0, 0, 1); var two = Sheet(5, 0, 0, 0, 1);
            for (int i = 0; i < two.UV.Length; i++) two.UV[i] = two.UV[i] * 2 + 3;
            atlas.Add(one, new Dictionary<int, string> { { 0, "a" } }, false); atlas.Add(two, new Dictionary<int, string> { { 0, "b" } }, false);
            atlas.Lay();
            var red = new Picture(8, 8); var half = new Picture(8, 8);
            for (int i = 0; i < 64; i++) { red.Px[i * 4] = 255; half.Px[i * 4 + 1] = (byte)(i % 8 < 4 ? 0 : 255); }
            var p2 = atlas.Paint(256, 256, i => i.Files[0] == "a" ? red : half, i => null, (b, o) => { }, i => false);
            Func<OutfitMesh, int, int> px = (m, v) => ((int)(m.UV[v * 2 + 1] * 256) * 256 + (int)(m.UV[v * 2] * 256)) * 4;
            Check(() => p2.Px[px(one, 12)] == 255 && p2.Px[px(one, 12) + 1] == 0 && p2.Px[px(one, 12) + 3] == 255, "atlas: each mesh finds its own picture");
            Check(() => two.UV.All(u => u >= 0 && u <= 1) && p2.Px[px(two, 12) + 5 * 4 + 1] == 0 && p2.Px[px(two, 13) + 5 * 4 + 1] == 255 && p2.Px[px(two, 13) - 5 * 4 + 1] == 0, "atlas: a repeated picture is repeated");
        }

        // A strip of cloth, 24 cm long, on a row of 6 bones from the top down; every third number is a bone, as in Nioh 2.
        static OutfitMesh Strip(float x, bool upside) {
            var m = Sheet(25, x, 100, 0, 0);
            for (int v = 0; v < m.Count; v++) {
                float t = Math.Max(0, Math.Min(4.999f, (112 - m.P[v * 3 + 1]) / 4 - 0.5f));
                int i = (int)t;
                m.Bone[v * 8] = 3 * (upside ? 5 - i : i); m.Weight[v * 8] = 1 - (t - i);
                m.Bone[v * 8 + 1] = 3 * (upside ? 4 - i : i + 1); m.Weight[v * 8 + 1] = t - i;
            }
            return m;
        }

        static void SwingChecks(string temp) {
            var sheets = new[] { new float[] { 960, 0, 70, 0 }, new float[] { 961, 0, 60, 0 } };
            byte[] file = MadeUpG1m(6, false, 4, MadeUpNuno(4), sheets);
            var g = G1mFile.Read(file);
            Check(() => g.Chains.Count == 1 && g.Chains[0].Root == 2 && g.Chains[0].Bones.SequenceEqual(new[] { 960, 961, 962, 963 }) && Math.Abs(g.BonePos(963)[1] - 40) < 0.001, "swing: the armor's moving chain is found");
            var to = new[] { new float[] { 50, 110, -5 }, new float[] { 60, 110, -5 }, new float[] { 68, 104, -5 }, new float[] { 70, 94, -8 } };
            g.MoveChain(g.Chains[0], to, 19);
            byte[] made = g.Replace(new List<int> { 0, 1 }, new[] { Sheet(5, 50, 110, 0, 960), Sheet(5, 60, 110, 0, 961) }, 0, true);
            var h = G1mFile.Read(made);
            Check(() => h.Chains.Count == 1 && h.Chains[0].Root == 19 && h.ParentBone(960) == 19 && h.ParentBone(963) == 962 && Enumerable.Range(0, 4).All(i => OutfitSwing.Far(h.BonePos(960 + i), to[i]) < 0.001), "swing: a moved chain lies where it was put and hangs on the other bone");
            Func<string, int> find = tag => Enumerable.Range(0, made.Length - 4).First(i => made[i] == tag[3] && made[i + 1] == tag[2] && made[i + 2] == tag[1] && made[i + 3] == tag[0]);
            Check(() => { int o = find("NUNO") + 16 + 12 + 32 + 32 + 16; return Enumerable.Range(0, 4).All(i => Enumerable.Range(0, 3).All(k => BitConverter.ToSingle(made, o + 40 * i + 4 * k) == to[i][k])) && BitConverter.ToInt32(made, o + 28) == 19 && BitConverter.ToInt32(made, o + 68) == 0; }, "swing: the game's own list of its points says the same");
            Check(() => {
                int o = find("G1MM") + 16;
                Func<int, float[], int, float> own = (m, p, k) => Enumerable.Range(0, 3).Sum(r => p[r] * BitConverter.ToSingle(made, o + 64 * m + 16 * r + 4 * k)) + BitConverter.ToSingle(made, o + 64 * m + 48 + 4 * k);
                return Enumerable.Range(0, 3).All(k => Math.Abs(own(3, to[0], k)) < 0.001 && Math.Abs(own(4, to[1], k)) < 0.001) && Math.Abs(own(1, new float[] { 50, 110, 0 }, 1)) < 0.001;
            }, "swing: so do the matrices of its bones, and those of other bones stay");
            Check(() => Throws(() => { var x = G1mFile.Read(file); x.MoveChain(x.Chains[0], to.Take(3).ToArray(), 19); }), "swing: a chain with too few places for it is refused");
            foreach (int bad in new[] { 16, 48, 80 }) {      // points, first block, second block
                byte[] nuno = MadeUpNuno(4);
                nuno[bad] = 200;
                Check(() => { var x = G1mFile.Read(MadeUpG1m(6, false, 4, nuno, sheets)); return x.Chains.Count == 0 && x.MeshCount == 2; }, "swing: a chain list that does not add up is left alone, the model still opens (" + bad + ")");
            }

            Func<float[], float> off = p => Math.Max(0, 110 - p[1]);
            foreach (bool upside in new[] { false, true }) {
                var strip = Strip(0, upside);
                var s = OutfitSwing.Find(new[] { strip }, off, 1.5f, 3);
                Check(() => s.Count == 1 && s[0].Line[0][1] > 105 && s[0].Line.Last()[1] < 91 && s[0].Length > 16, "swing: a row of bones is found from the body to the tip" + (upside ? ", also when they are numbered the other way" : ""));
                var on = Sheet(25, 0, 100, 0, 2);
                double share = OutfitSwing.Hang(s[0].Rows[0], on, new[] { 960, 961, 962, 963 }, 2);
                Func<int, int> most = v => { int b = v * 8; for (int k = b; k < v * 8 + 8; k++) if (on.Weight[k] > on.Weight[b]) b = k; return on.Bone[b]; };
                int high = Enumerable.Range(0, on.Count).OrderByDescending(v => on.P[v * 3 + 1]).First(), low = Enumerable.Range(0, on.Count).OrderBy(v => on.P[v * 3 + 1]).First();
                Check(() => share > 0.7 && most(high) == 2 && most(low) == 962 && Enumerable.Range(0, on.Count).All(v => Math.Abs(Enumerable.Range(0, 8).Sum(k => on.Weight[v * 8 + k]) - 1) < 0.001), "swing: the strip follows the chain, its upper edge the body and its lower one the last piece (the last bone is only the tip)");
            }
            var two = new[] { Strip(-14, false), Strip(14, false) };
            Check(() => OutfitSwing.Find(two, off, 1.5f, 2).Count == 2 && OutfitSwing.Find(two, off, 1.5f, 1).Single().Rows.Count == 2, "swing: two strips share a chain only when there is just one");
            Check(() => OutfitSwing.Find(two, p => 0, 1.5f, 2).Count == 0, "swing: what lies on the body does not hang");
        }

        static void Nioh2ImportChecks(string temp) {
            string game = Path.Combine(temp, "N2Game"), pkg = Path.Combine(game, "package");
            Directory.CreateDirectory(pkg);
            File.WriteAllText(Path.Combine(game, "Nioh3.exe"), "EXE");
            var target = OutfitTarget.All.First(t => t.Sex == "F" && t.Slot == "ARM");
            Check(() => OutfitTarget.All.Count > 100 && new[] { "F", "M" }.All(s => new[] { "ARM", "CAP", "CHEST", "FOOT", "LEG" }.All(p => OutfitTarget.All.Any(t => t.Sex == s && t.Slot == p))), "the list of Nioh 3 armor has every place for both sexes");
            Check(() => { var t = OutfitTarget.Parse("0000000a\tF\tARM\t1\t2048\t0000000b,0000000c*,0000000d+")[0]; return t.Textures.SequenceEqual(new uint[] { 11, 12, 13 }) && t.Shared.SequenceEqual(new[] { false, true, false }) && t.BothSexes.SequenceEqual(new[] { false, false, true }); }, "the list tells which pictures other armor or the other sex uses");
            Check(() => { var rp = new Nioh2Convert.Report { Sex = "F" }; rp.Pieces.Add(new Nioh2Convert.Piece { Name = "top", Target = target, BothSexes = true }); string t = rp.Text(); rp.Pieces[0].BothSexes = false; return t.Contains("male character shows wrong pictures (top)") && !rp.Text().Contains("wrong pictures"); }, "the note tells when the other sex shows the new pictures");
            var files = new List<Tuple<uint, byte[]>> {
                Tuple.Create(0x4BA258DFu, MadeUpG1m(9, false, new float[] { 19, 50, 110, 0 }, new float[] { 20, -50, 110, 0 }, new float[] { 2, 0, 100, 0 })),
                Tuple.Create(target.Model, MadeUpG1m(6, false, new float[] { 19, 50, 110, 1 }, new float[] { 20, -50, 110, 1 })) };
            byte[] formats = { 0x5F, 0x5F, 0x59, 0x5C, 0x5F, 0x5D, 0x5F };
            for (int i = 0; i < formats.Length; i++) files.Add(Tuple.Create(target.Textures[i], MadeUpG1t(256, formats[i], i % 2 == 0)));
            File.WriteAllBytes(Path.Combine(pkg, "root.rdb"), BuildFakeRdb(files.Select((f, i) => Tuple.Create(f.Item1, 1u, 20u, (ushort)i)).ToArray()));
            File.WriteAllBytes(Path.Combine(pkg, "root.rdx"), BuildFakeRdx(files.Select((f, i) => Tuple.Create((ushort)i, 0x1000u + (uint)i)).ToArray()));
            for (int i = 0; i < files.Count; i++) File.WriteAllBytes(Path.Combine(pkg, "0x" + (0x1000 + i).ToString("x8") + ".fdata"), BuildFakeFdata(files[i].Item1, 1, 20, files[i].Item2));
            string before = string.Join("", Directory.GetFiles(pkg).OrderBy(f => f).Select(Hash).ToArray());

            string ini = N2Shader + "[TextureOverrideL]\r\nhandling = skip\r\nvb0 = ResourceLV\r\nib = ResourceI\r\nps-t0 = ResourceC\r\ndrawindexed = auto\r\n"
                + "[TextureOverrideR]\r\nhandling = skip\r\nvb0 = ResourceRV\r\nib = ResourceI\r\nps-t0 = ResourceGone\r\ndrawindexed = auto\r\n"
                + N2Resource("LV", "l.vb") + N2Resource("RV", "r.vb") + N2Resource("I", "s.ib") + "[ResourceC]\r\nfilename = c.dds\r\n[ResourceGone]\r\nfilename = ..\\Body Mod\\skin.dds\r\n";
            string zip = Path.Combine(temp, "Red Gloves-12-1-0-1600000000.zip");
            WriteZip(zip, new[] { "G/a.ini", "G/l.vb", "G/r.vb", "G/s.ib", "G/c.dds" },
                new[] { Encoding.ASCII.GetBytes(ini), SheetVb(7, 50, 110, 0.5f, 1), SheetVb(7, -50, 110, 0.5f, 1), SheetIb(7), PlainDds(16, 200, 10, 20, 255) });
            var r = new Library(game).ImportDrop(new[] { zip }, true);
            var skin = RdbSkins.ReadAll(game).FirstOrDefault();
            Check(() => r.Ok == 1 && r.Errors.Count == 0 && skin != null && skin.DisplayName == "Red Gloves (from Nioh 2, experimental)" && !skin.Enabled, "a Nioh 2 outfit comes in as an outfit, off");
            Check(() => skin.AssetHashes.Contains(target.Model) && skin.AssetHashes.Contains(target.Textures[0]) && skin.Description.Contains("Ask the author"), "with the armor's model and pictures, and the note about sharing");
            string note = r.Notes.FirstOrDefault() ?? "";
            Check(() => note.Contains("EXPERIMENTAL: converted from a Nioh 2 mod") && skin.Description.Contains("EXPERIMENTAL") && note.Contains("skin.dds") && note.Contains("r (without its pictures)") && note.Contains("Ask the author"), "the note tells what was left out, which picture is missing and to ask before sharing");
            string dir = EngineLayout.At(game, RdbSkins.SkinsFolder, skin == null ? "x" : skin.Slug, "files");
            Check(() => G1mFile.Read(File.ReadAllBytes(Path.Combine(dir, "0x" + target.Model.ToString("X8") + ".g1m"))).Mesh(0).Count == 49, "the model holds the mod's mesh");
            Check(() => { var c = new G1tFile(File.ReadAllBytes(Path.Combine(dir, "0x" + target.Textures[0].ToString("X8") + ".g1t"))).Decode(); return Math.Abs(c.Px[(128 * 256 + 128) * 4] - 200) < 4; }, "the colour is the mod's");
            Check(() => string.Join("", Directory.GetFiles(pkg).OrderBy(f => f).Select(Hash).ToArray()) == before, "the game's own files are only read");

            // the same as a Nioh 1 mod: other shaders, both gloves in one mesh, the pictures swapped by themselves
            string zip1 = Path.Combine(temp, "Old Gloves-3-1-0-1600000000.zip");
            Func<byte[], byte[], byte[]> two = (a, b) => a.Concat(b).ToArray();
            WriteZip(zip1, new[] { "O/a.ini", "O/gloves.vb", "O/i.ib", "O/Colour.dds" },
                new[] { Encoding.ASCII.GetBytes(N1Shader + N2Resource("I", "i.ib") + N1Mesh("gloves") + N1Picture("Colour", "Colour.dds")), two(SheetVb(7, 50, 110, 0.5f, 1), SheetVb(7, -50, 110, 0.5f, 1)),
                    two(SheetIb(7), Bin(w => { byte[] i7 = SheetIb(7); for (int i = 0; i < i7.Length; i += 2) w.Write((ushort)(BitConverter.ToUInt16(i7, i) + 49)); })), PlainDds(16, 20, 200, 10, 255) });
            var r1 = new Library(game).ImportDrop(new[] { zip1 }, true);
            var old = RdbSkins.ReadAll(game).FirstOrDefault(x => x.DisplayName.StartsWith("Old Gloves"));
            Check(() => r1.Ok == 1 && r1.Errors.Count == 0 && old != null && old.DisplayName == "Old Gloves (from Nioh 1, experimental)" && old.Game == OutfitGame.Nioh1 && !old.Enabled && r1.Notes[0].Contains("Nioh 1 outfit") && !r1.Notes[0].Contains("Nioh 2"), "a Nioh 1 outfit is converted and comes in under Nioh 1, off: " + string.Join(" ", r1.Errors.Concat(r1.Notes).ToArray()));
            Check(() => { var c = new G1tFile(File.ReadAllBytes(Path.Combine(EngineLayout.At(game, RdbSkins.SkinsFolder, old.Slug, "files"), "0x" + target.Textures[0].ToString("X8") + ".g1t"))).Decode(); return Math.Abs(c.Px[(128 * 256 + 128) * 4 + 1] - 200) < 4; }, "with the picture it swaps");

            string bad = Path.Combine(temp, "Broken.zip");
            WriteZip(bad, new[] { "a.ini", "x.vb", "x.ib" }, new[] { Encoding.ASCII.GetBytes(ini), new byte[10], new byte[10] });
            var r2 = new Library(game).ImportDrop(new[] { bad }, true);
            Check(() => r2.Ok == 0 && r2.Errors.Count == 1 && r2.Errors[0].Contains("Not in the download") && r2.Errors[0].Contains("l.vb") && RdbSkins.ReadAll(game).Count == 2 && !File.Exists(Path.Combine(game, "a.ini")),
                "an incomplete Nioh 2 mod gives a clear message and no outfit");
        }
    }
}
