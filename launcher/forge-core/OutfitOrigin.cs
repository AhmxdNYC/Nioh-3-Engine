using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace Shrine {
    public enum OutfitGame { Other, Nioh3, Nioh2, Nioh1 }

    // One heading of the outfit list.
    public sealed class OutfitHeading {
        public OutfitGame Game;
        public string Id, Name;
        public string Empty;   // said while it has no outfit; null: the heading is hidden then
    }

    // Which game an outfit was made for, told by the mod's own files. The only place that decides this: the import, the Nioh 1 and
    // Nioh 2 conversion and the headings of the list all ask here.
    public static class OutfitOrigin {
        // Mod Forge for Linux cannot convert yet: there a Nioh 1 outfit is kept in the list as it came and cannot be turned on.
        public const string KeptKind = "nioh1-source";   // SkinRecord.Kind of such an outfit; its files are in source/
        public const string WhyKept = "Kept as it came. Drop the download into Mod Forge for Windows again to convert it.";
        internal const string Nioh2Mark = " (from Nioh 2, ";   // in the name of an outfit Nioh2Convert made

        // Nioh 1 mods run the same command list as those for Nioh 2 ("CommandListN2General"), so the shaders of the player decide.
        const string BothGames = "CommandListN2General";
        static readonly string[] Nioh1Shaders = {
            "0b22ed4328eb2475", "1cd84404a5920e51", "59a6bf48f24d9968", "697cd7bb2e25754d", "6cbb8de3c9ed563f",
            "a83e43ba16825c56", "d5c664038aa11c26", "ee01e9072281e3c6", "f7f8d2b4a2763e38"
        };

        public static readonly OutfitHeading[] Headings = {
            new OutfitHeading { Game = OutfitGame.Nioh3, Id = "outfits:nioh3", Name = "Nioh 3", Empty = "None yet. Drop a Nioh 3 outfit here as downloaded, or click Install mod." },
            new OutfitHeading { Game = OutfitGame.Nioh2, Id = "outfits:nioh2", Name = "Nioh 2", Empty = "None yet. Drop a Nioh 2 outfit here as downloaded, or click Install mod. Mod Forge converts it." },
            new OutfitHeading { Game = OutfitGame.Nioh1, Id = "outfits:nioh1", Name = "Nioh 1", Empty = "None yet. Drop a Nioh 1 outfit here as downloaded, or click Install mod. Mod Forge converts it." },
            new OutfitHeading { Game = OutfitGame.Other, Id = "outfits:other", Name = "Other" }
        };
        public static OutfitHeading HeadingOf(OutfitGame game) { return Headings.First(h => h.Game == game); }

        // The outfits of one list under their headings, in the order they had. withEmpty: also the headings without an outfit.
        internal static List<KeyValuePair<string, List<T>>> UnderHeadings<T>(IEnumerable<T> outfits, Func<T, Mod> modOf, bool withEmpty) {
            var all = outfits.ToList();
            return Headings.Select(h => new KeyValuePair<string, List<T>>(h.Id, all.Where(o => modOf(o).SubPackId == h.Id).ToList()))
                .Where(p => p.Value.Count > 0 || (withEmpty && EmptyText(p.Key) != null)).ToList();
        }
        internal static string EmptyText(string headingId) { return Headings.Where(h => h.Id == headingId).Select(h => h.Empty).FirstOrDefault(); }
        internal static string NameOf(string headingId) { return Headings.Where(h => h.Id == headingId).Select(h => h.Name).FirstOrDefault(); }

        // ---- a mod as it was downloaded

        // An unpacked mod. Other: nothing says which game it is for.
        public static OutfitGame OfFolder(string dir) {
            var files = Directory.EnumerateFiles(dir, "*", SearchOption.AllDirectories).Where(f => !AtomicIo.IsLink(f)).Take(Nioh2Mod.MaxFiles).ToList();
            if (files.Any(RdbSkins.IsNioh3File)) return OutfitGame.Nioh3;
            if (!Nioh2Mod.LooksLike(files)) return OutfitGame.Other;
            var all = new System.Text.StringBuilder();
            foreach (string ini in files.Where(f => f.EndsWith(".ini", StringComparison.OrdinalIgnoreCase) && !Nioh2Mod.IsOff(f.Substring(dir.Length))).Take(Nioh2Mod.MaxInis)) {
                if (new FileInfo(ini).Length > 1 << 20) continue;
                all.Append(File.ReadAllText(ini)).Append('\n');
            }
            return OfIni(all.ToString());
        }

        // A shader of Nioh 2 or of Nioh 1 is proof; the command list alone most likely means Nioh 2.
        public static OutfitGame OfIni(string text) {
            if (Nioh2Mod.ForNioh2(text.Replace(BothGames, ""))) return OutfitGame.Nioh2;
            if (Nioh1Shaders.Any(s => text.IndexOf(s, StringComparison.OrdinalIgnoreCase) >= 0)) return OutfitGame.Nioh1;
            return Nioh2Mod.ForNioh2(text) ? OutfitGame.Nioh2 : OutfitGame.Other;
        }

        // ---- an outfit in the list

        static readonly object gate = new object();
        static readonly Dictionary<string, bool> known = new Dictionary<string, bool>(StringComparer.OrdinalIgnoreCase);

        // Fills in Game where skin.json does not say it: outfits of an older Mod Forge. Nioh 3 only when the game really has a file it replaces.
        internal static void Fill(string root, IEnumerable<SkinRecord> outfits) {
            var ask = new List<SkinRecord>();
            foreach (var o in outfits.Where(o => o.Game == OutfitGame.Other)) {
                if (o.Kind == KeptKind) o.Game = OutfitGame.Nioh1;
                else if ((o.DisplayName ?? "").Contains(Nioh2Mark)) o.Game = OutfitGame.Nioh2;
                else if (o.AssetHashes.Any(h => ArmorIndex.LooksOf(h).Any())) o.Game = OutfitGame.Nioh3;
                else if (o.AssetHashes.Count > 0) ask.Add(o);
            }
            if (ask.Count == 0) return;
            try {
                string rdb = EngineLayout.At(root, Path.Combine("package", "root.rdb"));
                if (!File.Exists(rdb)) return;
                string at = rdb + "|" + File.GetLastWriteTimeUtc(rdb).Ticks + "|";
                Func<SkinRecord, string> key = o => at + o.Slug + "|" + o.AssetHashes.Count + "|" + o.AssetHashes[0];
                lock (gate) {
                    var open = ask.Where(o => !known.ContainsKey(key(o))).ToList();
                    if (open.Count > 0) {
                        var has = RdbSkins.InGame(rdb, open.SelectMany(o => o.AssetHashes));
                        foreach (var o in open) known[key(o)] = o.AssetHashes.Any(has.Contains);
                    }
                    foreach (var o in ask) if (known[key(o)]) o.Game = OutfitGame.Nioh3;
                }
            } catch (IOException) { } catch (UnauthorizedAccessException) { }
        }

        internal static string Saved(OutfitGame game) { return game == OutfitGame.Other ? "" : game.ToString().ToLowerInvariant(); }
        internal static OutfitGame Load(string saved) { return Headings.Select(h => h.Game).FirstOrDefault(g => g != OutfitGame.Other && Saved(g) == (saved ?? "")); }
    }
}
