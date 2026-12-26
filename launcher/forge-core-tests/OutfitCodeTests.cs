using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace Shrine {
    // Share codes in Mod Forge: the same format as the in-game menu's (ShareCode.cs), and the outfits as one (OutfitCode.cs).
    static partial class Verify {
        sealed class Thing {
            public string Name = ""; public int N; public int[] V = new int[40]; public uint W;
            public bool Walk(ShareCoder c) {  // Walk of mod/tools/menu/tests/codes_test.cpp
                c.Text(ref Name, 24);
                if (c.Version > 1) W = c.Word(3, W, 0, 0);
                N = c.Num(1, N, 6, 0, 0);
                if (N > 40) return false;
                for (int i = 0; i < N && !c.Bad; i++) V[i] = c.Num(2, V[i], 9, i > 0 ? (uint)V[i - 1] : 0, 0);
                return Name.Length > 0;
            }
        }
        const string MenuGolden = "N3AA2-0H198f09BCcAI01TWTf", OutfitGolden = "N3OU1-1DHaePNQqBDn3IVn2YG8tTkU6ZdxtKaoDBZ9LrloeHJv9s1VgyrskasNt40FO4HgiOx80t0U9epb7";  // out there: must stay readable for ever

        static void ShareCodeTests(string temp) {
            var kind = new ShareKind { Id = "AA", Name = "Alpha", Where = "Alpha > Codes", Version = 2, Prime = new[] { "Thing 100", "Thing 200" } };
            var t = new Thing { Name = "Thing 7", N = 3, W = 0xBEEF };
            t.V[0] = 3; t.V[1] = 500;
            var r = new Thing();
            Check(() => ShareCode.Write(kind, t.Walk) == MenuGolden, "share codes: Mod Forge writes the same code as the in-game menu");
            Check(() => ShareCode.Parse(kind, "look:\r\n`" + MenuGolden + "` nice", r.Walk) == ShareCode.Read.Ok && r.Name == t.Name && r.N == 3 && r.V.SequenceEqual(t.V) && r.W == t.W, "share codes: Mod Forge reads the menu's code out of a chat text");
            Check(() => ShareCode.Parse(kind, MenuGolden.Substring(0, MenuGolden.Length - 1), r.Walk) == ShareCode.Read.Cut && ShareCode.Parse(kind, "hello", r.Walk) == ShareCode.Read.NoCode
                && ShareCode.Parse(kind, MenuGolden.Replace("AA2", "AA3"), r.Walk) == ShareCode.Read.Newer && ShareCode.Parse(kind, null, r.Walk) == ShareCode.Read.NoCode, "share codes: cut off, none and newer are told apart");
            var rnd = new Random(5);
            int same = 0, allowed = 0, stopped = 0;
            for (int i = 0; i < 40; i++) {
                var a = new Thing { Name = "Thing " + rnd.Next(1000), N = rnd.Next(41), W = (uint)rnd.Next(65536) }; var b = new Thing();
                for (int k = 0; k < a.N; k++) a.V[k] = rnd.Next(512);
                if (ShareCode.Parse(kind, ShareCode.Write(kind, a.Walk), b.Walk) == ShareCode.Read.Ok && a.Name == b.Name && a.N == b.N && a.W == b.W && a.V.SequenceEqual(b.V)) same++;
            }
            Check(same == 40, "share codes: there and back");
            for (int i = 0; i < 300; i++) {  // noise with a right checksum
                var data = new byte[1 + rnd.Next(60)];
                rnd.NextBytes(data);
                string why;
                try { var code = OutfitCode.Read(ShareCode.Pack(OutfitCode.Kind, data, data.Length), out why); if (code != null && code.Outfits.Count > 0 && code.Outfits.All(o => o.Name == OutfitCode.CleanName(o.Name))) allowed++; else if (code != null) stopped++; } catch (Exception) { stopped++; }
                var letters = OutfitGolden.ToCharArray();
                letters[rnd.Next(letters.Length)] = (char)rnd.Next(1, 300);
                try { OutfitCode.Read(new string(letters), out why); } catch (Exception) { stopped++; }
            }
            Check(stopped == 0, "share codes: noise is refused, or gives allowed values only (" + allowed + " of 300 were readable)");
        }

        static void CodeOutfit(string game, string slug, string name, bool on, long at, uint[] files, string features) {
            string dir = EngineLayout.At(game, RdbSkins.SkinsFolder, slug);
            Directory.CreateDirectory(Path.Combine(dir, "files"));
            foreach (uint f in files) File.WriteAllText(Path.Combine(dir, "files", "0x" + f.ToString("X8") + ".g1m"), slug);
            File.WriteAllText(Path.Combine(dir, "skin.json"), "{\"displayName\":\"" + name + "\",\"kind\":\"loose\",\"enabled\":" + (on ? "true" : "false") + ",\"enabledAt\":\"" + at + "\",\"assetHashes\":[" + string.Join(",", files.Select(f => f.ToString()).ToArray())
                + "],\"features\":[" + features + "]}", new UTF8Encoding(false));
        }
        static void CodeOption(string game, string slug, string option, uint file) {
            string dir = EngineLayout.At(game, RdbSkins.SkinsFolder, slug, "options", "0", option);
            Directory.CreateDirectory(dir);
            File.WriteAllText(Path.Combine(dir, "0x" + file.ToString("X8") + ".g1m"), option);
        }
        static string CodeGame(string temp, string name) {
            var g = new FakeGame(temp, name);
            g.Put("Nioh3Engine.asi", "ENGINE");
            Directory.CreateDirectory(g.At("package"));
            File.WriteAllBytes(g.At("package/root.rdx"), BuildFakeRdx(new[] { Tuple.Create((ushort)0, 0x11223344u) }));
            File.WriteAllBytes(g.At("package/root.rdb"), BuildFakeRdb(Enumerable.Range(1, 9).Select(i => Tuple.Create(0x1000u + (uint)i, 0x563BDEF1u, 20u, (ushort)0)).ToArray()));
            return g.Dir;
        }

        static void OutfitCodeTests(string temp) {
            var run = LiveBridge.GameRunningOverride;
            string backups = SaveSnapshotStore.GameFolder;
            LiveBridge.GameRunningOverride = () => false;
            try { OutfitCodeChecks(temp); }
            finally { LiveBridge.GameRunningOverride = run; SaveSnapshotStore.GameFolder = backups; }
        }

        static void OutfitCodeChecks(string temp) {
            const string sleeves = "{\"name\":\"Sleeves\",\"directory\":\"sleeves\",\"optional\":true,\"options\":[\"Long\",\"Short\"],\"choice\":\"Short\"}";
            // somebody else's game
            string there = CodeGame(temp, "code-there");
            CodeOutfit(there, "kimono-of-anna", "Crimson Kimono", true, 5, new[] { 0x1001u }, sleeves);
            CodeOption(there, "kimono-of-anna", "Long", 0x1002u); CodeOption(there, "kimono-of-anna", "Short", 0x1003u);
            CodeOutfit(there, "robe", "Snow Monk Robe", true, 9, new[] { 0x1004u }, "");
            CodeOutfit(there, "heron", "C:\\\\Mods\\\\Heron \u00e9", true, 7, new[] { 0x1005u }, "");
            CodeOutfit(there, "off", "Not worn", false, 8, new[] { 0x1006u }, "");
            RdbSkins.SetBodyOverrides(there, "robe", BodyRegions.Find("feet").Bits, BodyRegions.Find("neck").Bits);
            string why;
            string code = OutfitCode.Now(there, 2).Write(out why);
            Note("  outfits code, 3 outfits: " + code + " (" + (code ?? "").Length + " characters)");
            Check(() => code == OutfitGolden, "outfits code: the one that is out there");
            var read = OutfitCode.Read("try this " + OutfitGolden + " !", out why);
            Check(() => read != null && read.AnyArmor == 2 && string.Join("|", read.Outfits.Select(o => o.Name).ToArray()) == "Crimson Kimono|C Mods Heron|Snow Monk Robe" && read.Outfits[0].Choices.Count == 1
                && read.Outfits[2].Hide == BodyRegions.Find("feet").Bits && read.Outfits[2].Show == BodyRegions.Find("neck").Bits, "outfits code: what is on, in the order it was turned on, with options and body parts; no folder and no path");
            Check(() => OutfitCode.Read("N3HU1-0c3hp1C5X1c4WG994M8", out why) == null && why == "This is a HUD layout code. Paste it in the game: HUD & Meters > HUD layout.", "outfits code: a code of the in-game menu is named, with its place");
            Check(() => OutfitCode.Read(OutfitGolden.Substring(0, 30), out why) == null && why.Contains("cut off") && OutfitCode.Read("hi", out why) == null && why.Contains("no code for Outfits"), "outfits code: cut off, or none");

            // mine: the kimono under another folder, another version of the robe, no heron, and an outfit of my own that is on
            string here = CodeGame(temp, "code-here");
            CodeOutfit(here, "red", "Crimson Kimono", false, 3, new[] { 0x1001u }, sleeves.Replace("\"choice\":\"Short\"", "\"choice\":\"Long\""));
            CodeOption(here, "red", "Long", 0x1002u); CodeOption(here, "red", "Short", 0x1003u);
            CodeOutfit(here, "robe-2", "Snow Monk Robe", false, 0, new[] { 0x1004u, 0x1007u }, "");
            CodeOutfit(here, "mine", "My own", true, 4, new[] { 0x1008u }, "");
            var host = new FakeHost();
            var session = new ForgeSession(Path.Combine(temp, "code-state", "folder.txt"));
            var page = new ModsPage(session, host) { Worker = work => work() };
            session.Open(here, true);
            Func<string> state = () => string.Join(" ", RdbSkins.BakeOrder(RdbSkins.ReadAll(here)).Select(s => s.Slug + (s.Enabled ? "+" : "-") + string.Concat(s.Features.Select(f => f.Choice).ToArray()) + (s.HasBodyOverrides ? "*" : "")).ToArray());
            string before = state();
            Func<ForgeMenuItem, bool> usable = i => i != null && i.Enabled;
            Func<IList<ForgeMenuItem>> menu = () => page.MenuOf(GroupOf(page, Library.OutfitPack));
            Check(() => usable(ItemOf(menu(), "Copy outfits code")) && usable(ItemOf(menu(), "Paste outfits code...")) && ItemOf(menu(), "Undo pasted outfits...") == null, "the outfits' menu copies and pastes a code; no undo yet");

            host.Text = code; host.Answer = new ForgeAnswer { Yes = false };
            ItemOf(menu(), "Paste outfits code...").Run();
            Note(host.Asked == null ? "  no question: " + host.Said : "  " + host.Asked.Text.Replace("\n", "\n  "));
            Check(() => host.TextAsked.Check("x") != null && host.TextAsked.Check(code) == null && host.TextAsked.MaxLength == ShareCode.PasteMax, "a text that is no code is told while it is typed");
            Check(() => host.Asked.Text.Contains("- Crimson Kimono") && host.Asked.Text.Contains("Sleeves: Short") && host.Asked.Text.Contains("another version") && host.Asked.Text.Contains("hides feet; shows neck")
                && host.Asked.Text.Contains("Not installed, left out:\n- C Mods Heron") && host.Asked.Yes == "Use the 2 I have" && host.Asked.OptionOn && host.Asked.OptionText == "Turn my other outfits off", "the preview: what goes on, options, another version, and what is missing by name");
            Check(() => state() == before && !OutfitsBefore.Exists(here), "looking changes nothing");

            host.Answer = new ForgeAnswer { Yes = true, Option = true };
            ItemOf(menu(), "Paste outfits code...").Run();
            Check(() => state() == "mine- red+Short robe-2+*", "used: only what is installed is on, in the code's order, with its options and body parts; my other outfit is off");
            Check(() => File.Exists(OutfitOverlay.FileOf(here, "package/root.rdb".Replace('/', Path.DirectorySeparatorChar))) && host.Said.Contains("1 not installed"), "the outfits are built into the game's files once, and the message says what is missing");
            ItemOf(menu(), "Undo pasted outfits...").Run();
            Check(() => state() == before && !OutfitsBefore.Exists(here) && host.Said.Contains("back"), "undo: everything as before");
            host.Answer = new ForgeAnswer { Yes = true, Option = false };
            page.PasteOutfits();
            Check(() => state() == "mine+ red+Short robe-2+*", "the player's other outfits can stay on");
            page.UndoOutfits();

            // it fails half way: nothing is left changed
            string rdb = Path.Combine(here, "package", "root.rdb");
            File.Move(rdb, rdb + ".away");
            page.PasteOutfits();
            File.Move(rdb + ".away", rdb);
            Check(() => state() == before && !OutfitsBefore.Exists(here), "outfits that cannot be built: all as before");
            LiveBridge.GameRunningOverride = () => true;
            page.PasteOutfits();
            Check(() => state() == before && host.Said.StartsWith("Close Nioh 3", StringComparison.Ordinal), "not while the game runs");
            LiveBridge.GameRunningOverride = () => false;

            // nothing of it here
            string none = CodeGame(temp, "code-none");
            session.Open(none, true);
            host.Asked = null;
            page.PasteOutfits();
            Check(() => host.Asked.Title == "None of these outfits is installed" && host.Asked.Text.Contains("Snow Monk Robe") && !OutfitsBefore.Exists(none), "none of them installed: they are listed, nothing else happens");

            session.Open(there, true);
            page.CopyOutfits();
            Check(() => host.Copied != null && host.Copied.StartsWith("N3OU1-", StringComparison.Ordinal) && host.Said.Contains(host.Copied.Length + " characters"), "copy puts the code on the clipboard and says how long it is");

            // too long: said, never cut
            var many = new OutfitCode();
            for (int i = 0; i < OutfitCode.Most; i++) many.Outfits.Add(new SharedOutfit { Name = "Outfit number " + i, Print = (uint)(i * 2654435761L), Slots = 31, Sex = 2 });
            string full = many.Write(out why);
            Note("  outfits code, 60 outfits: " + (full ?? why).Length + " characters");
            Check(() => full != null && OutfitCode.Read(full, out why).Outfits.Count == 60, "60 outfits fit");
            many.Outfits.Add(new SharedOutfit { Name = "One more" });
            Check(() => many.Write(out why) == null && why == "Too many outfits for a code: 61 are on, 60 fit.", "more are not cut, one line says so");
            many.Outfits.RemoveAt(60);
            var random = new Random(3);
            foreach (var o in many.Outfits) o.Choices = Enumerable.Range(0, OutfitCode.ChoicesMax).Select(i => (uint)random.Next(65536)).ToList();
            Check(() => many.Write(out why) == null && why == "These outfits are too long for a code. Turn some off and copy again.", "too long is said in one line");
            Check(() => new OutfitCode().Write(out why) == null && why.StartsWith("No outfit is on", StringComparison.Ordinal), "no outfit on: nothing to copy");
        }
    }
}
